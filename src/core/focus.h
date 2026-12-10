#pragma once

// Window handles are passed as plain pointers so this stays free of Win32 types.
// Nothing here looks at processes: the game is whichever window was in front.
struct FocusContext {
    void* target = nullptr;     // The window that was in front when the strobe started.
    void* overlay = nullptr;    // Our own window. Focus moving to it is the menu opening.
    void* trayOwner = nullptr;  // Our hidden tray-menu window, the same.
    bool targetAlive = true;
};

// Whether the strobe should be paused now that `foreground` has the focus.
// A null foreground happens briefly during a switch, so it changes nothing.
// A target that no longer exists pauses for good: there is nothing to come back to.
bool ShouldPauseForFocus(void* foreground, const FocusContext& ctx, bool wasPaused);
