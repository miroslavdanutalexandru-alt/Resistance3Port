# Resistance 3 — native PC port/recomp (work in progress)

A PC version of the PS3 game *Resistance 3*, made by translating the game's own program into a native Windows program (static recompilation, no emulator). Graphics use RPCS3's Vulkan renderer. You get NVIDIA DLSS / AMD FSR upscaling, 60 fps and more, keyboard and mouse controls and higher resolutions.

> ⚠️ **Beta.** Every chapter has been played on my PC, but the campaign hasn't been completed in one run yet. Some crashes or freezes may still happen: please [report them](docs/REPORTING.md).

**Performance on my PC** (Ryzen 5 5600X, GeForce RTX 5070, 32 GB RAM, Windows 11, 1080p): about **31-47 fps** on average (most runs 35-45); the slowest 1% of frames are around 5-20 fps in heavy fights. Measured with the port's frame-time report (`PORT_FRAMETIME=1`, gameplay only) in short sessions across different levels; your numbers depend on your PC, the level and the settings.

> **No game files are distributed**, in this repository or in the installer. You need your own copy of the game. Setup builds the game on your PC from that copy, and the result never leaves your PC. ([What the repository contains](docs/TECHNICAL.md#what-the-repository-contains))

**Latest version: 0.4.1-beta** — what's new: [docs/CHANGELOG.md](docs/CHANGELOG.md).

## What you need

- Windows 10 or 11 (64-bit).
- A CPU with AVX2 (Intel 4th gen or newer, any AMD Ryzen). Older CPUs get a slower version ([details](docs/INSTALL.md#what-you-need-full-list)).
- A Vulkan 1.3 graphics card. DLSS needs a GeForce RTX; everything else (including FSR) works on AMD, NVIDIA and Intel.
- Your own copy of **Resistance 3, US disc (BCUS98176), version 1.00**: the folder with `PS3_GAME` (as RPCS3 uses) or a decrypted ISO. The **European disc (BCES01118)** works too but is **experimental**. Digital (PSN) copies and patched versions are not supported. ([Supported copies](docs/INSTALL.md#supported-copies))
- About 50 GB of free disk space and an internet connection for the setup.
- 16 GB of RAM or more is recommended (12 GB works, but the build is slow).

## Install

1. Download the release from the [Releases page](https://github.com/miroslavdanutalexandru-alt/Resistance3Port/releases) and unzip **all** of it to a folder with no spaces in the path, for example `C:\Games\Resistance3Port` (or run the `Setup` exe from the release).
2. Run **`Setup.exe`**. If Windows says *"Windows protected your PC"*, click **More info → Run anyway** (it is not code-signed).
3. Click **ISO...** or **Folder...** and pick your game. Setup checks it at once and tells you if it can't be used ([why a copy is not accepted](docs/INSTALL.md#if-your-game-copy-is-not-accepted)).
4. Click **Install** and wait. Setup asks before installing the free build tools it needs ([details](docs/INSTALL.md#build-tools)), copies your game, builds it and starts the launcher. It shows progress and time left. If it stops, run it again and click **Resume**.

The first setup takes about **45-60 minutes with 32 GB of RAM** and about **2 hours with 16 GB**. It is mostly a one-time thing.

More: [full install guide and troubleshooting](docs/INSTALL.md) · [Setup FAQ](docs/FAQ.md) · [Steam Deck / Linux](docs/LINUX.md).

## Updating

- The launcher updates itself: when a new version is out it downloads it, rebuilds only what changed (usually 5-20 minutes) and keeps your settings, saves and game copy. If anything fails, the old files are put back. Prefer to be asked first? Set **Updates** to *Notify* (or *Off*) in the launcher.
- Or download the new Setup / zip and run it **over your existing folder** (same folder, not a new one).
- Your settings are also backed up in `%USERPROFILE%\Saved Games\Resistance 3\config`.

Details: [updates, settings backup and first launch](docs/INSTALL.md#updates-settings-backup-and-first-launch).

## Playing

Start **`Launcher.exe`** (or the desktop / Start-menu shortcut). It detects your PC and recommends settings (**Auto-detect**), and has every option: display, resolution, frame rate, upscaling (DLSS / FSR / XeSS), frame generation, controls, audio, mods and updates.

On the first start the launcher prepares the shaders from your game files, and the game compiles them once before you play (a progress panel shows the time left). Later starts take seconds. Why: [Shaders](docs/SHADERS.md).

**Default controls (keyboard and mouse):**

| Action | Key | Action | Key |
|---|---|---|---|
| Move | W A S D | Fire / aim | Left / right mouse button |
| Jump | Space | Secondary fire | Middle mouse / F |
| Crouch | C / Ctrl | Reload | R |
| Sprint | Shift | Melee | V / Mouse 4 |
| Use | E | Grenade | G / Mouse 5 (1 / 2 picks the type) |
| Weapon select | Q / mouse wheel | Pause | Esc |
| PC menu | F10 (or hold Esc) | More PC options | F9 |
| Performance overlay | F3 | Screenshot | F12 |
| Release the mouse | F8 | Photo mode | F7 |

Every key can be changed in the launcher (Controls page). **Controllers** (Xbox, DualShock, DualSense, Switch) work directly, and the on-screen button prompts follow the device you used last. Gyro aiming, modern aiming, **local co-op** (two players, split-screen) and an experimental **online** mode are explained in [docs/CONTROLS.md](docs/CONTROLS.md).

## Features

- Native Windows program: no emulator, no PS3 needed.
- Any resolution, 60 fps and higher frame rates, ultrawide (21:9 / 32:9).
- NVIDIA DLSS, AMD FSR 3.1 and Intel XeSS upscaling; frame generation (experimental); NVIDIA Reflex / AMD Anti-Lag 2.
- HDR output, colour-blind filters, extra crosshair, field of view.
- Keyboard and mouse with direct mouse look; full key rebinding; SDL3 controller support with gyro and rumble.
- Local split-screen co-op.
- PC settings inside the game's own Options menu, plus an F10 PC menu and F9 extras.
- Real 5.1 / 7.1 sound.
- Trophies as local achievements, with a Trophies page in the launcher.
- Mods folder and HD texture-pack support for modder-made packs (none included yet) ([docs/MODDING.md](docs/MODDING.md)).
- Shader pre-compiling with a shared shader list, for fewer stutters ([docs/SHADERS.md](docs/SHADERS.md)).
- Optional **PC remaster extras**, all off by default: motion blur, colour grading (LUTs), headphone 3D audio, full dynamic range, Sixaxis motion, DualSense adaptive triggers, "Original PS3 look" switch.
- Save backups, crash and hang reports, benchmark mode, game-file check, automatic updates.

Every feature in detail: [docs/FEATURES.md](docs/FEATURES.md). Every launcher option and switch: [docs/SETTINGS.md](docs/SETTINGS.md). How the port works: [docs/TECHNICAL.md](docs/TECHNICAL.md).

## How it works

- Setup decrypts the game's program from your copy and translates its PowerPC (PPU) and SPU code into C/C++ (static recompilation), re-applies this port's own fixes to that code, and compiles it into a normal Windows program with clang. Nothing is emulated at run time.
- [ps3recomp](https://github.com/sp00nznet/ps3recomp) (by sp00nznet, modified here) replaces the PS3 system: memory, threads, file system, audio, input and SPU scheduling.
- Graphics: the game's RSX command stream goes to RPCS3's RSX core and **Vulkan** renderer, built in as a library with this port's patch (DLSS / FSR upscaling, display modes, fixes for running outside the emulator). Setup downloads RPCS3's source and applies the patch.

### Insomniac engine quirks

- **Built around SPU jobs.** The main game thread hands collision, particles, animation and other work to the PS3's SPU co-processors and waits for the answers. On a PC those jobs run as translated code on ordinary CPU threads, so in heavy fights the frame rate is set by the main thread and those jobs, which is why a fast CPU helps most.
- **Made for 30 fps.** The game clock has minimum frame times, and some movement code assumes a 30 fps step: above about 75 fps the hero could not start walking. The port patches these so 60 fps and higher work.
- **Waits on the GPU.** The game asks the graphics chip how many pixels of an object were visible (occlusion / ZCULL queries) and uses the answers to hide things. On a PC, waiting for those answers stalled the renderer, and with upscalers the counts wobble, which made characters blink out (fixed).
- **Shaders are made on the fly.** Every PS3 shader has to be translated and compiled for your graphics card the first time it is seen, which causes stutters. A shared list of the shaders seen in full playthroughs, plus [shaderscan](https://github.com/miroslavdanutalexandru-alt/shaderscan), compiles them before you play.
- **16:9 only.** The game renders a 16:9 picture; for ultrawide the port widens the camera's view (Hor+), so shadows and culling follow.

### Why not a native renderer?

A renderer written just for this game would still have to translate the same PS3 graphics commands and shaders, so most of the work stays. And the renderer is not what limits the frame rate: after the render-thread fixes (in Resistance 2's first helicopter level it went from about 30 to about 54 fps; it now needs about 9 µs per draw), the game's own main thread and SPU jobs are the limit. A new renderer would also throw away the accuracy RPCS3 has built up over many years. So the work goes into the CPU side instead. The experimental native renderers are a developer option only; the RPCS3-based one is the default because it is the most complete.

The full technical notes are in [docs/TECHNICAL.md](docs/TECHNICAL.md).

## Known issues

- **DLSS is experimental:** some textures can shimmer and dark patches can appear. If they bother you, use AMD FSR 3.1.
- **Frame Generation is experimental:** expect some ghosting and HUD artifacts. Changing it in game applies at the next start.
- **Heavy fights and aiming down sights can slow down** (the game is CPU-heavy there).
- **Occasional microstutter, freezes or crashes** are possible, especially in later chapters.
- 60 fps and above change the game's timing; if something looks wrong, try 30 fps. 120 fps and above are less tested.
- Exclusive fullscreen can give black screenshots; borderless is recommended.

Full list: [docs/FAQ.md](docs/FAQ.md#known-issues-full-list).

## Future plans

No dates; priorities depend on what testers report ([details](docs/ROADMAP.md)).

- More stability and fewer stutters, using testers' reports; a bigger shared shader list.
- Online co-op through community servers (needs a stand-in for the shut-down servers).

**PC remaster ideas** (optional, like the remaster options already in; some need a lot of research and may not turn out possible):

- Photo mode with a free camera.
- Number keys 1-9 to pick weapons.
- Recolouring the game's own crosshair, and a background box for subtitles.
- Contact shadows, volumetric fog and god rays (not possible yet: the sun's direction can't be read reliably).
- Removing the cutscene black bars (not possible yet: they are part of the movies).
- Full-rate animation for distant characters.
- Bigger ideas, studied but not started: ray-traced shadows and reflections, split-screen on two monitors, longer-lasting bullet decals.

## Reporting problems

Use **Report a problem** in the launcher: it makes a zip with the logs (your user name is removed). Then open an issue on GitHub and attach it. How, and what's in it: [docs/REPORTING.md](docs/REPORTING.md).

A clear way to reproduce the problem, and the log from `logs\` for that session, help a ton.

## Credits and licences

- The Resistance 2 PC port, the base of this one (same runtime, launcher, DLSS bridge and fixes).
- [Killzone PC ports](https://github.com/drakolordx7/KillzoneRecomp) by drakolordx7: ideas for the launcher and quality-of-life features, with the maintainer's permission.
- [Resistance: Fall of Man PC port](https://github.com/Psyykosis/Resistance-Fall-of-Man-Recomp): this port builds on its runtime, tools and research (SPURS/SPU job handling, frame pacing, input, audio and video fixes).
- ps3recomp, by Ned Heller / sp00nznet: MIT.
- SoundTouch 2.4.1 by Olli Parviainen (audio time stretching), in `ps3recomp/third_party/soundtouch/`: LGPL-2.1 (`COPYING.TXT` there).
- at3_standalone, FFmpeg's ATRAC3 / ATRAC3plus decoders made standalone by the PPSSPP project (PPSSPP commit `ebc151f`), in `ps3recomp/third_party/at3_standalone/`: LGPL-2.1-or-later (`COPYING.LGPLv2.1` there). Like SoundTouch it is linked statically; this repository is the source you need to relink it with a modified version.
- Valve Fossilize (Vulkan pipeline recording and replay, `R2_FOSSILIZE`), with RapidJSON, miniz and dirent for Windows, in `ps3recomp/third_party/fossilize/`: MIT (`LICENSE` there, RapidJSON and dirent licences in their folders).
- RPCS3 (RSX core and Vulkan renderer), downloaded during setup and patched: GPL-2.0. Because the built game links RPCS3 code, **the built program is distributed under the GPL-2.0**; the patch in this repository is GPL-2.0 too.
- AMD FidelityFX SDK (FSR 3.1): MIT, © Advanced Micro Devices.
- NVIDIA DLSS SDK v310.9.16, downloaded during setup into `tools/dlss/` only after you accept NVIDIA's licence: NVIDIA RTX SDK licence (`tools/dlss/LICENSE.txt`), not part of this repository. It is used only by the separate DLSS bridge DLL that build.bat builds on your PC. This port uses NVIDIA DLSS; NVIDIA, GeForce RTX and NVIDIA DLSS are trademarks of NVIDIA Corporation.
- Intel XeSS SDK 2.1.1 (runtime `libxess.dll` and headers), downloaded during setup into `tools/xess/` only after you accept Intel's licence, and not part of this repository: Intel Simplified Software License (`tools/xess/LICENSE.txt`, third-party notices in `tools/xess/third-party-programs.txt`). `build.bat` copies the unmodified `libxess.dll` next to the game; reverse engineering it is not allowed. Needs the Visual C++ 2015-2022 runtime (14.40 or newer).
- NVIDIA Streamline SDK 2.14.16 (headers, `sl.*.dll`, `nvngx_dlssg.dll`, `NvLowLatencyVk.dll`), downloaded during setup into `tools/streamline/` only after you accept NVIDIA's licence, and not part of this repository. Headers: MIT (`tools/streamline/license.txt`); the DLLs are NVIDIA RTX SDK / Reflex redistributables (`tools/streamline/nvngx_dlss.license.txt`, `reflex.license.txt`, `3rd-party-licenses.md`). `build.bat` copies them unmodified next to the game.
- FFmpeg 7.1 (the BtbN `win64-lgpl-shared-7.1` build: unmodified `avcodec-61`, `avutil-59` and `swresample-5` DLLs), downloaded during setup into `tools/ffmpeg_bin/` for the game's videos and audio (the H.264, MPEG-2 video and AC-3 decoders): LGPL-3.0-or-later (`tools/ffmpeg_bin/LICENSE.txt`; `tools/ffmpeg_bin/SOURCE.txt` says where it came from and where its source is). It is loaded at run time and is not part of this repository. The FFmpeg headers in `ffmpeg/include/` are LGPL-2.1-or-later (see each file).
- RPCS3's `key_vault.cpp`, downloaded during setup and used only to decrypt your own copy.
- [shaderscan](https://github.com/miroslavdanutalexandru-alt/shaderscan) (GPL-2.0), downloaded by Setup; not part of this repository.
- The port's own code: MIT, see `LICENSE`.

## Support

This port is free and always will be: no paid builds, no early access and no perks. It is a fan project made in my spare time.
If you enjoy it and feel like buying me a coffee, it's genuinely appreciated and keeps the late-night debugging going ☕
[buymeacoffee.com/damiro98](https://buymeacoffee.com/damiro98)

A tip supports my own time and tools, such as [shaderscan](https://github.com/miroslavdanutalexandru-alt/shaderscan). It is not a payment for the game or this port, and nothing is unlocked by it. You still need your own copy of the game.
The projects in the credits above, ps3recomp and RPCS3 especially, deserve the support just as much.

*Resistance 3* is © Sony Interactive Entertainment, developed by Insomniac Games. This is an unofficial fan project, not affiliated with or endorsed by Sony or Insomniac. Please own the game you play.
