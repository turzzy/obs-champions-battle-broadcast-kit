#include "integration.hpp"
#include "../core/i18n.hpp"

#include "commands.hpp"
#include "kit.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/config-file.h>

#include <array>
#include <string>

namespace pbk {

namespace {

struct HotkeyDef {
	const char *suffix;
	const char *label;
};

// v0.10.1 keys first (internal names and saved bindings unchanged), then the v0.11 key, then 今日の勝敗.
// The full cover keys (cover / resume-auto) were removed with the full cover (FB-40). Then 相手の選出 (FB-42) and
// clearing its marks (FB-47, for the Stream Deck plugin as well).
const std::array<HotkeyDef, 19> kHotkeys = {{ // i18n: table (labels are translated where they are shown)
	{"toggle-name-mask", "名前モザイクを切り替え"},
	{"toggle-selection-cover", "選択カバーを切り替え"},
	{"marker", "見どころを記録"},
	{"counter-plus", "カウンターを加算"},
	{"score-left", "左に加点"},
	{"score-right", "右に加点"},
	{"undo-score", "直前の加点を取り消す"},
	{"clear-lists", "一覧を消去"},
	{"result-win", "勝ち"},
	{"result-loss", "負け"},
	{"result-draw", "引き分け"},
	{"result-undo", "直前を戻す"},
	{"opp-pick-1", "相手の選出（左から1番目）"},
	{"opp-pick-2", "相手の選出（左から2番目）"},
	{"opp-pick-3", "相手の選出（左から3番目）"},
	{"opp-pick-4", "相手の選出（左から4番目）"},
	{"opp-pick-5", "相手の選出（左から5番目）"},
	{"opp-pick-6", "相手の選出（左から6番目）"},
	{"opp-pick-clear", "相手の選出の印を消す"},
}};
constexpr size_t kV0101Keys = 7; // toggle-name-mask .. undo-score keep the v0.10.1 label form

std::array<obs_hotkey_id, kHotkeys.size()> g_ids;
bool g_registered = false;
constexpr const char *kSection = "ChampionsBattleBroadcastKit";
constexpr const char *kLegacySection = "PokemonBroadcastKit"; // profiles saved before the rename (v0.11 and earlier)
constexpr const char *kKey = "Hotkeys";

void bindingsChanged(void *, calldata_t *cd)
{
	auto *hk = static_cast<obs_hotkey_t *>(calldata_ptr(cd, "key"));
	if (!hk)
		return;
	const char *name = obs_hotkey_get_name(hk);
	if (!name || std::string(name).rfind("obs-champions-battle-broadcast-kit.", 0) != 0)
		return;
	Kit::get().postToUi([] { saveHotkeyBindings(); });
}

void onHotkey(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	const auto *def = static_cast<const HotkeyDef *>(data);
	const std::string op = def->suffix;
	Kit &kit = Kit::get();
	KeyGate::Decision d = kit.keys.onKey(op, pressed, textInputActive());
	if (d == KeyGate::Decision::Ignore)
		return;
	if (d == KeyGate::Decision::Suppressed) {
		std::string label = tl(def->label);
		kit.postToUi([label] { notify(tl("文字入力中のため「") + label + tl("」を実行しませんでした")); });
		return;
	}
	// Protection keys act immediately on this thread; the next render reads the new state.
	if (op == "toggle-name-mask") {
		commands::toggleName();
		return;
	}
	if (op == "toggle-selection-cover") {
		commands::toggleSelection();
		return;
	}
	if (op == "clear-lists") {
		commands::clearLists();
		return;
	}
	if (op == "opp-pick-clear") {
		kit.postToUi([] { commands::clearOppMarks(); });
		return;
	}
	if (op.rfind("opp-pick-", 0) == 0) {
		const int index = op.back() - '1';
		kit.postToUi([index] { commands::toggleOppMark(index); });
		return;
	}
	const uint64_t gen = kit.programGeneration.load();
	auto report = [](const CommandResult &r) { notify(r.message); };
	if (op == "result-win" || op == "result-loss" || op == "result-draw" || op == "result-undo") {
		// The output positions are taken at the key press, before the UI thread runs the command.
		auto positions = op == "result-undo" ? std::vector<PositionInput>{} : kit.outputs->positionsNow();
		kit.postToUi([op, gen, positions, report] { commands::recordFromHotkey(op, gen, positions, report); });
	} else if (op == "marker") {
		kit.postToUi([report] { commands::marker(report); });
	} else if (op == "counter-plus") {
		kit.postToUi([gen, report] { commands::counterPlusProgram(gen, report); });
	} else if (op == "score-left") {
		kit.postToUi([gen, report] { commands::scoreFromHotkey(Side::Left, gen, report); });
	} else if (op == "score-right") {
		kit.postToUi([gen, report] { commands::scoreFromHotkey(Side::Right, gen, report); });
	} else if (op == "undo-score") {
		kit.postToUi([gen, report] { commands::undoFromHotkey(gen, report); });
	}
}

} // namespace

void registerHotkeys()
{
	if (g_registered)
		return;
	for (size_t i = 0; i < kHotkeys.size(); ++i) {
		std::string name = std::string("obs-champions-battle-broadcast-kit.") + kHotkeys[i].suffix;
		// The v0.10.1 labels stay as they were; later keys use the label given in the screen specification.
		std::string desc = std::string(i < kV0101Keys ? tl("対戦配信 ") : tl("対戦配信：")) + tl(kHotkeys[i].label);
		g_ids[i] = obs_hotkey_register_frontend(name.c_str(), desc.c_str(), onHotkey,
							const_cast<HotkeyDef *>(&kHotkeys[i]));
	}
	g_registered = true;
	loadHotkeyBindings();
	signal_handler_connect(obs_get_signal_handler(), "hotkey_bindings_changed", bindingsChanged, nullptr);
}

void loadHotkeyBindings()
{
	if (!g_registered)
		return;
	Kit::get().keys.reset();
	config_t *cfg = obs_frontend_get_profile_config();
	const char *json = cfg ? config_get_string(cfg, kSection, kKey) : nullptr;
	if (cfg && (!json || !*json))
		json = config_get_string(cfg, kLegacySection, kKey);
	obs_data_t *all = json && *json ? obs_data_create_from_json(json) : obs_data_create();
	if (!all)
		all = obs_data_create();
	for (size_t i = 0; i < kHotkeys.size(); ++i) {
		obs_data_array_t *arr = obs_data_get_array(all, kHotkeys[i].suffix);
		if (!arr)
			arr = obs_data_array_create(); // unbound stays unbound
		obs_hotkey_load(g_ids[i], arr);
		obs_data_array_release(arr);
	}
	obs_data_release(all);
}

void saveHotkeyBindings()
{
	if (!g_registered)
		return;
	config_t *cfg = obs_frontend_get_profile_config();
	if (!cfg)
		return;
	obs_data_t *all = obs_data_create();
	for (size_t i = 0; i < kHotkeys.size(); ++i) {
		obs_data_array_t *arr = obs_hotkey_save(g_ids[i]);
		obs_data_set_array(all, kHotkeys[i].suffix, arr);
		obs_data_array_release(arr);
	}
	config_set_string(cfg, kSection, kKey, obs_data_get_json(all));
	config_save_safe(cfg, "tmp", nullptr);
	obs_data_release(all);
}

bool injectHotkey(const std::string &suffix, bool pressed)
{
	if (!g_registered)
		return false;
	for (size_t i = 0; i < kHotkeys.size(); ++i) {
		if (suffix == kHotkeys[i].suffix) {
			obs_hotkey_trigger_routed_callback(g_ids[i], pressed);
			return true;
		}
	}
	return false;
}

void unregisterHotkeys()
{
	if (!g_registered)
		return;
	signal_handler_disconnect(obs_get_signal_handler(), "hotkey_bindings_changed", bindingsChanged, nullptr);
	for (obs_hotkey_id id : g_ids)
		obs_hotkey_unregister(id);
	g_registered = false;
}

} // namespace pbk
