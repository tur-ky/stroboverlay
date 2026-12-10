#pragma once
#include "core/menu.h"

void DrawProgress(MenuContext& ctx, MenuActions& actions);

// While a test runs it owns the whole screen and the panel stays hidden. Esc stops the test and
// never closes the menu.
MenuActions DrawRunningTest(MenuContext& ctx);
