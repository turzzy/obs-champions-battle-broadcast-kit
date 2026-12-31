// v0.11: shared analysis of the game input for the two list sources ("相手の6匹" / "味方のポケモン").
// One capture per interval no matter how many list sources exist, are hidden, duplicated or nested.
// 大会 with the right player's screen registered: both players' screens are read, each as in 個人配信, and
// the lists are composed by sel::composePlayers (左の選手 = the own list, 右の選手 = the opponent list).
#pragma once

#include "../core/selection.hpp"
#include "../core/i18n.hpp"

#include <obs.h>

#include <QImage>

#include <array>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class QTimer;

namespace pbk {

constexpr const char *kOppListId = "pbk_opponent_six";
constexpr const char *kOwnListId = "pbk_own_picks";

// How a list source arranges its icons.
enum class Arrange { Row = 0, Column = 1, TwoRows = 2, ThreeRows = 3 };
const char *arrangeLabel(Arrange a, int count); // "横1列（1×6）" ...
// Rows and columns for `count` icons.
void arrangeGrid(Arrange a, int count, int &rows, int &cols);

struct SelectionSettings {
	bool enabled = false;           // 選出一覧を自動表示（初期オフ）
	std::string gameViewUuid;       // 公開用ゲーム映像 whose player input is analysed (empty: the first one)
	std::string profile = "champions-ja-single-player";
	bool areaSet = false;           // game screen inside the input (unset: whole input)
	sel::Area area;
	bool bothSix = false;           // 大会の読み取り（左右の選手）。初期オフ＝個人配信
	Arrange oppArrange = Arrange::Row, ownArrange = Arrange::Row;
	// The own list holds six (preview) in both modes; 個人配信 then shows the chosen three.
	int ownCount() const { return 6; }
	bool operator==(const SelectionSettings &o) const
	{
		return enabled == o.enabled && gameViewUuid == o.gameViewUuid && profile == o.profile &&
		       areaSet == o.areaSet && area == o.area && bothSix == o.bothSix &&
		       oppArrange == o.oppArrange && ownArrange == o.ownArrange;
	}
	bool operator!=(const SelectionSettings &o) const { return !(*this == o); }
};

struct SelectionStatus {
	bool enabled = false;
	std::string problem;      // why nothing is analysed (setting / input), empty while analysing
	std::string profileLabel;
	sel::Snapshot snap;       // what the lists hold (composed in 大会 with both players' screens)
	bool perPlayer = false;   // 大会: the left and right players' screens are both read
	sel::OwnState leftState = sel::OwnState::None, rightState = sel::OwnState::None;
	bool oppDrawn = false, ownDrawn = false; // a render drew the current images within the last second
};

class SelectionService {
public:
	static SelectionService &get();

	void start(); // UI thread, after the graphics subsystem exists
	void stop();

	SelectionSettings settings() const;
	// UI thread. Changing the input, view, area, profile or switching on/off discards both lists.
	void setSettings(const SelectionSettings &s);

	void clearManual(); // 一覧を消去 (any thread)
	// 相手の選出（自動・手動、FB-42）: in 個人配信, and in 大会 while the right player's screen is not read (then
	// the opponent's choice comes from that screen). Any thread. Returns the message for the dock.
	std::string toggleOppMark(int index);
	void toggleOppMega(int index);
	std::string clearOppMarks(); // all marks of the current game; the message to show
	// The marks that apply to `s` (empty: none, another game, or read from the right player's screen).
	std::vector<int> oppMarks(const sel::Snapshot &s) const;
	void nextMatch();   // 次の試合を開始
	void inputReset(const std::string &reason); // both screens

	SelectionStatus status() const;
	sel::Tracker &tracker() { return ch_[0].tracker; } // the left player's (or only) screen

	// What the lists hold now, without the generation check (sizes of the list sources).
	sel::Snapshot lists() const;
	// Graphics thread: whether to draw the list. The snapshot is empty while only placeholders may be shown.
	bool drawable(sel::Snapshot &out) const;
	void reportDrawn(bool opponent, uint64_t version);

	// Last analysed frame with the profile's boxes drawn on it (local check only, memory only).
	QImage checkImage(std::string *summary) const;

	// Re-reads the game view now (its settings changed, e.g. its inputs) instead of waiting for
	// the next timer tick. UI thread.
	void refresh() { if (started_) resolve(); }

private:
	SelectionService() = default;
	static void renderCallback(void *param, uint32_t cx, uint32_t cy);
	void capture();
	void resolve(); // UI thread timer: finds the input and the reason when there is none
	void workerLoop();

	mutable std::mutex mtx_;
	SelectionSettings settings_;
	std::string problem_ = tl("自動表示はオフです");
	bool perPlayer_ = false; // guarded by mtx_
	bool started_ = false;
	QTimer *timer_ = nullptr;

	// Graphics thread state.
	uint64_t lastCaptureNs_ = 0;
	struct Stage {
		gs_stagesurf_t *surf = nullptr;
		uint32_t w = 0, h = 0;
		bool pending = false;
		uint64_t ctl = 0;
		int64_t tMs = 0;
	};

	// Worker hand-off: only the newest frame of each screen waits.
	std::thread worker_;
	std::condition_variable cv_;
	std::mutex frameMtx_;
	bool running_ = false;
	struct Frame {
		std::vector<uint8_t> data;
		int w = 0, h = 0, stride = 0;
		uint64_t ctl = 0;
		int64_t tMs = 0;
		bool ready = false;
	};
	// One screen: 0 = the left player's (or the only one), 1 = the right player's (大会 only).
	struct Channel {
		obs_weak_source_t *raw = nullptr; // resolved input (weak), guarded by mtx_
		std::string key;                  // UI thread
		sel::Tracker tracker;
		bool wasValid = true;             // graphics thread
		gs_texrender_t *texr = nullptr;
		Stage stage[2];
		int cur = 0;
		Frame next; // guarded by frameMtx_
	};
	std::array<Channel, 2> ch_;
	void captureChannel(Channel &c, uint64_t now);
	// Last analysed frame for the check dialog.
	mutable std::mutex lastMtx_;
	Frame last_;
	sel::Observation lastObs_;

	std::atomic<uint64_t> oppDrawnVersion_{0}, ownDrawnVersion_{0};
	std::atomic<int64_t> oppDrawnMs_{0}, ownDrawnMs_{0};

	sel::OppMarks oppMarks_;
};

} // namespace pbk
