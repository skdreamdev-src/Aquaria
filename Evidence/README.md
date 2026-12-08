# AQUARIA: screenshots, a video and measurements

The screenshots, video and measurements made while building AQUARIA, kept as evidence of what each step looked like and how fast it ran.

- **`Captures/<run>/`**: one folder per run of `Scripts/Capture.ps1`. The game ran offscreen at 1920 × 1080, unless the run says otherwise.
  - `quality<N>_front.png`: the front view at each quality level (0 Low to 3 Epic).
  - `view_front/left/right/top.png`: the four camera views.
  - `report.json`: the machine, the settings and each level's frame times.
  - `capture.log`: the game's log of the run, and `profilegpu.txt`: the GPU's passes at each level (ProfileGPU). The local folders, the computer's and user's names and the engine's machine and login ids are masked (`<project>`, `<home>`, `<computer>`, `<user>`, `[redacted-hex32]`).
- **`ArtPreviews/`**: renders of the Blender meshes, and crops and before/after comparisons of the captures, made while checking the art (M37–M43).
  - The text Blender writes into its PNGs (the file it rendered, dates and render times) was removed; the pixels are unchanged.

## Video

[`Captures/video-epic-tsr/video.mp4`](Captures/video-epic-tsr/video.mp4): 30 seconds of the starter aquarium at Epic quality with TSR, 1920 × 1080, 30 frames a second (H.264, 10 MB).

- Made by `Scripts/Capture.ps1 -Quality 3 -Seconds 1 -NoViews -Air -SimSpeed 1 -AntiAliasing tsr -Video 30`.
- The camera drifts about the front view, the interface is hidden, the air pump runs and the simulation runs in real time.
- The game drew every frame offscreen, its clock stepping 1/30 s a frame. This machine draws Epic at 2.4 frames a second, so the video shows the picture and its motion, not this machine's frame rate.
- It has no sound: the game makes its sounds as it plays, and capture runs are silent.

Not included: screenshots of the desktop.

Machine for every run: Intel Core i7-8700, 64 GB, Intel UHD Graphics 630 (integrated), DirectX 11. Numbers on a graphics card will differ.

## Runs

Oldest first. *Build*: the editor's binaries (`-game`) or a packaged game.

| Run | Written (UTC) | Build | Aquariums | Resolution | Anti-aliasing | Sim speed | FPS by quality | Screenshots |
|---|---|---|---|---|---|---|---|---|
| [first](Captures/first/) | 2026-12-07 06:39 | editor Development | 1 | 888x500 |  |  | Q0: 47.1, Q1: 20.9, Q2: 14.4, Q3: 9.9 | 8 |
| [aa_tsr](Captures/aa_tsr/) | 2026-12-07 06:47 | editor Development | 1 | 1920x1080 |  |  | Q0: 14.8, Q1: 5.7, Q2: 3.6, Q3: 2.5 | 8 |
| [aa_taa](Captures/aa_taa/) | 2026-12-07 06:48 | editor Development | 1 | 1920x1080 |  |  | Q0: 54.1, Q1: 26.0, Q2: 17.6, Q3: 13.4 | 4 |
| [aa_fxaa](Captures/aa_fxaa/) | 2026-12-07 06:50 | editor Development | 1 | 1920x1080 |  |  | Q0: 87.0, Q1: 29.5, Q2: 18.4, Q3: 14.3 | 4 |
| [look1](Captures/look1/) | 2026-12-07 06:53 | editor Development | 1 | 1920x1080 |  |  | Q3: 13.6 | 5 |
| [look2](Captures/look2/) | 2026-12-07 06:57 | editor Development | 1 | 1920x1080 |  |  | Q0: 53.4, Q3: 13.8 | 6 |
| [look3](Captures/look3/) | 2026-12-07 07:02 | editor Development | 1 | 1920x1080 |  |  | Q0: 53.7, Q3: 14.0 | 6 |
| [final_auto1](Captures/final_auto1/) | 2026-12-07 07:14 | editor Development | 1 | 1920x1080 | TAA (auto) |  | Q0: 54.2, Q1: 27.3, Q2: 19.0, Q3: 14.0 | 8 |
| [final_auto4](Captures/final_auto4/) | 2026-12-07 07:15 | editor Development | 4 | 1920x1080 | TAA (auto) |  | Q0: 53.8, Q1: 27.2, Q2: 18.9, Q3: 14.0 | 4 |
| [final_tsr1](Captures/final_tsr1/) | 2026-12-07 07:16 | editor Development | 1 | 1920x1080 | TSR |  | Q0: 14.8, Q1: 5.5, Q2: 3.5, Q3: 2.5 | 4 |
| [final_fxaa1](Captures/final_fxaa1/) | 2026-12-07 07:18 | editor Development | 1 | 1920x1080 | FXAA |  | Q0: 87.4, Q1: 30.6, Q2: 19.1, Q3: 14.7 | 4 |
| [startline](Captures/startline/) | 2026-12-07 07:19 | editor Development | 1 | 1920x1080 | TAA (auto) |  | Q0: 53.1 | 1 |
| [final_auto_fxaa](Captures/final_auto_fxaa/) | 2026-12-07 07:23 | editor Development | 1 | 1920x1080 | FXAA (auto) |  | Q0: 85.1 | 1 |
| [check_override](Captures/check_override/) | 2026-12-07 07:42 | editor Development | 1 | 1920x1080 | FXAA (auto) |  | Q0: 85.3 | 1 |
| [packaged_auto1](Captures/packaged_auto1/) | 2026-12-07 07:55 | packaged Development | 1 | 1920x1080 | FXAA (auto) |  | Q0: 86.0, Q1: 30.4, Q2: 18.9, Q3: 14.5 | 8 |
| [speed_editor4](Captures/speed_editor4/) | 2026-12-07 07:58 | editor Development | 4 | 1920x1080 | FXAA (auto) | 21600 | Q0: 97.8 | 1 |
| [packaged_speed4](Captures/packaged_speed4/) | 2026-12-07 08:01 | packaged Development | 4 | 1920x1080 | FXAA (auto) | 21600 | Q0: 101.8 | 1 |
| [m29_pkg4_paused](Captures/m29_pkg4_paused/) | 2026-12-07 08:23 | packaged Development | 4 | 1920x1080 | FXAA (auto) | 0 | Q0: 86.2 | 1 |
| [m29_pkg4_speed](Captures/m29_pkg4_speed/) | 2026-12-07 08:24 | packaged Development | 4 | 1920x1080 | FXAA (auto) | 21600 | Q0: 98.1 | 1 |
| [m37_scape1](Captures/m37_scape1/) | 2026-12-08 00:08 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.5 | 5 |
| [m37_scape2](Captures/m37_scape2/) | 2026-12-08 00:10 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.7 | 1 |
| [m37_scape3](Captures/m37_scape3/) | 2026-12-08 00:12 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.6 | 1 |
| [m37_scape4](Captures/m37_scape4/) | 2026-12-08 00:15 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.9 | 1 |
| [m38-plants](Captures/m38-plants/) | 2026-12-08 01:33 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.3 | 1 |
| [m38-plants-views](Captures/m38-plants-views/) | 2026-12-08 01:34 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.3 | 5 |
| [m38-carpet](Captures/m38-carpet/) | 2026-12-08 01:37 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.8 | 5 |
| [m38-final](Captures/m38-final/) | 2026-12-08 02:03 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.2 | 1 |
| [m38_pkg4_paused](Captures/m38_pkg4_paused/) | 2026-12-08 02:40 | packaged Development | 4 | 1920x1080 | FXAA (auto) | 0 | Q0: 82.3 | 1 |
| [m38_720_speed0](Captures/m38_720_speed0/) | 2026-12-08 02:42 | packaged Development | 4 | 1280x720 | FXAA (auto) | 0 | Q0: 105.7 | 1 |
| [m38_720_speed21600](Captures/m38_720_speed21600/) | 2026-12-08 02:43 | packaged Development | 4 | 1280x720 | FXAA (auto) | 21600 | Q0: 110.6 | 1 |
| [M39-fish-epic](Captures/M39-fish-epic/) | 2026-12-08 03:36 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.5 | 5 |
| [M39-low-4tanks](Captures/M39-low-4tanks/) | 2026-12-08 04:01 | packaged Development | 4 | 1920x1080 | FXAA | 0 | Q0: 79.9 | 1 |
| [m40-nodecals](Captures/m40-nodecals/) | 2026-12-08 04:27 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 14.6 | 5 |
| [m40-a](Captures/m40-a/) | 2026-12-08 04:43 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.3 | 5 |
| [m40-b](Captures/m40-b/) | 2026-12-08 04:47 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.4 | 5 |
| [m40-c](Captures/m40-c/) | 2026-12-08 04:50 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.0 | 5 |
| [m40-d](Captures/m40-d/) | 2026-12-08 04:52 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.6 | 5 |
| [m40-e](Captures/m40-e/) | 2026-12-08 05:09 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.3 | 5 |
| [m40-low4](Captures/m40-low4/) | 2026-12-08 05:42 | packaged Development | 4 | 1920x1080 | FXAA | 0 | Q0: 70.1 | 5 |
| [m41-epic](Captures/m41-epic/) | 2026-12-08 13:06 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.0 | 5 |
| [m41-low4](Captures/m41-low4/) | 2026-12-08 13:13 | packaged Development | 4 | 1920x1080 | FXAA | 0 | Q0: 69.7 | 5 |
| [m42-a](Captures/m42-a/) | 2026-12-08 13:20 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.0 | 5 |
| [m42-low-before](Captures/m42-low-before/) | 2026-12-08 13:23 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q0: 69.9 | 5 |
| [m42-b](Captures/m42-b/) | 2026-12-08 13:25 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q0: 70.3, Q3: 13.2 | 6 |
| [m43-a](Captures/m43-a/) | 2026-12-08 13:37 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.1 | 5 |
| [20261208-061106-tanks1](Captures/20261208-061106-tanks1/) | 2026-12-08 14:11 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 13.0 | 5 |
| [20261208-085507-tanks1](Captures/20261208-085507-tanks1/) | 2026-12-08 16:55 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 12.3 | 5 |
| [20261208-090102-tanks1](Captures/20261208-090102-tanks1/) | 2026-12-08 17:01 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 11.4 | 5 |
| [20261208-090420-tanks1](Captures/20261208-090420-tanks1/) | 2026-12-08 17:05 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 11.1 | 5 |
| [20261208-090537-tanks1](Captures/20261208-090537-tanks1/) | 2026-12-08 17:06 | editor Development | 1 | 1920x1080 | FXAA (auto) | 0 | Q3: 11.3 | 5 |
| [20261208-090830-tanks2](Captures/20261208-090830-tanks2/) | 2026-12-08 17:09 | editor Development | 2 | 1920x1080 | FXAA (auto) | 0 | Q3: 10.2 | 5 |
| [20261208-091155-tanks4](Captures/20261208-091155-tanks4/) | 2026-12-08 17:12 | editor Development | 4 | 1920x1080 | FXAA (auto) | 0 | Q0: 50.5 | 1 |
| [20261208-091522-tanks4](Captures/20261208-091522-tanks4/) | 2026-12-08 17:15 | editor Development | 4 | 1920x1080 | FXAA (auto) | 0 | Q0: 55.5 | 1 |
| [20261208-091714-tanks4](Captures/20261208-091714-tanks4/) | 2026-12-08 17:17 | editor Development | 4 | 1920x1080 | FXAA (auto) | 0 | Q0: 60.3 | 1 |
| [20261208-091756-tanks2](Captures/20261208-091756-tanks2/) | 2026-12-08 17:18 | editor Development | 2 | 1920x1080 | FXAA (auto) | 0 | Q0: 61.0 | 5 |
| [20261208-092141-tanks4](Captures/20261208-092141-tanks4/) | 2026-12-08 17:22 | editor Development | 4 | 1920x1080 | FXAA (auto) | 0 | Q0: 61.6 | 1 |
| [20261208-092223-tanks2](Captures/20261208-092223-tanks2/) | 2026-12-08 17:23 | editor Development | 2 | 1920x1080 | FXAA (auto) | 0 | Q0: 61.5, Q3: 11.5 | 6 |
| [video-epic-tsr](Captures/video-epic-tsr/) | 2026-12-08 22:27 | editor Development | 1 | 1920x1080 | TSR | 1 | Q3: 2.4 | 1, and the video |

The development log (`Docs/DEVELOPMENT_LOG.md`) says what each run was for.
