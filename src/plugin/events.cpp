#include "integration.hpp"
#include "../core/i18n.hpp"

#include "commands.hpp"
#include "selection-service.hpp"
#include "chat-source.hpp"
#include "kit.hpp"
#include "obs-util.hpp"
#include "overlays.hpp"

#include "../core/json.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QTimer>

#include <cstring>
#include <mutex>

namespace pbk {

namespace {

std::mutex g_noticeMtx;
std::string g_lastNotice;
obs_output_t *g_recOutput = nullptr; // weak: only used to disconnect

constexpr const char *kSaveKey = "obs-champions-battle-broadcast-kit";
constexpr const char *kLegacySaveKey = "pokemon-broadcast-kit"; // scene collections saved before the rename (v0.11 and earlier)

void onFileChanged(void *, calldata_t *)
{
	if (Kit::get().outputs->fileChanged())
		blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] recording file changed (split)");
}

std::optional<std::string> programRole()
{
	obs_source_t *scene = programScene();
	if (!scene)
		return std::nullopt;
	SceneRole r = Kit::get().roleOfScene(uuidOf(scene));
	obs_source_release(scene);
	if (r == SceneRole::None)
		return std::nullopt;
	return std::string(roleKey(r));
}

// Title / conditions shown in Program (or the first title source) for the session snapshot.
TitleInfo titleSnapshot()
{
	auto ids = programIdsOfType(kTitleId);
	std::string uuid = ids.empty() ? std::string() : ids.front();
	if (uuid.empty()) {
		auto all = sourcesOfType(kTitleId);
		if (!all.empty())
			uuid = all.front().uuid;
	}
	TitleInfo t;
	if (!uuid.empty()) {
		obs_source_t *s = obs_get_source_by_uuid(uuid.c_str());
		if (s) {
			t = readTitle(s);
			obs_source_release(s);
		}
	}
	return t;
}

void startSession(OutputKind kind, bool trackable)
{
	Kit &k = Kit::get();
	auto info = k.outputs->start(kind, trackable);
	if (!info)
		return; // duplicate start or reconnect: keep the running session
	TitleInfo t = titleSnapshot();
	auto role = programRole();
	SessionStartInfo si = *info;
	k.db([si, t, role] { Kit::get().sessions->insertSession(si, t.title, t.conditions, role); },
	     [](bool ok, const std::string &err) {
		     if (!ok)
			     notify(tl("出力セッションを保存できませんでした：") + err);
		     emit Kit::get().events->sessionsChanged();
	     });
}

void endSession(OutputKind kind)
{
	Kit &k = Kit::get();
	auto info = k.outputs->stop(kind);
	if (!info)
		return;
	SessionEndInfo ei = *info;
	k.db([ei] { Kit::get().sessions->endSession(ei); },
	     [](bool ok, const std::string &err) {
		     if (!ok)
			     notify(tl("出力セッションの終了を保存できませんでした：") + err);
		     emit Kit::get().events->sessionsChanged();
	     });
}

void onRecordingStarted()
{
	obs_output_t *out = obs_frontend_get_recording_output();
	bool trackable = false;
	if (out) {
		const char *id = obs_output_get_id(out);
		trackable = id && (std::strcmp(id, "ffmpeg_muxer") == 0 || std::strcmp(id, "mp4_output") == 0);
		if (trackable) {
			signal_handler_connect(obs_output_get_signal_handler(out), "file_changed", onFileChanged, nullptr);
			g_recOutput = out;
		}
		obs_output_release(out);
	}
	startSession(OutputKind::Recording, trackable);
}

void onRecordingStopped()
{
	if (g_recOutput) {
		obs_output_t *out = obs_frontend_get_recording_output();
		if (out == g_recOutput)
			signal_handler_disconnect(obs_output_get_signal_handler(out), "file_changed", onFileChanged,
						  nullptr);
		obs_output_release(out);
		g_recOutput = nullptr;
	}
	endSession(OutputKind::Recording);
}

void onProgramChanged()
{
	Kit &k = Kit::get();
	k.programGeneration.fetch_add(1);
	k.keys.reset();
	emit k.events->programChanged();
	obs_source_t *scene = programScene();
	if (!scene)
		return;
	SceneRole role = k.roleOfScene(uuidOf(scene));
	obs_source_release(scene);
	if (role == SceneRole::None)
		return;
	auto positions = k.outputs->positionsNow();
	if (positions.empty())
		return;
	std::string key = roleKey(role), label = roleLabel(role);
	k.db([key, label, positions] { Kit::get().sessions->addSceneMarker(key, label, positions); },
	     [](bool ok, const std::string &err) {
		     if (!ok)
			     notify(tl("シーン切替を記録できませんでした：") + err);
		     emit Kit::get().events->sessionsChanged();
	     });
}

void onEvent(enum obs_frontend_event ev, void *)
{
	Kit &k = Kit::get();
	switch (ev) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		startSession(OutputKind::Stream, false);
		refreshChats();
		for (int sec : {15, 45})
			QTimer::singleShot(sec * 1000, [] { refreshChats(); });
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		endSession(OutputKind::Stream);
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
		onRecordingStarted();
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		onRecordingStopped();
		break;
	case OBS_FRONTEND_EVENT_RECORDING_PAUSED:
		k.outputs->pause();
		break;
	case OBS_FRONTEND_EVENT_RECORDING_UNPAUSED:
		k.outputs->unpause();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		onProgramChanged();
		break;
	case OBS_FRONTEND_EVENT_TRANSITION_STOPPED:
		emit k.events->programChanged();
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		emit k.events->collectionChanged();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		// Old references and render reports are dropped; game views cover until the new state loads.
		k.collectionLoaded = false;
		k.checks.clear();
		k.keys.reset();
		k.programGeneration.fetch_add(1);
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		if (!k.collectionLoaded.load()) {
			// No save data callback ran (new collection): start from the defaults.
			k.manual.set(ManualState{});
			k.setRoles({});
			k.collectionLoaded = true;
		}
		k.programGeneration.fetch_add(1);
		emit k.events->collectionChanged();
		emit k.events->protectionChanged();
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGING:
		saveHotkeyBindings();
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		loadHotkeyBindings();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		saveHotkeyBindings();
		break;
	default:
		break;
	}
}

void onSave(obs_data_t *data, bool saving, void *)
{
	Kit &k = Kit::get();
	if (saving) {
		if (!k.collectionLoaded.load())
			return; // never persist the temporary cover used while loading
		ManualState st = k.manual.get();
		obs_data_t *mine = obs_data_create();
		obs_data_set_int(mine, "format", 2);
		obs_data_t *manual = obs_data_create();
		obs_data_set_bool(manual, "name", st.name);
		obs_data_set_bool(manual, "selection", st.selection);
		obs_data_set_obj(mine, "manual", manual);
		obs_data_release(manual);
		obs_data_t *roles = obs_data_create();
		for (const auto &[uuid, role] : k.roles())
			obs_data_set_string(roles, uuid.c_str(), roleKey(role));
		obs_data_set_obj(mine, "roles", roles);
		obs_data_release(roles);
		SelectionSettings ss = SelectionService::get().settings();
		obs_data_t *sel = obs_data_create();
		obs_data_set_bool(sel, "enabled", ss.enabled);
		obs_data_set_string(sel, "game_view", ss.gameViewUuid.c_str());
		obs_data_set_string(sel, "profile", ss.profile.c_str());
		obs_data_set_bool(sel, "area_set", ss.areaSet);
		obs_data_set_double(sel, "area_x", ss.area.x);
		obs_data_set_double(sel, "area_y", ss.area.y);
		obs_data_set_double(sel, "area_w", ss.area.w);
		obs_data_set_double(sel, "area_h", ss.area.h);
		obs_data_set_bool(sel, "both_six", ss.bothSix);
		obs_data_set_int(sel, "opp_arrange", static_cast<int>(ss.oppArrange));
		obs_data_set_int(sel, "own_arrange", static_cast<int>(ss.ownArrange));
		obs_data_set_obj(mine, "selection", sel);
		obs_data_release(sel);
		obs_data_set_obj(data, kSaveKey, mine);
		obs_data_release(mine);
		return;
	}
	ManualState st;
	std::map<std::string, SceneRole> roles;
	SelectionSettings ss; // collections saved before v0.11 have no entry: everything off, area unset
	obs_data_t *mine = obs_data_get_obj(data, kSaveKey);
	if (!mine)
		mine = obs_data_get_obj(data, kLegacySaveKey);
	if (mine) {
		if (obs_data_t *sel = obs_data_get_obj(mine, "selection")) {
			ss.enabled = obs_data_get_bool(sel, "enabled");
			ss.gameViewUuid = obs_data_get_string(sel, "game_view");
			if (*obs_data_get_string(sel, "profile"))
				ss.profile = obs_data_get_string(sel, "profile");
			ss.areaSet = obs_data_get_bool(sel, "area_set");
			if (ss.areaSet)
				ss.area = {obs_data_get_double(sel, "area_x"), obs_data_get_double(sel, "area_y"),
					   obs_data_get_double(sel, "area_w"), obs_data_get_double(sel, "area_h")};
			ss.bothSix = obs_data_get_bool(sel, "both_six");
			auto arrange = [&](const char *k) {
				long long v = obs_data_get_int(sel, k);
				return v >= 0 && v <= 3 ? static_cast<Arrange>(v) : Arrange::Row;
			};
			ss.oppArrange = arrange("opp_arrange");
			ss.ownArrange = arrange("own_arrange");
			obs_data_release(sel);
		}
		if (obs_data_get_int(mine, "format") >= 2) {
			obs_data_t *manual = obs_data_get_obj(mine, "manual");
			if (manual) {
				st.name = obs_data_has_user_value(manual, "name") ? obs_data_get_bool(manual, "name") : true;
				st.selection = obs_data_get_bool(manual, "selection");
				obs_data_release(manual);
			}
		} else {
			// Earlier releases: the name mask carries over (the full cover was removed); the removed automatic
			// selection detection loads as the selection cover being on, once.
			st.name = obs_data_has_user_value(mine, "name_mask") ? obs_data_get_bool(mine, "name_mask") : true;
			st.selection = obs_data_get_bool(mine, "auto_select");
			if (obs_data_has_user_value(mine, "battle_scene")) {
				obs_source_t *scene = obs_get_source_by_name(obs_data_get_string(mine, "battle_scene"));
				if (scene) {
					roles[uuidOf(scene)] = SceneRole::Battle;
					obs_source_release(scene);
				}
			}
		}
		obs_data_t *r = obs_data_get_obj(mine, "roles");
		if (r) {
			for (obs_data_item_t *it = obs_data_first(r); it; obs_data_item_next(&it)) {
				SceneRole role = roleFromKey(obs_data_item_get_string(it));
				if (role != SceneRole::None)
					roles[obs_data_item_get_name(it)] = role;
			}
			obs_data_release(r);
		}
		obs_data_release(mine);
	}
	k.manual.set(st);
	k.setRoles(roles);
	k.postToUi([ss] { SelectionService::get().setSettings(ss); });
	k.collectionLoaded = true;
	k.postToUi([] {
		emit Kit::get().events->protectionChanged();
		emit Kit::get().events->collectionChanged();
	});
}

} // namespace

void notify(const std::string &message)
{
	{
		std::lock_guard<std::mutex> lock(g_noticeMtx);
		g_lastNotice = message;
	}
	blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] %s", message.c_str());
	Kit &k = Kit::get();
	if (k.events)
		emit k.events->notice(QString::fromStdString(message));
}

std::string lastNotice()
{
	std::lock_guard<std::mutex> lock(g_noticeMtx);
	return g_lastNotice;
}

void registerFrontendHandlers()
{
	obs_frontend_add_event_callback(onEvent, nullptr);
	obs_frontend_add_save_callback(onSave, nullptr);
}

void unregisterFrontendHandlers()
{
	obs_frontend_remove_save_callback(onSave, nullptr);
	obs_frontend_remove_event_callback(onEvent, nullptr);
}

} // namespace pbk
