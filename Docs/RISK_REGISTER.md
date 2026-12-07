# AQUARIA — Risk Register

| Risk | Impact | Mitigation |
|---|---|---|
| Scope becomes too large before a playable loop exists | High | Build one vertical slice first; defer advanced systems |
| Unreal version/toolchain mismatch | High | Inspect and verify before creating project files |
| Fish movement looks robotic | High | Prototype animation and movement early; use species-specific motion |
| Aquarium UI overwhelms the tank | High | Enforce aquarium-first composition and contextual panels |
| Filtration is only cosmetic | High | Implement separate mechanical, biological, and chemical behavior with tests |
| Water chemistry becomes opaque | Medium | Use clear cause-and-effect UI and documented simplified models |
| Too many actors/ticks hurt performance | High | Profile, batch simulation, use instancing and LODs |
| The renderer is too heavy for integrated graphics (measured in M28: on an Intel UHD 630 at 1080p only Low reaches 60 FPS; TSR runs at 2.5–15 FPS) | High | Auto picks Low and FXAA on an integrated chip; `Scripts/Capture.ps1` measures any machine; measure on a graphics card before promising 60 FPS at High |
| Save data breaks after schema changes | High | Version save format and add migrations |
| Blender exports are inconsistent | Medium | Verify one test asset and document pipeline before batch export |
| Overly realistic simulation becomes tedious | Medium | Tune for readability and player agency; make assumptions explicit |
| Visual asset workload grows too quickly | High | Establish reusable modular assets and content priorities |
| A package lacks content loaded by path, or keeps an older package's files (M29) | High | `Scripts/Package.ps1` checks the staged manifest for the effect materials and refuses a non-empty package folder unless `-Clean`; `Scripts/SmokeTest.ps1` checks a Shipping package runs |
| Paths near Windows' 260-character limit (M29: the longest is 228, in a Development package's own `Saved`) | Medium | Keep packages under `Saved/Packaged`; move the repository to a short path such as `D:\Dev\Aquaria` |
| A window mode or resolution the screen cannot show leaves it black (M31) | Medium | A change goes back by itself after 15 s unless kept, and is not written to the settings file or the engine's user settings until kept, so a game closed while one waits opens next with the display kept; Fullscreen offers only what the screen lists (the engine replaces any other); `Scripts/DisplayCheck.ps1` checks the path offscreen; `Docs/RELEASE_CHECKLIST.md` lists the checks on real screens, not yet made |
| Long play leaks memory, UObjects, handles or save size, fills the log, or drifts the simulation into invalid state (M32) | High | `Scripts/Soak.ps1` runs a packaged game for an hour at the fastest speed (about 900 game days) with four aquariums looked after, saves and loads every 30 game days, and fails on any error or unlisted warning, on growth of committed memory, UObjects, save size, handles or threads, and on any aquarium's validation or nitrogen-balance problem; run it before a release |
| A bought aquarium with a large filter cannot be cycled empty to "established" (M32 soak: on light feeding the Classic 100's canister settles near a tenth of its bacteria, and its KH ran out) | High | The next milestone: teach how to cycle an empty tank and judge "established" by what the filter keeps up with (ammonia and nitrite near zero), not by half its capacity grown |
