# Steam Deck and Linux (Resistance 3 PC port)

## Steam Deck / Linux

The port is a Windows program. On Linux and the Steam Deck it runs through Proton (Wine). This has not been tested on a real Deck yet, so treat it as experimental.

1. Build the port, either on Linux itself with `setup_linux.sh` (see [Building on Linux](#building-on-linux-experimental) below), or on a Windows PC with Setup (no file picker is needed: the installer and Setup find the game on their own, or take a typed path). If you built it on another PC, copy the whole port folder to the Deck, for example to `/home/deck/Games/Resistance3Port` (or a microSD card). Setup.exe / Setup.bat themselves do not run under Wine or Proton (they need Windows PowerShell and Visual Studio).
2. In Desktop Mode, open Steam → **Games → Add a Non-Steam Game to My Library…**, click **Browse**, and pick `Launcher.exe` in the port folder.
3. Right-click the new entry → **Properties → Compatibility** → tick **Force the use of a specific Steam Play compatibility tool** and choose **Proton Experimental** (or Proton 9.0 or newer).
4. Launch options are not needed. `SteamDeck=1 %command%` forces the Deck preset on other Linux PCs.

What the port does under Proton:

- The launcher detects Proton and the Deck (its hardware line says `Steam Deck` or `Wine / Proton`). On the Deck, **Auto-detect** picks a Deck preset: PS3 resolution, FSR 1 scaling to a 1280x800 window, 30 fps.
- **Preset: Steam Deck** (launcher, the *Recommended for your PC* panel): battery-friendly handheld settings on any PC — the Deck recommendation (PS3 resolution, FSR), **40 fps** (set the Deck's screen to 40 Hz), 30 fps menus, a 1280 x 800 window, 150 % UI scale and Xbox button prompts. The Deck is detected by `SteamDeck=1` (set by Steam), the APU name, or (Windows on a Deck) the SMBIOS board name `Jupiter` / `Galileo`; there the 40 fps / 1280 x 800 choices appear and 1280 x 800, 150 % UI and Xbox prompts become the defaults.
- **Preset: Handheld 800p** (remaster preset; launcher *Graphics › PC remaster*): for any handheld PC — the Deck preset's 1280 x 800 window, low quality tier, 150% UI and Xbox prompts, plus **FSR 3.1 Quality** at the 720p render resolution and a choice of **60 fps** (60 Hz screen) or **40 fps** (40 Hz mode). It only sets existing options; *Auto-detect* undoes it.
- The frame rate list gets a **40** option. Set the Deck's screen to 40 Hz (Quick Access → Performance) to match it. The window list gets **1280 x 800** (the Deck's screen).
- DLSS is not used under Proton; choose FSR instead. The Vulkan renderer runs on the Deck's own Vulkan driver.
- In the launcher, the controller's **A** or **Start** button starts the game. In game, Steam Input presents the Deck's controls as an Xbox controller.
- The update check works the same way and can be turned off in the launcher.

### Building on Linux (experimental)

`setup_linux.sh` does what Setup does, natively on Linux and without PowerShell: it checks and copies your game, decrypts the program file, generates the game code, downloads and patches RPCS3's renderer source (with git) and builds the same Windows programs with LLVM (clang-cl and lld-link). The Windows headers and libraries (Microsoft's C runtime and the Windows SDK) are downloaded from Microsoft with [xwin](https://github.com/Jake-Shadle/xwin) into `tools_cache/msvc_linux`, after you accept Microsoft's licence. You then play the result through Proton as described above. It has been checked less than the Windows setup, so please report problems with `logs/setup_linux.log`.

1. Install the tools (LLVM 22 or newer is recommended; with older LLVM the PGO profile is skipped and the game runs a bit slower):
   - Arch: `sudo pacman -S --needed python cmake ninja clang lld llvm git curl 7zip`
   - Fedora: `sudo dnf install python3 cmake ninja-build clang lld llvm git curl 7zip`
   - Debian / Ubuntu: `sudo apt install python3 python3-venv cmake ninja-build clang lld llvm git curl 7zip` (LLVM 22 from [apt.llvm.org](https://apt.llvm.org) if your release has an older one)
2. Get the port (git clone or the source zip) into a folder with about 50 GB free, then run:
   ```
   ./setup_linux.sh --game "/path/to/Resistance 3 [BCUS98176].iso"
   ```
   `--game` takes a decrypted .iso or a folder with `PS3_GAME` in it (for example from RPCS3's `games` folder). UDF disc images are unpacked with 7-Zip. Other options: `--jobs N` (fewer compile jobs if you have little RAM: 16 GB → 4, 8 GB → 2), `--check-only`, `--nopgo`; `./setup_linux.sh --help` lists them all.
3. Later rebuilds (after `git pull`): run `./setup_linux.sh` again (it regenerates the game code only when the code generator changed), or `./build_linux.sh` for a build only.

Steam Deck: SteamOS's system folders are read-only, so install the tools inside a [distrobox](https://distrobox.it/) container (for example Arch) and run `setup_linux.sh` there, or build on another Linux PC and copy the folder over. The build takes a long time on the Deck's 4 cores.

Not on Linux: NVIDIA DLSS / DLSS Frame Generation and Intel XeSS are not set up (Proton does not offer DLSS to the port; FSR 3.1 is used), and the launcher's **Update now** is not offered under Proton (the updater is a Windows PowerShell script): update with `git pull` and `./setup_linux.sh`, or the new release's source.
