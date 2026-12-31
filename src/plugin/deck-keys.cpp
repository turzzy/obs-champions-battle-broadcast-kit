#include "deck-keys.hpp"
#include "../core/i18n.hpp"

#include "commands.hpp"
#include "game-view.hpp"
#include "integration.hpp"
#include "kit.hpp"
#include "obs-util.hpp"
#include "overlays.hpp"
#include "selection-service.hpp"
#include "theme.hpp"
#include "ui/dock.hpp"

#include <obs.h>

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QImage>
#include <QPainter>

#include <algorithm>
#include <array>
#include <map>
#include <mutex>

namespace pbk {

namespace {

// ------------------------------------------------------------------------------------------- 相手の選出 (opponent)
const QColor kBack(20, 26, 36);
const QColor kMuted(154, 163, 174);

struct Opponent {
	bool available = false;
	std::string reason;          // why the keys cannot mark now (shown on them, a few words)
	std::string detail;          // the dock's full reason when `reason` is shortened
	int picks = 3;               // 3: single battle, 4: double battle
	std::array<int, 6> mark{};   // 0, or the order marked (1..picks)
	int marked = 0;
	bool complete = false;       // as many marked as are chosen: the rest are dimmed, as on stream
	std::string imageState;      // what the images depend on
	sel::Snapshot snap;
};

Opponent opponent()
{
	SelectionService &svc = SelectionService::get();
	const SelectionStatus st = svc.status();
	Opponent o;
	o.snap = st.snap;
	o.picks = st.snap.picks;
	if (!st.enabled)
		o.reason = tl("選出一覧の自動表示がオフです");
	else if (!st.problem.empty())
		o.reason = st.problem;
	else if (st.perPlayer)
		o.reason = tl("右の選手の画面から自動で出ます");
	else if (st.snap.suppressed)
		o.reason = tl("一覧を消去中");
	else if (!st.snap.opp)
		o.reason = tl("見せ合い待ち");
	// A key has room for about three short lines: a longer reason is said shortly there, in full in the dock
	// (and in `detail`).
	if (QString::fromStdString(o.reason).size() > 20) {
		o.detail = o.reason;
		o.reason = tl("今は使えません（ドック参照）");
	}
	o.available = o.reason.empty();
	if (o.available) {
		const std::vector<int> marks = svc.oppMarks(st.snap);
		for (size_t i = 0; i < marks.size(); ++i)
			if (marks[i] >= 0 && marks[i] < 6)
				o.mark[size_t(marks[i])] = int(i) + 1;
		o.marked = int(marks.size());
		o.complete = o.marked > 0 && o.marked >= o.picks;
	}
	o.imageState = std::to_string(st.snap.version) + "|" + o.reason + "|" + std::to_string(o.picks) +
		       "|mega=" + std::to_string(st.snap.oppMega) + (o.complete ? "|c" : "|-") + (english() ? "|en" : "|ja");
	for (int m : o.mark)
		o.imageState += "," + std::to_string(m);
	return o;
}

// One key: the icon as cut from the Team Preview with rounded corners, the same frame and order label as on stream
// (theme::paintPickMark), the rest dimmed once all are marked (theme::paintListVeil), and which of the six it is.
QImage keyImage(const QImage &cell, int size, int slot, int mark, bool complete, const std::string &reason)
{
	QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
	img.fill(kBack);
	QPainter g(&img);
	g.setRenderHint(QPainter::Antialiasing);
	g.setRenderHint(QPainter::SmoothPixmapTransform);
	const double u = size / 72.0;
	QFont f = g.font();
	f.setBold(true);
	if (cell.isNull()) {
		// Nothing to mark: the key says which icon it is and why it is empty.
		f.setPixelSize(int(22 * u));
		g.setFont(f);
		g.setPen(kMuted);
		g.drawText(QRectF(0, 6 * u, size, 30 * u), Qt::AlignCenter, QString::number(slot + 1));
		f.setBold(false);
		f.setPixelSize(int(9 * u));
		g.setFont(f);
		g.drawText(QRectF(4 * u, 36 * u, size - 8 * u, 32 * u), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
			   QString::fromStdString(reason));
		return img;
	}
	QImage icon = cell.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	{
		QPainter pt(&icon);
		if (complete && mark == 0)
			pt.drawImage(0, 0, theme::paintListVeil(icon.width(), icon.height()));
		else if (mark > 0)
			pt.drawImage(0, 0, theme::paintPickMark(icon.width(), icon.height(), mark, 0.42));
	}
	const QSizeF room(size - 4 * u, size - 14 * u);
	const QSizeF fit = QSizeF(icon.size()).scaled(room, Qt::KeepAspectRatio);
	g.drawImage(QRectF((size - fit.width()) / 2, (size - 10 * u - fit.height()) / 2, fit.width(), fit.height()), icon);
	f.setPixelSize(int(10 * u));
	g.setFont(f);
	g.setPen(kMuted);
	g.drawText(QRectF(0, size - 13 * u, size - 6 * u, 12 * u), Qt::AlignRight | Qt::AlignVCenter,
		   QString::number(slot + 1));
	return img;
}

std::string dataUrl(const QImage &img)
{
	QByteArray bytes;
	QBuffer buf(&bytes);
	buf.open(QIODevice::WriteOnly);
	img.save(&buf, "PNG");
	return "data:image/png;base64," + bytes.toBase64().toStdString();
}

std::mutex g_mtx;
std::string g_imageState;
long long g_imageRevision = 0;
std::map<int, std::vector<std::string>> g_images; // per size, for g_imageState

long long imageRevision(const Opponent &o)
{
	std::lock_guard<std::mutex> lock(g_mtx);
	if (o.imageState != g_imageState) {
		g_imageState = o.imageState;
		++g_imageRevision;
		g_images.clear();
	}
	return g_imageRevision;
}

std::vector<std::string> images(const Opponent &o, int size)
{
	{
		std::lock_guard<std::mutex> lock(g_mtx);
		auto it = g_images.find(size);
		if (it != g_images.end() && o.imageState == g_imageState)
			return it->second;
	}
	// The cells as the dock cuts them (Dock::refreshOppMarks).
	std::array<QImage, 6> cells;
	if (o.available && o.snap.opp) {
		const sel::Image &img = *o.snap.opp;
		const sel::Profile &p = sel::championsSingleProfile();
		const int cellW = o.snap.oppCellW > 0 ? o.snap.oppCellW : p.oppCellW;
		const QImage strip(img.rgba.data(), img.w, img.h, img.w * 4, QImage::Format_RGBA8888);
		const QImage rounded = theme::roundListCells(strip, cellW, p.gap);
		for (int i = 0; i < 6; ++i) {
			const int x = i * (cellW + p.gap);
			if (x < img.w)
				cells[size_t(i)] = rounded.copy(x, 0, std::min(cellW, img.w - x), img.h);
		}
	}
	std::vector<std::string> out;
	for (int i = 0; i < 6; ++i)
		out.push_back(dataUrl(keyImage(cells[size_t(i)], size, i, o.mark[size_t(i)], o.complete, o.reason)));
	std::lock_guard<std::mutex> lock(g_mtx);
	if (o.imageState == g_imageState)
		g_images[size] = out;
	return out;
}

// ----------------------------------------------------------------------------------------------------- 大会
json::Value tournament()
{
	Kit &k = Kit::get();
	const StationState s = k.station();
	json::Value v = json::Value::object();
	const bool db = k.dbReady.load();
	v.set("scoreSource", s.scoreSource);
	// Why +1 cannot be pressed now (the same checks as the hotkeys), empty when it can.
	std::string block = !db ? std::string(tl("記録ファイルを開けません")) : commands::scoreKeyBlock();
	if (block.empty() && s.current && s.current->complete())
		block = tl("決着");
	v.set("scoreBlock", block);
	v.set("hasCurrent", s.current.has_value());
	if (s.current) {
		const MatchRow &m = *s.current;
		v.set("left", m.leftName());
		v.set("right", m.rightName());
		v.set("leftScore", static_cast<long long>(m.leftScore()));
		v.set("rightScore", static_cast<long long>(m.rightScore()));
		v.set("round", m.round);
		v.set("format", m.format);
		v.set("complete", m.complete());
	}
	v.set("undo", db && s.scoreSource == "local" && s.current.has_value() && s.undoAvailable);
	const DraftFields &d = s.draft.fields;
	v.set("draftLeft", d.left);
	v.set("draftRight", d.right);
	v.set("draftRound", d.round);
	v.set("draftFormat", d.format);
	v.set("draftReady", db && !d.left.empty() && !d.right.empty());
	// 配信に使う映像, as the dock's three buttons: usable when any 公開用ゲーム映像 has that input, on when any of
	// them puts it on air.
	std::array<bool, 3> set{false, false, false}, on{false, false, false};
	for (const auto &ref : sourcesOfType(kGameViewId)) {
		obs_source_t *gv = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!gv)
			continue;
		GameViewInfo info = readGameView(gv);
		obs_source_release(gv);
		for (size_t i = 0; i < 3; ++i)
			set[i] = set[i] || info.feedSet(static_cast<Feed>(i));
		on[static_cast<size_t>(info.feed)] = true;
	}
	json::Value feeds = json::Value::array();
	for (size_t i = 0; i < 3; ++i) {
		json::Value f = json::Value::object();
		f.set("feed", feedKey(static_cast<Feed>(i)));
		f.set("set", set[i]);
		f.set("on", set[i] && on[i]);
		feeds.push(f);
	}
	v.set("feeds", feeds);
	return v;
}

// ------------------------------------------------------------------------------------------------- 個人配信
// The source a Program-wide key works on (the same choice as the hotkeys): its uuid, or why there is none.
std::string programTarget(const char *kind, std::string *why)
{
	const TargetDecision d = decideProgramTarget(programIdsOfType(kind), Kit::get().transitioning.load());
	if (d.kind == TargetDecision::Kind::Ok)
		return d.id;
	*why = d.reason;
	return {};
}

// 隠す範囲 of every 公開用ゲーム映像: "full", "fixed", "mixed" or "".
std::string coverScope()
{
	bool full = false, fixed = false;
	for (const auto &ref : sourcesOfType(kGameViewId)) {
		obs_source_t *gv = obs_get_source_by_uuid(ref.uuid.c_str());
		if (!gv)
			continue;
		(readGameView(gv).scope == SelectionScope::Fixed ? fixed : full) = true;
		obs_source_release(gv);
	}
	return full && fixed ? "mixed" : full ? "full" : fixed ? "fixed" : "";
}

json::Value personal()
{
	Kit &k = Kit::get();
	json::Value v = json::Value::object();
	const ManualState m = k.manual.get();
	v.set("nameMask", m.name);
	v.set("selectionCover", m.selection);
	// 隠す範囲 of the 公開用ゲーム映像 as set in OBS (the dock's 設定・テスト): "full", "fixed", "mixed" (they differ)
	// or "" (none). The key only shows it.
	v.set("selectionScope", coverScope());
	// 見どころ: while streaming or recording (not paused).
	const bool live = !k.outputs->positionsNow().empty();
	v.set("markerReady", live);
	v.set("recording", k.outputs->recordingRunning());
	// カウンターを加算: the counter in Program.
	json::Value counter = json::Value::object();
	std::string why;
	const std::string cid = programTarget(kCounterId, &why);
	counter.set("available", !cid.empty());
	if (!cid.empty()) {
		obs_source_t *src = obs_get_source_by_uuid(cid.c_str());
		if (src) {
			const CounterInfo c = readCounter(src);
			counter.set("name", c.name);
			counter.set("value", static_cast<long long>(c.value));
			obs_source_release(src);
		}
	} else {
		counter.set("reason", why);
	}
	v.set("counter", counter);
	// 今日の勝敗: the 勝敗 source in Program.
	json::Value record = json::Value::object();
	why.clear();
	const std::string rid = k.dbReady.load() ? programTarget(kRecordId, &why) : std::string();
	if (!k.dbReady.load())
		why = tl("記録ファイルを開けません");
	std::optional<RecordState> rs;
	if (!rid.empty()) {
		rs = k.recordState(rid);
		if (!rs)
			k.loadRecord(rid); // read once; recordsChanged follows
	}
	const bool open = rs && rs->tallyId;
	record.set("available", open);
	if (open) {
		record.set("wins", static_cast<long long>(rs->wins));
		record.set("losses", static_cast<long long>(rs->losses));
		record.set("draws", static_cast<long long>(rs->draws));
		record.set("text", rs->text());
		record.set("undo", rs->undoAvailable);
	} else {
		record.set("reason", !rid.empty() ? std::string(tl("集計前")) : why);
	}
	v.set("record", record);
	// 一覧を消去: cleared until the next Team Preview.
	v.set("listsCleared", SelectionService::get().lists().suppressed);
	return v;
}

json::Value opponentJson(const Opponent &o, long long rev)
{
	json::Value v = json::Value::object();
	v.set("revision", rev);
	v.set("available", o.available);
	v.set("reason", o.reason);
	v.set("detail", o.detail);
	v.set("picks", static_cast<long long>(o.picks));
	v.set("marked", static_cast<long long>(o.marked));
	v.set("complete", o.complete);
	return v;
}

json::Value state(const Opponent &o, long long rev)
{
	json::Value v = json::Value::object();
	v.set("opponent", opponentJson(o, rev));
	v.set("tournament", tournament());
	v.set("personal", personal());
	return v;
}

long long hashOf(const json::Value &v)
{
	return static_cast<long long>(std::hash<std::string>{}(v.dump()) & 0x7FFFFFFFFFFFll);
}

} // namespace

long long deckKeysRevision()
{
	const Opponent o = opponent();
	return hashOf(state(o, imageRevision(o)));
}

json::Value deckKeys(int size, long long knownImages)
{
	size = size <= 72 ? 72 : 144;
	const Opponent o = opponent();
	const long long rev = imageRevision(o);
	json::Value v = state(o, rev);
	const long long revision = hashOf(v);
	// The six keys, with images only when the Stream Deck plugin does not have these yet. obs_data drops arrays
	// of plain strings, so one object per key.
	json::Value keyList = json::Value::array();
	const bool withImages = rev != knownImages;
	const std::vector<std::string> imgs = withImages ? images(o, size) : std::vector<std::string>();
	for (int i = 0; i < 6; ++i) {
		json::Value s = json::Value::object();
		s.set("slot", static_cast<long long>(i + 1));
		s.set("mark", static_cast<long long>(o.mark[size_t(i)]));
		if (withImages)
			s.set("image", imgs[size_t(i)]);
		keyList.push(s);
	}
	json::Value opp = opponentJson(o, rev);
	opp.set("slots", keyList);
	opp.set("images", withImages);
	v.set("opponent", opp);
	v.set("revision", revision);
	v.set("ok", true);
	return v;
}

bool deckKeyAction(const std::string &action, int slot, std::function<void(bool, const std::string &)> done)
{
	static const char *known[] = {"opp-mark",	"opp-clear",	"score-left",	   "score-right",  "undo",
				      "next",		"feed-player", "feed-player2",	   "feed-spectator", "name-mask",
				      "selection-cover", "marker",	"counter-plus",	   "clear-lists",  "result-win",
				      "result-loss",	"result-draw", "result-undo"};
	bool ok = false;
	for (const char *a : known)
		ok = ok || action == a;
	if (!ok || (action == "opp-mark" && (slot < 1 || slot > 6)))
		return false;
	Kit &k = Kit::get();
	// Program is taken at the press, as for the hotkeys: a scene switch in between cancels the score. So are the
	// output positions of a win or loss.
	const uint64_t gen = k.programGeneration.load();
	const std::vector<PositionInput> positions =
		action == "result-win" || action == "result-loss" || action == "result-draw" ? k.outputs->positionsNow()
											      : std::vector<PositionInput>{};
	k.postToUi([action, slot, gen, positions, done] {
		auto report = [done](const CommandResult &r) {
			notify(r.message);
			done(r.ok, r.message);
		};
		if (action == "opp-mark" || action == "opp-clear") {
			// The same as the dock's mark buttons and the hotkeys (commands::toggleOppMark / clearOppMarks), with
			// the outcome: accepted when the marks changed.
			SelectionService &svc = SelectionService::get();
			const std::vector<int> before = svc.oppMarks(svc.lists());
			const std::string msg = action == "opp-mark" ? svc.toggleOppMark(slot - 1) : svc.clearOppMarks();
			const bool changed = svc.oppMarks(svc.lists()) != before;
			notify(msg);
			emit Kit::get().events->protectionChanged();
			done(changed, msg);
		} else if (action == "name-mask" || action == "selection-cover") {
			// The same as the dock's toggles and the hotkeys.
			const bool name = action == "name-mask";
			if (name)
				commands::toggleName();
			else
				commands::toggleSelection();
			const ManualState m = Kit::get().manual.get();
			const bool on = name ? m.name : m.selection;
			const std::string msg = std::string(name ? tl("名前モザイク") : tl("選択カバー")) +
						(on ? tl("：オン") : tl("：オフ"));
			notify(msg);
			done(true, msg);
		} else if (action == "clear-lists") {
			commands::clearLists();
			notify(tl("一覧を消去しました（次の見せ合いまで出しません）"));
			done(true, std::string());
		} else if (action == "marker") {
			commands::marker(report);
		} else if (action == "counter-plus") {
			commands::counterPlusProgram(gen, report);
		} else if (action == "result-win" || action == "result-loss" || action == "result-draw" || action == "result-undo") {
			commands::recordFromHotkey(action, gen, positions, report);
		} else if (action == "score-left" || action == "score-right") {
			commands::scoreFromHotkey(action == "score-left" ? Side::Left : Side::Right, gen, report);
		} else if (action == "undo") {
			commands::undoFromHotkey(gen, report);
		} else {
			Dock *dock = Dock::instance();
			TournamentTab *t = dock ? dock->tournament() : nullptr;
			if (!t) {
				done(false, tl("ドックがありません"));
			} else if (action == "next") {
				t->startNextFromKey(done);
			} else {
				const int feed = action == "feed-player2" ? 1 : action == "feed-spectator" ? 2 : 0;
				std::string why;
				if (t->setFeedFromKey(feed, &why))
					done(true, std::string());
				else {
					notify(why);
					done(false, why);
				}
			}
		}
	});
	return true;
}

} // namespace pbk
