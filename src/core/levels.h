#pragma once
#include <string>

#include "core/settings.h"

// Writes Level 1 to Level 8 into `profilesDir` the first time only. A file that exists is
// never touched, and once `settings.levelsSeeded` is set nothing is recreated, so a level the
// owner deleted stays deleted. Returns true when the flag changed and settings need saving.
bool SeedLevelProfiles(const std::wstring& profilesDir, AppSettings& settings);
