#include "commands.hpp"
#include "../core/i18n.hpp"

#include "integration.hpp"
#include "selection-service.hpp"
#include "kit.hpp"
#include "obs-util.hpp"
#include "overlays.hpp"

#include "../core/text.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QTimer>

#include <cstdlib>
#include <memory>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace pbk {

namespace {

TextInputProbe g_probe;

void protectionChanged()
{
	Kit::get().postToUi([] {
		emit Kit::get().events->protectionChanged();
		commands::scheduleCollectionSave();
	});
}

using ChapterFn = bool (*)(const char *);

ChapterFn resolveChapter()
{
	static ChapterFn fn = [] {
		void *p = nullptr;
#if defined(_WIN32)
		HMODULE mod = GetModuleHandleW(L"obs-frontend-api.dll");
		if (mod)
			p = reinterpret_cast<void *>(GetProcAddress(mod, "obs_frontend_recording_add_chapter"));
#else
		p = dlsym(RTLD_DEFAULT, "obs_frontend_recording_add_chapter");
#endif
		if (std::getenv("PBK_TEST_DISABLE_CHAPTER_API"))
			p = nullptr;
		return reinterpret_cast<ChapterFn>(p);
	}();
	return fn;
}

struct FrontendChapterPort : ChapterPort {
	bool available() override { return commands::chapterApiAvailable(); }
	bool addChapter(const std::string &name) override { return commands::addRecordingChapter(name.c_str()); }
};

std::string sessionLabel(const std::string &sessionId)
{
	Kit &k = Kit::get();
	if (k.outputs->activeSessionId(OutputKind::Stream).value_or("") == sessionId)
		return tl("配信");
	if (k.outputs->activeSessionId(OutputKind::Recording).value_or("") == sessionId)
		return tl("録画");
	return tl("出力");
}

// Program checks shared by the numeric hotkeys.
std::string programBlockReason(uint64_t capturedGeneration)
{
	Kit &k = Kit::get();
	if (k.transitioning.load() || transitionInProgress())
		return tl("シーン切替中");
	if (k.programGeneration.load() != capturedGeneration)
		return tl("本番シーンが変わったため実行しませんでした");
	return {};
}

std::string scoreText(const StationState &s)
{
	if (!s.current)
		return {};
	const MatchRow &m = *s.current;
	std::string t = m.leftName() + " " + std::to_string(m.leftScore()) + " - " + std::to_string(m.rightScore()) +
			" " + m.rightName();
	if (m.complete())
		t += tl("（セット終了）");
	return t;
}

void reportOp(const OpResult &r, const std::string &okText, const CommandDone &done)
{
	CommandResult c;
	c.ok = r.ok();
	c.message = r.ok() ? okText : (r.message.empty() ? errMessage(r.err) : r.message);
	if (done)
		done(c);
}

std::string hotkeyScoreBlock(uint64_t gen)
{
	std::string block = programBlockReason(gen);
	if (!block.empty())
		return block;
	StationState s = Kit::get().station();
	if (s.scoreSource != "local")
		return tl("大会ソフトで採点中");
	if (!s.current)
		return tl("放送中の対戦がありません");
	if (programIdsOfType(kScoreboardId).empty())
		return tl("本番に対象がありません");
	return {};
}

} // namespace

void setTextInputProbe(TextInputProbe probe)
{
	g_probe = std::move(probe);
}

bool textInputActive()
{
	return g_probe ? g_probe() : false;
}

namespace commands {

void clearLists()
{
	SelectionService::get().clearManual();
	protectionChanged();
}

void clearOppMarks()
{
	notify(SelectionService::get().clearOppMarks());
	protectionChanged();
}

void toggleOppMark(int index)
{
	notify(SelectionService::get().toggleOppMark(index));
	protectionChanged();
}

void toggleName()
{
	Kit::get().manual.toggleName();
	protectionChanged();
}

void toggleSelection()
{
	Kit::get().manual.toggleSelection();
	protectionChanged();
}

bool chapterApiAvailable()
{
	return resolveChapter() != nullptr;
}

bool addRecordingChapter(const char *name)
{
	ChapterFn fn = resolveChapter();
	return fn ? fn(name) : false;
}

void scheduleCollectionSave()
{
	static QTimer *timer = nullptr;
	if (!timer) {
		timer = new QTimer(Kit::get().events);
		timer->setSingleShot(true);
		timer->setInterval(1000);
		QObject::connect(timer, &QTimer::timeout, [] {
			if (Kit::get().collectionLoaded.load())
				obs_frontend_save();
		});
	}
	timer->start();
}

std::string formatPositions(const std::vector<PositionInput> &positions)
{
	std::string out;
	for (const auto &p : positions) {
		if (!out.empty())
			out += tl("／");
		out += sessionLabel(p.sessionId) + " " + text::formatElapsedMs(p.elapsedMs);
	}
	return out;
}

void marker(CommandDone done)
{
	Kit &k = Kit::get();
	auto positions = k.outputs->positionsNow();
	if (positions.empty()) {
		if (done)
			done({false, tl("配信・録画（一時停止中を除く）が稼働していないため記録できません")});
		return;
	}
	bool hadRecording = false;
	auto recId = k.outputs->activeSessionId(OutputKind::Recording);
	for (const auto &p : positions)
		hadRecording = hadRecording || (recId && p.sessionId == *recId);
	uint64_t epoch = k.outputs->recordingEpoch();
	std::string text = formatPositions(positions);
	k.db(
		[positions] {
			std::vector<PositionChoice> choices;
			for (const auto &p : positions)
				choices.push_back({p, true});
			Kit::get().sessions->addMarker("manual", tl("見どころ"), std::nullopt, json::Value::object(), choices);
		},
		[done, hadRecording, epoch, text](bool ok, const std::string &err) {
			Kit &k = Kit::get();
			FrontendChapterPort port;
			ChapterOutcome co = finishManualMarker(ok, hadRecording, epoch, k.outputs->recordingEpoch(),
							       k.outputs->recordingRunning(), port);
			CommandResult r;
			r.ok = ok;
			if (!ok) {
				r.message = tl("見どころを保存できませんでした：") + err;
			} else {
				r.message = tl("見どころを記録 ") + text;
				if (co == ChapterOutcome::Added)
					r.message += tl("　録画に章を追加");
				else if (co == ChapterOutcome::TimeOnly)
					r.message += tl("　時刻のみ保存");
				emit k.events->sessionsChanged();
			}
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] marker: %s", r.message.c_str());
			if (done)
				done(r);
		});
}

void counterSet(obs_source_t *counter, int value, CommandDone done)
{
	if (!counter) {
		if (done)
			done({false, tl("カウンターがありません")});
		return;
	}
	if (!counterValueValid(value)) {
		if (done)
			done({false, tl("0〜9999の整数を入力してください")});
		return;
	}
	CounterInfo c = readCounter(counter);
	c.value = value;
	writeCounter(counter, c);
	scheduleCollectionSave();
	if (done)
		done({true, (c.name.empty() ? std::string(tl("カウンター")) : c.name) + " " + std::to_string(c.value)});
}

void counterPlusSource(obs_source_t *counter, CommandDone done)
{
	if (!counter) {
		if (done)
			done({false, tl("カウンターがありません")});
		return;
	}
	CounterInfo c = readCounter(counter);
	auto next = counterIncrement(c.value);
	if (!next) {
		if (done)
			done({false, tl("上限の9999に達しています")});
		return;
	}
	counterSet(counter, *next, done);
}

void counterPlusProgram(uint64_t capturedGeneration, CommandDone done)
{
	std::string block = programBlockReason(capturedGeneration);
	if (!block.empty()) {
		if (done)
			done({false, block});
		return;
	}
	TargetDecision d = decideProgramTarget(programIdsOfType(kCounterId), Kit::get().transitioning.load());
	if (d.kind != TargetDecision::Kind::Ok) {
		if (done)
			done({false, d.reason});
		return;
	}
	obs_source_t *src = obs_get_source_by_uuid(d.id.c_str());
	counterPlusSource(src, done);
	obs_source_release(src);
}

void recordResult(const std::string &sourceUuid, Outcome outcome, const std::vector<PositionInput> &positions,
		  CommandDone done)
{
	if (sourceUuid.empty()) {
		if (done)
			done({false, tl("勝敗ソースがありません")});
		return;
	}
	Kit::get().record(
		sourceUuid,
		[sourceUuid, outcome, positions, card = captureBattleCard(outcome)](RecordStore &rs) {
			auto result = rs.add(sourceUuid, outcome, positions);
			if (result.ok && card)
				queueBattleCard(*card, result.state);
			return result;
		},
		[done](const RecordResult &r) {
			CommandResult c{r.ok, r.message};
			if (r.ok && !r.positions.empty())
				c.message += tl("　") + formatPositions(r.positions);
			else if (r.ok)
				c.message += tl("　（配信・録画停止中のためタイムスタンプなし）");
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] record: %s", c.message.c_str());
			if (done)
				done(c);
		});
}

void recordUndo(const std::string &sourceUuid, CommandDone done)
{
	if (sourceUuid.empty()) {
		if (done)
			done({false, tl("勝敗ソースがありません")});
		return;
	}
	Kit::get().record(
		sourceUuid, [sourceUuid](RecordStore &rs) { return rs.undo(sourceUuid); },
		[done](const RecordResult &r) {
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] record undo: %s", r.message.c_str());
			if (done)
				done({r.ok, r.message});
		});
}

void recordStart(const std::string &sourceUuid, CommandDone done)
{
	if (sourceUuid.empty()) {
		if (done)
			done({false, tl("勝敗ソースがありません")});
		return;
	}
	Kit::get().record(
		sourceUuid, [sourceUuid](RecordStore &rs) { return rs.startTally(sourceUuid); },
		[done](const RecordResult &r) {
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] record start: %s", r.message.c_str());
			if (done)
				done({r.ok, r.message});
		});
}

void recordSet(const std::string &sourceUuid, int wins, int losses, int draws, CommandDone done)
{
	if (sourceUuid.empty()) {
		if (done)
			done({false, tl("勝敗ソースがありません")});
		return;
	}
	Kit::get().record(
		sourceUuid, [sourceUuid, wins, losses, draws](RecordStore &rs) { return rs.set(sourceUuid, wins, losses, draws); },
		[done](const RecordResult &r) {
			blog(LOG_INFO, "[obs-champions-battle-broadcast-kit] record set: %s", r.message.c_str());
			if (done)
				done({r.ok, r.message});
		});
}

void recordFromHotkey(const std::string &op, uint64_t gen, const std::vector<PositionInput> &positions,
		      CommandDone done)
{
	std::string block = programBlockReason(gen);
	if (!block.empty()) {
		if (done)
			done({false, block});
		return;
	}
	// Only the single 勝敗 source visible in Program; none or several: nothing is recorded.
	TargetDecision d = decideProgramTarget(programIdsOfType(kRecordId), Kit::get().transitioning.load());
	if (d.kind != TargetDecision::Kind::Ok) {
		if (done)
			done({false, tl("今日の勝敗：") + d.reason});
		return;
	}
	if (op == "result-undo")
		recordUndo(d.id, done);
	else
		recordResult(d.id, op == "result-win" ? Outcome::Win : op == "result-draw" ? Outcome::Draw : Outcome::Loss,
			     positions, done);
}

void score(Side side, CommandDone done)
{
	Kit &k = Kit::get();
	StationState s = k.station();
	if (!s.current) {
		if (done)
			done({false, tl("放送中の対戦がありません")});
		return;
	}
	std::string mid = s.current->matchId;
	int64_t rev = s.current->revision;
	auto positions = k.outputs->positionsNow();
	k.tournament([side, mid, rev, positions](TournamentStore &ts) { return ts.increment(side, mid, rev, positions); },
		     [done](const OpResult &r) { reportOp(r, scoreText(r.state), done); });
}

void undoScore(CommandDone done)
{
	Kit &k = Kit::get();
	StationState s = k.station();
	if (!s.current) {
		if (done)
			done({false, tl("放送中の対戦がありません")});
		return;
	}
	std::string mid = s.current->matchId;
	int64_t rev = s.current->revision;
	auto positions = k.outputs->positionsNow();
	k.tournament([mid, rev, positions](TournamentStore &ts) { return ts.undoIncrement(mid, rev, positions); },
		     [done](const OpResult &r) { reportOp(r, tl("加点を取り消しました ") + scoreText(r.state), done); });
}

void scoreFromHotkey(Side side, uint64_t gen, CommandDone done)
{
	std::string block = hotkeyScoreBlock(gen);
	if (!block.empty()) {
		if (done)
			done({false, block});
		return;
	}
	score(side, done);
}

std::string scoreKeyBlock()
{
	return hotkeyScoreBlock(Kit::get().programGeneration.load());
}

void undoFromHotkey(uint64_t gen, CommandDone done)
{
	std::string block = hotkeyScoreBlock(gen);
	if (!block.empty()) {
		if (done)
			done({false, block});
		return;
	}
	undoScore(done);
}

} // namespace commands

} // namespace pbk
