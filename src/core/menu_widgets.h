#pragma once

// The menu's own widgets, shared with sections that live in their own files. They also write to
// g_menuTextLog, so tests can read the text.
void MenuLabel(const char* text);
void MenuHint(const char* text);
bool MenuButton(const char* text);
bool MenuSegment(const char* text, bool active);
