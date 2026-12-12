// Operations shared by the dock buttons and the OBS hotkeys (UI thread unless noted).
#pragma once

#include "../core/record.hpp"
#include "../core/tournament.hpp"

#include <obs.h>

#include <functional>
#include <string>
#include <vector>

namespace pbk {

struct CommandResult {
	bool ok = false;
	std::string message; // short text for the dock
};
using CommandDone = std::function<void(const CommandResult &)>;

namespace commands {

// Manual protection. Safe from any thread (the cover hotkey runs on the hotkey thread).
void toggleName();
void toggleSelection();
// v0.11 「一覧を消去」: empties both lists until the next game's preview. Safe from any thread.
void clearLists();
// 相手の選出（手動の印）: toggles the opponent list's icon `index` (0..5, left to right). UI thread.
void toggleOppMark(int index);
void clearOppMarks(); // 相手の選出の印を消す

// Highlights: links one manual marker to every running output.
void marker(CommandDone done);

// Counter on an explicit source (dock) or the single counter shown in Program (hotkey).
void counterPlusSource(obs_source_t *counter, CommandDone done);
void counterSet(obs_source_t *counter, int value, CommandDone done);
void counterPlusProgram(uint64_t capturedGeneration, CommandDone done);

// 今日の勝敗 on an explicit source (dock) or on the single 勝敗 source shown in Program (hotkey).
// `positions` are the output positions captured when the button or key was pressed.
void recordResult(const std::string &sourceUuid, Outcome outcome, const std::vector<PositionInput> &positions,
		  CommandDone done);
void recordUndo(const std::string &sourceUuid, CommandDone done);
void recordStart(const std::string &sourceUuid, CommandDone done);
// 「勝敗を直す」: sets the open tally to wins-losses-draws (opens one when none is open; draws < 0 keeps them).
void recordSet(const std::string &sourceUuid, int wins, int losses, int draws, CommandDone done);
// op: "result-win" / "result-loss" / "result-draw" / "result-undo"
void recordFromHotkey(const std::string &op, uint64_t capturedGeneration, const std::vector<PositionInput> &positions,
		      CommandDone done);

// Tournament scoring from the dock (explicit card) or from hotkeys (Program must show the card).
void score(Side side, CommandDone done);
void undoScore(CommandDone done);
void scoreFromHotkey(Side side, uint64_t capturedGeneration, CommandDone done);
void undoFromHotkey(uint64_t capturedGeneration, CommandDone done);
// Why the score keys cannot score now (empty: they can): the same checks as the hotkeys, against Program now.
std::string scoreKeyBlock();

// Chapter API resolved at runtime (OBS 30.2+). Returns false when unavailable.
bool chapterApiAvailable();
bool addRecordingChapter(const char *name);

// Saves the collection soon so manual state survives a crash.
void scheduleCollectionSave();

std::string formatPositions(const std::vector<PositionInput> &positions);

} // namespace commands

// Hook used by the dock to report its own text-input focus or an open modal dialog.
using TextInputProbe = std::function<bool()>;
void setTextInputProbe(TextInputProbe probe);
bool textInputActive();

} // namespace pbk
