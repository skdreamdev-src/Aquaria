# AQUARIA release checklist

How to make a release, and the checks to make by hand beyond the automated tests and scripts. Each check says what it checks and how. Record each result, with the machine, in `DEVELOPMENT_LOG.md`.

## Release procedure (M36)

Run every command from the repository root, as `powershell -ExecutionPolicy Bypass -File Scripts\<script>.ps1 …`. Never run two of them at once, and do not build or run the editor while one runs.

1. **Decide what is released.**
   - Set the version in `Config\DefaultGame.ini` (`ProjectVersion`, major.minor.patch). The executables, the Help panel and the log take it from there.
   - Check `CompanyName` and `CopyrightNotice` there. They are "AQUARIA" and "Copyright 2026 AQUARIA": the owner chose to keep them (2026-12-08).
   - Read `Docs\PLAYER_GUIDE.md` against the game as it is now.
   - Commit everything. A release is made from a commit, with no uncommitted changes and no untracked files.
   - Hold the GitHub sync: create the file `.git\aquaria-sync.hold`. The sync otherwise commits on its own (at each prompt, and daily), and `ReleaseCheck.ps1` would find a commit other than the one packaged. The sync ignores a hold older than 12 hours.
2. **The automated tests.** `RunTests.ps1`: every test passes.
3. **The Development package.** `Package.ps1 -Configuration Development -Clean`. Then, on it:
   - `DisplayCheck.ps1 -Exe Saved\Packaged\Development\Windows\Aquaria.exe`;
   - `AutoSaveCheck.ps1 -Exe Saved\Packaged\Development\Windows\Aquaria.exe`;
   - `Soak.ps1 -Minutes 60`.
4. **The Shipping package.** `Package.ps1 -Configuration Shipping -Clean`.
5. **The release check.** `ReleaseCheck.ps1 -Zip`. It checks both packages:
   - they were made from the commit checked out, with no uncommitted changes, at the version set;
   - both executables carry the name, version, company, copyright and icon;
   - the player guide, the Visual C++ runtime's installer, the effect materials and the art are in them;
   - Shipping holds no debug symbols, which are kept beside it;
   - each runs for 60 s.

   Then it archives the Shipping package as `Saved\Release\AQUARIA-<version>-Windows.zip`, with its SHA-256 in a `.sha256` file beside it. It refuses to make the archive if anything failed.
6. **On a screen.** Make the checks below with that Shipping package, unpacked from the archive into a folder of its own, and with the Development package where they say so.
7. **On a clean PC.** On a Windows 10 or 11 PC (or Windows Sandbox) where the game has never run and the Visual C++ runtime is not installed, unpack the archive and start `Aquaria.exe`. Expect the starter to say the runtime is missing and offer to install it. Accept: expect the runtime's installer (it asks for administrator rights), then the game. Starting the game's own executable (`Aquaria\Binaries\Win64\…`) skips this offer: players start `Aquaria.exe`.
8. **Record** the version, the commit, the archive's SHA-256, each check's result and the machines in `DEVELOPMENT_LOG.md`, and tag the commit (`git tag v<version>`).
9. **Publish.** Delete `.git\aquaria-sync.hold`. Commit the log, then run `Scripts\Sync\Sync-GitHub.ps1 -Reason milestone`, which pushes `main` and the new tag.
10. **The release page** (from 1.1.1). First look through the archive for anything private: the terms the sync masks, the home folder, an email address, the engine's machine ids. The game's executable holds a few source-file paths under the project folder; the published session transcripts show that folder anyway. Then put the archive and its `.sha256` on a GitHub release page, as skdreamdev-src, without switching the GitHub CLI's active account:

    ```powershell
    $env:GH_TOKEN = gh auth token -h github.com -u skdreamdev-src
    gh release create v<version> Saved\Release\AQUARIA-<version>-Windows.zip Saved\Release\AQUARIA-<version>-Windows.zip.sha256 --repo skdreamdev-src/Aquaria --title "AQUARIA <version>" --notes-file <notes.md> --verify-tag --latest
    Remove-Item Env:GH_TOKEN
    ```

    The notes are for players: what is new, how to start the game, the SHA-256 and the known issues. Check that the digest GitHub shows for the archive equals its SHA-256.

What a release does not have yet: an installer (the archive is unpacked anywhere, and the player starts `Aquaria.exe`), a code signature (Windows SmartScreen may warn on the first start), and measured performance on a discrete GPU. Before signing the starter, clear the security directory entry left from the engine's stripped signature (UAT's resource patch keeps it).

## The executables (M36)

`ReleaseCheck.ps1` checks the version information and the icon's images. These checks look at them as a player sees them.

1. **Explorer.** In the unpacked Shipping folder, `Aquaria.exe` shows the AQUARIA icon (a fish in a tile of aquarium water), sharp in each of Explorer's views (Details, Medium icons, Extra large icons).
2. **Properties.** Right-click `Aquaria.exe` → Properties → Details. Expect the file description and product name AQUARIA, the product version `<version>` and the copyright from `DefaultGame.ini`.
3. **The taskbar and the window.** Start the game. Expect the AQUARIA icon on the taskbar and in Alt+Tab, and the window's title AQUARIA.
4. **The version in the game.** Press F1 and scroll to the end. Expect "AQUARIA <version>".

Record each check's result.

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

## The aquascape's art (M37–M40)

The tests check the meshes (inside their items' shapes, or the fish within their swim bounds; coloured, within budget) and that the tank draws them; `ReleaseCheck.ps1` checks they are in the packages. These checks look at them on a screen.

1. **The starting aquarium.** Start a new game with a Shipping package. Expect the stones, the slate and the driftwood drawn as rocks and wood (mottled stone, layered slate, a brown grooved branch), not as smooth coloured shapes. Expect no item to poke through the glass or float above the sand.
2. **Each item.** In construction mode (B), place a river stone, a lava rock, a slate slab and a driftwood branch. Expect the ghost to show the item's art, then the placed item to look as its ghost did. Place a few of each: expect them not all alike (an item has two or three looks).
3. **Saving keeps the looks.** Note how the placed items look, save (F5), quit, start again and load (F9). Expect every item to look as it did.
4. **Lit and unlit.** Watch through a day in the game (the light turns off at night). Expect the stones and wood to read in both, with no item glowing or turning black.
5. **Low quality.** In Settings set Graphics Low, then Epic. Expect the art at both.
6. **The plants (M38).** Expect the starting aquarium's plants drawn as plants (ribbon-leaved Vallisneria, dark Java ferns on their rhizomes, low carpet patches with ragged edges), not as green shapes. Place an Amazon sword once it is unlocked. Expect the plants to sway slowly and gently, the tips most, never pulling free of the sand, and the leaves to look right from behind as well as from the front (C steps through the front, top and side views). Expect a plant's ghost and selection marker to be its plain shape.
   - Place a Vallisneria and a sword at their smallest, against the front glass and in a back corner. Watch them sway for a minute from the front and the sides: expect no leaf through the glass.
7. **Reduced motion stills the plants.** In Settings turn Reduced motion on. Expect every plant to stop at once and stay still. Turn it off: expect them to sway again.
8. **The plants grow.** Run the game at 6 h/s for a few game days. Expect young plants to grow taller as their shapes did, still swaying, with no leaf through the glass.
9. **The pace.** With a Development package and the graphics the game chose, press the console key (` or ~, under Esc) and type `stat unit`. Watch each view (C) while the plants sway. Expect Frame at about 16.7 ms (the frame limit's 60 FPS) wherever the GPU's time stays below that. This machine's Intel UHD 630 needs about 9 ms at Low at 1280 × 720, and about 14 ms at 1920 × 1080 (12.5 ms before M40's fill light; at its slowest twentieth of frames 17 ms, so expect an occasional frame over 16.7 ms there). A soak cannot check this offscreen: with the screen off it reads about 48 FPS (M38).
10. **The fish (M39).** Expect each species in the starting aquarium drawn as itself, not as an oval and a cone: neon tetras with a blue line over a red rear belly, bronze corydoras with a flat belly and barbels, and so on (`ART_AND_ASSET_PIPELINE.md` §9 describes each). Buy one of each other species as it is unlocked. Expect each fish's body to flex as it swims, the tail most and the head barely, faster when it hurries, and its fins to look right from both sides (C: front, top and side views). Expect the fish of a school to differ a little in size and tone (M43), none bigger than the rest of its kind by much, and each to keep its look after a save and load.
   - Watch a school close up (zoom in) for a minute. Expect no fin or tail through the glass, the sand, the surface or a stone, and no fish flickering or ghosting as it bends (anti-aliasing at Epic uses the bend's motion).
   - Expect a dead fish to lie still and straight, on its side.
11. **The tank's setting (M40).** With the light on, expect sand with visible grain and small pebbles (not a flat colour), not washed out to white; its front face, seen through the glass, reading as sand behind the glass (lighter at the top), not as a dark band (M42); the stand's open cabinet dark at every quality level; a deep blue backdrop glowing softly just above the sand; the fish's sides lit in their colours, the gouramis' pearl spots and orange throats showing even near the front glass; and no bright or dark dots along the edges of stones, plants or shadows. Expect the equipment to read as dark hoses, black cables, a glassy heater tube and a satin light bar, sitting back from the aquarium. Since M41 the bodies are modelled: a heater with a ribbed glass tube under a head with a dial, a slotted intake strainer, a slim light bar, a pump on feet, a porous air stone and a feeder with a dial; none should show stripes, holes or parts inside out. Expect nothing to hang in the air: the light bar's ends on brackets, on the rim or on its arms to the side glass; the pump's feet on the shelf; the airline into the pump's back; an internal filter's nozzle out of its housing; a hang-on-back's intake tube into its lid and its rail against the glass.
   - Set the air pump to run always (its panel). Expect its bubbles to rise as bright, clear beads, not dark dots, by day and, fainter, at night.
   - Watch through the evening. Expect the backdrop's glow, the sand's front face and the fill light to go off with the tank's light at its timer, and the tank to be dark at night (the room's light only), not lit from the front.
   - Let an algae film build on the glass (skip cleaning it for some days at a faster speed). Expect the backdrop to turn duller and greener, its glow dimmer, never brighter.
   - Turn the camera slowly along the front (C, then zoom). Expect the sand's pattern not to shimmer or show a seam where it repeats (every 20 cm).

Record each check's result.
