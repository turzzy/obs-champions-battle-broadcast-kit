#include "selection-service.hpp"
#include "../core/opponent.hpp"
#include "theme.hpp"
#include "../core/i18n.hpp"

#include "game-view.hpp"
#include "kit.hpp"
#include "obs-util.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QColor>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cstring>

namespace pbk {

namespace {

constexpr uint64_t kIntervalNs = 150ull * 1000 * 1000; // about 6.7 analysed frames per second
constexpr uint32_t kMaxWidth = 1920;

// Bake the badge into a display-only copy shared by the dock, stream and history.
std::shared_ptr<const sel::Image> megaStrip(const sel::Image &preview, int slot, const sel::Image *icon)
{
	const auto &p = sel::championsSingleProfile();
	auto out = std::make_shared<sel::Image>(preview);
	if (icon)
		sel::blendMegaIcon(*out, slot, *icon);
	QImage strip(out->rgba.data(), out->w, out->h, out->w * 4, QImage::Format_RGBA8888);
	QPainter pt(&strip);
	pt.translate(slot * (p.oppCellW + p.gap), 0);
	const QRect badge(p.oppCellW - 43, 5, 38, 32);
	pt.setRenderHint(QPainter::Antialiasing);
	pt.setPen(Qt::NoPen);
	pt.setBrush(QColor(255, 210, 71));
	pt.drawRoundedRect(badge, 7, 7);
	pt.setPen(QColor(28, 18, 45));
	pt.setFont(theme::font(25, true));
	pt.drawText(badge, Qt::AlignCenter, QStringLiteral("M"));
	return out;
}

int64_t nowMs()
{
	return static_cast<int64_t>(os_gettime_ns() / 1000000ull);
}

} // namespace

SelectionService &SelectionService::get()
{
	static SelectionService s;
	return s;
}

void SelectionService::start()
{
	if (started_)
		return;
	started_ = true;
	{
		std::lock_guard<std::mutex> lock(frameMtx_);
		running_ = true;
	}
	worker_ = std::thread([this] { workerLoop(); });
	obs_add_main_render_callback(renderCallback, this);
	timer_ = new QTimer();
	timer_->setInterval(500);
	QObject::connect(timer_, &QTimer::timeout, [this] { resolve(); });
	timer_->start();
	resolve();
}

void SelectionService::stop()
{
	if (!started_)
		return;
	started_ = false;
	obs_remove_main_render_callback(renderCallback, this);
	if (timer_) {
		timer_->stop();
		delete timer_;
		timer_ = nullptr;
	}
	{
		std::lock_guard<std::mutex> lock(frameMtx_);
		running_ = false;
	}
	cv_.notify_all();
	if (worker_.joinable())
		worker_.join();
	obs_enter_graphics();
	for (Channel &c : ch_) {
		gs_texrender_destroy(c.texr);
		c.texr = nullptr;
		for (auto &s : c.stage) {
			gs_stagesurface_destroy(s.surf);
			s = Stage{};
		}
	}
	obs_leave_graphics();
	std::lock_guard<std::mutex> lock(mtx_);
	for (Channel &c : ch_) {
		obs_weak_source_release(c.raw);
		c.raw = nullptr;
	}
}

const char *arrangeLabel(Arrange a, int count)
{
	switch (a) {
	case Arrange::Column:
		return count == 6 ? tl("縦1列（6×1）") : tl("縦1列（3×1）");
	case Arrange::TwoRows:
		return tl("2段（2×3）");
	case Arrange::ThreeRows:
		return tl("3段（3×2）");
	case Arrange::Row:
		break;
	}
	return count == 6 ? tl("横1列（1×6）") : tl("横1列（1×3）");
}

void arrangeGrid(Arrange a, int count, int &rows, int &cols)
{
	count = std::max(1, count);
	switch (a) {
	case Arrange::Column:
		rows = count;
		cols = 1;
		return;
	case Arrange::TwoRows:
		// Three (the chosen picks) keep the width of the 2×3 grid: one row of three. The chosen four of a
		// double battle: the two leads on top, 2×2.
		rows = count <= 3 ? 1 : 2;
		cols = count <= 3 ? count : (count + 1) / 2;
		return;
	case Arrange::ThreeRows:
		// Three keep the height of the 3×2 grid: one column of three. Four: 2×2 as above.
		if (count == 4) {
			rows = cols = 2;
			return;
		}
		rows = std::min(3, count);
		cols = count <= 3 ? 1 : (count + 2) / 3;
		return;
	case Arrange::Row:
		break;
	}
	rows = 1;
	cols = count;
}

SelectionSettings SelectionService::settings() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	return settings_;
}

void SelectionService::setSettings(const SelectionSettings &s)
{
	{
		std::lock_guard<std::mutex> lock(mtx_);
		if (settings_ == s)
			return;
		settings_ = s;
	}
	resolve();
	if (Kit::get().events)
		emit Kit::get().events->protectionChanged();
}

void SelectionService::clearManual()
{
	for (Channel &c : ch_)
		c.tracker.clearManual();
}

void SelectionService::nextMatch()
{
	for (Channel &c : ch_)
		c.tracker.nextMatch();
}

void SelectionService::inputReset(const std::string &reason)
{
	for (Channel &c : ch_)
		c.tracker.inputReset(reason);
}

// UI thread: which inputs are analysed, and why nothing is when it is not.
void SelectionService::resolve()
{
	SelectionSettings s = settings();
	std::string problem;
	obs_source_t *raw = nullptr, *raw2 = nullptr;
	const sel::Profile *profile = sel::profileById(s.profile);
	if (!s.enabled) {
		problem = tl("自動表示はオフです");
	} else if (!profile) {
		problem = tl("対応していない画面設定です");
	} else {
		obs_source_t *gv = nullptr;
		if (!s.gameViewUuid.empty())
			gv = obs_get_source_by_uuid(s.gameViewUuid.c_str());
		if (!gv) {
			auto views = sourcesOfType(kGameViewId);
			if (!views.empty())
				gv = obs_get_source_by_uuid(views.front().uuid.c_str());
		}
		if (!gv) {
			problem = tl("公開用ゲーム映像がありません");
		} else {
			// The lists are always read from the left player's screen (the game input), whichever input is
			// on air, so switching between the players and the spectator does not clear them. Only the
			// 大会 reading may fall back to the spectator input when no player input is set.
			GameViewInfo info = readGameView(gv);
			if (info.feed != Feed::Player && !s.bothSix)
				problem = tl("右の選手・観戦の画面を配信しているときは、選出一覧は「大会（左右の選手）」の読み取りだけ使えます");
			else if (info.feedSet(Feed::Player))
				raw = findSource(info.playerUuid, info.playerName);
			else if (s.bothSix && info.feedSet(Feed::Spectator))
				raw = findSource(info.spectatorUuid, info.spectatorName);
			if (problem.empty() && !raw)
				problem = tl("ゲームの映像（左の選手の画面）が未設定です");
			// 大会 with the right player's screen too: each player's list from their own screen.
			if (problem.empty() && s.bothSix && info.feedSet(Feed::Player) && info.feedSet(Feed::Player2))
				raw2 = findSource(info.player2Uuid, info.player2Name);
			if (raw2 == raw) {
				obs_source_release(raw2);
				raw2 = nullptr;
			}
			obs_source_release(gv);
		}
	}
	const bool perPlayer = raw2 != nullptr;
	// The left screen is read as in 個人配信 when both screens are read, for both sides' six otherwise.
	const auto &history = Kit::get().history;
	ch_[0].tracker.setNameCrop(history.enabled && history.includeName && !s.bothSix);
	ch_[0].tracker.setBothSix(s.bothSix && !perPlayer);
	ch_[1].tracker.setBothSix(false);
	char area[160];
	std::snprintf(area, sizeof(area), "|%d|%.5f,%.5f,%.5f,%.5f|", s.areaSet ? 1 : 0, s.area.x, s.area.y, s.area.w,
		      s.area.h);
	auto keyOf = [&](obs_source_t *src) {
		std::string key = s.enabled ? (src ? uuidOf(src) : std::string("-")) : std::string("off");
		return key + area + s.profile + "|" + problem;
	};
	std::string key0 = keyOf(raw), key1 = keyOf(raw2);
	bool changed0 = false, changed1 = false;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		obs_source_t *raws[2] = {raw, raw2};
		for (int i = 0; i < 2; ++i) {
			obs_weak_source_release(ch_[i].raw);
			ch_[i].raw = raws[i] ? obs_source_get_weak_source(raws[i]) : nullptr;
		}
		problem_ = problem;
		perPlayer_ = perPlayer;
		if (key0 != ch_[0].key) {
			changed0 = !ch_[0].key.empty() || s.enabled;
			ch_[0].key = key0;
		}
		if (key1 != ch_[1].key) {
			changed1 = !ch_[1].key.empty() || s.enabled;
			ch_[1].key = key1;
		}
	}
	obs_source_release(raw);
	obs_source_release(raw2);
	const std::string why = problem.empty() ? tl("入力または設定が変わったため一覧を消去しました") : problem;
	if (changed0)
		ch_[0].tracker.inputReset(why);
	if (changed1)
		ch_[1].tracker.inputReset(why);
}

void SelectionService::renderCallback(void *param, uint32_t, uint32_t)
{
	static_cast<SelectionService *>(param)->capture();
}

// Graphics thread, once per main-view render: at most one capture per interval.
void SelectionService::capture()
{
	uint64_t now = os_gettime_ns();
	if (now - lastCaptureNs_ < kIntervalNs)
		return;
	lastCaptureNs_ = now;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		if (!settings_.enabled || !problem_.empty())
			return;
	}
	for (Channel &c : ch_)
		captureChannel(c, now);
}

void SelectionService::captureChannel(Channel &c, uint64_t now)
{
	obs_source_t *raw = nullptr;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		if (!c.raw)
			return;
		raw = obs_weak_source_get_source(c.raw);
	}
	if (!raw)
		return;
	uint32_t sw = obs_source_get_width(raw), sh = obs_source_get_height(raw);
	bool valid = sw > 0 && sh > 0 && obs_source_enabled(raw) && !obs_source_removed(raw);
	if (!valid) {
		if (c.wasValid)
			c.tracker.inputReset(tl("入力が途切れました（復帰後、新しい見せ合いから取得します）"));
		c.wasValid = false;
		for (auto &st : c.stage)
			st.pending = false;
		obs_source_release(raw);
		return;
	}
	c.wasValid = true;
	uint32_t tw = sw, th = sh;
	if (tw > kMaxWidth) {
		th = static_cast<uint32_t>(uint64_t(sh) * kMaxWidth / sw);
		tw = kMaxWidth;
	}
	if (!c.texr)
		c.texr = gs_texrender_create(GS_BGRA, GS_ZS_NONE);
	const bool prevSrgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_texrender_reset(c.texr);
	bool drawn = false;
	if (gs_texrender_begin(c.texr, tw, th)) {
		struct vec4 clear;
		vec4_zero(&clear);
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0.0f, float(sw), 0.0f, float(sh), -100.0f, 100.0f);
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		obs_source_video_render(raw);
		gs_texrender_end(c.texr);
		drawn = true;
	}
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(prevSrgb);
	obs_source_release(raw);
	if (!drawn)
		return;

	// Stage this frame; read back the one staged last time (no GPU stall).
	Stage &st = c.stage[c.cur];
	if (!st.surf || st.w != tw || st.h != th) {
		gs_stagesurface_destroy(st.surf);
		st.surf = gs_stagesurface_create(tw, th, GS_BGRA);
		st.w = tw;
		st.h = th;
	}
	if (st.surf) {
		gs_stage_texture(st.surf, gs_texrender_get_texture(c.texr));
		st.pending = true;
		st.ctl = c.tracker.controlGeneration();
		st.tMs = static_cast<int64_t>(now / 1000000ull);
	}
	c.cur = 1 - c.cur;
	Stage &prev = c.stage[c.cur];
	if (prev.pending && prev.surf) {
		uint8_t *data = nullptr;
		uint32_t linesize = 0;
		if (gs_stagesurface_map(prev.surf, &data, &linesize)) {
			{
				std::lock_guard<std::mutex> lock(frameMtx_);
				Frame &next = c.next;
				next.w = static_cast<int>(prev.w);
				next.h = static_cast<int>(prev.h);
				next.stride = static_cast<int>(prev.w * 4);
				next.data.resize(static_cast<size_t>(next.stride) * next.h);
				for (uint32_t y = 0; y < prev.h; ++y)
					std::memcpy(&next.data[y * static_cast<size_t>(next.stride)], data + y * linesize,
						    static_cast<size_t>(next.stride));
				next.ctl = prev.ctl;
				next.tMs = prev.tMs;
				next.ready = true;
			}
			gs_stagesurface_unmap(prev.surf);
			cv_.notify_one();
		}
		prev.pending = false;
	}
}

void SelectionService::workerLoop()
{
	sel::OpponentReader opponent;
	Frame work;
	for (;;) {
		int which = 0;
		{
			std::unique_lock<std::mutex> lock(frameMtx_);
			cv_.wait(lock, [this] { return !running_ || ch_[0].next.ready || ch_[1].next.ready; });
			if (!running_)
				return;
			which = ch_[0].next.ready ? 0 : 1;
			std::swap(work, ch_[which].next);
			ch_[which].next.ready = false;
		}
		SelectionSettings s = settings();
		const sel::Profile *p = sel::profileById(s.profile);
		if (!p || !s.enabled)
			continue;
		sel::Tracker &tracker = ch_[which].tracker;
		sel::Area area = s.areaSet ? s.area : sel::Area{};
		sel::FrameView fv{work.w, work.h, work.stride, work.data.data()};
		uint64_t before = tracker.snapshot().version;
		sel::Observation obs = sel::classify(fv, area, *p);
		tracker.onObservation(work.ctl, work.tMs, obs, &fv, area, *p);
		sel::Snapshot after = tracker.snapshot();
		bool markChanged = false;
		if (which == 0) {
			bool singleInput;
			{
				std::lock_guard<std::mutex> lock(mtx_);
				singleInput = !perPlayer_;
			}
			if (singleInput && work.ctl == after.controlGen && work.ctl == tracker.controlGeneration()) {
				for (const auto &event : opponent.read(after, fv, area, work.tMs)) {
					if (event.slot < 0 || work.ctl != tracker.controlGeneration())
						continue;
					auto strip = event.megaIcon ? megaStrip(*after.opp, event.slot, event.megaIcon.get()) : nullptr;
					markChanged |= oppMarks_.observe(after.gameGen, event.slot, event.replaces, std::move(strip), after.picks);
				}
			} else {
				opponent = {};
			}
			std::lock_guard<std::mutex> lock(lastMtx_);
			std::swap(last_, work); // keep the newest frame of the left screen for the local check dialog
			lastObs_ = obs;
		}
		if (markChanged || after.version != before) {
			Kit::get().postToUi([] {
				if (Kit::get().events)
					emit Kit::get().events->protectionChanged();
			});
		}
	}
}

SelectionStatus SelectionService::status() const
{
	SelectionStatus st;
	SelectionSettings s = settings();
	st.enabled = s.enabled;
	if (const sel::Profile *p = sel::profileById(s.profile))
		st.profileLabel = tl(p->label);
	{
		std::lock_guard<std::mutex> lock(mtx_);
		st.problem = problem_;
	}
	st.snap = lists();
	{
		std::lock_guard<std::mutex> lock(mtx_);
		st.perPlayer = perPlayer_;
	}
	st.leftState = ch_[0].tracker.snapshot().own_state;
	st.rightState = st.perPlayer ? ch_[1].tracker.snapshot().own_state : sel::OwnState::None;
	int64_t now = nowMs();
	st.oppDrawn = st.snap.opp && oppDrawnVersion_.load() == st.snap.version && now - oppDrawnMs_.load() < 1000;
	st.ownDrawn = st.snap.own && ownDrawnVersion_.load() == st.snap.version && now - ownDrawnMs_.load() < 1000;
	return st;
}

void SelectionService::toggleOppMega(int index)
{
	auto team = ch_[0].tracker.snapshot();
	if (team.opp && (team.picks == 3 || team.picks == 4) && index >= 0 && index < 6)
		oppMarks_.toggleMega(team.gameGen, index, megaStrip(*team.opp, index, nullptr));
}

std::string SelectionService::clearOppMarks()
{
	bool perPlayer = false;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		perPlayer = perPlayer_;
	}
	if (perPlayer)
		return tl("右の選手の画面を読んでいるので、相手の選出は自動で出ます");
	const size_t n = oppMarks_.order(lists().gameGen).size();
	if (n == 0)
		return tl("相手の選出の印はありません");
	oppMarks_.clear();
	return QString(tl("相手の選出の印を消しました（%1匹）")).arg(n).toStdString();
}

std::string SelectionService::toggleOppMark(int index)
{
	bool perPlayer = false;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		perPlayer = perPlayer_;
	}
	if (perPlayer)
		return tl("右の選手の画面を読んでいるので、相手の選出は自動で出ます");
	sel::Snapshot s = lists();
	using R = sel::OppMarks::Result;
	switch (oppMarks_.toggle(s.gameGen, static_cast<bool>(s.opp), index, s.picks)) {
	case R::NoList:
		return tl("相手の6匹がまだないので、印を付けられません");
	case R::Full:
		return QString(tl("相手の選出は%1匹までです。外すときは、印の付いたポケモンをもう一度押します"))
			.arg(s.picks)
			.toStdString();
	case R::Marked:
		return QString(tl("相手の選出：左から%1番目に印を付けました（%2／%3）"))
			.arg(index + 1)
			.arg(oppMarks_.order(s.gameGen).size())
			.arg(s.picks)
			.toStdString();
	case R::Unmarked:
		return QString(tl("相手の選出：左から%1番目の印を外しました（%2／%3）"))
			.arg(index + 1)
			.arg(oppMarks_.order(s.gameGen).size())
			.arg(s.picks)
			.toStdString();
	}
	return {};
}

std::vector<int> SelectionService::oppMarks(const sel::Snapshot &s) const
{
	{
		std::lock_guard<std::mutex> lock(mtx_);
		if (perPlayer_)
			return {};
	}
	return s.opp ? oppMarks_.order(s.gameGen) : std::vector<int>{};
}

sel::Snapshot SelectionService::lists() const
{
	bool perPlayer = false;
	std::string profile;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		perPlayer = perPlayer_;
		profile = settings_.profile;
	}
	sel::Snapshot left = ch_[0].tracker.snapshot();
	const sel::Profile *p = sel::profileById(profile);
	if (!perPlayer || !p) {
		oppMarks_.applyDisplay(left);
		return left;
	}
	return sel::composePlayers(left, ch_[1].tracker.snapshot(), *p);
}

bool SelectionService::drawable(sel::Snapshot &out) const
{
	bool perPlayer = false;
	bool inputValid = false;
	bool showItems = false;
	std::string profile;
	{
		std::lock_guard<std::mutex> lock(mtx_);
		if (!settings_.enabled)
			return false;
		inputValid = problem_.empty();
		perPlayer = perPlayer_;
		showItems = !settings_.bothSix;
		profile = settings_.profile;
	}
	Kit &k = Kit::get();
	if (!k.collectionLoaded.load())
		return false; // nothing until the collection's saved state is applied
	sel::Snapshot left;
	if (!inputValid || !ch_[0].tracker.current(left)) {
		out = {};
		return true;
	}
	const sel::Profile *p = sel::profileById(profile);
	if (perPlayer && p) {
		// Content of the right screen from an older generation is not used (its list falls back to the six
		// seen on the left screen).
		sel::Snapshot right;
		if (!ch_[1].tracker.current(right))
			right = sel::Snapshot{};
		out = sel::composePlayers(left, right, *p);
	} else {
		out = left;
		oppMarks_.applyDisplay(out);
	}
	if (!showItems)
		out.ownWithItems.reset();
	if (out.suppressed)
		out = {};
	return true;
}

void SelectionService::reportDrawn(bool opponent, uint64_t version)
{
	(opponent ? oppDrawnVersion_ : ownDrawnVersion_) = version;
	(opponent ? oppDrawnMs_ : ownDrawnMs_) = nowMs();
}

QImage SelectionService::checkImage(std::string *summary) const
{
	std::lock_guard<std::mutex> lock(lastMtx_);
	SelectionSettings s = settings();
	const sel::Profile *p = sel::profileById(s.profile);
	if (last_.data.empty() || !p) {
		if (summary)
			*summary = tl("まだ映像を解析していません（自動表示をオンにし、選手視点の映像を流してください）");
		return {};
	}
	QImage img(last_.data.data(), last_.w, last_.h, last_.stride, QImage::Format_ARGB32);
	QImage out = img.convertToFormat(QImage::Format_RGB32);
	QPainter g(&out);
	sel::Area a = s.areaSet ? s.area : sel::Area{};
	const auto team = ch_[0].tracker.snapshot();
	const bool battle = team.opp && !team.inPreview && (team.picks == 3 || team.picks == 4) && !s.bothSix;
	const sel::Area cards = battle ? team.battleArea(a) : sel::alignedCardArea(a, lastObs_);
	auto map = [&](const sel::RefRect &r) {
		return QRectF((cards.x + cards.w * r.x / 1920.0) * out.width(),
			      (cards.y + cards.h * r.y / 1080.0) * out.height(), cards.w * r.w / 1920.0 * out.width(),
			      cards.h * r.h / 1080.0 * out.height());
	};
	const sel::Layout &L = sel::cardLayout(*p, lastObs_);
	g.setBrush(Qt::NoBrush);
	g.setPen(QPen(QColor(255, 255, 0), 3));
	g.drawRect(QRectF(a.x * out.width(), a.y * out.height(), a.w * out.width(), a.h * out.height()));
	if (battle) {
		for (int i = 0; i < (team.picks == 4 ? 2 : 1); ++i) {
			const auto bar = team.picks == 4 ? sel::doubleBars[i] : sel::opponentBar;
			g.setPen(QPen(QColor(0, 230, 255), 3));
			g.drawRect(map(bar));
			g.setPen(QPen(QColor(255, 120, 200), 2));
			g.drawRect(map(sel::portraitOf(bar)));
		}
		g.end();
		if (summary)
			*summary = QString(tl("相手のHP欄　倍率 %3%　位置補正 X %1 / Y %2（1920×1080基準）"))
				.arg(team.battleDx)
				.arg(team.battleDy)
				.arg(team.battleScale * 100, 0, 'f', 1)
				.toStdString();
		return out;
	}
	for (int i = 0; i < 6; ++i) {
		g.setPen(QPen(QColor(0, 230, 255), 3));
		g.drawRect(map(L.oppIcon[i]));
		g.setPen(QPen(QColor(80, 255, 120), 3));
		g.drawRect(map(L.ownIcon[i]));
		g.setPen(QPen(QColor(255, 120, 200), 2));
		g.drawRect(map(L.ownMark[i]));
	}
	g.setPen(QPen(QColor(255, 80, 80), 3));
	g.drawRect(map(lastObs_.compactPreview ? p->compactOppName : p->oppName));
	g.end();
	if (summary) {
		std::string t = std::string(tl("判定：")) + sel::screenName(lastObs_.screen);
		if (lastObs_.screen == sel::Screen::Ready) {
			t += tl("　選出順 ");
			for (int i = 0; i < 6; ++i)
				t += std::to_string(lastObs_.order[i]) + (i < 5 ? "," : "");
		}
		*summary = t;
	}
	return out;
}

} // namespace pbk
