#pragma once
#include "core/anticipation_test.h"

// Draws the test over the whole monitor, on ImGui's background layer: opaque black, a white
// line and a white dot.
void DrawAnticipationTest(const AnticipationView& view, float dpiScale);
