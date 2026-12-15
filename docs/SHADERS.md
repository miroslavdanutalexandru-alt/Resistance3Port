# Shaders: fewer stutters on first play

The PS3 game uses a few thousand small graphics programs ("shaders"). On a PC each one, together with the settings it is
drawn with (a "pipeline"), has to be compiled by your graphics driver before it can be used. If that happens in the middle
of a fight, the game hitches for a moment. The port does three things so this happens as little as possible.

## 1. shaderscan: shaders from your own game files

[shaderscan](https://github.com/miroslavdanutalexandru-alt/shaderscan) is a small separate tool (GPL-2.0, its own
repository). Setup downloads it for you into `tools\shaderscan.exe` (the version is pinned in `tools\shaderscan.version`
and checked with a SHA-256 hash, by `tools\get_shaderscan.ps1`).

On your first **Play**, the launcher runs it once: it reads every shader out of **your own** game files and puts them
into the shader cache. A progress panel shows; **Skip for now** (or Esc) skips it and the game starts anyway. The log is
`logs\shaderscan.log`. It runs again only after a new shaderscan version or after *Rebuild shader cache*.

## 2. The shared shader list (pipeline list)

Some pipelines only appear while you play, so shaderscan can't find them from the files alone. Testers played through
every chapter with recording turned on, and those pipelines were collected into a **shared shader list**,
`tools\pipeline_seed.bin` (about 1,500 pipelines in 0.4.0-beta; 1,782 after a run from every checkpoint of all 11
campaign levels).

- It holds **only identifiers and render settings**: no shader code and no game data. The shaders themselves always come
  from your own game files through shaderscan; an entry whose shaders are missing is just skipped.
- At start-up these pipelines are compiled together with your own cache (*Compile shaders before playing*), so the first
  visit to an area no longer hitches or skips drawing while they compile.
- It is on by default. Launcher: *Performance › Shader cache › Shared shader list*.

## 3. Compile shaders before playing

With *Compile shaders before playing* on (the default), the game builds every known pipeline before the first frame,
behind a **Compiling shaders N / M, about N min left** panel. The first start (and the first start after a graphics
driver update) takes longer; after that it's a few seconds.

## Helping: send in the pipelines your game found

If you play further than most testers, your game may have built pipelines that are not in the shared list yet. You can
send them in:

1. In the launcher open **Saves & tools › Export discovered shader pipelines**.
2. It writes `shadercache\my_pipeline_seed.bin` and opens the folder. The file has the same format as the shared list:
   identifiers and render state only. **Nothing is uploaded.**
3. Attach the file to a GitHub issue or a bug report (see [REPORTING.md](REPORTING.md)). It is merged into the list for the
   next release.

For testers who want to record on purpose: *Advanced › Testing: new fixes › Record shaders built during play (for the
shared list)* writes every new pipeline to `shadercache\recorded_pipelines.txt`, tagged with the level.

## For developers

- `scripts\make_shader_seed.ps1 -Recorded <files or folders>` merges recordings into `tools\pipeline_seed.bin`.
- `scripts\export_pipeline_seed.ps1 [-Cache <shaders_cache>] [-Out <file>] [-Merge] [-ScanManifest <manifest>]` exports
  a whole played cache; `-ScanManifest` takes the manifest of a full shaderscan run so only play-only pipelines go in.
- The switches (`PORT_SHADER_PRELOAD`, `PORT_SHADER_SEED_DISABLE`, `PORT_SHADER_SEED_FILE`, `PORT_SHADER_RECORD`, ...) and the
  cache files are described in [TECHNICAL.md](TECHNICAL.md#shader-precompile-and-rebuilding-the-shader-cache); shaderscan
  in this port in [ps3recomp/docs/SHADERSCAN.md](../ps3recomp/docs/SHADERSCAN.md).
