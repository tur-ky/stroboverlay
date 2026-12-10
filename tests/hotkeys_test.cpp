#include "core/hotkeys.h"
#include "core/settings.h"
#include "temp.h"
#include "test.h"

TEST(hotkey_format_reads_back) {
    const Hotkey keys[] = {{MOD_CONTROL | MOD_SHIFT, '3'}, {MOD_ALT, VK_F12}, {0, VK_F1},
                           {MOD_CONTROL, VK_UP},           {MOD_SHIFT, 'Z'}, {MOD_CONTROL | MOD_ALT, VK_RIGHT}};
    for (const Hotkey& key : keys) {
        Hotkey parsed;
        CHECK(ParseHotkey(FormatHotkey(key), parsed));
        CHECK(parsed.mods == key.mods);
        CHECK(parsed.vk == key.vk);
    }
    CHECK(FormatHotkey({MOD_CONTROL | MOD_SHIFT, '3'}) == L"Ctrl+Shift+3");
    CHECK(FormatHotkey({MOD_ALT, VK_F12}) == L"Alt+F12");
}

TEST(hotkey_press_waits_for_a_real_key) {
    Hotkey h{};
    CHECK(!HotkeyFromKeyPress(VK_CONTROL, true, false, false, false, h));
    CHECK(!HotkeyFromKeyPress(VK_SHIFT, true, false, true, false, h));
    CHECK(!HotkeyFromKeyPress(VK_MENU, false, true, false, false, h));
    CHECK(!HotkeyFromKeyPress(VK_LWIN, false, false, false, true, h));
    CHECK(HotkeyFromKeyPress('7', true, false, true, false, h));
    CHECK(h.vk == '7');
    CHECK(h.mods == (MOD_CONTROL | MOD_SHIFT));
}

TEST(hotkey_check_rules) {
    AppSettings s;
    CHECK(CheckHotkey(s, HotkeyAction::ToggleStrobe, {MOD_CONTROL | MOD_SHIFT, '9'}) == HotkeyCheck::Ok);
    CHECK(CheckHotkey(s, HotkeyAction::ToggleStrobe, {0, VK_F8}) == HotkeyCheck::Ok);
    CHECK(CheckHotkey(s, HotkeyAction::ToggleStrobe, {0, 'Q'}) == HotkeyCheck::NeedsModifier);
    CHECK(CheckHotkey(s, HotkeyAction::ToggleStrobe, {MOD_ALT, VK_F4}) == HotkeyCheck::Unsupported);
    CHECK(CheckHotkey(s, HotkeyAction::ToggleStrobe, {MOD_WIN, 'D'}) == HotkeyCheck::Unsupported);
    CHECK(CheckHotkey(s, HotkeyAction::ToggleStrobe, {MOD_CONTROL, VK_SPACE}) == HotkeyCheck::Unsupported);
    // Ctrl+Shift+5 is panic: taking it for another action is a duplicate, keeping it is not.
    CHECK(CheckHotkey(s, HotkeyAction::NextProfile, s.panic) == HotkeyCheck::Duplicate);
    CHECK(CheckHotkey(s, HotkeyAction::Panic, s.panic) == HotkeyCheck::Ok);
}

TEST(default_hotkeys_are_all_valid_and_distinct) {
    AppSettings s;
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction action = static_cast<HotkeyAction>(i);
        CHECK(CheckHotkey(s, action, HotkeyOf(s, action)) == HotkeyCheck::Ok);
    }
}

TEST(step_profile_moves_one_and_stops_at_the_ends) {
    const std::vector<std::wstring> p = {L"Level 1", L"Level 2", L"Level 3"};
    CHECK(StepProfile(p, L"Level 1", 1) == L"Level 2");
    CHECK(StepProfile(p, L"Level 2", -1) == L"Level 1");
    CHECK(StepProfile(p, L"Level 3", 1).empty());
    CHECK(StepProfile(p, L"Level 1", -1).empty());
    CHECK(StepProfile(p, L"", 1) == L"Level 1");
    CHECK(StepProfile(p, L"gone", -1) == L"Level 3");
    CHECK(StepProfile({}, L"", 1).empty());
}

TEST(hotkeys_and_current_profile_round_trip) {
    std::wstring p = MakeTempDir() + L"config.ini";
    AppSettings s;
    s.toggle = {MOD_ALT, VK_F9};
    s.nextProfile = {MOD_CONTROL, VK_RIGHT};
    s.currentProfile = L"Level 4";
    SaveAppSettings(p, s);
    AppSettings back = LoadAppSettings(p);
    CHECK(back.toggle.mods == MOD_ALT);
    CHECK(back.toggle.vk == VK_F9);
    CHECK(back.nextProfile.mods == MOD_CONTROL);
    CHECK(back.nextProfile.vk == VK_RIGHT);
    CHECK(back.previousProfile.vk == '2');
    CHECK(back.currentProfile == L"Level 4");
}

TEST(old_config_gets_default_step_hotkeys) {
    std::wstring p = MakeTempDir() + L"config.ini";
    WriteTextFile(p, "[hotkeys]\r\ntoggle=CTRL+SHIFT+3\r\n");
    AppSettings s = LoadAppSettings(p);
    CHECK(s.previousProfile.vk == '2');
    CHECK(s.nextProfile.vk == '4');
    CHECK(s.nextProfile.mods == (MOD_CONTROL | MOD_SHIFT));
}
