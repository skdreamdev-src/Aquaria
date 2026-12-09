# AQUARIA — Development Log

Concise record of decisions, completed work, verification results and known issues. Newest entry first.

---

## 2026-12-08 — Release of AQUARIA 1.1.1

The release procedure (`RELEASE_CHECKLIST.md`) was run on version 1.1.1, commit `cf467ad`, with no uncommitted changes or untracked files. Machine: as for 1.0.0 (Intel Core i7-8700, 64 GB, Intel UHD Graphics 630, DirectX 11, driver 26.20.100.7642, Windows 11 Pro 10.0.26200).

What is new since 1.1.0. No save or settings version changed (saves 16, settings 4):
- the room round the aquarium is lit: a soft, warm room light in front of the aquarium in view and above it, a wall behind it and a wood floor under it (the entry "The room's light, wall and floor" below);
- a capture run can record a video (`Capture.ps1 -Video`; the entry "A video, and the capture logs published" below). Players never see it.

### Results, step by step
1. **What is released:** version 1.1.1. The company and copyright stay "AQUARIA" and "Copyright 2026 AQUARIA". The player guide needed no change: the room's light changes only what is seen round the aquarium, which the guide does not describe.
2. **The automated tests:** 327 of 327, on the release commit.
3. **The Development package:** `Package.ps1 -Configuration Development -Clean`, 1,039 MB. On it:
   - `DisplayCheck.ps1`: OK.
   - `AutoSaveCheck.ps1`: OK, all five runs.
   - `Soak.ps1 -Minutes 60` (`Saved/Soak/v1.1.1`): OK. Four aquariums, kept as a careful player would:
     - 3,600 s, game days 0 to 899.7.
     - Fish went from 20 to 50, and none died.
     - 30 saves and loads, none with a problem. The largest save was 70.2 KB, saved in 39 ms or less and loaded in 9.0 ms or less.
     - Committed memory 457.5 → 457.8 MB (second quarter to last). Objects alive: 35,870 in both. From the second quarter on, 675–677 handles and 36–37 threads.
     - No warning, error or state problem.
     - 56.1–60.0 FPS in the 240 samples.
     - Three frames took over half a second:
       - 619 ms at 1,216 s (game day 304), in the 15 s just after a save and load;
       - 615 ms at 2,251 s (day 563);
       - 578 ms at 2,551 s (day 638).

       No save fell in the other two's 15 s, and no warning or error was logged. The next slowest frame took 158 ms. 1.1.0's soak had one such frame (623 ms).
     - The care given: 14,614 feedings, 498 water changes, 88 media rinsed, 8 replaced, 1,404 plants trimmed, 512 glass scrubs, 161 services, 2 buffer doses, 6 pieces of equipment installed, 30 fish bought, and nothing refused or failed.
4. **The Shipping package:** `Package.ps1 -Configuration Shipping -Clean`, 453 MB; its symbols are kept apart, in `Saved/Packaged/Shipping/Symbols`.
5. **The release check:** `ReleaseCheck.ps1 -Zip`: all 34 checks passed (`Saved/Release/Check-20261208-215019`), each package's 60 s smoke test among them.
   - The archive: `Saved/Release/AQUARIA-1.1.1-Windows.zip`, 314 MB.
   - Its SHA-256: `E717D6D07DC294CE16DBDCF19B51BA6C9C8A0B21C88BBE638990ACC9A18CF212`.
6. **On a screen:** not yet made. They are the owner's, on the archive above. The change to look at is the room: what is round the aquarium is now lit.
7. **On a clean PC:** not yet made, as step 6.
8. **Recorded** here. The commit is tagged `v1.1.1`, with a note that steps 6 and 7 are still to make.
9. **Published:** `main` and the tag were pushed (main `d14e811`).
10. **The release page** (2026-12-09, at the owner's request; the first for any version): https://github.com/skdreamdev-src/Aquaria/releases/tag/v1.1.1. It is marked the latest release and holds the archive and its `.sha256`, with notes for players.
    - GitHub's digest of the uploaded archive equals the SHA-256 above, and the archive can be downloaded without signing in.
    - Before the upload, the archive (29 files, 474.5 MB unpacked) was searched for private strings, in UTF-8 and UTF-16. It holds none of the terms the sync masks, no home folder, no email address and neither of the engine's machine ids.
    - The game's executable holds the project folder's path three times, in source-file names compiled into it (`AquariaHUD.cpp`, `SAquariaHud.cpp`, `AquariaEquipmentDefinition.h`). The published session transcripts show that folder anyway.

### Known issues
- **Steps 6 and 7 are still to make,** by the owner, on this archive (and on 1.1.0's).
- **No installer and no code signature:** Windows SmartScreen may warn on the first start.
- **Prices and pay are placeholders.**
- **60 FPS is unmeasured on a graphics card;** on this machine's integrated graphics only Low reaches it.
- **Now and then a frame takes over half a second** at the fastest speed with four aquariums. 1.1.1's soak had three (578–619 ms), 1.1.0's one (623 ms) and 1.0.0's one (506 ms). The cause is not found.
- **The room's and the art's known issues:** as listed in `ART_AND_ASSET_PIPELINE.md` §9.

---

## 2026-12-08 — A video, and the capture logs published

The owner asked for all the evidence, video and screenshots, to be public. The screenshots and reports went up first (`Evidence/`, `ef53e99`). There was no video, and the capture logs were held back because they name local folders.

### Decisions
- **The game records the video itself, offscreen.** After the measuring, a capture run with `-AquariaCaptureVideo=<seconds>` (`Capture.ps1 -Video`) shows the front view drifting with the interface hidden, and writes every frame as a screenshot. Nothing on the desktop is recorded.
- **A fixed clock:** while recording, the game steps 1/30 s a frame, so the video plays smoothly even at Epic, which this machine draws at 2.4 FPS.
- **ffmpeg makes the file:** H.264, 4:2:0, CRF 20, which browsers and GitHub play. The frames (about 2–3 MB each) are removed afterwards unless `-KeepFrames` is given.
- **The logs are published masked.** The masking covers the project and home folders, the computer's and user's names, and the engine's machine and login ids. The session exporter masked only upper-case 32-digit hex ids, and Unreal logs its machine and login ids in lower case. It now masks both cases (`RULES_VERSION` 6), in the logs and in the published sessions.

### Completed work
- **C++:** `UAquariaCaptureSubsystem` has a `Video` stage, `FAquariaCaptureOptions::VideoSeconds` (0–120), and a `video` field in the report (frames asked for and written).
- **Scripts:**
  - `Capture.ps1`: `-Video`, `-KeepFrames` and `-Ffmpeg`.
  - `export_claude_sessions.py`: lower-case hex ids, with a self-test case.
- **Tests:** `Aquaria.Diagnostics.CaptureOptions` checks that there is no video unless asked, and that its length is clamped to 0–120 s.
- **Evidence:**
  - `Captures/video-epic-tsr/video.mp4`.
  - Every run's `capture.log` and `profilegpu.txt`, masked.
  - The README.
- **Docs:** `CLAUDE.md` (the capture command) and `TECHNICAL_ARCHITECTURE.md` (the capture run).

### Verification
- **Build:** the editor target builds.
- **Tests:** 327 of 327. The exporter's self-test passes every check.
- **The video:**
  - Made by `Capture.ps1 -Quality 3 -Seconds 1 -NoViews -Air -SimSpeed 1 -AntiAliasing tsr -Video 30`.
  - 900 of 900 frames written; 30.0 s at 1920 × 1080, 10.3 MB.
  - Checked by eye at 0, 15 and 30 s, and at two frames 1/3 s apart: the fish swim, the camera drifts away from the front and back, and the bubbles show.
  - The file holds no metadata but the encoder's.
- **Masking:** 116 files. Afterwards, neither the exporter's check nor the script's own finds anything private: no private term, address, token, hex id, folder or name.

### Known issues
- Recording is slow: each frame is drawn and saved as a PNG before the next. At Epic with TSR on this machine, 900 frames took 11 min 17 s (about 0.75 s a frame).
- The video has no sound and no interface.

---

## 2026-12-08 — The room's light, wall and floor

The owner found the lighting poor after 1.1.0: nothing showed but the inside of the aquarium. The map's sun is a dim placeholder (10 lux), and the tank's own lights reach only the tank, so everything outside it was black: the stand and frame (as M42 meant for the stand's cabinet), the equipment, and the room. At night the whole aquarium was.

### Decisions
- **A room light per aquarium, always on:** a warm spot light in front of the aquarium and above, aimed at its front. It lights both lighting channels, so it reaches the stand too. No shadows and little specular, so it adds no glare on the glass.
- **Something for it to fall on:** a plain wall behind each aquarium and a floor under it, 4 m wider than its place in the room on each side. Both are on the stand's channel, so the tank's lights do not reach them.
- **Only the viewed aquarium's room light is on.** Each light costs as much as the screen it covers. With every aquarium's on, Low with four aquariums fell from 69.7 to 55.5 FPS on this machine; with the viewed one only it runs at 61.6.
- **Tried and dropped:**
  - A rect light: it cost as much as the spot.
  - A cone fitted to the aquarium's front: cheaper, but it left the wall and stand in view nearly dark.
  - A more orange wall: it looked brown-orange under the warm light.
- **Nothing persistent changes:** saves 16, settings 4.

### Completed work
- **C++:**
  - `AAquariaTankActor`: `RoomLight`, `RoomWall` and `RoomFloor`, placed with the layout; `SetRoomLightOn`.
  - `AAquariaCameraPawn::ApplyRoomLights`, run on each focus and room change.
- **Tests:**
  - `Aquaria.World.TankSetting`: the room light is on at night; its place, aim, warmth, shadows and channels; its cone and reach cover the front; the wall and floor are where they should be, on the stand's channel and lit by the room light only.
  - `Aquaria.World.UnlocksWithTwoTanks`: only the viewed aquarium's room light is on, and it follows the view.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` (*The look on screen*), `ART_AND_ASSET_PIPELINE.md` §9.

### Verification
- **Build:** the editor target builds.
- **Tests:** 327 of 327.
- **Captures** (Intel UHD 630, 1920 × 1080, editor build, `Saved/Capture/20261208-09*`):
  - The front view shows the wall, the frame, the light bar and the stand round the lit aquarium.
  - Low, four aquariums: 61.6 FPS (69.7 before; GPU 14.4 → 16.5 ms).
  - Epic, one aquarium: 11.1–11.5 FPS (13.0 before).

### Known issues
- The room is only a wall and a floor (`ART_AND_ASSET_PIPELINE.md` §9).
- Low with four aquariums is now just over 60 FPS on this machine.
- The packages and the 1.1.0 release do not have this change; a new package is needed to play it.

---

## 2026-12-08 — Release of AQUARIA 1.1.0

The first release after 1.0.0. The release procedure (`RELEASE_CHECKLIST.md`) was run on version 1.1.0, commit `50c3a5d`, with no uncommitted changes or untracked files. Machine: as for 1.0.0 (Intel Core i7-8700, 64 GB, Intel UHD Graphics 630, DirectX 11, driver 26.20.100.7642, Windows 11 Pro 10.0.26200).

What is new since 1.0.0 is art only; no save or settings version changed (saves 16, settings 4):
- the equipment's bodies are modelled (M41);
- the sand's sides glow and the stand's cabinet is kept out of the tank's light (M42);
- each fish differs a little in size and tone (M43);
- the review fixes (the entry below).

### Results, step by step
1. **What is released:** version 1.1.0. The company and copyright stay "AQUARIA" and "Copyright 2026 AQUARIA", as the owner chose for 1.0.0. The player guide needed no change: M41–M43 changed only the art.
2. **The automated tests:** 327 of 327, on the release commit.
3. **The Development package:** `Package.ps1 -Configuration Development -Clean`, 1,039 MB. On it:
   - `DisplayCheck.ps1`: OK.
   - `AutoSaveCheck.ps1`: OK, all five runs.
   - `Soak.ps1 -Minutes 60` (`Saved/Soak/v1.1.0`): OK. Four aquariums, kept as a careful player would:
     - 3,600 s, game days 0 to 899.9.
     - Fish went from 20 to 50, and none died.
     - 30 saves and loads, none with a problem. The largest save was 70.2 KB, saved in 33 ms or less and loaded in 7.0 ms or less.
     - Committed memory 452.7 → 453.0 MB (second quarter to last). Objects alive: 35,847 in both. Handles 677 and threads 37 throughout.
     - No warning, error or state problem.
     - 56.6–60.0 FPS in the 240 samples.
     - The slowest frame was 623 ms, 2,926 s in (game day 731), not at a save, and nothing was logged then. The live objects fell by 32 just after, so a garbage collection is the likely cause; that is not confirmed. The next slowest were 348 ms at the start and 128 ms.
     - The care given: 14,614 feedings, 498 water changes, 88 media rinsed, 8 replaced, 1,404 plants trimmed, 512 glass scrubs, 161 services, 6 pieces of equipment installed, 30 fish bought, and nothing refused or failed.
4. **The Shipping package:** `Package.ps1 -Configuration Shipping -Clean`, 453 MB; its symbols are kept apart, in `Saved/Packaged/Shipping/Symbols`.
5. **The release check:** `ReleaseCheck.ps1 -Zip`: all 34 checks passed (`Saved/Release/Check-20261208-072619`), each package's 60 s smoke test among them.
   - The archive: `Saved/Release/AQUARIA-1.1.0-Windows.zip`, 314 MB.
   - Its SHA-256: `7A65866C957A3B39F58E79D407BFDFEDE89125596802A288A74255AFD1489036`.
6. **On a screen:** not yet made. They are the owner's, on the archive above.
7. **On a clean PC:** not yet made, as step 6.
8. **Recorded** here. The commit is tagged `v1.1.0`, with a note that steps 6 and 7 are still to make.

### Known issues
- **Steps 6 and 7 are still to make,** by the owner, on this archive.
- **No installer and no code signature:** Windows SmartScreen may warn on the first start.
- **Prices and pay are placeholders.**
- **60 FPS is unmeasured on a graphics card;** on this machine's integrated graphics only Low reaches it.
- **Now and then a frame takes over half a second** at the fastest speed with four aquariums. 1.0.0's soak had one of 506 ms, at a save. 1.1.0's had one of 623 ms, with no save and no log line near it.
- **The art's known issues:** as listed in `ART_AND_ASSET_PIPELINE.md` §9.

---

## 2026-12-08 — Review fixes for M41–M43

A review of M41–M43 before release 1.1.0 found parts that did not meet what they rest on, a test that could fail by chance, a hash the engine could change, and errors in the docs. Each finding was checked against the code first. One was wrong: the equipment's vertex alpha is 1, as its comment says (`ROUGHNESS_MAX` encodes to 1).

### Decisions
- **Parts meet what they rest on, and the layouts stay.** A boxy body is narrower than its round cylinder, so M41's meshes stopped short where the layouts join parts at the cylinder's edge:
  - the light bar stood 1 cm above the rim;
  - the air pump's feet stood 0.8 cm above the shelf;
  - the internal filter's outlet nozzle started 1 cm in front of its body;
  - the hang-on-back's intake tube ended 1.2 cm above its lid, and the box hung 2.4 cm off the back glass.

  Each mesh now has a small piece reaching to the cylinder's edge there: an outlet housing, a rail against the glass and an intake socket, end brackets, longer feet. Obstacles, fit checks and saves are unchanged.
- **The pump's outlet moves** from its end to the middle of its back, where the layout brings the airline in.
- **The light rests on the side glass.** In almost every light and tank pairing the bar is 5–10 cm shorter than the tank is wide, so brackets alone would stand over the water. Its layout now runs two thin arms along the rim, from under each end of the bar (1 cm in, inside the bracket) to the middle of the side glass's top. They are dark plastic, like the feeder's clamp. There are no arms where the bar reaches that far itself. They are out of the water, so nothing steers round them; the feeder's fit check measures them, as it measures all of the light's parts.
- **A fish's draws no longer depend on the engine.** M43 hashed the id with the engine's `GetTypeHash`, which an engine version may change: every fish would then change size and tone. The hash is now MurmurHash3 (x86, 32-bit) of the id's four words, written out in the code. This changes every fish's size and tone from M43's. M43 was never released, and nothing is saved.
- **The tone stays near 1:** 0.88–1.06, was 0.88–1.1, so a white fin barely clips at the albedo's 1.
- **The size test no longer depends on chance.** `IndividualSizeAndTone` drew half its ids from `FGuid::NewGuid` and required at least half of all fish at 97% or more of full size, where the expected share is exactly half. Its ids are now fixed (a seeded stream and a count), and it requires 45%.

### Completed work
- **Blender:** `MakeEquipment.py` adds:
  - the internal filter's outlet housing;
  - the hang-on-back's rail and intake socket;
  - the light bar's brackets;
  - the pump's longer feet and its outlet on its back;
  - a `peg` helper for small round pieces, and `superellipse` takes a centre across X.
- **C++:**
  - `EAquariaLightAirPart::LightArm`, `AquariaLightLayout::ArmRadiusCm` and `ArmUnderBarCm`, with the arms' look;
  - `AquariaFishBodyPlan`: the MurmurHash3 draws, and `IndividualToneMax` set to 1.06.
- **Tests**
  - `Aquaria.Content.LightAndAirLayoutIsCompact`:
    - the bar and its two arms, from under the bar's ends to the middle of the glass's top, lying on the rim and meeting the bar;
    - no arms where the bar reaches the glass's middle or its outer face;
    - arms where the bar ends on the glass's inner half, or is as long as the tank is wide inside.
  - `Aquaria.World.TankSetting`: each part is drawn where its layout puts it (each instance's world transform is the part's cylinder transform in the cylinders' frame), and each art component holds the mesh made for it.
  - `Aquaria.World.TankStandReachesTheFloor`: the editor's preview draws every part as a cylinder and makes no art mesh.
  - `Aquaria.Fish.BodyPlan.IndividualSizeAndTone`:
    - fixed ids;
    - one id's size and tone pinned to its MurmurHash3, so a change of hash fails the test;
    - 45% near full size;
    - the tone's upper bound.
  - World tests that counted the light's parts count three.
- **Docs:**
  - `ART_AND_ASSET_PIPELINE.md` §9:
    - the contact pieces and the arms;
    - the table: the laid parts' shape is "upright, laid", as their records say, and the changed meshes' counts;
    - the descriptions, the tone, and the known issue about narrow bodies.
  - `TECHNICAL_ARCHITECTURE.md`: the light's arms, the fish's hash and tone, and the missing-mesh warning.
  - `RELEASE_CHECKLIST.md` check 11: nothing hangs in the air.
- **Corrections to earlier entries:**
  - M41's "one warning per mesh" is one per mesh and aquarium.
  - M41's "a body is round in section, as wide as its cylinder" was true only of the round bodies: the boxy ones are narrower.
  - M43's hash was the engine's `GetTypeHash`, not a CRC of our own.

### Verification
- **Build:** the editor target builds with no warnings.
- **Blender:** `MakeEquipment.py` wrote the 4 changed meshes and left 8 unchanged. Each mesh is inside its cylinder and faces outward.
- **Import:** `ImportArt.py` imported the 4 changed meshes. Their bounds show the reach:
  - the pump's feet to 47.5 of the cylinder's 50, its outlet to 49;
  - the hang-on-back's rail and the internal filter's housing to −50;
  - the light's brackets to 50.
- **Tests:** the full suite, 327 of 327, with the checks above.
- **Capture** (Epic, one aquarium, air on, `Saved/Capture/20261208-061106-tanks1`):
  - 13.0 FPS (M43: 13.1);
  - the light bar's ends sit on dark brackets, and from the side the bar meets the rim frame at both ends.
  - The starting aquarium has a canister filter, so the internal filter's housing and the hang-on-back's rail and socket were checked in Blender renders and by the bounds above, not in the game.

### Known issues
- The internal filter's back stands 1.5 cm off the back glass: its suction cups are not modelled.
- The light's arms are plain cylinders.

---

## 2026-12-08 — M43: Each fish a little different

Every fish of a species was drawn alike, at its species' adult length. `CLAUDE.md` asks for individual fish identity; the simulation keeps each fish's id, health and stress, but nothing on screen told two neons apart but their swimming.

### Decisions
- **Size and tone, from the fish's id.** Each art fish is drawn at a share of its species' length and with its colours multiplied by a tone, both from a mixed hash of its `FishId` (the CRC of the id through MurmurHash3's finalizer; its two halves give the two values). A fish keeps them through saves and loads, and no save changes.
  - Size: 0.88–1 of the species' length, 1 − 0.12 v² for v uniform, so most fish are near full size and a few are smaller.
  - Tone: 0.88–1.1, uniform: a little darker or lighter.
- **Never bigger than the species.** The swim keeps each fish clear of the glass, the sand, the surface and the aquascape by bounds worked out for its species' length (M39). A fish drawn smaller stays inside them; a bigger one could cross them. A small fish therefore turns a little earlier than it needs to.
- **Presentation only.** Nothing simulated uses them: the stocking, the appetite and the waste stay the species'. The simulation has no age or growth (no breeding either), so a size is not an age.
- **Placeholder fish are unchanged.** They are only a fallback for a species without art.

### Completed work
- **C++:** `AquariaFishBodyPlan::GetIndividualSizeShare`, `GetIndividualTone`, `ArtCustomDataTone` (the art's custom values go from 4 to 5); `ComputeArtTransform` takes the size share (clamped to 0–1; a share that is not a number counts as 1). The school draws each art fish at its size and writes its tone.
- **`ImportArt.py`:** `M_AquariaFish` multiplies its colour by custom data 4 (1 by default); its check requires it. Graph version 2.
- **Tests**
  - `Aquaria.Fish.BodyPlan.IndividualSizeAndTone` (new): an invalid id gets the species' look; the same id the same look; over 2,000 ids (random and counting), the sizes lie within 0.88–1 and reach both ends, most at 97% or more, the tones within 0.88–1.1, reaching both ends and centred, and size and tone uncorrelated; the drawn scale follows the share and never exceeds the species' length.
  - `Aquaria.World.FishArt`: each fish drawn at its own share, with its tone in its custom data.
  - `Aquaria.Art.FishMeshes`: the material's colour is the vertex colour times custom data 4, 1 if unset.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` (the fish's art), `ART_AND_ASSET_PIPELINE.md` §9 (the fish; the checks; known issues), `RELEASE_CHECKLIST.md` check 10.

### Verification
- **Build:** the editor target builds with no warnings.
- **Material:** `ImportArt.py` rebuilt `M_AquariaFish` and imported no mesh again (they are unchanged); run again, it changed nothing.
- **Tests:** the full suite, 327 of 327.
- **Capture** (Epic, `Saved/Capture/m43-a`): a school of neons, enlarged, shows fish of slightly different sizes and tones, none out of place. 13.1 FPS (M42: 13.2).

### Known issues
- The differences are small by design; markings and proportions are still the species'.
- A smaller fish keeps a full-sized fish's clearances.

---

## 2026-12-08 — M42: The sand's sides and the stand's cabinet

The two lighting faults M40 left as known issues are fixed: the sand's faces seen through the glass read as a dark band, and the tank's light reached into the stand's open cabinet.

### Decisions
- **The sand's sides glow with the tank's light.** The faces seen through the glass face away from both of the tank's lights, as they would in a real tank, but there light carried down through the sand behind the glass shows them; this renderer does not work that out. `M_AquariaSubstrate` adds an emission on its sides only, in the sand's own colour, brightest at the top of the box and fading to 35% at its bottom. Its strength is `SideGlow`, which the tank sets to 20 × the light level with the backdrop's glow, so it is dark at night. 20 was chosen on screen: the front face reads 98 of 255 at its top edge and 75 lower down, about half of the lit top (174), where it read 17.
- **The stand is on a lighting channel no light uses.** The fill light casts no shadows, and at Low nothing does, so the tank's lights reached the open cabinet through the floor. On channel 1 the stand takes no direct light at all; the stand is black at Epic already, as the substrate's shadow left it. The equipment in the cabinet still takes the fill light. Keeping the fill light inside the tank would need every part inside the tank on a second channel, a wider change left undone.
- **Nothing persistent changes.** The save version stays 16 and the settings version 4.

### Completed work
- **`BuildEffects.py`:** the substrate's side glow (`SideGlow`, `SAND_SIDE_GLOW_BOTTOM_SHARE`); its check requires the glow and the parameter.
- **C++:** `AAquariaTankActor::SandSideGlowPerLevel`, set in `UpdateLightAndAirLook`; the stand's lighting channels.
- **Tests**
  - `Aquaria.Art.SettingMaterials`: `SideGlow` is 0 by default, and the emission is made from the sand's colour and `SideGlow`, by the face's normal and its height.
  - `Aquaria.World.TankSetting`: the sand's sides are dark at 09:00 and glow 20 × the level at 10:10; the stand shares no channel with the tank's light or the fill light, and the sand shares theirs.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` (the sand, the fill light), `ART_AND_ASSET_PIPELINE.md` §9 (the sand; known issues), `RELEASE_CHECKLIST.md` check 11.

### Verification
- **Build:** the editor target builds with no warnings.
- **Materials:** `BuildEffects.py` rebuilt `M_AquariaSubstrate` (230 pixel shader instructions, from 174) and, run again, left it unchanged.
- **Tests:** the full suite, 326 of 326.
- **Captures** (Intel UHD 630, 1920 × 1080, editor; `Saved/Capture/m42-*`):
  - The sand's front face at Epic, mean of a strip across it: 18 → 98 at its top edge, 15 → 75 lower down. The sides seen from the left and right views read as sand.
  - Under the tank, front view: at Low a mean of 7.3 → 2.2 (the cabinet's dim brown band is gone); at Epic 1.0 → 0.3.
  - Frame rate, one aquarium: Low 69.9 → 70.3 FPS, Epic 13.0 → 13.2: no measurable cost.

### Known issues
- The fill light still reaches what stands just behind the back glass and the equipment in the cabinet.
- The glow is a stand-in: it follows the light's level, not where the light falls, so a shaded patch of sand behind the glass glows as much as a lit one.

---

## 2026-12-08 — M41: The equipment's art

The first post-1.0 step: the equipment's bodies are modelled, as the aquascape and the fish were in M37–M39. Until now every filter, heater, light, pump and feeder was drawn as the engine's cylinders, coloured by their looks (M40).

The work itself reached `main` in the publishing hook's commit `5f3826e` ("Auto-sync … (prompt)"), made while the package below was being checked; this entry's commit names the milestone.

### Decisions
- **Each mesh stays inside the cylinder it replaces.** The layouts place every part as a cylinder (radius, length, axis), and the fish's obstacles, the fit checks and the saves are measured from them. A mesh authored inside the engine cylinder's own frame and sized by the same transform changes none of that. The cost: a body is round in section, as wide as its cylinder, so the canister and the light bar are not boxy.
- **Only the bodies get meshes.** Twelve parts: the canister's body and head, an intake strainer, the internal filter's body, the sponge, the hang-on-back's box, the heater's tube and head, the light bar, the air pump's body and stone, and the feeder's drum. Hoses, pipes, cables, the airline and clamps are cylinders in life too.
- **The look stays the instance's; the mesh adds shades.** A part's colour and finish still come from `AquariaEquipmentLook` (a model's `BodyColor` among them). The meshes carry grey vertex shades for grooves, slots, seams and dials, which `M_AquariaEquipment` decodes from sRGB and multiplies in. The engine cylinder has no vertex colours, which read as white, so a cylinder keeps its look exactly: one material serves both.
- **Game worlds only.** As with the aquascape's art, the editor's preview keeps the cylinders.
- **A missing mesh falls back to its cylinder,** with one warning per mesh.
- **Nothing persistent changes.** The save version stays 16 and the settings version 4.

### Completed work
- **Blender:** `Scripts/Art/Blender/MakeEquipment.py` makes the twelve meshes (864–4,352 triangles each; `ART_AND_ASSET_PIPELINE.md` §9 lists them). Each is checked inside the cylinder and facing outward, as the other generators check theirs.
- **C++**
  - `Tank/AquariaEquipmentArt`: the parts' meshes (`EAquariaPartArt`), which drawing each belongs to, its asset path and its part key; the mapping from heater, light, air and feeder part kinds.
  - `FAquariaFilterPart::Art`: the filter layouts name the art of the canister's body and head, the strainers, the internal body, the hang-on-back's box and the sponge.
  - The tank actor: `DrawEquipmentParts` sends each part to its art's instanced mesh or to the drawing's cylinders, and empties an art mesh no part uses any more (a filter swapped for another type). `FindOrAddEquipmentArtMesh` makes one instanced mesh per art when first needed. `GetEquipmentArtMesh`, `GetDrawnPartArts` and `CountDrawnParts` report what was drawn.
- **Editor scripts**
  - `BuildEffects.py`: `M_AquariaEquipment` multiplies the look by the vertex colour raised to 2.2.
  - `ImportArt.py`: the `Equipment` kind, drawn with `M_AquariaEquipment` (built by `BuildEffects.py`; the import stops if it is missing).
- **Tests**
  - `Aquaria.Art.EquipmentMeshes` (new): each mesh against its record and its part; the set-up (no Nanite, one level of detail, the material alone, no collision); the generator's triangles; a shade for every vertex; every vertex inside the cylinder; grey shades that vary; the geometry hash; no orphan export or asset.
  - `Aquaria.Art.SettingMaterials`: the equipment's colour is the look × VertexColor^2.2.
  - `Aquaria.World.TankSetting`: each part is drawn with its own mesh where it has one, the rest with the cylinders, each in its look and the equipment material; a swapped light too.
  - The world tests that counted a drawing's cylinders now count its parts across all its meshes (`CountDrawnParts`).
- **Docs:** `ART_AND_ASSET_PIPELINE.md` §9 (*The equipment*, the checks, the table, the known issues), `TECHNICAL_ARCHITECTURE.md` (the equipment's art), `RELEASE_CHECKLIST.md` check 11, `CLAUDE.md` (the art bullet).

### Verification
- **Build:** the editor target and, in the package, the game build with no warnings.
- **Materials and import:** `BuildEffects.py` rebuilt `M_AquariaEquipment`; `ImportArt.py` imported the twelve meshes (`Equipment: 12 imported`) and left the 24 others unchanged.
- **Tests:** the full suite, 326 of 326.
- **Captures** (Intel UHD 630, 1920 × 1080, `Saved/Capture/m41-*`):
  - **Epic, one aquarium, air on:** 13.0 FPS (M40: 13.3). The heater shows its ribbed tube, collar and dialled head; the canister's intake its slotted strainer; the light bar, the air stone on the sand and the feeder on the rim read as modelled parts. No stripes, holes or inside-out faces.
  - **Low, packaged, four aquariums, FXAA** (as M40's):

    | | M40 | M41 |
    |---|---|---|
    | FPS | 70.1 | 69.7 |
    | GPU median | 14.04 ms | 14.21 ms |
    | GPU 95th percentile | 17.23 ms | 17.30 ms |

    The art costs about 0.2 ms of GPU here, within the runs' spread.
- **Package and smoke test:** the Development package (`Saved/Packaged/M41-Development`) is 1,039 MB; `Package.ps1` found the twelve meshes in it (its art check reads `Art/Export`, so it needed no change) and the cook logged no warning. It ran 60 s offscreen and closed with no crash report, and its log has no warning from the game.
- **Run again,** `BuildEffects.py` and `ImportArt.py` changed nothing (`Equipment: 0 imported, 12 unchanged`).

### Known issues
- A body is round in section, as wide as the cylinder its layout gives it (above).
- Hoses, pipes, cables, the airline and clamps are still cylinders.
- The editor's preview draws the equipment as cylinders.
- The lighting issues M40 listed remain (the sand's dark front face; the fill light reaching the stand's cabinet).

---

## 2026-12-08 — Release of AQUARIA 1.0.0

The first full release. The release procedure (`RELEASE_CHECKLIST.md`) was run on version 1.0.0, commit `678edae`, with no uncommitted changes or untracked files. Machine: as for 0.10.0 (Intel Core i7-8700, 64 GB, Intel UHD Graphics 630, DirectX 11, driver 26.20.100.7642, Windows 11 Pro 10.0.26200).

The game is 0.10.0's, but for two things: the version, and the Android file server's plugin, now disabled (*Publishing on GitHub*, below).

### Results, step by step
1. **What is released:** version 1.0.0. The owner chose (2026-12-08) to keep the company and copyright "AQUARIA" and "Copyright 2026 AQUARIA".
2. **The automated tests:** 325 of 325, on the release commit.
3. **The Development package:** `Package.ps1 -Configuration Development -Clean`, 1,038 MB. On it:
   - `DisplayCheck.ps1`: OK.
   - `AutoSaveCheck.ps1`: OK, all five runs.
   - `Soak.ps1 -Minutes 60` (`Saved/Soak/v1.0.0`): OK. Four aquariums, kept as a careful player would:
     - 3,600 s, game days 0 to 899.9.
     - Fish went from 20 to 50, and none died.
     - 30 saves and loads, none with a problem. The largest save was 70.2 KB, saved in 42 ms or less and loaded in 8.4 ms or less.
     - Committed memory 447.5 → 448.5 MB (second quarter to last). Objects alive: 35,784 in both. Handles 673 and threads 37 throughout.
     - No warning, error or state problem.
     - 56.9–60.0 FPS in the 240 samples. The slowest frame was 506 ms, at the save 960 s in (0.9.0 had one of 488 ms at a save; 0.10.0's slowest was 81 ms). The next slowest was 165 ms.
     - The care given: 14,614 feedings, 498 water changes, 88 media rinsed, 8 replaced, 161 services, 6 pieces of equipment installed, 30 fish bought, and nothing refused or failed.
4. **The Shipping package:** `Package.ps1 -Configuration Shipping -Clean`, 452 MB. Its symbols are in `Saved\Packaged\Shipping\Symbols`.
5. **The release check:** `ReleaseCheck.ps1 -Zip`: all 34 checks passed, with no warning (`Saved\Release\Check-20261208-044918`).
   - Both packages were made from `678edae` with no changes, at 1.0.0.
   - Each package's identity, icon, guide, runtime's installer, effect materials and art were checked.
   - Each package ran for 60 s.

   The archive: `Saved\Release\AQUARIA-1.0.0-Windows.zip`, 314 MB, 29 entries, with no `.pdb`.
   - SHA-256 `3E2945862807D5B6B3E48E6CE2A3EFC172D2E72B6B173109EA034BFA1F8BEBC4`, the same in the `.sha256` file.
6. **On a screen:** reported done and passed by the owner (2026-12-08), on an earlier package: the 1.0.0 packages did not yet exist. 1.0.0 differs from 0.10.0 only in its version and the disabled plugin. The two checks that show the version (*The executables*, 2 and 4) would have shown that package's version, not 1.0.0.
7. **On a clean PC:** reported done and passed by the owner (2026-12-08), as step 6.
8. **Recorded** here. The commit is tagged `v1.0.0`.

### Known issues
- **Steps 6 and 7 were made by the owner, on an earlier package;** their results are as the owner reported them.
- **No installer and no code signature:** Windows SmartScreen may warn on the first start.
- **Prices and pay are placeholders.**
- **60 FPS is unmeasured on a graphics card;** on this machine's integrated graphics only Low reaches it.
- **A save can take a frame of half a second** at the fastest speed with four aquariums (the soak's 506 ms).
- **The art's known issues:** as in M40.

---

## 2026-12-08 — Publishing on GitHub

The owner asked (2026-12-07) for the whole source, with the Claude Code sessions, to be published on GitHub as a public repository under the account skdreamdev-src. The repository is to be brought up to date every day, at each prompt, and even without one while a session is active. The owner chose to have every commit signed as skdreamdev-src, and to name the repository `Aquaria`.

### Decisions
- **The repository: [skdreamdev-src/Aquaria](https://github.com/skdreamdev-src/Aquaria), public.** It holds `main` and the release tags. Git LFS carries the binary assets, as locally.
- **Every commit is signed as skdreamdev-src,** with its GitHub no-reply address.
  - The 47 commits up to `v0.10.0` were rewritten so; their trees did not change.
  - The tags were moved to the rewritten commits: `v0.9.0` is now `824313a`, and `v0.10.0` is `ae22b36`.
  - The history before the rewrite stays on the local branch `backup/before-author-rewrite-2026-12-08`, which is not published.
  - The identity is set in this repository's own configuration, never the machine's.
- **Only that account publishes.** A credential helper in this repository's configuration answers GitHub with skdreamdev-src's token, taken from the GitHub CLI at each push. Another account signed in to the machine is never used, and the token is never written down.
- **The sessions are published masked** (`ClaudeSessions/`, written by `Scripts/Sync/export_claude_sessions.py`). Its docstring has the full rules. Masked:
  - e-mail addresses, except Anthropic's no-reply address and the owner's GitHub no-reply address (another account's no-reply address carries that account's number);
  - GitHub and Anthropic tokens, AWS access key IDs, PEM and PGP private keys, and 32-digit hex secrets;
  - the owner's private terms: the account's address and user name, the names and descriptions of the owner's private repositories (read from GitHub at each export), the other GitHub accounts on this machine, and the lines of two terms files kept outside the repository.
  - Every term masked once stays masked: they are remembered in a file outside the repository, so a renamed or deleted private repository or a signed-out account does not unmask it.
  - If the private repositories cannot be read, nothing is exported.
- **An export masks only what was added.** The transcripts only grow. A state file in `.git` keeps how far each one was masked.
  - An export with nothing new takes 3 s. A whole export (the first, or after a private term or a masking rule changes) takes about 3 minutes for the 490 MB of transcripts so far.
  - When a term is added, the exports of transcripts that Claude Code has since deleted are masked again too.
  - A transcript over 40 MB is cut into parts at line ends (GitHub refuses files over 100 MB). A finished part never changes.
- **Nothing is pushed unchecked.** `Scripts/Sync/Sync-GitHub.ps1` exports, then checks for anything left unmasked. Before it commits, it checks:
  - every transcript once a day, and the transcripts git sees changed at the other runs;
  - every other file git would commit, binary files included (Git LFS publishes them).

  Before it pushes, it checks everything the push would send that GitHub does not have yet: each new commit's message and author, each new file version and its path, and each new tag's message. Work committed by hand is checked there too. If a check fails, nothing is committed or pushed. Otherwise it commits what is pending as "Auto-sync" (work in progress included) and pushes `main` and the new `v*` tags.
- **When it runs:**
  - a Windows scheduled task, "Aquaria GitHub sync", daily at 21:00. It runs only while the owner is logged on; a missed run is made as soon as the PC is on with the owner logged on;
  - a Claude Code hook, at each prompt, in the background;
  - after each milestone or release commit.

  One runs at a time. It skips while the checkout is not on `main`, while a merge or rebase is under way, and while a release holds it.
- **A release holds the sync.** `ReleaseCheck.ps1` needs the commit packaged checked out, with no change. The release procedure now writes `.git\aquaria-sync.hold` before packaging and removes it after tagging. A hold older than 12 hours is ignored, so a forgotten one cannot stop publishing for good.
- **The Android file server's settings are gone.** The engine had written a `SecurityToken` for its Android file server into `DefaultEngine.ini` (M0). The game has no Android target.
  - The section is removed, and the plugin is disabled in `Aquaria.uproject` so it is not written again.
  - The token stays in the published history. It only opens a development file server on an Android device, and there is none.

### Completed work
- `Scripts/Sync/export_claude_sessions.py`:
  - the export, incremental and in parts;
  - the masking;
  - `--verify`, `--verify-changed`, `--verify-tree` and `--verify-outgoing`;
  - `--self-test`: 38 checks. Among them: each kind of secret masked, also just after a JSON escape; only the right no-reply addresses kept; an export done in steps equal to one done whole; parts within the limit; a new term masking every export again; and the outgoing check finding a file added and removed again, and a private tag message.
- `Scripts/Sync/Sync-GitHub.ps1`.
- `ClaudeSessions/README.md`, and the folder's attributes in `.gitattributes` (generated, without diffs).
- The scheduled task, and the hook in `.claude/settings.local.json` (local, not published).
- Docs: `CLAUDE.md` (the sync), `RELEASE_CHECKLIST.md` (the hold).

### Findings on the way
- **One pattern over 77 terms costs 0.8 s a MB in Python.** A plain search for each term costs 0.04 s a MB, so only the terms found go into the pattern.
- **Masking the raw JSON lines can break them.** The first export had one broken line in 115,000:
  - A key's pattern had run to the next quote, eating the backslash that escaped it.
  - An address just after a `\n` takes its `n`, leaving an invalid escape.

  Now a key's pattern takes escapes whole and stays within its string. A line that was valid JSON and no longer is gets masked again on its decoded strings. All 115,532 exported lines are valid JSON.
- **A term with a quote in it** reads `\"` in a transcript. Each term is also matched as it reads in a JSON string, escaped once or twice, and, if it is not ASCII, as Windows code pages garble it.
- **A review of the tooling, before the first push, found six faults.** All are fixed and covered by the self-test:
  - Any GitHub no-reply address was kept, but another account's carries that account's number. Only the owner's is kept now.
  - A secret just after a JSON escape (`\n`, `\t`) was missed, because the escape's letter hid the start of the word.
  - A term dropped from GitHub's answer (a renamed or deleted private repository, a signed-out account) would have been unmasked at the next export. Terms are now remembered.
  - When a term was added, the exports of transcripts Claude Code had deleted were not masked again.
  - In Windows PowerShell 5.1, a tool that could not be started left the previous command's exit code behind, so a check could pass without running. Each step now starts from a failure code, and the tools are looked for first.
  - Only the working tree was checked, so a commit made by hand would have been pushed unchecked. The push is now checked object by object.
- **The first full check found two more:**
  - A no-reply address quoted in a test's output, with its account masked, kept its number. A number left in front of a mask is now dropped.
  - Random bytes in 11 binary assets (art exports, `.uasset` files, design PNGs) read as e-mail addresses. In a binary file only the private terms (the owner's address among them), tokens and keys are looked for, not every address.

### Verification
- **Builds and tests,** with the Android file server's plugin disabled: the editor and the game build with no warnings, and the full suite passed, 325 of 325.
- **The exporter:**
  - the self-test passes, 38 of 38;
  - the whole export, 122 transcripts in 130 files, took 3 minutes and checked clean;
  - all 116,280 exported lines are valid JSON;
  - a plain search of the exports for each private term of five or more characters, in any case and as a JSON key too, found none.
- **Every other file** git would commit checked clean, binary files included.
- **The first publish** (`Sync-GitHub.ps1 -Reason milestone`, 2026-12-08 01:43) took 3.5 minutes. It checked the 162 objects the push would send, all clean, and pushed `main` from `ae22b36` to `8c4e059`. GitHub shows the repository public, its `main` at `8c4e059` signed by skdreamdev-src, and the tags `v0.9.0` and `v0.10.0`. The transcripts in it are 490 MB, in 131 files.

### Known issues
- **A private term added later** is masked in the next export, but stays in the commits already published.
- **In a binary file, an e-mail address that is not a private term is not looked for** (random bytes read as addresses). One design PNG holds an image generator's public certificate address in its metadata.
- **Auto-sync commits can hold unfinished work,** since every prompt publishes the working tree.
- **The repository grows with each session.** The transcripts were 490 MB at the start.

---

## 2026-12-08 — Release check of AQUARIA 0.10.0

The release procedure (`RELEASE_CHECKLIST.md`) run on version 0.10.0, the art pass (M37–M40), commit `ae22b36`, with no uncommitted changes or untracked files. Machine: as for 0.9.0 (Intel Core i7-8700, 64 GB, Intel UHD Graphics 630, DirectX 11, driver 26.20.100.7642, Windows 11 Pro 10.0.26200).

The commits were re-signed for publishing (the entry above) between the soak and the packages. A commit's tree did not change, but its ID did. The Development package was therefore made again from `ae22b36`, and its checks run again on it. The soak ran on the package of the same tree before the rewrite.

### Results, step by step
1. **What is released:** version 0.10.0, a release candidate. The company and copyright are still the placeholders.
2. **The automated tests:** 325 of 325 (M40). The release commit changed only the version and docs.
3. **The Development package:** `Package.ps1 -Configuration Development -Clean`, 1,038 MB. On it:
   - `DisplayCheck.ps1`: OK.
   - `AutoSaveCheck.ps1`: OK, all five runs.
   - `Soak.ps1 -Minutes 60` (`Saved/Soak/v0.10.0`): OK. Four aquariums, kept as a careful player would:
     - 3,600 s, game days 0 to 900.0.
     - Fish went from 20 to 50, and none died.
     - 31 saves and loads, none with a problem. The largest save was 70.2 KB, saved in 32 ms or less and loaded in 10 ms or less.
     - Committed memory 445.9 → 447.5 MB (second quarter to last). Objects alive: 35,791 in both.
     - No warning, error or state problem.
     - 59.6–60.0 FPS in the 240 samples. The slowest frame was 81 ms: no long hitch at a save this time (0.9.0: 488 ms).
     - The care given: 14,618 feedings, 498 water changes, 88 media rinsed, 8 replaced, 161 services, 6 pieces of equipment installed, 30 fish bought, and nothing refused or failed.
4. **The Shipping package:** `Package.ps1 -Configuration Shipping -Clean`, 452 MB. Its symbols are in `Saved\Packaged\Shipping\Symbols`.
5. **The release check:** `ReleaseCheck.ps1 -Zip`: all 34 checks passed, with no warning (`Saved\Release\Check-20261208-000931`).
   - Both packages were made from `ae22b36` with no changes, at 0.10.0.
   - Each package's identity, icon, guide, runtime's installer, effect materials and art were checked.
   - Each package ran for 60 s.

   The archive: `Saved\Release\AQUARIA-0.10.0-Windows.zip`, 314 MB, 29 entries, with no `.pdb`.
   - SHA-256 `78CBE4DC67F14BDC12688FB0C98EFDCB30FEBC86F43AD82137ADA13FAB5DEA27`, the same in the `.sha256` file.
6. **On a screen:** not made. This machine runs the game offscreen only.
7. **On a clean PC:** not made.
8. **Recorded** here. The commit is tagged `v0.10.0`: an annotated tag, which says that steps 6 and 7 are still to make. The tag is published.

### Known issues
- **0.10.0 is a release candidate,** as 0.9.0 was:
  - steps 6 and 7 are still to make, for both versions;
  - the company and copyright are placeholders;
  - there is no installer or code signature;
  - prices and pay are placeholders;
  - 60 FPS is unmeasured on a graphics card.
- **The art's known issues:** as in M40.

---

## 2026-12-07 — M40: The tank's setting

The fourth and last planned step of the art pass (approved 2026-12-07). The sand, the backdrop, the equipment and the bubbles get their own materials. The lighting faults M37–M39 left are fixed: the fish's dark flanks, the dots along outlines and the sand washing out to white.

### Decisions
- **The setting is made in code and by `BuildEffects.py`, not in Blender.** There is nothing to model. The sand is a tile generated at start, as the caustics pattern is, and the game ships no texture for it.
- **The sand is laid in world space**, 20 cm to a tile: from above on its top and along each face on its sides. It never stretches, whatever the tank's size.
- **A fill light stands in for bounce light.** This chip has no Lumen. The tank's light is a strip down the middle of the lid shining down, so the side of a fish that faces the viewer faced away from every light.
  - The fill is a shadowless rect light along the inside top of the front glass. It is aimed at the back of the floor, half as bright as the tank's light and in its colour, and it switches with it.
  - It costs 1.27 ms of GPU at Low for the aquarium in view.
  - Rejected alternatives:
    - A spot light: cheaper, but its tube source runs along its aim, not along the tank's width, so it could not light the tank evenly from end to end.
    - Moving the tank's light toward the front: that would change its shadows and the main look.
- **The exposure no longer reaches the room's darkness.** The bottom of its range is EV100 6, up from 5. It meters on the 50th to 90th percentiles of the picture's brightness.
- **The ripples fade by the scene's own normal** (the WorldNormal scene texture, which a deferred decal may read). They are half as bright as before (30), because the sand's art reflects half the light the placeholder's colour did.
- **One material draws all the equipment, each part in its own look.** The look (colour, roughness, metallic) is written into the instance's custom data. The looks are art choices, kept dark and quiet so the equipment sits back. The parts are still the layouts' cylinders.
- **The bubbles are additive and unlit**: a bright rim and a highlight, brighter with the light, glinting faintly at night.
- **The backdrop glows in its own colour.** The algae film dims the glow rather than tinting it.
- **A material's version is a fingerprint of its graph.** `BuildEffects.py` tags each material with a hash of the constants it is built from and of its build function's compiled code. Changing a number or a connection rebuilds it; a comment does not.
- **Nothing persistent changes.** The save version stays 16 and the settings version 4.

### Completed work
- **C++**
  - `Effects/AquariaSand`: `MakeTile`, `HalveTile`, `GetSharedTextures`. One pair of textures, 512 × 512 with mips, serves every aquarium.
  - `Tank/AquariaEquipmentLook`: each part's look, and `ToCustomData`.
  - The tank actor:
    - `TankFillLight`;
    - `LoadSettingMaterial`, which warns once per missing material;
    - `DrawEquipmentLooks`;
    - in `ApplyRuntimeMaterials`, the sand, backdrop and bubble materials;
    - in `UpdateLightAndAirLook`, the fill light, the backdrop's glow and the bubbles' brightness;
    - in `UpdateAlgaeLook`, the glow's colour.
  - The camera pawn's exposure range and metering, and `CausticsBrightness` 30.
  - The capture's `-AquariaCaptureAir=1` (`Capture.ps1 -Air`), which runs the air pumps so the bubbles show.
- **`Scripts/Editor/BuildEffects.py`**
  - `M_AquariaSubstrate`, `M_AquariaBackdrop`, `M_AquariaBubble` and `M_AquariaEquipment`.
  - The caustics' slope from the scene's normal.
  - The graph fingerprint.
- **`ReleaseTools.ps1`**: the package must hold the four new materials.
- **Tests**
  - `Aquaria.Art.SettingMaterials`: each material's domain, blend, lighting and parameters. The caustics read the scene's normal, not screen derivatives. The backdrop glows in GlowColor × Glow, not in its surface colour. The equipment's colour, roughness and metallic come from custom data 0–2, 3 and 4.
  - `Aquaria.Effects.Sand`: size rounding, determinism, ranges, gravel share and luminance, seamless tiling of colour, normals and pebbles, mips, and the shared textures.
  - `Aquaria.Effects.EquipmentLook`.
  - `Aquaria.World.TankSetting`:
    - the sand's, backdrop's and bubbles' material instances and parameters, dark at 09:00 and lit at 10:10;
    - the fill light's place, aim, reach, colour and brightness;
    - every piece of equipment's per-part looks, the feeder's included;
    - a swapped light redrawn in its own look.
  - The capture's new option in the diagnostics test.
- **Docs**
  - `TECHNICAL_ARCHITECTURE.md`: the setting, the fill light and its cost, the exposure, the caustics' normal, the material versions and the capture option.
  - `ART_AND_ASSET_PIPELINE.md`: §3 status; §9, *The tank's setting*; known issues.
  - `RELEASE_CHECKLIST.md`: check 11, the setting, and the pace's numbers.
  - `CLAUDE.md`: `-Air`.

### Findings on the way
- **The dots along outlines came from the caustics decal, not the shadows.** A capture without the decal had none.
  - The decal worked out the slope from screen-space derivatives of the position, which jump at every outline.
  - It used |n.z|, which lit the undersides of stones as if they faced up, drawing white streaks under them.
- **The sand washed out because the exposure sat on its lower clamp.** Seen from the front, the dark room is half the picture.
  - Halving the caustics and darkening the sand moved the sand's top only from 229 to 227 of 255.
  - Raising the clamp and metering the brighter half brought it to 203, with its grain showing.
- **The dark flanks were missing bounce light**, as M39 suspected. With the fill light, the gouramis' pearl spots and orange throats show.
- **Sums of a quarter of a million floats drift.** The mip test summed them in float and failed by more than the halving changes the mean; it now sums in double.
- **A new constructor default on a saved component warns on every load.** Setting the equipment meshes' custom-data size in the constructor gave `L_Aquarium`'s saved meshes (instances, but no custom data) five LogStaticMesh warnings at each load. The size is now set with the looks.

### Verification
- **Builds:** the editor and the game build with no warnings.
- **Tests:** the full suite, 325 of 325, passed before the review and again after its fixes.
- **Materials:** `BuildEffects.py` built the six materials and, run again, left them unchanged. This was checked under both the old and the new version scheme.
- **Captures** (Intel UHD 630, 1920 × 1080):
  - **Epic, one aquarium** (13.3 FPS; M39: 14.5):
    - the sand's top reads 203 of 255 (229 before), with its grain and pebbles visible;
    - the backdrop is 74 (blue) at the top and 108 halfway down;
    - the fish's flanks are lit;
    - no dots along outlines;
    - with `-Air`, the bubbles rise as bright beads.
  - **Low, packaged, four aquariums, FXAA:**

    | | M39 | M40 |
    |---|---|---|
    | FPS | 79.9 | 70.1 |
    | GPU median | 12.48 ms | 14.04 ms |
    | GPU 95th percentile | 14.42 ms | 17.23 ms |

    The fill light is 1.27 ms of that (ProfileGPU).
- **Package and smoke test:** the Development package is 1,039 MB, holds the new materials (`ReleaseTools.ps1`) and its cook logged no warning. It ran 60 s offscreen and closed with no crash report.
- **Soak** (15 min, four aquariums at the fastest speed, cared for): OK.
  - 900 s, from game day 0 to 225; 60 samples; 8 saves and loads.
  - Fish 20 → 50, none died; no state problem; no warning or error logged.
  - Committed memory 437 → 446 MB (445.3 MB in the run's second quarter, 446.2 MB in its last); objects 35,818 → 35,791; handles 675 → 673; threads 38 → 37.
  - The care matched M39's run but for four feedings (3,818 against 3,814).
  - 59.8 → 60.0 FPS.

### Review
One read-only review found 1 important finding, 8 minor and 5 nits. Fixed:
- **Load warnings** (the important one): the constructor's custom-data size, above.
- **The fill light's aim ignored its own height.** It was aimed from the water line, at a point up the back glass in a tall tank. It now aims from where it is at the back of the floor, and the test checks the exact direction.
- **An algae film made the backdrop glow three times brighter, in green**, since the glow used the surface's colour. The glow now has its own colour, dimmed by the film.
- **The sand's texture was trilinear.** It now uses the World group's anisotropic filter, as the floor is seen at a grazing angle.
- **The material version missed numbers inside the graph functions.** It now fingerprints their compiled code.
- **Test gaps:** the feeder's looks, a swapped light's looks, the exact aim, the glow's colour, and a bright heater's tube kept within 0..1 are now tested. The save-and-load and missing-material paths were confirmed by reading and are not tested.
- **Docs:** the glow and fill switch at the timer rather than fading; when the materials load; the fill light's cost.
- **Nits:**
  - the pebbles' cell size is passed in rather than assumed;
  - the sand's textures failing now warns;
  - part colours are clamped to an albedo.

Not changed:
- **The fill light's reach past the glass** (known issue below; lighting channels would fix it).
- **The custom data's render-state refresh on the last instance**: it runs only when a model changes.
- **The bubbles' interim material instance at start**: harmless.

### Known issues
- **The fill light's cost and reach.**
  - It costs 1.27 ms per aquarium in view at Low. The GPU's 95th percentile at Low with four aquariums is now just over 16.7 ms on this chip.
  - It has no shadows, so it reaches the inside of the stand's cabinet and what stands just behind the back glass. At Low, with no shadows at all, the tank's light reaches the cabinet too.
- **The sand's front face reads as a dark band** (about 17 of 255): it faces away from both lights.
- **The equipment is still made of cylinders**, in better looks.
- **Fins a little small, and every fish of a species alike** (M39).
- **Not looked at on a screen** beyond the captures: `RELEASE_CHECKLIST.md`, check 11.
- **Open items from before:** as in M39.

---

## 2026-12-07 — M39: The fish's art

The third step of the art pass (approved 2026-12-07): each species gets a generated mesh with its markings, which bends as the fish swims. The tank's setting (M40) follows.

### Decisions
- **One mesh per species, no rig.** The swim already turns, banks, speeds and slows each fish; what the placeholder lacked was a body that flexes. A rig and animation per fish would cost far more than the fish are on screen. So `Scripts/Art/Blender/MakeFish.py` builds one mesh per species, and its material bends it.
- **The bend is in the material, from per-instance custom data.** `M_AquariaFish` moves each vertex sideways by L × s × (0.04 + 0.26 u²) × sin(φ − 2.4 u): u along the fish (a second UV channel, `Bend`), φ the fish's tail phase and s the sine of its species' tail swing. The school writes φ and s for each fish every frame (four floats per instance, with last frame's two for the motion vectors). The constants are `AquariaFishBodyPlan`'s, held in the material as parameters the test reads.
- **The art keeps within the placeholder's bounds.** The swim keeps each fish clear of the glass, the sand, the surface and the aquascape by bounds worked out for the sphere and cone. `MakeFish.py` checks every vertex against those bounds, bent as far as the material bends it, at the species' proportions; the test checks the same in the game. So nothing about the swim, picking or the saves changes; the save version stays 16. The cost: fins a little smaller than a real fish's.
- **A fish is drawn at its species' size** (its adult length), as the placeholder was, scaled uniformly from a 100 cm mesh.
- **A dead fish lies straight** (swing 0).
- **Reduced motion does not still the fish.** The bend is their swimming, which went on under reduced motion before.
- **Vertex colours, no textures**, as for the hardscape and plants. A body's section has its vertices spaced evenly along its outline rather than by angle, so the flanks, where the stripes run, are not starved of vertices.

### Completed work
- `Scripts/Art/Blender/MakeFish.py`: neon tetra, bronze corydoras, pearl gourami, harlequin rasbora, otocinclus and kribensis, each a body from a few curves, fins (single sheets), eyes and painted markings; the bounds check (`Bounds`). `aquaria_art.py`: the second UV channel is named by the builder (`Sway` for plants, `Bend` for fish), so the plants' exports are unchanged.
- `Data/species.json`: each species' `visual.mesh`. `ImportContent.py` checks it (an asset name or null) and sets `UAquariaSpeciesDefinition::Mesh`.
- `ImportArt.py`: the `Fish` kind; builds `M_AquariaFish` (two-sided, opaque, lit; the bend from custom data 0–3 through a `PreviousFrameSwitch`, turned into the world by the instance's transform); stops if a record's bend is not the material's; extends each fish mesh's bounds sideways by its tail's furthest bend. Every connection in the fish graph is checked.
- C++: `AquariaFishBodyPlan` (`ArtBend*`, `ArtCustomData*`, `GetArtBendU`, `GetArtBendFraction`, `GetArtSwingSine`, `ComputeArtTransform`); `UAquariaFishSchoolComponent` draws a species with its art (one instance per fish, no tail instances) or, without art or if its mesh does not load (said once), the placeholder; `UpdateArtCustomData`.
- `ReleaseTools.ps1`: the package must hold the fish material (the meshes come from `Art/Export` as before).
- Tests:
  - `Aquaria.Art.FishMeshes`: the material (two-sided, bending, its parameters equal to the code's constants, reading custom data 0–3, switching to last frame's); each species' mesh against its record (made for the species' current length, proportions and swing, and the code's bend), its set-up, its `Bend` channel, every vertex bent within the swim's bounds (banked 0–20°, dead and rolled 0–90°), bounds that hold the bent fish, colours, the geometry hash; no stray exports or assets.
  - `Aquaria.World.FishArt`: the school draws a species with its art, places and scales each fish as `ComputeArtTransform` does, writes each fish's phase and swing and last frame's (kept when a frame draws twice), stills a dead fish, and draws a species whose mesh does not load as the placeholder, saying so once.
  - `Aquaria.Content.ImportedAssetsMatchJson` compares `visual.mesh`.
- Docs: `ART_AND_ASSET_PIPELINE.md` (§4 and §5 status; §9: the fish, their checks, the table, descriptions, known issues), `TECHNICAL_ARCHITECTURE.md`, `RELEASE_CHECKLIST.md` (check 10, the fish), `CLAUDE.md`.

### Findings on the way
- **Fins against the bounds.** The first neon's pectoral fins reached past the bound of a fish lying dead on its side, its back fin past the bound of one lying flat, and the gourami's thread-like fins far below its body. Paired fins are now kept within 95% of the placeholder's half-width and median fins within 96% of its half-height, and the threads hang at a shallower angle.
- **Stripes need vertices.** Spaced by angle, a squarish section put only two or three vertices on its flanks, and the otocinclus' and kribensis' stripes drew as thin lines or not at all. Spacing them along the outline, and widening those stripes, fixed it.
- **The editing library names a node's only input "".** Connecting to the Transform node's "Input" silently failed (the material then failed to compile, "Missing Transform input vector"); the library shortens "Input" to nothing. The fish graph now fails at once on any connection that does not take.
- **The test world counts a frame after its tick.** A draw straight after a test tick belongs to the next frame, so the test of "two draws in one frame" draws twice between ticks.

### Verification
- **Builds:** the editor and the game build with no warnings.
- **Tests:** the full suite, 321 of 321, passed twice; the last run came after every fix below.
- **The art is repeatable:** `MakeFish.py`, `MakeScape.py` and `MakePlants.py` run again changed no file; `ImportArt.py` imported nothing (24 unchanged) and `ImportContent.py` changed nothing.
- **Captures** (Intel UHD 630, 1920 × 1080): at Epic, the six species are drawn with their art and markings (14.5 FPS, one aquarium; M38: 13.8–14.3). At Low, packaged, four aquariums, FXAA: 79.9 FPS, GPU 12.51 ms (M38: 82.3 FPS, 12.15 ms): the fish's art costs about 0.4 ms.
- **Package and smoke test:** the Development package (1,038 MB) holds the fish material and meshes (`ReleaseTools.ps1`). It ran 60 s offscreen and closed with no crash report.
- **Soak** (15 min, four aquariums at the fastest speed, cared for): OK.
  - 900 s, from game day 0 to 225; 60 samples; 8 saves and loads.
  - Fish 20 → 50, none died; no state problem; no warning or error logged.
  - Committed memory 444 → 441 MB; objects 35,815 → 35,788; handles 672 → 670; threads 39 → 37.
  - The care matched M38's run but for four feedings (3,814 against 3,818).
  - 59.7 → 60.0 FPS.

### Review
One read-only review. It found no defect in the drawing code, the import scripts or the bounds argument. Fixed:
- **Nothing tied the fish material's wiring to the code.** The test checked the bend's three parameters and that custom data 0–3 were read somewhere, so a material reading the phase as the swing (a tail bent about six times too far, through the glass) would have passed. `Aquaria.Art.FishMeshes` now follows the graph: the phase from custom data 0 and 2 into the wave, the swing from 1 and 3 scaled by 100, u from UV channel 1, sines of period 2π, the offset from the instance's space to the world's.
- **The test required art for every species**, where the data and docs allow `null` (the placeholder). It now skips a species without art, saying so.
- **Doc gaps:** the parameters' names in `AquariaFishBodyPlan.h`; the missing-mesh warning is said once per mesh by each school, not once in all.

### Known issues
- **Fins a little small**, kept within the placeholder's bounds (above).
- **Every fish of a species looks the same and is the same size**; they differ in behaviour and tail phase.
- **Some fish near the surface draw dark**, the gouramis most: their sides get little light (captures at Low and Epic, in several views; plants and the back wall at that height are lit). The likely cause, not yet confirmed: the tank's light is a narrow strip along the middle of the lid shining down, so the side of a flat fish that faces the viewer, when the fish swims nearer the front than that strip, faces away from it, and this renderer has no bounce light to fill it. The rounder placeholders showed it less. For the lighting work (M40).
- **Dark dots along shadow edges** on the stones and plants (M37, M38), and jagged shadow edges on the larger fish: also for M40.
- **Not looked at on a screen** beyond the captures: `RELEASE_CHECKLIST.md`, *The aquascape's art*, check 10.
- **Open items from before:** as in M38.

---

## 2026-12-07 — M38: The plants' art

The second step of the art pass (approved 2026-12-07): the four plants get generated meshes that sway in the water. Fish (M39) and the tank's setting (M40) follow.

### Decisions
- **Plants are made like the hardscape** (M37): a Blender script, `Scripts/Art/Blender/MakePlants.py`, builds two meshes per plant from seeds, each inside its item's placeholder shape. The simulation, the fish's obstacles, picking, the placement rules and saves are unchanged; the save version stays 16. A plant grows as its shape did: the game stretches its mesh upward.
- **Authored in centimetres.** A plant is built from its item's size in `Data/scape_items.json` and put into the unit box, so a leaf keeps its real width. Each leaf is fitted into the shape by leaning it less or, if that is not enough, shortening it.
- **The sway is in the material, not in code.** `M_AquariaPlant` moves each vertex by its share of the sway (a second UV channel, `Sway`: 0 at the roots, up to 1 at the tips) in a slow current: a sine of the world's time and position, 1.6 cm at full share, with a smaller sine across it. Nothing ticks for it. The time is the world's, so the plants sway at the same pace at any game speed.
- **The sway never reaches the glass.** It takes a leaf a little outside its shape, so each leaf's sway is scaled down until it could not come within 1 mm of the glass at the item's smallest scale, wherever the item stands (the placement rules keep its footprint 0.5 cm from the glass). Java ferns and carpets keep all their sway; Vallisneria and sword leaves that reach their shape's edge keep a quarter to a half.
- **Reduced motion stills the plants.** The world's `MPC_AquariaMotion` holds one value, `Sway`. `UAquariaWaterEffectsComponent`, which already stills the ripples, sets it to 0 under reduced motion and to 1 otherwise, and holds the collection.
- **Two-sided leaves.** A leaf is one folded sheet, drawn from both sides, which keeps the meshes small (at most 7,110 triangles).
- **A plant's construction ghost and selection marker are its shape**: the marker material is one-sided and would draw the leaves by halves, and a still copy would cut through the swaying leaves.
- **A mesh's material is named by its record** (`"material": "plant"`; `"scape"` when none), so `ImportArt.py` imports both kinds from the one folder.

### Completed work
- `Scripts/Art/Blender/MakePlants.py`: Vallisneria (long twisting ribbons), Amazon sword (a rosette of broad, stalked leaves), Java fern (dark wavy fronds on a brown rhizome) and a dwarf carpet (a mat of tiny plantlets with a rounded, ragged outline); the glass limit (`Plant.limit_sway`).
- `aquaria_art.py`: the sway channel (`Builder.set_sway`), `item_data`, `item_size` and `cm_to_unit`, the sway and glass constants; the geometry hash covers further UV channels.
- `ImportArt.py`: builds `M_AquariaPlant` and `MPC_AquariaMotion` (with a token the plant material records); picks each mesh's material from its record; checks a plant mesh has its sway channel and was made for at least the material's reach; graph versions from a wiring number and a hash of the constants.
- `Data/scape_items.json` names each plant's meshes; `ImportContent.py` set them.
- `UAquariaWaterEffectsComponent::MotionCollection`, `SwayParameter`, `GetPlantSway` and `UpdatePlantSway`; `AAquariaTankActor::GetItemMesh` gives plants' markers their shape.
- `ReleaseTools.ps1`: the package must hold the plant material and the motion collection.
- Tests:
  - `Aquaria.Art.ScapeMeshes` now requires art for every item, and checks each mesh's material by category.
  - It checks the plant material (two-sided, moving its vertices, reading the collection's Sway) and the collection (Sway 1).
  - It checks each plant's sway channel: identified by its V, still at the roots, enough at the tips, and never into the glass at the smallest scale.
  - `Aquaria.World.WaterEffects` checks reduced motion sets the world's Sway to 0, and back to 1.
  - `Aquaria.World.ScapeArt` checks a fern is drawn with its art and its markers are its shape.
- Docs: `ART_AND_ASSET_PIPELINE.md` (§5 status; §9: the plant material, the sway and its glass limit, the versions, the table), `TECHNICAL_ARCHITECTURE.md`, `RELEASE_CHECKLIST.md` (three plant checks and one of the pace), `Soak.ps1` (what its frame rate means), `PLAYER_GUIDE.md` (reduced motion), `CLAUDE.md`.

### Findings on the way
- **A square carpet read as a tile.** The first carpet filled its item's 20 × 20 cm box to the edges, and from above it was a hard-edged green square. Its plantlets now thin and shrink toward a rounded outline that wanders with noise, with a few runners past it.
- **This engine's `delete_all_material_expressions` removes only about half of a graph's nodes per call.** Every rebuild in place had left orphans; `M_AquariaScape` had carried one since M37. `ImportArt.py` now deletes until none is left, records how many nodes its build made, and rebuilds a material holding any other number. Both materials were rebuilt clean (3 and 24 nodes).
- **The import flips a UV channel's V** (v to 1 − v): the sway channel's V is 1 in the engine, not the 0 the generator writes.
- **The UV-channel count is on the static mesh editor subsystem** in this engine's Python, not on the mesh.
- **A soak's frame rate can read 48 FPS when nothing is slow.** M38's soak held 60 FPS for 390 s and then read about 48, where every soak since M32 had held 60. The plants were not the cause:
  - Profiled, the slow frames were idle, not busy.
  - With the frame limit off, the same soak ran at 105–112 FPS. With vsync off and the limit kept, it read 47–48 FPS.
  - The engine's frame limiter sleeps through a frame's spare time and counts on a 1 ms timer. Windows 11 need not give that timer to a process the user can neither see nor hear: an offscreen, silent soak with the screen switched off (it goes off after 5 minutes). The system timer then stood at 15.6 ms, so each sleep took about 15.6 ms and a frame of about 9 ms took about 31.
  - `Soak.ps1` now says so, as its frame rate is not judged. A game on a screen is seen, so it should get its timer. `RELEASE_CHECKLIST.md` now checks the pace on a screen (*The aquascape's art*, 9).

### Verification
- **Builds:** the editor and the game build with no warnings.
- **Tests:** the full suite, 319 of 319, passed twice; the last run came after every fix below.
- **The art is repeatable:** `MakePlants.py` run again changed no file, and `ImportArt.py` imported nothing (18 unchanged); the materials' files kept their bytes.
- **Captures** (Epic, 1920 × 1080, Intel UHD 630) show the plants drawn with their art and swaying. Between two frames a second apart, 33–43% of the pixels of the Vallisneria changed and none of the bare substrate. At Epic: 13.8–14.3 FPS (M37: 14.5–14.9).
- **Low, packaged, four aquariums, 1920 × 1080, FXAA:** 82.3 FPS, GPU 12.15 ms (median). Before any art (M29), the same capture gave 86.2 FPS and 11.54 ms: the hardscape and the plants together cost about 0.6 ms at Low.
- **Package and smoke test:** the Development package (1,037 MB) holds the plant material and the motion collection (`ReleaseTools.ps1`). It ran 60 s offscreen with no warning.
- **Soak** (15 min, four aquariums at the fastest speed, cared for): OK.
  - 900 s, from game day 0 to 225; 60 samples; 8 saves and loads.
  - Fish 20 → 50, none died; no state problem; no warning or error logged.
  - Committed memory 433 → 441 MB; objects 35,879 → 35,834; handles 669 → 667; threads 39 → 37 (the process's medians, second quarter → last).
  - The care matched M37's run exactly (3,818 feedings, 114 water changes, 345 plants trimmed …).
  - The frame rate read 60 for the first 390 s and about 48 after: see the finding below.

### Review
One read-only review. Fixed:
- **Leaves could sway through the glass.** The sway moved tips up to 1.8 cm outside their shape, and the glass clearance is 0.5 cm. Each leaf's sway is now limited as above. `Aquaria.Art.ScapeMeshes` checks every plant vertex against the glass at its item's smallest scale. The import refuses a material that sways further than the meshes were made for.
- **Reduced motion could fail in a package.** Nothing but a loaded plant material held the motion collection. Once it was unloaded, the world forgot Sway 0, and a plant placed later swayed. The component now holds it.
- **A plant's ghost and selection marker showed half its leaves** (a one-sided material on single-sheet leaves) and did not sway. They are its shape now.
- **A changed sway constant, or a remade collection, did not rebuild the plant material.** Graph versions now come from the constants and the collection's token. This brought the node-deletion finding above to light.
- **The sway test could pass with the wrong channel or swaying roots.** It now identifies the channel by its V and checks the lowest centimetre of each plant.

### Known issues
- **Gentle sway for leaves at their shape's edge.** The glass limit is set for an item's smallest scale and the nearest place to the glass, so a Vallisneria or a sword sways less than it could at a larger scale or in the middle of the tank.
- **Turning reduced motion off** restarts the sway where its wave is at that moment: the plants move up to about 1.8 cm in one frame.
- **Dark dots along leaf and shadow edges**, as on the stones (M37): for the lighting work (M40).
- **The frame rate at Epic** on this machine's Intel UHD 630 measured 13.8–14.3 FPS (M37: 14.5–14.9). At Low, the art costs about 0.6 ms of GPU time (above). The plants' cost was not measured apart from the hardscape's.
- **Not looked at on a screen** beyond the captures: `RELEASE_CHECKLIST.md`, *The aquascape's art*, checks 6–9.
- **Open items from before:** as in M37.

---

## 2026-12-07 — M37: The art pipeline and the hardscape's art

The art pass began (approved 2026-12-07): M37 the pipeline and the hardscape, then plants (M38), fish (M39) and the tank's setting (M40). Blender 5.3 is installed on this machine (`C:\Program Files\Blender Foundation\Blender 5.3`).

### Decisions
- **The art is generated, not modelled or bought.** Each mesh is built from a seed by a Python script run in Blender (`Scripts/Art/Blender`), like the icon (M36). So all of it is original, can be reviewed as code, and can be made again exactly. The scripts are the source; the `.blend` a generator saves (`Saved/Art`) is for looking at.
- **The art takes the placeholder shapes' place, inside them.** Each mesh is made in its shape's 100 cm box and inside its envelope (sphere, upright or lying cylinder, cone, box), and the game sizes it as it sized the shape (`GetShapeTransform`). The fish's obstacles, picking, the placement rules and saves use the shape, so none of them changes, and the save version stays 16.
- **Colour per vertex, no textures yet.** The albedo is in the vertex colour and the roughness in its alpha (0.25–0.95), read by one material, `M_AquariaScape`. This keeps the meshes small and the material cheap on this machine's integrated chip; textures can come later on the projected UVs the meshes carry.
- **Several meshes per item, chosen by the item's id** (`AquariaScapePlacement::GetMeshVariant`, FNV-1a of the id), so placed stones are not clones, an item keeps its look through saves, and the construction ghost shows the look the item will have.
- **No Nanite, no collision, one level of detail.** The meshes are small and few (at most 20,480 triangles), drawn instanced; the game picks items and steers fish by their shapes.
- **A missing mesh draws the placeholder.** A package or a clone without the art still shows every item, as its shape, with one warning per mesh.
- **The art is always cooked** (`/Game/Aquaria/Art` in `DirectoriesToAlwaysCook`): the items reach their meshes by soft reference. `Package.ps1` and `ReleaseCheck.ps1` check that every mesh in `Art/Export` is in the package.

### Completed work
- `Scripts/Art/Blender/aquaria_art.py`: the shared conventions and helpers (axes, the shapes' envelopes, noise, a mesh builder with vertex colour and UVs, an outward-facing check, the recorded FBX export settings, an export that leaves an unchanged mesh's files as they are).
- `Scripts/Art/Blender/MakeScape.py`: three river stones, three lava rocks, two slate slabs and two driftwood branches (`ART_AND_ASSET_PIPELINE.md` §9 has the table).
- `Scripts/RunBlender.ps1`: runs a generator headless with Blender's factory settings; `-Only`, `-Out`, `-Blend`.
- `Scripts/Editor/ImportArt.py`: builds `M_AquariaScape` and imports the meshes, then sets each one up and checks it.
- `UAquariaScapeItemDefinition::Meshes`; `Data/scape_items.json` names each hardscape item's meshes (plants none yet), and `ImportContent.py` sets them.
- `AAquariaTankActor` draws each item's art mesh, one instanced component per definition and variant (`GetScapePartName`), and its ghost and selection marker show it.
- Tests: `Aquaria.Art.ScapeMeshes`, `Aquaria.World.ScapeArt`, `Aquaria.Scape.MeshVariant`, and the meshes in `Aquaria.Content.ImportedAssetsMatchJson`.
- Docs: `ART_AND_ASSET_PIPELINE.md` (§5 and §6 status, new §9), `TECHNICAL_ARCHITECTURE.md`, `RELEASE_CHECKLIST.md` (*The aquascape's art*), `CLAUDE.md`.

### Findings on the way
- **Axes and scale, checked before any batch export.** An asymmetric test box (in Blender X −0.1..0.6 m, Y −0.2..0.4, Z −0.3..0.5, each face its own colour) was exported with these settings and imported: 1 Blender metre is 100 cm, Blender +X is Unreal +X, +Y is −Y, and Z is up. `aquaria_art.py` maps item space to Blender by this.
- **This engine's import ignored the task's settings.** Nanite came out on and a convex collision hull was made, whatever the import task asked. `ImportArt.py` sets every mesh up after the import and checks it (the review found the hull: `get_simple_collision_count` leaves convex hulls out).
- **Vertex colours reach the shader sRGB-encoded.** The engine's sources show it: the FBX reader decodes the bytes, the mesh build encodes them again, and the vertex factory does not decode them. The first captures drew the stones washed out; the material now decodes them (a power of 2.2).
- **A tube built inside out drew as a flat, striped ribbon.** The driftwood looked like a flat band in the first captures. Its faces pointed inward. The tube builder now orients its faces, and every generator checks a mesh's signed volume is positive before export.
- **Smoother shapes needed more vertices.** The first river stones (642 vertices) showed facets; they have 2,562, the lava rocks 10,242.

### Verification
- Builds: the editor and the game targets.
- Tests: 319 of 319 on the final code, with the 3 new ones. (The run before the review's fixes passed too; one test there carried the engine's network check timing out, `LogHttp`, as in M26.)
- Each step of the pipeline run twice: the second changed no file (`MakeScape.py`: 10 unchanged; `ImportArt.py`: 0 imported, 10 unchanged). A record changed by hand was rewritten alone, its FBX untouched.
- Captures (`Scripts/Capture.ps1 -Quality 3`, 1920 × 1080, this machine's Intel UHD Graphics 630; made before the review's fixes, which changed no geometry): 14.5–14.9 FPS at Epic, as before the art (M28: 15). The stones read as warm brown and grey stone, the slate as dark layers, the driftwood as a round, brown, grooved branch.
- The Development package: `Package.ps1 -Configuration Development -Clean`, 1,036 MB (M36: 1,030 MB) in 2.4 min. Its check found the art in it.
- Smoke test: 60 s, no crash report, and no missing-mesh warning in the game's log.
- Soak, 15 minutes (`Saved/Soak/m37-15min`): OK. A missing mesh would have logged a warning and failed it.
  - 900 s, game days 0 to 225, four aquariums kept as a careful player would.
  - Fish went from 20 to 50, and none died. 8 saves and loads, none with a problem.
  - Committed memory 439.2 → 439.9 MB (second quarter to last); objects 35,815 → 35,815; handles 666 → 664; threads 38 → 37.
  - No warning, error or state problem. 59.9–60.0 FPS.

### Review
One read-only review. Fixed:
- **Items vanished when several of an item's meshes were missing.** Each missing variant was grouped apart but drawn by the same placeholder component, so each group cleared the one before. A missing mesh now has no variant. `Aquaria.World.ScapeArt` places stones picking two missing meshes and checks all three are drawn.
- **Two ids differing only in their closing number could share a component** (`FName(Id, Variant + 1)` replaces an id's number). Components are now keyed by text, `<id>#<variant>`.
- **A failed reimport could be reported as done.** `ImportArt.py` took whatever mesh was at the path and stamped the new hash on it. It now requires the mesh to be one the import made.
- **The "unchanged" check missed changes to normals and records.** The hash now covers the sharp edges and faces and the export settings, and a record whose fields changed is rewritten.
- The convex collision hull above; `__pycache__` ignored; `ImportArt.py`'s bounds allowance matched to the generators' (0.25 cm); the test now checks the normals and lightmap UVs too; a wrong comment fixed.
- Found on the way: `RunBlender.ps1 -Arguments '--only','<name>'` reached the script as one string under `powershell -File`. It takes `-Only`, `-Out` and `-Blend` now.

### Known issues
- **Dark dots along the edges of shadows on the stones.** They showed on the placeholders too: the shadows or the caustics decal. For the lighting work (M40).
- **The driftwood's side branches are short:** the item is 6 cm thick, and the branches stay inside its cylinder.
- **The editor's preview** of a tank's starting aquascape still draws the placeholder shapes; game worlds draw the art.
- **The C++ test cannot catch a mirrored mesh:** every envelope is symmetric. The axis check above covers the mapping.
- **Not looked at on a screen** beyond the captures: `RELEASE_CHECKLIST.md`, *The aquascape's art*.
- **Open items from before:** as in M36 (2).

---

## 2026-12-07 — M36 (2): Release check of AQUARIA 0.9.0

The release procedure (`RELEASE_CHECKLIST.md`) run on version 0.9.0, commit `e6c6f0e` (M36), with no uncommitted changes or untracked files. Machine: Intel Core i7-8700 (6 cores), 64 GB, Intel UHD Graphics 630 (DirectX 11, driver 26.20.100.7642), Windows 11 Pro 10.0.26200.

### Results, step by step
1. **What is released:** version 0.9.0, a release candidate. The company and copyright are still the placeholders.
2. **The automated tests:** 316 of 316 on the code of `e6c6f0e` (its review fixes changed only scripts and docs; M36's entry).
3. **The Development package:** `Package.ps1 -Configuration Development -Clean`, 1,030 MB in 2.2 min. On it:
   - `DisplayCheck.ps1`: OK.
   - `AutoSaveCheck.ps1`: OK, all five runs.
   - `Soak.ps1 -Minutes 60` (`Saved/Soak/v0.9.0-60min`): OK. Four aquariums, kept as a careful player would:
     - 3,600 s, game days 0 to 899.9.
     - Fish went from 20 to 50, and none died.
     - 30 saves and loads, none with a problem; the largest save was 70.2 KB, saved in 29 ms or less and loaded in 7 ms.
     - Committed memory 438 → 437 MB; objects 35,844 → 35,799; handles (662) and threads (37) unchanged.
     - No warning, error or state problem.
     - 58.0–60.0 FPS in the 240 samples. One frame took 488 ms, in the sample of the save and load at day 180; M32's 60-minute soak had two such hitches (590 and 508 ms).
     - The care given: 14,614 feedings, 498 water changes, 88 media rinsed, 8 replaced, 161 services, 6 pieces of equipment installed, 30 fish bought, and nothing refused or failed.
4. **The Shipping package:** `Package.ps1 -Configuration Shipping -Clean`, 446 MB in 2.1 min. Its symbols are in `Saved\Packaged\Shipping\Symbols`.
5. **The release check:** `ReleaseCheck.ps1 -Zip`: all 34 checks passed (`Saved\Release\Check-20261207-153442`).
   - Both packages were made from `e6c6f0e` with no changes, at 0.9.0.
   - Both executables of each package carry the name, version, company, copyright and icon.
   - Each package holds the guide, the runtime's installer and the effect materials.
   - Shipping holds no symbols.
   - Each package ran for 60 s. The Development package logged `[AQUARIA] Version: AQUARIA 0.9.0 (Development)` and found the guide beside it.

   The archive: `Saved\Release\AQUARIA-0.9.0-Windows.zip`, 308 MB, 29 entries, with no `.pdb` and no `Saved` folder.
   - SHA-256 `135BFC726A700FD7C35C21EC7E12D67A16CD02C78778B7887E6A855133F763DD`, the same in the `.sha256` file.
   - Unpacked into a folder of its own (446 MB, at a short path in the temp folder), its `Aquaria.exe` ran for 60 s under `SmokeTest.ps1` without a crash report.
6. **On a screen:** not made. This machine runs the game offscreen only. The checks in this file, and *The executables*, are still to make.
7. **On a clean PC:** not made. That the starter offers the Visual C++ runtime on a PC without it is still to check.
8. **Recorded** here. The commit is tagged `v0.9.0`: an annotated tag, which says that steps 6 and 7 are still to make.

### Known issues
- **0.9.0 is a release candidate,** not a release to players:
  - steps 6 and 7 are still to make;
  - the company and copyright are placeholders;
  - there is no installer or code signature;
  - prices, pay and art are placeholders;
  - 60 FPS is unmeasured on a graphics card.
- **One hitch per long soak at a save and load** (488 ms here). In play a load happens only on F9 or at the start.
- **Open items from before:** as in M36.

---

## 2026-12-07 — M36: Release preparation (Phase 7)

### Decisions
- **One place for the version: `Config/DefaultGame.ini`.** `ProjectVersion` is now 0.9.0: a release candidate, since prices, pay and art are still placeholders and 60 FPS on a discrete GPU is unmeasured. `Source/Aquaria.Target.cs` reads it into the build's `BuildVersion` and turns on `bSetResourceVersions`. The executables' FileVersion and ProductVersion text is then 0.9.0 in every configuration, not only Shipping. The game logs it and the Help panel ends with it.
- **The executables no longer say "Epic Games, Inc.".** Before M36:
  - the game executable named Epic as its company, with the engine's "Fill out your copyright notice" text;
  - the starter `Aquaria.exe` (the engine's precompiled `BootstrapPackagedGame`, which UAT copies) called itself BootstrapPackagedGame, version `++UE5+Release-5.8-CL-58210709`.

  `CompanyName` and `CopyrightNotice` are set: "AQUARIA" and "Copyright 2026 AQUARIA", placeholders until the owner's name is decided (one place, checked by `ReleaseCheck.ps1`). `Package.ps1` gives the starter the game executable's version resource after UAT, since UAT sets only its icon.
- **An icon of its own.** `Build/Windows/Application.ico`: a fish in a rounded tile of aquarium water, with a leaf, sand and bubbles. It is drawn by `Scripts/Art/MakeIcon.py` in code, so it is original and can be redrawn, at 16–256 px (BMP up to 128, PNG at 256, as Windows recommends).
- **The Visual C++ runtime ships with the game** (`-prereqs`): without it, the game cannot start on a PC that lacks the runtime. UAT stages `vc_redist.x64.exe` for the starter to run.
- **A release is checked, not assembled by hand.**
  - `Package.ps1` records the commit it packaged.
  - `ReleaseCheck.ps1` refuses packages not made from the commit checked out, checks what both carry, and smoke-tests both.
  - Only then does it archive the Shipping package with its SHA-256.
  - `RELEASE_CHECKLIST.md` now begins with the whole procedure, in order.
- **Not done:** an installer, a code signature and a store build. Each needs a decision of the owner's (a signing certificate, a storefront). The archive is unpacked anywhere and started with `Aquaria.exe`.

### Completed
- **Identity:** `Config/DefaultGame.ini` (version, company, copyright, display title); `Source/Aquaria.Target.cs`; `Build/Windows/Application.ico` and `Scripts/Art/MakeIcon.py`.
- **In the game:** the version in the log (`[AQUARIA] Version: AQUARIA 0.9.0 (Development)`) and at the end of the Help panel.
- **Scripts:**
  - `Scripts/ReleaseTools.ps1` (new: the identity, the commit, and the executables' Win32 resources);
  - `Package.ps1` (`-prereqs`, the starter's version, the identity and icon checks, `package.json`);
  - `Scripts/ReleaseCheck.ps1` (new).
- **Docs:** `RELEASE_CHECKLIST.md` (*Release procedure*, *The executables*), `TECHNICAL_ARCHITECTURE.md` (packaging), `RISK_REGISTER.md` (a game that will not start), `CLAUDE.md` (the release commands).
- **Tests:** `Aquaria.Foundation.ProjectIdentity` (the name, a major.minor.patch version, a company and copyright that are not the engine's, and an icon with 16, 24, 32, 48 and 256 px images); the version in `Aquaria.UI.Help.View`, `Aquaria.UI.Hud.HelpPanel` and `Aquaria.World.Settings`.

### Review
One review agent read the change and the engine's build and packaging sources. It also ran `CopyVersion` on a scratch copy of a packaged starter: one version resource is left, and the starter's own data (the game it runs, its arguments) is unchanged. It found these problems, all confirmed and fixed:
- **The smoke test could end `ReleaseCheck.ps1` with no report.** Windows PowerShell turns a child's stderr into error records under `*>`. With `$ErrorActionPreference = 'Stop'`, the first one (a game already running, say) stopped the script before any result was written. The call now runs under `Continue`.
- **An old `package.json` could outlive a failed package.** `-Clean` removes only the `Windows` folder. `Package.ps1` now deletes the record before UAT starts and writes it again only on success.
- **Untracked files did not count as changes.** A new file not yet added to git, such as the icon itself, could be built into a package recorded as "clean" at a commit without it. They count now (ignored ones, such as `Saved`, do not).
- **Smaller ones:**
  - A missing game executable skipped `Package.ps1`'s identity check without saying so.
  - The fields were compared ignoring case.
  - A missing icon or an unreadable executable ended the scripts without a result.
  - A `-Shipping` path with `..` gave wrong names inside the archive.
- **Wording.** The starter does not simply run the runtime's installer: its binary shows it says what is missing and asks first, then runs `vc_redist.x64.exe /passive /norestart`, which needs elevation. The docs and the clean-PC check say so now.
- **Noted, not changed:**
  - The numeric file version stays the engine's 5.8.3.0, set by `Default.rc2`.
  - A Shipping starter's OriginalFilename names the game's executable.
  - The starter keeps a security directory entry from the engine's stripped signature; this is UAT's, not new. It must be cleared before Authenticode signing, as `RELEASE_CHECKLIST.md` says.
  - `BuildVersion` does not reach `FApp::GetBuildVersion`, because the engine's `BuildSettings` is precompiled, and nothing in `Source/` reads it.

### Verification
- `Scripts/Build.ps1` (editor and game targets): succeeded, no warnings.
  - The game executable built in Development carries AQUARIA, 0.9.0, the company and the copyright: before M36 it said Epic Games, Inc. and 5.8.3.
  - UBT accepted `BuildVersion` and `bSetResourceVersions` on the game target, with the installed engine's shared build environment.
- `Scripts/RunTests.ps1`, the full suite: 316 of 316 (the review's fixes changed only scripts and docs).
- `ReleaseCheck.ps1 -SkipSmokeTest -AllowUncommitted` on the M35 packages failed where they lack M36: no `package.json`, the engine's identity on both executables, no icon images, no runtime installer, and a Shipping package from before M35 without the guide. That shows the checks catch what they should.
- Packaging both configurations from this commit, and the release procedure on them: the next entry.

### Known issues
- **The company and copyright are placeholders** until the owner's name is decided (`DefaultGame.ini`).
- **No installer or code signature.** Windows SmartScreen may warn when a downloaded `Aquaria.exe` is first started.
- **The clean-PC start is not checked:** that the starter installs the runtime on a PC without it is a `RELEASE_CHECKLIST.md` check still to make (Windows Sandbox will do).
- **The executables' numeric file version** (Details shows it only as "File version") stays the engine's 5.8.3.0; the version text is 0.9.0.
- **Open items from before:** as in M35.

---

## 2026-12-07 — M35: Help and the player guide (Phase 7)

### Decisions
- **One table of controls, checked against the game's keys.** The HUD's controls line and construction's keys were hand-written strings, and a key added since (O, C, V) had to be remembered in each. Now `AquariaHelp::GetControls` holds every control once: the keys as the player reads them, what they do, a short hint, and the input set's actions and keys the row stands for. A test checks it against `FAquariaInputSet::Create`'s mapping both ways, chords included, so the Help panel, the guide and the hints cannot drift from what the game reads. Keys the input set does not read (the HUD's own while it has the keyboard, Alt+Enter and F11, the cursor in construction) are rows without actions.
- **The guide is checked word for word.** `Docs/PLAYER_GUIDE.md` repeats the steps, the controls and the glossary, and says more on the water, the filter, the fish, plants, equipment, the economy, saving and settings. A test reads it and fails unless those three parts are the game's, word for word and in order. The rest of it was checked by hand against the code, and by the review.
- **F1 and a Help button, not a tutorial.** A guided tutorial would need scripted steps and states; the game already explains each reading in its panels. The Help panel says how to begin in nine steps and where everything is, and the first start's message points to F1. Help is out of Tab's cycle, like Settings, and F1 and O behave alike (`TogglePanelShown`).
- **The guide ships as a text file beside the game** (`PLAYER_GUIDE.txt`), opened in the player's own text editor from the panel. Markdown reads well enough as plain text, and nothing new has to render it.

### Completed
- **Input:** `FAquariaInputSet::ToggleHelp` (F1), bound in `AAquariaPlayerController`; `AAquariaHUD::ToggleHelpPanel`.
- **`AquariaHelp` and `AquariaHelpView`** (`UI/AquariaHelpView.h`): the controls in five groups, the getting-started steps, 17 terms, `ControlsLine`, `FindGuide` and the panel's content.
- **UI:** the Help panel and the strip's Help button in `SAquariaHud`; `AAquariaHUD::OpenGuide` and the log line saying where the guide is; the controls line and construction's keys made from the table; the first start's message.
- **Docs:** `PLAYER_GUIDE.md` (new); `TECHNICAL_ARCHITECTURE.md` (*Help and the player guide*, packaging); `UI_UX_SPECIFICATION.md` §10; `RELEASE_CHECKLIST.md` (*Help and the player guide*, six checks); `CLAUDE.md` (`Package.ps1`).
- **Scripts:** `Package.ps1` copies the guide beside the game and checks the copy.
- **Tests:** `Aquaria.UI.Help.ControlsMatchTheBindings`, `Aquaria.UI.Help.View`, `Aquaria.UI.Help.GuideMatchesTheGame`, `Aquaria.UI.Hud.HelpPanel` (with its layout at 150% and Larger text); F1 in `Aquaria.World.Settings` (the key, the panel, the guide found in `Docs`, opening it through a stand-in); `Aquaria.UI.InputBindings` (54 mappings).

### Review
One review agent checked every statement of the guide and the Help panel against the code and data, and read the C++ and the script. It found these problems, all confirmed in the code and fixed:
- **Swapping the filter.** The guide said a new model "comes with new media, so its bacteria must grow again". The bacteria move over with the media (`ReplaceFilter`), as the Filtration panel itself says.
- **A save that cannot be loaded.** The guide said nothing is then saved by itself, and named `quick.damaged.json`. Since M34 the save is set aside as `quick.set-aside.json` and the new aquarium is saved by itself; saving stops only if setting it aside fails.
- **Nitrate.** "Water changes are the only way nitrate leaves the tank" contradicted the glossary: plants and algae take some. Changed in the game's step and the guide.
- **Bought aquariums are bare.** The guide implied each comes with a heater, light, air pump and feeder; only the first does. Cycling is calibrated at 25 °C, and the bacteria grow more slowly in the cooler room, so the step and the guide now say to install a heater first.
- **Smaller ones:**
  - At Danger the Water panel says to change half the water, not 25%.
  - "Drying out" kills no bacteria in the simulation, so it is gone from the glossary.
  - The Up and Left arrows go to the button before, not the next.
  - One goal pays no reputation.
  - The sponge filter has a single medium.
  - Placed driftwood is never soaked.
- **Hardening.** `OpenGuide` now opens nothing under automated tests unless a test gives it a stand-in, so a test that forgets one cannot start a text editor. The world test checks this.
- **Limits it noted and I kept:**
  - The guide test checks the game's steps, controls and glossary in the guide, not the rest of the guide's prose: that is checked by reading.
  - The rows for keys the input set does not read (the buttons by keyboard, Alt+Enter and F11) are not checked against code.
  - Which of two keys in one row does which (`[` or `]`) is left to the older `Aquaria.UI.InputBindings`.

### Verification
- `Scripts/Build.ps1` (editor): succeeded, no warnings.
- `Scripts/RunTests.ps1`, the full suite: 315 of 315 before the review's fixes and 315 of 315 after them (the Help, HUD, input and settings tests were run first).
- `Scripts/Package.ps1 -Configuration Development -Clean`: OK, 1,001 MB, with `PLAYER_GUIDE.txt` beside the game, the same bytes as `Docs/PLAYER_GUIDE.md`.
- `Scripts/SmokeTest.ps1`: OK, 60 s. The packaged game's log says `[AQUARIA] Help: the player guide is <package>/Windows/PLAYER_GUIDE.txt`: it finds the guide through `FPaths::RootDir()`.
- `Scripts/Soak.ps1 -Minutes 15` (`Saved/Soak/m35-15min`): OK. 225 game days with four aquariums looked after; 20 fish to 50, none dead; committed memory 432 → 434 MB (434.5 and 434.1 MB in the second and last quarters); objects 35,844 → 35,799; save 70.0 → 70.1 KB; handles 666 → 664; 60 FPS.
- Not run: `DisplayCheck.ps1` and `AutoSaveCheck.ps1` (nothing they check changed; the first start's message gained a sentence), and a Shipping package.

### Known issues
- **Checked offscreen only.** Opening the guide in a text editor over the game, and the panel at the largest sizes on a screen, are `RELEASE_CHECKLIST.md` checks still to make.
- **No guided tutorial**, and the panels' terms are explained in the glossary, not by a tooltip on each word.
- **The guide is English only**, like the game.
- **Drying the media is not simulated**, though `FILTRATION_SYSTEM_SPEC.md` names it as a harm to the bacteria; the glossary no longer says it is.
- **Open items from before:** as in M34.

---

## 2026-12-07 — M34: Keeping the player's progress (Phase 7)

### Decisions
- **The game saves by itself, in the quick slot F5 and F9 use.** A player who quits without pressing F5 found a fresh aquarium at the next start: every save was by hand. Now the game goes on from the last save at start, saves every 5 minutes (real time) while anything changes, and saves when its world is torn down. One slot keeps one aquarium and its backup, and F5 and F9 keep working as before.
- **Saved on tear-down, not on `EndPlay`.** `UGameEngine::PreExit` and `LoadMap` call `BeginTearingDown` (which broadcasts `FWorldDelegates::OnWorldBeginTearDown`) before the actors' `EndPlay`, where the tanks give up their states. Saving there catches every way out: the window's X, Alt+F4, the console's `quit` and opening a map. A crash or a killed process loses up to the interval, 5 minutes.
- **Off where it would surprise:** in the editor's Play (a developer's runs never go on from, or save over, each other by themselves), under automated tests, in soak and capture runs, with `-AquariaNoAutoSave` (which the package checks pass), and in a second copy of the game (below). Tests turn it on in their own worlds, with a folder of their own.
- **Nothing is ever deleted to make room.**
  - Starting a new aquarium renames the slot's save and backup to `quick.set-aside[-N].json` and `quick.set-aside[-N].backup.json` (the first number free for both), then opens the map again with the URL option `AquariaNew=<name>`. The game never loads a set-aside save by itself.
  - A save that cannot be loaded at start is set aside the same way, and the new aquarium is saved by itself. Only if it cannot be set aside does saving by itself stay off until the player saves (`SaveNotLoaded`).
- **Two copies of the game must not share the slot.** A copy that saves by itself holds `autosave.lock` in the save folder open for writing, shared for reading only, until its process ends. A second copy cannot open it: it neither loads nor saves by itself, says so, and refuses a new aquarium. `FPlatformProcess::IsFirstInstance` was not used: its mutex is shared by every Unreal program on the machine.
- **The player sees it in Settings, not in a stream of messages.** A routine save is not announced. The start is ("Welcome back: your aquarium goes on from Day 3, 14:00, where it was saved"), and so are failures, as problems. Settings' first card, *Your aquarium*, says how the aquarium is kept, when it was last saved (game time and the player's clock), any failure and the save folder, with Save now and Start a new aquarium (confirmed first).

### Completed
- **Saves:** `FAquariaSaveStorage::SetAside` (rename, never delete; the main file put back if its backup cannot follow), and `DeleteSlot` handles the set-aside files. `UAquariaSaveSubsystem` has `SetAside` and the `OnSlotWritten` and `OnSlotLoaded` events.
- **`UAquariaAutoSaveSubsystem`** (a world subsystem, `Save/AquariaAutoSaveSubsystem.h`):
  - the policy (`AquariaAutoSave::WhyOff`, `ParseInterval`, `FindNewAquariumOption`, `TryLockSaveFolder`);
  - the start, polled four times a second until an aquarium runs (a packaged game first begins play in an empty world);
  - the interval and tear-down saves, with changes tracked from the simulation's, the room's and the saves' events;
  - `StartNewAquarium`, and the map not opening (`OnTravelFailure`);
  - `GetStatus`, `OnAutoSave` and `OnStatusChanged`;
  - the development console command `Aquaria.AutoSave status|save|new|quit [seconds]`.
- **UI:** `AquariaProgressView` (the Settings card and the messages), the card in `SAquariaHud`, and the HUD's messages and Start a new aquarium. The F5 hint is no longer shown when the game saves by itself.
- **Scripts:** `Scripts/AutoSaveCheck.ps1` (new: five runs of a Development package). `SmokeTest.ps1` and `DisplayCheck.ps1` pass `-AquariaNoAutoSave`.
- **Tests:** `Aquaria.Save.SetAside`, `Aquaria.Save.AutoSavePolicy` (with the folder's lock), `Aquaria.UI.Panels.ProgressView` and `Aquaria.World.AutoSave`, seven worlds in a row:
  1. a first start, saves on the timer, none while nothing changes, a save by hand, and the save on quitting holding the state as it was;
  2. going on from it, and a new aquarium setting both files aside;
  3. the world opened as that new aquarium;
  4. a damaged save, set aside;
  5. a save that reads but the room refuses, set aside with its backup, both kept;
  6. an old new-aquarium option with a save in the slot, and a map that does not open;
  7. a new aquarium over a save from another session.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` (*Automatic saving (M34)*), `RELEASE_CHECKLIST.md` (*Keeping the player's progress*, eight checks on a screen), `RISK_REGISTER.md` (lost progress), `UI_UX_SPECIFICATION.md` §2 and `CLAUDE.md` (`AutoSaveCheck.ps1`).

### Review
One review agent read the change (engine source included). It found these problems, all confirmed and fixed:
- **A save that reads but cannot be loaded would have been deleted.** The first version left an unloadable save in the slot and stopped saving until the player pressed F5. A save made by hand only keeps a file apart when the file cannot be read. One that reads, but is refused (by the room after a content change, say), became the backup instead, and the next save deleted it. Such a save is now set aside at start, under a name of its own. Round 5 of the world test makes one.
- **Starting a new aquarium could rotate out a backup.** Saving first, over a slot this session never wrote or loaded (the editor's Play, a save not loaded), pushed its backup out. Such a save is now set aside before anything is saved.
- **The new-aquarium option outlived its travel.** The world's last URL keeps it, so a later `open` of the map would have started new and then saved over the slot. It now counts only while the slot is empty.
- **Two copies of the game shared the slot.** Each saved over the other's aquarium. Fixed with the folder's lock.
- **Two texts were not true.** "It is saved by itself" was said where nothing is (the editor's Play). "Nothing changed" was said after a failed new aquarium, when the save before it had been made.
- **A map that did not open left saving off for the session.** The failure is now handled, and the map is opened by its full package name.
- **`AutoSaveCheck.ps1` held the package's saves only in memory** and could lose them if removing the run's files failed. They are now copied to `Saved/AutoSaveCheck/<time>` and put back from there, and the copy is kept unless every file is back.

### Verification
- `Scripts/Build.ps1` (editor): succeeded, no warnings.
- `Scripts/RunTests.ps1`, the full suite: 311 of 311 before the review's fixes and 311 of 311 after them (the 21 save, autosave and HUD tests were run first).
- `Scripts/Package.ps1 -Configuration Development -Clean`: OK, 1,000 MB.
- `Scripts/AutoSaveCheck.ps1` on that package: OK, all five runs.
  - A first start saved at 600 and 1200 game seconds on the timer and at 1500 on quitting.
  - The next start went on from 1500 and saved 1800 on quitting.
  - A new aquarium set both files aside and opened the map again by its full name.
  - The start after it began new.
  - A second copy found the folder held and neither loaded nor saved, while the first went on saving.
  - The first try failed on my own check: it expected `quick.json` unchanged while the first copy was, rightly, saving it.
  - I put a marker file in the package's save folder beforehand. It came back byte for byte, and the copy on disk was removed.
- `Scripts/SmokeTest.ps1`: OK, 60 s, and no save written (it passes `-AquariaNoAutoSave`).
- `Scripts/DisplayCheck.ps1`: OK.
- `Scripts/Soak.ps1 -Minutes 15` (`Saved/Soak/m34-15min`): OK. 225 game days with four aquariums: 20 fish became 50 with none dying, 3,818 feedings, and nothing refused. Committed memory 434.7 → 435.4 MB (medians of the second quarter and the last), objects 35,796 → 35,796, save 70.0 → 70.2 KB, handles 664 → 662, 60 FPS. The game does not save by itself in a soak, as designed.
- Not run: a Shipping package. Its saves go to `%LOCALAPPDATA%`, which is a `RELEASE_CHECKLIST.md` check.

### Known issues
- **Checked only offscreen.** Closing the window with X and Alt+F4 on a screen are `RELEASE_CHECKLIST.md` checks still to make. The console's `quit` goes through the same `PreExit`.
- **A crash or a killed process loses up to 5 minutes.**
- **The editor's Play does not save by itself.** Use F5 and F9 there.
- **A set-aside save is never loaded by the game.** To go back to one, rename it to `quick.json` while the game is closed. There is no list of aquariums to choose from.
- **Open items from before:** as in M33.

---

## 2026-12-07 — M33: Cycling a bought aquarium (Phase 7)

### Decisions
- **Cycled means the bacteria keep up, not a share of the media.** Bacteria grow to the waste they get (`SIMULATION_MODEL.md` §5). So the M32 rule, "established" at half the media's capacity grown, could not be reached by a Classic aquarium's canister on an empty tank's food: the M32 soak's Classic 100 never got there. `AquariaCycling::Assess` now judges a tank cycled when two things hold:
  - Each group of bacteria could convert 20 mg N a day (`CycledBacteriaMgNPerDay`). Half the media's capacity is enough when that is less, and so is, with fish in, what takes their waste at the nitrite Caution reading.
  - Ammonia and nitrite read Safe.

  20 mg N a day of each group takes the waste of about 6 g of fish at the Caution readings: a starting stock.
- **Judged, not stored.** It is a read-only judgement of the state the bacteria already have, so the simulation, the saves (version 16) and the settings file are unchanged. The HUD remembers only the stage it last noted, so it can say once that a tank has cycled.
- **The player is told how to cycle an empty tank: feed it about 60 mg of food a day.** A sweep of 30, 40, 60 and 80 mg a day, with a target of 0.4 or 0.5 of the media, chose this:
  - 60 mg a day cycles every format in 25–42 days at 25 °C;
  - 40 mg takes the sponge formats over two months;
  - 30 mg never gets them there.

  The figure is a placeholder (`CyclingFoodMgPerDay`).
- **Fish wait for the bacteria, then come a few at a time.** The Species panel has a Filter bacteria fact. Its purchases ask first, saying why, when the bacteria are not ready or would get more waste than they take now.
- **An empty tank cycling is left to cycle.** Its ammonia harms no one and feeds the bacteria. So the Water panel does not ask for a water change, which would take that food away, and low KH calls for buffer first. This applies only while a filter with media for bacteria runs: without one, the ammonia would never fall.
- **The objective "A cycled filter" is unchanged.** It still counts 80% of the media's bacteria, held for 24 h. The startup aquarium's filter starts established and meets it on the first day. Changing what it counts would change an objective that saves may already have completed. A bought aquarium's cycle does not count toward it. See *Known issues*.
- **The soak's keeper follows the same rule.** It feeds an empty tank 60 mg a day, spread over its feeding hours. It stocks a tank once the tank has cycled, with as many fish as the bacteria take now and no more than 0.8 of the stocking capacity.

### Completed
- **AquariaSim:**
  - `AquariaCycling` (`AquariaCycling.h`/`.cpp`): `Assess` and `FAquariaCycleStatus` (the stage, each group's bacteria, the capacity, the need, the fish's waste, the waste the bacteria take, whether a filter flows, progress and room), `GetFishWasteMgNPerDay` and `GetRoomForFish`.
  - Tuning: `CycledBacteriaMgNPerDay` (20), `CycledMaturity` (0.5) and `CyclingFoodMgPerDay` (60), all validated.
- **Tanks panel** (`AquariaRoomView::CyclingText`): what to do at each stage, for an empty tank and a stocked one, and a stopped filter named first.
- **HUD** (`NoteCycle`, `CycledNotice`, `NotedStage`): a notice when an aquarium has cycled, with the goal messages, in view or not. The bought-aquarium message says to feed it about 60 mg a day. The Messages setting's tip mentions the notice.
- **Filtration panel:** the status, the biological media's band and the maintenance advice follow the stage. An effects line says how far the tank has cycled, or what its bacteria convert against what its fish make. `AquariaFilterView::EstablishedMaturity` is gone.
- **Water panel:**
  - the ammonia and nitrite causes name a group still establishing (and how far) or grown but catching up;
  - an empty tank cycling is told to wait;
  - low KH while it cycles calls for buffer.
- **Species panel:** the Filter bacteria fact, plus the buys' confirmations and their reasons.
- **Equipment panel:** a feeder in an empty tank says its food grows the bacteria, and how much is enough.
- **Soak keeper:** feeding and stocking by the cycle.
- **Tests:**
  - new: `Aquaria.Sim.Cycling.Stages`, `.FishWasteAndRoom`, `.EmptyTankCycles`, `.StockingWithinWhatTheBacteriaTake` and `Aquaria.UI.Panels.EncyclopediaBacteria`;
  - extended: `Aquaria.UI.RoomView`, `Aquaria.UI.Panels.FilterView`, `Aquaria.UI.Panels.WaterView` and `Aquaria.World.Room.ViewingAndBuyingFromTheHud`;
  - updated for the new texts: seven more tests whose fixtures had no filter, no flow or no fish.
- **Docs:** `SIMULATION_MODEL.md` §7.17 (new), §9 and §10; `TECHNICAL_ARCHITECTURE.md` (`AquariaCycling`, the Species panel's buys, the Tanks panel and the keeper); `RISK_REGISTER.md` (the cycling risk, now mitigated).

### Measured
Empty aquariums fed 60 mg a day at 25 °C, in four portions, with no water changes (`Aquaria.Sim.Cycling.EmptyTankCycles`):

| Format | Cycled on day | Bacteria then (ammonia / nitrite converters, mg N a day) | KH then | Peak ammonia / nitrite (mg/L as NH3 / NO2) |
|---|---|---|---|---|
| Nano 45 | 37.5 | 23.0 / 20.0 | 1.26 dKH | 0.86 / 5.24 |
| Cube 60 | 42.2 | 24.4 / 21.5 | 1.56 dKH | 0.60 / 3.49 |
| Classic 100 | 24.8 | 32.1 / 23.8 (7% and 5% of its media) | 1.90 dKH | 0.15 / 0.70 |
| Classic 120 | 29.1 | 36.4 / 26.2 | 1.92 dKH | 0.13 / 0.59 |

- Unheated, at the room's 21 °C, the Classic 100 cycles on day 31.8. Unfed, a tank does not cycle in 30 days.
- Two weeks after cycling, fed the same, every format is still cycled. The Nano's KH is down to 0.93 dKH (pH 7.41).
- In a just-cycled Classic 100, 5 fish of 1 g (90% of what its bacteria take) keep ammonia and nitrite Safe (peaks 0.047 and 0.142 mg/L). Three times as many (18) spend 11.3 days at Caution or worse (peaks 0.206 and 0.727 mg/L) while the bacteria grow to 126 and 101 mg N a day.
- **Soaks**, 15 minutes (225 game days) with four aquariums each:
  - Before the review's fixes (`Saved/Soak/m33-15min`): OK. All three bought aquariums cycled and were stocked within 45 game days, against none of the Classic ones in M32: 20 fish became 35 by day 26, 40 by day 41 and 50 by day 45. 30 fish bought in 3 stockings, none died. Committed memory 434 → 434 MB, objects 35,793 → 35,793, save 70.0 → 70.2 KB, handles 664 → 662.
  - After them (`Saved/Soak/m33-15min-fixed`): OK, the same care and stocking (20 fish → 35 by day 26, 40 by day 41, 50 by day 45; 3,818 feedings, none died, nothing refused). Committed memory 435.2 → 436.9 MB (medians of the second quarter and the last), objects 35,793 → 35,793, save 70.0 → 70.1 KB, handles 664 → 662, 60 FPS, no state problem.

### Review
One review agent read the change. It found six problems and a minor one, all confirmed and fixed:
- **The "has cycled" notice was lost on the usual way to cycled.** The nitrite converters usually reach their need while nitrite still reads high, so a tank goes from the nitrite stage to catching up, then to cycled. The HUD noted catching up and said nothing at cycled. Three of the four formats measured cycle that way. Catching up on the way to cycled is now noted as cycling (`NotedStage`). The world test now cycles a tank through catching up.
- **A lightly stocked tank went back to "cycling".** Bacteria settle to the waste they get, so a few small fish keep fewer than 20 mg N a day. Such a tank turned "still cycling" with its water Safe, every species Unsuitable and every purchase confirmed. With fish in, the need is now at most what takes their waste at the nitrite Caution reading.
- **A stopped filter read as bacteria catching up.** The Tanks and Species panels now name a filter that is not running before anything else.
- **An empty tank was told to "wait until they grow" for a fish larger than its bacteria take.** Waiting would not grow them. It now says to start with smaller fish, or feed the tank more for a while.
- **The Water panel told an empty tank to wait whatever its filter's state,** even with no filter running. It now does only while a filter with media for bacteria runs.
- **The load test was weaker than its name.** It now loads a cycled tank while the HUD has it noted as cycling, and checks that a step later nothing is said.
- Minor: the notice could be shown, unnamed, for a tank the room does not run. It now gives way as the other messages do.

### Verification
- `Scripts/Build.ps1` (editor): succeeded, no warnings. The game target was built by `Scripts/Package.ps1`.
- `Scripts/RunTests.ps1`, the full suite: 307 of 307 before the review's fixes, and 307 of 307 after (54 affected tests run first). The first full run caught the editor's own `LogHttp` warning once.
- `Scripts/Package.ps1 -Configuration Development -Clean`: OK both times, 1,000 MB.
- `Scripts/SmokeTest.ps1` on each package: OK.
- `Scripts/Soak.ps1`: the two 15-minute runs above.
  - I built the editor while the first soak was running, against the project's rule. The build writes the editor's binaries, not the package, so it could not change the game under test, and that soak passed. The second soak ran with nothing else running.
- Not run:
  - `Scripts/DisplayCheck.ps1`: the display code is unchanged.
  - A Shipping package: the packaging is unchanged.

### Known issues
- **The targets are placeholders for playtests:** 20 mg N a day, half the media, and 60 mg of food a day.
- **The objective "A cycled filter" still counts 80% of the media's bacteria.** Most of a Classic canister stays empty on an ordinary load, so a player who completes the objective in a later aquarium could not. It opens and is met in the startup aquarium on the first day.
- **A Nano cycled on 60 mg a day without water changes is low on KH:** 0.93 dKH two weeks later. The Water panel advises buffer.
- **The waste the bacteria take is a simplified figure.** It leaves out plants' uptake, and counts fish at their full ration.
- **No hysteresis.** A tank at the edge of its need can go between cycling and cycled, and the HUD says "has cycled" again each time it comes back.
- **Some cycles go unannounced.** A tank first seen catching up (in a game loaded at that point) is noted as catching up, so the HUD does not announce it when it cycles; the Tanks panel shows it. Like the other reports, a notice that comes while a problem is on screen is dropped.
- **Open items from before:**
  - the repository path is 228 of 260 characters (`D:\Dev\Aquaria` is recommended);
  - a machine with a graphics card is needed to measure 60 FPS;
  - this machine's graphics driver is out of date;
  - Shipping is only smoke-tested;
  - there is no installer, version resource or icon;
  - the 75% framing holds only at 21:9;
  - prices, pay and art are placeholders;
  - bubbles render as dark dots;
  - the display has not been checked on a real screen, and the monitor cannot be chosen;
  - the pellet rounding has no fixed bound;
  - the M28 capture measured bare tanks;
  - the editor's `LogHttp` probe.

---

## 2026-12-07 — M32: Soak test, log review and a content fix (Phase 7)

### Decisions
- **A soak run inside the game, judged by the game and by a script.** A long run must play the game as it is played: aquariums bought, furnished, cycled, stocked and looked after, saved and loaded, the panels and views moved through. A script driving the window from outside cannot do that offscreen. So the game runs it itself, only when started with `-AquariaSoak=<folder>` and never in a Shipping build (as the M28 capture run). `Scripts/Soak.ps1` starts a packaged Development game, watches the process from outside and judges what the game cannot see: its exit, the log outside the run, handles, threads and crash reports.
- **Every warning fails the run, unless listed with its reason.** A game that runs as it should warns of nothing. The game's allowance list is empty. The script accepts only the two driver warnings this machine always logs at start (an out-of-date Intel driver), each with its reason. Errors never pass.
- **Growth is judged from the run's second quarter to its last**, by medians, so the start's loading and the first saves do not count as a leak:
  - committed memory: over 64 MB and 5% fails;
  - UObjects: over 1,000 and 5% fails;
  - the save file: over 64 KiB and 10% fails;
  - handles: over 1,000 and 25% fails; threads: over 20 and 25% fails;
  - the working set is only noted: Windows trims and refills it.
- **The aquariums are checked as the scenario tests check them.** Every sample, each aquarium must validate, gain no invalid-value corrections or sanitized nitrogen, and balance its nitrogen within 1e-6 of what passed through it.
- **A keeper, not a player.** `FAquariaSoakKeeper` follows a fixed routine at fixed hours: furnishing, feeding by the ration, fishless cycling, stocking once the filter is established (as the panels advise), and daily and weekly care. It buys through the economy, so it spends and earns as a player does. It is not judgement and does not balance anything.
  - First version: one portion a day for an empty tank, with weekly water changes. After 75 game days the bought tanks' bacteria had reached maturity 0.23, and none was stocked.
  - Now an empty tank gets the smallest portion at each of the four feeding hours, and none of its water is changed.
  - Without water changes, nitrification uses the soft water's KH up and the pH crashes (§7.3's old tank syndrome); the 60-minute soak's Classic 100 reached pH 5.1. The keeper now does what the water panel advises for a low KH: it adds a dose of buffer daily while the KH reads below the caution level (0.5 dKH).
- **The pellet warning became information.** A school with more food in its tank than it shows warned at every feeding; at the fastest speed with hand feeding that was hundreds of lines a minute. The skipped pellets are a display limit, not a fault. It now logs once a run, as `Log`, and counts the rest.
- **A content bug the soak found: no light fit the Nano 45 or the Cube 60.**
  - The bars are 90–110 cm long and must not be longer than the tank is wide (46 and 62 cm with glass).
  - Two short lights were added: the Compact LED (40 cm, 7 W, brightness 0.6, 30 coins) and the Compact planted LED (55 cm, 12 W, brightness 1.0, 70 coins).
  - A Nano 45 with a heater and a light now costs about 145 coins.
  - A content test checks that every format can take a heater and a light rated for its water that fit beside its starter filter.
- **The capture run's room setup is shared.** `AquariaRunSetup::FillRoom` and `ParseNumber` moved out of the capture subsystem, so both runs buy the same room.

### Completed
- `Diagnostics/AquariaSoak.h/.cpp`:
  - `FAquariaSoakOptions`;
  - `FAquariaLogTally`, an output device counting warnings and errors by category, verbosity and message (digits as `#`; at most 200 kinds);
  - `AquariaSoak::MeasureGrowth`, `StartOf`, `CheckTank`, `Evaluate` and the allowance list;
  - `FAquariaSoakKeeper`.
- `Diagnostics/AquariaSoakSubsystem.h/.cpp`: the run, its samples, saves and loads (into `<folder>/Saves`), the moves through panels, aquariums and views, `report.json`, and the OK or FAILED line.
- `Diagnostics/AquariaRunSetup.h/.cpp`, shared with the capture run.
- `Scripts/Soak.ps1`.
- `Data/equipment.json`: `light.led_compact` and `light.led_compact_planted`, imported (`DA_Light_LedCompact`, `DA_Light_LedCompactPlanted`).
- Fish schools: the skipped-pellets message once a run, as information.
- Tests:
  - new: `Aquaria.Diagnostics.SoakOptions`, `Aquaria.Diagnostics.SoakLogTally` (keys, kinds, 1,000 warnings from a parallel loop, the overflow) and `Aquaria.Diagnostics.SoakEvaluate` (a steady run, each failure and note), and `Aquaria.World.SoakKeeper` (a stocked tank's care over 15 days, and a bare tank furnished, its low KH buffered, cycled on food and stocked);
  - extended: `Aquaria.Diagnostics.NoCaptureUnlessAsked` (no soak either) and `Aquaria.Content.ImportedEquipmentMatchesJson` (five lights). `Aquaria.Content.ImportedTankFormatsMatchJson` now checks that every format can take a heater and a light.
- Docs:
  - `TECHNICAL_ARCHITECTURE.md`: *Soak run (M32)* and what ticks;
  - `SIMULATION_MODEL.md`: the light prices and the M23 balancing note;
  - `RISK_REGISTER.md`: rows for long play and for cycling a bought aquarium;
  - CLAUDE.md: the Soak line.

### Measured
The 60-minute soak (`Scripts/Soak.ps1 -Minutes 60`, packaged Development game, this machine: i7-8700, 64 GB, Intel UHD Graphics 630, D3D11, offscreen at 1280 × 720, four aquariums at 21,600×; `Saved/Soak/m32-60min`) passed:

| Measure | Start → end | Second quarter → last quarter (medians) |
|---|---|---|
| Game days | 0.0 → 899.9 (900 expected) | |
| Frame rate | 59.8 → 60.0 FPS (vsync) | |
| Committed memory | 427 → 439 MB | 436.5 → 438.3 MB |
| Working set | 553 → 569 MB | 566.8 → 568.7 MB |
| UObjects | 35,838 → 35,793 | 35,793 → 35,793 |
| Save file | 59.6 KB (day 30) → 65.3 KB (day 900) | 65,221 → 65,240 bytes |
| Handles, threads (from outside) | | 662 → 662, 37 → 37 |
| Private memory (from outside) | | 437 → 438 MB |

- 30 saves and loads: saving took 17–45 ms (mostly 26–28), loading 6–10 ms. The save grew by 5.6 KB with the 15 fish bought by day 90, then stayed within 0.2 KB.
- Nothing was logged in the counting window. Outside it, only the two accepted driver warnings.
- Care over 900 game days:
  - 6 heaters and lights installed; 15 fish bought in 2 stockings (the Cube 60 on day 67, the Nano 45 on day 82);
  - 14,400 feedings, 364 water changes, 85 media rinses, 10 chemical media replaced, 1,407 plant trims, 512 glass scrubs, 161 services;
  - no fish died, and nothing was refused, unaffordable or failed.
- **The Classic 100 was never stocked.** On day 900 its water was at pH 5.1 with the KH gone, ammonia at 4.7 mg N/L and nitrite at 2.6. Its bacteria stood at 0.25–0.37 (AOB) and 0.10–0.15 (NOB). See *Known issues*.
- After the keeper's buffer dosing, a 15-minute soak (225 game days, `Saved/Soak/m32-15min-buffer`) passed the same way: committed memory 433.7 → 434.5 MB (medians), objects flat, 8 saves and loads, 3 buffer doses, no fish died. On day 225 its Classic 100 held pH 7.3 and KH 0.68 dKH, with ammonia and nitrite at 0.01 mg N/L. Its bacteria kept up with all they were fed, at maturity 0.16/0.12, so the panel still says "cycling" and the keeper never stocks it.
- The four 5-minute soaks while building it (75 game days each) ran the same: 60 FPS, committed memory 426–435 MB, objects 35.8k, handles about 670, saves of 56–63 KB in about 20 ms.

### Review
One review agent read the change. Four findings, all confirmed and fixed:
- **The scripts could take another program for the game.** `Soak.ps1`, `SmokeTest.ps1` and `DisplayCheck.ps1` take the starter's child as the game, found by its parent's process id. Windows reuses ids, and a process whose parent exited keeps that id, so an unrelated program could be sampled and, at the end, stopped. Now only a child whose executable is in the package's binaries counts.
- **A run that did not do what was asked could pass.** A clock that never advanced, a room with fewer aquariums than asked, or a simulation found paused were at most notes. Now each fails the run. The clock must run at least a quarter of the game days the run's time asks for; a note says so below 95%.
- **A warning at the edge of the counting window could be judged by nobody.** The "counting" line was logged before the tally listened, and the "stopped" line after it stopped. The tally now listens first and stops last.
- **A reused `-Out` could show an earlier run's report.** It could not give a false pass, since the OK line comes from this run's log, but it could print another run's figures. The script now ignores a report older than the run.

### Verification
- `Scripts/Build.ps1` (editor): succeeded, no warnings. The game target was built by `Scripts/Package.ps1`.
- `Scripts/RunEditorScript.ps1 -Script Scripts/Editor/ImportContent.py`: OK, the two new light assets and the updated catalog.
- `Scripts/RunTests.ps1`: 302 of 302 passed, before and after the review's fixes. Two tests (`Aquaria.Fish.School.DeadFishSinkRollAndStayContained`, `Aquaria.Scenario.SliceTankTannins`) caught the editor's own `LogHttp` warning (below).
- `Scripts/Package.ps1 -Configuration Development -Clean`: OK, 999 MB, 1.7 min of UAT.
- `Scripts/SmokeTest.ps1` and `Scripts/DisplayCheck.ps1` on that package, with the new process filter: OK.
- `Scripts/Soak.ps1`: four 5-minute runs while building it (75 game days each, all OK; the third found the light bug, the fourth confirmed the fix), the 60-minute run above, and a 15-minute run after the buffer dosing.
- After the buffer dosing (soak code and its test only), `Aquaria.Diagnostics.*` and `Aquaria.World.SoakKeeper` were run again (7 of 7), not the whole suite: no other code changed.

### Known issues
- **A bought aquarium with a large filter cannot be cycled empty to "established".** This is a design gap the soak found, for the next milestone.
  - The Tanks panel says "add fish once it is established", meaning half the filter's bacteria grown (`AquariaFilterView::EstablishedMaturity`). It does not say how to cycle an empty tank.
  - Bacteria grow to the population their food supports (`SIMULATION_MODEL.md` §5: growth balances starvation at an ammonia availability near 0.08). The smallest portion four times a day is 40 mg of food, about 2.8 mg N.
  - That supports more than half of the Nano's and Cube's 40 mg N/day sponge, but only about a tenth of a Classic format's 440 mg N/day canister. Feeding more would be needed, and the game never says to.
  - The soak's Nano 45 and Cube 60 established in 67–82 game days. Its Classic 100 never did: with its KH buffered it settled at maturity 0.16, with ammonia and nitrite at 0.01 mg N/L, which a test kit would call cycled.
  - Cycling must become something the player is taught and can finish (FILTRATION_SYSTEM_SPEC: "a teachable progression rather than an arbitrary waiting gate"): how to feed an empty tank, and a test of "established" that a filter sized above its load can pass, such as ammonia and nitrite staying near zero.
- Two of the soak's notes are open items from before: this machine's graphics driver is out of date, and the soak runs offscreen on an Intel UHD 630.
- The soak's keeper is a fixed routine. It shows that the game runs and keeps its state for hundreds of days. It does not show that the balance is right.
- The M28 four-aquarium capture measured bare bought tanks (no fish, plants or light). With the soak's keeper the room is furnished and stocked, but the capture still fills the room bare.
- The pellet message is logged once per school run. After it, pellets a school cannot show are only counted, so the log no longer shows how often a tank held more food than it draws.
- In the editor, test runs sometimes log the editor's Home Screen checking for the internet (`SHomeScreen::CheckInternetConnection`, a request to a public site) and timing out (`LogHttp`). It is the engine's editor, not the game: the packaged game's soak and smoke-test logs have no `LogHttp` line.

---

## 2026-12-07 — M31: Window mode and resolution settings (Phase 7)

### Decisions
- **Three window modes, Borderless by default.**
  - Borderless fills the screen at its own resolution, and switching to another program is instant. The resolution scale (M28) already sets how many pixels it draws.
  - Fullscreen gives the screen to the game at a resolution the graphics card lists for it, up to the screen's own. The engine replaces any other (with the screen's own when the card lists none, as over Remote Desktop), so nothing else is offered.
  - Windowed shows a window of a common size that fits within 90% of the screen, leaving room for the title bar and the taskbar.
  - Nothing below 1280 × 720 is offered: the interface is laid out for at least that.
- **"Largest" is stored, not a size.** A resolution of (0, 0) means the largest choice: the screen's own in Fullscreen, the largest window in Windowed. Stepping up to the largest stores (0, 0), so the setting follows a new screen. A stored size the screen does not offer comes to the choice nearest it in area.
- **A change must be kept, or it goes back.** A mode or resolution the screen cannot show may leave it black, with no way to see the panel.
  - A change applies at once and asks to be kept. It goes back by itself after 15 s of real time, not game time, as the game may be paused or fast.
  - Until kept, the settings file and the engine's user settings hold the display kept before, so a game closed meanwhile starts with a display known to show. The engine saves its user settings as the game closes (`UGameEngine::PreExit`), so a change is only requested of the window (`UGameUserSettings::RequestResolutionChange`) and put in them when kept.
- **Applied when the window exists.** The engine opens the game's window from its own user settings (`GameUserSettings.ini`) after the game instance starts. The subsystem therefore applies the display at `UGameViewportClient::OnViewportCreated`, and saves it in the engine's settings when kept, so the next start opens the window that way at once.
  - When the command line sets the window (the smoke-test runs pass `-windowed -ResX -ResY`), nothing is applied or saved at start: the run's window must not become the player's.
  - The display applies where the graphics do: in a game, not the editor, the tests or a capture run.
- **Alt+Enter and F11 stay.** The engine switches the window mode itself and keeps it. The settings follow and keep it at once, since the player chose it. Exclusive Fullscreen goes to the screen's own resolution, as the engine's switch does, so a size chosen for a window is never tried in Fullscreen without asking; a window keeps its size.
- **The settings file is version 4** (`window_mode`, `resolution` as `"1920x1080"` or `"largest"`). An older file is read with them at their defaults and no note, as before.
- **Checked offscreen by a script, on screens by hand.**
  - A development-only console command, `Aquaria.Display`, changes, keeps, reverts and logs the display.
  - `Scripts/DisplayCheck.ps1` drives it in a packaged game.
  - Offscreen the engine has a null window, so what a monitor shows is left to `Docs/RELEASE_CHECKLIST.md`, started here and to be extended in the release milestone.

### Completed
- `FAquariaSettings`: `WindowMode` (`EAquariaWindowMode`) and `Resolution`. `EAquariaSetting::WindowMode` and `Resolution`. Sanitize, Step (through the screen's choices) and the file (version 4).
- `Settings/AquariaDisplay.h/.cpp`:
  - `FAquariaScreen`, `GetResolutionChoices`, `ResolveResolution`, `Resolve`;
  - `FAquariaDisplayConfirm`, the 15 s wait;
  - the file's text form;
  - `QueryScreen` (the monitor the engine's settings name, else the main one: Slate's display metrics and `RHIGetAvailableResolutionsForDisplay`), `IsWindowSetByCommandLine`, `Apply`, `KeepInEngine`, `GetEngineDisplay` (`GSystemResolution`).
- `UAquariaSettingsSubsystem`:
  - the display applied when the window opens, and on a change;
  - `KeepDisplay`, `RevertDisplay`, `CheckDisplayConfirm` (a core ticker while a change waits) and `OnDisplayReverted`;
  - the kept display written while one waits;
  - Alt+Enter and F11 followed;
  - test hooks (`FAquariaDisplayTestHooks`);
  - the `Aquaria.Display` console command (not in Shipping).
- Settings panel:
  - Window and Resolution open the Graphics section. In Borderless, Resolution shows "The screen's: W × H" and cannot be stepped.
  - A waiting change asks "Keep this display? Unless you keep it, it goes back to … in N s." in a card in the middle of the screen, with Keep and Go back, whether the panel is open or the interface hidden; keyboard navigation begins on Keep. It counts down.
  - A change gone back by itself is said, even with the interface hidden.
- `Scripts/DisplayCheck.ps1`; `Docs/RELEASE_CHECKLIST.md` (the display's checks on a screen).
- Tests:
  - new: `Aquaria.Settings.Display` (choices, resolving, stepping, the file's form, the wait) and `Aquaria.Settings.DisplaySubsystem` (try, keep, go back by itself, go back, the file while waiting);
  - extended: `Aquaria.Settings.Model` (version 4), `Aquaria.UI.SettingsView`, `Aquaria.UI.Hud.SettingsPanel` (the question with the panel closed and the interface hidden, Keep and Go back, the keyboard on Keep) and `Aquaria.World.Settings` (the HUD's answers and messages).
- Docs:
  - `TECHNICAL_ARCHITECTURE.md`: *Display settings (M31)*, data flow 15, the file's versions;
  - `UI_UX_SPECIFICATION.md` status, `SIMULATION_MODEL.md` status, a `RISK_REGISTER.md` row;
  - CLAUDE.md's DisplayCheck line.

### Measured
- Packaging Development took 1.8–2.5 min of UAT (the cook mostly cached); the package is 998 MB.
- Offscreen, the engine's null window has a 1280 × 720 screen whose monitor lists no resolutions, so Fullscreen offers only 1280 × 720 there. The largest window is 1152 × 648, and the viewport took each size asked for.
- When the window has just opened (`OnViewportCreated`), the viewport is not sized yet (0 × 0); it is by the first frame.

### Review
One review agent read the change (no build or runs); each finding was checked against the engine's sources before fixing.
- **Medium, fixed:** a change not kept reached `GameUserSettings.ini` when the game closed. The engine saves its user settings as it exits (`UGameEngine::PreExit`), and the next start opens the window from `FullscreenMode` and `ResolutionSize`, not the confirmed values, so a game closed while a change waited opened in the change and then switched back. A try now only requests the window (`UGameUserSettings::RequestResolutionChange`); Keep puts the display in the engine's user settings. DisplayCheck's new run 2 quits while a change waits and checks both files.
- **Medium, fixed:** Fullscreen offered the common resolutions when the card listed none (over Remote Desktop, or a laptop whose discrete GPU drives no screen). The engine silently replaces those with the screen's own, while the panel, the file and the engine's system resolution still showed the one asked for. The list also came from the adapter's first output, not the window's monitor. Now the monitor is the one the engine uses, with its list (`RHIGetAvailableResolutionsForDisplay`), and only its own resolution when it lists none. The log adds the viewport's size, which shows a replaced resolution.
- **Medium, fixed:** `Aquaria.Display`'s keep, revert and set ran inside `UE_LOG` arguments, which are not evaluated in a build without logging (Test) or with the category quiet.
- **Medium, fixed:** Alt+Enter into Fullscreen applied the stored resolution, which may have been chosen for a window, in exclusive mode and kept it without asking. Every Fullscreen try, even one gone back, also set the mode Alt+Enter switches to (`r.FullScreenMode`). The toggle into Fullscreen now goes to the screen's own resolution, and only a display applied at start or kept sets `r.FullScreenMode`.
- **Low-medium, fixed:** a start whose window the command line sets (`-windowed -ResX -ResY`) saved its plan, resolved on that run's screen, in the engine's user settings. A Shipping smoke test shares `%LOCALAPPDATA%`, so it would have changed the player's display. Nothing is applied or saved at such a start now.
- **Low-medium (UX), fixed:** Keep and Go back were only in the Settings panel. With the panel closed or the interface hidden, a change could not be kept. The question is now a card of its own.
- **Low-medium, fixed:** DisplayCheck waited fixed times. It now waits for each run's last line, and a token on the command line tells the run's log from the last run's.
- **Low, fixed:** in DisplayCheck,
  - the engine check could not fail (the engine's system resolution is set from the same request), so the viewport's size is now checked too;
  - a failed pattern returned an earlier match;
  - an empty settings file was deleted instead of restored.
- **Low, fixed:** the docs.
  - The claim about a game closed while a change waits is now true.
  - Capture runs never apply the display.
  - A window is offered the listed sizes too.
  - The screen is read only when the window opens.
- **Not changed:** the reviewer could not confirm that the null window's viewport takes the size asked for. DisplayCheck now shows it does: each status line has the viewport at the engine's size.

### Verification
- **Builds:** the editor target and the standalone game target build with no warnings, after the review's fixes.
- **Tests:** the full suite, 298 of 298, passes (`Scripts/RunTests.ps1`), before and after the review's fixes; the settings, view, HUD and world tests also ran on their own, 20 of 20, after them. The settings golden files of versions 1 to 3 still load, with no notes.
- **`Scripts/DisplayCheck.ps1`** on the Development package built after the review (offscreen), OK in four runs:
  - **Not kept:** the game started borderless at 1280 × 720, and a status line had the engine and the viewport at 1280 × 720. Windowed at the largest, 1152 × 648, was tried, and the engine and the viewport took it; the status said "waiting 15 s to be kept". 15 s later the log said "not kept within 15 s", and the game went back to borderless at 1280 × 720, the viewport too.
  - **Closed while waiting:** windowed was tried and the game quit at once ("Closing by request"). Afterwards `settings.json` held `"window_mode": "borderless"`, and `GameUserSettings.ini` held `FullscreenMode=1` and `LastConfirmedFullscreenMode=1`, the borderless kept, as the engine saved it on closing. Before the fix the engine would have saved the windowed try.
  - **Kept:** fullscreen was tried and kept. `settings.json` held `"window_mode": "fullscreen"` and `"resolution": "largest"`. `GameUserSettings.ini` held `FullscreenMode=0` and `LastConfirmedFullscreenMode=0` at 1280 × 720.
  - **Next start, then the engine's `FULLSCREEN` toggle twice:** the game applied fullscreen 1280 × 720 at start. The first toggle went to a window, followed as Windowed 1152 × 648; the second went back to Fullscreen 1280 × 720 (exclusive, as kept). Each was kept, with the engine and the viewport agreeing, and both files ended at fullscreen, largest.
  - The package's two files were put back afterwards.
- **`Scripts/SmokeTest.ps1`** (30 s, `-windowed -ResX=1280 -ResY=720`): OK, with no crash report. The log says "at start, the command line sets the window (the engine has Windowed, 1280 × 720 …); Borderless, 1280 × 720 applies when the display settings change", and no `GameUserSettings.ini` was written.
- **Runs that failed first:**
  - The first DisplayCheck, before the review, expected the offscreen screen to be larger and asked for a 1280 × 720 window, which did not fit there. It now starts from the defaults and uses the largest sizes, so it holds on any screen.
  - The first run after the review failed only on the start lines: the viewport is not sized when the window has just opened, and a (0, 0) size was printed as "largest". It is now printed as 0x0, and a status line on the first frame checks the viewport at start.
- **The settings golden file of version 4:**
  - **First attempt.** The file written from 53c575b, the M31 commit, held `"resolution": "largest"`, the default. That would have hidden a resolution lost by a later migration. The writer steps each setting once on the default screen, and since the review's fix that screen listed no resolutions, so Fullscreen there had only one.
  - **Fix.** The default screen, used only by tests and by code without a screen, now lists the common resolutions, as a card does. A screen read from the computer is unchanged: it lists what its card lists, so the packaged game DisplayCheck ran is unaffected.
  - **Checks after the fix.** The editor and game targets build; the full suite passes, 298 of 298. The file was written again from the fix's commit, 326b26c: Fullscreen at 1680 × 1050, every other setting one step from its default. `Aquaria.Settings.GoldenFiles` reads versions 1 to 4 without a note, every value kept.

### Known issues
- **Not seen on a screen.** Offscreen the window is a null one. Whether each mode shows as it should on a monitor — the black-screen fallback, Alt+Tab from Fullscreen, the window's place — is unchecked: `Docs/RELEASE_CHECKLIST.md` lists the checks.
- **The monitor cannot be chosen.** The choices are those of the monitor the engine's settings name, else the main one, and the engine places the window where it remembers. A desktop resolution changed while the game runs is seen at the next start.
- **Offscreen the monitor lists no resolutions,** so DisplayCheck's Fullscreen is always the screen's own. Stepping through a card's Fullscreen list is checked only by the tests (with a screen given) and on a real screen.
- **No refresh rate or HDR choice.** Fullscreen uses the card's default refresh rate for the resolution.
- **The Alt+Enter switch can resize twice.** The engine picks a size of its own (for a window, or the monitor's largest mode for Fullscreen), then the settings apply theirs when it differs.

---

## 2026-12-07 — M30: Save compatibility: golden files (Phase 7)

### Decisions
- **Old saves are tested with real old files.** The migration tests before M30 made each older version by taking fields away from today's save. That checks the migrations against what we believe each version wrote, not against what it did write. A golden file is the real thing: written by the last build of its version, through that build's own codec and storage.
- **Each file comes from that commit's own code.** `Scripts/MakeGoldenFiles.ps1` builds the old commit in a git worktree and appends a small writer test to that commit's test file.
  - The save writer uses `AquariaSaveTests::MakeSave`, the codec and the storage, all present since M4. The settings writer uses `Step`, `EAquariaSetting::Count` and `ToJson`, present since M24. One writer per kind therefore compiles at every version.
  - The writer never enters that commit's history, and the worktree is removed afterwards.
  - Writing the save through the storage gives the bytes the game writes. The settings are written as the settings subsystem writes them: UTF-8 without a BOM.
- **The test data is the tests' own save, not a played game.** `MakeSave` is a lived-in state (two tanks after two days, fed, a water change, a rinsed medium), and it grew with each version, so each file holds every field its version had. A save from a played map would also need content and a running world at each old commit. Its extra worth for the format is small: the same codec writes both.
- **"Nothing lost" is checked generically.** Every field of the old file must be in the upgraded save with the same value (`AquariaTest::FindLostJson`), and only paths a migration changes on purpose may differ. There are none today: no migration so far drops or alters anything, so only the version number is excepted.
- **Golden files never change.** The script refuses to replace a file that differs. `.gitattributes` marks the fixtures `-text`, so git keeps their CRLF line ends byte for byte.
- **The current version's file is optional for the tests.** It can only be written once a commit has the new version, so the tests require every *older* version's file and read the current one when it is there. The procedure is in CLAUDE.md: commit a version change, run the script with `-Commit HEAD`, commit the file.

### Completed
- `Scripts/MakeGoldenFiles.ps1`: `-Commit`, `-What Save|Settings` (both by default), `-WorkDir` (`%TEMP%\aquaria-golden`), `-Keep`, `-EngineDir`.
  - It reads the commit's versions from its headers and refuses a commit without the kind asked.
  - It creates or reuses a worktree, appends the writers and builds with the commit's own `Build.ps1`. It writes with the commit's own `RunTests.ps1 -Filter Aquaria.GoldenWriter`, the output folder named by `AQUARIA_GOLDEN_OUT`.
  - It copies the new files in, or checks that existing ones are unchanged byte for byte. It removes the worktree and its output folder.
- `Scripts/Golden/GoldenSaveWriter.inc`, `GoldenSettingsWriter.inc`: the writers.
- Fixtures:
  - `Source/Aquaria/Private/Tests/Fixtures/Saves/save_v01.json` to `save_v16.json`, 8 to 25 KB each;
  - `Fixtures/Settings/settings_v01.json` to `settings_v03.json`.
- `AquariaTestHelpers.h`: `FindGoldenFiles`, `WildcardJsonIndices`, `FindLostJson`.
- `Aquaria.Save.GoldenFiles`:
  - checks the comparison itself on samples;
  - requires a file for every older version;
  - reads each file as the game does (storage, then codec) and checks it says its version;
  - loads it and checks every migration since is applied and reported;
  - checks nothing it held is lost or changed;
  - checks the upgraded save saves and loads again unchanged.
- `Aquaria.Settings.GoldenFiles`: requires a file for every older version, reads each without a note, checks its values are not the defaults and that every value is kept.
- Docs: `TECHNICAL_ARCHITECTURE.md` *Save and load*, *Golden files (M30)*, with the commits; CLAUDE.md's command and version-change rule; the status line in `SIMULATION_MODEL.md`.

### Measured
- Writing a commit's files took 113–174 s the first time: a worktree, a build of the game's modules from nothing (the engine's are prebuilt) and an editor run. All 18 commits took 41 minutes.
- Rewriting version 1 from M4 a second time gave the same bytes.
- Every older save (versions 1–15) and the current one loads with every value it held unchanged. Every older settings file reads without a note and keeps every value.

### Review
One review agent read the change (it ran nothing). It found two Medium, one Low-Medium and three Low issues; all were checked and are fixed. It confirmed the load path, the version table (against `git show` of each commit), that the tests cannot pass vacuously, and that `-text` is needed (the fixtures are CRLF, and `core.autocrlf` is on).
- **Medium: one kind's mismatch blocked the other.** Both kinds are written by default, the save first. A differing `save_v16` threw before the settings were written, though any change to the simulation or the test data since M29 makes HEAD write a different `save_v16`. So the next settings version could not get its file by following CLAUDE.md. Now:
  - an existing file that comes out different is kept and reported;
  - the missing files are written all the same;
  - only a writer that wrote nothing fails the run;
  - CLAUDE.md says to pass `-What` for the kind that changed, and the advice to also run the old version's last commit is gone.
- **Medium: the cleanup could remove a worktree it had not checked.** When the folder existed but was not the commit's worktree, the script threw, and its `finally` still force-removed the folder as a worktree, edits and all. It now removes only a worktree it made, or reused after checking it.
- **Low-Medium: a reused worktree kept a stale writer.** The append was skipped when the marker was found, so an edited writer would not reach a kept worktree. The script now restores the commit's test files (`git checkout --`) and appends today's writers on every run.
- **Low: a relative `-WorkDir`** meant different folders to git, PowerShell and .NET. It is made absolute first.
- **Low: golden file names.** `IsNumeric` accepted a sign, and a second file of a version (`save_v3` beside `save_v03`) was dropped without a word. Versions are now digits only, and a name that gives no version or repeats one fails the test, naming the files.
- **Low: wording.**
  - The save writer named the script's old name.
  - "the last build of its version" is not true of version 16's file. The docs now say every *older* version's file is from its last commit.
  - "today's game loads it" overstated what the test does: it reads and upgrades the save as the save subsystem does. The room's check and applying the save to running tanks need the content the save names, so the world tests cover those with made-up saves. The docs say so.

### Verification
- **Builds:** the editor target and the standalone game target build with no warnings.
- **Tests:** the full suite passed, 296 of 296 (294 and the two golden files tests), before and after the review's fixes.
- **The tests can fail:**
  - The comparison's own checks show it reports a changed string, a shorter list, a changed flag, a changed type, a missing field and a number that differs in its last digit. It lets through only the paths it is told to and fields that are new.
  - A golden save with a field renamed failed `Aquaria.Save.GoldenFiles` ("today's game loads it"). The file was then restored from a copy, and its hash checked.
- **The script:**
  - The 18 first runs each exited 0 and left no worktree (`git worktree list` shows only the repository).
  - After the review's fixes, four more runs checked:
    - a relative `-WorkDir` from another folder, with `-Keep` (the worktree kept), then reused: the test file restored and the writer appended again. The settings file was unchanged, and the worktree and output folder were removed;
    - a plain folder in the worktree's place: refused, and the folder and its file left as they were;
    - version 16 from M23 (945c2bd): its save comes out byte for byte the same as M29's, as the test data has not changed since.
  - The branch that keeps a golden file another commit writes differently has not met a real difference yet.
- **The names:** a stray `save_v1a.json` and a second `save_v3.json` failed `Aquaria.Save.GoldenFiles`, which named both; the two copies were then deleted.

### Known issues
- **One state per version.** Each golden save is the tests' lived-in state, not a played game's. It holds every field, but not every combination a player can reach: an empty tank, a broken pump mid-repair, bought aquariums. The world tests cover loading some of those from made-up files.
- **Version 16's file comes from M29 (81f1a53),** not from the last commit of version 16, which is still to come. That makes no difference to its format. It is the file the next version's migration will be tested against.
- **The script needs the old commits to build** with today's engine and compiler. They all did today. An engine upgrade that breaks old code would stop new golden files from old commits, but not the ones already kept.

---

## 2026-12-07 — M29: Packaging and Windows build verification (Phase 7)

### Decisions
- **Packaging is one script, checked by what it produces.** `Scripts/Package.ps1` runs UAT's BuildCookRun (build, cook, stage, pak, archive) for Win64 in Development or Shipping. It trusts the result only when UAT exits 0, the game's executable exists and the package holds the content the game loads by path. A package that looks complete can still lack content nobody refers to.
- **The content check reads the staged manifest.** UE 5.8 cooks into its Zen store (`Saved/Cooked/Windows/ue.projectstore`), not into loose `.uasset` files, so the first version of the check, which looked for cooked files, failed on a good package. `Manifest_UFSFiles_Win64.txt`, written by staging, lists what went into the package; the effect materials (loaded by path, cooked only by `DirectoriesToAlwaysCook`) must be in it.
- **A package is built into an empty folder.** UAT archives over what a folder holds without removing anything, so a package built over an older one would keep the older one's leftovers. The script refuses a package folder that is not empty. `-Clean` deletes it first, and only when it holds an AQUARIA package; a Development package's saves go with it, which is why this is not the default.
- **A Shipping package leaves out its debug symbols.** They are 224 MB that players do not need. Shipping is staged with `-nodebuginfo`, and the script keeps the symbols of the executable it built in `<Out>/Symbols`, beside the package, for reading crash reports from that build.
- **A Shipping package is checked by a smoke test, not a capture.** Shipping has no log, console or command-line capture. So `Scripts/SmokeTest.ps1` starts it offscreen and checks a minute later that the game itself is still running: the starter `Aquaria.exe` runs `Aquaria/Binaries/Win64/Aquaria-Win64-Shipping.exe` as its child and waits for it. Then it stops the game and looks for a crash report. It stops only what it started and deletes nothing, in `%LOCALAPPDATA%` or anywhere else.
- **Saves and settings live in two places, by design.** The engine counts a Shipping desktop game as installed (`FApp::IsInstalled()`), so it writes to `%LOCALAPPDATA%\Aquaria\Saved`; a Development package writes beside itself. This is the engine's rule, kept and documented rather than overridden: players get the usual per-user location, and test packages stay self-contained.
- **The capture measures packaged games and a running simulation.** `Capture.ps1 -Exe` runs a packaged Development game instead of the editor binary, to measure without the editor's overhead. `-SimSpeed` (`-AquariaCaptureSpeed`, 0–21,600 game seconds a second, 0 by default) runs the simulation while each level is measured and keeps it paused otherwise. The GPU figures of such a run do not compare with a paused one, because the scene changes while it is measured. The report records the speed, the game time run and the fish alive.
- **The cook's open-order logs are ignored.** Each cook rewrites `Build/Windows/FileOpenOrder/`; `.gitignore` leaves out that folder only, as the rest of `Build/` (icons, platform files) is source.

### Completed
- `Scripts/Package.ps1`: `-Configuration Development|Shipping`, `-Out` (default `Saved/Packaged/<Configuration>`), `-Clean`, `-EngineDir`.
  - UAT's output is written to `Saved/Logs/Package-<Configuration>.log` as UTF-8, its stderr lines included as text.
  - The console shows UAT's outcome lines, its time and the package's size, without what a Development game later writes into its own `Saved`.
  - It exits 1 with the reasons when a check fails: UAT's exit code, the game, the effect materials in the manifest, and no `.pdb` in a Shipping package.
- `Scripts/SmokeTest.ps1`: `-Exe` (a package's starter), `-Seconds` (60).
  - It refuses to start while a game from the same package runs.
  - It finds the game as the starter's child, reports its memory and CPU time, and fails if the game was not running or a crash report appeared.
  - It stops the game and the starter in a `finally` block, Ctrl+C included, and lists the files the run wrote into the game's Saved folder.
- `Scripts/Capture.ps1`:
  - `-Exe`: a packaged Development game, with no project or `-game` arguments. It refuses a Shipping one, waits for the game (a GUI program) to exit, and prints its exit code.
  - `-SimSpeed`, and the speed in its summary.
- `UAquariaCaptureSubsystem`:
  - It parses `-AquariaCaptureSpeed`, clamped to 0–21,600.
  - Every number option that is not a plain finite number keeps its default and adds a note to the report, as a bad list already did.
  - With a speed, the simulation runs only while each level is measured. Each level in `report.json` gains `simulated_game_seconds` and `fish_alive`, and the report gains `simulation_speed`.
- Tests: `Aquaria.Diagnostics.CaptureOptions` covers:
  - the speed's default (paused), a value in range, the clamp at 21,600 and that a negative speed pauses;
  - speeds that are not plain numbers (`nan`, `fast`, `1e9`), each keeping the default with a note;
  - words given for the number of aquariums, the seconds and the timeout;
  - a fractional number of aquariums, which is truncated.
- Docs: `TECHNICAL_ARCHITECTURE.md` §11 *Packaging* (new) and the save location; CLAUDE.md's package, smoke-test and capture commands; the status line in `SIMULATION_MODEL.md`.

### Measured (this machine: i7-8700, 64 GB, Intel UHD Graphics 630 on driver 26.20.100.7642; over remote desktop)
- **Packaging** (the cook reported 0 errors and 0 warnings every time):

  | Package | UAT time | Size |
  |---|---|---|
  | Development | 3.7 min the first time; 1.2 min clean after the fixes | 997 MB |
  | Shipping, with its symbols (before the fixes) | 2.9 min | 645 MB |
  | Shipping, without them (after) | 1.9 min | 416 MB, plus 224 MB of symbols beside it |

- **The packaged Development game** (`Capture.ps1 -Exe`, 1920 × 1080, one aquarium, Auto: FXAA on this chip, the simulation paused):

  | Level | FPS | p95 frame (ms) | Game thread (ms) | Render thread (ms) | GPU (ms) |
  |---|---|---|---|---|---|
  | Low | 86.0 | 18.2 | 1.58 | 9.9 | 11.6 |
  | Medium | 30.4 | 54.3 | 1.82 | 13.3 | 32.8 |
  | High | 18.9 | 86.6 | 2.02 | 17.8 | 52.7 |
  | Epic | 14.5 | 124.5 | 2.19 | 18.2 | 68.4 |

  The GPU still limits every level, at the same rates as the editor binary in M28 (FXAA Low 87.4, Epic 14.7 there). The game thread is lower than the editor binary's 1.8–5.3 ms.
- **The simulation's cost** (the packaged Development game, four aquariums, 20 fish, Low, FXAA, 30 s measured, after the review's fixes):

  | Simulation | FPS | Game thread mean (p95), ms | Game time run | Fish alive at the end |
  |---|---|---|---|---|
  | Paused | 86.2 | 1.63 (2.06) | 0 | 20 |
  | 21,600 game s/s | 98.1 | 2.22 (2.72) | 180 h (7.5 days) | 0 |

  - The simulation costs about 0.6 ms a frame at the game's fastest speed with four aquariums. It kept the full speed: 648,060 game seconds in 30 s.
  - The frame rate is higher while it runs because the picture changes: night falls, and the lights go off.
  - Nobody fed the fish, so all 20 died within the 7.5 days. The packaged game logged no warning or error from its own code through the deaths and the water going bad, only the two warnings about the old driver.
- **Before the fixes**, the same at the fastest speed:
  - the editor binary for 30 s: 97.8 FPS, game thread 2.48 ms (2.0 paused);
  - the packaged game for 60 s: 101.8 FPS, 1.98 ms.
  - The editor run reached day 9: all 20 fish dead, the water at Danger, 5 of 9 goals met, reputation 53. It logged no warning or error from the game's code.

### Review
One review agent read the change (it ran no build or game). It found three Medium and five Low issues; all were checked against the code and are fixed.
- **Medium: UAT's stderr could abort packaging halfway.** With `$ErrorActionPreference = 'Stop'`, Windows PowerShell turns the first stderr line of `2>&1` into a terminating error. The agent confirmed this with a stub. Package.ps1 now runs UAT under `Continue`, takes every line as text and writes the log as UTF-8 itself, which also replaces the UTF-16 re-encoding.
- **Medium: the smoke test could leave a game running, or stop the wrong one.** It matched any process under the package's binaries folder: a game already running counted as this run's, and was stopped. A wrong `-Exe` or a path through a junction matched nothing and left the started game running offscreen, and so did Ctrl+C. Now:
  - it refuses a `-Exe` that is not a package's starter;
  - it refuses to start while a game from the package runs;
  - it finds the game as the starter's child process;
  - it stops what it started in a `finally` block.
- **Medium: `Capture.ps1 -Exe` accepted a Shipping game,** which has no capture run, so the script would have waited for ever. It now refuses one.
- **Low: the simulation ran while shaders compiled.** With a speed asked, it started at the room's setup and ran through settling: on a first run, up to 40 minutes at 6 game hours a second. Now it runs only while each level is measured, and the report gives each level's game seconds run and fish alive.
- **Low: a number option that is not a number was taken as 0** (`-AquariaCaptureSpeed=fast` paused the simulation without a word). Every number option now keeps its default and adds a note, as a bad list already did. There are tests for this.
- **Low: the package's size could include old files.** UAT archives over a folder without cleaning, and a Development game writes into its own `Saved`. Package.ps1 now refuses a non-empty package folder unless `-Clean`, which deletes only an AQUARIA package. The size leaves out the game's own `Saved`. A clean package measured the same 997 MB.
- **Low: a trailing backslash in `-Out`** would have escaped the closing quote on UAT's command line. It is trimmed.
- **Low: the docs** described the simulation's cost as the whole game thread's, and the capture script's description still said the simulation was always paused. Both are corrected; the missing M29 log entry is this one.
- **Not raised by the review:** the Shipping package carried its 224 MB `.pdb`. Shipping is now staged with `-nodebuginfo`, and the symbols are copied to `<Out>/Symbols`.

### Verification
- **Builds:** the editor target and the standalone game target build with no warnings, after the review's fixes.
- **Tests:** the full suite passed, 294 of 294, before and after the review's fixes (the new cases are in an existing test). The diagnostics tests passed 3 of 3 after each change.
- **Packages:** after the fixes, `Package.ps1 -Clean` rebuilt both packages, and each printed OK: UAT exit 0, the game present, both effect materials in the staged manifest. The Shipping package also held no `.pdb`, and its symbols were in `Symbols`. The log is plain UTF-8.
- **The refusals:**
  - Without `-Clean`, `Package.ps1` refused the existing package folder.
  - `SmokeTest.ps1` refused the inner game binary as `-Exe`, and refused to start while a game from the package was running (that game was then stopped, and no game process was left).
  - `Capture.ps1 -Exe` refused the Shipping game.
- **The packaged Development game** ran three captures (`Capture.ps1 -Exe`): one aquarium at every level, and four aquariums paused and at speed. Each printed "Capture OK", its report succeeded, and it exited 0. Its log has only the two warnings about this machine's old graphics driver.
- **The Shipping game** ran its smoke test twice, before and after the fixes. Each time it was running after 60 s (416–444 MB, 55–61 s of CPU) and was stopped, as offscreen it has no window to close, and there was no crash report. It wrote only CrashReportClient's settings into `%LOCALAPPDATA%\Aquaria\Saved`; its `Logs` folder is empty, as Shipping writes no log.
- **Content:** unchanged; the 56 content files hash the same as at M28's end.

### Known issues
- **The smoke test stops the game rather than closing it.** Rendering offscreen it has no window, so the game's own quit and its settings save are not exercised.
- **The Shipping game is only smoke-tested.** It starts and keeps running offscreen. Nobody has played it, looked at it in a window or checked a save made in it.
- **The CPU figures come from a remote desktop session**, and the GPU figures from an integrated chip on a driver the engine reports out of date. A machine with a graphics card is still needed to check 60 FPS at High with TSR.
- **The packages are not signed or versioned:** no installer, no version resource, the engine's default icon.
- **The packages carry engine plugins the game does not use**, such as the ONNX runtime and DirectML (34 MB). Trimming the enabled plugins is left for later.
- **Long paths:** the repository's folder is 86 characters long, and its longest file path is 228 of Windows' 260 characters (in the Development package's own `Saved` folder). A deeper output folder could cross the limit. A short path such as `D:\Dev\Aquaria` is safer.

---

## 2026-12-06 — M28: Profiling and graphics settings (Phase 6)

### Decisions
- **Measure first, by a repeatable run, and change only what the numbers show.** `Scripts/Capture.ps1` runs the game rendering offscreen at 1920 × 1080 (the editor binary with `-game`, on uncooked content). For each quality level, it waits until no shader compiles and nothing streams, measures for 10 s, takes a screenshot and logs the GPU's passes (ProfileGPU). It then writes `report.json`. Every figure here was measured on this machine: an i7-8700 (6 cores, 12 threads) with 64 GB, an Intel UHD Graphics 630 (driver 26.20.100.7642) on D3D11 SM5, Windows 11, in a remote desktop session. No machine with a graphics card was available, so the 60 FPS target on one is still unmeasured.
- **The GPU limits every frame, at every level and with every method.** The game thread took 1.8–5.3 ms and the render thread's critical path 10–21 ms. Nothing in the simulation, the fish or the game thread needs optimizing for this chip. The CPU figures include the editor binary's overhead, so a packaged game's will be lower (Phase 7).
- **TSR is out of reach on an integrated chip.** Its RejectShading pass alone took 44 ms at Low (960 × 540 upscaled to 1080p) and 224 ms at High, several times the rest of the frame.
- **Auto chooses by the graphics chip.** On an integrated chip it picks Low and FXAA, the only combination that held 60 FPS here: 87 FPS with a 95th percentile of 17.7 ms. TAA at Low gave 54 FPS (p95 28.7 ms), under the 60 FPS default limit, so it would stutter with vertical sync on. Low has no ambient occlusion, screen-space reflections or dynamic shadows, the effects that rely on TAA to settle. FXAA's edges are a little softer, judged from the two screenshots side by side. On any other chip, Auto picks High and TSR, the engine's default; this is not measured.
- **More aquariums cost little while out of view.** With four aquariums (three bought, all out of view; the camera shows one at a time), the GPU time was within 1% of one aquarium's and the game thread took 0.1–0.3 ms more.
- **Graphics settings (settings file version 3):**
  - Quality: Auto, Low, Medium, High or Epic.
  - Edge smoothing: Auto, TSR, TAA, FXAA or Off.
  - Resolution scale: Auto, or 50–100%.
  - Frame rate limit: 60 by default.
  - Vertical sync: on by default.
  - The engine's own user settings take them too, so its re-apply when the window changes (Alt+Enter, F11) agrees. Each console variable's priority is in `TECHNICAL_ARCHITECTURE.md` §11.
  - They apply only in a game, never in the editor, the tests or a capture run, and only when the resulting settings change.
  - Display mode and resolution are left to Phase 7.
- **The look was set by eye on screen.** This was the first look at M27's effects.
  - M27's caustics decal blended toward a pale tint and showed nothing on the lit sand. It now adds light (emissive) and fades on steep faces.
  - The exposure is held to EV100 5–8, on the extended luminance range.
  - The tank's light is 30 cd per level, so the lit aquarium stands out of the dim room without washing out.
  - Motion blur is off by default.
  - The side glass and the water's surface use a lit material with Fresnel opacity: clear straight on, catching the light at the edges.
- **The measurement was fixed twice before it could be trusted.**
  - The window first rendered at 888 × 500, because the engine shrinks a window that does not fit the desktop. `-ForceRes` fixed this.
  - ProfileGPU's viewer window, opened by the first request, was drawn on every later frame and made the render thread's timer read 0. The viewer is now turned off. The render thread's figure is now its critical path (`GRenderThreadTimeCriticalPath`), because `GRenderThreadTime` excludes every wait.
- **Not in M28:**
  - Cutting the cost of High and Epic on this chip. At Epic: SSAO 13 ms, the two shadowed lights 16.6 ms, the translucency lighting volume 7 ms.
  - Measuring a packaged build.
  - Measuring on a graphics card.

### Completed
- **`Aquaria`:**
  - `AquariaFrameStats` (`Diagnostics/AquariaFrameStats.h`): mean, median, 95th and 99th percentiles (nearest rank), max, and `LimitName`.
  - `UAquariaCaptureSubsystem` and `FAquariaCaptureOptions` (`Diagnostics/AquariaCaptureSubsystem.h`). The capture runs only when the game starts with `-AquariaCapture`, and never in a shipping build.
  - Settings version 3: `EAquariaGraphicsQuality`, `EAquariaAntiAliasing`, the resolution scale, the frame rate limit and vertical sync, with their steps, sanitizing and JSON.
  - `AquariaGraphics` (`Settings/AquariaGraphics.h`): `Resolve`, `Apply`, `IsIntegratedGpu`. `UAquariaSettingsSubsystem::ApplyGraphics` and `AppliesGraphics`.
  - The Settings panel's Graphics section (Auto shows what it chose, and the editor note).
  - `AAquariaCameraPawn`: exposure range (`ExposureMinEV100`, `ExposureMaxEV100`).
  - `AAquariaTankActor`: the glass material, with a fallback; the tank light at 30 cd per level.
  - `UAquariaWaterEffectsComponent`: the caustics' `Brightness`.
- **Content, config and scripts:**
  - `Scripts/Editor/BuildEffects.py` builds `M_AquariaGlass` (new) and the emissive, slope-faded `M_AquariaCaustics`.
  - `Scripts/Capture.ps1` (new).
  - `Config/DefaultEngine.ini`: the extended luminance range; motion blur off.
- **Tests:**

  | What | Tests |
  |---|---|
  | Frame statistics: mean, median, percentiles by nearest rank, a hitch, samples left out, which part limited the frame (`Aquaria.Diagnostics.FrameStats`) | 1 |
  | A capture run's options: defaults, a quoted folder with spaces, an unquoted folder with `,` and `)`, clamping, bad quality lists, the anti-aliasing method (`Aquaria.Diagnostics.CaptureOptions`) | 1 |
  | No capture runs unless asked for (`Aquaria.Diagnostics.NoCaptureUnlessAsked`) | 1 |
  | The graphics plan: Auto by chip, the method numbers, unsanitized values kept in range, same settings give the same plan, nothing applied during tests (`Aquaria.Settings.Graphics`) | 1 |
  | Applying a plan as the player's settings; the engine applying its user settings again (as Alt+Enter and F11 do) keeps it; a capture's override leaves the engine's user settings alone (`Aquaria.Settings.GraphicsApply`) | 1 |

  Also changed:
  - `Aquaria.Settings.Model`: the graphics settings, their steps and sanitizing, version 3 JSON, older and later versions.
  - `Aquaria.UI.SettingsView`: the Graphics section, Auto's choice, the editor note.
  - `Aquaria.UI.Hud.SettingsPanel`: 12 +/- buttons, the vertical sync switch.
  - `Aquaria.World.Settings`: five sections and the editor note.
  - `Aquaria.World.LightAndAir`: the light at 30 cd.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` §11 *Graphics settings and profiling* (new), the settings file version, the water effects (emissive caustics, slope fade, glass), data flow (14) and what ticks. `CLAUDE.md`: `Capture.ps1`. `RISK_REGISTER.md`: the integrated graphics risk. Status notes in `ART_AND_ASSET_PIPELINE.md` §3, `UI_UX_SPECIFICATION.md` §9 and `SIMULATION_MODEL.md` §9.

### Measured (this machine, 1920 × 1080, one aquarium unless stated)
All runs used the editor binary with `-game`, rendering offscreen. The camera framed the starting aquarium, the simulation was paused and the fish swam. Each level was measured for 10 s after settling (3.0–3.2 s each). The game thread includes editor code. "Render" is the render thread's critical path.

**FXAA (Auto's choice on this chip since M28; the Auto run at Low alone gave 85.1 FPS, p95 18.4 ms)**

| Level (scale) | FPS | Frame ms: mean, median, p95 | Game ms | Render ms | GPU ms |
|---|---|---|---|---|---|
| Low (50%) | 87.4 | 11.4, 10.5, 17.7 | 1.9 | 10.2 | 11.4 |
| Medium (71%) | 30.6 | 32.7, 42.6, 47.1 | 2.3 | 13.7 | 32.6 |
| High (87%) | 19.1 | 52.3, 65.9, 82.6 | 2.5 | 18.6 | 52.4 |
| Epic (100%) | 14.7 | 68.0, 85.8, 123.0 | 2.6 | 18.2 | 67.5 |

**TAA (Auto before M28's change)**

| Level (scale) | FPS | Frame ms: mean, median, p95 | Game ms | Render ms | GPU ms |
|---|---|---|---|---|---|
| Low (50%) | 54.2 | 18.4, 15.5, 28.7 | 1.8 | 9.9 | 17.9 |
| Medium (71%) | 27.3 | 36.7, 46.0, 61.4 | 2.3 | 13.3 | 36.6 |
| High (87%) | 19.0 | 52.5, 66.3, 82.6 | 2.4 | 18.0 | 52.6 |
| Epic (100%) | 14.0 | 71.3, 88.1, 129.6 | 2.6 | 18.8 | 70.4 |

**TAA, four aquariums (three out of view)**

| Level (scale) | FPS | Frame ms: mean, median, p95 | Game ms | Render ms | GPU ms |
|---|---|---|---|---|---|
| Low (50%) | 53.8 | 18.6, 15.5, 29.1 | 2.0 | 9.9 | 18.0 |
| Medium (71%) | 27.2 | 36.7, 46.5, 54.6 | 2.3 | 13.2 | 36.7 |
| High (87%) | 18.9 | 52.8, 64.2, 84.2 | 2.6 | 18.4 | 52.8 |
| Epic (100%) | 14.0 | 71.6, 89.4, 128.7 | 2.9 | 19.1 | 71.2 |

**TSR**

| Level (scale) | FPS | Frame ms: mean, median, p95 | Game ms | Render ms | GPU ms |
|---|---|---|---|---|---|
| Low (50%) | 14.8 | 67.5, 66.0, 128.9 | 2.4 | 10.1 | 66.9 |
| Medium (71%) | 5.5 | 181.0, 185.4, 366.3 | 3.8 | 14.2 | 181.2 |
| High (87%) | 3.5 | 282.4, 282.8, 290.3 | 4.7 | 19.0 | 282.3 |
| Epic (100%) | 2.5 | 395.5, 399.9, 787.7 | 5.3 | 20.7 | 394.6 |

- **Where the GPU's time goes** (ProfileGPU, TAA):
  - Low, 18.2 ms: TAA upsampling 5.0, buffer uploads 2.8, the tank's light 2.2, bloom 1.9, reflections 1.1, tone mapping 1.1.
  - Epic, 71.5 ms:
    - Direct lighting 16.6. The room's sun is 6.4 of it, with 3.3 for its shadow; the tank's light is 10.2, with 5.5 for its shadow.
    - Screen-space ambient occlusion 13.1.
    - TAA 8.4.
    - The translucency lighting volume 7.3.
    - Reflections 5.0.
    - Buffer uploads 3.6.
    - Shadow depths 3.3.
    - The base pass 2.4.
  - TSR's RejectShading pass alone: 44 ms at Low, 146 at Medium, 224 at High.
- **Frame pacing:** from Medium up, the median frame is longer than the mean (TAA Medium: 46 ms against 36.7), so long frames alternate with shorter ones. Not looked into; the mean gives the frame rate.

### Review
An independent review read the M28 changes and the engine's user settings, scalability, console variable, timing and capture sources. It did not build or run anything. It found these sound:
- the version 3 settings file: reading, sanitizing, stepping and migration;
- `Resolve` and the scalability API;
- the console variable priorities and the start-up order;
- the capture's shipping guard and state machine;
- the timing globals and the statistics' maths;
- the look changes (cooking, the fallback, the exposure depending on the luminance range, the slope fade's angles matching the docs);
- `BuildEffects.py`'s unchanged path.

Its findings:
- **High, confirmed in the engine's code and fixed: Alt+Enter or F11 undid the player's quality and frame rate limit.**
  - The engine's fullscreen toggle calls `UGameUserSettings::ApplySettings`. That re-applied its own copy of the scalability levels, taken at start, and a frame rate limit of none.
  - Our scalability levels sat at the scalability priority, and `t.MaxFPS` takes the last priority it was set at, so both writes went through. Only the anti-aliasing method and vertical sync held.
  - The panel still showed the plan, and choosing it again changed nothing.
  - Fix: `Apply` now gives the engine's user settings the plan as well (levels, resolution scale, frame rate limit, vertical sync), so the engine applies the same thing again. Vertical sync is set at the engine's own game-setting priority, so its re-apply agrees without a warning.
  - `Aquaria.Settings.GraphicsApply` (new) applies a plan, runs the engine's re-apply (`ApplyNonResolutionSettings`) and checks the plan holds.
  - A game run confirmed the plan and its priorities at start, with no priority warnings. The toggle itself was not driven: an offscreen game has no window to toggle.
- **Low-medium, confirmed and fixed: the priority claim in the docs was overstated.** The scalability groups' console variables sit at the scalability priority, below the project's settings and a device profile. Nothing sets them there today. The header and `TECHNICAL_ARCHITECTURE.md` now state each priority.
- **Low, confirmed and fixed: capture logs carried misleading lines.**
  - The player's settings were applied in a capture too. This logged a "Graphics:" line that never took effect, plus two warnings about lower priority.
  - Now `AppliesGraphics` is false in a capture run (`UAquariaCaptureSubsystem::IsRequested`), and the capture applies its own plan over everything (`EAquariaGraphicsApply::Override`).
  - A capture log now has one start line, one "Graphics:" line per level and no priority warnings.
- **Low, confirmed and fixed: an unquoted capture folder was cut at `,` or `)`.** `FParse::Value` stops at those unless told not to. A test covers it.
- **Low, confirmed in the engine header and fixed: the glass's lighting was described wrongly.** Surface TranslucencyVolume lighting is diffuse only, plus the scene's reflections. It takes no highlights from the lights. The docs now say so; the material is unchanged.
- **Low, fixed: misleading player-facing wording.** The resolution scale is a share of the width and height, so 50% draws a quarter of the pixels. TAA is no longer called "cheap".
- **Low, fixed: the docs pointed at a measurements section and a log entry that did not exist yet.** Both now exist.
- **Low, fixed in part: a capture that never settles waits for the whole timeout.** The failure now names the stage, the level, and the shader jobs and streaming requests still pending. `Capture.ps1` still has no timeout of its own if the game hangs (known issue).
- **Minor, fixed: `rhi_thread_ms` read 0 when the RHI runs on the render thread.** It is now null in that case.

Earlier in M28, before the review, the capture double-logged its start (the engine's first, empty world also created the subsystem). The start is now logged when the map's world begins play.

### Verification
- **Builds:** the editor target and the standalone game target both build with no warnings, after the review's fixes.
- **Tests:** the full suite passed, 294 of 294 (293 before the review added `Aquaria.Settings.GraphicsApply`). The settings, diagnostics and HUD settings tests passed 9 of 9 after each fix. The test log has no warnings about lower priority.
- **Captures** (`Scripts/Capture.ps1`): each printed "Capture OK", its report said it succeeded, and it exited 0. They covered:
  - one aquarium with TAA (then Auto's choice) and the four views;
  - four aquariums with TAA;
  - TSR and FXAA;
  - Auto at Low after the switch to FXAA (FXAA, 85.1 FPS);
  - a check after the review's fixes: one start line, only the capture's own "Graphics:" line, no priority warnings, `rhi_thread_ms` written.
- **Screenshots looked at:**
  - Low and Epic from the front: the ripples show on the sand and stones, and the glass edges catch the light at Epic.
  - FXAA against TAA at Low.
  - The four-aquarium room ("1 of 4", the others out of view).
- **A game run, not a capture:** at start the log shows "Graphics: quality 0, anti-aliasing 1, resolution scale 50%, frame limit 60, vsync on". `t.MaxFPS` and `r.AntiAliasingMethod` sit at the game-override priority, `r.VSync` at game-setting and the scalability groups at scalability. There were no priority warnings.
- **Content:**
  - `ImportContent.py` ran twice with no file changed (56 assets, the new `M_AquariaGlass` included).
  - `BuildEffects.py -Render` ran twice. Both materials were left unchanged and compile: the caustics at 305 pixel shader instructions and 2 samplers, the glass at 1258 and 5. No file changed.
  - The first `-Render` run crashed in the driver's teardown after its log closed (0xC0000005). The runner reported it and did not count it, as designed; this was the first time that path ran.
  - These content runs came before the review's fixes, which changed no content and only a docstring in `BuildEffects.py`.

### Known issues
- **The 60 FPS target is unmeasured on a graphics card.** This machine has only an integrated chip, on which only Low reaches 60 FPS (Medium 31, Epic 15). Auto's High and TSR on a graphics card is the engine's default and is not measured here.
- **The chip's driver is out of date.** It is 26.20.100.7642; the engine suggests 32.0.101.8509. TSR's cost, especially, may differ on a newer driver.
- **The CPU figures are inflated.** They come from the editor binary in a remote desktop session; a packaged build is measured in Phase 7.
- **Not looked into:** buffer uploads (`FRDGBuilder::SubmitBufferUploads`, 2.6–5.2 ms a frame), and the uneven frame pacing above Low.
- **Bubbles show as small dark dots** rather than bright ones (not looked into).
- **The fullscreen toggle itself was not driven in a game.** The engine's re-apply that it calls is tested.
- **`Capture.ps1` has no timeout of its own.** A game that hangs without ticking is not stopped; the game's own timeout covers a run that ticks.
- **Display mode and resolution settings** are left to Phase 7.

---

## 2026-12-06 — M27: Water effects (Phase 6)

### Decisions
- **The water shows what the simulation holds, and changes nothing in it.** Simplified for the game: the effects are chosen to be seen and read, quietly, not measured. None is a meter: the panels still give the numbers.
  - **Specks of suspended matter** follow the particle clarity: 0.1 a litre in clear water, up to 2.5 a litre with none left, at most 256 (the starting 227 L tank shows 23). Only the particulates count, so floating algae and tint add no specks.
  - **Bubbles** rise from the air stone at the rate heard: 0.2 a second per L/h of air from the pumps running at the light of now. The rule is shared with the sound (`AquariaTankSounds::BubblesPerLph` is the effects' constant), so what is seen and heard cannot drift apart.
  - **The light's ripples** shimmer on everything under the surface while the light is on, as bright as the light × the water's clarity (particulates, floating algae and tint), so murky or green water dims them. They move faster as the filter's flow or the bubbles stir the surface.
- **One slow roll along the tank's length carries the specks:** along the top away from the filter, down the far end, back along the bottom, at most 6 cm/s at full flow, still when the filter stops. It is a stream function's flow, so no speck leaves the water and none gather: they stay spread however long it runs.
- **The motion is deterministic and frame-rate independent:** fixed 1/60 s steps, time counted in whole units of 1/60000 s, at most 0.1 s caught up at once (a hitch drops the rest). Each speck and bubble is drawn between its last two steps, so it glides at any frame rate, and the renderer gets its motion. The water keeps moving through the game's own pause and speeds, at real speed, as the fish do; it stops only when the world is paused.
- **Everything is made in code:** the caustic pattern is generated once, when the first aquarium starts (a tileable 256 × 256 texture with its mips, 43–72 ms), shared by every aquarium; the material is built by a script, and the specks and bubbles are instanced spheres. The game ships no texture or particle asset, so none needs a licence.
- **The ripples are a decal**, projecting straight down inside the glass onto the substrate, rocks, plants and fish; the specks and bubbles take no decals. Two copies of the pattern drift across each other and the material takes their minimum: the thin, shifting lines ripples make.
- **Reduced motion stills the ripples**, which stay shown. The specks and bubbles still move: they show the filter's flow and the air.
- **The material's shaders are checked on a real device.** `RunEditorScript.ps1 -Render` runs the editor offscreen with a graphics device (D3D11 on this machine); `BuildEffects.py` checks the material compiles only then.
- **Not in M27:** the water's surface, glass reflections, god rays, fish wakes and a sand puff when food lands. Nothing has been looked at on screen: M28 renders on this machine.

### Completed
- **`Aquaria`:**
  - `AquariaWaterEffects` (`Effects/AquariaWaterEffects.h`): `FAquariaWaterEffectLevels`, `ComputeEffects`, `GetFlowShare`, `GetAirflowLphNow`, `GetBubbleRate` and the constants.
  - `AquariaWaterMotion` (`Effects/AquariaWaterMotion.h`): `FAquariaMoteField` (the specks, the flow, their wander, appearing and leaving) and `FAquariaBubbleStream` (the bubbles, a sponge filter's lift tube).
  - `AquariaCaustics::MakePattern` and `HalveTile` (`Effects/AquariaCaustics.h`).
  - `UAquariaWaterEffectsComponent`: start, stop, places with levels, levels, settings, the instances drawn between steps with their previous transforms, the shared pattern texture and its mips, the decal and its material's parameters, the drift's continuity (`GetCausticsDrift`).
  - `AAquariaTankActor`: `MotesMesh`, `CausticsDecal` and `WaterEffects`, `GetWaterEffectsPlaces`, the levels and places passed on its simulation events. The static bubble column is gone.
  - `AquariaTankSounds`: the bubble rate and the flow share from `AquariaWaterEffects`.
- **Content and scripts:**
  - `Scripts/Editor/BuildEffects.py` builds `/Game/Aquaria/Effects/M_AquariaCaustics` (a deferred decal material, 29 expressions, compiling to 296 pixel shader instructions on D3D11).
  - `Scripts/RunEditorScript.ps1 -Render`.
  - `Config/DefaultGame.ini` cooks `/Game/Aquaria/Effects` always.
- **Tests:**

  | What | Tests |
  |---|---|
  | The levels from a tank's state: clear and cloudy water, the cap, flow and a stopped filter, air pumps by mode and light, the ripples by light and clarity, the surface's motion, values that are not numbers (`Aquaria.Effects.Levels`) | 1 |
  | The specks: the flow's direction, speed, sides and divergence, five minutes carried round (inside, spread, moved), still water's wander, appearing and leaving, determinism in any steps, hitches, bad times, thin water, drawn between steps (`Aquaria.Effects.Motes`) | 1 |
  | The bubbles: none without air or a stone, a full column at once, the rate over a minute, their sizes, sway and offset, draining when switched off, a lift tube, a stone above the water, drawn between steps, determinism (`Aquaria.Effects.Bubbles`) | 1 |
  | The pattern: its range, tiling (the edge among the inside's 255 column and row steps), contrast, determinism, and its mips (`Aquaria.Effects.Caustics`) | 1 |
  | In a running game: the places, the levels on steps, the specks drawn between steps with their motion and moved by the world's ticks, the bubbles at the rate heard and draining, a stone moved with a pump at rest making none, cloudy water's specks, the lit ripples' parameters (the pattern's mips, the drift's ways), reduced motion stilling them where they were, a tank taken away stopping them (`Aquaria.World.WaterEffects`) | 1 |

  Also changed: `Aquaria.World.LightAndAir` (the bubbles now drain to the surface when the pump stops).
- **Docs:**
  - `TECHNICAL_ARCHITECTURE.md`: §11 *Water effects*, the data flow (13), what ticks, the lights and air, `RunEditorScript.ps1 -Render`.
  - `GAME_DESIGN_DOCUMENT.md` §14, `ART_AND_ASSET_PIPELINE.md` §3, `UI_UX_SPECIFICATION.md` §9 and `SIMULATION_MODEL.md` §9: status. `CLAUDE.md`: `-Render`.

### Review
An independent review read the M27 changes and the engine's instanced-mesh, decal, material-time and transient-texture sources; it did not build or run anything. It found these sound: the flow's maths (no divergence, nothing through the walls, its direction from the filter's side), the midpoint step, the stepping's guards, the specks' and bubbles' lifecycles, the material's time (the world's, so the Offset keeps the drift continuous) and its graph, the decal's orientation and extent, the texture's creation, the objects' lifetimes and the delegates, the ticking, the cook setting and the sound's refactor. None of its findings was High.

Its findings:
- **Medium, confirmed and fixed: every frame rebuilt both meshes' render state.** The instances were updated with `bMarkRenderStateDirty`, which throws away the proxy that the engine's in-place instance update already refreshes: up to 320 instances' proxies rebuilt every frame in each aquarium. They are now updated in place.
- **Medium, confirmed in code and fixed: the motion stepped at 60 Hz with nothing between.** A frame of 16.4 ms ran no step and the next ran two, so a 0.6 cm bubble moving 0.37 cm a step would hitch, and above 60 Hz everything moved in jumps. Each speck and bubble now keeps where it was a step before and is drawn between the two (`GetBlend`). The instances also carry their previous transforms, so the renderer has their motion. The engine's `ClearInstances` keeps those, so they are turned off and on around a fresh draw.
- **Low, confirmed and fixed: a stone moved before its new levels were set.** A pump swapped for one that does not run now (lights-off mode by day) showed a phantom column at the old rate. `PlaceEffects` now takes the levels with the places.
- **Low, confirmed and fixed: the determinism claim was broader than the code.** Each advance is rounded to whole units of 1/60000 s; the docs now say that an advance split into whole units is the same however it is split.
- **Low, confirmed and fixed, the docs:** the decal's U and V in `BuildEffects.py` were swapped (U runs along the tank's depth), the pattern's scaling (2.5 times the mean is full brightness), its timing (43–72 ms), "no seam" stated from a weak test, the missing material warning (once per aquarium), and a stale comment.
- **Low, confirmed and fixed, tests that could pass with the feature broken:**
  - The ways the two copies drift were written in C++ and in the material, with nothing to tie them. They are now the material's `Ways` parameter, set from the C++ constants, and the test checks it.
  - "The specks move by the component's tick" checked only that it ticks; it now checks the world's ticks move them.
  - The seam test let the edge's step be twice the inside's. The pattern tiles by construction (wrapping rays and blur), and the test now requires the edge's step to lie among the 255 steps between inside columns, and the same for rows.
- **Low, confirmed and fixed: too few bubbles at the top rates.** At most 64 at once, where a full column at 40 a second in the 45 cm formats needs about 85–100, so fewer were seen than heard. Now 128, and `static_assert`s tie the effects' caps to the motion's.
- **Low, confirmed and fixed: a pattern per aquarium.** 43–72 ms each on the game thread at start, and a texture each, for differences no one can see. One pattern is now shared.
- **Low, plausible and fixed: no mips.** Seen small from the room's view, the thin curves would shimmer as they drift. The texture now has its mips, each the mean of the one above in linear light (`AquariaCaustics::HalveTile`, tested), sampled trilinearly.
- **Low, plausible, left for M28: how the decal blends.** A translucent decal moves what it falls on toward its pale tint rather than adding light, which may fade colourful fish and plants, and it streaks on steep faces. This needs to be seen, so it is judged when M28 renders.
- **Low, confirmed: the game target had not been built with M27.** It is now (below).

### Verification (executed on this machine)
- **Builds:** the editor target built with no warnings or errors before and after the review fixes; the game target built with none after them.
- **Bugs found before the review, fixed:**
  - The specks rolled front to back, across the tank's 45 cm depth (its local X), not along its 120 cm length (Y), and the flow's direction compared the filter's depth, not its end. The world test now checks the filter sits at one end (Y 44 of ±60) and the top flows away from it.
  - The ripples would have jumped whenever their speed changed (by the world's time × the change: many tiles an hour in). The Offset parameter now carries the drift on.
  - The first compile on a real device (D3D11, `-Render`) found an error `-nullrhi` runs had missed: a mask of a vector parameter's RGB output asked for its alpha. `BuildEffects.py` now compiles the material whenever it runs with a device, and rebuilds one that does not compile.
- **Measured** (`Aquaria.Effects.*`, `Aquaria.World.WaterEffects`):
  - The flow: at most 7e-16 cm/s through the sides; after 5 minutes at full flow 45, 49, 57 and 49 of 200 specks in the quarters, each 36.5 cm from where it started; still water's wander at most 2.6 cm in a minute.
  - The bubbles: at 12 a second, 735 started in 60 s for 720 expected, 11–31 in the water at once, 0.60–0.69 cm across.
  - The pattern: 43–72 ms to make, mean 0.32, 9.6% bright, 45% dark.
  - In the starting tank: 23 specks, 256 at the particle clarity's e^-1; lit at 10:10, ripples 0.81 (opacity 0.28), drifting 0.051 tiles a second, 1.83 × 4.96 tiles.
- **Full automation suite:**
  - **Before the review fixes:** 289 of 289 passed (284 + 5 new), with nothing missing and no warnings.
  - **After the review fixes, on the final code:** **289 of 289 passed**, with nothing missing and no warnings.
  - The fixes' tests were not re-run with the fixes undone.
- **Content:** `ImportContent.py` twice, then `BuildEffects.py -Render` twice, on the final code. All 55 `.uasset` and `.umap` files hashed the same after each run (the second `BuildEffects` logged the material unchanged, compiling to 296 pixel shader instructions); the 54 from before M27 are the same as after M23.
- **Not verified:**
  - How any of it looks: nothing has been rendered to the screen or a capture yet.
  - The previous transforms reaching the renderer as motion vectors (checked on the component's data only).
  - The runner's tolerance of a crash after the log closed: the two crashes (of 8 rendering runs) came before it was added, and none since.

### Known issues and open items
- **Nothing seen has been verified.** M28 renders on this machine (Intel UHD 630, D3D11, offscreen) to look at the effects and profile. To judge then: the decal blending toward its tint rather than adding light, its streaks on steep faces, the specks' colour and sizes, and the ripples' strength.
- **The editor sometimes crashes on exit when rendering** (`-Render`, 2 of 8 runs), after it has shut down and closed its log, in the graphics driver's teardown. The runner reports it and does not count it.
- **The game's content is not yet cooked or packaged:** `/Game/Aquaria/Effects` is set to cook always, which Phase 7's packaging checks.
- **Nothing heard has been verified** (M26), unchanged.
- **The 75% framing** holds at 21:9 only (61% at 16:9), unchanged.
- **Pay is flat per aquarium,** and prices are placeholders, to balance in playtests.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M26: Sound (Phase 6)

### Decisions
- **Every sound is made in code.** The game ships no audio files, so none can come from a source it has no rights to, and every sound can be tested without a device. One synth (`FAquariaSynth`) makes four continuous layers and short cues. The sounds are simplified for the game: designed to be heard and told apart quietly, not recorded or measured.
- **The sounds follow the simulation, and change nothing in it.**
  - The water's wash is never silent: half level when still, rising with the filter's flow.
  - A filter on its own pump hums while it runs (100 Hz, a motor on 50 Hz mains), and the water running back is as loud as its flow is a share of its rated flow.
  - A worn pump sounds rough from half its life, half rough at the wear warning, fully rough near failure. A filter that fails or is switched off is silent at once: the silence and the problem's chime say it.
  - Bubbles come at random, 0.2 a second per L/h of air (a 60 L/h pump: 12 a second), from the pumps that run at the light of now, which is when the bubbles are drawn.
  - Food from the hand lands as three plops; a feeder's feeding is its drum's two ticks and a plop. A missed feeding is silent (its message chimes).
- **Each aquarium sounds from its equipment, quietly.** Four spatialized sources per tank: the water's centre, the filter's body, the air stone and the feeder's drum. Each is heard in full within 3 m and fades to nothing over 9 m more, so the aquarium in view is heard and its neighbours faintly. They are made at run time in game worlds only, so the map's files do not change.
- **The interface's sounds back up what the screen says; they never replace it.**
  - A button used clicks, and one that asks to be confirmed sounds armed (not again for a double-click's second half). A button the keyboard presses that cannot be used sounds refused.
  - A problem chimes (a falling pair of soft bells), and a report the player did not ask for chimes more quietly when it is shown. The player's own results do not chime: their button already clicked.
  - The interface's source is not spatialized and is heard while paused.
- **The player sets the volumes.**
  - A master volume (80% by default), and one each for the water and bubbles, the equipment and the interface (100%), in tenths, and Mute.
  - A sound plays at the master volume times its kind's, 0 when muted; the volumes are kept while muted.
  - The settings file is version 2. A version 1 file is read with the sound at its defaults and no note, and is written as version 2 at the next change.
- **Levels glide, never jump.** Each level, the volume included, eases to its target in 0.03–0.5 s, so a change or a mute never clicks, and no source is culled at zero volume.
- **The game thread never waits for the audio thread.** Levels pass as atomic targets and cues as atomic counters, which the audio thread reads at the start of each block. Nothing queues while no device renders (tests, `-nosound`).
- **Not in M26:** plant or room ambience, fish sounds, sounds for construction (placing, moving), and anything heard by ear: this machine has no sound device in use for testing, and the tests run with `-nosound`.

### Completed
- **`Aquaria`:**
  - `FAquariaSynth` (`Audio/AquariaSynth.h`): the layers (`EAquariaSynthParam`: water, hum, roughness, trickle, bubble rate, volume), the cues (`EAquariaSynthCue`: click, arm, refuse, problem, report, plop, feeder tick), the tone pool (32, at most 16 bubbles), the soft limit, the deterministic noise.
  - `UAquariaSynthComponent`: a `USynthComponent` taking levels and cues through atomics (`FAquariaSynthControls`; `SetLevel`, `PlayCue`, `GetLevel`, `GetCueCount`), with a generator (`FAquariaSynthGenerator`, an `ISoundGenerator`) for each playing, and `RenderOffline` for tests.
  - `UAquariaTankSoundscape` and `AquariaTankSounds` (`ComputeLevels`, `GetCategory`, the constants): the aquarium's four sources.
  - `AAquariaTankActor`: `StartSounds`, `GetSounds`, `GetSoundPlaces`, and the levels, places and feedings passed on its simulation events.
  - `AAquariaHUD`: the interface's source (`GetUiSound`, `StartUiSound`, `PlayUiSound`), the problem and report chimes, and the interface volume on `OnSettingsChanged`.
  - `SAquariaHud`: `FAquariaHudCallbacks::PlaySound` and `PlaySound` (click, arm, refuse).
  - `FAquariaSettings`: the four volumes and Mute, `EAquariaSoundCategory`, `AquariaSettings::GetSoundVolume`, the file's version 2 with the version 1 migration; the Settings panel's Sound section.
  - `Aquaria.Build.cs`: AudioMixer, publicly.
- **Tests:**

  | What | Tests |
  |---|---|
  | The synth: silence when asked nothing, the glides, the volume, the same samples in any blocks, a pile-up of everything (finite, within 1, the tone pool full and no more), the fade on mute and its exact end (`Aquaria.Audio.Synth`) | 1 |
  | The layers: the hum's 100 and 200 Hz and nothing between, the worn motor's harmonic and rattle, the water deeper than the trickle, the swell, the trickle coming and going, the bubbles' Poisson rate (`Aquaria.Audio.SynthLayers`) | 1 |
  | The cues: each heard, each ending (no tone left, its last half second silent), a button's cue once a block, plops spread, the caps (`Aquaria.Audio.SynthCues`) | 1 |
  | The source: ranges, counts, rendering without a device as the synth does, no cue played late or twice, a later playing at its rate and the volume set with none of the old cues (`Aquaria.Audio.SynthComponent`) | 1 |
  | The levels from a tank's state: still water, flow, wear, failure, switched off, a sponge filter, air pumps by mode and light, the kinds' volumes (`Aquaria.Audio.TankLevels`) | 1 |
  | In a running game: the four sources and their places, the levels on steps and changes, the bubbles at once, the plops and the feeder, the volumes and Mute, the buttons' click and arm, a report hidden not chiming, a report and a failure in one step chiming once for the failure, and a tank taken away stopping its sound (`Aquaria.World.Sound`) | 1 |

  Also extended: `Aquaria.Settings.Model` (the volumes, Mute, the version 1 migration), `Aquaria.UI.SettingsView` (the Sound section), `Aquaria.UI.Hud.SettingsPanel` (8 +/− buttons, 4 switches) and `Aquaria.UI.Hud.KeyboardNavigation` (Click, Arm, Refuse).
- **Docs:**
  - `TECHNICAL_ARCHITECTURE.md`: §11 *Sound*, the module table (AudioMixer), the data flow (12), what ticks, the settings' version.
  - `GAME_DESIGN_DOCUMENT.md` §14, `UI_UX_SPECIFICATION.md` §9 and `SIMULATION_MODEL.md` §9: status.

### Review
An independent review read the M26 changes and the engine's synth, sound-generator and audio-component sources; it did not build or run anything. It found these sound: the synth's maths (the filters' stability at every allowed rate, the glides, the Poisson bubbles, the tones' lengths and the soft limit), the atomics' memory order for levels and counters, the cue counts' wrap-free arithmetic, the settings' migration, the soundscape's delegates, and no shadowing. None of its findings was High.

Its findings:
- **Medium, confirmed and fixed: chimes for messages the player never saw.**
  - A report or problem chimed even while the interface was hidden, where its text is not shown; and a step that said a report and then a problem replacing it chimed both.
  - A step's messages now chime once when they are all said (`HandleUIStepped`), for the most pressing (a problem over a report), and only if the player can see them. `Aquaria.World.Sound` checks both cases.
- **Low, confirmed and fixed: one synth could be rendered from two threads.** After `Stop`, which the engine carries out later, the audio thread could still be rendering while `RenderOffline` ran on the game thread, and a restart at the same rate replayed cues the old playing had not reached.
  - Each start now makes an `FAquariaSynthGenerator` (an `ISoundGenerator`) with a synth of its own; it shares only the atomic controls, held by a thread-safe shared pointer. `RenderOffline` uses a separate generator on the game thread. A playing starts at the player's volume at once and plays no cue asked before it (`Aquaria.Audio.SynthComponent`).
- **Low, plausible and fixed: denormal numbers as a level fades to 0.** A level within 1e-6 of its target is now put on it, so a fade ends at exactly 0, and the generator flushes denormals while it renders. A sample that is not a number now gives 0 rather than a full-scale 1.
- **Low, plausible and fixed: a source re-registered stayed silent.** The engine stops a synth on unregistering and nothing started it again. A source that was playing now plays again when registered, and the soundscape stops its sources at `EndPlay` rather than on unregistering. Not testable here: without a device no source starts.
- **Low, confirmed and fixed, the docs:** the layers' peaks (the hum peaks at 0.02, not 0.06), Refuse being the keyboard's only, and the roughness at failure (a failed pump is silent, so 0, not 1).
- **Low, confirmed and fixed, tests that claimed more than they showed:**
  - "A tank taken away stops its sound" checked only a flag; it now also checks the soundscape no longer follows the settings.
  - "At most MaxTones tones" sampled only between blocks; the synth now keeps the most tones it had (`GetMostTones`), and the pile-up fills the pool to exactly 32.
  - "Fades within a few tens of milliseconds" checked only the last 100 ms; it now checks under 1% of the level 0.15–0.25 s after the mute (measured 0.4%) and exact silence from 0.5 s.

### Verification (executed on this machine)
- **Builds:** the editor target built with no warnings or errors before and after the review fixes; the game target built with none after them.
- **Bugs the new tests found, fixed:**
  - The trickle came and went too little (its loudest 50 ms 1.96 times its quietest); its envelope now swings more (2.3 times).
  - A confirmation's double-click sounded armed twice; the second half no longer does.
- **Measured** (`Aquaria.Audio.*`, 48 kHz, full level): RMS and peak of the water 0.031 and 0.143, the hum 0.014 and 0.023, the trickle 0.014 and 0.081, the bubbles 0.011 and 0.079; everything at once with every cue three times every 10 ms peaks at 0.43 with 32 tones; bubbles 206 started for 200 expected and 624 for 600; the longest cue (Problem) is heard above −40 dB for 2.1 s; a pump at condition 0.30 sounds 0.40 rough.
- **Full automation suite:**
  - **Before the review fixes:** 284 of 284 passed, with no declared test missing and no warnings.
  - **After the review fixes, on the final code:** **284 of 284 passed**, with nothing missing. One test (`Aquaria.Fish.School.DeadFishSinkRollAndStayContained`) carried a warning that is not the game's: the engine's own HTTP connectivity check timed out reaching the internet while it ran.
  - The fixes' tests were not re-run with the fixes undone.
- **Import:** `ImportContent.py` ran twice on the final code. All 54 `.uasset` and `.umap` files hashed the same after each run, and the same as after M23: M26 changes no content.
- **Not verified:**
  - Anything heard. The tests run with `-nosound`, so no source plays: the mixing, the spatialization, the levels by ear and the restart after re-registering need a machine with sound.
  - The engine creating the generators on a real device (`CreateSoundGenerator`), checked by reading the engine source; `RenderOffline` runs the same generator class.

### Known issues and open items
- **Nothing heard or rendered has been verified.** This machine is reached over RDP, has no sound device in use for the tests, and has an Intel UHD 630 with a deny-listed driver. The sounds and the visuals need a check on a machine with both.
- **Sound left for later:** plant or room ambience, fish sounds, and sounds for construction.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3), unchanged by M26.
- **Not yet settings:** key rebinding, gamepad and graphics (with profiling).
- **Pay is flat per aquarium,** and prices are placeholders, to balance in playtests.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M25: Camera views and keyboard navigation (Phase 6)

### Decisions
- **Four preset views, each framed in perspective.**
  - Front is the default view. Top looks down from the lowest pitch, now −80° (was −70°). The two side views look level from the yaw limit, 80° off the front.
  - C and the toolbar's View button go through them; the button's tooltip names the next view, and each view says what it shows.
  - A view other than the front is framed by the shortest arm at which all eight corners of the tank stay within 90% of the view's width and height. The bounding-box framing tried first left the side views at 37–48% × 63–68%; the exact fit gives 46% × 90%, and the top view 90% × 60%.
  - A view follows the window's shape until the player zooms, as the default view does.
- **The drift is opt-in and stops at a touch.**
  - V or the Drift button sways the camera ±25° about the front, one sway there and back in 60 s, keeping its pitch, arm and focus. It starts from the camera's yaw, so it does not jump.
  - Any orbit, pan, zoom, view or reset stops it, and says so on the toolbar. Turning to another aquarium does not.
  - Reduced motion does not stop it: the player asked for it, and it moves slowly in any case.
- **Other tanks are obstacles to the camera.** Before M25, a free orbit could put the camera inside or behind a bought tank, unrecorded since M23. The room's other tanks (glass, frame and stand, plus the keep-out margin) now shorten the arm to where the view would enter them, never inside this tank's own keep-out box.
- **Pan is in screen space.** Up is the camera's up, not world Z, so the scene moves on screen as far as it is panned at any pitch, which the top view needs.
- **The HUD takes the keyboard, not its buttons.**
  - Enter gives the keyboard to the HUD widget, which holds Slate's focus itself. Its buttons stay unfocusable, so a click never leaves Space pressing a button instead of pausing (the M3 rule).
  - Tab and Shift+Tab, or the arrows, go through every button shown in reading order (the strip, construction's items, the panel, the toolbar), wrapping. Enter or Space uses a button as a click does. Esc gives the keyboard back.
  - Any other key, and any Ctrl or Alt chord, goes on to the game, so the camera keys and hotkeys still work while navigating.
- **The keyboard keeps its place.**
  - Each button carries an id that stays the same while it does the same thing. A rebuild finds the same button again, else the one now in its place, else the open panel's first button below its title (not its Close).
  - A confirmation keeps the keyboard on its button, and so does a value changed in place: the button's name follows it ("Interface size: 110%").
- **A ring and a line say where the keyboard is.**
  - The ring is the palette's focus colour, at least 3:1 against every surface it is drawn on, in both palettes.
  - The line, above the feedback line, says what the focused button does, or why it cannot be used, since keyboard players never see tooltips. It also says which keys to press.
  - Disabled buttons can be focused so their reason can be read; Enter on them does nothing.
- **Not in M25:** starting navigation from a gamepad (a gamepad works once the HUD has the keyboard), picking fish or items in the scene by keyboard, key rebinding and screen-reader support.

### Completed
- **`Aquaria`:**
  - `FAquariaOrbitCamera`:
    - `EAquariaCameraView`, `SetView`, `MakeViewState` and `ComputeViewArm`;
    - the drift (`SetDrifting`, `DriftAmplitudeDeg`, `DriftPeriodSeconds`);
    - obstacles (`FAquariaOrbitCameraScene::Obstacles`, `SetObstacles`, `RayEntryDistance`, in `ApplyLimits` and `SatisfiesLimits`);
    - the screen-space pan, and the −80° minimum pitch.
  - `AAquariaCameraPawn`: `SetView`, `CycleView`, `SetDrifting`, `OnCameraModeChanged`, and `MakeObstacles`, rebuilt on the room's `OnRoomChanged`.
  - `FAquariaInputSet`: `NextView` (C), `ToggleDrift` (V) and `FocusHud` (Enter).
  - `AAquariaPlayerController`: `CycleCameraView`, `ToggleCameraDrift` and `FocusHudButtons`; it listens to the pawn's `OnCameraModeChanged`.
  - `AAquariaHUD`: `ShowCameraView`, `ShowCameraDrift`, `NotifyCameraChanged` and `BeginKeyboardNavigation`.
  - `SAquariaHud`:
    - the toolbar's View and Drift buttons;
    - keyboard navigation (`BeginKeyboardNavigation`, `EndKeyboardNavigation`, `HandleNavigationKey`, `OnKeyDown`, `OnFocusLost`), with the buttons' metadata (`FAquariaHudFocusMeta`), copied on in-place updates;
    - the focus ring (`OnPaint`), the focus line, and the settings rows' keyboard names.
  - `AquariaHudTheme`: `FocusRing` and `FocusRingWidth` in both palettes.
  - The controls help lists C, V and Enter.
- **6 new automation tests (278 in all):**

  | Area | New tests |
  |---|---|
  | The views' framing for each aspect, their limits, a turned tank's left and right (`Aquaria.Camera.Views`) | 1 |
  | Other tanks: the ray test, the side view in front of a neighbour, a tank bought or taken away while in view, the chosen arm coming back after an orbit and a drift past one, and 12,000 random moves between two neighbours (`Aquaria.Camera.KeepsClearOfOtherTanks`) | 1 |
  | The drift's sway, speed, limits, pick-up and what stops it (`Aquaria.Camera.Drift`) | 1 |
  | The keyboard's order, wrap, Enter, Space, held keys, chords, a disabled button, a confirmation, a value changed in place, a panel closing, hiding, Esc and construction's items (`Aquaria.UI.Hud.KeyboardNavigation`) | 1 |
  | Through Slate in a virtual window: the focus, Tab, Shift+Tab, Enter and Esc as key events, keys that are not the HUD's reaching a parent, losing the focus, and the ring painted round the button, scrolled into view and unclipped on the panel's Close (`Aquaria.UI.Hud.KeyboardFocusRouting`) | 1 |
  | In a running game: C through the views, the View and Drift buttons, V and what stops it, Enter through the real binding, Tab to Drift and Enter, and Enter with the UI hidden (`Aquaria.World.CameraViews`) | 1 |

  Also extended:
  - `Aquaria.UI.InputBindings` checks C, V and Enter (53 mappings).
  - `Aquaria.UI.HudTheme` checks the focus ring's contrast, at least 3:1 over panels, cards, every button colour, black and a bright scene, in both palettes.
  - `Aquaria.World.Room.ViewingAndBuyingFromTheHud` checks that a bought tank becomes the camera's obstacle and that the side view toward it stays clear.
  - `Aquaria.World.ControllerCommandsAndHud` measures the pan along the camera's up.
- **Docs:**
  - `TECHNICAL_ARCHITECTURE.md`: §11 *Camera views and keyboard navigation*, the camera, controller and §9 entries, and the data flow.
  - `UI_UX_SPECIFICATION.md` §9: what is built.
  - `SIMULATION_MODEL.md` §9: the plan.

### Review
An independent review read the M25 changes and the engine sources it relies on; it did not build or run anything. It found these sound:
- **The camera's maths:**
  - the per-corner framing condition, for a perspective view with the horizontal field of view kept;
  - the sides' sign convention, and the ray-box entry test;
  - the neighbour's box taken through the world into this tank's frame (exact or larger);
  - the drift's phase wrap, capped step and pick-up;
  - `SatisfiesLimits` agreeing with `ApplyLimits`.
- **Delegates.** The pawn's `OnRoomChanged` and the controller's `OnCameraModeChanged` bind and unbind across possession, `EndPlay` and a destroyed pawn.
- **Slate's routing:**
  - Keys the HUD leaves, and their key-ups, bubble to the viewport; no key is handled twice.
  - A click on a HUD button keeps the keyboard on the HUD, and a click in the scene moves it to the viewport.
  - The focus-loss path cannot re-enter.
  - The action is copied before it is carried out, so a rebuild during it is safe.
  - Copying the metadata in place is safe.
- **The rest.** The ring's geometry holds under the interface scale and scrolling, and the new code has no shadowing.

Its findings:
- **Medium, confirmed and fixed: Slate would have drawn its own focus rectangle round the whole screen.**
  - Focus set by navigation shows Slate's focus brush on the focused widget, and the HUD fills the viewport. `SViewport` turns its own off; the HUD did not.
  - The HUD now has no focus brush (`GetFocusBrush`); it draws only its ring.
- **Medium, confirmed and fixed: the panel's Close had no ring and logged a warning.**
  - Close sits beside the title, outside the panel's scroll box. The ring was clipped to the scroll box, so it vanished, and asking the scroll box to scroll to Close logs "not a child of the scrollbox".
  - Each button now keeps the scroll box it was found in, and only those are scrolled to and clipped.
  - Painting a virtual window in the routing test now checks the ring on Close, on a setting, and on a button scrolled into view. That test also found the scroll box's one-off scroll undone a frame later by the panel's text settling, which left the button out of view. The HUD now repeats the request for three frames.
- **Low, confirmed and fixed: a tank in the way shortened the arm for good.**
  - The shortening was kept in the goal, so a drift or orbit past a bought tank, or a tank taken away, left the camera close in.
  - The camera now keeps the arm the player or the view chose, and each move works the goal's arm out from it again (`Aquaria.Camera.KeepsClearOfOtherTanks`).
- **Low, confirmed and fixed:**
  - The limit passes' comment still said every rule only lengthens the arm.
  - The docs said a drift never jumps; from a side view it goes to the sway's nearer end, and with reduced motion it jumps there.
- **Low, confirmed and fixed: a test claimed more than it showed.** "A key that is not the HUD's is left for the game" only showed the HUD leaving it. A parent widget standing for the viewport now records the keys that reach it: F and Ctrl+Z do, and Tab, Enter and Esc do not.
- **Low, plausible and fixed: a HUD widget removed while it held the keyboard would have left keys going nowhere.** Removing it now ends navigation first.
- **Low, fixed or kept:**
  - The ring's paint arranged the whole HUD each frame while navigating. It now uses the button's painted place and searches only its scroll box.
  - A delegate only tests used was removed.
  - A panel rebuilt under the keyboard still brings the focused button back into view, by choice: the keyboard's place should be visible.

### Verification (executed on this machine)
- **Builds:** the editor target built with no warnings or errors before and after the review fixes; the game target built with none after them.
- **Bugs the new tests found, fixed:**
  - Before the review: the side views filled only 37–48% of the view's width and 63–68% of its height under a projected bounding-box framing, which the exact per-corner fit replaced.
  - During the review fixes: the scroll box's one-off scroll was undone a frame later (above).
- **Full automation suite:**
  - **Before the review fixes:** 278 of 278 passed, with no declared test missing and no warnings.
  - **After the review fixes, on the final code:** **278 of 278 passed**, with nothing missing and no warnings.
  - The fixes' tests were not re-run with the fixes undone, except the scroll: its test failed before the repeated request (offset 447 of 644, the button below the visible area) and passed after (566 of 644, the ring round the button where it was painted).
- **Import:** `ImportContent.py` ran twice on the final code. All 54 `.uasset` and `.umap` files hashed the same after each run, and the same as after M23 and M24: M25 changes no content.
- **Not verified:**
  - Anything on screen. The views' framing is computed, and the ring's place is checked in a virtual window painted without a renderer.
  - The game viewport's real routing of the keys the HUD leaves (`SViewport` to Enhanced Input). It was checked by reading the engine source, and through a stand-in parent widget in the test.

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The views, the drift, the focus ring and the focus line need a check by eye on a machine with a working GPU.
- **Keyboard navigation starts from the keyboard only.** A gamepad moves through the buttons once Enter has given the HUD the keyboard, but nothing on a gamepad starts it. Fish and items in the scene are still picked with the mouse.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3), unchanged by M25.
- **Not yet settings:** key rebinding, gamepad, audio (with the audio milestone) and graphics (with profiling).
- **Pay is flat per aquarium,** and prices are placeholders, to balance in playtests.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M24: Settings and accessibility (Phase 6)

### Decisions
- **Settings belong to the player, not to a game.** They live in a game instance subsystem and their own file, `Saved/Settings/settings.json`, apart from saved games. Loading a game does not change them, and they outlive worlds and loads.
- **The file is versioned and forgiving.**
  - Flat JSON with a `version` (1). A file that is not JSON, has no numeric version or comes from a later game is not used: the defaults are, with a warning, and the file is left alone until the player changes a setting.
  - A value that is missing, of the wrong type or out of range takes its default or nearest valid value, with a note the Settings panel shows.
  - Every change writes the whole file to a `.tmp` beside it, then moves it over the old one. Unreal's move is not atomic, so a `.tmp` left by a move that failed is read when `settings.json` is missing. A write that fails keeps the change for the session and says so.
- **Tests never touch the player's settings.** While tests run, the subsystem neither reads nor writes the file (`GIsAutomationTesting`, checked at each read and write); a test points it at its own folder (`SetDirectoryOverride`).
- **High contrast is a second palette, not a filter.**
  - The standard look is unchanged.
  - The high-contrast palette has opaque black panels, white text, brighter bands and accents, outlined buttons and cards, and solid band badges.
  - Its text, labels, advice, titles and bands keep at least 7:1 against panels and cards, and button text at least 4.5:1 (WCAG relative luminance, tested).
  - Bands still show a symbol and a word as well as a colour.
- **Two sizes, and everything still fits.**
  - The interface size (80–150%) scales the whole HUD through an `SDPIScaler`, hit testing included.
  - The text size (small, normal, large, larger) scales the fonts, and the panels widen with it.
  - Tooltips open outside the scaler, so they take both sizes and the palette themselves.
  - The toolbars wrap at the screen's width, the status strip wraps short of an open panel, and the space kept clear for them follows their real size.
- **The message switches silence only reports the player did not ask for.** These are the day's pay, goals and unlocks, feeder feedings and wear warnings. The panels keep everything either way.
- **Problems come first.**
  - A fish dying, a part failing and a missed feeding are always said, in any aquarium of the room. One not in view is named.
  - A report waits while a problem is on screen, problems join rather than replace each other, and the player's own actions are answered at once.
- **Camera speed scales what the camera does on its own.** That is orbiting (mouse and Q/E), key panning and zooming. A middle-button drag still follows the mouse. The setting's inverted tilt replaces the ini's `bInvertOrbitPitch`.
- **Reduced motion means the camera jumps instead of gliding.** The HUD has no animations to reduce. Fish keep swimming: they are the game.
- **The Settings panel is opened, not cycled.** O or the strip's Settings button opens it; Tab's cycle skips it, as the cycle is for the aquarium's panels.
- **Not in M24:** keyboard focus for the panels' buttons (they are still reached by hotkeys and the mouse), key rebinding, gamepad, audio settings (with the audio milestone) and graphics settings (with profiling).

### Completed
- **`Aquaria`:**
  - `FAquariaSettings` and `AquariaSettings` (ranges, `Sanitize`, `Step`, `CanStep`, `ToJson`, `FromJson`).
  - `UAquariaSettingsSubsystem` (load, atomic write, `OnSettingsChanged`, reset, directory override).
  - `AquariaHudTheme` (the two palettes, `MakeDisplay`, `ContrastRatio`).
  - `AquariaSettingsView` (the panel's view).
  - `SAquariaHud`:
    - the active palette and text scale (`FScopedTheme`), the `SDPIScaler`, and a full rebuild on a display change;
    - the Settings panel (each setting's description shown under it) with its Settings strip button, and the `ChangeSetting` and confirmed `ResetSettings` actions;
    - themed, scaled tooltips (`MakeTip`), wrapping toolbars and strip, and the space kept clear following their size (`Tick` keeps the width).
  - `AAquariaHUD`:
    - `ChangeSetting`, `ResetSettings` and `ToggleSettingsPanel`;
    - the message time and switches, and the display passed to the widget;
    - the message priority (`ShowProblem`, `ShowReport`) and problems in aquariums not in view (`FindRunningTank`, `InOtherTank`).
  - `AAquariaPlayerController`: `ApplySettings` (camera speed, inverted tilt, reduced motion, also on possess) and the O key (`FAquariaInputSet::ToggleSettings`).
  - `FAquariaOrbitCameraSettings::bInstant`, `FAquariaOrbitCamera::SetInstant` and `AAquariaCameraPawn::SetReducedMotion`.
  - The controls help lists O.
- **6 new automation tests (272 in all):**

  | Area | New tests |
  |---|---|
  | The settings model and file format (`Aquaria.Settings.Model`) | 1 |
  | The subsystem: isolation, writing, reading back, broken, future and unwritable files (`Aquaria.Settings.Subsystem`) | 1 |
  | The palettes' contrast (`Aquaria.UI.HudTheme`) | 1 |
  | The panel's view and widget, the display's scale, text size and palette, tooltips, and the layout at 150% and Larger text on a 1920 px screen (`Aquaria.UI.SettingsView`, `Aquaria.UI.Hud.SettingsPanel`) | 2 |
  | Settings in a running game: the O key, message time, camera speed through the real bindings, inverted tilt, reduced motion, a death that a day report does not replace, a silenced day report, the display and reset (`Aquaria.World.Settings`) | 1 |

  `Aquaria.UI.InputBindings` now also checks the O key (50 mappings), and `Aquaria.World.Room.ViewingAndBuyingFromTheHud` a death in the aquarium not in view.
- **Docs:**
  - `TECHNICAL_ARCHITECTURE.md`: §11 *Settings and accessibility*, the camera and controller entries, and the data flow.
  - `UI_UX_SPECIFICATION.md` §9: what is built.
  - `SIMULATION_MODEL.md` §9: the plan.

### Review
An independent review read the M24 changes; it did not build or run anything. It found these sound:
- **The active palette.**
  - Every colour, font, brush and button style is read inside `Rebuild`'s `FScopedTheme`, and copied into the widgets by value.
  - Brushes and styles are separate statics for each palette.
  - No lambda or attribute reads the palette at paint time.
- **Rebuilds.** A display change rebuilds all four parts. The `SDPIScaler` stays hit-test invisible, so clicks on the scene still reach the game.
- **Delegates.** The HUD and the controller bind `OnSettingsChanged` with `AddUObject`, keep a weak pointer and unbind in `EndPlay`.
- **The message switches.** They never filter a death, a failed part or a missed feeding, and unlocks are still noted while goal messages are off.
- **The settings model.** `Sanitize` handles NaN, infinity, out-of-range values and an unknown text size. `FromJson` refuses a broken or future version, and a broken file is never written until the player changes a setting.
- **The camera and the rules.** Camera speed scales the inputs the docs name; reduced motion survives `FocusOnTank`. Nothing new polls each frame, O conflicts with no other key, and the palette meets its 7:1 and 4.5:1 claims.

Its findings:
- **Medium, confirmed and fixed: the settings write was not atomic, and a failed write could lose the file.**
  - Unreal's `Move` deletes the destination before moving. On a failure it retried ten times, 0.5 s apart, on the game thread, and the code then deleted the `.tmp` too. Antivirus or a sync tool holding the file would have frozen the game for about 5 s and left no settings file.
  - The move no longer retries. The `.tmp` is kept when the old file is already gone, and a start that finds no `settings.json` reads the `.tmp` (`Aquaria.Settings.Subsystem`).
  - The docs no longer call the move atomic. A move that fails mid-way could not be made to happen in a test; that path was checked by reading.
- **Medium, confirmed and fixed: "always said" claimed more than the HUD did.**
  - Problems were said only for the aquarium in view, so in a room of several, a death elsewhere went unsaid.
  - The one feedback line could be overwritten: a wear warning in the same report replaced a missed feeding, and a day report moments later replaced a death.
  - Messages now have a priority (`ShowProblem`, `ShowReport`, `ShowFeedback`). A problem in any aquarium of the room is said, and one not in view is named. A report waits while a problem is on screen, and problems join rather than replace each other (`Aquaria.World.Settings`, `Aquaria.World.Room.ViewingAndBuyingFromTheHud`).
- **Medium, confirmed and fixed: tooltips ignored the display settings.**
  - Slate draws tooltips in windows of their own, outside the HUD's scaler, in its own style. So the interface size, text size and high contrast never reached them, and they carried each setting's only description.
  - Every HUD tooltip is now built in the palette at both sizes (`MakeTip`). The Settings panel also writes each setting's description under it (`Aquaria.UI.Hud.SettingsPanel`).
- **Medium, plausible, measured and fixed: the layout overflowed at large sizes.**
  - A test now lays the HUD out against a 1920 × 1080 screen without drawing it. At 150% with Larger text, the toolbar on one line is 1450 units wide, of the 1280 available, so its last buttons would have been off-screen.
  - The toolbars now wrap at the screen's width, and the status strip wraps short of an open panel.
  - The space kept clear for the toolbar, strip and feedback line follows their real size, and the Finance panel's date column scales with the text.
  - Measured after the fix: the toolbar takes 1220 × 88 (two lines), and the strip and panel fit side by side (`Aquaria.UI.Hud.SettingsPanel`). The drawn result is not verified.
- **Low-medium, confirmed and fixed: load notes went stale and repeated themselves.**
  - After a change overwrote a broken file, the panel still said "the default settings are used".
  - A note on the whole file read "The settings file: The settings file is not JSON…".
  - A successful write now clears the notes, and the prefix is added only to notes on one value.
- **Low, confirmed and fixed: `bInvertOrbitPitch` was a `Config` property that the setting silently overwrote.**
  - It is no longer read from the ini.
  - Reduced motion is now applied in `SetPawn`, which runs on clients as well, not `OnPossess`.
- **Low, confirmed and fixed: test isolation was decided once, at `Initialize`.**
  - A game instance made before the tests (a PIE session open when tests run from the editor) would have read and written the player's file.
  - `UsesFile` now checks `GIsAutomationTesting` at each read and write.
- **Low, confirmed and fixed:**
  - The camera speed comment omitted key panning.
  - The file accepted a 3 s message time that the panel cannot step to; the minimum is now 4 s, as in the panel.
  - `ChangeSetting`'s comment said it always explains a refusal.
  - The log entry was not written yet (this one).

### Verification (executed on this machine)
- **Builds:** the editor target built with no warnings or errors before and after the review fixes; the game target built with none after them.
- **Bugs the new tests found before the review, fixed:**
  - Values above 100% (an interface size of 110%, a camera speed of 125%) all read "100%", because the shared percent format stops at 100%.
  - A settings file whose version was the string "1" was accepted.
- **Full automation suite:**
  - **Before the review fixes:** 272 of 272 passed, with no declared test missing. One test logged a warning: the editor's own connectivity check (`LogHttp`, a request to google.com) timed out. It is not the game's.
  - **After the review fixes, on the final code:** **272 of 272 passed**, with nothing missing and no warnings.
  - The fixes' tests were not re-run with the fixes undone. The toolbar's overflow before the fix was measured, not assumed: 1450 units on one line, of 1280.
- **Import:** `ImportContent.py` ran twice on the final code. All 54 `.uasset` and `.umap` files hashed the same after each run, and the same as after M23: M24 changes no content.
- **Not verified:** anything on screen, tooltips included, and the drawn result of the scales and the high-contrast palette (see Known issues). Also not verified: a move that fails after deleting the old file, and a PIE session open while tests run. Both paths were checked by reading.

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The sizes and palettes are tested through the widgets' fonts, colours and measured layout, not on screen. A check by eye at 150% and Larger text, and in high contrast, is still needed.
- **The panels' buttons cannot be reached with the keyboard** (no focus or Tab navigation); every action is on the mouse, and the main ones also on hotkeys. Planned next (M25), with camera presets.
- **Not yet settings:** key rebinding, gamepad, audio (with the audio milestone) and graphics (with profiling).
- **Reduced motion affects the camera only.** Fish keep swimming; there are no HUD animations to reduce.
- **Pay is flat per aquarium,** and prices are placeholders, to balance in playtests.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M23: Aquarium formats and buying aquariums (Phase 5)

### Decisions
- **Only time with fish is scored.** Each tank's day now tallies and pays only the time it holds living fish (`StockedSeconds`), and the rest of a day in which a fish died. The daily reputation move is shared among the tanks that hold fish (`AquariaEconomy::SharesReputation`), weighted by how long each held them (`GetReputationWeight`).
  - Before, an empty tank scored a care of 0, which dragged the reputation down. A new tank must cycle empty for days, so buying one would have been punished.
  - A day with a death is scored to its end, so a wipe-out is not let off, and a tank stocked for minutes barely counts in the share, so it cannot soften another tank's bad day.
  - A version 15 save counts each day so far, and each day in its history, as stocked throughout, which is how it was scored.
- **Formats are content.** `Data/tank_formats.json` defines four aquariums (Nano 45, Cube 60, Classic 100, Classic 120), each with its geometry, the filter it comes with, its price and its unlock.
  - Validation requires the starter filter, rated for the format's water and fitting its geometry. Filtration is mandatory, so an aquarium never arrives without a filter, or with too little.
  - `tank_setup.json` (schema 2) names the startup aquarium's format instead of spelling out its geometry, so its size lives in one place.
- **The room is laid out around the map's aquarium.** The room's own tank is the placed, running tank with the lowest id, and it sells its setup's format catalog.
  - The player buys up to three more (`AquariaRoom::MaxBoughtTanks`, a placeholder for the room's size). They stand in fixed places beside it: turned like it, backs in line, on the same floor, the widest format plus 80 cm apart.
- **A bought aquarium is new and bare.** It has the format's geometry and starter filter, and the filter is unseeded, so the player cycles it before adding fish. It takes the room's source water at the room's mean temperature and the room tank's catalogs. It has no heater, light, air pump, feeder, fish or aquascape: M22's installs, construction mode and M21's fish purchases fill it.
- **Each aquarium keeps its own clock.** A new state is moved to the room's game time (`FAquariaTankSimulator::StartAt`): its clock, its parts' install times and its day's tally. It then runs in step with the others.
- **Buying is one step.** `FAquariaSimulation::Buy` needs the charged tank to be registered, and a new one is not. So `BuyTank` validates the new state, checks the charge names it and the funds cover it, then registers it and spends, all or nothing. The room spawns the actor (`AssignSpawnedTankId`) unstarted before paying, destroys it if the purchase is refused, and starts it once paid; it then acquires the state like a placed tank. A room-spawned actor never builds a fresh state of its own.
- **Saves list the bought aquariums (version 16), and a load reconciles them.**
  - A load first checks that the room can set the save's bought aquariums up. If not (no room tank, a format it does not sell or whose data is broken, a placed tank's id, an aquarium of this session in another place or format), nothing is loaded.
  - After the state is applied, the load takes away the aquariums bought after the save, their state with them, and sets up the missing ones. A save is never a way to keep an aquarium while getting its coins back.
- **One aquarium is in view; switching is cheap.**
  - Page Down and Page Up step through the room's aquariums, the Tanks panel's View turns to one, and the tank chip names the one in view.
  - Switching leaves construction mode, which works in one aquarium.
  - A load that takes away the aquarium in view turns the camera to the room's own.
- **A broken format does not stop the room.** Catalog problems warn the room's own aquarium, which runs; a format whose data does not validate is not sold.
- **A bought aquarium's empty-setup notes are logged, not warned.** "No heater" and "No light" describe the aquarium the player bought, not a content mistake. A room-spawned tank logs its setup warnings at Log level; they are still listed in the debug overlay.
- **The room's controller binding works without a local player.** In UE 5.8, `IsLocalController` is false for a controller with no local player and no net driver, as in a test world. So the controller binds the room's `OnRoomChanged` before its local-only input setup.
- **Simplifications** (labelled in `SIMULATION_MODEL.md` §7.16 and §8): aquariums arrive at once, filled and running; the room has three fixed places; a bought aquarium cannot be sold, moved or emptied; pay is flat per aquarium.

### Completed
- **`AquariaSim`:**
  - `FAquariaCareTally::StockedSeconds` and `IsStocked`, and the care day's `StockedSeconds`.
  - `AquariaEconomy::TallyStep` scoring only stocked steps (and the rest of a day with a death), `GetIncome` paying the stocked share, `SharesReputation` and `GetReputationWeight`, by which the host weights the reputation's move.
  - `FAquariaTankSimulator::StartAt`, `FAquariaSimulation::BuyTank`.
- **`Aquaria`:**
  - `UAquariaTankFormatDefinition` and `UAquariaTankFormatCatalog`, with validation.
  - The setup's `TankFormat` and `TankFormatCatalog`, checked by setup validation and the unlock checks. The HUD's unlock announcements include formats (`AquariaUnlockView::Gather`).
  - `AquariaRoom` (the places) and `UAquariaRoomSubsystem` (the room's own tank, offers, `FindSoldFormat`, buying, spawning, `CheckLoad` and `ApplyLoad`).
  - `UAquariaSimulationSubsystem::BuyTank` and `RemoveUnownedTank`; `AAquariaTankActor::AssignSpawnedTankId`.
  - Save version 16 (`stocked_seconds`, `bought_tanks`, `CheckBoughtTanks`, the migration), and the save subsystem saving the bought aquariums, reconciling them on load and writing the per-tank load notes after the room's.
  - The finance panel shows a day without fish as "No fish", not scored, and explains that an empty aquarium costs nothing to keep.
  - `AquariaRoomView`; the HUD's Tanks panel, tank chip, Tanks toolbar button and the panel cycle (species, then tanks); the `ViewTank` and confirmed `BuyTank` actions; `AAquariaHUD::BuyTank` and `ViewTank`.
  - The controller's `FocusTank` and `CycleTank`, Page Down and Page Up (`FAquariaInputSet::NextTank`, `PreviousTank`), and the refocus on `OnRoomChanged`. The filter view's `EstablishedMaturity` is shared with the room view.
- **Content:** `Data/tank_formats.json` (four formats); `tank_setup.json` schema 2. `ImportContent.py` imports the formats and catalog into `/Game/Aquaria/Data/Tanks/` and sets the startup aquarium's format and catalog.
- **11 new automation tests (266 in all):**

  | Area | New tests |
  |---|---|
  | Stocked time and buying a tank in the simulation (`Aquaria.Sim.Economy.StockedTime`, `.BuyTank`) | 2 |
  | Formats imported and validated (`Aquaria.Content.ImportedTankFormatsMatchJson`, `.TankFormatValidation`) | 2 |
  | The room's places (`Aquaria.Room.Layout`) | 1 |
  | Buying, saving and loading in the game; broken formats and room-spawned tanks with no state (`Aquaria.World.Room.BuyingTanks`, `.SaveAndLoad`, `.BrokenFormatsAndOrphanedTanks`) | 3 |
  | The Tanks panel's view and widget (`Aquaria.UI.RoomView`, `Aquaria.UI.Hud.TanksPanel`) | 2 |
  | Buying, viewing and switching from the HUD, and refocusing after a load (`Aquaria.World.Room.ViewingAndBuyingFromTheHud`) | 1 |

  Existing tests now also cover the bought aquariums in saves (`Aquaria.Save.*`), stocked days in the finance panel (`Aquaria.UI.Panels.*`), the new keys (`Aquaria.UI.InputBindings`) and the panel cycle (`Aquaria.World.HudPanelsAndPicking`).
- **Docs:**
  - `SIMULATION_MODEL.md`: the stocked rule (§7.10), `BuyTank` (§6), a new §7.16, the simplifications, the plan (M23 done; Phases 6–7 next) and the tests.
  - `TECHNICAL_ARCHITECTURE.md`: the formats, the room, the data flow, save version 16 and its load, and bought aquariums' ids.

**Balancing note.** Pay is flat per aquarium (60 coins at full care) and does not grow with size. A small aquarium is therefore the cheapest way to more income: a Nano 45 with a heater and a basic light costs about 155 coins before fish. Prices are placeholders, and scaling pay with stocking or volume is left for playtests.

### Review
An independent review read the M23 changes; it did not build or run anything. It found these sound:
- **`StartAt`.** It moves every time the state holds (media, equipment, plants, dead fish), opens the tally on the room's day and clears the streaks, in line with `TallyStep`'s midnight. The tally and streak checks still hold.
- **Buying in the core.** `FAquariaSimulation::BuyTank` refuses before anything changes, and registers and spends only once the funds cover the price.
- **Ids and spawning.** Every id of a new tank derives from its new random id. `AssignSpawnedTankId` runs between the deferred spawn and `FinishSpawning`.
- **Lifetimes.** The HUD and the controller unbind `OnRoomChanged` in `EndPlay`. The camera, the construction component and the room hold weak pointers. The camera turns to the room's own aquarium when a load takes the one in view away.
- **Saves.**
  - `CheckLoad` and `CheckBoughtTanks` run before anything changes. `ApplyLoad` removes before it adds, so places can change hands.
  - The save's funds undo a later purchase. No sequence of saves, purchases and loads duplicates an aquarium or its coins.
  - The 15→16 migration keeps old scores.
- **The rest.** `AquariaSim` still uses only Core and CoreUObject, and nothing new logs every frame.

Its findings:
- **Medium, confirmed and fixed: a wipe-out barely moved the reputation or the pay.**
  - Only steps ending with living fish were scored. A day whose fish all died at 00:30 counted as 30 minutes, moving the reputation by about −0.19 instead of about −9. Deaths in a day's first step counted for nothing.
  - A day with a death is now scored to its end, with an empty tank's fish scoring 0 (`Aquaria.Sim.Economy.StockedTime`).
- **Medium, confirmed and fixed: a tank stocked for minutes halved every other tank's reputation move.**
  - Each tank that held fish that day took 1/N, however briefly. One fish put into a new aquarium at 23:58 halved the room tank's move, a way to soften bad care.
  - Each move is now weighted by stocked time (`AquariaEconomy::GetReputationWeight`): the longest stocked share among the days closing together over the sum of their shares. A sharing tank whose day closes in another step counts as a whole day.
  - Two tanks kept all day still take ½ each, and a 2-minute tank counts for almost nothing (`Aquaria.Sim.Economy.StockedTime`).
- **Low, confirmed and fixed: a spawn failing after payment kept the coins and left no aquarium.**
  - The room now spawns the actor, unstarted, before anything is paid, destroys it if the purchase is refused and starts it once paid.
  - A bought aquarium that then does not run is reported as such by the HUD, not as "its new filter running".
  - The header said null meant nothing was bought, and the architecture doc that `RemoveUnownedTank` handled a failed spawn; both are corrected.
  - No automated test makes the spawn or the purchase fail after the offer is checked: neither can fail in a test world once the offer passes. The order was checked by reading.
- **Low, confirmed and fixed: a saved record differing from the session's only in place or format destroyed the loaded state.**
  - `ApplyLoad` compared whole records, so it destroyed the actor (its state with it) and spawned a new one, which built a fresh state at game time 0.
  - Records are now matched by id, and `CheckLoad` refuses a save that puts an aquarium of this session in another place or format.
  - An actor the room spawns never builds a fresh state: with none in the simulation it does not run (`Aquaria.World.Room.SaveAndLoad`, `.BrokenFormatsAndOrphanedTanks`).
- **Low, confirmed and fixed: `StartAt`'s result was ignored.** A time it refuses now refuses the purchase. This cannot happen in play, where the room's clock is always valid.
- **Low, confirmed and fixed: one broken format in the catalog stopped the room's own aquarium.** Catalog problems are now setup warnings. A format whose data does not validate is not offered (`EAquariaTankOffer::Invalid`), bought or loaded (`FindSoldFormat`; `Aquaria.World.Room.BrokenFormatsAndOrphanedTanks`).
- **Low, confirmed and fixed: the load notes contradicted the room's.** The simulation noted a bought aquarium the room then set up as waiting for a tank, and one it took away as keeping its state. The save subsystem now writes those per-tank notes after the room's, leaving out the aquariums the room set up or took away (`Aquaria.World.Room.SaveAndLoad`).
- **Low, plausible, fixed: the Tanks panel told aquariums apart by their running ids.** Two bought aquariums that do not run both have none, so View could turn to the wrong one. The panel and `ViewTank` now use the stable ids.
- **Low, plausible, fixed: the panel counted the free places from the spawned actors,** so a bought aquarium with no actor would make it disagree with the room. It now counts the room's records (`Aquaria.UI.RoomView`).
- **Not changed: the room uses two UI helpers** (`AquariaPriceView::MakeCharge` and `ShortOfCoins`, `AquariaUnlockView::Make`). The tank actor and the construction component have used them for their purchases since M18–M21. Moving the charge and unlock helpers out of `UI/` would touch every purchase and is left for later.
- **Not changed: the room's size and spacing are code constants** (`AquariaRoom::MaxBoughtTanks`, `TankGapCm`). They stay documented placeholders until the room itself becomes content.
- **Not verified by the review: whether a version 16 save without `bought_tanks` is refused.** `Aquaria.Save.*` already tests it ("bought_tanks: is missing.").

### Verification (executed on this machine)
- **Builds:** the editor target built with no warnings or errors before and after the review fixes; the game target built with none after them.
- **Full automation suite:**
  - **Before the review fixes:** 265 of 265 passed, with no declared test missing and no warnings logged.
  - **After the review fixes:** 266 of 266 passed, the new `Aquaria.World.Room.BrokenFormatsAndOrphanedTanks` included, with nothing missing and no warnings.
  - **On the final code** (the HUD's message for a bought aquarium that does not run came last): **266 of 266 passed**. One test, `Aquaria.Scenario.SliceTankTannins`, logged a warning: the editor's own connectivity check (`LogHttp`, a request to google.com) timed out. It is not the game's.
  - The fixes' tests were not re-run with the fixes undone.
- **Import:** `ImportContent.py` ran twice after the JSON was final, and twice more after the review fixes. All 54 `.uasset` and `.umap` files hashed the same after each run (the new format assets, the catalog, and the map with the startup aquarium's format), and again after the final suite run.
- **Not verified:** anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The bought aquariums' places are tested through their transforms, and the Tanks panel through its texts and buttons, not on screen.
- **Pay is flat per aquarium,** so a small one is the cheapest way to more income. The prices are placeholders, to balance in playtests.
- **The room is code, not content:** three places, 80 cm apart (`AquariaRoom::MaxBoughtTanks`, `TankGapCm`).
- **A bought aquarium cannot be sold, moved or emptied.**
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M22: Installing and removing equipment (Phase 5)

### Decisions
- **One part of each kind, and always one filter.** The game installs a heater, light, air pump or feeder only into a tank that has none of that kind. The tank's layouts draw only the first part of a kind (the panels would list a card for each). A tank that has one swaps it instead, as before. The simulation itself does not limit the count, so several heaters remain possible later.
- **A filter is never installed or removed.** Every tank keeps its one filter, which carries the bacteria, and swaps it for another model (M14). The core refuses to remove a filter, and the tank actor refuses to add one.
- **Installs reuse the swap's purchase.** An install goes through `BuySwap`, like a swap: the lock is checked first, then the model's `price_coins`, charged as one purchase named after the model. It also passes the same fit checks.
- **A new part comes set to its model's content defaults.** These are the heater's setpoint, the light's timer, the feeder's times and portion, and the air pump's mode. They existed in the content since M12–M15; installs are their first use.
  - **A new air pump runs while the lights are off.** This is its content default, giving oxygen at night and leaving the CO2 for the plants by day. Both catalog pumps changed from `off` to `lights_off`, which changes no starting tank: the slice's pump is set by its setup.
  - **Beside an air-driven filter, a new pump runs all the time.** Without it the sponge filter would stop by day.
- **A new feeder comes full and switched off.** The player checks its times and switches it on, so an unwanted feeding never surprises them.
- **Removing is confirmed, final and refunds nothing.** The remove button asks for a confirmation, and its tooltip says what the tank loses: the heat, the light, the air or the feeder (with its hopper food). There is no inventory to keep a part in, and no sale.
- **Removing the only air pump beside a sponge filter is allowed.** The filter stops. The tooltip warns of this first, and the existing sponge-filter warning follows.
- **No save change (version 15).** A tank saves the parts it has, so a removed part stays removed after a load. An old save's "take the setup's part" flags apply only to saves from before each kind existed.
- **Simplifications** (labelled in `SIMULATION_MODEL.md` §7.15 and §8): parts go in at once with no placing or wiring, a removed part is gone, and a tank holds one of each kind.

### Completed
- **`AquariaSim`:**
  - `FAquariaTankSimulator::RemoveEquipment`, which refuses a filter.
  - `FAquariaSimulation::InstallTankHeater`, `InstallTankLight`, `InstallTankAirPump`, `InstallTankFeeder` (through `InstallTankPart`, which tries the install on a copy and validates it) and `RemoveTankEquipment`. The air-driven filters' air is worked out again after each.
- **`Aquaria`:**
  - The subsystem's `InstallHeater`, `InstallLight`, `InstallAirPump`, `InstallFeeder` and `RemoveEquipment`, each telling the tank's listeners.
  - The tank actor's `InstallEquipment` and `RemoveEquipment`, with their refusals.
  - The equipment panel's view: install offers for each kind the tank lacks (`GetHeaterInstalls`, `GetLightInstalls`, `GetAirPumpInstalls`, `GetFeederInstalls`), a new pump's mode (`GetNewAirPumpMode`), each card's `RemoveTip`, and texts for no air pump and no feeder.
  - The HUD widget's `InstallEquipment` and `RemoveEquipment` actions (the kind in the action key), the install buttons under each kind's title, and a confirmed remove button on each card. The Air and Feeding titles are always shown now.
  - `AAquariaHUD::InstallEquipment` and `RemoveEquipment`, with feedback saying how the part was set or what follows its removal.
- **Content:** both air pumps' `default_mode` is now `lights_off`; the JSON's notes describe installs. The import changes the two air pump assets and nothing else.
- **5 new automation tests:**

  | Area | New tests |
  |---|---|
  | Installing and removing in the simulation; the air-driven filter following its pump and the light (`Aquaria.Sim.Equipment.InstallAndRemove`, `.AirFollows`) | 2 |
  | The panel's install offers and remove tips (`Aquaria.UI.Panels.EquipmentInstall`) | 1 |
  | The widget's install and remove buttons (`Aquaria.UI.Hud.EquipmentInstallAndRemove`) | 1 |
  | Installing and removing in the game: charges, refusals, a locked model, the drawn parts, save and load (`Aquaria.World.InstallingEquipment`) | 1 |

  `Aquaria.Content.ImportedEquipmentMatchesJson` already checks the air pumps' default mode against the JSON.
- **Docs:**
  - `SIMULATION_MODEL.md`: the install and remove actions in §6, a new §7.15 with the prices, the simplifications, the plan (M22 done, M23 next) and the tests.
  - `TECHNICAL_ARCHITECTURE.md`: the core's installs, the subsystem's, the tank actor's and the panels'.

### Review
An independent review read the M22 changes; it did not build or run anything. It found these sound:
- **Charges.** A purchase spends only after its action succeeds, so nothing is charged twice. Every refusal (a kind the tank has, a model not offered, the fit, the lock, the funds) comes before or inside `BuySwap` and takes nothing.
- **Empty kinds.** Every use of a tank's first heater, light, air pump or feeder is guarded, in a loop or reached after the part was found. The layouts, fit checks, views and debug text handle a tank with none.
- **Drawing.** The tank redraws or clears a part when its model id changes to or from none, and resets the fish's obstacles. A removed light's lamp goes out and a removed pump's bubbles stop.
- **Saves.** The "take the setup's part" marks are set only by version-gated migrations, so a removed part stays removed.
- **The rest of the state.** Wear and feeder reports naming a removed part are tolerated. Hopper food is outside the nitrogen, energy is metered per step, and objectives key only on filters.
- **The air.** The air-driven filters' flow is redone with the host's tuning after both an install and a removal.
- **The widget.** The remove action's key holds the part's id, and the install buttons' enabled state matches the tank's own refusals.

Its findings:
- **Low to medium, confirmed and fixed: the advice for a sponge filter with no air pump said only to swap the filter.** Before M22 only a setup could make this state; now one removal does. The water panel (oxygen and pH) and the filter card now offer installing an air pump first, and the equipment panel's warning says to install one (`Aquaria.UI.Panels.*`, `Aquaria.World.InstallingEquipment`).
- **Low, confirmed and fixed: an install clamped an out-of-range model into use where a swap refuses it.** Each install now checks its model with the swap's check first (`Aquaria.Sim.Equipment.InstallAndRemove`: a light too bright, a pump with negative power, a feeder with no hopper).
- **Low, plausible, fixed: a tank still marked to take a kind from its setup offered installs that would always be refused.** Only an older save whose setup part failed to load leaves the mark. An install now clears it: the player's part replaces the setup's (`Aquaria.Sim.Equipment.InstallAndRemove`).
- **Low, confirmed and fixed: in a tank with no light on, a new night-set pump's text promised oxygen at night and CO2 for the plants by day.** Such a pump runs all the time, and its tooltip and the HUD now say so (`Aquaria.UI.Panels.EquipmentInstall`, dark and lit).
- **Nit, confirmed and fixed: removing the heater of a tank whose temperature is held fixed said the water would drift toward the room.** It now says the temperature is held. No automated test covers it: no test tank in a world holds its temperature fixed.
- **Nit, confirmed and fixed: removing the light said plants stop growing.** They also shrink, shedding leaves that rot into ammonia. The tip and the feedback now say so.
- **Low, plausible, not changed: an install validates the whole tank, so any unrelated invalid value would block every install,** with the reason only in the log. In the game a tank's state comes from a validated setup or a validated save, and each step corrects values gone negative or not a number. No case in play is known to reach it.
- **Docs, fixed:**
  - the pumps' old mode (`off`, not `always`);
  - the panels list a card per part (only the layouts draw one);
  - `MakeRemoveEquipment` carries the part's id, not the kind;
  - only a heater or an air stone is in the fish's way;
  - an unusable model is now refused, as the docs said.
- **Tests, partly addressed.** Added:
  - the sponge filter through the HUD: the pump's removal stopping it, the filter card's advice, an install offer that fits, and a new pump set to run all the time that starts it again;
  - an unaffordable install, in the panel and refused;
  - the widget test's comparison of an install with a removal (it compared two installs), and Remove armed again for another part.

  Not added:
  - a check that the air is redone with a host's own tuning: it matters only with clogged media, and the review traced the call;
  - an aquascape item blocking an install after a removal: the fit checks are the swaps', tested since M12–M15.

### Verification (executed on this machine)
- **Builds:** the editor target built with no warnings or errors before and after the review fixes; the game target built with none after them.
- **Full automation suite:**
  - **Before the review fixes:** 255 of 255 passed, with no declared test missing and no warnings logged.
  - **After the review fixes:** **255 of 255 passed**, again with nothing missing and no warnings.
  - The fixes' tests were not re-run with the fixes undone.
- **Import:** `ImportContent.py` ran twice after the JSON was final.
  - The first run changed the two air pump assets (their default mode) and nothing else; the other 47 of the 49 `.uasset` and `.umap` files hashed as at M21.
  - The second run changed nothing.
  - The files were unchanged again after the final suite run.
- **Not verified:** anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The install and remove buttons are tested through their widgets' texts and enabled states, and the parts through the tank's mesh components, not on screen.
- **The store is minimal.** It sells one part of a kind for the tank in view, with no inventory, resale or moving a part between tanks.
- **The prices are unbalanced placeholders,** shared with swaps.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M21: Buying and rehoming fish (Phase 5)

### Decisions
- **The plan is revised.** The original M21, "content and purchasing", was too large for one reviewable slice. It is now split:
  - **M21:** buying and rehoming fish, the purchase the encyclopedia was built for;
  - **M22:** adding and removing equipment (an equipment store);
  - **M23:** tank sizes and formats;
  - then Phases 6 and 7 as planned.
- **Fish are bought from the Species panel.** A picked species' card offers one fish and, for a schooling species short of its group, the number that completes it. Each species has a price per fish (`price_coins` in `Data/species.json`, placeholders from 3 to 15 coins). A purchase is one charge ("Neon tetra x 6").
- **The purchase refuses, not just the button.** `AAquariaTankActor::BuyFish` checks everything itself, through the same `BuySwap` as the equipment swaps. It refuses:
  - a species the tank does not offer;
  - a locked species;
  - more fish than the tank has room for;
  - a price the funds do not cover.
- **A tank holds at most 64 fish, the dead counted until taken out** (`AquariaFishLimits::MaxFishPerTank`). The simulation, the fish school and the panels share this hard limit. It bounds the school's work per frame and its fixed array.
- **Stocking is guidance, never a block.** The panels judge a tank by a rule of thumb: adult length against 0.67 cm per litre, comfortable to 80% and crowded to 100%. A buy that would overstock the tank, or a species whose water or tankmates would not suit it, asks for confirmation and says why. The simulation never reads the rule: the water carries the consequences.
- **Rehoming is free and final, for a healthy fish.** A living fish at 80% health or more leaves for good, with no coins back. A sick fish cannot go, so a dying one cannot be moved out to spare the day its death. The ammonia it was about to excrete goes into the water, so the nitrogen balances with no ledger entry.
- **Bought fish swim at once.** They join the running school where they are, without a restart. A rehomed fish keeps its place in the school, hidden, because pellets refer to fish by index. When the school runs out of places, the tank starts it again with every fish.
- **Every offered species has values and a body.** The tank gives the simulation, and its school, the catalog's species as well as the stocked ones, so any fish bought has health rules and a mesh.
- **No save change (version 15).** Bought fish are saved like any other fish, and rehomed ones are simply gone.
- **Simplifications** (labelled in `SIMULATION_MODEL.md` §7.14 and §8): fish arrive at once, adult, healthy and half hungry, with no acclimation, quarantine or disease. They are bought only for the tank in view. The stocking rule ignores shape, filtration, plants and zones.

### Completed
- **`AquariaSim`:**
  - `AquariaFishLimits::MaxFishPerTank`.
  - `AquariaStocking`: length, capacity, load, band and room.
  - `FAquariaSimTuning::StockingCapacityCmPerL`, validated.
  - `FAquariaTankSimulator::RemoveFish`.
  - `FAquariaSimulation::AddTankFish` and `RemoveTankFish`.
- **`Aquaria`:**
  - `UAquariaSpeciesDefinition::PriceCoins`, validated, imported and checked by `ImportContent.py`.
  - The subsystem's `AddTankFish` and `RemoveTankFish`, each telling the tank's listeners.
  - The tank actor's `GetKnownSpecies`, `FindOfferedSpecies`, `BuyFish` and `RehomeFish`. The school is synced, and started again when full.
  - `UAquariaFishSchoolComponent::SyncWithTank` adds the fish the tank gained.
  - The encyclopedia's buy buttons, price line and stocking fact (`FAquariaSpeciesBuyView`, `NoRoomReason`), with the funds as an input.
  - The fish card's rehome flag.
  - The HUD widget's `BuyFish` and `RehomeFish` actions, with a `Count` in the action key, and its Buy section and Rehome button.
  - `AAquariaHUD::BuyFish` and `RehomeFish`.
- **Content:** a price for each of the six species (table in `SIMULATION_MODEL.md` §7.14). The import changes the six species assets and nothing else.
- **5 new automation tests:**

  | Area | New tests |
  |---|---|
  | Adding and rehoming fish in the simulation; the stocking rule (`Aquaria.Sim.Stocking.BuyAndRehome`, `.Load`) | 2 |
  | The encyclopedia's buy buttons and stocking fact; the fish card's rehome (`Aquaria.UI.Panels.EncyclopediaBuy`, `.FishRehome`) | 2 |
  | Buying and rehoming in the game: charges, refusals, the school, save and load, a full tank (`Aquaria.World.BuyingFish`) | 1 |

  Existing tests now also cover:
  - the buy and rehome buttons and their confirmations in the widget (`Aquaria.UI.Hud.SpeciesPanel`, `.WidgetShowsStateAndRoutesActions`);
  - the stocking note in the encyclopedia (`Aquaria.UI.Panels.Encyclopedia`);
  - the imported prices and an invalid price (`Aquaria.Content.ImportedAssetsMatchJson`, `.DefinitionValidation`).
- **Docs:**
  - `SIMULATION_MODEL.md`: the fish actions in §6, a new §7.14 Buying fish with prices and the slice tank's stocking, the simplifications, the revised plan and the tests.
  - `TECHNICAL_ARCHITECTURE.md`: stocking in the core, the tank's purchase and the school's sync, the panels and the species prices.

### Review
An independent review read the M21 changes; it did not build or run anything. It found these sound:
- **Rehoming's nitrogen and alkalinity.** They match excretion in a step and a death, and the ledger needs no entry.
- **`AddTankFish`.** It adds all of the fish or none, its ids are unique across the world, and the room counts the dead.
- **The school's sync.**
  - Its instance indices stay aligned, and the pellets' fish indices are unchanged.
  - It finds species by id.
  - After a normal restart the school holds at most 64 fish.
- **Purchases and the HUD.**
  - Purchases are gated by `BuySwap`, which checks the lock before the price.
  - `Count` is in the action key, and the tooltip is in the button's structure key.
- **Edge cases:** a count below one; no water; a group already complete; no catalog; a dead fish's id; a free species.
- **The larger species table** changes no judgement.

Its findings:
- **Medium, confirmed and fixed: rehoming spared a dying fish's death.**
  - **Problem:** rehoming a fish about to die kept its death off the day's care and its body from rotting. Rehoming every failing fish was always the best move.
  - **Fix:** only a fish at 80% health or more can be rehomed (`FishRehomeMinHealth`). The core refuses the others, the tank says why, and the fish card's button is disabled with the reason.
  - **Tests:** `Aquaria.Sim.Stocking.BuyAndRehome`, `Aquaria.UI.Panels.FishRehome`, `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions` and `Aquaria.World.BuyingFish`.
- **Low, confirmed and fixed: a tank with more than 64 living fish restarted its school every step.** Only an edited save can hold that many. The tank now restarts the school only when hidden places can be freed. Not covered by automation: no save the game makes reaches it.
- **Low, plausible, fixed: a buy's confirmation carried over to another tank in view.** Its action key names no tank. The HUD state now carries the tank's id, and the widget cancels a pending confirmation when it changes (`Aquaria.UI.Hud.SpeciesPanel`).
- **Doc, fixed:** `SetSpecies`' description now says the catalog's species are sent too.
- **Nit, docs fixed, behaviour kept: an overstocked tank's species all read "Unsuitable".** One more fish would overstock it, so the badge counts the stocking. Only the buy tooltip judges the species apart from it, and the docs now say so.
- **Nit, fixed: two separate 64-fish constants.** The setup's limit now uses the shared one.
- **Nit, fixed: a vague refusal for a total over the limit.** A count times a valid price could pass the most one purchase may cost, and the refusal did not say why. The tank and the buy button now say so (`Aquaria.UI.Panels.EncyclopediaBuy`).
- **Nit, fixed: a fish named from its species id.** The rehome message could use the id of a stocked species missing from the catalog. It now looks among every species the tank knows.
- **Tests, partly addressed:** `Aquaria.World.BuyingFish` now also rehomes a sick and a dead fish. Not added:
  - a purchase for a tank that is not running;
  - a check of where a bought fish swims.

### Verification (executed on this machine)
- **Builds:** the editor and game targets built with no warnings or errors, both before and after the review fixes.
- **Full automation suite:**
  - **Before the review fixes:** 250 of 250 passed, with no declared test missing and no warnings logged.
  - **After the review fixes:** **250 of 250 passed**, again with nothing missing and no warnings.
  - The fixes' tests were not re-run with the fixes undone.
- **Import:** `ImportContent.py` ran twice after the JSON was final.
  - The first run changed the six species assets (their prices) and nothing else; the other 43 of the 49 `.uasset` and `.umap` files hashed as at M20.
  - The second run changed nothing.
  - The files were unchanged again after the final suite run.
- **Not verified:** anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The buy and rehome buttons are tested through their widgets' texts and enabled states, and the bought fish through the school's state, not on screen.
- **A full school restarts.** A school full of rehomed fish's hidden places starts again when a fish is bought, and every fish is placed afresh, a visible jump. It needs 64 places, so it is rare.
- **A tank over 64 living fish** (only from an edited save) draws 64 and warns. No save the game makes can hold more, and the load does not cap them.
- **The shop is minimal.** It sells one fish or a group, for the tank in view only. There is no basket and no other quantity.
- **The prices are unbalanced placeholders.** Fish are cheap next to equipment, so stocking is limited by the water, not the coins.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M20: Unlocks and the species encyclopedia (Phase 5)

### Decisions
- **Unlocks are content rules the simulation only checks.** Every species, filter model, piece of equipment, filter medium and aquascape item has an `unlock` in its JSON: a reputation (`min_reputation`, 0–100) and objectives it needs (`objectives`, at most 8). The default, 0 and none, offers it from the start. `FAquariaUnlockRule` and `AquariaUnlocks` (in `AquariaSim`) check a rule against the progression. No code names any content.
- **A reputation counts once reached.** The progression keeps the highest reputation reached (`PeakReputation`, 20 in a new game). The host raises it after each step, after the day is paid and the objectives' rewards, so a reward unlocks in its own step. It never falls, and objectives stay complete, so an unlock is for good.
- **The purchase refuses, not just the button.** Each place that sells or places content checks its rule:
  - the tank's swaps of filters, heaters, lights, air pumps and feeders (`AAquariaTankActor::BuySwap`);
  - the HUD's media purchase. A medium of another kind must be unlocked; a fresh medium of the kind installed is always sold, so a tank can always renew its media;
  - construction mode, which will not take a locked item in hand.
- **Locked content is shown, never hidden.** Locked swaps, media and construction cards are greyed out and labelled "(locked)". Their tooltip starts with what is missing ("Unlocks at reputation 30 (your best so far: 22) and with the goal A steady week."). The best so far is rounded down, so it never reads as the reputation needed.
- **The encyclopedia is the Species panel.** It lists the tank's species catalog (new: `UAquariaSpeciesCatalog`, one per tank setup), locked or not, with filters for care level, temperament, swimming zone, size, "suits this tank" and "unlocked only". A picked species shows its care facts, habitat, notes, what unlocks it and how it would fare here. The fit uses the simulation's own rules: its temperature and pH ranges against the water now, harassment both ways with the fish living there (`FAquariaFishHealth::GetHarassment`), its group against the fish of its kind, and the water type.
- **New unlocks are announced once.** The feedback line names what a step unlocked ("Unlocked: Harlequin rasbora, Compact heater, 300 W and Lava rock."), after the day's or a goal's message of the same step, up to three names and a count. Loading a game, the first look and a change of the tank in view only note what is unlocked.
- **Starting content must be unlocked from the start.** A setup whose content needs an objective its catalog lacks is refused (it could never unlock). A setup with no objective catalog only warns: the objectives are the player's, and another tank's catalog may offer them. Starting content a new game has not unlocked, and a stocked species missing from the species catalog, are allowed with a warning.
- **Save version 15.** The progression saves `peak_reputation`. The 14→15 migration sets it to the reputation saved, or a new game's 20 if that is lower, so an old save re-locks content a reputation it had since lost had unlocked (labelled).
- **No text search.** A Slate panel that rebuilds on refresh would take the text box's focus while typing. The filters cover the UI spec's needs for now (see Known issues).
- **Simplifications** (labelled in `SIMULATION_MODEL.md` §7.13 and §8): one-way unlocks shared by every tank; nothing unlocks with coins or time alone; the fit judges the water and fish there now, not the load the species would add; every aquarium holds fresh water; a more pressing message can replace the announcement.

### Completed
- **`AquariaSim`:**
  - `AquariaUnlocks`: `FAquariaUnlockRule`, `IsUnlocked`, `NoteReputation`, rule validation.
  - `FAquariaProgressionState::PeakReputation`, raised in `RunSteps` and checked by progression validation.
- **`Aquaria`:**
  - An `Unlock` rule on species, filter model, equipment, medium and aquascape item definitions, validated with them.
  - `UAquariaSpeciesCatalog` (with `FindSpecies`) and the tank setup's `SpeciesCatalog`. The setup refuses unknown objectives in any offer's rule and warns about locked starting content.
  - Gating: `AAquariaTankActor::BuySwap`, the HUD's media purchase, `UAquariaConstructionComponent`.
  - `AquariaUnlockView`: lock texts, the offers a setup gathers, what is unlocked, the announcement.
  - Locked swaps and cards in the equipment, filtration and construction views and the HUD widget.
  - `AquariaEncyclopediaView` and the HUD's Species panel: toolbar button, Tab after Goals, selection and filters.
  - The HUD's announcement (`NoteUnlocks`).
  - The subsystem raises the peak reputation after a load.
  - Save version 15 with its migration.
  - `ImportContent.py` reads and checks each entry's `unlock` (fields, range, known objectives, none twice, at most 8) and makes the species catalog.
- **Content:**
  - Three new species (Harlequin rasbora, Otocinclus catfish, Kribensis) and two aquascape items (Lava rock, Amazon sword), all placeholders.
  - Unlock rules on ten offers (table in `SIMULATION_MODEL.md` §7.13).
  - The species catalog, set on the startup tank.
  - The import adds 6 assets (three species, two aquascape items, the species catalog). It changes the startup map, the scape catalog and the five definitions given rules, and nothing else.
- **10 new automation tests:**

  | Area | New tests |
  |---|---|
  | Unlock rules, the peak reputation and validation (`Aquaria.Sim.Unlocks.Rules`, `.Host`, `.Validation`) | 3 |
  | Lock texts, gathered offers and announcements; locked swaps, media and cards; the encyclopedia (`Aquaria.UI.Panels.Unlocks`, `.LockedOffers`, `.Encyclopedia`) | 3 |
  | The Species panel's widget (`Aquaria.UI.Hud.SpeciesPanel`) | 1 |
  | Unlocks in the game: refusals, panels, construction, announcement, save and load; the announcement with two tanks (`Aquaria.World.Unlocks`, `.UnlocksWithTwoTanks`) | 2 |
  | Setup validation of unlock rules and species catalogs (`Aquaria.Content.SetupUnlocks`) | 1 |

  Existing tests now also cover:
  - the peak reputation's round trip and the v14 migration (`Aquaria.Save.*`);
  - the imported species catalog and unlock rules against the JSON (`Aquaria.Content.*`);
  - locked swaps and cards greyed out in the widget (`Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions`, `.ConstructionPanels`);
  - Tab reaching the Species panel (`Aquaria.World.*`);
  - when each of the slice's offers unlocks at a diligent player's pace (`Aquaria.Scenario.SliceTankObjectives`).
- **Docs:**
  - `SIMULATION_MODEL.md`: a new §7.13 Unlocks with the measured times, plus the simplifications, deferred items and tests.
  - `TECHNICAL_ARCHITECTURE.md`: unlocks in the core, the gating, the views, the species catalog and the save format (version 15).

### Review
An independent review read the M20 changes; it did not build or run anything. It found these sound:
- `AquariaSim` still on Core and CoreUObject only, with no content ids. The peak reputation only rises, is safe with non-numbers, and is raised after the day's pay and the rewards.
- The save's `peak_reputation`: written and read alike, the 14→15 migration, and validation that refuses no state the game can reach. The load raises the peak before the tanks are told.
- Every purchase path checking the rule before the price, and the HUD's structure signature covering the filter, selection, locks and badges.
- The encyclopedia's harassment both ways and its null handling; the announcement with one tank (never twice, never on a load or a change of tank in view); the import's checks.

Its findings:
- **Low, confirmed and fixed: a locked aquascape item stayed in hand after a load.** Construction mode checked the lock only when an item was taken in hand. Load a game that had not unlocked the item in hand, and each click still placed one. A load now puts a locked item in hand away, saying why, and placing re-checks the lock (`IsLocked`). `Aquaria.World.Unlocks` covers it.
- **Low, confirmed and fixed: with two tanks, the announcement could be lost.** The HUD noted unlocks in every tank's step call, against the tank in view. When another tank's call came first, it announced there, and the tank in view's day message then replaced it. The unlocks are now noted only in the tank in view's call. The new `Aquaria.World.UnlocksWithTwoTanks` fails without the fix (the feedback was the day message alone) and passes with it.
- **Low, latent, fixed: a filter swapped in brings its own media, unchecked.** A filter offered with media that unlock later than it would bring them early, and fresh ones of the kind installed are always sold. No current content does this. Setup validation now warns about such a filter (`Aquaria.Content.SetupUnlocks`).
- **Low, confirmed and fixed: a setup with no objective catalog was refused.** Every offer that needed an objective was an error. But the objectives are the player's, so another tank's catalog may offer them. Without a catalog it is now a warning (`Aquaria.Content.SetupUnlocks`).
- **Nit, fixed:** the log said the 14→15 migration sets the peak to the reputation saved. It is that reputation, or 20 if that is lower.
- **Nit, kept:** the encyclopedia marks a tankmate Danger at exactly the harm threshold (`>=`), where health loss starts only above it. The fish panel and the simulation's harm cause use the same `>=`, and the tuning's validation already keeps `FishTankmateStressMax` within 0..1, so clamping it would change nothing.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, both before and after the review fixes.
- Full automation suite:
  - **Before the review fixes:** 242 of 244 passed. The two imported-species swim tests expected every species in `species.json` to be drawn. Three species are now offered to buy, not stocked, so the tests now count the stocked species. Both then passed.
  - **After the review fixes:** **245 of 245 passed**, with no declared test missing and no warnings logged.
  - `Aquaria.World.UnlocksWithTwoTanks` was also run with the HUD fix undone. It failed as expected: the feedback was the day message alone.
- `ImportContent.py` ran twice after the JSON was final. Neither run changed anything: all 49 `.uasset` and `.umap` files hashed the same before, between and after. An earlier run in this milestone had added the 6 new assets and changed the 7 listed under Content. The files were unchanged again after the final suite run.
- `Aquaria.Scenario.SliceTankObjectives` measured the unlock times in `SIMULATION_MODEL.md` §7.13.
- Not verified: anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The Species panel and the locked offers are tested through their widgets' texts and enabled states, not on screen.
- **The encyclopedia lacks parts of the UI spec:** text search, species artwork and a freshwater/saltwater filter (every aquarium is fresh water so far).
- **The announcement can be replaced.** A more pressing message later in the same step replaces it; the panels still show what is unlocked.
- **The rules are unbalanced placeholders.** The kept slice passes reputation 30 on day 2, so five offers open together then; the objective-gated ones follow over nine days. They will be tuned with purchasing (M21).
- **An old save (version 14) re-locks** content that a reputation it had since lost had unlocked.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M19: Objectives (Phase 5)

### Decisions
- **Objectives are content with generic conditions.** Each objective (`Data/objectives.json`) has a kind and that kind's values; the simulation checks the kind (`AquariaObjectives`, in `AquariaSim`). There are eight kinds:
  - steady water, a cycled filter, a kept school, a planted community and clear water, each held for some hours;
  - a clogged filter cleaned gently;
  - days of good care in a row;
  - a reputation.

  No objective has code of its own. Content adds objectives without touching C++.
- **Held means without a break.** A held condition adds each step's length while it is met at the step's end, and any miss restarts it from 0. Care days count the tank's closed days: one below the minimum care restarts the count.
- **The player completes, a tank progresses.** Completion is recorded once for the player (`FAquariaProgressionState`, with the tank, time and day). Each tank keeps its own streaks toward the open objectives. An objective opens when the objectives it requires are complete. The catalog refuses unknown requirements and cycles. An objective opened during a step's pass counts from the next step, so neither the catalog's order nor the tanks' changes the result (after the review).
- **Rewards pay once.** Coins (whole, up to the wallet's bound) are recorded as a Reward transaction under the objective's label. Reputation (within 0–100) then drifts with care like the rest of it.
- **Steps, then days, then objectives.** The host checks objectives after each step and after that step's days are paid, so a care-days objective sees the day that just closed.
- **The panel shows the simulation's own check.** The Goals panel shows each open objective's conditions from `AquariaObjectives::Check`, the call that completes it, so "met" in the panel is what counts. A value short of its target is rounded away from it, so it never reads as met. The panel takes the objectives' words from the catalog the subsystem received, not from the tank in view (after the review). The economy and objectives share `FAquariaWaterAssessment::AssessTank`, which judges the water as the water panel does.
- **A gentle clean keeps every medium's bacteria.** "A gentle clean" judges the weakest of the cleaned filter's media that hold bacteria, so a sponge rinsed under the tap or replaced loses the goal even when the rings keep most of the filter's bacteria (after the review). Swapping the clogged filter for another model counts as cleaning it, because the swap carries the bacteria over (a labelled simplification).
- **Save version 14.** The 13→14 migration gives an old save no completed objectives and each tank no streaks: objectives count from the load on. The specs are not saved; the tanks send their catalog's when they start.
- **The reputation goal was raised from 45 to 90.** The slice scenario showed that reputation, which follows care, passes 45 within days. A goal of 45 that opens after the steady week (day 9) was therefore met the moment it opened. At 90 it completes on day 10, a day after it opens.
- **Simplifications** (labelled in `SIMULATION_MODEL.md` §8): fixed, one-off objectives shared by every tank; checks at each step's end; the best schooling species counts; one clogged filter watched at a time; English panel texts until localization.

### Completed
- **`AquariaSim`:**
  - `AquariaObjectiveState.h`: specs, kinds, streaks, completions, progression.
  - `AquariaObjectives`: checks, streaks, completion and rewards, the tank's pass, validation.
  - `FAquariaSimulation`: `SetObjectives` (refuses an invalid set), `GetObjectives`, `Progression`, and the pass in `RunSteps`. Step reports list completions.
  - Tanks hold `ObjectiveStreaks`, checked by state validation.
  - `FAquariaWaterAssessment::AssessTank`, now shared with the economy.
- **`Aquaria`:**
  - `UAquariaObjectiveDefinition` and `UAquariaObjectiveCatalog`, with validation and placeholder warnings.
  - The tank setup's `ObjectiveCatalog`, validated (a warning when missing).
  - The tank actor sends its catalog when it starts (`SendObjectives`).
  - The subsystem's `GetProgression`, `SetObjectives`, `SetObjectiveCatalog` (keeps the catalog for the objectives' words), `GetObjectives` and `GetObjectiveCatalog`. Progression is captured, validated and applied with the save.
  - Save version 14 with its migration.
  - `ImportContent.py` reads and checks `objectives.json` (each kind's fields exactly, integers where needed, the reward) and makes the assets and catalog.
  - `AquariaObjectivesView` (the panel's content).
  - The HUD: the Goals chip, toolbar button and panel; Tab reaches it after Finance; completions announced in the feedback line.
- **Content:** nine objectives and their catalog (`DA_ObjectiveCatalog_Slice`), set on the startup tank. The import adds the 10 assets and changes the startup map (the setup's catalog), nothing else.
- **10 new automation tests:**

  | Area | New tests |
  |---|---|
  | Objectives in the simulation (`Aquaria.Sim.Objectives.Conditions`, `.Streaks`, `.Complete`, `.Validation`, `.Host`) | 5 |
  | The Goals panel (`Aquaria.UI.Panels.Objectives`, `Aquaria.UI.Hud.GoalsPanel`) | 2 |
  | Objectives in the game: sent, completed, paid once, shown, saved and loaded (`Aquaria.World.Objectives`) | 1 |
  | The imported objectives against the JSON (`Aquaria.Content.ImportedObjectivesMatchJson`) | 1 |
  | The slice's objectives at a diligent player's pace (`Aquaria.Scenario.SliceTankObjectives`) | 1 |

  Existing tests now also cover:
  - the progression and streaks round trip, damaged files and the v13 migration (`Aquaria.Save.*`);
  - the startup tank's catalog (`Aquaria.Content.StartupMapHasConfiguredTank`).
- **Docs:**
  - `SIMULATION_MODEL.md`: a new §7.12 Objectives with the measured pace, plus the simplifications, deferred items and tests.
  - `TECHNICAL_ARCHITECTURE.md`: the objectives in the core, the subsystem, the tank, the HUD, the definitions and the save format (version 14).

### Review
An independent review read the M19 changes; it did not build or run anything. It found these sound:
- `AquariaSim` still on Core and CoreUObject only, with no content ids in its code;
- each objective paid once, its rewards clamped and NaN-safe, objectives stepped after the day is paid;
- the save's progression and streaks: written and read alike, the 13→14 migration, and validation bounds that refuse no state the game could reach;
- the set's cycle check, the import (every field, each kind's fields exactly, unchanged on a second run) and the view's null handling.

Its findings:
- **Bug, confirmed and fixed: "A gentle clean" completed after a harsh clean.** The bacteria condition used the whole filter's maturity, weighted by capacity. In the slice filter the rings hold 400 of 440 mg N/day, so a sponge rinsed under the tap (0.945) or replaced (0.909) still passed 0.5. It now judges the weakest medium that holds bacteria (`GetWeakestMediaMaturity`, a new condition part the panel names). `Aquaria.Sim.Objectives.Streaks` covers a tap rinse and a new sponge alone. Swapping the clogged filter also completed it; that is kept and labelled, since the swap carries the bacteria over.
- **Bug, confirmed and fixed: the Goals panel's progress bar did not move.** Its fill widths were not part of the panel's structure signature, so a refresh that changed only texts left the bar where it was drawn. The bar's whole percent is now part of the signature; `Aquaria.UI.Hud.GoalsPanel` checks that a longer hold rebuilds the panel.
- **Low, confirmed and fixed: rounding could show a target as reached.** A load of 20.4% read "20% loaded: clean it to 20% or less", clarity of 84.6% read "85% (needs 85%)" and a hold of 23.5 h read "Held 24 h of 24 h". Values short of their targets are now rounded away from them (`Aquaria.UI.Panels.Objectives` covers the load and the hold).
- **Low, confirmed and fixed: an objective opened during a pass counted that step, so the result depended on the catalog's order.** With the slice's order, "A week of good care" counted the first day; listed first, it would not have. `IsOpenInPass` now opens such an objective at the next step, and `Aquaria.Sim.Objectives.Host` checks the reverse order. The week of good care now completes at the end of day 8, and the scenario and §7.12 say so.
- **Plausible, fixed: the panel read the catalog of the tank in view.** With no tank in view it said no goals were set, and with tanks of different catalogs it could describe objectives the simulation was not checking. The subsystem now keeps the catalog the objectives came from (`SetObjectiveCatalog`, `GetObjectiveCatalog`), and the HUD reads it there.
- **Plausible, fixed: with no objectives set, every streak was dropped.** A level whose tanks failed to start would have erased saved progress. `StepTank` now does nothing without specs (`Aquaria.Sim.Objectives.Host`).
- **Plausible, kept:**
  - A goal message from one tank can be replaced by another tank's later message in the same step. Day messages have behaved the same since M17, the Goals panel lists every completion, and the slice has one tank.
  - With several filters, the watched filter is not named. The game draws and offers only the first filter.
- **Nits, fixed:** a reputation met within the check's tolerance is shown rounded; a cleaned filter seen while the game is paused says it is cleaned; the bar of a 0 h hold fills only when met.
- **Nit, kept:** the summary counts the goals the catalog offers, while the Done list also shows completions the catalog no longer has (by design, as the view's header says).

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors (the editor before and after the review fixes, the game after them).
- Full automation suite:
  - **Before the review fixes:** 230 of 235 passed. The new setup warning for a missing objective catalog failed four tests that expect a warning-free setup, and 18 more tests logged it. The panel-cycle test predated the Goals panel. The test fixtures now give their setups an empty catalog (so their tanks offer no objectives and no rewards move their coins), the imported-content swim tests take the imported catalog, and the cycle test expects Goals after Finance. A targeted run of those 9 tests passed with no warnings.
  - **After the review fixes:** a targeted run of the objectives' simulation, panel, HUD, world and scenario tests passed 9 of 9, then **235 of 235 passed**, with no declared test missing and no warnings logged.
- `ImportContent.py` ran twice after `objectives.json` was final. The first run added the 10 objective assets and changed the startup map (its setup's catalog), and nothing else. The second changed nothing: all 43 `.uasset` and `.umap` files hashed the same before and after it.
- `Aquaria.Scenario.SliceTankObjectives` measured the pace in `SIMULATION_MODEL.md` §7.12 after the review fixes.
- Not verified: anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The Goals chip and panel are tested through their widgets' texts, not on screen.
- **The targets, holds and rewards are unbalanced placeholders.** The scenario measures them against a diligent player only. With every objective done, the kept slice reaches the reputation cap within four weeks; unlocks (M20) will give reputation more to do.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — M18: Prices and spending (Phase 5)

### Decisions
- **Prices are content.** Whole coins on the definitions: `PriceCoins` and `ServiceCoins` on each equipment model and filter model, `PriceCoins` on each filter medium, and the equipment catalog's supplies (`FoodCoinsPerGram`, `BufferDoseCoins`). They are imported from the JSON (`price_coins`, `service_coins`, `supplies`) and validated (0 to a million). All are labelled placeholders (`SIMULATION_MODEL.md` §7.11).
- **What costs coins:**
  - a swap, at the new model's full price;
  - fresh media (a swap, or the Replace cleaning method), at the medium's price;
  - a service, at the model's `ServiceCoins`: a heater's replacement costs what the heater does, cleaning a feeder's drum is free;
  - feeder food, per gram, rounded up to whole coins;
  - a dose of buffer.
- **What stays free:** hand feeding, water changes, rinsing, trimming, scrubbing, removing dead fish, settings, and the aquascape until purchasing (M21).
- **Pay only for what happened.** `FAquariaSimulation::Buy` checks the charge and the funds, runs the action, and takes the coins only if it succeeded, recording the transaction at the tank's game time. There is no debt: what the funds do not cover is refused, with a message saying the price and the funds. A free action records nothing.
- **The panels price every paid button.** The price is on its label and in its tooltip, and a button the funds do not cover is greyed out, its tooltip saying the funds. The views take the economy as input, so they stay pure and tested without a world.
- **No save change.** Prices are read from the content when an action is paid, so saves (version 13) are unchanged.
- **Simplifications** (labelled in §8): fixed prices, no trade-in for a swapped-out part, and a part whose model the content does not have (an old save's) serviced free. Transaction labels stay English text until localization (as in M17).

### Completed
- **`AquariaSim`:** `IsValidPrice`, `FAquariaCharge`, `EAquariaPurchaseResult`, `IsValidCharge`, `CanAfford` and `Spend` (`AquariaEconomy`), and `FAquariaSimulation::Buy`.
- **`Aquaria`:**
  - Definitions: the prices and their validation; `UAquariaEquipmentCatalog::GetRefillCoins`.
  - `ImportContent.py`: the price fields, the required `supplies` object and its checks.
  - The subsystem's `Buy`, which broadcasts `OnTankChanged` after a paid purchase.
  - The tank actor: every swap is paid through `BuySwap` (refused with the reason when the funds fall short); `GetServiceCoins`.
  - The HUD: services, fresh media, media swaps, refills and buffer are paid; the feedback line says what was paid or why it was refused.
  - `FAquariaPriceView` and `AquariaPriceView` (the price texts and charges); the equipment, filtration and water views price their buttons against the funds (`AquariaWearView::ApplyServicePrice` for services); `SAquariaHud` greys out what the funds do not cover.
  - The finance panel's note now says what costs coins and what is free; the services' tooltips no longer say "Free for now".
- **Content:** prices for the 11 equipment models, 4 filters and 5 media, and the supplies (0.4 coins a gram of food, 3 a dose of buffer). The import changes those 21 assets and the catalog; nothing else.
- **4 new automation tests, 225 in total:**

  | Area | New tests |
  |---|---|
  | Spending and paying (`Aquaria.Sim.Economy.Spend`, `Aquaria.Sim.Economy.Buy`) | 2 |
  | The prices on the panels (`Aquaria.UI.Panels.Prices`) | 1 |
  | Every charge, refusal and free action in the game (`Aquaria.World.Spending`) | 1 |

  Existing tests now also cover:
  - unaffordable swaps, refills and services greyed out (`Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions`);
  - the prices' validation (`Aquaria.Content.DefinitionValidation`, `Aquaria.Content.EquipmentLives`);
  - the imported prices against the JSON: the filters' and media's in `Aquaria.Content.ImportedAssetsMatchJson`, the equipment's and the supplies in `Aquaria.Content.ImportedEquipmentMatchesJson`.
- **Docs:** `SIMULATION_MODEL.md` (a new §7.11 Spending, simplifications, deferred items, tests) and `TECHNICAL_ARCHITECTURE.md` (the economy's spending, the subsystem's and tank's paying, the price view, the definitions' prices).

### Review
An independent review read the M18 changes; it did not build or run anything. It found these sound:
- paying: the charge, the tank, the funds, the action, then the coins, in that order; nothing charged for an action that failed or twice for a swap (the HUD leaves the charge to the tank actor and only adds what was paid to its message); a free action recorded nothing;
- every price the panels show against what the HUD charges, for swaps, fresh media, media swaps, refills (the same missing food) and buffer;
- NaN-safe funds and prices, `GetRefillCoins`' rounding and bounds, the C++ validation and the import's checks, and every content value against §7.11;
- no save change needed (the codec already handles the spending kinds), and `AquariaSim` still on Core and CoreUObject only.

Its findings:
- **Bug, confirmed and fixed: a service could be charged at a different price than its button showed.** `GetServiceCoins` looked a heater, air pump or feeder up in the catalog only, while the panels also fall back to the setup's starting model. With a starting model outside the catalog (setup validation only warns about it), the button said "(40 coins)" and the service charged nothing. It now uses the panels' lookups; `Aquaria.World.Spending` checks a starting feeder outside the catalog against its card.
- **Nit, fixed: buffer at the KH limit.** With too few coins at the limit the player was told the price, not that a dose would add nothing, and any failure said the KH was at its limit. The HUD now checks the limit before any price, and other failures say the aquarium could not take it (new case in `Aquaria.World.Spending`). A dose below the limit that adds less than a full dose still costs its full price: labelled in `SIMULATION_MODEL.md` §8.
- **Doc nit, fixed:** this entry named the wrong test for the equipment's imported prices.
- **Nit, fixed:** a check in `Aquaria.World.Spending` ("at least a coin") could not fail; it now checks the food's price against the per-gram rounding.
- **Nit, kept: the tank actor includes the price wording (`UI/AquariaPriceView.h`).** The tank actor already words its swap refusals for the HUD ("Too long for this tank."), so it words the shortage the same way.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors (the editor before and after the review fixes, the game after them).
- Full automation suite:
  - **First run:** the editor crashed in `Aquaria.UI.Hud.WidgetShowsStateAndRoutesActions`, which builds its panel state by hand and had no label for the feeder's Refill button, so a button lookup returned null and was dereferenced. The test now sets the label, checks its lookups and covers the priced buttons.
  - **Before the review fixes:** **225 of 225 passed**. One warning was logged: the engine's own HTTP connectivity probe timing out in `Aquaria.Fish.School.DeadFishSinkRollAndStayContained` (no network check is ours).
  - **After the review fixes:** a targeted run of `Aquaria.Sim.Economy`, `Aquaria.World.Spending` and the other world tests it matched passed 12 of 12, then **225 of 225 passed**, with no declared test missing and no warnings logged.
- `ImportContent.py` ran twice. The first run changed the 21 priced assets (11 equipment models, 4 filters, 5 media and the equipment catalog) and nothing else. The second changed nothing: all 33 `.uasset` and `.umap` files hashed the same before and after it.
- Not verified: anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The priced buttons are tested through their widgets' texts and enabled state, not on screen.
- **The prices are unbalanced placeholders.** They are set against M17's placeholder income, not measured in play.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.

---

## 2026-12-06 — Fix: a fish wedged between obstacles and the sand

### What failed
`Aquaria.Content.ImportedSpeciesSwimInATank` failed in a full run in M8 and again in M17 (4.236% of fish-steps hard-corrected, against a 1% limit). The M17 failure logged its tank id, from which the school's randomness derives.

### Cause
- The failure reproduced exactly with that tank id: one corydoras was corrected on 1516 of its 1800 substeps.
- It sat on the sand in a pocket formed by:
  - the java fern's grown capsule, which reaches the sand and pushed it sideways and down;
  - the end of the driftwood, which pushed it the other way;
  - the sand below.
- Obstacle avoidance made its desire mostly "down", with a small sideways part pointing into the driftwood.
- Each substep, three things happened in turn:
  - it turned 1.5° towards that desire and swam into a surface;
  - the hard constraints pushed it back and removed most of its heading;
  - renormalising what was left of the heading undid the turn.
- So it never faced the open way out. Picking new targets did not help, because avoidance outweighed the pull of the target.
- It was also exactly on the sand, where the pitch limit (nose and tail clear of the sand) allows no pitch at all.

### Fix
- A fish touching a surface slides along it (`FAquariaFishSchoolSim::SlideAlongContacts`). "Touching" means within 0.25 cm of the glass, sand, water surface or an obstacle.
  - Its desire loses the part that points into the surfaces it touches, so it turns towards a way it can go.
  - Its move loses that part too, so it never swims into the surface. The hard constraints no longer strip its heading, and its turn builds up step by step.
  - Wedged where every way it wants leads into a surface, it turns to back out along the surfaces' normals.
- The pitch limit is unchanged.
- Each fish now counts its own hard corrections and its stuck retargets, for diagnostics.

### Tests
- The swim test now runs through `RunImportedSwim`, which can force the tank id. `Aquaria.Content.ImportedSpeciesSwimFixedTank` replays the failing id.
- The swim test also checks that no fish stays stuck: no fish may retarget more than twice in 15 s for making no progress. A wedged fish no longer shows as hard corrections, since it slides.
- With the slides switched off, the fixed-tank case fails both checks: 4.236% hard corrections, and one fish retargeting 4 times. With them on, it passes.
- 30 random tank ids gave 0 hard corrections, 0 reverts and at most 2 stuck retargets per run (a temporary sweep, since removed).

### Verification
- The editor and game targets build with no warnings.
- Full suite: 221 of 221 pass, the new fixed-tank case among them.
- The fish, content and aquascape tests (44) passed after the fix, before the full run.
- No content or import changed, so the import was not rerun.
- Nothing on screen is verified (no GPU machine). The slide changes how fish move along the glass and obstacles, so it needs a look on a GPU machine.

---

## 2026-12-06 — M17: Economy core (Phase 5, first milestone)

### Phase 5 plan
Phase 5 (progression and content; `ROADMAP_AND_ACCEPTANCE.md`, GDD §12–13, UI spec §6 and §8) is split into five milestones:
- **M17, economy core:** coins, reputation, daily income from care, the finance panel, save v13. Nothing costs coins yet.
- **M18, prices and spending:** prices in the content. The player pays for swaps, services, media, feeder refills and buffer. The panels show prices and refuse what the player cannot afford.
- **M19, objectives:** data-driven objectives with rewards.
- **M20, unlocks and a species encyclopedia:** gated by reputation and objectives.
- **M21, more content and purchasing:** species, plants, equipment, buying fish, adding and removing equipment, tank sizes.

### Decisions
- **Income rewards care, not stock.** Each step the host scores the tank as it stands. The water's chemistry band, as the water panel shows it, scores Good 1, Caution 0.5 and Danger 0. The living fish's mean of health × (1 − 0.5 × stress) is the fish score. A day's care is the average water score × the average fish score, less a quarter per fish that died that day. At midnight the day pays 60 coins × care × the share of the day it was kept × the reputation's multiplier (×0.5 to ×1.5). The values are labelled placeholders, to be balanced against prices in M18 (`SIMULATION_MODEL.md` §7.10).
- **Days turn at midnight.** The first day runs 09:00 to midnight (15 h) and pays its share. A step belongs to the day it started in. Only a step's part before midnight is tallied, so a long catch-up step cannot count more than its day holds.
- **Coins are whole.** A day's income is rounded when the day is paid, so the wallet never shows fractions. The wallet holds at most 10⁹.
- **One reputation for the player** (0–100, starting at 20). Each day it closes 15% of the gap to the day's care. Each of N tanks' days moves it by 1/N, so it follows the tanks' average care, not their number. Days that end at the same midnight are paid together, at the reputation before any of them (after the review).
- **The economy is the simulation's.** `FAquariaEconomyState` lives in `AquariaSim` beside the tanks (Core/CoreUObject only). Each tank's open day is saved with it (`FAquariaCareTally`), so a save mid-day keeps the day's tally. The panel's projections call the payout's own functions.
- **Save version 13.** The 12→13 migration gives an old save a new game's economy (500 coins, reputation 20) and each tank an empty tally of its current day.

### Completed
- **`AquariaSim`:**
  - `AquariaCareState.h` (`FAquariaCareTally`, `FAquariaCareDay`) and `AquariaEconomy.h/.cpp`: the values, the transaction kinds, `FAquariaEconomyState`, the scores, care, income, `TallyStep`, `PayDays` and `PayDay` (with the reputation's weight), the records and validation against the tank's time.
  - `AquariaUnits::DayNumber` and `DayEndSeconds`.
  - The tank's `Care` tally, validated with the tank. The step report's `CareDays`.
  - The host's `Economy` and `Guidance`. `RunSteps` steps every tank once per step, tallies, and pays each step's closed days together.
- **`Aquaria`:**
  - The subsystem's `GetEconomy`. The save captures and applies the economy, and save v13 has its migration.
  - `FAquariaFinanceView`: funds, reputation and its meaning, today's care with its factors and advice, earned so far and projected, the last days and transactions, and notes.
  - In the HUD:
    - a coins chip in the status strip that opens the panel;
    - a Finance toolbar button;
    - the finance panel, last in the Tab cycle;
    - a feedback line when a day ends.

    The HUD now gives its step messages least pressing first, so a feeding, a wear warning or a death stands over the day's pay.
- **Found and fixed while building:**
  - `TallyStep` capped a step only at a day's length, so a step running past midnight sampled time after it. It now samples only up to its own day's midnight (`Aquaria.Sim.Economy.TallyEdges`).
  - The day's pay replaced a feeder's missed-feeding message in the same step (`Aquaria.World.Feeder`). The messages are now ordered by importance.
- **10 new automation tests, 220 in total:**

  | Area | New tests |
  |---|---|
  | Scores, care and income, closing days, edge cases, paying, validation, the host (`Aquaria.Sim.Economy.*`) | 7 |
  | The finance panel's content (`Aquaria.UI.Panels.FinanceView`) | 1 |
  | The coins chip, button and panel widgets (`Aquaria.UI.Hud.FinancePanel`) | 1 |
  | A day paid in the game, the HUD, save and load (`Aquaria.World.Economy`) | 1 |

  Existing tests now also cover:
  - the economy and the tally in the save round trip;
  - the economy's refusals in the bad-file cases;
  - the 12→13 migration;
  - the finance panel in the Tab cycle.
- **Docs:**
  - `SIMULATION_MODEL.md`: the care state and the economy, game days, a new §7.10 with a balancing note, simplifications, deferred items and test coverage.
  - `TECHNICAL_ARCHITECTURE.md`: the economy in the class map, the finance view and panel, save version 13 and its migration.

### Review
An independent review read the M17 changes; it did not build or run anything. It found these sound:
- the day boundaries: no fixed step crosses midnight (day 1 is 900 steps, later days 1440), the step that ends at midnight closes its day, a long step is cut at its midnight, a stale tally is closed or dropped, and invalid inputs are ignored;
- the income, rounding, reputation and record arithmetic, and every figure in `SIMULATION_MODEL.md` §7.10;
- the save codec: every new field is written and read symmetrically, malformed fields are refused, the economy is validated before anything is applied, and the 12→13 migration gives a valid state;
- the panel's projection against the payout for one tank (day 1's 15 h included), the reputation tiers, whole-coin funds and the message order;
- the module rules (`AquariaSim` still uses Core and CoreUObject only).

Its findings, each confirmed in the code and fixed:
- **The economy judged the water against species with no fish left.** The tank's species table never drops a species, but the water panel rates the water only against species with living fish.
  - After the warmer species died out, the water panel said Good while the economy scored Caution or Danger, and the finance advice pointed at a water panel with nothing to fix.
  - `GetWaterScore` now counts only species with living fish (new case in `Aquaria.Sim.Economy.Scores`).
- **With two or more tanks, a day's pay depended on which tank was paid first.** The host stepped one tank through all its steps, then the next. The first tank paid at midnight moved the reputation before the second tank's income was worked out.
  - The host now steps every tank once before the next step. The days that close in a step are paid together (`PayDays`): each at the reputation before any of them, which then moves once by all of them, and the records are kept in tank id order.
  - New cases in `Aquaria.Sim.Economy.PayDay` and `Aquaria.Sim.Economy.HostPaysEachDay` check that either order gives the same reputation and that both days are paid at the starting reputation.
- **The reputation sentence looked only at the tank in view.** A well-kept tank in view said "rises" while a neglected one pulled the reputation down.
  - The sentence now averages every tank's care over the time each was kept (new case in `Aquaria.UI.Panels.FinanceView`).
- **A tally that did not fit its tank's time loaded.** On day 1 at 10:00, a full day's samples would have paid 42 coins instead of at most 26, and a tally of day 9 would have paid "Day 9's care" at the next step.
  - `ValidateTally` now takes the tank's game time:
    - the tally's day may not be after the tank's;
    - it may not hold more than its day has (15 h on day 1), nor, on the tank's own day, more than has passed.
  - New cases in `Aquaria.Sim.Economy.Validation` and `Aquaria.Save.Codec.RejectsBadFiles` cover these.
- **"Earned so far today" could go down.** A death lowers the day's care, so the amount was never banked. The panel now says "Today so far is worth N".
- **The deaths count could overflow.** A hand-edited count near the 32-bit limit wrapped round on the next death. It now stops at `MaxDeathsPerDay` (one million), and validation refuses more (new cases).

Nit, kept: transaction labels ("Day 3's care") are saved as English text in `AquariaSim`. The localization pass (Phase 6) will build them from the transaction's kind and subject.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, before and after the review fixes.
- Full automation suite:
  - **Before the review fixes:** 218 of 220 passed.
    - `Aquaria.World.Feeder` failed: the day's pay had replaced a missed feeding's message. Fixed (Completed).
    - `Aquaria.Content.ImportedSpeciesSwimInATank` failed: the known flake (Known issues).
    - Both then passed on their own, together with `Aquaria.World.Economy`, `Aquaria.World.EquipmentWear` and `Aquaria.World.FishDeathAndRemoval` (5 of 5).
  - **After the review fixes:** **220 of 220 passed**, with no declared test missing and no warnings logged.
    - Before it, a targeted run of `Aquaria.Sim`, `Aquaria.Save`, `Aquaria.UI`, `Aquaria.World.Economy` and `Aquaria.World.HudPanelsAndPicking` passed 138 of 139. `Aquaria.Save.Codec.RejectsBadFiles` still expected the old wording of the tally's error. Its expectation was updated, a case for a tally ahead of its tank was added, and `Aquaria.Save` passed 4 of 4.
- `ImportContent.py` ran three times. All 33 `.uasset` and `.umap` files hashed the same after each run as before, and none differs from M16: M17 adds no content.
  - **Before the review fixes:** OK.
  - **First run after them:** the script logged `[AQUARIA] ImportContent OK` with no Python errors, and the log closed normally. Then the editor exited with an access violation (exit code -1073741819, 0xC0000005), so the runner reported a failure.
    - No crash report was written, so the cause is not recorded (Known issues).
    - The assets were unchanged.
  - **Second run after them:** OK, with exit code 0.
- Not verified: anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. The coins chip and the finance panel are tested through their widgets' texts and buttons, not on screen.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **`Aquaria.Content.ImportedSpeciesSwimInATank` failed again in a full run.**
  - In the first M17 full run, 4.2% of fish-steps were hard-corrected against a 1% limit. It passed on its own and in the next full run.
  - The test logged the tank id (`5E41A5D84B45D5AAA252E5B5EB8196AF`) and where each fish ended up. M17 does not touch fish movement.
  - It is the next thing to reproduce and fix. *(Fixed in the entry above.)*
- **The editor crashed once on exit after an import that succeeded** (exit code 0xC0000005, after its log closed, with no crash report). The import's assets were unchanged and the next run exited cleanly. If it recurs, run the editor under a debugger to catch the crash.
- **Economy scope:**
  - The values are placeholders.
  - Nothing costs coins yet (M18).
  - Income does not depend on the number or species of fish, or on the aquascape (M19, M21).
  - Energy is metered but not billed.

---

## 2026-12-06 — M16: Equipment wear and faults (Phase 4, final milestone)

### Decisions
- **Wear is deterministic.** A part's condition falls from 1 (new) to 0 (failed) over its model's life, counted in use. There are no random faults, so the panels can say how long each part has left and the player can plan maintenance. Random faults can come later if playtests want surprises (Phase 5).
- **What wears, and how it is counted:**

  | Part | Counted in | Worn | Failed | Service (free until Phase 5) |
  |---|---|---|---|---|
  | A filter's own pump | hours running, up to twice as fast while its mechanical media are clogged | less flow: 1 − 0.4 × (1 − condition)² | no flow, so no filtration; it still draws power | Service pump: a new impeller; the media and bacteria are untouched |
  | Heater | hours switched on, heating or resting | works fully | fails off: no heat, no power | Replace heater: a new one, set the same |
  | Air pump | hours running | less air, on the same curve | runs and draws power but pushes no air (no gas exchange, no lift through a sponge filter) | New diaphragm |
  | Feeder's drum | feedings given | works fully | jams: misses its feedings until cleaned | Clean drum |

  A sponge filter has no pump of its own: its air pump wears instead. Lights and filter media do not wear.
- **Placeholder lives** (`Data/filter_models.json`, `Data/equipment.json`): the canister's pump 2160 h (90 days running all day), the internal and hang-on-back filters' 1440 h (60 days), heaters and air pumps 1440 h (60 days in constant use), the compact feeder 120 feedings and the large one 180 (60 and 90 days at two a day). They are far shorter than real equipment's, so maintenance comes up within a game's first months; they are to be tuned with the economy.
- **The flow loss shows late** (squared): 90% of the flow at half condition, 77.5% at the service point (25%), 60% just before failure.
- **The service point is 25% condition** (`AquariaWear::ServiceSoonCondition`). Below it, the card is Caution and the HUD says once that the part is wearing out; at 0 the card and panel are Danger and the HUD says it failed and where to service it. A part at 99% or better is as new: no service is offered (`AquariaWearView::AsNewCondition`).
- **Wear runs after the step's processes** (step 7b), so the step used each part as it was at its start; feeders wear with each feeding. A step's wear events are reported in `FAquariaStepReport::WearEvents`.
- **The panels explain failures where the water shows them**: the water panel's temperature, oxygen, pH and ammonia explanations name a failed heater, air pump or filter pump as the cause and the action.
- **Save version 12** stores each part's life and condition. The 11→12 migration loads every part as new with no life, marked `lives_from_models`; the tank then gives each part its model's life from the catalog (a model no longer offered gives none, so that part does not wear).

### Completed
- **`AquariaSim`:**
  - Lives and conditions on the filter, heater, air pump and feeder specs and states; `AquariaWear` (shared values, `GetWornPumpFactor`) and `AquariaEquipmentWear` (rates, days left, `ApplyWear`, `WearFeeder`).
  - The worn flow and air in filtration and gas exchange; a failed heater's thermostat; a jammed feeder's missed feedings (`bJammed`).
  - `ServiceEquipment`, `FindEquipmentKind`, and the host's `ServiceTankEquipment` and `TakeEquipmentLives`.
  - Validation and sanitizing of lives and conditions.
- **`Aquaria`:**
  - The lives in the definitions' validation, the importer and the JSON.
  - The subsystem's `ServiceEquipment` and `TakeEquipmentLives`; the tank actor's `TakeLivesFromModelsIfNeeded`.
  - `FAquariaWearView` and a condition row with a service button on the filter card and on each heater, air pump and feeder card.
  - The cards' statuses, the panels' warnings and bands, and the water panel's explanations for worn and failed parts.
  - The HUD's service action with its refusals and feedback, and the step's wear events in the feedback line.
  - Save v12 and its migration.
- **Found and fixed while building:**
  - A feeder's life was rounded before it was clamped, so a huge value could overflow; it is now clamped first.
  - "About 89 days" for a 90-day life: rounding in 1 ÷ (24 ÷ 2160). The days-left text now allows a millionth of a day.
  - The feeder card's record said "missed 2 while the hopper was empty". A jammed drum also misses, so it now says "missed 2".
- **8 new automation tests, 210 in total:**

  | Area | New tests |
  |---|---|
  | Rates, the step's wear and failures, services, validation (`Aquaria.Sim.Wear.*`) | 4 |
  | The host's service and lives (`Aquaria.Sim.Host.Wear`) | 1 |
  | The lives' validation (`Aquaria.Content.EquipmentLives`) | 1 |
  | The cards' condition rows, warnings and the water panel's explanations (`Aquaria.UI.Panels.EquipmentWear`) | 1 |
  | Wear in the world: the HUD's feedback, services, refusals, a version 11 save (`Aquaria.World.EquipmentWear`) | 1 |

  Existing tests now also cover the lives against the JSON, the HUD widget's service buttons, the save round trip and the 11→12 migration, and the filter tests' worn flow.
- **Docs:**
  - `SIMULATION_MODEL.md`: the wear state, step 7b, the worn flow, the service action, a new §7.9 with a balancing note, simplifications, deferred items and test coverage.
  - `TECHNICAL_ARCHITECTURE.md`: the simulation, the actor, the HUD, the views, the content and save version 12.
- **Phase 4 is complete.** Its acceptance asks that equipment has meaningful trade-offs and persistence. The trade-offs: the filter types (flow, power, gas exchange, air drive), the heater sizes against the room, the light's day against algae, the air pump's modes, the feeder's convenience against overfeeding, and now each part's upkeep. Persistence: every piece of equipment's state and condition is saved and migrated.

### Review
An independent review read the M16 changes; it did not build or run anything. It found no correctness bugs in the simulation core. It found these sound:
- the wear per step (with the clogged pump's extra wear), which parts wear when, and the events: each fires once as a part passes the service point or fails, and a failed part reports nothing more;
- what failure does (no flow, no air, a heater fails off and draws nothing, a jammed drum's missed feedings), and that a sponge filter's air is not worn twice;
- the divisions and bounds, the lives copied on install and swap, validation against sanitizing, the save round trip and the 11→12 migration (a model no longer in the catalog gives no life);
- the HUD's refusals and its failure-first feedback, the docs' figures, and the module rules (`AquariaSim` still uses Core and CoreUObject only).

Its findings, each confirmed in the code and fixed:
- **The water panel did not name a worn-out air pump beside a filter with its own pump.** Only a sponge filter's advice did.
  - With a canister at full flow and the only air pump failed, low oxygen advised "Restore filter flow", and acid water advised "keep species that suit softer water".
  - The oxygen explanation now says the diaphragm is worn through, and the oxygen and pH actions ask for a new diaphragm (new cases in `Aquaria.UI.Panels.EquipmentWear`).
- **A failed heater the player had switched off got "Switch the heater on"** as the temperature action. That would do nothing.
  - The failure now counts whether the heater is on or off: "Replace the failed heater and switch it on" (new cases).
- **A jammed feeder still got warnings about its hopper and overfeeding**, though it drops nothing. They are now left out while it is jammed (new case).
- **A jammed feeder that was switched off was Danger on its card but not on the panel.** A failed heater or air pump that is switched off already made the panel Danger.
  - It is now a warning ("clean it before you switch the feeder on") and the panel's Danger (new case).
- **The HUD's message after a service promised a switched-off part would work again** ("the filter flows again", "it heats again").
  - The messages for a switched-off part now say it is as new and to switch it on. For an air pump set to Off, they say to choose a mode (new world case).
- **A pump that failed showed its old flow until the next step.** The filter card said "Pump broken" beside a flow, and a pause or save could catch it.
  - The step now sets a failed pump's filter flow, or the air-driven filters' share of the air, to 0 at once, as a service restores it at once (new cases in `Aquaria.Sim.Wear.Step`).
- **Docs:**
  - "Wear is not drawn": a failed air pump's stone already gives no bubbles. The docs now say so.
  - "`TakeEquipmentLives` refuses an unknown tank with a warning": it did so silently. It now logs the warning (`Aquaria.Sim.Host.Wear` expects it).
  - "A condition that is not a number counts as new" was not true where failure is read: `HasFailed` treated it as failed. It now counts as new everywhere, as the step's correction makes it (new case in `Aquaria.Sim.Wear.Rates`).

Nits, decided:
- **Fixed:**
  - An air pump swap's "(this pump: N L/h)" now uses what the worn pump pushes.
  - A failed air pump in the lights-off mode now says it is resting by day.
- **Kept:** the HUD's jammed-feeder message counts missed feedings across all of a tank's feeders. The game shows only the first feeder.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **210 of 210 passed** three times, with no declared test missing: twice before the review fixes and once after.
  - The second run before the fixes logged one warning, in `Aquaria.Fish.School.DeadFishSinkRollAndStayContained`. It came from the engine's own internet check (an HTTP request to google.com timed out), not from the game. The run after the fixes logged no warnings.
  - The review fixes added cases to existing tests, not new tests. The targeted tests they touch (`Aquaria.Sim.Wear.*`, `Aquaria.Sim.Host.Wear`, `Aquaria.UI.Panels.*`, `Aquaria.UI.Hud.*`, `Aquaria.World.EquipmentWear`) also passed on their own: 26 of 26.
- Found and fixed while testing:
  - Two expectations in the first runs of the new wear tests were wrong, not the code: one about how a NaN condition is corrected, and one expecting the flow to follow a step's wear within that step. Both were corrected.
  - `Aquaria.UI.Panels.EquipmentViewFeeder` expected the old record text (Completed).
- `ImportContent.py` ran OK three times: twice before the review fixes, once after. All 33 `.uasset` and `.umap` files hashed the same after each run, so the import is idempotent.
  - Against M15, the 11 equipment and filter assets with a life changed (four heaters, two air pumps, two feeders, three filters with their own pump).
  - The sponge filter's asset (life 0, the default), the catalog and the startup map are byte-identical.
- Not verified: anything on screen, including a failed air pump's stone with no bubbles (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. Wear shows on screen only as a failed air pump's stone giving no bubbles. Every other part looks as it did.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **Wear scope:**
  - the lives are placeholders, and services are free until the economy (Phase 5);
  - no random faults, and no wear from heat, hard water or switching;
  - only a tank's first filter and feeder are shown and serviced in the game, though the simulation wears any number.

---

## 2026-12-06 — M15: Automatic feeder (Phase 4)

### Decisions
- **A feeding is the player's Feed at its hour.** The feeder adds no new process. Each switched-on feeder gives every feeding whose hour falls in the step's span of the clock, [start, end), dropping its portion (or what is left in the hopper) through the same `Feed()` the player uses. A tank fed by the feeder is identical, to the bit, to one fed the same portion by hand at that moment. A feeding is never given twice or skipped between steps, whatever the step's length.
- **The feeder's state** (`FAquariaFeederState`, in `AquariaSim`): its model's values (hopper capacity, portion range, most feedings a day), copied when installed; the food in the hopper; the portion; the feeding hours (rising, on the clock, at least 1 h apart, also around midnight); the switch; and a record of feedings given and missed and food dropped. Feeders share one id space with the tank's other equipment.
- **An empty hopper misses the feeding** and records it; the HUD says so and points at the refill. A switched-off feeder neither feeds nor counts misses.
- **Simplified** (labelled in `SIMULATION_MODEL.md` §8): the feeder runs on batteries that never run out, drops exactly its portion, never jams, and its food does not spoil. Refills are free until the economy (Phase 5). Jams and other faults are for M16.
- **Two placeholder models** (`Data/equipment.json`, values not tuned):

  | Model | Hopper | Portion | Feedings a day | Default | Drum |
  |---|---|---|---|---|---|
  | Compact feeder (the slice's) | 10 g | 50–600 mg | up to 4 | 300 mg at 11:00 and 18:00 | 5 × 9 cm |
  | Large feeder | 30 g | 100–1500 mg | up to 6 | 600 mg twice a day | 7 × 12 cm |

  The compact one holds 16 days of food at its default schedule, the large one 25 (arithmetic, not a run).
- **The slice starts with the compact feeder switched off and its hopper full**, so the tank behaves as in M14 until the player switches it on. Feeding by hand stays available.
- **Compact, secondary placement.**
  - The drum lies along the tank's width on the back rim, a quarter of the half width left of the middle, half over the water. The filter's pipes and the airline use the right.
  - An arm goes over the back glass and a leg clamps down behind it. It is out of the water, so fish and aquascape items ignore it.
  - Its food falls on the surface under the drum's opening, just in front of the back glass.
  - It must fit on the rim and keep 1 cm from the light bar, the filter, the heater's cable and the air pump's airline (`AquariaFeederLayout`). Swaps of the other equipment are refused if they would come within 1 cm of it.
- **Panel rules (gameplay):**
  - The equipment panel compares the feeder's daily food with what the fish eat in a day and warns above 125%.
  - The hopper is low below 3 days of food (a caution on the card), and below a day it is a warning.
  - The portion steps by 50 mg, on whole steps, so a step reaches the ends of the model's range.
  - "Add a feeding" picks the whole hour from 08:00 to 21:00 farthest from the others.
- **The water panel names the feeder.** While it feeds, the "feed less" advice says to lower its portion or remove a feeding. Where the advice is to stop feeding, it asks to switch the feeder off: feeding less by hand does nothing while the feeder keeps feeding.
- **Save version 11** stores each tank's feeders. The 10→11 migration marks the tank to take its setup's feeder on load.

### Completed
- **`AquariaSim`:**
  - `FAquariaFeederSpec` and `FAquariaFeederState`, with the tank's `Feeders`, `bFeedersFromSetup` and `FindFeeder`.
  - Step 0's `FeedFromFeeders`; `FAquariaStepReport::FeederFeedings` (fed or missed, with the feeding's result).
  - The tank actions (`InstallFeeder`, `SetFeederSchedule`, `SetFeederPortion`, `SetFeederPowered`, `RefillFeeder`, `ReplaceFeeder`) and the host's wrappers.
  - The schedule checks, validation of the loaded state, and sanitizing the hopper.
- **`Aquaria`:**
  - `UAquariaFeederDefinition` and the catalog's feeders.
  - The setup's `FeederModel` and `bFeederPowered`.
  - `AquariaFeederLayout`: where the drum and clamp go, the drop point, the fit and clearance checks.
  - The tank actor:
    - draws the feeder (at the start, after a load, on changes, in the construction layout);
    - shows each feeding as pellets under the drum;
    - checks and makes swaps (`CanFitFeeder`, `ReplaceFeeder`);
    - keeps the light, heater, filter and air pump swaps clear of the feeder.
  - The subsystem's feeder actions.
  - The equipment panel's feeder card: status, times, portion, hopper, record, swaps and warnings.
  - The HUD's actions, buttons and feedback, including fed and missed feedings.
  - The water panel's feeder-aware advice.
  - Save v11 and its migration; the importer, `equipment.json` and `tank_setup.json`.
- **Found and fixed while building:**
  - The feeder's clearance check treated the other equipment's flat-ended cylinders as capsules on one side only. It now measures each way and takes the larger gap, which is never more than the true gap.
  - The test setup now includes the feeder. A content test's narrow tank drops it, since the drum does not fit there.
- **10 new automation tests, 202 in total:**

  | Area | New tests |
  |---|---|
  | Schedules, feeding once at each hour, the hopper running out, feeding as the player does, the actions, validation (`Aquaria.Sim.Feeder.*`) | 6 |
  | The host's feeder actions (`Aquaria.Sim.Host.Feeders`) | 1 |
  | The definition, layout and fit (`Aquaria.Content.FeederLayoutAndFit`) | 1 |
  | The feeder card, its helpers and the water panel's advice (`Aquaria.UI.Panels.EquipmentViewFeeder`) | 1 |
  | The feeder in the world: drawn, feedings as pellets, a missed feeding, the HUD, swaps, saves, clearances (`Aquaria.World.Feeder`) | 1 |

  Existing tests now also cover the imported feeders and the catalog against the JSON, the slice's feeder, the HUD widget's feeder buttons, and the save round trip and 10→11 migration.
- **Docs:**
  - `SIMULATION_MODEL.md`: the feeder state, step 0, the feeder actions, a new §7.8 with a balancing note, simplifications, deferred items and test coverage.
  - `TECHNICAL_ARCHITECTURE.md`: the simulation, layout, actor, HUD, content and save version 11.

### Review
An independent review read the M15 changes; it did not build or run anything. It found no high-confidence correctness bugs. It found these sound:
- the clock span [start, end) (a step's end reckoned exactly as the next step's start), the day arithmetic over midnight and for steps longer than a day;
- the hopper (a short last portion, then misses), a switched-off feeder counting no misses, and the ledger (feedings through `Feed()`, hopper food outside the tank);
- the tank actions, the id space shared with the other equipment, and save v11 with its strict reading and 10→11 migration;
- the layout's clearance bound, all four reverse checks, and pellets kept in the food area;
- the HUD's actions, the panel's helpers, the Slate buttons, the importer, and the docs' arithmetic and test count.

Its findings, each confirmed in the code:
- **Feedings in a long step were given feeder by feeder, hour by hour** (fixed). A step holding several of a feeder's feedings ran each hour over every day before the next hour.
  - So in one two-day step with two portions in the hopper, both 11:00 feedings were given and both 18:00 missed.
  - The game's one-minute steps never hold two of one feeder's feedings, so only long steps showed it.
  - A step's feedings are now given in time order (`Aquaria.Sim.Feeder.HopperRunsOut` checks a two-day step).
- **The schedule check allowed a little rounding on the 1 h gap; the schedule builder did not** (fixed).
  - A schedule the check accepted, such as 08:00 and 08:59:59.8, lost its second feeding when a swap rebuilt it.
  - Both now use `FAquariaFeederSpec::FeedingGapToleranceHours` (new cases in `Aquaria.Sim.Feeder.Schedule`). The panel only offers whole hours.
- **"Now also feeds at 11:00: 300 mg a day in 1 feedings"** when a feeding was added to an empty schedule (fixed). That case now says "now feeds at 11:00: 300 mg a day." (new world case).
- **A version 10 save took the setup's feeder without checking it fits** (fixed).
  - The setup's feeder is checked against the setup's equipment, but a version 10 save may hold equipment swapped since (filter types came in M14).
  - Nothing collides on the slice tank. A narrower tank or new content could have loaded a feeder against an airline or a hang-on-back box.
  - The tank now checks it against the installed equipment and takes none, with a warning, when it does not fit. A new world case covers it: a 60 cm tank saved with the medium air pump swapped in.
- **A non-finite clock** reached an integer conversion in the feeding step (fixed: the step gives no feedings then). Loaded state is validated, so only a direct step on a broken state could reach it.
- **Changing the schedule mid-day can feed twice that day, or skip a feeding** (intended, now documented in `SIMULATION_MODEL.md` §6). A new schedule counts from the next step, as resetting a real feeder's clock does.

Nits, decided:
- **The HUD's portion feedback warned of overfeeding while the feeder was off** (fixed). It now warns only while the feeder feeds, as the panel does (new world case).
- **The debug overlay's last feeding** showed only hand feedings (fixed). It now also shows the latest feeding the feeder gave.
- **`TECHNICAL_ARCHITECTURE.md` listed `GetDailyRationMg` as new** (fixed). It dates from M2.
- **Kept as they are:**
  - The overfeeding check is per feeder, not summed over feeders. The game uses only a tank's first feeder (Known issues).
  - The water panel's "drops N a day" names the feeder's setting even when the hopper holds less: it is the setting the advice asks to lower.
  - `InstallFeeder` clamps its model's values without validating them, as the other `Install*` functions do. Setup validation and `ReplaceFeeder` validate.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **202 of 202 passed** before and after the review fixes, with no warnings, and no declared test was missing. The review fixes added cases to existing tests, not new tests.
- Found and fixed while testing:
  - The first full run (199 tests, before the last three were written) failed `Aquaria.Content.ImportedEquipmentMatchesJson`: it knew only heaters, lights and air pumps. It now checks the imported feeders and the catalog's feeders against the JSON.
  - A content test's narrow tank (21 cm) failed setup validation once the test setup included the feeder: its drum does not fit there. That test now has no feeder.
  - The feeder's clearance check was too strict beside flat ends (Completed).
  - In the world test, a 30 cm drum was refused for the filter's pipes, not the airline the case meant to test. It now uses 24 cm, which reaches only the airline.
- `ImportContent.py` ran OK three times: twice before the review fixes, once after. All 33 `.uasset` and `.umap` files hashed the same after each run, so the import is idempotent. Against M14, the two feeder assets are new and the equipment catalog (its feeders) and the startup map (the slice's feeder) changed; the rest are byte-identical.
- In the world test, a 100 mg feeding at 10:00 became 20 pellets of 5 mg, all within the food spread of the drum's drop point. The HUD said what was fed, and the panel counted it.
- Not verified: anything on screen, including the feeder's drum and clamp and pellets falling from it (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified**, including the feeder's drum and clamp and pellets falling under it. This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **Feeder scope:**
  - only a tank's first feeder is drawn and controlled in the game, though the simulation runs any number;
  - adding or removing a feeder is not offered yet (Phase 5, with purchasing);
  - the overfeeding warning judges each feeder alone, not all of a tank's together;
  - no jams, battery or spoilage (M16 faults may add some).

---

## 2026-12-06 — M14: Filter types (Phase 4)

### Phase 4 plan (revised)
- **M14** (this entry): more filter types, and swapping a tank's filter for another model.
- **M15:** an automatic feeder (split from M14, which the M11 plan paired with it).
- **M16:** equipment wear and faults (the M13 entry called this M15).
- Then Phases 5–7.

### Decisions
- **Four filter types, each a set of values and a placement.** They share one simulation; a type differs by its flow, power, media, how much its return stirs the surface and whether air drives it, not by separate hydraulics.

  | Model (`Data/filter_models.json`) | Type | Flow | Power | Rated | Surface | Media |
  |---|---|---|---|---|---|---|
  | Compact canister (the slice's) | canister | 700 L/h | 10 W | 250 L | 1.0 | coarse sponge, ceramic rings, carbon |
  | Compact internal filter | internal | 450 L/h | 6 W | 120 L | 1.2 | coarse sponge, carbon |
  | Hang-on-back filter | hang-on-back | 600 L/h | 7 W | 200 L | 2.0 | fine floss, ceramic rings, carbon |
  | Air-driven sponge filter | sponge | up to 300 L/h | none | 100 L | 0.5 | coarse sponge |

  All values are *placeholders*. The equipment catalog lists the four (`UAquariaEquipmentCatalog::Filters`); the slice still starts with the canister.
- **How a return stirs the surface is a model value** (`SurfaceAgitation`). The surface's gas exchange counts each filter's flow × its agitation, so a hang-on-back's waterfall brings in more oxygen and drives out more of the plants' CO2 than a canister's nozzle at the same flow, and a sponge filter's gentle return less. The same flow and media otherwise filter the same.
- **A sponge filter is driven by the air pump.** It has no pump or power of its own: its flow is min(its maximum, `AirLiftWaterPerAir` × the air it gets). The running air pumps' airflow is shared equally among the air-driven filters (one gang valve, simplified), every step and at once after a light or air pump action. Its airline goes into the top of its lift tube, so the air pump feeds no stone.
  - Without a running air pump it stands still, and so do its bacteria. The filter card says why it does not flow and what to do; the equipment panel warns while its pump is off, missing or on at night only.
  - When the pump drives a sponge filter, its card, the HUD's mode buttons and their feedback say what each mode does to the filter, and no advice suggests night-only air. The water panel's oxygen and pH advice asks for air all the time while the pump is off or runs at night only, and for more air when the air lifts less than half the filter's maximum.
  - Clogging is judged against the flow the filter's air allows, so a sponge filter on little air is told to get more air, not to be rinsed.
- **Swapping a filter keeps the tank cycled.** `ReplaceFilter` puts another model in the filter's place, keeping its id and switch, with a new pump and new media. The bacteria move with the biological media: each group's population is spread evenly over the new media that host bacteria, up to full maturity, and what does not fit is lost. What the old media held leaves through the ledger as maintenance. This is how aquarists change filters without a new cycle (moving media, or running the new filter beside the old); a swap to new media with no bacteria would restart the cycle with fish in the tank (`SIMULATION_MODEL.md` §7.7).
- **Compact, secondary placement for each type** (all at the back right, away from the heater on the left):
  - Internal: an upright body against the back glass, its top 2 cm under the surface, its outlet pointing forward, its cable up the glass, over the rim and down behind the tank.
  - Hang-on-back: the box behind the back glass, hanging on the rim; its intake tube comes over the rim down to a strainer; its waterfall lip reaches back over the rim, above the water.
  - Sponge: the sponge on the substrate, its lift tube rising just above the surface, an elbow under the surface pointing forward.
  - Fish swim around every part in the water, and aquascape items keep 1 cm from them. Each type has its own fit checks (deep enough water; room across and front to back; the box's height), naming the size needed; the canister keeps its stand and pipe checks.
- **The player swaps from the filtration panel.** The first filter's card lists the catalog's other filters, each with what it would do here (flow and power, or the air it would get; how mature its bacteria would start; whether it is small for the tank) or why it does not fit (greyed out). A swap asks for confirmation, since every medium goes. The tank refuses a model it does not offer, one that does not fit, and one an aquascape item stands in the way of, naming the item and which side.
- **Save version 10** stores each filter's surface agitation, air lift and current air. The 9→10 migration gives every filter a canister's values (1, 0, 0), so old saves behave as before.

### Completed
- **`AquariaSim`:**
  - `FAquariaFilterModelSpec` and `FAquariaFilterState` gain `SurfaceAgitation`, `AirLiftWaterPerAir` and (state) `DrivingAirLph`. The model and the loaded state are validated; a step sanitizes the current air, and the places that use the two model values guard against bad ones.
  - `GetAgitatingTurnoversPerHour` in the gas exchange; `UpdateAirDrivenFilters` in step 0 and after light and air actions; the air cap in `ComputeEffectiveFlowLph`.
  - `ReplaceFilter`, `PreviewFilterSwap` and the host's `ReplaceTankFilter`.
- **`Aquaria`:**
  - `EAquariaFilterType::Sponge`; the model's validation of agitation, air lift and the sponge rules; the catalog's filters.
  - `UAquariaFilterComponent`: layouts, run names and fit checks for the internal, hang-on-back and sponge types.
  - The air pump layout's airline into a sponge filter and its `FilterBody` check; the heater's and placement rules' messages name each type's runs.
  - The tank actor draws the installed model (not just the starting one), redraws on a swap, and checks and makes swaps (`CanFitFilter`, `ReplaceFilter`).
  - The subsystem's `ReplaceFilter`; the filtration panel's drive, surface and swap list; the HUD's swap action and buttons; the air pump card's and water panel's sponge-aware texts.
  - Setup validation: each type's fit checks, a sponge filter without running air, and a catalog that offers filters but not the starting one.
  - Save v10 and its migration; the importer reads the new fields and fills the catalog's filters.
- **10 new automation tests, 192 in total:**

  | Area | New tests |
  |---|---|
  | Surface agitation, the air-driven sponge filter, swapping a filter (`Aquaria.Sim.FilterTypes.*`) | 3 |
  | A swap keeps the cycle; a sponge filter on night-only air (`Aquaria.Sim.Scenario.FilterSwapKeepsTheCycle`) | 1 |
  | The host's filter swap (`Aquaria.Sim.Host.ReplaceFilter`) | 1 |
  | Each type's layout and fit checks (`Aquaria.Content.FilterTypeLayouts`, `Aquaria.Content.FilterTypeFits`) | 2 |
  | The filter card's types and swaps, and the sponge filter's advice (`Aquaria.UI.Panels.FilterTypesAndSwaps`, `Aquaria.UI.Panels.SpongeFilterAdvice`) | 2 |
  | Filter types in the world: drawn, swum around, the airline, refusals, the HUD, saves (`Aquaria.World.FilterTypes`) | 1 |

  Existing tests now also cover the model's new validation rules, the setup's new warnings, the air pump layout with a sponge filter and beside a hang-on-back, the imported filters and the catalog against the JSON, the HUD widget's filter swap buttons, and the save round trip and 9→10 migration.
- **Docs:** `SIMULATION_MODEL.md` (filter state, step 0, flow, gas exchange, ReplaceFilter, a new §7.7 with figures and a balancing note, simplifications, deferred items); `TECHNICAL_ARCHITECTURE.md` §11 (the types, the layouts, the tank actor, the panels, content and save versions 9 and 10, which it had not recorded).

### Review
An independent review read the M14 changes; it did not build or run anything. It found these sound:
- the air cap and the equal sharing of air, and the step order (step 0 gives the air before step 4 computes the flow);
- every light and air action refreshing the air, and `ReplaceFilter` too;
- `ReplaceFilter` validating before it changes anything, the ledger, the bacteria spread matching `PreviewFilterSwap`, and no energy or pump heat for a sponge filter;
- save v10, its strict reading and the 9→10 migration;
- the model and catalog validation, and the importer;
- the tank actor's redraws (start, load, construction, swap) and null-safety;
- the HUD's first-filter guard and confirmation key;
- the layouts staying inside the glass for the catalog's models, and the run names in messages;
- the log's decision table, test names and test count.

Its findings, each confirmed in the code and fixed:
- **Low sponge flow read as clogging.** The filter card and the water panel measured flow against the filter's maximum.
  - A sponge filter on the small air pump (90 of 300 L/h) showed "Flow reduced to 30%" as a caution, and the water panel advised rinsing mechanical media for low oxygen and low pH.
  - With night-only air, by day, the low-oxygen advice said to restore filter flow while the filter card said the pump runs only at night.
  - Now clogging and wear are judged against the flow the drive allows (`FAquariaFiltration::GetDrivenFlowLph`).
  - The card says a sponge filter runs on the air it gets.
  - The water panel names a sponge filter without air now, asks for air all the time while the pump is off or night-only (or for a filter with its own pump when there is no air pump), and asks for more air when the air lifts less than half the maximum.
  - New panel cases cover night-only air by day, the small pump and a clogged sponge.
- **The HUD's air pump modes ignored the sponge filter.** Switching off said the surface still trades gas through the filter's flow, and night mode was presented as the plants' choice. The feedback and the mode buttons' tips now say what each mode does to the filter it drives (new world case).
- **The airline was refused beside a hang-on-back's box it cleared.** The fit check treated the box as a capsule, whose rounded ends reach 6 cm past the drawn flat ends.
  - On tanks about 57–70 cm wide with the medium pump, this refused a swap and flagged setup validation, though the airline passed 1.1 cm or more from the box.
  - The check now measures to the flat ends (`AquariaAirPumpLayout::CylinderGapCm`). The content test checks 56 (refused), 57, 60 and 70 cm (clear) and the gap function itself.

Lower-confidence concerns, decided:
- **Air pump figures** (fixed).
  - The "trades gas about N% faster" figure kept the sponge filter's current flow in the "without air" case, so it doubled when the pump was off.
  - It now counts the filter's flow at the pump's air while it runs and none without it (`GetGasExchangePerHourAtAirflow`).
  - The card says how much water the pump lifts, and each air pump swap says what the other pump would lift.
- **Default tuning after light and air actions** (fixed). The tank's own actions refresh a sponge filter's flow with the default clogging terms. The host's actions now redo it with the host's tuning (new host case with a clogged sponge).
- **The air stone that comes back after a sponge filter** (fixed).
  - Swapping a sponge filter for one without an air lift gives the pump its stone back, but `CanFitFilter` did not check that stone against the glass, the heater or the aquascape.
  - It now does, as `CanFitAirPump` does, naming the cause (new world case: grass placed where the stone goes beside the sponge filter).
- **Bubbles in the lift tube** (fixed). They swayed up to 1.2 cm off the tube's axis, through a 1 cm tube; they now keep to the axis. The comment on where they start was corrected. Not verifiable on screen here.
- **Edge geometry** (partly).
  - The reviewer thought the outlet and elbow could reach the front glass at the minimum depth the checks accept. They cannot: both are flat-ended cylinders along the depth axis, so their radius does not reach forward.
  - But an outlet or lift tube wider than its body could reach past the side or back glass. Validation now refuses an internal filter's outlet or a sponge filter's lift tube wider than the body's radius (new validation cases).
- **Docs** (fixed). `SanitizeTank` did not touch the new fields: a step now sanitizes the current air, and the log says what is validated where. `SIMULATION_MODEL.md` named an internal helper instead of `UpdateAirDrivenFilters`. The log's advice line now matches the code.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, before and after the review fixes.
- Full automation suite: **192 of 192 passed** after the review fixes, with no warnings, and no declared test was missing.
  - Before the review, it passed 191 of 191 (`Aquaria.Sim.Host.ReplaceFilter`, written next, passed on its own run).
  - The new sanitizing case logs the expected correction warning, which the test now declares.
- Found and fixed while testing:
  - The world tests failed on the setup warning for a catalog that does not offer the starting filter: their catalogs offer no filters at all. A catalog with no filters offers no swaps, so it no longer warns.
  - The aquascape refusal named the intake's position even when an item blocked the return. `FindItemBlockingFilter` now reports the run it blocks, and the message names that run's side.
  - The air pump card and the water panel still suggested night-only air for a pump that drives a sponge filter. They became sponge-aware, and the review then widened this (above).
  - The hang-on-back's height check was off by a centimetre in the first test (27 against 28 cm). The test now checks it fits at 28 cm inside and fails at 27.
- `ImportContent.py` ran OK twice, before and after the review fixes. All 31 `.uasset` and `.umap` files hashed the same after each run, so the import is idempotent. Against M13, the three filter assets are new and the equipment catalog changed (its filters); the rest are byte-identical.
- Figures (`SIMULATION_MODEL.md` §7.7, from this run):
  - O2 after an hour from 4 mg/L in a dark 100 L tank: 4.72 mg/L at agitation 0.5, 5.17 at 1, 5.91 at 2.
  - Ammonia 12 h after 0.1 mg N/L with a mature sponge filter: 0.0251 mg N/L with the air pump running, 0.1000 with it off.
  - A stocked 200 L tank swapping its canister for a hang-on-back: peak ammonia / nitrite 0.009 / 0.009 mg N/L with the bacteria moved (0.006 / 0.006 before); 0.105 / 0.008 with new media only.
  - A sponge filter's tank, peak ammonia: 0.005 mg N/L with air all the time, 0.014 with air at night only.
- Not verified: anything on screen, including the internal, hang-on-back and sponge filter shapes, the recoloured filter, the airline into the lift tube and the bubbles (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified**, including the new filter shapes. This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **Filter scope:**
  - only a tank's first filter is drawn and swappable in the game, though the simulation runs any number; adding a second filter is not offered yet (Phase 5, with purchasing);
  - all types stand at the back right, so a swap can be refused by items placed there for another type;
  - no sump, moving-bed or specialist filters; no splash, noise or flow path through the media;
  - no wear or faults yet (M16).

---

## 2026-12-06 — M13: Lights and an air pump (Phase 4)

### Decisions
- **Lights are equipment, replacing M7's fixed schedule.** Each light has a power, an intensity (1 is the slice's light), a daily timer and a switch.
  - The tank's light level is the sum of its lit lights' intensities, clamped to 3. Plants and algae read it as before, so a slice on 10:00–20:00 at intensity 1 behaves as it did.
  - The timer runs over midnight when off is earlier; equal hours mean never, 0 to 24 all day.
  - A tank without a light is dark: plants and algae stop growing.
  - A light's heat goes to the room, not the water (simplification).
- **An air pump speeds the surface's gas exchange; it is not an oxygen source.** Gas exchange K gains `AirReaerationPerAirTurnover` (0.5) × airflow ÷ volume while it runs, which raises oxygen and drives out CO2.
  - Its mode is the player's choice: Off, Always, or At night (while the lights are off).
  - At night is the planted-tank choice: most of the night's oxygen gain, and more CO2 left for plants by day. Always gives the most oxygen but costs plants CO2.
  - It decides whether to run from the light level at the start of each step (a new step 0, which also meters the lights' and pumps' energy).
- **Equipment content.** `Data/equipment.json` adds three placeholder LED bars and two air pumps:

  | Model | Values |
  |---|---|
  | Basic LED bar | intensity 0.6, 12 W, 90 cm |
  | Planted LED bar | intensity 1.0, 20 W, 100 cm |
  | High-output LED bar | intensity 1.6, 36 W, 110 cm |
  | Small air pump | 60 L/h, 2 W, 4 cm stone |
  | Air pump, 150 L/h | 150 L/h, 4 W, 8 cm stone |

  The import makes `UAquariaLightDefinition` and `UAquariaAirPumpDefinition` assets in the equipment catalog. Installed equipment copies its model's values, and saves keep the copy.
  - The slice starts with the Planted LED bar on 10:00–20:00 and the 150 L/h air pump switched off, so the slice's water is as it was until the player uses it.
- **Compact and secondary placement.**
  - The light is a thin bar across the top of the tank, a little behind the middle, with a rect light under it. The rect light gives 300 cd per light level, a *placeholder* look that is not verified on screen.
  - The air stone lies on the substrate 3 cm in front of the back glass, right of the middle. Its airline climbs the back glass and goes over the rim, and the small pump body stands on the stand's shelf, left of the middle (the canister is at the right).
  - Fish swim around the stone and airline, and aquascape items keep 1 cm from them (`BlocksAirStone`).
  - The stone must fit inside the glass, 1 cm from the filter's pipes and the heater. The pump body must stand 1 cm from the canister, and a bar may not be longer than the tank is wide.
  - Bubbles rise above the stone while the pump runs.
- **The player controls them from the Equipment panel.**
  - Light: each end of the timer moves an hour earlier or later. A step is offered only if it gives the longer or shorter day it promises and leaves the light on some hours.
  - Light: switch off (with confirmation) or on, or swap for another light that fits. A swap keeps the id, timer and switch.
  - Air pump: choose Off, At night or Always. The mode in use is highlighted and not offered again.
  - Air pump: swap for another pump that fits. A swap keeps the id and mode.
  - Feedback gives the new day's length and, past 10 hours (`LongPhotoperiodHours`), says a long day feeds algae.
  - The HUD refuses hours off the clock, equal hours ("to darken it, switch it off"), an invalid mode and the mode already set.
  - The Heater chip became an Equipment chip, shown while any equipment needs attention.
  - Warnings: a light switched off, no light, a timer that never lights the tank, a long day, an air stone crowded by an item. Running the air pump all the time in a planted tank is a caution on its card, not a warning: a crowded or warm tank may need the oxygen by day.
- **Advice names the new levers.** The water panel's low-oxygen advice says to set the air pump to run (at night, or now when oxygen is dangerous), and its low-pH advice mentions night aeration. The algae panel's long-day driver and advice say to set the timer to 10 hours or less.
- **Save version 9** stores lights and air pumps. A version 8 save is marked to take its setup's light and air pump, which the tank installs on load.

### Completed
- **`AquariaSim`:**
  - Light and air pump specs and states (`AquariaEquipmentState.h`), with validation and sanitizing (`IsAirPumpMode`).
  - Step 0 (equipment energy and running), the air term in steps 5 and 6, and the report's fields.
  - Actions (`InstallLight`, `SetLightSchedule`, `SetLightPowered`, `ReplaceLight`, `InstallAirPump`, `SetAirPumpMode`, `ReplaceAirPump`) and queries (`GetLightLevelAt`, `GetLightHoursPerDay`, `GetRunningAirflowLph`, `GetGasExchangePerHour`).
  - The host's `SetLights`, `SetAirPumps` and actions.
  - The placeholder light schedule is removed; sim tests use a test light on the old schedule.
- **`Aquaria`:**
  - Light and air pump definitions and catalog lookups, with validation.
  - The setup's starting light and air pump, validated for values, fit and tank volume.
  - `AquariaLightLayout` and `AquariaAirPumpLayout`; the `BlocksAirStone` placement rule.
  - The tank actor's drawn bar, stone, airline, pump body, bubbles and rect light; setup equipment for old saves; `CanFitLight`, `CanFitAirPump`, `ReplaceLight`, `ReplaceAirPump` and `GetItemsCrowdingAirStone`.
  - The subsystem's actions.
  - `AquariaEquipmentView` light and air cards and warnings, the HUD's five new actions, the widget's buttons, and the water, algae and debug texts.
  - Save v9 and its migration.
  - The importer reads lights and air pumps, and the slice setup gets its light and air pump.
- **9 new automation tests, 182 in total:**

  | Area | New tests |
  |---|---|
  | Light and air pump actions, energy, gas exchange (`Aquaria.Sim.LightAir.*`) | 3 |
  | Air pump off, at night and always in a planted tank (`Aquaria.Sim.Scenario.AirPumpDayAndNight`) | 1 |
  | The host's light and air actions (`Aquaria.Sim.Host.LightsAndAirPumps`) | 1 |
  | The layouts (`Aquaria.Content.LightAndAirLayoutIsCompact`) | 1 |
  | The equipment panel's cards and the advice (`Aquaria.UI.Panels.EquipmentViewLightAndAir`, `Aquaria.UI.Panels.AdviceForLightAndAir`) | 2 |
  | Light and air in the world: drawn, lit, bubbles, fit, swaps, HUD actions, saves (`Aquaria.World.LightAndAir`) | 1 |

  Existing tests now also cover:
  - the setup's light and air pump and their validation;
  - the startup map's light and air pump against the JSON;
  - the equipment assets against the JSON;
  - the air stone's obstacles in the fish and aquascape tests;
  - the HUD widget's light and air buttons and the Equipment chip;
  - the save round trip and the v8→v9 migration.
- **Docs:**
  - `SIMULATION_MODEL.md`: units, state, §4 lights as equipment, step 0, the air term, light and air actions, a new §7.6 with figures and a balancing note, simplifications, deferred items and tests.
  - `TECHNICAL_ARCHITECTURE.md` §11: lights and air in the class map, the layouts, the tank actor, the panel and the content.

### Review
An independent review read the M13 changes; it did not build or run anything. It found these sound:
- the timer rule (plain, over midnight, equal hours, 0–24, NaN);
- the light level and its clamp;
- step 0, the air term in the oxygen and CO2 exchange, and the energy accounting;
- the removal of the old schedule from code and config;
- input guards, loaded-state validation, save v9 and the 8→9 migration;
- the host's id checks;
- the fit checks shared by setup validation, the tank and the layouts;
- swaps offered only where the tank can make them;
- the widget's routing, the no-equipment paths and event-driven updates;
- the importer.

It also checked the doc's exchange-rate figures, energy figures, clearances and test names against the code and data. Its findings, each confirmed in the code and fixed:
- **24:00 and 00:00 are the same hour, but the timer checks compared the numbers.**
  - From a 24:00–01:00 timer, the HUD accepted "Off at 00:00", and the widget offered it, leaving the light never on.
  - The HUD and widget now judge a timer by its lit hours (`AquariaEquipmentView::GetTimerHours`).
  - The widget offers a step only if it gives the longer or shorter day its tip promises. From a day 24 hours long, the "longer" steps had wrapped to a 1-hour day.
  - The card says "on all day" instead of "on at 00:00, off at 00:00".
  - Setup validation now warns about a timer that never lights the tank.
  - Switching on a light whose timer never lights it now says so.
  - New panel, widget, world and content cases.
- **The plant panel named "the dimmed light"** when a weaker light was the limit. It now says "a weak light (a brighter light helps: Equipment panel)"; tinted water still names the tint.
- **One air pump refusal text covered four causes.** The layout now reports which check failed (`GetFitProblems`): stone too long, the filter's pipes, the heater, or the canister. The tank names that cause.
- **Air pump card texts:**
  - A pump pushing no air said "Resting until the lights go off"; it now says it does nothing.
  - Running all the time counted as costing plants CO2 by day even in a tank with no light; it no longer does.
- **Docs:**
  - Unknown lights, air pumps and heaters return false; only an unknown tank is logged. The M12 heater text had the same error, now fixed too.
  - Light swaps check the bar's length only; a volume mismatch gets a note.
  - Plants and algae are step 3 (doc and code comment).
  - The architecture doc still listed the removed `IsLightOn`, and "heater chips".
  - Stale "0..1 of full light" comments and data notes; the tuning comment's 120 L/h example.
  - The brightness example comment.

Lower-confidence concerns, decided:
- **Default timer and mode on the definitions are unused.** They are now labelled, in the header and `equipment.json`, as for installing new equipment (Phase 5).
- **A heater swap did not check the air stone.** It now does, as setup validation does. The case cannot occur with the current catalog, so it is untested.
- **Duplicate ids within one tank across kinds passed load validation** (a pattern from M12). Filters, heaters, lights and air pumps now share one id space per tank (new validation case).
- **The redraw left bubbles drawn.** A redraw now clears them, and the next look update draws them at the current stone.
- **Running all the time in a planted tank was a permanent warning,** keeping the Equipment chip on for a legitimate choice. It is now a caution on the pump's card, saying to run it at night unless the fish need the oxygen by day; the chip stays quiet.
- **Not changed:** if the host refused the setup's equipment for an old save, the tank would draw equipment the simulation lacks. This mirrors the heater. A valid setup's ids derive from its tank id, so this happens only with a duplicate tank id, which is refused earlier.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, before and after the review fixes.
- Full automation suite: **182 of 182 passed** after the review fixes, and no declared test was missing.
  - One test logged a warning: the engine's internet check timed out (`LogHttp`, in `Aquaria.Fish.School.DeadFishSinkRollAndStayContained`), which is not from the project.
  - Before the fixes, it passed 182 of 182 with no warnings.
  - After the fixes, the first run failed 2: the host tests' expected warning counts. A heater or light given its tank's filter id now logs twice: once for the id space the tank's equipment shares, and once for the id in use. The counts were updated.
- Found and fixed while testing:
  - The scenario's first assertions expected the night mode's lowest oxygen to equal the always-on mode's within 0.1 mg/L. Night gains 0.50 mg/L over no pump; always-on gains 0.63. The test now asks for at least 70% of the always-on gain.
  - Earlier scenario setups gave the plants no nitrogen, so every mode lost the same 85 mg. Nitrate, heavier stocking and lower flow make the modes differ.
  - Several tests needed the air stone's two obstacles counted, the light and air pump set from `tank_setup.json`, or none on the narrow tank.
- While writing the layout test, a gap turned up: the air pump body stood at the middle of the shelf, and nothing checked it against the canister. It now stands left of the middle, and the fit check refuses it within 1 cm of the canister (new content case).
- `ImportContent.py` ran OK after the review fixes, with notes changed in `equipment.json` and `scape_items.json`. All 28 `.uasset` and `.umap` files hashed the same before and after, so the import is idempotent. The equipment assets and the map are byte-identical to the first M13 import.
- Figures (`SIMULATION_MODEL.md` §7.6):
  - A dark, stocked tank, 6 h: O2 7.52 mg/L without air and 8.04 with; CO2 1.88 and 1.39 mg/L; pH 7.57 and 7.70.
  - The planted test tank over two days:

    | Air pump mode | Lowest O2 (mg/L) | CO2 in the light (mg/L) | Plant growth (mg) | Pump energy (Wh) |
    |---|---|---|---|---|
    | Off | 7.20 | 2.33 | 240 | — |
    | At night | 7.70 | 1.85 | 203 | 112 |
    | Always | 7.83 | 1.55 | 175 | 192 |
- Not verified: anything on screen, including the light bar, the tank light, the air stone, the airline and the bubbles (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified**, including the light bar, its rect light, the air stone and the bubbles. This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **Light and air scope:**
  - a light or air pump cannot yet be added to or removed from a tank (Phase 5, with purchasing);
  - in the game, only a tank's first light and first air pump are drawn and swappable, though the simulation runs any number;
  - no spectrum, sunrise ramp, CO2 injection or UV yet;
  - no wear or faults yet (M15).

---

## 2026-12-06 — M12: Heater and room temperature (Phase 4)

### Decisions
- **Temperature is now simulated, not an input.** The water is one well-mixed temperature. It loses heat to the room through one heat-loss figure, K in W/K, worked out from the tank's size:
  - glass walls 6, water surface 8 and floor 2 W/(m² K);
  - for the slice, K is 14.7 W/K.

  Each step uses the exact exponential solution toward room + heat/K, so the result does not depend on the step size. Heat balances like nitrogen: heat in − heat lost = heat stored.
- **The room is part of the tank's setup.** Its temperature follows a daily cosine around its mean. The slice's room is 21 ± 2 °C, warmest at 16:00 and coldest at 04:00.
  - The tank gives the state its setup's room and its size's heat loss each time it starts or a save loads, so the room follows the level, not the save.
  - A heat loss of 0 holds the temperature fixed. Tests use this for tanks built without a size, as do version 7 saves until their tank sets one.
- **A heater is a thermostat, not a percentage.**
  - It heats at full power below setpoint − band/2 and rests above setpoint + band/2. In between, it keeps doing what it was doing.
  - All of its power heats the water, and its energy meter counts what it uses.
  - A running filter pump adds half its power as heat (a *placeholder*).
  - A heater can only warm: a room warmer than the setpoint warms the water, and the panel says so.
- **Heaters are equipment content.**
  - `Data/equipment.json` defines four placeholder heaters: 50, 100, 200 and 300 W.
  - Each has a name, description, care notes, the tank volumes it suits, its power, dial (18–32 °C), switching band (0.5 °C), default setpoint and size.
  - The import makes `UAquariaHeaterDefinition` assets and a `UAquariaEquipmentCatalog`.
  - A heater copies its model's values when it is installed, and saves keep the copy, as filters and media do.
  - The slice starts with the 200 W heater set to 25 °C.
- **The heater is compact and secondary.** It stands upright against the left side glass, 12 cm in front of the back glass and 3 cm above the substrate, with its cable over the rim behind the tank. That is the back corner the filter's return pipe already uses.
  - It needs its length + 5 cm of water above the substrate, and must stay 1 cm from the filter's pipes.
  - Aquascape items must keep 1 cm from it (`BlocksHeater`), so the current spreads its warmth.
  - Fish swim around its body and cable.
- **The player controls it from an Equipment panel:**
  - turn the setpoint down or up by 0.5 °C;
  - switch it off (with confirmation) or on;
  - swap it for another heater from the catalog.

  The panel shows the room, the water, how slowly the water follows (the time constant), what holding the setpoint takes (average and coldest-hour watts, duty and kWh a day), each heater's status, and warnings. Swaps that do not fit are greyed out with the reason, and each swap says what that heater would do in this tank and room.
  - The HUD refuses a setting off the dial rather than clamping it. It allows a setting some fish do not tolerate, but names them.
  - A swap keeps the heater's id, switch and setpoint, and starts a new energy meter. The HUD swaps only to catalog heaters that fit.
  - The water panel's temperature explanation and advice now come from the heat model: switch the heater on, turn it to a range every fish tolerates, swap a heater too weak for the room, or wait while the water follows.
  - A Heater chip appears in the status strip only while the heater needs attention.
- **The panel's daily figures are an estimate.** They assume the water stays at the setpoint, sampled every 15 minutes. In the slice, the estimate and the simulation agree to 0.2%. A heater that cannot hold the setpoint with the room at its mean counts as running all day.
- **Save version 8** stores the room, heat loss and heaters.
  - A version 7 save loads with a room as warm as its water and a fixed temperature until its tank sets the heat loss.
  - It is marked to take its setup's heater, which the tank installs at its current game time.

### Completed
- **`AquariaSim`:**
  - The room, heat loss and heater state (`AquariaEquipmentState.h`), with validation and sanitizing.
  - Step 7, heat (`ApplyHeat`), and the report's heat fields.
  - Heater actions (`InstallHeater`, `SetHeaterSetpoint`, `SetHeaterPowered`, `ReplaceHeater`, `IsUsableHeater`) and the heat queries the panels use.
  - The host's `SetClimate`, `SetHeaters` and heater actions.
  - Heat tuning with validation.
- **`Aquaria`:**
  - Equipment and heater definitions and the equipment catalog, with validation.
  - The setup's room, heater, setpoint and catalog, validated against the dial, the fit, the coldest hour, the tank's volume and the stocked species.
  - `AquariaHeaterLayout`.
  - The tank actor's climate sync, setup heater for old saves, drawn heater, `CanFitHeater` and `ReplaceHeater`.
  - The `BlocksHeater` placement rule and the heater's fish obstacles.
  - The subsystem's heat actions.
  - `AquariaEquipmentView`, the Equipment panel, the Heater chip and the HUD's heater actions.
  - The water panel's temperature text and the debug overlay's heat line.
  - Save v8 and its migration.
  - The importer reads `equipment.json`, and the slice setup gets its room and heater.
- **9 new automation tests, 173 in total:**

  | Area | New tests |
  |---|---|
  | Heat, the thermostat and heater actions (`Aquaria.Sim.Heat.*`) | 3 |
  | The host's heat actions and refusals (`Aquaria.Sim.Host.HeatersAndClimate`) | 1 |
  | Equipment assets against the JSON, and the heater's layout (`Aquaria.Content.ImportedEquipmentMatchesJson`, `Aquaria.Content.HeaterLayoutIsCompact`) | 2 |
  | The equipment panel and the water panel's temperature text (`Aquaria.UI.Panels.EquipmentView`) | 1 |
  | The heater in the world: drawn, fit, swaps, HUD actions, saves (`Aquaria.World.Heater`) | 1 |
  | The slice's heater on, off and on again (`Aquaria.Scenario.SliceTankHeater`) | 1 |

  Existing tests now also cover:
  - the setup's room, heater and their validation;
  - the startup map's room, heater and catalog against the JSON;
  - the heater blocking aquascape placement;
  - the heater's obstacles in the fish and aquascape tests;
  - the HUD's equipment chip, panel and buttons, and the panel cycle;
  - the save round trip;
  - the v7→v8 migration;
  - heater ids in the bad-file cases.
- **Docs:**
  - `SIMULATION_MODEL.md`: units, state, the new step 7, heater actions, the new §7.5 with figures and a balancing note, simplifications, deferred items and tests.
  - `TECHNICAL_ARCHITECTURE.md` §11: heat in the class map, the equipment content and panel, the heater layout, save v8 and heater ids.

### Review
An independent review read the M12 changes. It found these sound:
- the heat step's physics, units and energy balance;
- the thermostat;
- behaviour at any step size and with values that are not numbers;
- the save codec and the 7→8 migration;
- the host's heater actions and id checks;
- the layout and fit checks, and the HUD's routing;
- the importer.

It recomputed the §7.5 figures, and they match. Its findings, each confirmed in the code and fixed:
- **A valid setup could make the game refuse to save.** A saved state holds water at 0–50 °C, but rooms may range from −20 to 50 °C and dials go up to 50 °C with a 5 °C band. Nothing kept the water inside that range. The heat step now keeps it within 0–50 °C. A value that is not a number is still left for validation to correct and count. New cases: a −5 °C room, and a heater set to 50 °C in a 48 °C room, both still valid to save.
- **The water panel told the player that warm water was "cooling toward the setpoint" with the heater off or with no heater.** It now says the water is cooling toward the room. If the switched-off heater is set too high, it also says to turn it down before switching it on (new panel cases).
- **An older save's aquascape item could stand where the setup's heater is installed on load.** Version 7 had no heater clearance. The tank now names such items (`GetItemsCrowdingHeater`), the load logs a warning, and the equipment panel tells the player to move the item. New panel and world cases.
- **The too-weak test read the average need**, which counts the hours the room is warmer than the setpoint as needing nothing. A 50 W heater in a 22 ± 8 °C room was said to be too weak and to "settle near 25.7 °C", above its 25 °C setpoint. A heater is now too weak only if it cannot hold the setpoint with the room at its mean (`FAquariaHeatNeed::bTooWeak`). That heater now gets the night-time warning (new panel case). §8 now says the estimate undercounts a weak heater's morning recovery in a room with a wide swing.
- **Swap descriptions ignored the switch.** A swap keeps a heater switched off, and the description now says so (new panel case).
- **Several heaters** (the simulation allows them, though the game installs one):
  - With another heater still on, the switched-off warning said the water would "settle near 35 °C". It now says the heaters still on hold the water near the setpoint.
  - Swaps were offered on every heater card, but the HUD swaps only the first. Only the first card offers swaps now, and the HUD's refusal says why (new panel case).
- **Docs and comments:**
  - The slice's 14.7 W/K uses the 47 cm water level, substrate included, not 42 cm.
  - The heater is drawn as five cylinders, not three.
  - The widget's panel list now includes the equipment panel.
  - Water changes at the tank's temperature are now listed among the simplifications.
  - The view header's example texts did not match the real ones.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, before and after the review fixes.
- Full automation suite: **173 of 173 passed with no warnings** after the review fixes, and no declared test was missing.
  - Before the fixes, it passed 173 of 173. One of those tests logged a warning: the engine's internet check timed out (`LogHttp`, in `Aquaria.Fish.School.DeadFishSinkRollAndStayContained`), which is not from the project.
- Found and fixed while writing the tests:
  - The save codec did not refuse a heater id shared by two tanks. It now checks heater ids with every other id.
  - The swim test's "every fish moves" check could fail when a fish hovered at the moment it was measured. Hover pauses became more likely once the heater added obstacles. The check now takes each fish's farthest distance over 15 s.
- `ImportContent.py` ran OK after the review fixes. Every file under `Content` hashed the same before and after, so the import is idempotent.
- Figures from the slice with its heater (`SIMULATION_MODEL.md` §7.5):
  - With the heater on, the water stays at 24.75–25.26 °C. The heater runs 26.9% of the time and uses 1.290 kWh a day; the panel estimates 1.292 kWh and 26.9%.
  - Switched off, the water drops below the pearl gouramis' 24 °C within a day. It is at 21.99 °C after one day and 21.20 °C after two.
  - The gouramis' lowest health is 0.95 after two days and 0.90 a few hours after switching the heater back on, because stress lags. They are fully healthy by the third day, and the neons are never harmed.
  - Back on, the water is at 25.12 °C within a day.
  - The thermal time constant is 17.9 h.
- Not verified: anything on screen, including the drawn heater (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified**, including the drawn heater. This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **Heater scope:**
  - a heater cannot yet be installed in a tank without one (Phase 5, with purchasing);
  - in the game, only a tank's first heater is drawn and swappable, though the simulation runs any number;
  - nothing cools the water;
  - heaters have no condition, wear or faults yet (M15).
- **Not modelled:** temperature layers, lids, evaporation's water loss, seasons, and heater lag. See `SIMULATION_MODEL.md` §8.

---

## 2026-12-06 — M11: Filter media and chemical filtration (Phase 4)

### Phase 4 plan
Phase 4 (equipment and maintenance) is split into five milestones. Each is a vertical slice through simulation, content, UI, saves and tests.
- **M11:** filter media as content, media swaps, and chemical filtration (activated carbon, zeolite) with dissolved organics and driftwood tannins.
- **M12:** a heater and the room's temperature.
- **M13:** lights and an air pump as equipment, replacing the placeholder light schedule.
- **M14:** more filter types and an automatic feeder.
- **M15:** equipment wear, faults and repairs.

### Decisions
- **Filter media are content.**
  - `Data/filter_media.json` defines each medium: a stable `media.*` id, name, description, care notes and simulation values. The import makes one `UAquariaFilterMediaDefinition` per medium and a `UAquariaFilterMediaCatalog` listing them.
  - A filter model's slots name media by id, and the importer copies their specs into the model.
  - A slot copies its medium's values when the medium goes in, and saves keep the copy. Content changes affect new and replaced media only, as with filter models.
- **Media can be swapped within their process.** The filtration panel offers each slot the catalog's other media of its process: sponge ⇄ fine floss, carbon ⇄ zeolite. The slot keeps its id; the new medium starts empty, and what the old one held leaves the tank. A swap that throws bacteria away asks the player to confirm. Biological media have no alternative yet.
- **Capture efficiency belongs to the medium**: coarse sponge 0.6, fine floss 0.9. It replaces the tuning's `MechanicalCaptureEfficiency`, whose 0.6 the sponge keeps, so the slice behaves as before.
- **Chemical filtration is a real process, not a percentage.**
  - Each medium has one target. Activated carbon takes dissolved organics; zeolite takes ammonia.
  - Per pass, a medium takes its efficiency × (1 − saturation) of the target in the water passing through it, never beyond its capacity.
  - A full medium does nothing. Rinsing does not restore it; it must be replaced.
  - Carbon removes no ammonia, nitrite or nitrate, and its description says so.
- **Dissolved organics and a yellow-brown tint**, apart from chemistry:
  - Sources: tannins from driftwood, and 5% of all decomposed mass.
  - Sinks: bacteria break down 2% a day; water changes and carbon remove them too.
  - The tint, transmission = e^(−mg/L ÷ 25), multiplies clarity and the light that reaches plants and algae.
  - It never harms fish, and organics hold no nitrogen. This is a labelled simplification: real tannins also soften and acidify water.
- **Driftwood tannins are per-item state.**
  - The definition holds the tannins of a new piece at scale 1 and its release rate (branch driftwood: 3000 mg, 3% a day).
  - A piece placed in construction mode starts with all of its tannins, scaled by scale².
  - The setup's starting aquascape holds `InitialTanninFraction` of them. The slice's wood was soaked: 5%.
  - Resizing scales what is left.
- **Zeolite's ammonia stays system nitrogen** (the nitrogen balance counts it); it leaves, recorded, when the zeolite is replaced. Ion exchange leaves the KH unchanged. Zeolite is a trade-off, not a free fix: it starves a new filter's bacteria, so the cycle waits until it is used up.
- **The player sees what the media do.**
  - The filtration panel shows each chemical medium's use, a "replace soon" caution from 80%, "used up" from 99%, what it takes up per day, and what goes wrong when it is spent.
  - The water panel names the tint as clarity's cause, with an action for each state of the carbon, and mentions zeolite for ammonia in a young tank.
  - The plants panel names the tint when it dims their light.
  - The debug overlay shows organics, the tint and media use.
  - The water surface is drawn tea-coloured. This is unverified on screen.
- **Save version 7** stores dissolved organics, media values and loads, and item tannins. Version 6 saves load with no organics or tannins, media at capture 0.6, and chemical slots inert and offered fresh carbon. Their media behave as before. Decay now adds organics, though, so their water tints slightly until carbon goes in.

### Completed
- **`AquariaSim`:**
  - The chemical media state: target, efficiency, load, saturation, and ammonia held. Media capture efficiency.
  - `ReplaceMedia` and its validation (`IsUsableMedium`).
  - The water's dissolved organics; item tannins; `GetTintTransmission` and `GetLightInWater`.
  - Organics sources and sinks in `Step`, chemical filtration after the bacteria, and the report fields.
  - State validation and sanitizing for the new values. The nitrogen balance includes zeolite's load.
- **`Aquaria`:**
  - Media definitions and the catalog, with validation.
  - The setup's media catalog and `InitialTanninFraction`; scape tannins and `FillTannins`.
  - The tank actor fills new items' tannins and draws the tint.
  - `ReplaceFilterMedia` in the subsystem.
  - The filtration panel's media use, swaps and maintenance text; the HUD's `ReplaceMedia` and swap buttons.
  - The water, plant and debug text.
  - Save v7 and its migration.
  - The importer reads `filter_media.json`, and filter slots name media.
- **10 new automation tests, 164 in total:**

  | Area | New tests |
  |---|---|
  | Chemical media: only their target, filling up and replacement, zeolite's nitrogen and protons (`Aquaria.Sim.ChemicalMedia.*`) | 3 |
  | Zeolite in a new tank (`Aquaria.Sim.Scenario.ZeoliteInANewTank`) | 1 |
  | Dissolved organics and tannins (`Aquaria.Sim.Organics.*`) | 2 |
  | Per-medium capture efficiency (`Aquaria.Sim.Filtration.MediaCaptureEfficiency`) | 1 |
  | The slice with new driftwood, with and without carbon (`Aquaria.Scenario.SliceTankTannins`) | 1 |
  | The water panel's tint and zeolite text (`Aquaria.UI.Panels.WaterViewTintAndZeolite`) | 1 |
  | Media names in mid-sentence text (`Aquaria.UI.Panels.NamesMidSentence`) | 1 |

  Existing tests now also cover:
  - media assets and the catalog against the JSON;
  - media, tannin, filter-model slot and setup validation, and the setup's starting tannins;
  - the filtration panel's media use, swaps and warnings, and the HUD's swap buttons;
  - swaps through the HUD (refused when the panel does not offer them), Replace taking the catalog's values, new driftwood's tannins kept through resizing, undo and redo, and the drawn tint;
  - the plants panel's tint and the debug line;
  - the save round trip, two bad-file cases and the v6→v7 migration.
- **Docs:**
  - `SIMULATION_MODEL.md`: state, steps, actions, the new §7.4 with figures and a balancing note, simplifications, clarity, deferred items and tests.
  - `TECHNICAL_ARCHITECTURE.md` §11: media content, the setup, save v7.

### Review
An independent review read the M11 changes. It found the chemical filtration, the nitrogen and alkalinity accounting of zeolite, and the save code sound. Its findings, each confirmed in the code or the docs and fixed:
- **The water panel could claim stopped media were working.** A filter with no power or no flow was still said to take up the tint or ammonia, and the zeolite hint could appear beside "used up". Media now count as working only in a powered filter with flow; a stopped filter gets "get it running", and the hint appears only while the chemical slot holds no ammonia medium (new panel cases).
- **Replace kept the slot's saved values**, so a content change never reached replaced media, though the docs said it would. The HUD's Replace now puts in the catalog's current medium when the catalog has it (new world case).
- **The HUD could swap to media the panel did not offer**, including the same sponge again, which threw its bacteria away without the panel's confirmation. It now refuses any swap the panel does not offer (new world case).
- **Content names were written into generic code.** The water and plants panels named "activated carbon" and "zeolite". The water panel now names media from the tank's catalog and suggests only what it offers; its general clarity text names no medium, and the plants panel points to the water panel's clarity advice.
- **Undo and redo gave a piece of driftwood back all its tannins**, so undoing a move refilled a piece that had been leaching for weeks. The history now keeps the piece's tannins and release rate on both sides of an undo or redo (new world case).
- **A filter model's slots were not checked as media.** A chemical slot with no target, or a mechanical slot that caught nothing, passed validation. Each slot is now checked like a medium (new content cases).
- **The clarity explanation did not follow the documented rule.** When no cause alone made the water hazy, it named both particles and algae whatever their values: particles at 86%, algae at 99% and the tint at 99.5% (84.7% clear) read "both particles and floating algae" and asked for plants. It now names each cause that alone leaves less than 98%. The tint's advice also told the player to "put carbon in the slot" when the slot held working zeolite; it now says to swap once the ammonia is under control (new panel cases).
- **Names were capitalised mid-sentence** ("the Activated carbon"), and the debug overlay's tint figure was unlabelled. Names now go through `MidSentence` (new test), and the overlay says "tint lets N% through".
- **Wrong or loose docs and comments:**
  - the tint figures in `SIMULATION_MODEL.md` §7.4 (now 68.3% on day 27, at 9.53 mg/L);
  - the claim that a version 6 tank behaves as it did (decay now adds organics);
  - organics breakdown measured "from the step's starting amount" (it applies after decay);
  - release and breakdown rates described as percentages (they are first-order rate constants);
  - the class map missing `ReplaceMedia`, `IsUsableMedium`, `GetTintTransmission` and `GetLightInWater`;
  - "chemical media hold no debris or bacteria" stated as a rule of the model rather than of the content.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors after the review fixes (and before them).
- Full automation suite: **164 of 164 passed with no warnings** after the review fixes. No declared test was missing. Before the review, the suite passed 162 of 162, and then the UI group passed 16 of 16 with the new water panel test.
- `ImportContent.py` ran OK after the content changes and again after the review fixes. The second run changed nothing: every file under `Content` hashed the same.
- The slice with new driftwood (`SIMULATION_MODEL.md` §7.4):
  - The soaked wood holds 338 mg of tannins, and the carbon keeps the water clear: organics stay at or below 0.01 mg/L, and the carbon is 34% used on day 30.
  - New wood holds 6750 mg. Without carbon, the water is tinted below the hazy 85% from day 5, and is at its deepest, 68.3%, on day 27 (9.53 mg/L).
  - Carbon left in is used up on day 12, after which the tint deepens to 79.2% by day 42. The water panel then says to replace the used-up carbon.
  - Replaced when used up (twice in six weeks, first on day 12), the water never drops below 95%.
  - In the six weeks without carbon, no fish died and every fish kept over 90% health. That is the run the test checks for harm.
- Zeolite in a new tank: it takes up 209 mg N and holds ammonia at 0.006 mg N/L, against a 0.612 mg N/L peak without it, while the ammonia bacteria stay at 0% instead of reaching 15%. The nitrogen and alkalinity balances close to 1.1e-11 mg N and 2.3e-10 mg CaCO3.
- Not verified: anything on screen, including the tea-coloured water (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified**, including M11's tea-coloured water surface. This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **Not modelled:**
  - tannins' effect on pH and hardness;
  - carbon's other targets (medications);
  - zeolite releasing ammonia;
  - biological media alternatives.

  See `SIMULATION_MODEL.md` §8.

## 2026-12-06 — M10: pH, KH and CO2 (Phase 3)

### Decisions
- **The pH is derived, never set.** The water holds its alkalinity (KH, as mg CaCO3) and its dissolved inorganic carbon (as mg CO2); the pH is solved from them and the temperature by the charge balance of carbonate water (Plummer and Busenberg constants, bisection to full precision) at the end of every step and after every action. It is still stored and saved, so the UI and the fish need no solver. A full charge-balance solve was chosen over the bicarbonate shortcut (pH = pK1 + log(HCO3/CO2)) because a tank whose KH runs out leaves the shortcut's range (`SIMULATION_MODEL.md` §5.1).
- **Every process that moves protons or carbon is accounted for**, in the same units as the nitrogen balance: ammonium from fish and from decay adds KH, nitrification removes twice as much, plant and algae uptake of ammonium removes it and of nitrate adds it, so every mg N that ends as nitrate costs 3.573 mg CaCO3. Respiration and decomposition release one CO2 per O2, photosynthesis fixes one, and the surface trades free CO2 with the room's air at 0.9 × the oxygen exchange rate. A ten-day planted, stocked tank balances both to about 1e-10 mg a day.
- **Old-tank syndrome is the new failure.** Nitrification slows below pH 7 and now stops at pH 5. A tank fed and never given a water change uses up its KH; its pH falls; its bacteria stall; ammonia and nitrite climb. The slice shows it over five weeks (KH caution on day 12, fish harmed from day 28), with the KH reading warning 16 days ahead.
- **Balancing assumptions, labelled as such:**
  - **Soft water.** The slice starts at KH 1 dKH and pH 7.2; the source water is KH 2 dKH at pH 7.0; the room's air holds 800 ppm of CO2.
  - **"Kept" now includes a weekly 25% water change.** Feeding alone was the kept routine until M10, but soft water without water changes runs out of KH. The slice scenarios now model the kept player as feeding plus the weekly change.
  - **Ammonia toxicity is referenced to pH 7.5** (was 7.0). With the pH following the water, a well-aerated tank sits near 7.2–7.5, and the old reference made the same readings about three times as harmful as the M3/M9 thresholds intend.
  - **The neon tetra tolerates pH 7.5** (was 7.0), as captive-bred neons commonly are kept; the source note says so.
  - **Plants are limited by CO2** (half-saturation 2 mg/L, the low end of published values). Without the limit, the planted slice's afternoon pH reached 8.8. A sweep over this value, the room's CO2 and the source KH chose it (`SIMULATION_MODEL.md` §7.3). Algae are not limited by CO2, a stated simplification.
- **KH counts toward the water verdict** although it harms no fish: Caution below 0.5 dKH, Danger below 0.25, because a near-empty buffer means a pH crash within days. The panel shows a negative alkalinity (acid water) as 0 dKH, as a test kit would.
- **CO2 is shown in the pH reading's explanation, not as a reading of its own.** The simulation does not model CO2 harm (the few mg/L a tank without injection reaches are harmless), so a banded CO2 row would claim a judgement the game does not make. The debug overlay shows it.
- **The pH reading's action follows its cause.**
  - Acid water with low KH asks for a water change and buffer.
  - Acid water with trapped CO2 asks for the flow back: a stopped filter running, a clogged one rinsed; with no filter at all, for buffer.
  - Acid water with plenty of KH asks for buffer or softer-water species.
  - Alkaline water asks for no more buffer and for water changes only when its KH is above the source water's. Otherwise a water change would raise the KH and the pH with it, so the action names the cause: the plants' CO2 uptake in the light, or the source water's KH.
- **A plant held back by CO2 needs no care.** Its growth detail names the limit, but it is not a Caution status: a tank without added CO2 is always somewhat CO2-limited in the light, and nothing in the game fixes that.
- **Add buffer** is a new player action (0.5 dKH of sodium bicarbonate per press, at most up to 20 dKH): a quick fix for KH that does nothing for nitrogen, so water changes stay the routine.
- **Save version 6** stores alkalinity and carbon. Version 5 saves load at 1 dKH with the carbon that keeps their saved pH.

### Completed
- **`AquariaSim`:** `AquariaCarbonate` (constants, `SolvePh`, free-CO2 share, `InorganicCarbonForPh`, air equilibrium, `UpdatePh`, `SetKhAndPh`); alkalinity and inorganic carbon in the water state, its validation and sanitizing; proton and carbon terms in steps 1–4, a new step 6 for CO2 and the pH solve in step 7; the plant CO2 factor; `ApplyWaterChange` with source KH and pH; `AddBuffer` in the simulator and the multi-tank host; carbonate tuning with validation; the KH band in the water guidance; the report's alkalinity and CO2 fields; nitrification stopping at pH 5.
- **`Aquaria`:** setups take an initial KH (validated; a pH the water cannot hold is warned about and reached as closely as it can be); `tank_setup.json` and the importer carry `kh_dkh`; save v6 with its migration; the water panel's KH reading, trend and history, the pH explanation with the current CO2, cause-dependent pH actions, and the Add buffer button (HUD action, HUD actor feedback, subsystem); water changes report the new KH and pH; the plants panel names CO2 when it limits growth; the fish panel's ammonia factor names the reference pH; pH, KH and CO2 in the F3 overlay.
- **9 new automation tests, 154 in total:**

  | Area | New tests |
  |---|---|
  | Carbonate chemistry (`Aquaria.Sim.Carbonate.*`): equilibria, proton and carbon balance, process directions, surface exchange, day-night swing, water change and buffer, nitrification in acid water | 7 |
  | Old-tank syndrome in a test tank (`Aquaria.Sim.Scenario.OldTankSyndrome`) | 1 |
  | The slice without water changes, and its rescue (`Aquaria.Scenario.SliceTankNoWaterChanges`) | 1 |

  Existing tests now also cover the KH bands, alkalinity and carbon validation, the new save fields (round trip, two bad-file cases, the v5→v6 migration and every older migration's extra step), the setup's KH from content, the water panel's KH and pH guidance, the plants panel's CO2 limit, the Add buffer button and its HUD path, and the kept slice's pH range and KH. The plant tests that isolate other growth factors run with plentiful CO2 (`WithPlentifulCarbon`).
- **Docs:** `SIMULATION_MODEL.md` (units, state, steps, §5.1 carbonate chemistry, actions, slice and fish figures, new §7.3, simplifications, bands, tests), `TECHNICAL_ARCHITECTURE.md` §11 (carbonate module, save v6).

### Review
An independent review read the M10 changes. It found no defects in the chemistry, the accounting or the save code:
- it recomputed the constants against Plummer and Busenberg and Harned and Owen, as well as the units;
- it checked the sign and size of every alkalinity term, and the paths that rightly have none;
- it found that the surface exchange cannot overshoot;
- it found the report fields matching the state changes on every path;
- it checked water changes, buffer, the nitrification pH factor, save v6 with its migration, and the HUD wiring.

Its findings, all confirmed in the code and fixed:
- **The advice for alkaline water could make the pH worse.** It always asked for no more buffer and for water changes. Below the source water's 2 dKH, a water change raises the KH, and the afternoon pH with it. That was the case of the rescued slice, whose afternoon pH touches 7.54 at about 1.3 dKH, and of any planted tank never dosed. The water-change advice now needs a KH more than 0.25 dKH above the source water's. Otherwise the action names the plants' CO2 uptake in the light, or the source water's KH (new panel cases).
- **The plants panel flagged "Short of CO2" (Caution) in a properly kept tank.** In the afternoon the kept slice holds about 1.2 mg/L of free CO2, below the factor-0.5 threshold, so most plants read "need care" for most of the light hours, with nothing to fix it. The status is gone; the growth detail still names the limit.
- **The KH trend arrow read Steady while the KH was falling.** It used a 12-hour window with a 0.02 dKH tolerance, against a fall of a few hundredths a day. It now uses 20 hours and 0.01 dKH. The slice scenario now records the panel's history: fed without water changes, the arrow pointed down on all 12 days before the KH warning.
- **Two wrong actions for acid water.** A tank with no filter was told to get "the filter" running, and a running but clogged filter was told to add buffer. They now get buffer and "Restore filter flow" respectively (new panel cases).
- **The pH explanation claimed a night dip in tanks without plants.** It now names the day and night swing only when there are plants.
- **HUD messages could show a negative KH** ("KH -0.01 -> 0.49 dKH") in acid water. Every KH the player sees now goes through `FAquariaWaterGuidance::GetTestKitKhDkh`: the panel, its history, and the HUD's water-change and buffer messages. A negative alkalinity reads 0, and not-a-number stays not-a-number (new guidance case).
- **The balance test checked the algae run less than its name and the docs said.** The report gave algae uptake only as a total, so the algae's ammonium and nitrate charge could not be checked. The report now has `AlgaeAmmoniaUptakeMgN` and `AlgaeNitrateUptakeMgN`. Both runs now match the nitrogen cycle's protons to 2e-10 mg a day, and the split adds up to the total.
- **The tuning accepted physically impossible source water.** KH 20 at pH 4 would need about 72,000 mg/L of free CO2. Tuning now refuses a source water that would need more than 100 mg/L (`AquariaCarbonate::MaxPlausibleFreeCarbonDioxideMgPerL`), and a tank setup that would gets a warning (new tuning and setup cases; the setup's "cannot hold pH" warning is now tested too). Version 5 saves keep their pH when migrated, as before.
- Smaller: a comment on `FAquariaFishHealth::ReferencePh` still gave the first M10 run's 7.5–8 pH.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **154 of 154 passed**, after the review fixes and before them. Both runs had one warning, the engine's internet check timing out (`LogHttp`, in `Aquaria.Fish.School.DeadFishSinkRollAndStayContained`), not from the project. No declared test was missing.
- `ImportContent.py` ran OK after the content changes and again after the review fixes. Each later run changed nothing: every file under `Content` hashed the same.
- The kept slice: pH 6.78–7.46, KH 0.71–1.05 dKH, no fish harmed. Fed only: KH caution on day 12, first harm on day 28. Rescued at the warning: no fish harmed. Full figures in `SIMULATION_MODEL.md` §7.3.
- Not verified: anything on screen (see Known issues).

### Known issues and open items
- **Nothing rendered has been verified.** This machine is reached over RDP and has an Intel UHD 630 with a deny-listed driver. M10 adds nothing drawn, but every visual from M1 on still needs a GPU machine.
- **The repository path is 217 of Windows' 260 characters.** Moving it to a short path such as `D:\Dev\Aquaria` is still recommended before content grows deeper.
- **The 75% framing** holds at 21:9 only (61% at 16:9, 55% at 16:10, 46% at 4:3).
- **Pellet rounding has no fixed bound** once meals change between feedings (`SIMULATION_MODEL.md` §6.1).
- **CO2 harm, general hardness and CO2 injection are not modelled** (`SIMULATION_MODEL.md` §8).

## 2026-12-05 — M9: Fish health, stress and compatibility (Phase 3)

### Decisions
- **One health and one stress value per fish**, both 0..1, in the simulation (`FAquariaFishState::Health`, `Stress`). Stress moves toward the combined stressors (1 − Π(1 − s)), up in hours and down over half a day. Above 50% stress a fish loses health (up to 100% a day at full stress); below 25% it recovers (up to 20% a day); in between its health holds. Each fish's resilience (±20%, from its id) slows its health loss, so fish in the same water do not all die in the same step. These are labelled gameplay rules, not veterinary ones (`SIMULATION_MODEL.md` §5 step 1, §8).
- **Nine stressors**, each one cause the player can act on: ammonia, nitrite, nitrate, low oxygen, temperature and pH outside the species' range, hunger, a group too small, and harassment by tankmates. **Ammonia toxicity follows pH and temperature** (the free-ammonia share, relative to pH 7 and 25 °C), so the same test-kit reading harms fish 9.5× more at pH 8 than at pH 7, and the slice tank's pH 6.8 softens it to 0.63×. Stress starts where the water panel's Caution starts, so the bands and the fish agree.
- **The species table lives in the tank's state** (`FAquariaTankSpecies`: ranges, size, group, aggression), copied from content when the tank starts or loads, like plant specs: `Step()` needs no content lookups, and content changes apply to saved tanks. A fish whose species has no entry is judged on chemistry and hunger only.
- **A dead fish stays in the tank and rots** (`FAquariaDeadFish`): its tissue nitrogen enters the system when it dies (a new ledger source) and becomes ammonia at 50% a day, so a dead fish left in the tank fouls the water within days, as in a real tank. Taking it out (the fish panel's Remove dead fish) takes the nitrogen still in it out of the system (a new ledger sink). The mass-balance scenario now has fish dying, rotting away and taken out part rotted, and still balances to about 1e-11 mg N a day.
- **Balance** (`SIMULATION_MODEL.md` §7.2): every kept slice-tank run (30 to 81 days, with and without plants) keeps every fish at full health; a 3-day filter outage stresses fish (7%) without harming them; a new tank stocked at once and left alone kills all 10 fish of ammonia around day 11, and a 50% water change on any day a test reads Caution saves all of them; unfed fish starve from day 6.
- **The view shows health.** Weak fish swim slower and rest more (vigor = health × (1 − stress/2)); a fish that dies stops, gives its pellets to the others, sinks and rolls onto its side, and rests on the bottom or on whatever it lands on; a removed or rotted fish disappears. A loaded dead fish is put where it would come to rest. Dead fish keep the school's containment guarantee (drawn shape inside the water and clear of rocks and pipes). Unverified on screen.
- **The fish panel explains health from the simulation's own numbers**: each fish's condition (health, how fast it is falling and how long it has at this stress, stress and its largest causes with the readings behind them), what to do, and its needs; dead fish listed after the living with when and of what they died and how much is left to rot; a Tank mates card (shared temperature and pH ranges, groups, temperament and size, swimming zones). The fish chip counts the dead and the fish that need care; a death is announced with its cause and what to do.
- **Save version 5**: health, stress and what harms each fish, dead fish, the species table and the two dead-fish ledger entries. Older saves load with healthy, calm fish and no dead fish; the tank fills the species table from content.
- **The test runner now fails when a declared test did not run**, or two tests share a class name. A new school test was silently missing because its class name clashed with a simulation test's; `RunTests.ps1` now compares the tests declared in `Source/` that the filter selects with those that ran.

### Completed
- **`AquariaSim`:** `FAquariaFishHealth` (stressors, ammonia toxicity, harassment, resilience, health change); stress, health and death in step 1, rotting bodies in step 2; `RemoveDeadFish`, `SetSpecies` (simulator and multi-tank host); the species table, dead fish and their ledger entries in the tank state, its validation and sanitizing; fish-health tuning with validation; deaths and rotting in the step report. The isolation scenarios that test chemistry alone run without fish harm (`WithoutFishHarm`).
- **`Aquaria`:** species definitions make table entries (`MakeTankSpecies`, aggression from temperament); the tank actor syncs the table on start and load; the subsystem's `RemoveDeadFish` and `SetSpecies`; save v5 with its migration; the school's dead, hidden and weak fish (`SetFishDead`, `HideFish`, `SetFishVigor`, `GetDeadBand`, `GetSwimmingCount`) and the component's `SyncWithTank`; the body plan's roll and resting height; the fish panel's condition, compatibility, dead fish and summary; the HUD's death feedback and Remove dead fish action; durations in `AquariaUIFormat`; health in the F3 overlay. The water panel's ammonia help says that pH and temperature change its harm.
- **13 new automation tests, 145 in total:**

  | Area | New tests |
  |---|---|
  | Fish health in the simulation (`Aquaria.Sim.FishHealth.*`): ammonia toxicity, stressors, stress and health, death and rotting, the cause of death after the water is fixed, the species table and validation | 6 |
  | New-tank syndrome and starvation (`Aquaria.Sim.Scenario.NewTankSyndrome`, `Starvation`) | 2 |
  | Dead and weak fish in the view: sinking, rolling, resting and containment, pellets handed off, hiding, loaded at rest, vigor, the resting-height bound (`Aquaria.Fish.*`) | 4 |
  | Death in a world: the species table from content, the death shown and announced, removal through the HUD, a save with a dead fish loaded back (`Aquaria.World.FishDeathAndRemoval`) | 1 |

  Existing tests now also cover health in the save round trip, bad files (12 new cases) and the migrations (v1 to v4 saves), the fish panel (condition, causes, compatibility, dead fish), the HUD widget (fish chip, dead-fish advice, Remove action), and the slice scenarios (no fish harmed in a kept tank).
- **Docs:** `SIMULATION_MODEL.md` (state, step order, actions, fish-health figures, simplifications, bands, tests), `TECHNICAL_ARCHITECTURE.md` §11.

### Review
An independent review read the M9 changes. It found the nitrogen balance exact through death, rotting, the "gone" rule and removal; the stressor and fish arrays kept in step when fish die mid-step; every new field validated, sanitized, written and read; the v4→v5 migration complete; pellet hand-off, containment and picking right for dead and hidden fish; the school rebuilt and synced correctly after loads; and the docs' figures matching the code. Its findings, all confirmed in the code and fixed:
- **A fish could die "of unknown causes", or of the wrong cause.** Stress lags its stressors (it eases over 12 hours), so a fish harmed by ammonia could die after a water change had removed the ammonia, and the cause was taken from the stressors of that moment: none, or a minor one such as slightly high nitrate. Each fish now keeps what is harming it (`HarmCause`, saved): the main stressor whenever its stressors alone add up to harmful stress, kept while its easing stress still harms. A death is blamed on that. The fish panel uses it too: a fish still losing health after its water was fixed reads "Losing health: ammonia", with "its stress from ammonia is easing, but it keeps losing health until its stress falls below 50%" (`Aquaria.Sim.FishHealth.CauseOfDeathOutlastsTheWater`, and new panel and save cases).
- **Content allowed a species group size the simulation refuses** (no upper bound against 1–100): such a species would have made every save of its tank unloadable. Both now use one bound (`FAquariaTankSpecies::MaxSocialGroupMinimum`), so content that passes validation always makes a valid species table entry. The log message for a refused table no longer claims fish are judged without it.
- **The docs and the tuning comment said a lone fish gets the full group stress (0.4)**; the code (and its test) give 0.4 × the share of the group missing, counting the fish itself (0.33 for a species that needs 6). The docs now say so.
- **The removal message said "the ammonia it already released" for several fish.** It now says "they" for more than one.
- Smaller: a copied doc comment on `FAquariaTankState::FindFish`.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **145 of 145 passed**, with no warnings (`succeededWithWarnings` 0), no error lines in the run's log, and no declared test missing, after the review fixes. The run before them passed 144 of 144; its one warning was the engine's internet check timing out, not from the project.
- `ImportContent.py` ran OK; a second run changed nothing (every file under `Content` hashed the same).
- The slice tank kept 30 days (every §7.1 run): no fish dies or loses health. Fish-health figures: `SIMULATION_MODEL.md` §7.2.
- Not verified: anything on screen (see Known issues).

### Known issues
- **Nothing rendered has been seen**, including dead fish rolling and resting, weak fish slowing and the fish panel's new cards. This machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view.
- **Dead fish rest on whatever is below them**, plants included: 7 of 10 in the school test came to rest on items, up to 14 cm above the bottom. Fine for rocks and wood; a fish balanced on a leaf tip may look odd once it can be seen.
- **Placeholder values:** every fish-health number in the tuning is a balancing value, not veterinary data. Species share one set of stress thresholds.
- **Fish-in cycling is hard work by design**: saving a new tank's fish takes a water change on most days (49 in 60). Whether that is fun or tedious needs playtesting; a beginner's tank should start with an established filter, as the slice's does.
- **An intermittent movement-test failure** (`Aquaria.Content.ImportedSpeciesSwimInATank`, once in M8) did not recur in M9's runs; the diagnostics added in M8 are still in place.

## 2026-12-05 — M8: Algae and water clarity (Phase 3)

### Decisions
- **Two algae pools, no species.** A film on the glass and decor (`FAquariaTankState::AlgaeFilmMg`) and floating algae in the water (`FAquariaWaterState::SuspendedAlgaeMg`, "green water"), each with the nitrogen it holds. Hair algae, diatoms and cyanobacteria are out of scope; the two pools give the player the two problems hobbyists actually meet: dirty glass and green water.
- **The model** (`SIMULATION_MODEL.md` §5, step 3) is logistic growth × light × nitrogen × plant competition, with a seed term for spores (a clean tank still grows a little film). Algae need much richer water than plants (half speed at 3–5 mg N/L against 0.2), and 140 mg of plants per litre halves their pace, so **plants and water changes are the levers**. Light is the third driver but stays a fixed schedule until lights are equipment (Phase 4).
- **Algae move nitrogen, they don't create or remove it.** Growth takes nitrogen from the water (ammonia first, then nitrate, sharing any shortage with the plants), dead film settles as litter that rots into ammonia, dead floating algae become particulates the sponge can catch. No new ledger entries: the film counts in the system's nitrogen, floating algae in the water's. The mass-balance test grows, kills and scrubs algae and still balances.
- **Floating algae pass through filter sponges**, and the water panel says so: only water changes (dilution) and plants (competition) clear green water. This is the first case where a healthy filter cannot fix a clarity problem.
- **Clarity has two causes and the UI names the larger one.** Clarity = particle clarity × algae clarity; the water panel's clarity explanation says "green with floating algae", "cloudy with suspended particles" or both, by the same threshold rule as the algae panel, with a matching action. Clarity remains appearance, not chemistry, and never Danger.
- **Scrub glass** knocks 90% of the film loose into the water as particulates. Nothing leaves the tank until the sponge catches it or a water change takes it out, so scrubbing with a clogged sponge clouds the water (43% clear six hours later, against 95% with the sponge rinsed). The algae panel advises rinsing the sponge first when it is half full or more.
- **Balance** (`Aquaria.Scenario.SliceTankAlgae`, `SIMULATION_MODEL.md` §7.1): the planted slice tank grows a light film (10% on day 30) and keeps clear water; a bare tank reaches 28% on day 21 and 75% on day 30, and turns green after day 30 as nitrate climbs (77% clear on day 45, 29% on day 60). Weekly water changes keep a bare tank's water clear (97%) but not its glass (57% on day 30). Recovery from green water by replanting, rinsing, scrubbing and weekly 50% changes clears the water in three weeks.
- **The algae panel** (Tab after Plants, or the toolbar's Algae button): summary, advice, Scrub glass, glass coverage, floating algae and growth readings (with the film's doubling time), and what feeds the algae and what holds them back, all from the simulation's own factors. An algae chip appears in the status strip only when algae need attention (Caution: a coated glass, green water, or a film growing fast enough to double in under five days), so a slowly growing film keeps the strip quiet.
- **The tank shows algae**: the side glass tints green with the film, the back panel darkens, and the water surface turns green with floating algae, in 2% steps on simulation events. The front of the blockout tank has no pane, so the view in is never tinted. Unverified on screen.
- **Save version 4**: the film and floating algae, mass and nitrogen. A version 3 save loads with clean glass and no floating algae.

### Completed
- **`AquariaSim`:** algae state, validation and sanitizing; the algae part of step 3 (growth, shared nitrogen shortage, oxygen, respiration, die-off); floating algae diluted by water changes and passing mechanical media; `ScrubGlass`; clarity split into particle and algae clarity; algae factor and rate queries (`GetAlgaeGrowthFactors`, `GetAlgaeFilmNetGrowthPerDay`, `GetAlgaeGreenNetGrowthPerDay`, `GetAlgaeFilmCoverage`, `GetLightHoursPerDay`); algae tuning with validation; algae fields in the step report.
- **`Aquaria`:** the subsystem's `ScrubGlass`; save v4 with its migration; the `AquariaAlgaeView` builder, the algae panel, chip, toolbar button and Scrub glass action; the water panel's clarity cause; the tank actor's algae tints; an algae line in the F3 overlay. The plants panel's light hours now come from the simulation's `GetLightHoursPerDay`.
- **9 new automation tests, 132 in total:**

  | Area | New tests |
  |---|---|
  | Algae in the simulation (`Aquaria.Sim.Algae.*`): light and nitrogen, plant competition, capacity and die-off, nitrogen balance, scrubbing, the filter, water changes and clarity, validation | 7 |
  | The slice tank's algae over 30 to 81 days, with and without plants, water changes, recovery and scrubbing (`Aquaria.Scenario.SliceTankAlgae`) | 1 |
  | The algae panel's content and the water panel's clarity cause (`Aquaria.UI.Panels.AlgaeView`) | 1 |

  Existing tests now also cover algae in the save round trip, bad files and the migrations (v1, v2 and v3 saves), the HUD widget (chip, panel, Scrub glass), Tab's cycle, and in a world: algae drawn on load and scrubbing through the HUD (`Aquaria.World.Plants`). Isolation tests of nitrification and litter run without algae (`WithoutAlgae`), since spores now grow in every lit tank.
- **Docs:** `SIMULATION_MODEL.md` (state, step order, actions, clarity, slice and algae figures, simplifications, tests), `TECHNICAL_ARCHITECTURE.md` §11.

### Review
An independent review read the M8 changes. It found the simulation core sound: growth capped at capacity, one shortage share for plants and algae, ammonia-first uptake split exactly, die-off from the starting mass, floating-algae nitrogen counted once, the water change's ledger entry read before diluting, scrubbing outside the ledger, every new field sanitized, validated and saved, and the tank's tints updated on the right events. Its findings were all in what the UI says, confirmed in the code and fixed:
- **The algae chip could show Caution with the summary "Clean glass and clear water"**: fast growth on clean glass made the panel Caution without saying why. The summary now says "Algae are growing fast" in that case.
- **The water panel and the algae panel judged green water by different rules** (the larger of the two clarity costs, against algae clarity below the hazy threshold), so one could say "green" while the other said "a tint", each with its own "% clear". Both now use the threshold rule; the water panel names both causes when neither alone is below it, and the algae panel gives the clarity the algae alone leave in its detail instead of a second "% clear" figure.
- **The doubling time broke for tiny or non-finite rates** ("Slow" beside "doubles in about 1 day" when the division overflowed, "Fast" for NaN). Beyond a year it now says "more than a year to double", and a rate that can't be worked out reads Unknown.
- **The scrub feedback and note said the filter catches the loose algae**, false with a full sponge or an unpowered filter (the very case the advice warns about). They now say the filter catches them if the sponge has room and what it misses rots into ammonia; small amounts show in mg instead of "0 g".
- Smaller: green-water advice says "add more plants" when the tank has plants; the floating-algae detail no longer promises the water "turns green" (logistic growth can settle at a tint); the food driver gives both pools' nitrogen factors; the filter panel no longer says mechanical capture "keeps the water clear"; the algae panel's thresholds are documented (`SIMULATION_MODEL.md` §8.1). New tests cover each fix.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **132 of 132 passed**, with no warnings (`succeededWithWarnings` 0) and no error lines in the run's log, after the review fixes (and in the run before them).
- `ImportContent.py` ran OK; a second run changed nothing (every file under `Content` hashed the same).
- The slice tank kept 30 days with its plants: ammonia peaks at 0.061 mg/L, nitrite at 0.15, oxygen stays above 5.46 mg/L, nitrate reaches 26 mg/L, the sponge is 49% clogged on day 10, clarity is 64% on day 30 and the glass is 10% coated. Algae figures: `SIMULATION_MODEL.md` §7.1.
- Not verified: anything on screen (see Known issues).

### Known issues
- **Nothing rendered has been seen**, including the algae tints and the algae panel's layout. This machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view.
- **The light is not yet a player lever**: algae answer to light hours and intensity, but the schedule is fixed until lights are equipment (Phase 4). No UV clarifier, blackout or algae-eating fish yet.
- **Placeholder values:** every algae number in the tuning is a balancing value, not phycology. Film capacity scales with water volume, not glass area.
- **An intermittent movement-test failure:** `Aquaria.Content.ImportedSpeciesSwimInATank` failed once in a full run during M8 (7.692% hard corrections, exactly 1/13: one of the 13 fish corrected on every step), passed in every other run, alone, in its subset and over 40 different tank ids. The test now logs the tank id (from which the school's randomness derives), the swim bounds and each fish's position when it fails, so a recurrence can be reproduced.

## 2026-12-05 — M7: Plants in the simulation (Phase 3)

### Decisions
- **Plants live in the simulation, keyed by their aquascape item's id** (`FAquariaPlantState` in `FAquariaTankState::Plants`), apart from the item's placement: growth never moves or resizes what construction placed. Each plant copies its spec (full-grown dry mass, growth rate, light half-saturation, nitrogen fraction, temperature range) from the item's content, so `Step()` needs no content lookups; the tank refreshes the specs from the content when it starts or loads.
- **The model** (`SIMULATION_MODEL.md` §5, step 3) is a gameplay simplification: growth = rate × light × temperature × nitrogen × room × mass. Plants take nitrogen from the water, ammonia first and then nitrate, and give off oxygen by day; they breathe day and night; old and overgrown leaves are shed. A fast plant grows from half to full size in about 15 days and, untrimmed, overgrows to about 1.44 × full size, which is what trimming is for.
- **Nitrogen stays exactly balanced.** Plant nitrogen and plant litter count in the system's nitrogen; planting and enlarging a plant item add nitrogen to the ledger, removing or shrinking it and trimming take it out. The mass-balance scenario plants, grows, trims, resizes and removes plants and still balances to 1e-10 mg N a day.
- **Shed leaves settle as litter on the substrate** and rot into ammonia (10% a day). First they became suspended particulates like uneaten food, but the slice's 12 plants then clogged the sponge 95% by day 10 and left the water 0% clear on day 30. As litter, the sponge's rhythm and the clarity are close to the plant-less tank's again (`SIMULATION_MODEL.md` §7.1, balancing note M7). Litter can't be cleaned yet (substrate vacuuming comes with maintenance).
- **Time of day and the light.** A game starts on day 1 at 09:00, and the clock shows it. The tank light runs on a placeholder timer, 10:00 to 20:00 at full intensity, until lights are equipment (Phase 4).
- **Planting.** A plant placed in construction starts at half its full size; the slice's starting plants start full-grown (`initial_plant_fullness` in `Data/tank_setup.json`). Resizing keeps a plant's fullness. Undoing a removal replants it young (the history stores placements, not plants).
- **Plants are drawn at their grown size** (√fullness, in 2% steps, 30–125% of the placed height and below the water surface), redrawn only when a step changes it. Fish obstacles, picking and construction checks keep the placed size.
- **The plants panel** (Tab or the toolbar's Plants button) lists each plant with its size, its most pressing state (overgrown, too cold or warm, short of nitrogen, wanting light, newly planted, resting at night, growing, full grown) and what holds its growth back, using the simulation's own growth factors. Trim cuts a plant back to 80% of full size, its cuttings taking their nitrogen out of the tank; Trim all does every plant. The status strip shows a plants chip and the light's schedule. The water panel's ammonia, nitrate and oxygen explanations mention plants when the tank has some (nitrate: the filter still never removes it).
- **Save version 3**: plants, plant litter and the three plant ledger entries. A version 2 save loads with no plants, and the tank plants its plant items at the setup's starting fullness.

### Completed
- **`AquariaSim`:** `AquariaPlantState` (spec and state, validation), the plant phase and litter decay in `FAquariaTankSimulator::Step`, `AddPlant`, `UpdatePlant`, `RemovePlant`, `TrimPlant`, light and growth-factor queries; plant-aware aquascape functions in `FAquariaSimulation` (`PutScapeItem`, `RemoveScapeItem`, `SetScape`, `SyncPlants`, `TrimPlant`, `TrimAllPlants`); time of day in `AquariaSimUnits`; the light and plant tuning with validation; plant validation in `AquariaStateValidation`.
- **`Aquaria`:** plant specs on aquascape definitions (`FindPlantSpec`, the catalog's `GetPlantSpecs`); the subsystem's plant functions; the setup's `InitialPlantFullness`; the tank actor's plant sync and grown-size drawing; save v3 with its migration; the `AquariaPlantView` builder, the plants panel, the light chip, the trim actions and plant-aware water explanations; the clock from 09:00.
- **Content:** plant blocks for Java fern, Vallisneria and dwarf carpet in `Data/scape_items.json` (placeholder values), imported.
- **9 new automation tests, 123 in total:**

  | Area | New tests |
  |---|---|
  | Plants in the simulation (`Aquaria.Sim.Plants.*`): light schedule, growth limits, ammonia-first uptake, oxygen by day and night, overgrowth, litter and trimming, aquascape edits, validation | 7 |
  | The plants panel's content and the water panel's plant explanations (`Aquaria.UI.Panels.PlantView`) | 1 |
  | Plants in a world: planting, grown-size drawing, trimming through the HUD, undo, a version 2 save (`Aquaria.World.Plants`) | 1 |

  Existing tests now also cover plants in the mass-balance and stress scenarios, the save round trip, bad files and both migrations, the HUD widget (plants chip, panel, trim actions) and Tab's cycle.
- **Docs:** `SIMULATION_MODEL.md` (state, time, step order, actions, slice figures, simplifications, tests), `TECHNICAL_ARCHITECTURE.md` §11.

### Review
An independent review read the M7 changes. It found the nitrogen ledger exact on every path (uptake, shedding, litter, planting, resizing, removing, trimming), the shortage scaling safe, oxygen counted once, the light schedule's edge cases right in the simulation, the save's keys, migration and validation consistent, and the tank actor's delegates safely bound and removed. Its findings, all confirmed in the code and fixed:
- **The setup's `InitialPlantFullness` was not validated**: 0 or NaN gave plants of no mass that could never grow, and above 10 gave a state that could not be saved and loaded again. Setup validation now requires 0.05–2, and the tuning's `PlantMaxFullness` may not exceed what a saved state allows (10).
- **A plant whose content stopped being a plant** (a definition changed to hardscape) was kept on load, growing undrawn under a rock's name, until the first move deleted it silently. `SyncPlants` now removes the plants of items whose known content is not a plant (recorded in the ledger) and reports how many plants it changed; the subsystem broadcasts only when something changed.
- **The panel's Trim button and the simulation's trim rule differed** (0.85 vs 0.80): Trim all cut plants whose own button was disabled. The panel now asks the simulation (`CanTrimPlant`). Between full size and 110%, where the simulation already sheds extra leaves, the panel now says so.
- **Every lit, well-fed plant read "held back most by the light"**, which the player can't change: the light factor can't reach 1. The rate is now judged against the tank's light at full intensity, so the panel names nitrogen, temperature or a dimmed light, or says the plant grows as fast as it can; a plant that needs a brighter light than the tank has says that instead. The view and the simulation share the light formula (`GetPlantLightFactor`).
- **The light chip** read "on until 00:00" for an always-on schedule, "off until 00:00" for a never-on one, and "on" with no light intensity. It now says "Light on all day" or "Light off all day".
- Docs: when `SyncPlants` broadcasts, the plant checks of `ValidateTank`, an outdated comment on aquascape items, and the fact that refreshed specs keep a plant's fullness (so content changing a plant's full-grown mass rescales saved plants).
- **Tests:** the save round trip now compares every plant field and every plant ledger entry (the fixture shrinks a plant so nitrogen is also removed with plants), the determinism helper compares the ledger and every plant field, and the plant view covers the light's edge cases, the trim rule, plenty of nitrogen, a dimmed light, a plant needing a brighter light and a plant just past full size.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **123 of 123 passed**, with no warnings (`succeededWithWarnings` 0) and no error lines in the run's log.
- `ImportContent.py` ran OK; a second run changed nothing (every file under `Content` hashed the same).
- The slice tank kept 30 days with its 12 plants: ammonia peaks at 0.061 mg/L, nitrite at 0.15, oxygen stays above 5.45 mg/L, nitrate reaches 26 mg/L (34 without plants), the sponge is 49% clogged on day 10 and clarity is 65% on day 30. The slice scenarios now feed at 08:00, 12:00, 16:00 and 20:00 on the game's clock (before, hours counted from the start of the game).
- Not verified: anything on screen (see Known issues).

### Known issues
- **Nothing rendered has been seen**, including plants drawn at their grown size and the plants panel's layout. This machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view.
- **Lowest oxygen is closer to the caution line** with plants (5.45 vs 6.1 mg/L): plants breathe at night and the litter rots, on top of the clogged sponge's weaker surface movement. Still above 5 mg/L.
- **Untrimmed plants overgrow**, and the panel then says to trim them. That is the intended loop, but its pacing is a placeholder.
- **Placeholder values:** every plant number in `Data/scape_items.json`, the light schedule and the plant tuning are balancing values, not botany.

## 2026-12-05 — M6: Construction mode (Phase 2)

### Decisions
- **Construction mode is a component on the player controller** (`UAquariaConstructionComponent`), not part of the HUD or the tank: keys and HUD buttons reach the same commands, and every change still goes through the tank actor, so the M5 placement rules and undo history apply to everything the player does.
- **B enters and leaves it.** A new item is taken from the item panel; its ghost follows the cursor's ray to the tank's floor (the substrate, or the foot of the glass it points at), green where it may stand and red where it may not. A click places it, and the next one of the same kind is in hand at once, turned the same way, so a row of plants takes one click each.
- **Items stop at the glass.** The item in hand is kept 0.5 cm inside the glass as it follows the cursor, so pointing at the foot of the back glass, as much of the front view does, stands it in front of the glass instead of showing a red ghost.
- **Nudging the item in hand** works while the cursor stays still: a click with the cursor unmoved places it where it was nudged. The panel's nudge buttons are for placed items only, since reaching them moves the cursor.
- **Selecting and editing.** A click on a placed item selects it, a click on open water clears the selection. The selected item turns, sizes and nudges in place (each an undoable edit, refused with the rules' reason if it can't stand so), moves (M) and is removed (Delete; undo brings it back, so no confirmation is asked).
- **Esc steps back** one level: it puts away what is in hand, then clears the selection, then leaves construction mode.
- **Snapping is on by default:** a 1 cm grid, 15 degree turns and 0.1x sizes. G turns it off for fine steps of 0.2 cm, 1 degree and 0.02x. A step from between grid lines goes to the next line in its direction.
- **Keys:** `[` `,` and `]` `.` turn; `-` and `=` size; the arrows nudge (tank-relative: left, right, back, front); Ctrl+Z and Ctrl+Y undo and redo (chords on a held Ctrl, so Z and Y alone do nothing). None of them clash with the existing keys; they act only in construction mode.
- **The HUD:** the item panel on the left, the construction panel on the right (what to do now, the item in hand or selected, whether it fits and why not, its size, scale, turn and position, nudge buttons), and a construction toolbar in place of the usual one. Buttons that can't act now are disabled. A detail panel opened in construction mode takes the right side until it is closed. Panels are now as tall as their content, then scroll.
- **A richer starting aquascape** (17 items): three river stones as the focal group left of centre, a diagonal branch on the right, a low slate slab, Vallisneria along the back, three Java ferns and two carpet patches in the front corners, leaving open water in the front middle. It passes the placement rules (setup validation checks it), and the fish tests' slice fixture mirrors it.
- Substrate editing and equipment placement stay out of construction mode for now (equipment is Phase 4).
- **Phase 2 acceptance** ("player can create and save a simple aquascape") is met in automation: construction mode places, edits and removes items in a world (`Aquaria.World.ConstructionMode`), and aquascape edits save and load (`Aquaria.World.Aquascape`, M5). It has not been checked on screen. Of Phase 2's scope, substrate and equipment placement remain open.

### Completed
- **`Aquaria`:**
  - `Scape/`: `AquariaConstruction` (ray to floor, picking along a ray, snapping) and `UAquariaConstructionComponent`.
  - The tank actor: the ghost and selection markers, an item hidden while it is moved, `WorldRayToLocal`.
  - Input: the B toggle, fourteen construction commands and a held-Ctrl action for the chords (47 key mappings); the click routes to construction mode while it is on.
  - UI: `FAquariaConstructionView` (pure view builder), the item panel, construction panel and construction toolbar in `SAquariaHud`, the toolbar's Build button, and the HUD's binding to the component (refresh on change, messages as feedback). The controls hint lists B.
  - `Data/tank_setup.json`: the new starting aquascape, imported into the startup map.
- **5 new automation tests, 114 in total:**

  | Area | New tests |
  |---|---|
  | Ray to floor, picking, snapped and fine steps (`Aquaria.Scape.Construction.*`) | 2 |
  | The construction panels' content (`Aquaria.UI.Panels.ConstructionView`) | 1 |
  | The construction panels and their buttons in the widget (`Aquaria.UI.Hud.ConstructionPanels`) | 1 |
  | Construction mode in a world: placing, refusals, selecting, editing, moving, undo, redo, removing, snapping, Esc, the keys and the HUD (`Aquaria.World.ConstructionMode`) | 1 |

  Existing tests now also cover the construction keys (`Aquaria.UI.InputBindings`) and the richer starting aquascape (the slice fixture and the startup tank's obstacles).
- **Docs:** `TECHNICAL_ARCHITECTURE.md` §9 and §11.

### Review
An independent review read the M6 changes. It found the ray, picking and snapping maths, the component's states and delegate lifetimes, the key mappings (no clashes; Z and Y fire nothing alone), the widget's rebuild tracking, the view builder's texts, the HUD wiring and the slice fixture's data correct. Its findings, all confirmed in the code and fixed:
- **A nudge of the item in hand was lost on the click**, which re-aimed it at the cursor. A click along the ray last aimed along now places it where it is; the panel's nudge buttons are for placed items only.
- **A load while moving** kept the ghost of the state before the load, and the next click would have written it over the loaded item. A load now puts back the item being moved, with a message.
- **Pointing at the foot of a glass wall always gave a red ghost** (the point lay on the glass). Items are now kept inside the glass.
- **Leaving construction mode** by B, Done or a stopped tank said nothing (the last message stayed on screen). Leaving now always says so.
- Undo or redo with nothing to undo put back an item being moved; a failed removal gave no message; `MaxReachCm`'s doc claimed it limits the floor; the selection marker made a new material instance on each selection; a comment and two doc lines were wrong.
- **Tests added:** a nudge kept by the click, the foot of the back glass, a load while moving, undo with nothing to undo, and leaving with B while moving.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **114 of 114 passed**, with no warnings (`succeededWithWarnings` 0) and no error lines in the run's log.
- `ImportContent.py` ran OK with the new starting aquascape; a second run changed nothing (every file under `Content` hashed the same).
- Not verified: anything on screen (see Known issues).

### Known issues
- **Nothing rendered has been seen.** The ghost's colours and translucency, the selection marker, the panels' layout and the new aquascape's look are untested on screen; this machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view. The cursor's deprojection is the engine's and isn't exercised headless; the tests aim along world rays instead.
- **Esc also stops PIE** in the editor (its own binding). In a packaged game it is construction mode's alone.
- **Nudges are tank-relative**, not camera-relative: from a turned camera, "left" is still towards the tank's left glass.
- The HUD's buttons don't take keyboard focus, so the panels are reached by mouse and hotkeys, not by Tab.
- Items can't stack, and picking treats each item as its placeholder's box (a cone or a sphere is picked a little outside its shape).
- **Open from earlier milestones:**
  - Move the repository to a short path such as `D:\Dev\Aquaria`; the longest path is 217 of Windows' 260 characters.
  - The 75% framing goal meets the 2.4:1 slice tank at 61% of a 16:9 view (76% at 21:9, 55% at 16:10, 46% at 4:3).
  - The M2 bound on pellets shown per fish holds only while every fish is equally hungry.
  - Save identity beyond `TankId` (Level Instances, child-actor tanks).
  - The filter check measures against the intake strainer's capsule (2 cm below the drawn strainer).

### Next
- Phase 3, expanded ecosystem, in four milestones: M7 plants in the simulation (growth, light, nutrient uptake, oxygen, trimming), M8 algae pressure and clarity, M9 fish health, stress and compatibility (including schooling), M10 more water chemistry (pH drift with alkalinity).

---

## 2026-12-05 — M5: Aquascape model (Phase 2 begins)

### Decisions
- **Aquascape items are data.** `Data/scape_items.json` defines each item (rock, driftwood, plant or decoration): its shape, base size, how far it sinks into the substrate, its scale range, a placeholder colour and, for plants, the zone it suits. The import turns them into `UAquariaScapeItemDefinition` assets and a `UAquariaScapeCatalog` per tank. Six placeholder items for now: a river stone, a slate slab, branch driftwood, java fern, vallisneria and a dwarf carpet plant. Their sizes and shapes are development placeholders until the Blender meshes exist.
- **The aquascape is tank state, saved.** Each tank's state holds its placed items (id, definition, position, yaw, scale). The setup's aquascape is only the starting one: after that, what the player builds is what is saved and shown. The simulation doesn't use the items yet; plants will in Phase 3.
- **Save version 2.** A version 1 save is upgraded on load: its tanks take their setup's aquascape when they run, with a log line.
- **One set of placement rules** (`AquariaScapePlacement`) serves setup validation and the player's edits, so a starting aquascape can never break a rule the player is held to. Items rest on the substrate, stay 0.5 cm inside the glass and under the surface, keep 1 cm from the filter's intake and return, and hardscape doesn't overlap hardscape or plants; plants may overlap plants. At most 48 items a tank. Every refusal says what to change ("… would reach the water's surface: it is 12.5 cm too tall here. Make it smaller.").
- **Undo and redo** keep the last 100 edits of a tank as before-and-after pairs. A load or the end of play clears them, since they described another state.
- **Fish swim around the items.** Each item becomes up to four capsules along its longest side. The fish take new obstacles without restarting, and a fish left inside a new item is pushed out.
- **Stable ids.** A starting item's id is derived from the tank id, its definition and its ordinal among items of that definition, so reordering the setup keeps ids. Items the player places get a new random id.
- Placing and editing go through the tank actor; the construction mode UI that uses them is M6.

### Completed
- **`AquariaSim`:** `FAquariaScapeItemState`, the tank's `ScapeItems` and `bScapeFromSetup`, `FAquariaSimulation::PutScapeItem`, `RemoveScapeItem` and `SetScape`, and their state validation.
- **`Aquaria`:**
  - `Data/`: `UAquariaScapeItemDefinition` and `UAquariaScapeCatalog`, with validation.
  - `Scape/`: `AquariaScapePlacement` (rules, footprints, obstacles, shape transforms) and `FAquariaScapeHistory`.
  - The tank setup's `ScapeCatalog` and `Scape` replace its rocks; setup validation checks every starting item.
  - The tank actor draws the live aquascape (one instanced mesh per definition), places, moves, removes, undoes and redoes items, and updates the fish obstacles. The subsystem's `OnScapeChanged`.
  - Save codec version 2 and the 1→2 step.
  - `ImportContent.py` imports the items and the catalog; the startup tank's three stones are now aquascape items.
- **8 new automation tests, 109 in total:**

  | Area | New tests |
  |---|---|
  | Placement rules, footprints, obstacles, undo history (`Aquaria.Scape.*`) | 4 |
  | Item definition validation (`Aquaria.Content.ScapeDefinitionValidation`) | 1 |
  | The simulation's aquascape edits (`Aquaria.Sim.Host.ScapeItems`) | 1 |
  | Fish obstacles changed without a restart (`Aquaria.Fish.School.ObstaclesChangeWithoutRestart`) | 1 |
  | Placing, moving, removing, undo and redo, save and load, a version 1 save and an unknown item in a world (`Aquaria.World.Aquascape`) | 1 |

  Existing tests now also cover the save layout, state validation, the starting aquascape's ids and placement problems, and the imported items.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` §11, `SIMULATION_MODEL.md` (food settles on aquascape items).

### Review
An independent review read the M5 changes. It found the footprint and overlap geometry, the resting heights and clearances, the 1→2 migration and strict reading, setup validation's agreement with the runtime check, the delegate lifetimes and the runtime components correct. It raised eight minor findings, two doc findings and three test gaps; all were confirmed in the code and fixed, except one part of one finding (below):
- **Log spam:** the unknown-item warning was logged again on every aquascape edit after loading such a save. It is now logged once each time the number of unknown items changes.
- **Undo could overwrite an edit made without the history**, unchecked (an item moved, or another put in its way, through the subsystem). Undo and redo now check that the item is still as the edit left it and that the target passes the placement rules; otherwise they change nothing, clear the history and log a warning.
- **Listeners saw the history out of date:** `OnScapeChanged` fired before the edit was recorded. The history is now updated first, and put back if the simulation refuses.
- **A reused id could make the game unsaveable** (an item id another tank already uses). The simulation now refuses a new item whose id anything in it already uses, and `SetScape` likewise. `PlaceScapeItem` now gives a reason for every refusal, including a tank that isn't running (`NotApplied`).
- **Fish and pellets after an edit:** a fish right under a new item could stay inside it (the push pointed into the floor), and a pellet a new item covered was clamped to the floor inside it. Such a fish now moves to a free spot in its band, and such a pellet goes on top of the item.
- **Flat items' obstacles stood above them:** a 2x carpet's capsules reached 3 cm above it, in the fish's way. A row of capsules thicker than its item is now lowered so its tops meet the item's top. The rest of that finding is not fixed: the filter check measures against the intake strainer's capsule, whose rounded end reaches 2 cm below the drawn strainer, so a large carpet right under the strainer is still refused (known issue).
- **A tank that doesn't run** drew its setup's items without guarding against bad values, and gave a save-specific warning. Both fixed. The subsystem now clears `OnScapeChanged` on shutdown.
- **Docs:** `ValidateTank`'s checks and the id rules now say what the code does (two starting items of one definition swap ids if swapped in the list).
- **Tests:** a test message read its error list before it was filled; the world test now puts a plant over a fish, undoes after outside edits, and checks that refused edits broadcast nothing and that the warning isn't repeated.

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **109 of 109 passed**, with no warnings (`succeededWithWarnings` 0) and no error lines in the run's log.
- `ImportContent.py` ran OK and created the aquascape assets; a second run changed nothing.
- Not verified: anything on screen (see Known issues).

### Known issues
- **Nothing rendered has been seen.** The items are drawn with the engine's basic shapes (sphere, cube, cylinder, cone) in placeholder colours; this machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view.
- **No construction UI yet:** the player can't place items until M6. The tank actor's editing API is tested headless.
- **Substrate and equipment placement** are not aquascape items: the substrate is the tank's, and equipment placement belongs with Phase 4.
- Footprints are circles or rectangles and obstacles are capsules: a placeholder for the real meshes' collision. Items can't stack (a stone on a slab).
- The filter check measures against the intake strainer's capsule, whose rounded end reaches 2 cm below the drawn strainer's flat end. So an item right under the strainer is refused about 2 cm earlier than it needs to be.
- **Open from earlier milestones:**
  - Move the repository to a short path such as `D:\Dev\Aquaria`; the longest path is 217 of Windows' 260 characters.
  - The 75% framing goal meets the 2.4:1 slice tank at 61% of a 16:9 view (76% at 21:9, 55% at 16:10, 46% at 4:3).
  - The M2 bound on pellets shown per fish holds only while every fish is equally hungry.
  - Save identity beyond `TankId` (Level Instances, child-actor tanks).

### Next
- M6: construction mode UI: item panel, placement ghost under the cursor, rotate, scale, move, delete, undo and redo, the selected item's properties and the reasons a placement is refused.

---

## 2026-12-05 — M4: Save and load (completes Phase 1)

### Decisions
- **JSON, written field by field** (`AquariaSaveCodec`), not `USaveGame` or reflection. The file is readable and diffable, a renamed C++ member can't silently change it, and old layouts can be upgraded on the JSON before it is read. Numbers carry 17 significant digits, so a loaded state is bit-for-bit the saved one and simulates on identically.
- **Versioned with migrations.** `schema_version` is 1. `FAquariaSaveMigrator` upgrades one version at a time; a save from a newer game is refused, never guessed at.
- **Strict reading, every problem reported.** A missing or mistyped field, a bad id, a value outside its range (NaN included), or an id used twice anywhere in the save refuses the whole file, with each problem's place in it. Unknown fields are ignored. The range checks are `AquariaStateValidation` in the simulation module, so the rules sit beside the state they protect.
- **Never lose a good save, and never delete a file the game can't read.** A save is written to a temporary file and read back before it replaces anything. The previous save becomes the backup only if it can be loaded; otherwise it is kept apart (`<slot>.damaged.json`, or `<slot>.newer.json` for a newer game's save) and the good backup stays. A backup that can't be loaded is kept apart too before it would be replaced. The game refuses to write an empty save or a state it could not load again.
- **Load falls back to the backup** when the latest save can't be used, and says so.
- **Load replaces state in place**, without reloading the level: a load is quick, and tanks that exist in the world keep their actors. Tanks in the save but not in the world are kept and simulated (a sublevel not loaded yet will find its state); tanks in the world but not in the save keep theirs. Nothing changes unless the whole save is valid.
- **Identity is the tank id** and the ids derived from it. A tank running under a temporary id (a duplicated id) is never saved, and a save can't write into it.
- **Filter model values are saved with the filter** and not refreshed from the data assets on load, so tuning content never changes an aquarium in progress.
- **Not saved:** fish positions and pellets, the camera, the UI, the water history and step reports. They are presentation and are rebuilt.
- **For the player:** one quick slot. F5 or the toolbar saves; over a save this session neither made nor loaded, it asks first. F9 or the toolbar's Load asks first and loads on a second press 0.4 to 5 s later, since loading loses everything since the save. Nothing loads by itself; the HUD offers an existing save when it starts. What saving and loading say is shown even with the UI hidden.

### Completed
- **`AquariaSim`:** `AquariaStateValidation::ValidateTank`; `FAquariaSimulation::ReplaceTank`.
- **`Aquaria`:**
  - `Save/`: `FAquariaSaveData`, `AquariaSaveCodec` and `FAquariaSaveMigrator`, `FAquariaSaveStorage`, `UAquariaSaveSubsystem`.
  - The simulation subsystem's `CaptureSaveData`, `ApplySaveData`, `OnTankReplaced` and `IsTankSaved`.
  - The tank actor builds its fish from the live state and rebuilds them when a load replaces it.
  - The HUD's Save and Load (toolbar buttons and feedback), the F5 and F9 inputs, and the start-up offer of an existing save.
- **7 new automation tests, 101 in total:**

  | Area | New tests |
  |---|---|
  | State validation and replacing a tank (`Aquaria.Sim.Save.*`, `Aquaria.Sim.Host.ReplaceTank`) | 2 |
  | Codec round trip and bad files, migrations, files on disk (`Aquaria.Save.*`) | 4 |
  | Save and load in a world: F5, F9 twice, backup fallback, newer-version refusal, temporary-id tanks, the start-up offer (`Aquaria.World.SaveAndLoad`) | 1 |

  The input test checks the two new keys; the HUD widget test checks the Save and Load buttons.
- **Docs:** `TECHNICAL_ARCHITECTURE.md` §8 and §11 (*Save and load*, identity rules), `SIMULATION_MODEL.md` §3, §9 and §10.

### Review
An independent review read the M4 changes. It found the codec complete, the validation consistent with every state the simulator can produce, `ApplySaveData` all-or-nothing, and the delegate lifetimes and expected-log counts correct. It raised one important finding and five minor ones; all were confirmed in the code and fixed:
- **An empty save could replace a good one.** With no tank running (a setup broken by a content change), F5 wrote an empty save and pushed the real one into the backup; a second F5 lost it. Saving now refuses when no tank runs. A save on disk that the session neither made nor loaded (a new session that saves before loading) now asks before it is replaced.
- **A newer game's save was called "damaged"** and could be overwritten later. Saves are now classified (usable, damaged, from a newer game); the messages say which, and files that can't be loaded are kept apart under names that never overwrite each other, also when they sit in the backup.
- **A failed rename could lose the backup** while the message said nothing changed: the engine's replacing move deletes the destination first. The old backup is now renamed aside and put back on failure (tested by holding the latest save open).
- **A hand-edited id of 1024 characters or more crashed development builds** when it became an engine name, on load, on save and at every start. It is now refused with a message.
- **With the UI hidden, F9's question was invisible**, so a second press could load without warning. Save and load feedback now shows in showcase mode.
- **Tests that could pass with the feature broken:** the trend reset was only tested by loading an earlier time, which resets anyway. It is now also tested by loading a later save with one fish fewer, which also covers dropping the selected fish. The refusal of a save naming a temporary id is now tested with a hand-made save.
- Nits fixed: the read-back comparison is case-sensitive; value errors name their tank's place in the file; slot names can't be Windows device names. One nit is left as a known issue (ids are unique per kind, not across kinds).

### Verification (executed on this machine)
- Editor and game targets: built with no warnings or errors, after the review fixes.
- Full automation suite: **101 of 101 passed**, with no warnings (`succeededWithWarnings` 0) and no error lines in the run's log. The save tests write to their own folders under `Saved/Automation/SaveTests` and remove them.
- Not verified: anything on screen. The Save and Load buttons, their confirmations and the feedback line are tested headless.

### Known issues
- **Nothing rendered has been seen** (as in M3): the Save and Load buttons and the feedback line are tested headless only. This machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view.
- **Save identity beyond `TankId`** is still open: Level Instances, tanks spawned by Child Actor Components, and a tank cut from one map into another (`TECHNICAL_ARCHITECTURE.md` §11, *Identity rules*). A child-actor tank's saved state never finds its tank again and stays in later saves as a tank with no actor.
- **One slot**, no save browser, no autosave. A save menu belongs with the settings and front-end work in Phase 6.
- **Where a packaged game saves** (beside the game, or in the user's local app data) is decided at packaging, Phase 6.
- Files kept apart (`.damaged`, `.newer`) are never cleaned up by the game; they only build up when files are damaged or a newer version shared the save folder.
- Ids must be unique within their kind and across tanks; a fish id equal to a filter id in the same tank passes. Nothing looks ids up across kinds, so this is harmless today.
- **Open from earlier milestones:**
  - Move the repository to a short path such as `D:\Dev\Aquaria`; the longest path is 217 of Windows' 260 characters.
  - The 75% framing goal meets the 2.4:1 slice tank at 61% of a 16:9 view (76% at 21:9, 55% at 16:10, 46% at 4:3).
  - The M2 bound on how many pellets each fish is shown holds only while every fish is equally hungry. Once hunger differs between fish (Phase 3), no fixed bound holds; the total stays within half a pellet of the food eaten.

### Next
- Phase 2: aquascaping and tank editing (substrate, rocks, driftwood, plants placed and saved by stable id), starting with M5.

---

## 2026-12-05 — M3: Water, filtration and fish panels

### Decisions
- **The UI is Slate, built in C++** (`SAquariaHud`), with no widget assets. It builds and is tested headless, and it can be restyled later or wrapped in UMG for designers. A UMG/Blueprint skin stays possible because the widget only shows a pushed state.
- **Event-driven refresh.** Simulation events mark the UI out of date; a 0.25 s real-time timer refreshes it only then. New values are written into the widgets already shown. A part is rebuilt only when its structure changes (layout, colours, a button's action, highlight or tooltip), and never while a mouse button is held on the HUD, so hover, tooltips, scrolling and clicks survive refreshes.
- **View builders are pure functions** (`FAquariaWaterView`, `FAquariaFiltrationView`, `FAquariaFishView`) over simulation state, tested without a world. Widgets hold no simulation rules.
- **The aquarium stays dominant.** One compact status strip (top left) and a toolbar (bottom). One detail panel at a time on the right, 400 px wide, closed by default. H hides everything (showcase mode).
- **Water bands are gameplay thresholds** in one struct, `FAquariaWaterGuidance` (`SIMULATION_MODEL.md` §8.1). Temperature and pH are judged against the least tolerant species present. Clarity is rated separately and never counts toward the water band: clear water can still be toxic.
- **Every warning gives a cause and an action.** The cause depends on the tank: no filter, filter off, bacteria still maturing (each stage's maturity shown), low flow. The nitrate text says the filter does not remove it and water changes do.
- **Filtration panel** shows each filter's status, flow against its rating, turnover, power and energy used, each medium's condition, and per day what the filter does to the water: particles caught, ammonia turned into nitrite, nitrite into nitrate. Chemical media say plainly that they are not simulated yet and offer no actions.
- **Destructive maintenance asks first.** A tap-water rinse (kills about 60% of the bacteria) and replacing media arm on the first click and need a second click 0.4 to 5 s later, so a double-click never confirms. A gentle rinse in tank water and water changes don't ask.
- **Readings are rounded toward their own band**, so a value just under a threshold never prints as the threshold (0.246 mg/L of ammonia shows 0.24, Good; not 0.25, Good).
- **Fish inspection.** Left click picks the fish nearest the cursor's ray. The fish panel lists the fish (named per species, "Tetra 2") with their status, and shows the selected fish's identity, needs (hunger, size, temperature, pH, group size, water quality), profile and care notes, with suggestions. Health and stress aren't simulated yet, and the panel says so.
- **Keyboard:** Tab cycles the panels and H hides the UI, besides the M2 keys. Buttons don't take keyboard focus, so Space, Tab and F always reach the game. That means the panels' buttons can't be reached by keyboard yet (see *Known issues*).
- **Water history** is sampled every 10 game minutes and keeps 24 hours, for trends and sparklines. It is presentation only and isn't saved.

### Completed
- **`AquariaSim`:**
  - `FAquariaWaterGuidance` and `FAquariaWaterAssessment` (with validation at startup).
  - `FAquariaSimulation::ChangeTankWater` and `CleanTankMedia`, which refuse unknown ids and bad fractions.
  - `FAquariaFiltration::GetBacterialMaturity` for each bacterial stage.
- **`Aquaria`:**
  - `AAquariaHUD`, `SAquariaHud`, the three view builders, `AquariaUIFormat`, `FAquariaWaterHistory` and `FAquariaConfirmGate`.
  - The subsystem's `ChangeWater` and `CleanFilterMedia`, which broadcast `OnTankChanged`.
  - Fish picking (`FindFishAlongWorldRay`) and the Select, CyclePanel and ToggleUI inputs. The game mode uses the new HUD; the debug overlay stays behind F3.
- **11 new automation tests, 94 in total:**

  | Area | New tests |
  |---|---|
  | Water guidance and maintenance actions (`Aquaria.Sim.*`) | 3 |
  | View builders, formatting, history, confirmation (`Aquaria.UI.Panels.*`) | 6 |
  | HUD widget (`Aquaria.UI.Hud.*`) | 1 |
  | HUD in a world: panels, actions, picking, history (`Aquaria.World.HudPanelsAndPicking`) | 1 |

  The ownership and input tests gained maintenance and key checks.
- **Docs:** `SIMULATION_MODEL.md` §6 and §8.1, `TECHNICAL_ARCHITECTURE.md` §9 and §11.

### Review
An independent review read the M3 changes. It raised 8 findings; all were confirmed in the code and fixed:
- **Stale buttons.** The widget compared only texts, so toolbar and chip highlights, and the action each button had captured, could go stale. After Tab opened the water panel, the Water button opened it again instead of closing it. A part's structure signature now includes each button's action, highlight and tooltip.
- **Swallowed clicks.** Refreshes rebuilt every part whose values changed (the clock changes every step), and a button rebuilt between press and release loses the click. Values are now written in place, and a needed rebuild waits while a mouse button is held on the HUD.
- **Double-click confirmed destructive actions.** The second click must now come at least 0.4 s after the first. A "Confirm" label now reverts within 0.1 s of expiring (it was up to 1 s).
- **False alarm on a new tank.** The filter showed "Danger, flow 0%" until the first step, because flow was only computed by steps. `InstallFilter` now computes it.
- **Rounding against the band** at thresholds; fixed as described above.
- **A test could crash** instead of failing if picking regressed; it now checks the index.
- **Wording:**
  - A filter with no biological media no longer says its bacteria are "establishing".
  - The water-change texts account for nitrate in the source water (0 by default).
  - Chemical media that host bacteria say so.
- **Clicks on the clock and alert chips** fell through to fish picking.

The review found no problems in the threshold boundaries, unit conversions, the maturity refactor, scroll restore, delegate and timer lifetimes, or the expected-log counts.

### Verification (executed on this machine)
- Editor target: built with no warnings or errors, both with and without the M4 work in progress in the tree.
- Game target (`-Target Aquaria`): built with no warnings or errors.
- Full automation suite: **94 of 94 passed**, with no warnings (`succeededWithWarnings` 0). One earlier run failed my new confirmation test, because 400.4 − 400.0 falls just under 0.4 in floating point; the test now uses a clearly later time.
- Not verified: anything on screen. The HUD's texts, actions, in-place updates and confirmation are tested headless; its look is not (see below).

### Known issues
- **Nothing rendered has been seen.** The layout, colours, contrast and readability over the aquarium are unverified. This machine's GPU (Intel UHD 630, deny-listed driver, over RDP) can't run the game's view. The widget's content and actions are tested headless, but how it looks needs a GPU machine.
- **Keyboard navigation of the panels' buttons** isn't possible yet: the buttons don't take focus, so that the game's keys keep working. Every action has a mouse path, and the main ones have hotkeys. Full keyboard and gamepad navigation belongs with the accessibility work in Phase 6.
- Fish health and stress aren't simulated, so a fish's status comes from its needs and the water bands. Chemical media aren't simulated. Temperature and pH are fixed per tank. Media are named from their ids ("Coarse sponge").
- Chemical media offer no cleaning actions. That is right while their chemistry isn't simulated, but a chemical medium that also hosts bacteria couldn't be rinsed. No current data has such a medium.
- While values change (the simulation running), a panel's texts update in place; the panel itself is rebuilt only for structural changes. Hover and tooltips on those rebuilds still reset, which matters only when a band or action changes.
- **Open from earlier milestones:**
  - Move the repository to a short path such as `D:\Dev\Aquaria`; the longest path is 217 of Windows' 260 characters.
  - The 75% framing goal meets the 2.4:1 slice tank at 61% of a 16:9 view.
  - The M2 bound on how many pellets each fish is shown holds only while every fish is equally hungry, as they still are. Once hunger differs between fish (Phase 3), no fixed bound holds; the total stays within half a pellet of the food eaten.

### Next
- M4: save and load: a versioned save keyed by stable ids, with migration, completing Phase 1.

---

## 2026-12-05 — M2: The slice in the world (tank, filter, fish, feeding, camera)

### Decisions
- **Presentation shows the simulation and never drives it.**
  - The tank actor is a view of one tank's state, which lives in `UAquariaSimulationSubsystem`.
  - The simulation decides who eats what (`FAquariaFeedResult`). The visible pellets show that outcome in whole 5 mg pellets, with the rounding carried between feedings; see `Docs/SIMULATION_MODEL.md` §6.1.
  - Fish keep swimming while the simulation is paused.
- **Placeholder visuals** use engine basic shapes and the engine's translucent debug material. Real art comes later through the Blender pipeline. The front glass is left out of the placeholder, so it can't haze the main view.
- **Fish movement** is a plain C++ class, `FAquariaFishSchoolSim`, working in tank-local cm.
  - It is deterministic for the same fish ids and frame times, and tested without a world.
  - Soft avoidance keeps each fish's whole drawn body clear of the glass, substrate, surface, rocks and pipes. Hard corrections are a counted fallback.
- **Filter:**
  - The slice uses one compact canister on the stand's shelf, with thin pipes at the back of the tank.
  - Hang-on-back and internal filters are simulated but not drawn yet, and setup validation warns about them.
  - The stand-fit check uses the same layout constants that draw the cabinet.
  - Setup validation rejects what the placeholder can't draw. Sizes within 1e-6 cm of a limit pass, since sums of decimal sizes carry floating-point error. Each size rejection names the size needed, rounded up to 0.01 cm from 0.4 of that tolerance below the need, so the size as read always passes and a rejected size never prints as the size named; it prints the current size to the nearest 0.000001 cm (a rejected size within half a millionth of passing can print as a size that passes, never as the size named). The stand message also lists the parts of the height it names; for a canister height 0.4 to 0.5 millionth above a hundredth, which prints rounded down, those parts add up to the hundredth below the one named. The slice passes every check by a wide margin. The checks reject:
    - a canister narrower than 2 × (3 × 0.8 + 0.5) / 0.75 = about 7.733 cm (the message rounds this up to 7.74), whose pump head can't take the two hoses side by side;
    - a canister that doesn't fit the stand: too tall for the shelf, or too wide or deep for the cabinet;
    - a tank too narrow for the intake and return pipes to stay 0.5 cm apart. This is a simplified rule that can ask for up to about 2 cm more than a particular water level needs. The slice canister needs 19.46 cm, below the 20 cm minimum tank width;
    - a tank with less than 20 cm of water above the substrate, which the intake strainer needs to stay covered.

    Setup validation also rejects a rock in the way of the intake pipe or the return pipe; that message names the rock (centre and radius), not a size.
- **Stand:** stands taller than 9 cm are drawn as a cabinet with a shelf. Lower stands are drawn as a solid plinth, so the tank always stands on the floor.
- **Feeding pellets** carry each fish's rounding from one feeding to the next, so fish with equal meals take turns at the odd pellet. They also carry the rounding of how many pellets were eaten, so the meal pellets shown stay within half a pellet of the food eaten. In M2 every fish is equally hungry, so meal proportions are fixed (a share that floating point puts an ulp short of a whole number counts as whole), and each slice fish is shown its share of the meal pellets to within 4/3 of a pellet for feedings of at most 115 meal pellets, which covers the slice's portion of 60 (half a pellet when all 60 pellets of every feeding are eaten). Once meals change between feedings (M3), no fixed bound holds; see *Known issues* and `SIMULATION_MODEL.md` §6.1.
- **Content is data-driven.**
  - `Data/species.json`, `Data/filter_models.json` and `Data/tank_setup.json` become data assets and the startup map's tank through `Scripts/Editor/ImportContent.py`.
  - The JSON's `tank_id` is the startup tank's identity.
  - The import writes nothing unless every check passes, and a repeat run changes nothing. Value ranges are checked only by the C++ `Validate()` functions.
- **Tank identity rules:** see `Docs/TECHNICAL_ARCHITECTURE.md` §11. A copy is a new tank, a moved tank keeps its id, and PIE keeps the id.
- **Input** uses Enhanced Input actions and a mapping context created in code, with no input assets.
- **Speed presets:** ×60 (one game minute per second), ×600, ×3600 and ×21600.
- **Feed command:** one portion is 25% of the tank's daily ration, at least 10 mg.
- **Slice balance:** filter bacteria 40 + 400 mg N/day, sponge capacity 4000 mg. The sweeps are in `SIMULATION_MODEL.md` §7.1. A kept tank reads zero ammonia and nitrite, while neglect and mistakes show up as readings.
- **Debug overlay (F3):** text only, standing in until the M3 panels. It is rebuilt on simulation events, not every frame.

### Completed
- **`AquariaSim`:**
  - `FAquariaSimulation` holds every tank of a world by id, stepped by one clock.
  - `Feed` reports an `FAquariaFeedResult` through an optional out-parameter; it still returns the food eaten, mg.
  - `AquariaIds` derives stable child ids. `FAquariaSpeciesSimSpec` is what the simulation needs from a species.
- **`Aquaria`:**
  - The simulation subsystem.
  - The tank actor: glass, water, substrate, stand and rocks, with bounds and volume from its geometry.
  - The filter component, the fish school, the orbit camera pawn, the player controller and input set, and the debug HUD.
  - Species and filter-model data assets, each with validation.
- **Content:**
  - Three placeholder species as data assets: neon tetra ×12, bronze corydoras ×6 and pearl gourami ×2 (20 fish, 60 g).
  - The compact canister filter model.
  - The startup map's tank: 120 × 45 × 50 cm inside, holding 226.8 L.
- **57 new automation tests, 83 in total:**

  | Area | New tests |
  |---|---|
  | Camera | 7 |
  | Content | 10 |
  | Fish | 14 |
  | Simulation host, ids and species | 8 |
  | Slice scenarios | 3 |
  | Input and overlay | 4 |
  | World | 11 |
- **Docs:** `TECHNICAL_ARCHITECTURE.md` §11, `SIMULATION_MODEL.md` §6.1 and §7.1, and the editor-script contract in `CLAUDE.md`.

### Review
- An adversarial review of M2 raised 24 findings: 19 were confirmed and fixed, and 5 were refuted. The main fixes:
  - Cut-paste and Move to Level gave a tank a new id.
  - A failed import reported success and could leave content half-written.
  - The tank setup wasn't validated on import.
  - A feeding shown while earlier food was still in the tank could show the wrong fish eating.
  - The camera limits were wrong for a turned tank.
  - The filter-fit rule didn't match the drawn cabinet.
  - Several tests couldn't fail when the behaviour they named was broken.
- A second review checked those fixes. It raised 10 findings; all 10 were confirmed and fixed:
  - **Cut-paste still gave a new id.**
    - The editor's paste calls `PostDuplicate` after `PostEditImport`, which replaced the id the import had kept.
    - It also calls `PostEditImport` twice for each actor. That was found only once the test drove the editor's own copy, cut, paste and undo; a hand-written call sequence had hidden it.
  - **The list of released ids fell out of step with undo and Blueprint reinstancing.**
  - **Equal fish always lost the same rounding ties.** In the slice, 6 of the 12 neons never got a meal pellet. Rounding now carries over between feedings.
  - **In narrow tanks the intake and return pipes were drawn through each other.** The hoses are rerouted, and validation rejects tanks that are too narrow or too shallow for the pipes.
  - **Stands of 9 cm or less weren't drawn**, so the tank floated above the floor.
  - **Five tests couldn't fail for the regression they named.**
    - The camera bindings were counted, never run.
    - Two feeding checks took their expected values from the function under test, and no test checked that function on its own.
    - The live-tank guard on a pasted id never decided a result.
    - The speed-key check started at the speed it expected.
- A third, read-only review checked the second round's fixes. It raised 23 findings; all 23 were confirmed and fixed:
  - **Feeding (5).**
    - Rounding credits were clamped to ±1, which threw owed pellets away, so a fish's running error could grow without bound. Credits are no longer clamped.
    - The rounding test couldn't detect lost credit. No test checked that a running school carries its credits between feedings (`Aquaria.World.SchoolCarriesPelletRounding` now does).
    - The pellet-rule test inputs couldn't tell the documented rules (round the total up, round the eaten share) from plausible wrong ones.
    - Very large meals overflowed the meal total, and every eaten pellet became waste. Meals are now compared relative to the largest.
  - **Filter (5).**
    - Canisters under about 7.733 cm across were accepted, although the return hose then stopped outside the pump head. They are now rejected.
    - The stand messages didn't name the tank size needed, and the pipe-width message overstated what the rule guarantees. Both are reworded.
    - Rocks weren't checked against the intake and return pipes.
    - The sweeps couldn't catch a strainer or nozzle regression. They now check both, and vary the glass thickness.
  - **Identity (5).**
    - Tanks spawned by a Child Actor Component had no stable id, and a template could give every spawned tank the same id. Templates now carry no id, and a child-actor tank gets a new id each time it is spawned, with a validation warning.
    - "Reset to Blueprint Default" wiped a Blueprint tank's id. `TankId` is no longer an editable property, so the reset skips it.
    - A released id outlived a discarded cut. It is now forgotten when its level leaves the editor unsaved.
    - No test reached a Blueprint tank's undo path, or the transient level that a cut or Move to Level uses when the selection spans several levels. Both were then tested, the transient level with a stand-in world (since the fifth review, through the editor's own multi-level cut).
  - **Tests (8).**
    - Zoom steps, inverted orbit pitch and the pan keys' second axis weren't tested.
    - A viewport-width check couldn't fail.
    - No test caught a drawn cabinet cutting through the canister.
    - The editor identity test cleared the undo history of any open editor. It now runs only unattended, in the editor context.
    - The other three overlap the feeding findings above.
- A fourth, read-only review checked the third round's fixes. It raised 19 findings; all 19 were confirmed and fixed:
  - **Identity (4).**
    - Hiding a sublevel counted as the level leaving the editor, so a cut from it was forgotten even when saved. The editor keeps a hidden level in its world; only a level that actually leaves is settled now.
    - The next unrelated world cleanup (a PIE session ending, say) forgot a saved cut from a map closed earlier. Each level is now settled once, when it leaves: a saved one stops counting and an unsaved one forgets the cut.
    - Undoing the paste of a moved tank released its id against the destination level only, so discarding the level it was cut from no longer forgot it. A moved tank now keeps the levels it was cut from, and a release lists all of them.
    - The test called the level-removal handler directly. It now adds, hides and removes real streaming sublevels with the editor's own level operations, and a mutation check (the hidden-level guard disabled) fails 15 of its assertions.
  - **Filter (4).**
    - Messages could name a size that was still rejected: 23.7 + 6 + 2.5 − 1 is 31.200000000000003, so a tank set to the 31.2 cm named failed again. Fit checks now pass within 1e-6 cm, messages round the size up to 0.01 cm, and the tests set each named size and expect it to pass.
    - Exactly 20 cm of water was rejected for many decimal depths (32.3 − 12.3 is 19.999999999999996); the 10 cm swim-height check had the same flaw. Both use the tolerance.
    - No test checked the drawn cabinet against the fit check at its limits. The stand test now places canisters exactly at each limit (no cut) and 0.01 cm past it (rejected, and a drawn part cuts into it), with 1 and 3 cm glass.
    - Some doc figures were rounded (7.74 and 19.5 cm). The docs now give the code's values.
  - **Feeding and camera (4).**
    - The docs said the worst pellet rounding error grows slowly with the number of fish that eat. It can approach (n − 1)/2 pellets with changing meals. The docs now say so, and keep "within 4/3" for M2's fixed proportions.
    - The slice's stated worst case (1.31) wasn't the worst: six feedings reach exactly 4/3. The test now replays that sequence and checks it still reaches 4/3.
    - The "a half rounds up" test case couldn't tell half-up from half-to-even; a 4.5-pellet case now does.
    - The pan comments claimed the scene follows the cursor vertically. A vertical drag moves along world Z; the comments now say so.
  - **Docs (7).** The `CLAUDE.md` editor-script contract, media-slot ids (now derived from the medium, not the slot's position), the per-tank `OnTankStepped` delegate, a tank spawned from a live tank as its template (now always a new id), the 1.31 figure's source, two verification rows that claimed more coverage than the tests had (the containment test now checks every frame), and the module table's editor-only dependencies.
- A fifth, read-only review checked the fourth round's fixes. It raised 20 findings; all 20 were confirmed and fixed:
  - **Identity (8).**
    - Reloading or reverting the open map settled an unsaved cut as saved: the reload marks the map unchanged before closing it, and the level's modified flag was taken as the sign of a save. A later paste kept an id the reloaded map still held. A cut now stands only once the user saves its level after it (the editor's save event), and loading a level file that holds a tank with a remembered id forgets the id.
    - The modified flag also failed the other way: a saved deletion could settle as unsaved once its one-file-per-actor package was collected after an undo reset. The save event fixes both.
    - Blueprint reinstancing of a moved tank dropped the levels it had been cut from, which were kept by object. They are now kept by id.
    - Destroying a child-actor tank added a released id that nothing could use. Child-actor tanks no longer release ids.
    - A moved tank whose source was lost counted as released, although a paste makes a copy. It no longer does.
    - The test never went through the editor's own move buffer, and settling a moved tank's levels never decided a result. The test now cuts a selection that spans two levels with the editor's own Cut, saves with the editor's own save, restores a level file and loads it again, reinstances a moved Blueprint tank by compiling it, and takes a level out of its world while it stays in memory. A mutation run that disabled five parts of the identity code, one at a time, failed 11 assertions, at least one for each part.
    - The docs said every Move to Level passes through the buffer level; only a selection that spans several levels does.
  - **Filter (4).**
    - A need just above a hundredth by about the tolerance could name a size that was still rejected: a need of 31.150001 cm named 31.15. Messages now round up from half the tolerance below the need (0.4 of it since the sixth review). The stand check now compares in the same form as the others (stand ≥ need − tolerance), for consistency: the old form (need ≤ stand + tolerance) gave the same result except within about 1e-14 cm, where a power of two lies between the stand and the need.
    - No test pinned the rounding of the stand and pipe messages. Decimal cases now check that each named size is a whole hundredth, passes once set, and is the smallest that does.
    - The log said canisters under 7.74 cm are rejected; the limit is about 7.733 cm.
    - Messages printed sizes with `%g`, so a 44.99999 cm stand read as 45 cm. The fit messages now print sizes to the nearest 0.000001 cm.
  - **Feeding and camera (5).**
    - On the real path the slice's 4/3 bound failed. The species' hungers differ in the last bit, so a share that should be 2 came out as 1.9999999999999996, and a gourami ended 1.5 pellets off. Shares are now floored with a 1e-9 tolerance.
    - The slice test built its meals at a fixed hunger, so it couldn't see that. A new test feeds the slice through the simulation itself; it reads 1.5 without the tolerance (a mutation run fails it) and 1.0 with it.
    - The eaten count was rounded afresh at each feeding, so the meal pellets shown drifted from the food eaten without bound: 16.67 eaten pellets showed as 17 every time, and a third of a pellet never showed. The rounding now carries over, which keeps them within half a pellet. A world test checks that a running school carries it and a restart forgets it, and a mutation run (the school not passing it) fails that test.
    - The slice test's errors alone couldn't catch credits clamped to one pellet. It now also checks each credit against what the fish is owed.
    - The pan doc said a drag moves the scene by the cursor's pixels. During a drag the cursor is hidden and the units are raw mouse counts.
  - **Ids and docs (3).**
    - The fish tests' slice fixture had the filter intake at y = 44 cm; the game draws it at 52. The fixture now takes the water and the pipes from the game's own geometry and filter layout. The containment, roaming and cost rows below come from the corrected fixture.
    - The docs said `Feed` returns an `FAquariaFeedResult`. It returns the food eaten and fills an optional result.
    - The "What ticks" list left out the player controller and the debug HUD. The HUD no longer ticks, and the list names the controller.
- A sixth, read-only review checked the fifth round's fixes. It raised 18 findings: 15 were confirmed and 3 partly confirmed. All 18 were addressed (two pairs were the same finding):
  - **Identity (4).**
    - A level lost before its cut was saved stayed lost for good. Loading its file again and cutting the tank there still made a copy, because nothing cleared the lost entry; and a release refused because of a lost level didn't record the level the tank had just been deleted from. Each id now keeps the levels whose files may still hold it, refusals included, and loading a lost level's file again makes the loaded level its place, so a save there settles it.
    - Loading an old revision of a level for a revision-control diff forgot the id, as an ordinary load does. Diff loads are now ignored.
    - No test made an autosave or saved a level into another file, so dropping either check passed every test. The test now does both, and expects a copy after each.
    - With one file per actor, the event taken as a saved deletion comes before the file is deleted, and the deletion can still fail. The docs now say so and list the failed deletion as a limitation; the code is unchanged.
    - Found while fixing these: a level saved again while it holds a tank with the id (its file loaded again while the moved tank lives) no longer counts as saved without the tank.
    - A mutation run that disabled six parts one at a time (the re-pointing at load, the diff exclusion, the autosave check, the file check, the holder check, and the refused release keeping its level) failed 9 assertions, at least one for each part.
  - **Filter (5).**
    - Two sweep checks of "the smallest hundredth that passes" were too loose to catch a message that skips a hundredth. They now require the hundredth below the named size to fail the fit check itself.
    - Dropping the rounding tolerance from the stand message, using the whole tolerance in the depth message, or printing current sizes with `%g` again would each pass every test. New cases pin each: a 16.06 cm stand (float error that survives ×100), a 41.67 cm depth (a millionth over a hundredth), and current sizes just short of a need printed to the nearest 0.000001 cm (31.149998, 34.399998, 19.459998 cm wide or deep, 19.999998 cm of water).
    - "A rejected size never reads as the size named" was false: a 14.2199995 cm stand, rejected by 1.8e-15 cm beyond the tolerance, printed as 14.22 in a message that named 14.22. Messages now round up from 0.4 of the tolerance below the need, which leaves at least 0.6 of it between a rejected size and the size named; that stand now names 14.23.
    - The note on the stand check's old form overstated the difference. It now gives the cases (within about 1e-14 cm, across a power of two).
    - A test helper's comment sat above the wrong function.
  - **Feeding, camera and docs (9).**
    - The no-meals check passed with the eaten count's carry dropped, because 150 mg is a whole number of pellets. It now eats 151 mg and 1 mg.
    - With no meals, a small eaten amount replaced the carry and a larger one left it. A feeding in which no fish ate now always leaves it unchanged, as the docs say.
    - The slice's 4/3 bound holds for feedings of at most 115 meal pellets; 116 can reach 1.4, and 119 or 120 (the cap) 1.5. The docs now give the condition.
    - The pan doc's units hold for a local mouse only. Over Remote Desktop or with a pen tablet, Unreal derives them from the cursor position, so they are cursor pixels.
    - The fish tests' slice fixture gave the rocks and pipe sizes by hand, so a data change wouldn't reach it. The fixture is now shared, and the startup-map test checks that its water, rocks and pipes equal what the startup tank builds.
    - The cost row left out a run at 0.138 ms. The probe's 4 ms limit is about 29× that run's cost and 38× the final run's (0.105 ms).
    - The 1.500 reading was attributed to the wrong replay.
  - A second mutation run, on the feeding, filter and fixture fixes, made seven changes one at a time; each failed at least one test, 32 assertions in all:
    - the carry replaced when no fish ate: 2 (the 151 mg and 1 mg cases);
    - rounding from half the tolerance: 1 (the 14.2199995 cm stand reads as the 14.22 named);
    - rounding without the tolerance: 13, among them the 31.2, 34.4 and 16.06 rows and both sweeps;
    - rounding from the whole tolerance: 9, among them the 41.67 row and the cases a millionth over a hundredth;
    - sizes printed with `%g`: 5, every current-size case;
    - the fixture with a rock's radius changed, or without the filter pipes: 1 each (the startup-map check).
- A seventh, read-only review checked the sixth round's fixes. It raised 18 findings, 14 of them distinct (four were raised twice): 11 confirmed and 3 partly confirmed. All were addressed:
  - **Identity (4).**
    - A sublevel reloaded in place (a revision-control revert, or the Content Browser's Reload) wasn't found again. The load re-points only a lost level, and while the new level loads the old one is still alive; it is collected right after, unseen. A cut and paste of the reloaded tank then made a copy, until that file was loaded again some other way. (Partly confirmed: the review said for the rest of the session.) A level that a reload replaces now counts as lost from when the reload starts, since the engine marks it replaced before it loads the new one.
    - A level file loaded only as an asset (the local side of a diff, changelist validation, a script) took a lost level's place, although the editor never sees such a level leave, so a moved tank kept its id while its old file held it. A level now counts only while it is in an editor world.
    - With one file per actor, the holder check looked at the whole level. A tank cut and pasted back into the same level gets a package of its own, yet it kept the deleted tank's file listed for good, so later moves made copies. The check now looks only at the listed package.
    - No test covered the re-point's package condition.
    - New test cases drive each fix:
      - a sublevel reloaded in place, with the steps the editor's revert and Reload take, run on the test's world (`UPackageTools::ReloadPackages` takes them only for the editor's own world);
      - a level file loaded as an asset;
      - two lost levels, one of them loaded again;
      - a tank given its own package, with the editor's deletion event broadcast for its old package.
  - **Filter (3).**
    - The swim-depth message's current depth wasn't pinned: printed with `%g` again, a rejected 9.999997 cm would read as the 10 cm named. A case now pins it, and another pins the canister's current size (7.733332 against 7.74 cm).
    - Since the 0.4 change, the stand message's list of parts can add up to the hundredth below the height it names (for a canister height 0.4 to 0.5 millionth above a hundredth). Partly confirmed: the named height is right and passes; this is the documented cost of the rounding margin, made visible by the list. The rounding's comment and the docs now say so. The suggested fix, naming the height from the printed canister height, was not taken: it gives up the margin that keeps a rejected stand from reading as the size named.
    - The docs and test comments said current sizes print "in full". They print to the nearest 0.000001 cm, so a rejected size within half a millionth of passing can print as a size that passes, though never as the size named. The wording is corrected.
  - **Feeding (3).**
    - The simulation model said a feeding must eat at least 580 mg to show more than the 115 meal pellets the 4/3 bound holds for. A 576 mg portion eaten in full already shows 116, and with the eaten count's carry about 570 mg eaten can.
    - "Within half a pellet when every feeding is eaten in full" read as holding up to 115 pellets. It holds for the slice's 60; other fixed sizes eaten in full reach up to 1.25.
    - The rule that a feeding with no meal above 0 mg keeps the eaten count's carry was tested only with an empty meal list. The test now also feeds a list with only a 0 mg meal and one with only an infinite meal, and the docs say "no finite meal above 0 mg".
  - **Docs (4).**
    - The architecture doc and a code comment still described the tank's file as already deleted when a level stops counting; it is about to be deleted.
    - The probe's margin is 29–42× the measured cost, and the log said "about 30×, not 40×". (Partly confirmed: 30× fits the slowest run.)
    - The identity row cited the fifth round's mutation run, on bookkeeping that the sixth round replaced. It now gives a run on the current code.
    - The world test's burst model still copied the no-meals carry rule from before round 6. It now follows the current rule.
  - Writing the reload test turned up a test-only trap: a reload finds each object again by name. A level the editor saves is named after its file, so the test names its sublevel that way. A run left a file behind once, and the next run's save of that package was refused, so the test now deletes such a stale file before it first saves into it.
  - A mutation run on the current code made 21 changes one at a time; each failed at least one test, 57 assertions in all:
    - the three round-7 identity fixes undone (a level a reload replaces not lost, a level loaded only as an asset counted, the holder check ignoring the package), and the re-point's package filter (round-6 code that round 7 first tested) dropped: 2, 2, 1 and 1;
    - the six round-6 identity parts disabled (the re-pointing at load, the diff exclusion, the autosave check, the file check, the holder check, the refused release keeping its level): 4, 2, 1, 1, 2 and 1;
    - six earlier identity parts disabled (a load forgetting the id, the child-actor check, a moved tank keeping its levels, a leaving level becoming lost, saves settling levels, file deletions settling levels): 3, 1, 14, 2, 9 and 1;
    - the no-meals rule loosened (any meal entry counting as eating, a 0 mg meal counting, an infinite meal counting): 4, 2 and 2;
    - the swim-depth and canister current sizes printed with `%g`: 1 each.
- An eighth, read-only review checked the seventh round's fixes. It raised 11 findings, 9 of them distinct: 8 confirmed (one by one verifier and refuted by the other) and 1 refuted. All 8 were addressed:
  - **Identity (1).** With one file per actor, a tank cut, pasted back into its level and cut again before the level was saved stayed listed under the new package it had been pasted into. The editor's save drops a package that was never written without a save or deletion event, so nothing settled it, and once the level left, a paste made a copy. A tank deleted from a package of its own that was never written is no longer listed; a level's own package still is, even before its first save. The one-file-per-actor test case now saves each tank's package into its own file with the editor's SavePackage command, gives the pasted tank a new package of its own, deletes files as the level's save does, and adds the case with no save in between.
  - **Docs and comments (7).**
    - The FCutSource comment said any save of the package drops a source; one whose level is gone stays.
    - The reload docs gave "marked replaced" as the reason for every reload; reloading or reverting the open map closes it instead.
    - The `%g` range messages' window was given as 5e-5; it grows with the limit.
    - The no-meals test comment named the wrong quantity.
    - The identity row said the editor's package reloads are driven; the test runs their steps on its own world, and *Known issues* now says so.
    - The filter decision's wording covered the rock check, which names no size.
    - The mutation history credited round 7 with the re-point's package filter, which it only first tested.
  - Refuted: the one-file-per-actor assertion's wording, which describes the state after the file is deleted.
  - A mutation run on the new check and the two checks its test section exercises: listing a never-written package fails 1 assertion, the holder check ignoring the package 1, file deletions ignored 2.

### Verification (all actually executed)
| Check | Result |
|---|---|
| `AquariaEditor` build | Succeeded, no compiler warnings |
| `Aquaria` game build | Succeeded, no compiler warnings |
| Headless automation tests | 83 of 83 passed (`RunTests.ps1` exit 0). The project logs no warnings or errors; expected errors are logged as Verbose. In one run the engine's own HTTP connectivity check (a request to google.com/generate_204) timed out and logged a warning during a world test, which still passed; it is the engine's, not the project's |
| Content import, real data | OK, re-run with the final code. A repeat run changes no asset, map or data file: the content hashes are identical. The startup tank id is `0100F3504B9ECB3F79CAB1BD3ED21805`. The only warnings are the four intended ones, which mark every species and the filter as development placeholders to research before release |
| Import failure paths, on a copy of the data | Wrong value types (a mass of `"4 g"`, a malformed `tank_id`): both problems listed, nothing written, the runner exited 1. A count of -1: rejected by the C++ validation and nothing saved, exit 1. Content hashes unchanged in both cases |
| `CreateStartupMap.py` run again | Leaves the existing map unchanged, exit 0 |
| Fish containment (20 fish, 2 minutes at 60 Hz, two feedings; in the slice fixture, which the startup-map test checks against the startup tank's water, rocks and pipes) | No drawn fish point outside the water or inside a rock or pipe, checked on all 7,200 frames. 150 hard corrections in 144,000 fish-steps (0.10%). All 72 meal pellets eaten in view; 20 handed to another fish; all 8 waste pellets faded |
| Fish roaming, 3 seeds × 3 species, 2 minutes | In the 120 cm tank, the typical fish crosses 41–104 cm and the least active 41 cm |
| Feeding in the world (9 feedings in one frame, past the 120-pellet cap) | 18 meal and 117 waste pellets (the eaten count's rounding carried from the first feeding through all nine), at most 120 in the tank at once. All 135 entered the tank: the 18 meal pellets were eaten in view and the waste faded, with none skipped and no waste pushed out early. Before that, right after the first feeding, each fish owned its share of the pellets, rounded down or up |
| Pellet rounding over feedings | 12 equal fish, 6 meal pellets a feeding: every fish has one after two feedings. Worst running error (pellets shown versus exact share): 1.333 (4/3) for the slice's stocking after the six feedings an exhaustive search found worst (searching feedings of up to 115 meal pellets; 116 can reach 1.4 and 119–120 reach 1.5); 1.220 after 10 changing feedings for 4 fish, and 1.152 after 50 and after 200; 1.009 over 3,218 random feedings. Fed through the simulation itself (the slice's stocking, 17 feedings from a review search, shown as the school shows them): 1.000 against each fish's share of the meal pellets, with or without the eaten count's carry (without the floor's tolerance, the replay without the carry reads 1.500 and a mutation run fails the test on it; shown with the carry it reads 1.250, within 4/3), and 1.033 against the food the fish ate, with the meal pellets within 0.500 of the food eaten. 30 feedings of 16.67 eaten pellets show 510 meal pellets rounded afresh and 500 with the carry; a third of a pellet shows none afresh and one every third feeding with it. A running school carries its credits and the eaten count's rounding from one feeding to the next, and a restart forgets both. A feeding in which no fish ate (151 mg or 1 mg eaten, with no meals, only a 0 mg meal or only an infinite one) shows all 60 pellets as waste and keeps the eaten count's carry. Half pellets round up (5.5 → 6 and 4.5 → 5). Outside the tests: when all 60 pellets of every slice feeding are eaten, the corydoras and gouramis get their exact shares and the neons' half pellets alternate, so no fish is ever more than 0.5 off (a Python copy of the rule agrees over 500 feedings). The fourth review's copy built changing-meal sequences approaching (n − 1)/2 pellets: 2.4997 with 6 fish (limit 2.5) and 9.499 with 20 (limit 9.5) |
| Filter pipes, 32,000 combinations (tank width and water depth; five pipe radii spanning the valid range, 0.3, 1.2, 2.0, 3.5 and 5.0 cm; four canister sizes; glass 1 and 3 cm) | 10,908 accepted, 21,092 rejected, each rejection naming the width or water depth needed, which passes once set. Pipes of 0.6 and 3.7 cm name 20.06 cm (the sum is 20.060000000000002), which passes; 0.6 and 4.1666666 cm name 20.44 (rounded up, not to the nearest), and 0.48 and 4.50000125 cm, which need 20.580001, name 20.59; each is the smallest hundredth that passes; exactly 20 cm of water over 12.3 cm of substrate passes. Sizes just short of a need print to the nearest 0.000001 cm: a 19.459998 cm tank is reported as such against 19.46, 19.999998 cm of water against 20, 9.999997 cm of water above the substrate against the 10 cm swim height, and a 7.733332 cm canister against 7.74. In every accepted tank the intake and return runs are at least 0.500 cm apart, the required gap. The strainer stands upright and stays under water, the nozzle is level and in the water, every in-tank part is inside the glass, the hoses behind the tank clear the glass and stand, and both hoses end inside the pump head |
| Stand | No stand: nothing drawn, the tank on the floor. 6 and 9 cm stands: one plinth from the floor to the tank. 9.5 and 80 cm stands: a five-part cabinet that reaches the floor. On the 80 cm stand the canister stands on the drawn shelf and no cabinet part cuts into it or the pump head. At each fit limit (tank depth, tank width, stand height; glass 1 and 3 cm) the canister fits, stands on the drawn shelf and no drawn part cuts into it; 0.01 cm past each limit it is rejected and a drawn part cuts into it |
| Engine shapes | Cube, sphere, cylinder and cone span −50..50 cm, and the cylinder's vertices lie within 50 cm of its axis. The cone (144 vertices) ends in a ring of radius 0.1 cm, not a point; on the largest valid tail fin that is 0.03 cm, inside the 0.25 cm swim clearance |
| Tank identity, driving the editor's own copy, cut, paste, duplicate, undo and saves and its level operations, and running the steps of its in-place package reload on the test's world, in editor worlds | A copy, a second paste and Ctrl+D get new ids. Cut-paste keeps the id, also into another world. A delete that is undone keeps it, and so does a paste repeated after an undone paste. A released id that a live tank uses is treated as a copy. A Blueprint tank's undo and redo of a pasted move keep the list in step. Reset to Blueprint Default keeps the id. Levels are saved with the editor's own save (`OBJ SAVEPACKAGE`). A cut whose map is closed unsaved, or only marked unchanged, is forgotten, so a later paste makes a copy; after a saved cut the paste still moves the tank, even after another world closes. Streaming sublevels added, hidden, removed and loaded again with the editor's own level operations: hiding the sublevel or closing another world keeps a cut; removing it unsaved forgets the cut, and removing it saved keeps it. That holds for a direct cut, a cut through the editor's own move buffer (a Cut of a selection that spans two levels), and a cut pasted into the persistent level with the paste undone. A tank moved out of a sublevel and cut again: with the sublevel removed saved, the paste moves it; unsaved, a copy. A level taken out of its world while it stays in memory (as World Partition streaming can do) counts as leaving: a cut from it that wasn't saved is forgotten, and so is the id of a tank moved out of it when that tank is cut again. A moved Blueprint tank reinstanced by a compile keeps the levels it was cut from. A level file restored after a saved cut and loaded again takes the id back, so the paste makes a copy. A move discarded by removing its source level unsaved: once that level is loaded again and the tank cut there and saved, the paste moves it; if the level it had been moved into was saved holding it and then leaves unsaved, a copy. A level loaded again while the moved tank lives and saved holding the twin still counts, so the moved tank's paste makes a copy. An old revision loaded for a diff (the editor's own diff loader) keeps a saved cut. An autosave, or a save into another file, doesn't save a cut: the paste after the level leaves makes a copy. A sublevel reloaded in place after an unsaved cut (the steps the editor's revert and Reload take) holds the tank again and takes its id back; cut there again and saved, the tank moves. A level file loaded only as an asset doesn't take a lost level's place: the moved tank, cut, still pastes as a copy. With two lost levels, loading one of them again, cutting the tank there and saving still makes a copy. Tanks in packages of their own (one file per actor), saved into their own files: a tank cut and pasted back into its level, the level saved (deleting the cut tank's file and writing the pasted one's), and the pasted tank cut and saved, moves; a tank cut, pasted back into a new package and cut again before the level is saved also moves, since the package it was pasted into was never written. Destroying a child-actor tank releases nothing. Templates carry no id, a child-actor tank gets its own id and a validation warning, and a tank spawned with a live tank as its template gets its own id. Mutation run on the final code: disabling 16 parts of the identity code one at a time (the three seventh-round fixes, the re-point's package filter that round 7 first tested, the six other sixth-round parts and six earlier ones) failed 47 assertions, at least one for each part (see the seventh review); after the eighth review, the new check for a never-written package and the two checks its test section exercises failed 1, 1 and 2 |
| Stand fit against the cabinet layout, 4,752 combinations (glass, tank width and depth, stand height, canister size, height and shape) | The check accepts a canister exactly when the drawn canister fits inside the cabinet as laid out from the shared stand constants (the drawn instances are checked at the limits, in the Stand row). Each rejection names every size needed, rounded up to 0.01 cm, and each named size passes once set. A 23.7 cm canister with 1 cm glass, a 32.2 cm one with 0.4 cm glass and a 15.06 cm tall one, whose sums carry floating-point error, name 31.2, 34.4 and 28.06 cm, which pass. Needs between hundredths name the next one up (30.8333 → 30.84 cm wide, 30.123444 → 30.13 tall), and needs 1e-6 above a hundredth name the next one, which passes (31.150001 → 31.16, 40.980001 → 40.99). A 44.99999 cm stand under a canister that needs 45 is reported as 44.99999 cm, and 31.149998 and 34.399998 cm tanks as such against 31.15 and 34.4. A 3.06 cm tall canister needs a 16.06 cm stand, and a 39.460001 cm canister with 0.4 cm glass a 41.67 cm deep tank; the messages name exactly those. A 14.2199995 cm stand under a canister that needs 14.2200005 is rejected (by 1.8e-15 cm beyond the tolerance) and names 14.23, not the 14.22 the stand prints as; a 14.22 cm stand passes |
| Derived ids | The same filter id gives the same slot ids. Reordering a filter model's slots keeps each medium's slot id; two slots with the same medium get different ids, and adding one keeps the other media's ids |
| Camera framing, from the engine's projection | The front glass covers 61% of a 16:9 view (92% × 66%), 76% at 21:9, 55% at 16:10 and 46% at 4:3 |
| Turned-tank camera | The same input gives the same view in the tank's frame to within 4.3e-6 cm |
| Fish movement cost | 64 fish and 60 pellets: 0.10–0.14 ms per frame across runs, 0.105 ms in the final run (development build, this machine's CPU) |

**Not verified:** anything visual. The editor UI, PIE and a rendered frame were not checked, because this machine's GPU driver is deny-listed and it is used over Remote Desktop. Framing is computed, not seen.

### Manual checks on a machine with a supported GPU
1. Build `AquariaEditor` (`Scripts\Build.ps1`), open `Aquaria.uproject` (the editor opens `L_Aquarium`) and press Play. For a standalone window with uncooked content, run `"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "<repo>\Aquaria.uproject" -game -windowed -ResX=1920 -ResY=1080`. `Binaries\Win64\Aquaria.exe` needs cooked content, and packaging isn't set up yet.
2. Try the controls:

   | Input | Action |
   |---|---|
   | Right mouse drag | Orbit |
   | Middle mouse drag, or WASD | Pan |
   | Mouse wheel | Zoom |
   | Q / E | Orbit |
   | R | Reset the view |
   | F | Feed |
   | P or Space | Pause |
   | 1–4 | Speed |
   | F3 | Debug overlay |
3. Check that:
   - the tank is the main subject;
   - the camera can't pass through the glass or below the floor;
   - fish stay inside the glass and don't pass through rocks or pipes;
   - after F, each pellet is chased by one fish, and leftovers settle and fade;
   - the canister is small and on the stand's shelf;
   - the overlay's readings move when you feed at speed 3–4.
4. At 1920×1080, run `stat fps` and `stat unit`. Record the GPU, driver and frame times in this log.

### Known issues / notes
- **Visual check pending.** See *Not verified* above. The GPU and Remote Desktop issues from M0 still apply.
- **Framing versus the 75% target:** the slice tank's front is 2.4:1 (120 × 50 cm). A 16:9 view can't show the whole tank at 75% of its area, so the camera fills 90% of the width, which gives 61%. Two ways to reach about 75%:
  - crop the sides by framing on height;
  - use a less elongated tank.
  This decision is open.
- **Not drawn:** hang-on-back and internal filters are simulated but not shown.
- **Pellet rounding has no fixed bound once meals change between feedings.** In M2 the proportions are fixed and the slice's worst case is 4/3 of a pellet against a fish's share of the meal pellets (at most 4/3 + 1/8 against the food a gourami ate), for feedings of at most 115 meal pellets; the slice's portion makes 60, but a portion of 116 or more (up to the 120-pellet cap) can reach 1.4 or 1.5. With per-fish hunger (M3), meal sequences chosen to be as bad as possible can push one fish's running error to nearly (n − 1)/2 pellets for n fish that eat: 2.5 for 6, 9.5 for 20. A rule that can give a fish owed more than a pellet more than one leftover would bound it; revisit when per-fish hunger arrives. This affects only what is shown; the simulation's food and waste are not rounded.
- **Pellet rounding in a shipped build isn't tested.** The `Aquaria` game target compiles with `/fp:fast`, while the tests run in the editor build with `/fp:precise`. The 1e-9 floor tolerance covers shares a few ulps short of whole, but an exact rounding tie could still break the other way. Pellets are presentation only.
- **Range messages print values with `%g`.** The setup and data range checks (interior sizes, glass, stand height, flow and so on) show six significant digits, so a rejected value close enough to a range limit reads as the limit: within about 5e-5 at the two-digit limits (14 to 60), 5e-4 at 150 to 400, 5e-3 at 1000 and 0.05 at 10000 and 20000, and less at small limits (5e-6 above 3 cm of glass, 5e-7 below 0.4 cm); a value below a 0 limit prints as itself. The fit messages print sizes to the nearest 0.000001 cm.
- **The pipe-width rule is simplified.** It can ask for up to about 2 cm more tank width than a particular water level needs, and its message says it is a simple rule.
- **Identity, for M4:** Level Instances, World Partition cooking and child-actor tanks need a save identity beyond `TankId` (see the architecture doc). A child-actor tank gets a new id each time it is spawned, and validation warns about it. Editor edges that remain:
  - A tank cut from one map and pasted into another keeps its id. If the first map is then closed without saving, both maps' files hold that id. (Closing the first map unsaved before the paste is handled: the paste makes a copy.)
  - Move to Level itself isn't driven by the tests. The editor's own Cut of a selection that spans two levels is, and it uses the same move buffer. Sublevels are driven through the editor's own add, hide, remove and load operations.
  - With one file per actor (World Partition), a saved deletion is seen when the tank's own file is about to be deleted. If the deletion then fails (a read-only file, a revision-control error, a declined prompt), the file still holds the tank, yet the cut counts as saved and a paste moves it. The tests cover that path by giving tanks packages of their own, saving those into their own files, and broadcasting the deletion event and deleting the file as the save does; the editor's own save of a one-file-per-actor level, and a failed deletion, aren't driven.
  - A map file reverted while the map is closed isn't seen until the map is loaded again. A paste made before that still moves the tank, and the reverted file holds it too.
  - The typed-elements paste path is off by default and isn't tested.
  - `UPackageTools::ReloadPackages` itself isn't driven: it takes its streaming-level steps only for the editor's own world. The test runs those steps on its own world (`PackageTools.cpp`, about lines 906–1041), so a change to that branch in a later engine wouldn't be caught.
- **Known test limits:**
  - `RunTests.ps1` fails when no test matches, but it can't tell that a single test disappeared. Check the count (83) when tests change.
  - `Aquaria.World.TankIdentityInTheEditor` runs only unattended, as `RunTests.ps1` runs it. In an open editor it is skipped with a warning, because it clears the undo history.
  - The fish performance probe asserts a wall-clock limit of under 4 ms per frame, 29–42× the measured cost (29× the slowest run). A badly overloaded machine could still trip it.
- **Not yet built:** there are no UI panels (M3) and no save/load (M4). Each play session starts the tank from its data-defined starting state.
- **Path length:** carried over from M0.

### Next
- **M3 — UI:** the water-status and filtration panels from Roadmap Phase 1, with clear explanations of the filter's effect. They replace the debug overlay.
- **M4 — Save/load:** versioned save data for tanks, fish and filters, keyed by stable ids, with migration.

---

## 2026-12-05 — M1: Simulation core (no visuals)

### Decisions
- **Nitrogen basis:** ammonia, nitrite and nitrate are stored as **mg of N** (total mass in the tank), so conversion is exactly 1:1 and mass balance is testable. Total ammonia is displayed as NH3 (conversion in `AquariaSimUnits.h`). Full model: `Docs/SIMULATION_MODEL.md`.
- **Particulates:**
  - Particulates are split into degradable and inert dry mass, with organic N bound to the degradable part.
  - Trapped degradable waste keeps decomposing into ammonia until media are cleaned.
  - Inert waste is what clogs mechanical media.
- **Bacteria:** ammonia-oxidizing (AOB) and nitrite-oxidizing (NOB) populations mature separately per medium. Rates use Monod kinetics. AOB grows faster, so a new tank shows an ammonia spike, then a nitrite spike, then nitrate.
- **Fixed-step clock:** 60 game-second steps, a time scale of 60, real-delta clamp 0.25 s, at most 240 steps per frame (excess dropped and counted). All defaults are placeholders.
- **Filter model values** are copied into the filter state at installation. Whether to refresh them from data on load is decided in M4.
- **Tuning:** every balancing value is in `FAquariaSimTuning`, with validation. Values are placeholders unless commented as factual or approximate.
- **Deferred:**
  - Chemical media have no effect yet (Phase 4); slot and capacity are already in the data model.
  - Not yet modelled: plants, denitrification, heater and temperature drift, pH drift, free-ammonia toxicity, fish health effects, wear.

### Completed
- **`AquariaSim` public API:**
  - `AquariaSimUnits.h` and `AquariaSimTuning.h`.
  - State structs: `AquariaWaterState.h`, `AquariaFishState.h`, `AquariaFilterState.h`, `AquariaTankState.h` (tank state, nitrogen ledger, step report).
  - `AquariaSimClock.h`, `AquariaFiltration.h` and `AquariaTankSimulator.h`, with `Step`, `Feed`, `ApplyWaterChange`, `CleanMedia`, `InstallFilter`, `AddFish` and `GetClarityPercent`.
- All persistent entities carry stable GUIDs (tank, fish, filter, media slot). State types are USTRUCTs, ready for save/load in M4.
- 23 new automation tests (`Aquaria.Sim.*`) and `Docs/SIMULATION_MODEL.md`.

### Verification (all actually executed)
| Check | Result |
|---|---|
| `AquariaEditor` build | Succeeded (24 actions, 0 warnings) |
| `Aquaria` game build | Succeeded |
| Headless automation tests | **26/26 passed** (3 foundation + 23 simulation), 0 warnings or errors in the log, about 22 s |
| Nitrogen mass balance (30 days with feeding, overfeeding, water changes and cleaning) | Worst daily imbalance 1.25e-10 mg N out of 1,456 mg N added |
| Planted bugs (deliberately introduced, then reverted) | Bio filter removing nitrate, and clogging that raises flow: **6 tests failed as intended**. The test-runner script exited 1 |
| New-tank cycle (reference) | Ammonia peak 0.81 mg N/L on day 14, nitrite peak 1.64 mg N/L on day 27. Cycled by day 75 (ammonia 0.02, nitrite 0.04 mg N/L). Minimum O2 7.5 mg/L |

### Known issues / notes
- With the placeholder tuning, a 10-fish 250 L tank clogs the coarse sponge in about 7 weeks without a rinse (flow down to 10%, clarity 36%). This is intended as a diagnosable maintenance event, but tune it once playtesting starts.
- Not wired into the game yet. No world subsystem drives the clock, and there's no UI or persistence. Those arrive in M2–M4.
- Carried over from M0: path length (217/260 chars) and the GPU/driver issue. See the M0 entry.

### Next
- M2 — in the world:
  - tank actor with bounds and volume, and a camera with orbit, pan and zoom;
  - one compact filter actor bound to the tank simulation;
  - three placeholder fish species (data assets) swimming inside the tank;
  - feeding interaction, and a world subsystem driving `FAquariaSimClock`.

---

## 2026-12-04 — M0: Project foundation

### Decisions
- **Engine: Unreal Engine 5.8.3** (installed launcher build), approved by the user. Replaces the 5.7 proposed in the original pack. Version-specific APIs are checked against the installed 5.8 headers before use.
- **Location:** the repo root is the Unreal project root, in the existing workspace folder. Builds are verified at this path, but see *Path length* below.
- **Modules:**
  - `AquariaSim` is the simulation core. It depends only on Core and CoreUObject, with no actors, rendering or UI, so it stays deterministic and testable without a world.
  - `Aquaria` is the primary game module (presentation).
  - Further modules are added only when a slice needs them.
- **Tests:** Unreal automation tests (`IMPLEMENT_SIMPLE_AUTOMATION_TEST`, `EAutomationTestFlags_ApplicationContextMask | ProductFilter`). Test paths start with `Aquaria.`, test files live in `Source/<Module>/Private/Tests/`, and tests run headless (`-nullrhi`).
- **Editor-only plugins:**
  - PythonScriptPlugin and EditorScriptingUtilities, so content can be created by repeatable scripts.
  - ModelingToolsEditorMode, which the template enables by default.
- **Rendering config:** the UE 5.8 blank-template defaults (DX12, SM6, static lighting disabled, virtual shadow maps). Visual choices (Lumen, Nanite, water, glass) wait until a representative GPU is available.
- **Source control:**
  - Git on branch `main`, with Git LFS for `.uasset`/`.umap` and art, audio and font binaries.
  - Generated folders and IDE files are ignored.
  - The original starter-pack zip is ignored, because its contents are committed at the root.

### Completed
- Git repo with LFS rules and `.gitignore`. The starter pack moved to the repo root (`CLAUDE.md`, `Docs/`, `Data/`, `Prompts/`, `Design_References/`).
- `Aquaria.uproject` and `Config/` (default map, editor startup map and default game mode wired up).
- `Source/`:
  - Game and editor targets.
  - Both modules with log categories `LogAquariaSim` and `LogAquaria`.
  - A minimal `AAquariaGameMode`.
- Startup map `/Game/Aquaria/Maps/L_Aquarium`, a neutral presentation space:
  - Contents: a movable sun, a real-time sky light, an atmosphere, a 20 m placeholder floor and a player start.
  - Created by `Scripts/Editor/CreateStartupMap.py`, which never overwrites an existing map.
- Foundation tests `Aquaria.Foundation.ModulesLoaded`, `.DefaultGameMode` and `.StartupMap`.
- Scripts: `Build.ps1`, `RunTests.ps1`, `RunEditorScript.ps1` and `GenerateProjectFiles.ps1`.

### Verification (all actually executed on the dev machine)
| Check | Result |
|---|---|
| `AquariaEditor` Win64 Development build | Succeeded: 16 actions, 0 warnings, 214 s (first build, includes shared PCHs) |
| `Aquaria` (game) Win64 Development build | Succeeded in 65 s and produced `Binaries/Win64/Aquaria.exe` |
| Headless startup-map creation (Python) | Map created. Log: 0 errors and 2 expected first-run warnings (the map and `Content/` didn't exist yet) |
| Headless automation tests | 3/3 passed. Test log: 0 errors, 0 warnings, about 22 s |
| Test-runner negative checks | With the map hidden, `StartupMap` fails and the script exits 1. A filter that matches no tests also exits 1 |
| VS Code project files | Generated (`Aquaria.code-workspace`, `.vscode/`), not committed |

**Not verified:** opening the editor UI, Play-In-Editor, or anything visual on this machine (see *GPU* below).

### Dev machine (audited 2026-12-04)
- Windows 11 Pro on an i7-8700 (6 cores, 12 threads) with 64 GB RAM. Visual Studio 2022 Build Tools 17.14, compiler 14.44.35229 (accepted by UE 5.8). Windows SDK 10.0.22621.
- Git 2.55 with LFS 3.7.1, Blender 5.3.0, and VS Code (no full Visual Studio IDE).
- **GPU:** Intel UHD 630 integrated graphics, driver 26.20.100.7642 (Jan 2020). This driver is on UE 5.8's own D3D12 deny list (`BaseHardware.ini` requires ≥ 31.0.101.2140 for this GPU generation). The machine is used over Remote Desktop.

### Known issues / risks
- **GPU:** this machine can't meaningfully check visuals or performance. Update the Intel driver (≥ 31.0.101.2140) before opening the editor UI. Performance targets need a representative discrete GPU.
- **Path length:** the longest generated path is already **217 of the 260 characters** Windows allows (`Intermediate/Build/.../SharedPCH...dep.json`), and long-path support is off. Deeper content, more modules, plugins and cooking will push past it. Moving the repo to a short path such as `D:\Dev\Aquaria` is recommended before the project grows. To move it: move the folder, delete `Binaries/`, `Intermediate/` and `Saved/`, then rebuild.
- **Test exit codes:** `UnrealEditor-Cmd` exits 0 even when tests fail. Always use `Scripts/RunTests.ps1`, which reads `Saved/Automation/Reports/index.json`, or check that report yourself.
- **Engine-written config:** on first launch the editor appended an `AndroidFileServer` block to `Config/DefaultEngine.ini`. This is standard engine behaviour and harmless.
- **Script policy:** PowerShell's machine policy is the Windows default (Restricted), so run the scripts with `powershell -ExecutionPolicy Bypass -File Scripts\<script>.ps1`.

### Next
- M1 — simulation core with no visuals: water state and units, fixed-step clock, feeding and waste input, filter flow, mechanical capture, and biological nitrification with maturity, plus tests. Awaiting approval.
