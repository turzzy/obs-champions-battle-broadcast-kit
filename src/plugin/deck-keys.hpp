// Stream Deck keys (tools/streamdeck): what the keys show and the operations they run, served through obs-websocket
// to the Stream Deck plugin as one state (GetDeckKeys), one operation (DeckKeyAction, its outcome as the vendor event
// DeckKeyResult) and one change notice (DeckKeysChanged). New kinds of keys add fields and actions here, the
// requests stay the same. The keys run the same operations as the dock buttons and the hotkeys.
// Local only: the images and the state are never saved or logged.
#pragma once

#include "../core/json.hpp"

#include <functional>
#include <string>

namespace pbk {

// The state of every key, with `revision` (changes whenever anything the keys show changes). The opponent's six
// come as PNG data URLs at `size` pixels (72 or 144) only when opponent.revision differs from `knownImages`.
// Any thread.
json::Value deckKeys(int size, long long knownImages);
long long deckKeysRevision(); // the same `revision`, without building images

// Runs one key's operation on the UI thread. Actions: "opp-mark" (slot 1..6), "opp-clear", "score-left",
// "score-right", "undo", "next", "feed-player", "feed-player2", "feed-spectator", and for 個人配信 "name-mask",
// "selection-cover", "marker", "counter-plus", "clear-lists", "result-win", "result-loss", "result-draw", "result-undo" (the
// same as the hotkeys). `done` gets the outcome (UI thread). Returns false for an unknown action or slot (nothing
// runs).
bool deckKeyAction(const std::string &action, int slot, std::function<void(bool ok, const std::string &message)> done);

} // namespace pbk
