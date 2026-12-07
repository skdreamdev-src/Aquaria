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

## Keeping the player's progress (M34)

`Scripts\AutoSaveCheck.ps1 -Exe <package>\Windows\Aquaria.exe` checks a Development package offscreen: a first start saves on the timer and on quitting, the next start goes on from that save, a new aquarium sets the saves aside, the start after it begins new, and a second copy started while one runs neither loads nor saves. Quitting there is the console's `quit`. These checks make sure that the ways a player really closes the game save too. Use a Shipping package where it says so (its saves are in `%LOCALAPPDATA%\Aquaria\Saved\SaveGames\Aquaria`; a Development package's in `<package>\Windows\Aquaria\Saved\SaveGames\Aquaria`). Set aside any saves there first, and put them back after.

1. **First start.** With no save, start the game. Expect the message "A new aquarium. It is saved by itself as you play and when you quit…". Open Settings (O): the first card, *Your aquarium*, says it is saved by itself every 5 minutes and when you quit, and "Not saved yet: this aquarium is new."
2. **Closing the window.** In Windowed mode, feed the fish (F) and note the clock on the status strip. Close the window with its X button. Expect `quick.json` in the save folder. Start again. Expect "Welcome back: your aquarium goes on from Day …", at the time noted (a few seconds later at most).
3. **Alt+F4.** In Borderless, press Alt+F4, and start again. Expect the same.
4. **Every 5 minutes.** Leave the game running for 6 minutes. Expect `quick.json`'s modified time to change without anything pressed. Settings shows "Last saved: … at <your clock>".
5. **Start a new aquarium.** In Settings, press Start a new aquarium. It asks to confirm: press it again. Expect the aquarium to start again, with the message naming `quick.set-aside.json`. Expect `quick.set-aside.json` and `quick.set-aside.backup.json` in the save folder. Quit and start again. Expect the new aquarium, not the one set aside.
6. **A save that cannot be loaded.** Quit, and replace `quick.json` and `quick.backup.json` with a text file holding `{`. Start. Expect a problem message ("The saved aquarium could not be loaded (it is damaged), so a new one has started, and is saved by itself. The old save is kept in the save folder as quick.set-aside….json"). Expect that file and its `.backup.json` to hold the `{`, and Settings to say it is saved by itself.
7. **Two copies.** With the game running, start it a second time. Expect the second copy to show "Another copy of the game is running…", Settings there to say nothing is saved by itself, and its Start a new aquarium to be greyed. Quit the second, then the first: expect the first's aquarium on the next start.
8. **Shipping.** Repeat 2 with a Shipping package.

Record each check's result.

## Help and the player guide (M35)

The tests check the Help panel's controls against the keys the game reads, and the player guide word for word against the panel. `Scripts\Package.ps1` checks the guide is beside the game. These checks make sure a player can read them and open the guide. Use a Shipping package where it says so.

1. **The panel.** Start the game and press F1. Expect the Help panel on the right, beginning with *Getting started*, and the strip's Help button lit. Scroll to the end: the five groups of controls, *Words the game uses* and *The player guide*. Press F1 again: it closes. Press H, then F1: the interface comes back with the panel open.
2. **Every key does what it says.** Go down the panel's controls and press each key (in construction mode for its group, after Enter for the buttons). Note any that does something else or nothing.
3. **Read at the largest sizes.** In Settings set Interface size 150% and Text size Larger, then open Help. Expect every line readable, the keys' column wrapping inside its width, nothing cut off, and the status strip clear of the panel. Repeat with High contrast on.
4. **Open the guide.** In Borderless, press Open the guide. Expect the guide in the system's text editor (Notepad, unless the player chose another for `.txt` files), the message "The player guide opens in your text editor.", and the game still running behind it. Switch back with Alt+Tab. Repeat in Fullscreen; the game may leave the full screen while the editor has it, and must come back as it was.
5. **The guide's text.** In that editor, read the guide from start to end: it is Markdown read as plain text. Note anything hard to follow.
6. **Shipping.** Repeat 1 and 4 with a Shipping package (it writes no log, so the Help panel's guide line, "The player guide says more: <path>", shows where it found the guide).

Record each check's result.
