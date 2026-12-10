#include "core/focus.h"

bool ShouldPauseForFocus(void* foreground, const FocusContext& ctx, bool wasPaused) {
    if (!ctx.targetAlive) return true;
    if (!foreground) return wasPaused;
    return foreground != ctx.target && foreground != ctx.overlay && foreground != ctx.trayOwner;
}
