# Resistance 3 PC port: 0.4.0-beta release notes

**Version:** 0.4.0-beta (GitHub pre-release).

> **Before you start**
> - **Already have 0.3.x installed?** Use **Update now** in the launcher, or download **`Resistance3Port-Setup-0.4.0-beta.exe`** and run it over your install (same folder). Your settings, saves and game copy are kept.
> - **The update takes a while:** the game's PowerPC hooks changed, so Setup generates the PowerPC half of the game code again (about 10 to 25 minutes) and then rebuilds what changed. It shows progress and time left for every step. If you update a git checkout by hand, run `Setup.bat` afterwards.
> - **New install?** Download `Resistance3Port-Setup-0.4.0-beta.exe` and run it. It finds your game copy and builds the port on your PC; the first setup takes about 45 minutes to 2 hours, depending mostly on your RAM. Install into a folder **without spaces** (the default `C:\Games\Resistance3Port` is fine).
> - You need your **own decrypted copy** of the game (US disc BCUS98176, version 1.00; the EU disc BCES01118 is experimental). No game files are included.
> - **The first start compiles shaders for longer**, once. After that it takes seconds.
> - **Frame Generation is still experimental.** FSR 3.1 is the safe choice.
> - **The new PC remaster options are all off by default:** the game looks and sounds like the PS3 until you turn them on.
> - Items marked *Not yet tested* in the detailed notes are new; please report how they work for you.
> - The `.zip` (`Resistance3Port-0.4.0-beta-Windows-x64.zip`) has the same content as the installer (run `Setup.exe` inside it); `Resistance3Port-0.4.0-beta-source.zip` is the source only. Checksums are in `SHA256SUMS.txt`.
> - If you enjoy it and feel like buying me a coffee: [buymeacoffee.com/damiro98](https://buymeacoffee.com/damiro98) ☕

A native PC port of *Resistance 3* (PS3) built by static recompilation: the game's PowerPC and SPU code is translated to C/C++ and compiled for Windows. Graphics go through RPCS3's Vulkan renderer, built into the game as a library.

> **No game files and no prebuilt game are included.** This release is the source code plus Setup. You need your own legally dumped copy of the game; Setup builds the game on your PC from that copy.

This is a **beta**. I have only tested it on my PC (Ryzen 5 5600X, GeForce RTX 5070, Windows 11); community testers have played further into the game. Expect bugs, and please report them ([REPORTING.md](REPORTING.md)).

## Highlights

- **Faster in heavy fights:** the game and the renderer now work on frames at the same time (about 20% faster in busy scenes), plus many smaller speed-ups.
- **Fewer shader stutters on first play:** a shared shader list, collected by testers across every chapter, is compiled before you play ([how it works](SHADERS.md)).
- **Sharper picture:** the 3D scene now really uses the full render resolution you pick.
- **Closer to the PS3:** the most accurate graphics settings are now the default, and the game's maths matches the PS3 more exactly.
- **Many freezes and crashes fixed:** the root cause of the Haven / St. Louis "job 403" freezes, the Mississippi chapter-end freeze, a crash in fights at high frame rates and a renderer crash while walking.
- **Visual fixes:** Capelli's rainbow neck, green surfaces with anti-aliasing off, grass drawn as squares, dark bodies, flickering lens flares and black frames when aiming.
- **New optional PC remaster extras (all off by default):** motion blur, HD texture packs, colour grading, headphone 3D audio, Sixaxis motion and DualSense adaptive triggers.
- **New launcher tools:** verify your game files, and export the shaders your game found to help everyone.

## More

- Everything that changed, in plain words: [CHANGELOG.md](CHANGELOG.md).
- The full technical notes of this and every earlier release: [RELEASE_HISTORY.md](RELEASE_HISTORY.md).
- Install help: [INSTALL.md](INSTALL.md). Questions and known issues: [FAQ.md](FAQ.md).
