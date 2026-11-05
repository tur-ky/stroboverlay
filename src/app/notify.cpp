#include "app/notify.h"

#include <shellapi.h>
#include <strsafe.h>

static const UINT kIconId = 1;
static const wchar_t kOwnerClass[] = L"StrobeTrayOwnerClass";

static NOTIFYICONDATAW IconData(HWND owner) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = owner;
    data.uID = kIconId;
    return data;
}

static void CopyTip(NOTIFYICONDATAW& data, const wchar_t* status) {
    StringCchPrintfW(data.szTip, ARRAYSIZE(data.szTip), L"Stroboverlay: %s", status);
}

void AddTrayIcon(HWND owner, const wchar_t* status) {
    NOTIFYICONDATAW data = IconData(owner);
    data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    data.uCallbackMessage = kNoticeMessage;
    data.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    if (!data.hIcon) data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    CopyTip(data, status);
    Shell_NotifyIconW(NIM_ADD, &data);

    // Version 4 sends NIN_SELECT and WM_CONTEXTMENU with the event in LOWORD(lParam).
    data.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &data);
}

void SetTrayStatus(HWND owner, const wchar_t* status) {
    NOTIFYICONDATAW data = IconData(owner);
    data.uFlags = NIF_TIP;
    CopyTip(data, status);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void RemoveTrayIcon(HWND owner) {
    NOTIFYICONDATAW data = IconData(owner);
    Shell_NotifyIconW(NIM_DELETE, &data);
}

void ShowDesktopNotice(HWND owner, const wchar_t* title, const wchar_t* text) {
    NOTIFYICONDATAW data = IconData(owner);
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_WARNING;
    StringCchCopyW(data.szInfoTitle, ARRAYSIZE(data.szInfoTitle), title);
    StringCchCopyW(data.szInfo, ARRAYSIZE(data.szInfo), text);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

HWND CreateTrayMenuOwner(HINSTANCE instance) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = instance;
    wc.lpszClassName = kOwnerClass;
    RegisterClassW(&wc);
    // Never shown. A popup menu only dismisses on click-away if its owner can be foreground.
    return CreateWindowExW(WS_EX_TOOLWINDOW, kOwnerClass, L"Stroboverlay tray", WS_POPUP, 0, 0, 0, 0,
                           nullptr, nullptr, instance, nullptr);
}

TrayChoice ShowTrayMenu(HWND menuOwner, bool strobeOn) {
    enum { kOpen = 1, kToggle, kQuit };
    HMENU menu = CreatePopupMenu();
    if (!menu) return TrayChoice::None;
    AppendMenuW(menu, MF_STRING, kOpen, L"Open menu");
    AppendMenuW(menu, MF_STRING, kToggle, strobeOn ? L"Stop strobe" : L"Start strobe");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kQuit, L"Quit");

    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(menuOwner);
    const int picked = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN, at.x,
                                      at.y, 0, menuOwner, nullptr);
    // Without this the menu can stay up after a click elsewhere.
    PostMessageW(menuOwner, WM_NULL, 0, 0);
    DestroyMenu(menu);

    if (picked == kOpen) return TrayChoice::OpenMenu;
    if (picked == kToggle) return TrayChoice::ToggleStrobe;
    if (picked == kQuit) return TrayChoice::Quit;
    return TrayChoice::None;
}
