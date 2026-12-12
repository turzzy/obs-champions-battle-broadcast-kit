#include "integration.hpp"

#include "commands.hpp"
#include "deck-keys.hpp"
#include "chat-source.hpp"
#include "selection-service.hpp"
#include "kit.hpp"
#include "obs-util.hpp"
#include "overlays.hpp"

#include "../core/json.hpp"
#include "../core/vendor_api.hpp"

#include "../../third_party/obs-websocket-api/obs-websocket-api.h"

#include <obs-module.h>

#include <QObject>


#include <atomic>
#include <cstdlib>
#include <functional>
#include <vector>
#include <string>

namespace pbk {

namespace {

const char *kRequests[] = {"SetNextMatch", "GetCurrentMatch", "SetScore"};

void applyJson(obs_data_t *response, const std::string &json)
{
	obs_data_t *resp = obs_data_create_from_json(json.c_str());
	if (resp) {
		obs_data_apply(response, resp);
		obs_data_release(resp);
	}
}

void onRequest(obs_data_t *request, obs_data_t *response, void *priv)
{
	const char *type = static_cast<const char *>(priv);
	const char *json = request ? obs_data_get_json(request) : "{}";
	VendorOutcome out = Kit::get().vendor(type, json ? json : "{}");
	applyJson(response, out.responseJson);
}

json::Value stateJson(const ManualState &s)
{
	json::Value v = json::Value::object();
	v.set("name", s.name);
	v.set("selection", s.selection);
	return v;
}

// Test hooks (only with PBK_TEST_HOOKS=1): read the dock's status and drive dock-only operations.
using TestFn = std::function<void(obs_data_t *req, obs_data_t *resp)>;

// Dock operations are queued to the UI thread and never waited for here: blocking an obs-websocket
// worker on the UI thread can deadlock with scene signals that obs-websocket broadcasts.
std::atomic<uint64_t> g_invokeSeq{0};
std::atomic<uint64_t> g_invokeDone{0};

void testStatus(obs_data_t *, obs_data_t *resp)
{
	applyJson(resp, protectionStatusJson());
	obs_data_set_int(resp, "invokeDone", static_cast<long long>(g_invokeDone.load()));
}

void testInvoke(obs_data_t *req, obs_data_t *resp)
{
	std::string action = obs_data_get_string(req, "action");
	std::string arg = obs_data_get_string(req, "arg");
	uint64_t seq = ++g_invokeSeq;
	Kit::get().postToUi([action, arg, seq] {
		if (!dockTestInvoke(action, arg))
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] test hook: unknown action %s", action.c_str());
		g_invokeDone = seq;
	});
	obs_data_set_bool(resp, "ok", true);
	obs_data_set_int(resp, "seq", static_cast<long long>(seq));
}

void testRequest(obs_data_t *req, obs_data_t *resp, void *priv)
{
	(*static_cast<TestFn *>(priv))(req, resp);
}

TestFn g_testStatus = testStatus;
TestFn g_testInvoke = testInvoke;

// Stream Deck keys (tools/streamdeck). Not part of the tournament API (schemaVersion 1): one state, one operation
// and one change notice, whatever keys there are (deck-keys.hpp).
const char *kDeckRequests[] = {"GetDeckKeys", "DeckKeyAction"};

// GetDeckKeys {size?: 72|144, knownImages?: n}: every key's state; the opponent's six images only when
// opponent.revision differs from knownImages.
void getDeckKeys(obs_data_t *req, obs_data_t *resp, void *)
{
	const int size = req ? static_cast<int>(obs_data_get_int(req, "size")) : 0;
	const long long known = req ? obs_data_get_int(req, "knownImages") : 0;
	applyJson(resp, deckKeys(size > 0 ? size : 144, known).dump());
}

// DeckKeyAction {action, slot?}: queued to the UI thread (never waited for here); the outcome comes back as the
// vendor event DeckKeyResult {seq, action, slot, accepted, message}.
std::atomic<long long> g_keySeq{0};

void deckKeyRequest(obs_data_t *req, obs_data_t *resp, void *)
{
	const std::string action = req ? obs_data_get_string(req, "action") : "";
	const int slot = req ? static_cast<int>(obs_data_get_int(req, "slot")) : 0;
	const long long seq = ++g_keySeq;
	obs_websocket_vendor vendor = static_cast<obs_websocket_vendor>(Kit::get().vendorHandle);
	const bool known = deckKeyAction(action, slot, [vendor, seq, action, slot](bool ok, const std::string &message) {
		if (!vendor || Kit::get().vendorHandle != vendor)
			return;
		obs_data_t *ev = obs_data_create();
		obs_data_set_int(ev, "seq", seq);
		obs_data_set_string(ev, "action", action.c_str());
		obs_data_set_int(ev, "slot", slot);
		obs_data_set_bool(ev, "accepted", ok);
		obs_data_set_string(ev, "message", message.c_str());
		obs_websocket_vendor_emit_event(vendor, "DeckKeyResult", ev);
		obs_data_release(ev);
	});
	obs_data_set_bool(resp, "ok", known);
	if (!known)
		obs_data_set_string(resp, "error", "unknown action or slot");
	else
		obs_data_set_int(resp, "seq", seq);
}

// DeckKeysChanged {revision}: tells connected Stream Deck plugins to ask GetDeckKeys again.
std::vector<QMetaObject::Connection> g_keysWatch;
long long g_keysEmitted = 0;

void keysMayHaveChanged(obs_websocket_vendor vendor)
{
	if (Kit::get().vendorHandle != vendor)
		return;
	const long long rev = deckKeysRevision();
	if (rev == g_keysEmitted)
		return;
	g_keysEmitted = rev;
	obs_data_t *ev = obs_data_create();
	obs_data_set_int(ev, "revision", rev);
	obs_websocket_vendor_emit_event(vendor, "DeckKeysChanged", ev);
	obs_data_release(ev);
}

void watchKeys(obs_websocket_vendor vendor)
{
	KitEvents *e = Kit::get().events;
	auto fn = [vendor] { keysMayHaveChanged(vendor); };
	g_keysWatch.push_back(QObject::connect(e, &KitEvents::protectionChanged, fn));
	g_keysWatch.push_back(QObject::connect(e, &KitEvents::stationChanged, fn));
	g_keysWatch.push_back(QObject::connect(e, &KitEvents::programChanged, fn));
	g_keysWatch.push_back(QObject::connect(e, &KitEvents::collectionChanged, fn));
	g_keysWatch.push_back(QObject::connect(e, &KitEvents::recordsChanged, fn));
}

} // namespace

std::string protectionStatusJson()
{
	Kit &k = Kit::get();
	ManualState requested = k.manual.get();
	uint64_t gen = k.manual.generation();
	bool switching = k.transitioning.load() || transitionInProgress();
	auto ids = programIdsOfType(kGameViewId);
	CheckSummary s = k.checks.summarize(gen, requested, ids, switching);
	json::Value v = json::Value::object();
	v.set("headline", s.headline);
	const char *kind = "no_target";
	switch (s.kind) {
	case CheckKind::Pending:
		kind = "pending";
		break;
	case CheckKind::Switching:
		kind = "switching";
		break;
	case CheckKind::Mixed:
		kind = "mixed";
		break;
	case CheckKind::Applied:
		kind = "applied";
		break;
	default:
		break;
	}
	v.set("kind", kind);
	v.set("requested", stateJson(requested));
	v.set("generation", static_cast<long long>(gen));
	if (s.shown)
		v.set("shown", stateJson(s.shown->state));
	// obs_data drops arrays of plain strings, so the reasons travel as one newline-separated string.
	std::string reasons;
	for (const auto &r : s.reasons)
		reasons += (reasons.empty() ? "" : "\n") + r;
	v.set("reasonsText", reasons);
	v.set("programGameViews", static_cast<long long>(ids.size()));
	v.set("collectionLoaded", k.collectionLoaded.load());
	v.set("clockText", challengeClockText());
	v.set("clockRunning", challengeClock().running);
	v.set("lastNotice", lastNotice());
	v.set("chapterApi", commands::chapterApiAvailable());
	v.set("dbReady", k.dbReady.load());
	v.set("dbError", k.dbError);
	json::Value counters = json::Value::array();
	for (const auto &ref : sourcesOfType(kCounterId)) {
		obs_source_t *src = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!src)
			continue;
		CounterInfo c = readCounter(src);
		json::Value cv = json::Value::object();
		cv.set("uuid", ref.uuid);
		cv.set("sourceName", ref.name);
		cv.set("name", c.name);
		cv.set("value", static_cast<long long>(c.value));
		counters.push(cv);
		obs_source_release(src);
	}
	v.set("counters", counters);
	json::Value records = json::Value::array();
	for (const auto &ref : sourcesOfType(kRecordId)) {
		auto rs = k.recordState(ref.uuid);
		json::Value rv = json::Value::object();
		rv.set("uuid", ref.uuid);
		rv.set("sourceName", ref.name);
		rv.set("loaded", rs.has_value());
		rv.set("open", rs && rs->tallyId.has_value());
		rv.set("text", rs ? rs->text() : std::string());
		rv.set("wins", static_cast<long long>(rs ? rs->wins : 0));
		rv.set("losses", static_cast<long long>(rs ? rs->losses : 0));
		rv.set("draws", static_cast<long long>(rs ? rs->draws : 0));
		rv.set("undo", rs && rs->undoAvailable);
		records.push(rv);
	}
	v.set("records", records);
	json::Value roles = json::Value::object();
	for (const auto &[uuid, role] : k.roles())
		roles.set(uuid, roleKey(role));
	v.set("roles", roles);
	json::Value chats = json::Value::array();
	for (const ChatInfo &ci : chatSources()) {
		json::Value c = json::Value::object();
		c.set("sourceName", ci.sourceName);
		c.set("input", ci.input);
		c.set("service", chat::serviceLabel(ci.kind));
		c.set("url", ci.url);
		c.set("state", ci.state);
		c.set("browserOk", ci.browserOk);
		chats.push(c);
	}
	v.set("chats", chats);
	SelectionStatus ss = SelectionService::get().status();
	json::Value sj = json::Value::object();
	sj.set("enabled", ss.enabled);
	sj.set("problem", ss.problem);
	sj.set("version", static_cast<long long>(ss.snap.version));
	sj.set("game", static_cast<long long>(ss.snap.gameGen));
	sj.set("controlGen", static_cast<long long>(SelectionService::get().tracker().controlGeneration()));
	sj.set("inPreview", ss.snap.inPreview);
	sj.set("own", sel::ownStateLabel(ss.snap.own_state));
	sj.set("oppReady", static_cast<bool>(ss.snap.opp));
	sj.set("ownReady", static_cast<bool>(ss.snap.own));
	sj.set("perPlayer", ss.perPlayer);
	sj.set("bothSix", SelectionService::get().settings().bothSix); // 読み取り方：大会
	// 相手の選出の印 in order, "1,4,0" (obs_data keeps no arrays of plain numbers).
	std::string marks;
	for (int i : SelectionService::get().oppMarks(ss.snap))
		marks += (marks.empty() ? "" : ",") + std::to_string(i);
	sj.set("oppMarks", marks);
	sj.set("ownIcons", static_cast<long long>(ss.snap.ownIcons));
	sj.set("oppIcons", static_cast<long long>(ss.snap.opp ? (ss.snap.oppIcons > 0 && ss.snap.oppIcons < 6 ? ss.snap.oppIcons : 6) : 0));
	// The chosen ones at the front of each list (0: not confirmed; the rest follow in team order).
	sj.set("ownChosen", static_cast<long long>(ss.snap.own ? ss.snap.ownChosen : 0));
	sj.set("oppChosen", static_cast<long long>(ss.snap.opp ? ss.snap.oppChosen : 0));
	sj.set("picks", static_cast<long long>(ss.snap.picks)); // 3: single battle, 4: double battle
	sj.set("leftState", sel::ownStateLabel(ss.leftState));
	sj.set("rightState", sel::ownStateLabel(ss.rightState));
	sj.set("suppressed", ss.snap.suppressed);
	sj.set("reason", ss.snap.reason);
	sj.set("oppDrawn", ss.oppDrawn);
	sj.set("ownDrawn", ss.ownDrawn);
	v.set("selection", sj);
	return v.dump();
}

void registerVendor()
{
	obs_websocket_vendor vendor = obs_websocket_register_vendor(kVendorName);
	if (!vendor) {
		blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] obs-websocket is not available; external API disabled");
		return;
	}
	for (const char *type : kRequests) {
		if (!obs_websocket_vendor_register_request(vendor, type, onRequest, const_cast<char *>(type)))
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] failed to register vendor request %s", type);
	}
	const char *hooks = std::getenv("PBK_TEST_HOOKS");
	if (hooks && std::string(hooks) == "1") {
		obs_websocket_vendor_register_request(vendor, "TestGetStatus", testRequest, &g_testStatus);
		obs_websocket_vendor_register_request(vendor, "TestInvoke", testRequest, &g_testInvoke);
		blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] test hooks enabled (PBK_TEST_HOOKS=1)");
	}
	for (const char *type : kDeckRequests) {
		obs_websocket_request_callback_function cb = std::string(type) == "GetDeckKeys" ? getDeckKeys : deckKeyRequest;
		if (!obs_websocket_vendor_register_request(vendor, type, cb, nullptr))
			blog(LOG_WARNING, "[obs-champions-battle-broadcast-kit] failed to register vendor request %s", type);
	}
	Kit::get().vendorHandle = vendor;
	watchKeys(vendor);
	blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] obs-websocket vendor registered (schemaVersion %d)", kApiSchemaVersion);
}

void unregisterVendor()
{
	obs_websocket_vendor vendor = static_cast<obs_websocket_vendor>(Kit::get().vendorHandle);
	Kit::get().vendorHandle = nullptr;
	for (const auto &c : g_keysWatch)
		QObject::disconnect(c);
	g_keysWatch.clear();
	if (!vendor)
		return;
	for (const char *type : kRequests)
		obs_websocket_vendor_unregister_request(vendor, type);
	for (const char *type : kDeckRequests)
		obs_websocket_vendor_unregister_request(vendor, type);
	obs_websocket_vendor_unregister_request(vendor, "TestGetStatus");
	obs_websocket_vendor_unregister_request(vendor, "TestInvoke");
}

} // namespace pbk
