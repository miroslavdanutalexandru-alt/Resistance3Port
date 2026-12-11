# Roadmap

What's planned after the 0.4.0 beta. Nothing here has a date; priorities depend on what testers report. The same list,
shorter, is in the README under [Future plans](../README.md#future-plans).

## Stability and performance

- Keep fixing the remaining occasional freezes and crashes, using testers' reports and logs from every chapter.
- Reduce the remaining microstutter and the slowdowns in the heaviest fights.
- Grow the shared shader list with pipelines testers send in ([SHADERS.md](SHADERS.md)).
- Make DLSS and Frame Generation less experimental.

Full list of the PC remaster options, and the reasons the open ideas below are blocked: [REMASTER.md](REMASTER.md).

## PC remaster ideas (not done yet)

These were looked at for the PC remaster options. They need more reverse engineering of the game first, or were found
not to be possible yet:

- **Photo mode with a free camera.** F7 photo mode (pause, hide the HUD) already exists; a free camera needs the game's camera data to be found first.
- **Recolouring the game's own crosshair, and a subtitle background box.** The extra crosshair has colours; the game's own HUD pieces can't be told apart reliably yet.
- **Contact shadows, volumetric fog and god rays.** Not possible yet: the direction of the sun / main light can't be read reliably from the game.
- **Removing the black bars (letterbox) in cutscenes.** In Resistance 3 the bars are part of the movies and the camera, so not possible yet.
- **Full-rate animation for distant characters.** No such slowdown was found in the game's code.
- **Better depth precision (reversed-Z) and skin shading.** Not safe or not possible with what is known about the game's rendering today.
- **Chapter titles in the Discord status.** The status shows the level folder's name (*Haven Town Ridge*); the game's own chapter title has not been read yet.

Done since: **Number keys 1-9 for weapons** (*Controls › PC remaster › Number keys pick weapons*, `PORT_WEAPON_KEYS=1`,
off by default; see [CONTROLS.md](CONTROLS.md)); **the campaign difficulty in the Discord status** (*Haven Town Ridge - Hard*).

## Bigger ideas (design studies only)

- **Ray-traced shadows and reflections.** Possible as research, not as a near-term feature (months of work).
- **Online co-op.** Resistance 3 used Sony's own servers, which are gone, and no community server exists; a LAN / direct-IP test is the first realistic step, with an uncertain outcome. The groundwork is in [CONTROLS.md](CONTROLS.md#online-experimental).
- **Split-screen across two monitors**, with keyboard and mouse for one player and a controller for the other.
- **Longer-lasting shell casings and bullet decals.**
- Possibly one launcher for all three Resistance ports.

## Ports in the series

- [Resistance: Fall of Man](https://github.com/miroslavdanutalexandru-alt/Resistance-Fall-of-Man-Recomp)
- Resistance 2
- Resistance 3 (this repository)
