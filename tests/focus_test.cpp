#include "core/focus.h"
#include "test.h"

namespace {
int g_game, g_other, g_overlay, g_tray;

FocusContext Context() {
    FocusContext c;
    c.target = &g_game;
    c.overlay = &g_overlay;
    c.trayOwner = &g_tray;
    return c;
}
}  // namespace

TEST(focus_pauses_when_another_window_takes_over) {
    CHECK(ShouldPauseForFocus(&g_other, Context(), false));
}

TEST(focus_resumes_when_the_target_returns) {
    CHECK(!ShouldPauseForFocus(&g_game, Context(), true));
}

TEST(focus_on_our_own_windows_is_not_a_loss) {
    CHECK(!ShouldPauseForFocus(&g_overlay, Context(), false));
    CHECK(!ShouldPauseForFocus(&g_tray, Context(), false));
}

TEST(focus_null_foreground_changes_nothing) {
    CHECK(!ShouldPauseForFocus(nullptr, Context(), false));
    CHECK(ShouldPauseForFocus(nullptr, Context(), true));
}

TEST(focus_destroyed_target_stays_paused) {
    FocusContext c = Context();
    c.targetAlive = false;
    CHECK(ShouldPauseForFocus(&g_game, c, false));
    CHECK(ShouldPauseForFocus(&g_overlay, c, false));
    CHECK(ShouldPauseForFocus(nullptr, c, false));
}
