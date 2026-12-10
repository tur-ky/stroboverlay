# stroboverlay

A stroboscopic vision-training overlay for Windows. It flashes a layer over whatever is on screen, with a menu that stays hidden until you call it.

## Use

| Hotkey | Does |
| --- | --- |
| `Ctrl+Shift+1` | Open or close the menu |
| `Ctrl+Shift+2` | Previous profile |
| `Ctrl+Shift+3` | Start or stop the strobe |
| `Ctrl+Shift+4` | Next profile |
| `Ctrl+Shift+5` | Quit |

`Esc` also closes the menu, and the menu has a Quit button. Change any hotkey in the Hotkeys section. The previous and next profile hotkeys go through Profiles in name order, so the built-in Level 1 to Level 8 step up one at a time.

A tray icon stays for the whole run: left click opens the menu, right click starts or stops the strobe or quits. While the strobe is on, it pauses when another window takes the focus and resumes when you go back (Display, on by default).

The overlay is an ordinary always-on-top window, so it shows over games in borderless, not exclusive fullscreen. Opening the menu takes focus like alt-tab, and closing it gives focus back.

## Menu

- **Timing:** how long the strobe is drawn (`Strobe`) and how long the game shows through (`Game visible`), in milliseconds or frames, plus `Jitter` to make the rhythm unpredictable. The flash rate and duty show under the sliders. Frames mode locks each phase to compositor ticks.
- **Appearance:** draw a color or an image on each strobe.
- **Mask:** limit where the strobe draws, from an image (white draws, black leaves the game visible, grey is partial) or a generated shape: crosshair hole, tunnel, peripheral only or an even dim, with size, soft edge and strength.
- **Profiles:** save and load timing, appearance and mask together. Level 1 to Level 8 are written the first time.
- **Display:** pick which monitor gets the overlay, and whether switching windows pauses the strobe.
- **Session:** run the strobe for a set length with work and rest intervals, optionally ramping the timing over a number of steps.
- **Progress:** the anticipation test (a dot moves toward a line and vanishes; click when it would reach it) with your scores over time, saved in `stats\test_scores.csv`.
- **Hotkeys:** click a hotkey, then press the new keys.

Imported images, masks and profiles live in `images\`, `masks\` and `profiles\` beside the exe.

## Build

Needs Visual Studio 2022 with the C++ tools and a Windows 10 or 11 SDK. Run `build.bat`, which produces `bin\Release\stroboverlay.exe`. Tests are in `bin\Release\core_tests.exe`.

Dear ImGui is vendored in `third_party\imgui`, under its MIT license.
