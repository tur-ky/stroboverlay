#include "core/hotkeys.h"

Hotkey& HotkeyOf(AppSettings& settings, HotkeyAction action) {
    switch (action) {
        case HotkeyAction::ToggleStrobe:
            return settings.toggle;
        case HotkeyAction::Panic:
            return settings.panic;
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
        case HotkeyAction::ShowMenu:
            break;
    }
    return L"showgui";
}

bool IsCapturableKey(UINT vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= VK_F1 && vk <= VK_F24) ||
           vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT;
}

HotkeyCheck CheckHotkey(const AppSettings& settings, HotkeyAction action, const Hotkey& candidate) {
    if (!IsCapturableKey(candidate.vk)) return HotkeyCheck::Unsupported;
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
            return L"Use a letter, number, F key or arrow key.";
        case HotkeyCheck::NeedsModifier:
            return L"Add Ctrl, Alt or Shift so it can't fire while you type.";
        case HotkeyCheck::Duplicate:
            return L"Another hotkey already uses that.";
        case HotkeyCheck::Ok:
            break;
    }
    return L"";
}
