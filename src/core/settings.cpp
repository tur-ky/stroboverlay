#include "core/settings.h"

#include "core/hotkeys.h"

#include <algorithm>
#include <cwchar>
#include <cwctype>

static std::wstring ReadString(const std::wstring& file, const wchar_t* section,
                               const wchar_t* key) {
    wchar_t buf[512] = {0};
    GetPrivateProfileStringW(section, key, L"", buf, 512, file.c_str());
    return buf;
}

static bool ReadFlag(const std::wstring& file, const wchar_t* section, const wchar_t* key,
                     bool fallback) {
    return GetPrivateProfileIntW(section, key, fallback ? 1 : 0, file.c_str()) != 0;
}

static int ReadInt(const std::wstring& file, const wchar_t* section, const wchar_t* key, int lo,
                   int hi, int fallback) {
    std::wstring text = ReadString(file, section, key);
    if (text.empty()) return fallback;
    int value = _wtoi(text.c_str());
    return (value >= lo && value < hi) ? value : fallback;
}

static double ReadDouble(const std::wstring& file, const wchar_t* section, const wchar_t* key,
                         double loExclusive, double hi, double fallback) {
    std::wstring text = ReadString(file, section, key);
    if (text.empty()) return fallback;
    double value = _wtof(text.c_str());
    return (value > loExclusive && value < hi) ? value : fallback;
}

static uint32_t ParseColor(const std::wstring& text, uint32_t fallback) {
    if (text.size() != 6) return fallback;
    for (wchar_t c : text) {
        if (!iswxdigit(c)) return fallback;
    }
    return static_cast<uint32_t>(wcstoul(text.c_str(), nullptr, 16));
}

static StrobeSettings ReadStrobe(const std::wstring& file, StrobeSettings s) {
    TimingSettings& t = s.timing;
    std::wstring units = ReadString(file, L"overlay", L"units");
    if (!units.empty()) {
        t.mode = (_wcsicmp(units.c_str(), L"time") == 0) ? TimingMode::Ms : TimingMode::Frames;
    }
    t.onFrames = ReadInt(file, L"overlay", L"on_frames", 0, 10000, t.onFrames);
    t.offFrames = ReadInt(file, L"overlay", L"off_frames", 0, 10000, t.offFrames);
    t.onMs = ReadDouble(file, L"overlay", L"on_ms", -1e-9, 100000.0, t.onMs);
    t.offMs = ReadDouble(file, L"overlay", L"off_ms", -1e-9, 100000.0, t.offMs);

    t.jitterPct = ReadDouble(file, L"overlay", L"jitter_pct", 0.0, 90.0, t.jitterPct);

    std::wstring refresh = ReadString(file, L"overlay", L"refresh_hz");
    if (_wcsicmp(refresh.c_str(), L"auto") == 0) {
        s.refreshAuto = true;
    } else if (!refresh.empty()) {
        s.refreshAuto = false;
        t.refreshHz = ReadDouble(file, L"overlay", L"refresh_hz", 0.0, 10000.0, t.refreshHz);
    }

    std::wstring fill = ReadString(file, L"appearance", L"fill");
    if (!fill.empty()) {
        s.fill = (_wcsicmp(fill.c_str(), L"image") == 0) ? FillKind::Image : FillKind::Color;
    }
    s.colorRgb = ParseColor(ReadString(file, L"appearance", L"color"), s.colorRgb);
    std::wstring image = ReadString(file, L"appearance", L"image");
    if (!image.empty()) s.imageFile = image;

    s.maskEnabled = ReadFlag(file, L"mask", L"enabled", s.maskEnabled);
    std::wstring mask = ReadString(file, L"mask", L"file");
    if (!mask.empty()) s.maskFile = mask;
    s.maskInvert = ReadFlag(file, L"mask", L"invert", s.maskInvert);
    std::wstring source = ReadString(file, L"mask", L"source");
    if (!source.empty()) {
        s.maskSource = (_wcsicmp(source.c_str(), L"shape") == 0) ? MaskSource::Shape
                                                                  : MaskSource::Image;
    }
    s.maskRadiusPct = ReadInt(file, L"mask", L"radius_pct", 0, 101, s.maskRadiusPct);
    s.maskFeatherPct = ReadInt(file, L"mask", L"feather_pct", 0, 101, s.maskFeatherPct);
    s.maskStrengthPct = ReadInt(file, L"mask", L"strength_pct", 0, 101, s.maskStrengthPct);
    s.maskNoShape = ReadFlag(file, L"mask", L"no_shape", s.maskNoShape);

    SessionPlan& p = s.session;
    p.ramp = ReadFlag(file, L"session", L"ramp", p.ramp);
    p.minutes = ReadInt(file, L"session", L"minutes", 1, 601, p.minutes);
    p.steps = ReadInt(file, L"session", L"steps", 1, 101, p.steps);
    p.strobeFrom = ReadDouble(file, L"session", L"strobe_from", -1e-9, 100000.0, p.strobeFrom);
    p.strobeTo = ReadDouble(file, L"session", L"strobe_to", -1e-9, 100000.0, p.strobeTo);
    p.visibleFrom = ReadDouble(file, L"session", L"visible_from", -1e-9, 100000.0, p.visibleFrom);
    p.visibleTo = ReadDouble(file, L"session", L"visible_to", -1e-9, 100000.0, p.visibleTo);
    p.workSeconds = ReadInt(file, L"session", L"work_seconds", 1, 3601, p.workSeconds);
    p.restSeconds = ReadInt(file, L"session", L"rest_seconds", 0, 3601, p.restSeconds);
    ClampSession(p);
    return s;
}

// True when the text has a character the ANSI code page can't hold.
static bool NeedsUnicode(const std::wstring& text) {
    if (text.empty()) return false;
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text.c_str(), static_cast<int>(text.size()),
                        nullptr, 0, nullptr, &lossy);
    return lossy != FALSE;
}

// The profile API writes a file in the ANSI code page unless the file is already UTF-16, so an
// image name with other characters would come back as "?". Rewrites the file as UTF-16LE with a
// BOM, keeping every line, so such values survive. Only done when a value needs it, so a plain
// config.ini stays the text file people edit by hand.
static void EnsureUnicodeFile(const std::wstring& file) {
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    std::string bytes;
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{};
        if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (1 << 24)) {
            bytes.resize(static_cast<size_t>(size.QuadPart));
            DWORD read = 0;
            if (!ReadFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)) read = 0;
            bytes.resize(read);
        }
        CloseHandle(h);
    }
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
        static_cast<unsigned char>(bytes[1]) == 0xFE) {
        return;  // Already UTF-16LE.
    }
    std::wstring text;
    if (!bytes.empty()) {
        const int n = MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
        text.resize(static_cast<size_t>(n));
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), text.data(), n);
    }
    h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    const wchar_t bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(h, &bom, sizeof(bom), &written, nullptr);
    if (!text.empty()) {
        WriteFile(h, text.data(), static_cast<DWORD>(text.size() * sizeof(wchar_t)), &written, nullptr);
    }
    CloseHandle(h);
}

static void WriteValue(const std::wstring& file, const wchar_t* section, const wchar_t* key,
                       const std::wstring& value) {
    if (NeedsUnicode(value)) EnsureUnicodeFile(file);
    WritePrivateProfileStringW(section, key, value.c_str(), file.c_str());
}

static std::wstring FormatDouble(double value) {
    wchar_t buf[64];
    swprintf_s(buf, L"%.10g", value);
    return buf;
}

static void WriteStrobe(const std::wstring& file, const StrobeSettings& s) {
    const TimingSettings& t = s.timing;
    WriteValue(file, L"overlay", L"units", t.mode == TimingMode::Ms ? L"time" : L"frames");
    WriteValue(file, L"overlay", L"on_frames", std::to_wstring(t.onFrames));
    WriteValue(file, L"overlay", L"off_frames", std::to_wstring(t.offFrames));
    WriteValue(file, L"overlay", L"on_ms", FormatDouble(t.onMs));
    WriteValue(file, L"overlay", L"off_ms", FormatDouble(t.offMs));
    WriteValue(file, L"overlay", L"jitter_pct", FormatDouble(t.jitterPct));
    WriteValue(file, L"overlay", L"refresh_hz", s.refreshAuto ? L"auto" : FormatDouble(t.refreshHz));

    wchar_t color[16];
    swprintf_s(color, L"%06X", s.colorRgb & 0xFFFFFF);
    WriteValue(file, L"appearance", L"fill", s.fill == FillKind::Image ? L"image" : L"color");
    WriteValue(file, L"appearance", L"color", color);
    WriteValue(file, L"appearance", L"image", s.imageFile);

    WriteValue(file, L"mask", L"enabled", s.maskEnabled ? L"1" : L"0");
    WriteValue(file, L"mask", L"file", s.maskFile);
    WriteValue(file, L"mask", L"invert", s.maskInvert ? L"1" : L"0");
    WriteValue(file, L"mask", L"source", s.maskSource == MaskSource::Shape ? L"shape" : L"image");
    WriteValue(file, L"mask", L"radius_pct", std::to_wstring(s.maskRadiusPct));
    WriteValue(file, L"mask", L"feather_pct", std::to_wstring(s.maskFeatherPct));
    WriteValue(file, L"mask", L"strength_pct", std::to_wstring(s.maskStrengthPct));
    WriteValue(file, L"mask", L"no_shape", s.maskNoShape ? L"1" : L"0");

    const SessionPlan& p = s.session;
    WriteValue(file, L"session", L"ramp", p.ramp ? L"1" : L"0");
    WriteValue(file, L"session", L"minutes", std::to_wstring(p.minutes));
    WriteValue(file, L"session", L"steps", std::to_wstring(p.steps));
    WriteValue(file, L"session", L"strobe_from", FormatDouble(p.strobeFrom));
    WriteValue(file, L"session", L"strobe_to", FormatDouble(p.strobeTo));
    WriteValue(file, L"session", L"visible_from", FormatDouble(p.visibleFrom));
    WriteValue(file, L"session", L"visible_to", FormatDouble(p.visibleTo));
    WriteValue(file, L"session", L"work_seconds", std::to_wstring(p.workSeconds));
    WriteValue(file, L"session", L"rest_seconds", std::to_wstring(p.restSeconds));
}

static void ReadHotkey(const std::wstring& file, const wchar_t* key, Hotkey& hotkey) {
    Hotkey parsed;
    if (ParseHotkey(ReadString(file, L"hotkeys", key), parsed)) hotkey = parsed;
}

static void WriteHotkey(const std::wstring& file, const wchar_t* key, const Hotkey& hotkey) {
    Hotkey existing;
    if (ParseHotkey(ReadString(file, L"hotkeys", key), existing) && existing.mods == hotkey.mods &&
        existing.vk == hotkey.vk) {
        return;
    }
    WriteValue(file, L"hotkeys", key, FormatHotkey(hotkey));
}

AppSettings LoadAppSettings(const std::wstring& iniPath) {
    AppSettings s;
    StrobeSettings defaults;
    defaults.refreshAuto = true;
    s.strobe = ReadStrobe(iniPath, defaults);
    s.monitor = ReadString(iniPath, L"display", L"monitor");
    s.pauseOnFocusLoss = ReadFlag(iniPath, L"display", L"pause_on_focus_loss", s.pauseOnFocusLoss);
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction action = static_cast<HotkeyAction>(i);
        ReadHotkey(iniPath, HotkeyActionKey(action), HotkeyOf(s, action));
    }
    s.currentProfile = ReadString(iniPath, L"profiles", L"current");
    s.levelsSeeded = ReadFlag(iniPath, L"profiles", L"levels_seeded", false);
    return s;
}

void SaveAppSettings(const std::wstring& iniPath, const AppSettings& settings) {
    WriteStrobe(iniPath, settings.strobe);
    WriteValue(iniPath, L"display", L"monitor", settings.monitor);
    WriteValue(iniPath, L"profiles", L"levels_seeded", settings.levelsSeeded ? L"1" : L"0");
    WriteValue(iniPath, L"display", L"pause_on_focus_loss", settings.pauseOnFocusLoss ? L"1" : L"0");
    WriteValue(iniPath, L"profiles", L"current", settings.currentProfile);
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction action = static_cast<HotkeyAction>(i);
        WriteHotkey(iniPath, HotkeyActionKey(action), HotkeyOf(settings, action));
    }
}

StrobeSettings LoadProfile(const std::wstring& path, const StrobeSettings& base) {
    return ReadStrobe(path, base);
}

void SaveProfile(const std::wstring& path, const StrobeSettings& settings) {
    WriteStrobe(path, settings);
}

std::vector<std::wstring> ListProfiles(const std::wstring& dir) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((dir + L"*.ini").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return names;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = data.cFileName;
        names.push_back(name.substr(0, name.size() - 4));
    } while (FindNextFileW(find, &data));
    FindClose(find);
    std::sort(names.begin(), names.end());
    return names;
}

std::wstring StepProfile(const std::vector<std::wstring>& profiles, const std::wstring& current,
                         int direction) {
    if (profiles.empty()) return L"";
    const auto it = std::find(profiles.begin(), profiles.end(), current);
    if (it == profiles.end()) return direction > 0 ? profiles.front() : profiles.back();
    const ptrdiff_t index = (it - profiles.begin()) + (direction > 0 ? 1 : -1);
    if (index < 0 || index >= static_cast<ptrdiff_t>(profiles.size())) return L"";
    return profiles[static_cast<size_t>(index)];
}

bool IsValidProfileName(const std::wstring& name) {
    if (name.empty() || name.size() > 64) return false;
    if (name.back() == L'.' || name.back() == L' ') return false;
    for (wchar_t c : name) {
        if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) return false;
    }
    static const wchar_t* const reserved[] = {L"CON", L"PRN", L"AUX", L"NUL"};
    for (const wchar_t* r : reserved) {
        if (_wcsicmp(name.c_str(), r) == 0) return false;
    }
    if (name.size() == 4 && iswdigit(name[3]) && name[3] != L'0') {
        std::wstring stem = name.substr(0, 3);
        if (_wcsicmp(stem.c_str(), L"COM") == 0 || _wcsicmp(stem.c_str(), L"LPT") == 0) {
            return false;
        }
    }
    return true;
}

bool ParseHotkey(const std::wstring& text, Hotkey& out) {
    std::wstring ks = text;
    ks.erase(std::remove_if(ks.begin(), ks.end(), ::iswspace), ks.end());
    std::transform(ks.begin(), ks.end(), ks.begin(), ::towupper);

    Hotkey parsed;
    if (ks.find(L"CTRL+") != std::wstring::npos) parsed.mods |= MOD_CONTROL;
    if (ks.find(L"ALT+") != std::wstring::npos) parsed.mods |= MOD_ALT;
    if (ks.find(L"SHIFT+") != std::wstring::npos) parsed.mods |= MOD_SHIFT;

    size_t plus = ks.rfind(L'+');
    std::wstring key = (plus == std::wstring::npos) ? ks : ks.substr(plus + 1);
    if (key == L"UP") {
        parsed.vk = VK_UP;
    } else if (key == L"DOWN") {
        parsed.vk = VK_DOWN;
    } else if (key == L"LEFT") {
        parsed.vk = VK_LEFT;
    } else if (key == L"RIGHT") {
        parsed.vk = VK_RIGHT;
    } else if (key.size() > 1 && key[0] == L'F' && iswdigit(key[1])) {
        int n = _wtoi(key.c_str() + 1);
        if (n >= 1 && n <= 24) parsed.vk = VK_F1 + (n - 1);
    } else if (key.size() == 1 && iswalnum(key[0])) {
        parsed.vk = key[0];
    }
    if (parsed.vk == 0) return false;
    out = parsed;
    return true;
}

static bool FileExists(const std::wstring& path) {
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring ProbeMissingAssets(const std::wstring& exeDir, StrobeSettings& settings) {
    std::wstring warning;
    if (settings.fill == FillKind::Image && !FileExists(exeDir + settings.imageFile)) {
        if (!settings.imageFile.empty()) warning = L"Missing image: " + settings.imageFile;
        settings.fill = FillKind::Color;
    }
    // A shape mask is generated, so it has no file to miss.
    if (settings.maskEnabled && settings.maskSource == MaskSource::Image &&
        !FileExists(exeDir + settings.maskFile)) {
        if (!settings.maskFile.empty()) {
            if (!warning.empty()) warning += L". ";
            warning += L"Missing mask: " + settings.maskFile;
        }
        settings.maskEnabled = false;
    }
    return warning;
}

Durations StrobeDurations(const StrobeSettings& settings, double monitorHz) {
    TimingSettings timing = settings.timing;
    if (settings.refreshAuto) timing.refreshHz = monitorHz;
    return ResolveDurations(timing);
}

bool NeedsRecompose(const StrobeSettings& before, const StrobeSettings& after) {
    return before.fill != after.fill || before.colorRgb != after.colorRgb ||
           before.imageFile != after.imageFile || before.maskEnabled != after.maskEnabled ||
           before.maskFile != after.maskFile || before.maskInvert != after.maskInvert ||
           before.maskSource != after.maskSource || before.maskRadiusPct != after.maskRadiusPct ||
           before.maskFeatherPct != after.maskFeatherPct ||
           before.maskStrengthPct != after.maskStrengthPct ||
           before.maskNoShape != after.maskNoShape;
}
