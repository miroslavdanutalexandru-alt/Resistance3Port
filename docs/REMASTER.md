# PC remaster options

The port plays like the PS3 game by default. The **PC remaster** options add things the PS3 version didn't have. Every one of them is **off by default**. You'll find them in the launcher under *Graphics / Controls / Audio › PC remaster*, and in game in the F9 menu (*More PC Options*). There, **Original PS3 look** turns them all off at once.

## Available now

| Option | Setting | What it does |
|---|---|---|
| Motion blur | `PORT_MBLUR` (25-100) | Blurs moving parts of the picture. Needs DLSS, DLAA, FSR 3.1 or XeSS anti-aliasing. |
| Colour grading (LUT) | LUT + strength | Grades the picture with a `.cube` file from the `luts` folder. |
| HD texture pack | `RSX_TEXTURES_HD` | Loads HD replacement textures from the `textures_hd` folder. |
| Handheld 800p preset | (launcher button) | Battery-friendly settings for handheld PCs. |
| Headphone 3D audio | `PORT_SPATIAL_AUDIO` | Turns the surround mix into 3D sound on headphones (Windows Sonic, Dolby Atmos or DTS Headphone:X). |
| Full dynamic range | `PORT_AUDIO_FULL_RANGE` | Keeps loud and quiet sounds apart, so explosions don't pump. |
| Sixaxis motion | `PAD_SIXAXIS` | Uses the controller's motion sensors for the game's tilt / shake prompts. |
| DualSense adaptive triggers | `PAD_ADAPTIVE_TRIGGERS` | Trigger resistance when firing and aiming (PS5 controller). |
| **Number keys pick weapons** (new) | `PORT_WEAPON_KEYS` | Keys 1-9 pick the 1st-9th weapon you carry, in the order *Switch weapon* goes through them, through the game's own weapon switch. While it's on, whatever `controls.txt` puts on 1-9 is unused (by default 1 / 2 = grenade type), so give that a new key. See [CONTROLS.md](CONTROLS.md). |
| **Free camera in photo mode** (new) | `R3_FREECAM` | In photo mode (F7) the game freezes and the camera flies freely: WASD move, Q / E down / up, right mouse button + mouse (or arrow keys) look, Shift fast, Ctrl slow. The game's own camera is moved, so culling, level of detail and lighting follow it. Your gun stays where the player stands. |
| **Longer-lasting bullet holes** (new) | `R3_DECALS` | Bullet holes and scorch marks stay 2-8x longer (PS3: about 80 s) and 2-8x more of them are kept (PS3: 512). The pool only grows when the level has the memory to spare. |
| Discord status (now with difficulty) | `R3_DISCORD` | Shows the level and the campaign difficulty, e.g. "Haven Town Ridge - Hard". |
| **Custom difficulty** (new, Advanced › Custom difficulty) | `R3_DIFF_DAMAGE`, `R3_DIFF_HEALTHDROPS`, `R3_DIFF_AMMO` | Enemy damage x0.5-x3, health pickups and ammo pickups x0.5-x2, on top of the difficulty picked in the game (scales the game's own difficulty tables). |

## Looked at, not possible yet

These were researched in the game code. Each one is blocked for the reason given. If that changes, it will come back as an opt-in option.

| Idea | Why not yet |
|---|---|
| The game's own chapter titles in Discord | They haven't been found yet, so the level folder name is shown. |
| Longer-lasting shell casings | Casings come from a different pool that hasn't been found yet (bullet holes and scorch marks are done: `R3_DECALS`). |
| Subtitle background box, recolouring the game's own crosshair | The renderer sees the HUD as anonymous textured draws, so subtitles and the crosshair can't be told apart reliably. The port's extra crosshair does have colours. |
| Contact shadows, volumetric fog, god rays | They need the sun / main light direction, which can't be read reliably from the game. |
| No letterbox bars in cutscenes | The bars are part of the movies and the cutscene camera. |
| Full-rate animation for distant characters | No such slow-down was found in the game code, so there's nothing to switch off. |
| Better depth precision (reversed-Z), skin shading | Both change how every surface is drawn and cause visible errors without the game's material data, so they're not safe. |
| Ray-traced shadows and reflections | Months of work, research only. |
| Online co-op | Resistance 3 used Sony's servers, which are gone, and no community server exists. A LAN / direct-IP test is the first realistic step. |
| Two-monitor split-screen | Needs a second full render of the game. |

See also [ROADMAP.md](ROADMAP.md).
