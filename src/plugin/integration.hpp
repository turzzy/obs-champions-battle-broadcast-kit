// OBS integration: hotkeys, frontend events, collection save data and obs-websocket vendor.
#pragma once

#include <string>

namespace pbk {

// Hotkeys (obs-champions-battle-broadcast-kit.*): registered once, bindings kept in the profile config.
void registerHotkeys();
void loadHotkeyBindings();
void saveHotkeyBindings();
void unregisterHotkeys();
// Test hook: delivers one raw press/release through OBS's routed hotkey path (no key repeat filtering by OBS).
bool injectHotkey(const std::string &suffix, bool pressed);

// Frontend events: outputs, Program scene, scene collection.
void registerFrontendHandlers();
void unregisterFrontendHandlers();

// Called on the UI thread when a hotkey or a background operation wants to tell the user something.
void notify(const std::string &message);
std::string lastNotice();

// obs-websocket vendor (no-op when obs-websocket is not installed).
void registerVendor();
void unregisterVendor();

// Program-side "rendered" check computed from render reports (any thread), as JSON for tests.
std::string protectionStatusJson();

// Test hook implemented by the dock (UI thread): drives a dock operation by name.
bool dockTestInvoke(const std::string &action, const std::string &arg);

} // namespace pbk
