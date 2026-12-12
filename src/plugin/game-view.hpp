// "公開用ゲーム映像" source: raw capture + name mosaic + selection cover + full cover.
#pragma once

#include "../core/protection.hpp"

#include <obs.h>

#include <array>
#include <optional>
#include <string>

namespace pbk {

void registerGameViewSource();
void initCoverImages(); // UI thread, after QApplication exists
void releaseGameViewResources();

// Used by previews in the dock: render with other manual values without reporting.
struct RenderOverride {
	ManualState state;
	std::optional<SelectionScope> scope;
};
void setRenderOverride(const RenderOverride *ov); // only while holding the graphics context

// Which input the view puts on air. A tournament desk may capture the left player's Switch (the game input,
// 「ゲームの映像」), the right player's and a third Switch watching the match (観戦).
enum class Feed { Player, Player2, Spectator };
const char *feedKey(Feed f);   // "player" / "player2" / "spectator" (the "view" setting)
const char *feedLabel(Feed f); // 左の選手の画面 / 右の選手の画面 / 観戦の画面

struct GameViewInfo {
	std::string playerUuid, playerName, player2Uuid, player2Name, spectatorUuid, spectatorName;
	Feed feed = Feed::Player;
	const std::string &feedUuid(Feed f) const
	{
		return f == Feed::Player2 ? player2Uuid : f == Feed::Spectator ? spectatorUuid : playerUuid;
	}
	const std::string &feedName(Feed f) const
	{
		return f == Feed::Player2 ? player2Name : f == Feed::Spectator ? spectatorName : playerName;
	}
	bool feedSet(Feed f) const { return !feedUuid(f).empty(); }
	// Name mosaic: nameRect is the team preview plate (nameAreaDef(0)); extra[i] / extraOn[i] are
	// nameAreaDef(i + 1).
	NormRect nameRect, selectionRect;
	std::array<NormRect, kNameAreaCount - 1> extra{};
	std::array<bool, kNameAreaCount - 1> extraOn{};
	SelectionScope scope = SelectionScope::Full;
	bool audio = true;
	// Area i of nameAreaDef (0 = the plate).
	NormRect area(int i) const { return i == 0 ? nameRect : extra[static_cast<size_t>(i - 1)]; }
	bool areaOn(int i) const { return i == 0 || extraOn[static_cast<size_t>(i - 1)]; }
};
GameViewInfo readGameView(obs_source_t *src);
void writeGameView(obs_source_t *src, const GameViewInfo &info);
// Raw input currently used by the view (strong ref, caller releases).
obs_source_t *gameViewRawSource(obs_source_t *src);

} // namespace pbk
