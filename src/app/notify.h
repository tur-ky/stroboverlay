#pragma once
#include <windows.h>

// Sent to the owner window by the tray icon: its clicks and its notice events.
const UINT kNoticeMessage = WM_APP + 1;

// Sent by a second launch, which then exits, so the running copy shows its menu.
const UINT kOpenMenuMessage = WM_APP + 2;

// The tray icon lives from startup to shutdown, so a stopped strobe still shows the app is alive.
// `status` is a few words for the tooltip, such as "strobe on".
void AddTrayIcon(HWND owner, const wchar_t* status);
void SetTrayStatus(HWND owner, const wchar_t* status);
void RemoveTrayIcon(HWND owner);

// A Windows notification, for things the menu may not be able to show. Borrows the tray icon.
void ShowDesktopNotice(HWND owner, const wchar_t* title, const wchar_t* text);

enum class TrayChoice { None, OpenMenu, ToggleStrobe, Quit };

// A small hidden window that owns the tray's right-click menu. The overlay can't: it is
// click-through, no-activate and usually hidden.
HWND CreateTrayMenuOwner(HINSTANCE instance);
TrayChoice ShowTrayMenu(HWND menuOwner, bool strobeOn);
