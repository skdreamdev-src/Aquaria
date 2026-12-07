# AQUARIA release checklist

Checks to make before a release, beyond the automated tests (`Scripts\RunTests.ps1`) and scripts. Each says what it checks and how. Record each result, with the machine, in `DEVELOPMENT_LOG.md`.

## Window mode and resolution (M31)

`Scripts\DisplayCheck.ps1 -Exe <package>\Windows\Aquaria.exe` checks the display path in a Development package: what the game asks of the engine and what the engine records. It runs offscreen, where the engine has no real window, so these checks must be made by hand, on a screen, with a package (Development or Shipping) started normally.

For each check, open Settings (O); the Graphics section begins with Window and Resolution.

1. **First start.** Delete or rename the package's `Saved` folder (Development: `<package>\Windows\Aquaria\Saved`; Shipping: `%LOCALAPPDATA%\Aquaria\Saved`), then start the game. Expect a borderless window covering the main screen, with no title bar. Window shows Borderless; Resolution shows "The screen's: W × H", the screen's own resolution, and its buttons are disabled.
2. **Windowed.** Press + on Window twice to reach Windowed. Expect a window with a title bar, smaller than the screen and fully on it, at the size shown under Resolution. A card in the middle of the screen asks "Keep this display? …" and counts down. Press Keep. The question goes, and the message says the display is kept.
3. **A window size.** Press - on Resolution. The window shrinks to the size shown. Close the panel (O) and hide the interface (H): the question stays. Wait without pressing anything. After 15 s the window returns to the size before, and a message says it went back.
4. **Fullscreen.** Press - on Window to reach Fullscreen. Expect the screen given to the game, with no other window or taskbar visible. Press - on Resolution once and Keep. Expect the picture to fill the screen at the lower resolution, scaled, and the log's "Display: trying" line to give the viewport that size (a different one means the engine replaced the resolution). Over Remote Desktop, or where the card lists no resolutions, Fullscreen offers only the screen's own.
5. **Black screen.** If a change leaves the screen black or out of range, wait 15 s without pressing anything. Expect the previous display to return.
6. **Restart.** Quit and start again. Expect the game to open in the display last kept, without first showing another.
7. **Closed while waiting.** Change Window, then quit before keeping it (Alt+F4). Start again. Expect the window to open at once in the display kept before the change, not the one left waiting, with no switch.
8. **Alt+Enter and F11.** From Borderless, press Alt+Enter. Expect a window, with no question asked; Settings shows Windowed. Press F11. Expect the full screen again, at the screen's own resolution; Settings shows the full-screen mode (Borderless, or Fullscreen if that was the last full-screen mode kept).
9. **Switching away.** In Borderless and in Fullscreen, press Alt+Tab to another program and back. Expect the game to come back as it was. Switching away from Fullscreen may take a moment, as the screen changes mode.
10. **A second monitor** (if one is attached). Note the monitor the game opens on and what each mode does there. The resolutions offered are those of the monitor the engine last used, else the main one; the game cannot be moved to another monitor from its settings (a known limit).
11. **Reset.** Press Reset to defaults and confirm. If the display changes, the question appears; keep it. Expect Borderless at the screen's own resolution.

Record for each screen tested: its size, the graphics card, each check's result, and anything shown wrongly.
