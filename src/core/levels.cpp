#include "core/levels.h"

namespace {

const int kLevelCount = 8;
// Game visible is fixed and Strobe grows, so each level hides more of the game. These steps
// are an estimate of a sensible curve, modelled on how commercial strobe eyewear steps
// difficulty. They are not measured.
const double kVisibleMs = 100.0;
const double kStrobeMs[kLevelCount] = {65, 90, 120, 160, 220, 300, 450, 700};

bool FileExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

}  // namespace

bool SeedLevelProfiles(const std::wstring& profilesDir, AppSettings& settings) {
    if (settings.levelsSeeded) return false;
    std::wstring folder = profilesDir;
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();
    CreateDirectoryW(folder.c_str(), nullptr);

    for (int i = 0; i < kLevelCount; ++i) {
        const std::wstring path = folder + L"\\Level " + std::to_wstring(i + 1) + L".ini";
        if (FileExists(path)) continue;
        StrobeSettings level;
        level.timing.mode = TimingMode::Ms;
        level.timing.onMs = kStrobeMs[i];
        level.timing.offMs = kVisibleMs;
        level.refreshAuto = true;
        level.fill = FillKind::Color;
        level.colorRgb = 0x000000;
        level.maskEnabled = false;
        SaveProfile(path, level);
    }
    settings.levelsSeeded = true;
    return true;
}
