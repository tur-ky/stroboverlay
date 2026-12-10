#pragma once
#include <windows.h>

#include <string>

#include "core/settings.h"

// Every hotkey the app has, in the order the Hotkeys section lists them. The order also gives
// each one its RegisterHotKey id (index + 1), so only ever add to the end.
enum class HotkeyAction { ToggleStrobe, Panic, ShowMenu, PreviousProfile, NextProfile };
const int kHotkeyActionCount = 5;

Hotkey& HotkeyOf(AppSettings& settings, HotkeyAction action);
const Hotkey& HotkeyOf(const AppSettings& settings, HotkeyAction action);
const char* HotkeyActionLabel(HotkeyAction action);
// The key in config.ini's [hotkeys] section.
const wchar_t* HotkeyActionKey(HotkeyAction action);

// Keys the editor can capture, which are the ones ParseHotkey reads back.
bool IsCapturableKey(UINT vk);

// Text such as "Ctrl+Shift+3", which ParseHotkey reads back to the same hotkey.
std::wstring FormatHotkey(const Hotkey& key);

// The hotkey a key press in the editor means. False for a lone modifier, so the editor keeps
// waiting for the key that goes with it.
bool HotkeyFromKeyPress(UINT vk, bool ctrl, bool alt, bool shift, bool win, Hotkey& out);

enum class HotkeyCheck { Ok, Unsupported, NeedsModifier, Duplicate };

// Whether `candidate` may become `action`'s hotkey. A bare letter would break typing in a
// game, so only F keys may go without a modifier.
HotkeyCheck CheckHotkey(const AppSettings& settings, HotkeyAction action, const Hotkey& candidate);
// A short sentence saying why a check failed.
const wchar_t* HotkeyCheckReason(HotkeyCheck check);
