#include "core/hotkeys.h"

Hotkey& HotkeyOf(AppSettings& settings, HotkeyAction action) {
    switch (action) {
        case HotkeyAction::ToggleStrobe:
            return settings.toggle;
        case HotkeyAction::Panic:
            return settings.panic;
        case HotkeyAction::PreviousProfile:
            return settings.previousProfile;
        case HotkeyAction::NextProfile:
            return settings.nextProfile;
        case HotkeyAction::ShowMenu:
            break;
    }
    return settings.showGui;
}

const Hotkey& HotkeyOf(const AppSettings& settings, HotkeyAction action) {
    return HotkeyOf(const_cast<AppSettings&>(settings), action);
}

const char* HotkeyActionLabel(HotkeyAction action) {
    switch (action) {
        case HotkeyAction::ToggleStrobe:
            return "Start or stop strobe";
        case HotkeyAction::Panic:
            return "Panic: stop and quit";
        case HotkeyAction::PreviousProfile:
            return "Previous profile";
        case HotkeyAction::NextProfile:
            return "Next profile";
        case HotkeyAction::ShowMenu:
            break;
    }
    return "Show or hide menu";
}

const wchar_t* HotkeyActionKey(HotkeyAction action) {
    switch (action) {
        case HotkeyAction::ToggleStrobe:
            return L"toggle";
        case HotkeyAction::Panic:
            return L"panic";
        case HotkeyAction::PreviousProfile:
            return L"previous_profile";
        case HotkeyAction::NextProfile:
            return L"next_profile";
        case HotkeyAction::ShowMenu:
            break;
    }
    return L"showgui";
}

bool IsCapturableKey(UINT vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= VK_F1 && vk <= VK_F24) ||
           vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT;
}

std::wstring FormatHotkey(const Hotkey& key) {
    std::wstring text;
    if (key.mods & MOD_CONTROL) text += L"Ctrl+";
    if (key.mods & MOD_ALT) text += L"Alt+";
    if (key.mods & MOD_SHIFT) text += L"Shift+";
    if (key.vk >= VK_F1 && key.vk <= VK_F24) return text + L"F" + std::to_wstring(key.vk - VK_F1 + 1);
    switch (key.vk) {
        case VK_UP:
            return text + L"Up";
        case VK_DOWN:
            return text + L"Down";
        case VK_LEFT:
            return text + L"Left";
        case VK_RIGHT:
            return text + L"Right";
    }
    if (IsCapturableKey(key.vk)) return text + static_cast<wchar_t>(key.vk);
    return text + L"?";
}

bool HotkeyFromKeyPress(UINT vk, bool ctrl, bool alt, bool shift, bool win, Hotkey& out) {
    switch (vk) {
        case VK_CONTROL:
        case VK_LCONTROL:
        case VK_RCONTROL:
        case VK_MENU:
        case VK_LMENU:
        case VK_RMENU:
        case VK_SHIFT:
        case VK_LSHIFT:
        case VK_RSHIFT:
        case VK_LWIN:
        case VK_RWIN:
            return false;
    }
    out.vk = vk;
    out.mods = (ctrl ? MOD_CONTROL : 0) | (alt ? MOD_ALT : 0) | (shift ? MOD_SHIFT : 0) |
               (win ? MOD_WIN : 0);
    return true;
}

HotkeyCheck CheckHotkey(const AppSettings& settings, HotkeyAction action, const Hotkey& candidate) {
    // config.ini can't store Win, and Windows keeps most Win combinations for itself.
    if (!IsCapturableKey(candidate.vk) || (candidate.mods & MOD_WIN)) return HotkeyCheck::Unsupported;
    const bool fKey = candidate.vk >= VK_F1 && candidate.vk <= VK_F24;
    if (candidate.mods == 0 && !fKey) return HotkeyCheck::NeedsModifier;
    // Alt+F4 closes windows. Registering it would take that away from every app.
    if (candidate.mods == MOD_ALT && candidate.vk == VK_F4) return HotkeyCheck::Unsupported;
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction other = static_cast<HotkeyAction>(i);
        if (other == action) continue;
        const Hotkey& key = HotkeyOf(settings, other);
        if (key.mods == candidate.mods && key.vk == candidate.vk) return HotkeyCheck::Duplicate;
    }
    return HotkeyCheck::Ok;
}

const wchar_t* HotkeyCheckReason(HotkeyCheck check) {
    switch (check) {
        case HotkeyCheck::Unsupported:
            return L"Use Ctrl, Alt or Shift with a letter, number, F key or arrow key.";
        case HotkeyCheck::NeedsModifier:
            return L"Add Ctrl, Alt or Shift so it can't fire while you type.";
        case HotkeyCheck::Duplicate:
            return L"Another hotkey already uses that.";
        case HotkeyCheck::Ok:
            break;
    }
    return L"";
}
