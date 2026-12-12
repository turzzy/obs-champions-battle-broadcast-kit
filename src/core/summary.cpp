#include "summary.hpp"
#include "i18n.hpp"

#include "text.hpp"

#include <algorithm>
#include <map>

namespace pbk {

bool isPublicMarkerKind(const std::string &kind)
{
	return kind == "manual" || kind == "match_start" || kind == "scene_changed";
}

std::string resolveLabel(const MarkerEntry &e)
{
	if (e.chapterLabel && !text::trim(*e.chapterLabel).empty())
		return *e.chapterLabel;
	if (e.sharedLabel && !text::trim(*e.sharedLabel).empty())
		return *e.sharedLabel;
	return e.label;
}

namespace {

int64_t floorDiv(int64_t a, int64_t b)
{
	int64_t q = a / b;
	if ((a % b != 0) && ((a < 0) != (b < 0)))
		--q;
	return q;
}

std::string fill(std::string pattern, const std::string &a, const std::string &b = {})
{
	auto put = [&](const char *key, const std::string &v) {
		const size_t at = pattern.find(key);
		if (at != std::string::npos)
			pattern.replace(at, 2, v);
	};
	put("%1", a);
	put("%2", b);
	return pattern;
}

std::string battleHeading(int number)
{
	return fill(tl("%1戦目"), std::to_string(number));
}

} // namespace

SummaryResult buildSummary(const SessionRow &session, const std::vector<MarkerEntry> &entries)
{
	SummaryResult out;
	const int64_t offsetMs = session.offsetSeconds * 1000;
	std::optional<int64_t> adjustedDuration;
	if (session.durationMs)
		adjustedDuration = *session.durationMs + offsetMs;

	std::vector<MarkerEntry> sorted = entries;
	std::stable_sort(sorted.begin(), sorted.end(), [](const MarkerEntry &a, const MarkerEntry &b) {
		return a.elapsedMs != b.elapsedMs ? a.elapsedMs < b.elapsedMs : a.sequence < b.sequence;
	});

	// second -> labels in order
	std::map<int64_t, std::vector<std::string>> bySecond;
	bySecond[0].push_back(session.kind == "stream" ? tl("配信開始") : tl("録画開始"));

	int battleNumber = 0;
	for (const auto &e : sorted) {
		if (e.undone)
			continue; // an undone result keeps its position but is not part of the summary
		const int64_t adjustedMs = e.elapsedMs + offsetMs;
		const bool pastEnd = adjustedDuration && adjustedMs >= *adjustedDuration;
		if (e.kind == "personal_result") {
			// Result positions have always been stored with chapter_included=0. Generate their headings here.
			if (adjustedMs >= 0 && !pastEnd) {
				bySecond[floorDiv(adjustedMs, 1000)].push_back(battleHeading(++battleNumber));
				out.hasTimestamps = true;
			}
			continue;
		}
		ChapterCandidate c;
		c.markerId = e.markerId;
		c.sequence = e.sequence;
		c.kind = e.kind;
		c.originalLabel = e.label;
		c.sharedLabel = e.sharedLabel;
		c.chapterLabel = e.chapterLabel;
		c.resolvedLabel = resolveLabel(e);
		c.elapsedMs = e.elapsedMs;
		c.adjustedMs = adjustedMs;
		c.included = e.included;
		c.publicKind = isPublicMarkerKind(e.kind);
		if (!c.publicKind)
			c.excludedReason = tl("進行ログのみ");
		else if (c.adjustedMs < 0)
			c.excludedReason = tl("補正後の時刻が0未満");
		else if (pastEnd)
			c.excludedReason = tl("補正後の動画長を超えています");
		else if (!c.included)
			c.excludedReason = tl("不採用");
		if (c.publicKind && c.excludedReason.empty()) {
			bySecond[floorDiv(c.adjustedMs, 1000)].push_back(c.resolvedLabel);
			out.hasTimestamps = true;
		}
		out.candidates.push_back(std::move(c));
	}

	std::vector<int64_t> starts;
	for (const auto &kv : bySecond) {
		std::string joined;
		for (const auto &l : kv.second) {
			if (!joined.empty())
				joined += " / ";
			joined += l;
		}
		out.lines.push_back(text::formatVideoTime(kv.first) + " " + joined);
		starts.push_back(kv.first);
	}

	// YouTube chapter conditions: 3+ lines, every chapter (including the last) 10 s or longer.
	if (session.kind == "recording" && session.layout.value_or("unknown") == "unknown") {
		out.isMemo = true;
		out.memoReason = tl("分割状況未確認の録画です（録画全体の通算時刻）");
	} else if (!adjustedDuration) {
		out.isMemo = true;
		out.memoReason = tl("動画の長さが不明です");
	} else if (starts.size() < 3) {
		out.isMemo = true;
		out.memoReason = tl("チャプターが3行未満です");
	} else {
		for (size_t i = 0; i < starts.size(); ++i) {
			int64_t end = (i + 1 < starts.size()) ? starts[i + 1] * 1000 : *adjustedDuration;
			if (end - starts[i] * 1000 < 10000) {
				out.isMemo = true;
				out.memoReason = i + 1 < starts.size() ? tl("10秒未満の章があります") : tl("最後の章が10秒未満です");
				break;
			}
		}
	}
	if (session.kind == "recording" && session.layout && *session.layout == "split")
		out.scopeNote = tl("録画全体（分割）：全ファイルを順に連結した版用の通算時刻");

	std::string body;
	for (const auto &l : out.lines)
		body += l + "\n";
	if (out.isMemo)
		out.chapterText = tl("時刻メモ（") + out.memoReason + tl("）\n") + body;
	else
		out.chapterText = body;
	if (!out.scopeNote.empty())
		out.chapterText = tl("【") + out.scopeNote + tl("】\n") + out.chapterText;

	// Description: program title/conditions, published cards and chapters. No scores, drafts or staff notes.
	std::string desc;
	if (!text::trim(session.titleSnapshot).empty())
		desc += text::trim(session.titleSnapshot) + "\n";
	if (!text::trim(session.conditionsSnapshot).empty())
		desc += text::trim(session.conditionsSnapshot) + "\n";
	std::vector<std::string> cards;
	for (const auto &e : sorted) {
		if (e.kind != "match_start")
			continue;
		auto d = json::Value::parse(e.detailsJson);
		std::string card = d ? text::matchTitle(d->str("round"), d->str("leftName"), d->str("rightName")) : e.label;
		if (std::find(cards.begin(), cards.end(), card) == cards.end())
			cards.push_back(card);
	}
	if (!cards.empty()) {
		if (!desc.empty())
			desc += "\n";
		desc += tl("対戦カード\n");
		for (const auto &c : cards)
			desc += tl("・") + c + "\n";
	}
	if (!desc.empty())
		desc += "\n";
	desc += out.isMemo ? tl("時刻メモ\n") : tl("チャプター\n");
	if (!out.scopeNote.empty())
		desc += tl("（") + out.scopeNote + tl("）\n");
	desc += body;
	out.descriptionText = desc;
	return out;
}

namespace {

const char *outcomeText(const std::string &key)
{
	return key == "win" ? tl("勝ち") : key == "draw" ? tl("引き分け") : tl("負け");
}

} // namespace

std::string recordShortText(int wins, int losses, int draws)
{
	std::string t = fill(tl("%1勝%2敗"), std::to_string(wins), std::to_string(losses));
	if (draws > 0)
		t += fill(tl("%1分"), std::to_string(draws));
	return t;
}

BattleText buildBattleText(const SessionRow &session, const std::vector<SessionResult> &results)
{
	BattleText out;
	const int64_t offsetMs = session.offsetSeconds * 1000;
	std::optional<int64_t> length;
	if (session.durationMs)
		length = *session.durationMs + offsetMs;
	std::vector<SessionResult> sorted = results;
	std::stable_sort(sorted.begin(), sorted.end(),
			 [](const SessionResult &a, const SessionResult &b) { return a.elapsedMs < b.elapsedMs; });
	std::vector<int64_t> starts; // seconds
	int64_t prevMs = 0;
	int n = 0, outside = 0;
	for (const auto &r : sorted) {
		const int64_t at = r.elapsedMs + offsetMs;
		if (at < 0 || (length && at >= *length)) {
			++outside;
			continue;
		}
		++n;
		const int64_t start = n == 1 ? 0 : floorDiv(prevMs, 1000);
		out.lines.push_back(text::formatVideoTime(start) + " " + battleHeading(n) + " " +
				    outcomeText(r.outcome) + tl("（") + recordShortText(r.winsAfter, r.lossesAfter, r.drawsAfter) +
				    tl("）"));
		starts.push_back(start);
		prevMs = at;
	}
	std::string outsideNote;
	if (outside > 0)
		outsideNote = fill(tl("動画の外になった勝敗 %1件は入れていません（時刻の補正を確認）"), std::to_string(outside));
	if (n == 0) {
		out.note = outsideNote.empty() ? tl("この動画で記録した勝敗はありません") : outsideNote;
		return out;
	}
	if (length && *length - prevMs >= 10000) {
		out.lines.push_back(text::formatVideoTime(floorDiv(prevMs, 1000)) + " " + tl("エンディング"));
		starts.push_back(floorDiv(prevMs, 1000));
	}
	for (const auto &l : out.lines)
		out.text += l + "\n";
	// The same YouTube conditions as the chapters.
	std::string why;
	if (!length) {
		why = tl("動画の長さが不明です");
	} else if (starts.size() < 3) {
		why = tl("チャプターが3行未満です");
	} else {
		for (size_t i = 0; i < starts.size(); ++i) {
			const int64_t end = i + 1 < starts.size() ? starts[i + 1] * 1000 : *length;
			if (end - starts[i] * 1000 < 10000) {
				why = tl("10秒未満の章があります");
				break;
			}
		}
	}
	out.chaptersOk = why.empty();
	if (!why.empty())
		out.note = tl("YouTube のチャプターにはなりません（") + why + tl("）。時刻の一覧としては貼れます");
	if (!outsideNote.empty())
		out.note += (out.note.empty() ? "" : "\n") + outsideNote;
	return out;
}

std::string buildCsv(const std::vector<MarkerEntry> &entries)
{
	std::vector<MarkerEntry> sorted = entries;
	std::stable_sort(sorted.begin(), sorted.end(), [](const MarkerEntry &a, const MarkerEntry &b) {
		return a.elapsedMs != b.elapsedMs ? a.elapsedMs < b.elapsedMs : a.sequence < b.sequence;
	});
	std::string csv = "elapsed_ms,event_type,title,match_id,score_before,score_after\r\n";
	for (const auto &e : sorted) {
		if (e.undone)
			continue;
		std::string before, after, type = e.kind;
		if (e.kind == "personal_result") {
			auto d = json::Value::parse(e.detailsJson);
			type = std::string("result_") + (d ? d->str("outcome") : std::string());
		}
		if (e.kind == "score_changed") {
			if (auto d = json::Value::parse(e.detailsJson)) {
				if (!d->str("operation").empty())
					type = d->str("operation");
				auto fmt = [](const json::Value *v) {
					if (!v || !v->isObject())
						return std::string();
					return std::to_string(v->integer("left")) + "-" + std::to_string(v->integer("right"));
				};
				before = fmt(d->find("before"));
				after = fmt(d->find("after"));
			}
		}
		csv += std::to_string(e.elapsedMs) + "," + text::csvCell(type, false) + "," +
		       text::csvCell(resolveLabel(e), true) + "," + text::csvCell(e.matchId.value_or(""), false) + "," +
		       text::csvCell(before, false) + "," + text::csvCell(after, false) + "\r\n";
	}
	return csv;
}

} // namespace pbk
