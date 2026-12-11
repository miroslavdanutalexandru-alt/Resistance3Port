# Controls, local co-op and online (Resistance 3 PC port)

Every control option of the port in detail: keyboard and mouse, controllers, gyro, split-screen co-op and the experimental online mode. The short version is in the [README](../README.md#playing). All of these options are in the launcher; the full list of launcher options is in [SETTINGS.md](SETTINGS.md).

## Controls

Keyboard and mouse are supported out of the box: WASD move, Space jump, C/Ctrl crouch, Shift sprint, direct mouse look, Mouse1 fire, Mouse2 aim, Mouse3/F secondary fire, R reload, V/Mouse4 melee, G/Mouse5 grenade, 1/2 grenade type, Q / wheel weapon select, E use, Esc pause, Tab select, F8 releases the mouse. Controllers work too. All keyboard and mouse bindings can be changed in the launcher (Controls page, two keys per action; saved in `controls.txt`).

**Button prompts follow the device you used last.** Touch the keyboard or mouse and every on-screen prompt shows your keys; press a button or move a stick on a controller and they switch to that controller's buttons. Switching is instant and works anywhere, mid-game or in a menu. With an Xbox / XInput controller (or any non-PlayStation pad) the prompts show Xbox buttons, drawn by the port as simple coloured letters (no copied artwork):

| PS3 | Xbox | PS3 | Xbox |
|---|---|---|---|
| Cross | A | L1 / R1 | LB / RB |
| Circle | B | L2 / R2 | LT / RT |
| Square | X | L3 / R3 | LS / RS (stick click) |
| Triangle | Y | Select / Start | View / Menu |
| D-pad | D-pad | Left / right stick | Left / right stick |

With the XInput backend (`PAD_BACKEND=xinput`), a Sony DualShock 3/4 or DualSense that is plugged in (detected by its USB/Bluetooth ID, used through DS4Windows / Steam Input as XInput) keeps the PlayStation symbols; with SDL3 (default) the prompts follow the controller type, see *Controllers (SDL3)* below. The launcher's **Controller button prompts** option forces Xbox or PlayStation.

Where the prompts are replaced: Resistance 3's menus and HUD are Scaleform (Flash) movies, and every button symbol in them, on every screen, is one of the game's 18 `img://iconN` button pictures. The port swaps those pictures for the device in use, which covers the title / "Press Start" screen, the main menu, the lobby and options, the pause menu, loading-screen tips, the HUD and tutorial hints. Text that names a button inside a sentence (tutorials, hints) uses a symbol character; on keyboard that is rewritten to the key's name. PlayStation Move pictures are left alone. Prompts name the game's default button layout; if you remap buttons in the game's own options, they still name the default ones. `R2_KEY_PROMPTS=0` turns all of this off (PS3 symbols always).

**Mouse look is direct:** raw mouse counts turn the camera's yaw and pitch each frame (× the launcher's sensitivity, with its invert option), not an emulated right stick: no acceleration, dead zone or speed cap. While aiming down sights the turn rate is scaled by the scope zoom (`R2_ZOOM_SENS`: 1 = default, 0 = no scaling, up to 2). Mouse movement made while the camera isn't yours (menus, pause, cutscenes) is dropped, so the view doesn't jump afterwards. The launcher's **Mouse aiming = Classic** switches back to stick emulation. The shooting-range tutorial's look test ("look at the top target, then the bottom one") reads the mouse direction correctly, so it no longer offers to invert vertical look to mouse players who looked the right way (`R3_ML_LOOK_TRACK=0` restores the game's stick-only test). The game has no mouse pointer in its menus; use the keyboard (arrows / Enter / Esc) or a controller. F8 frees the cursor.

**Aiming and sticks** (launcher, Controls page):

| Option | Values | Variable |
|---|---|---|
| Vertical mouse sensitivity | **Same as horizontal**, 50 %, 75 %, 125 %, 150 %, 200 % | `PAD_MOUSE_SENS_Y=<0.1..4>` (multiplies the up/down mouse speed, direct and classic mouse aiming) |
| Aiming sensitivity | **Game default**, 50 %, 75 %, 125 %, 150 % | `R2_ADS_SENS=<0.1..3>`: extra mouse multiplier while aiming down the sights or through a scope (on top of the zoom scaling) |
| Aim mode | **Hold**, Toggle | `PAD_AIM_TOGGLE=1`: the Aim key / left bumper (L1) toggles aiming; menus release it. Keyboard, mouse and controller |
| Aim assist | **Auto (off with mouse, on with controller)**, On, Off | `PORT_AIM_ASSIST=on\|off`: the game's aim assist (your aim slows down over an enemy and is pulled toward it). Unset / `auto`: off for the keyboard & mouse player, on with a controller (in split-screen only the keyboard & mouse player loses it); `on`: always, as on PS3; `off`: never. Also in game (F9, and Options > PC Controls & HUD), where a change takes effect at once. Enemies aim as before |
| Stick deadzone | **Default** (XInput standard, per axis), Small 8 %, Medium 15 %, Large 25 %, Very large 35 % | `PAD_DEADZONE=<0..0.9>` (radial) |
| Stick response curve | **Default**, Linear, Precise (1.6), Very precise (2.2), Fast (0.7) | `PAD_CURVE=<0.5..3>`: stick travel past the deadzone raised to this power |
| Stick outer deadzone | **Off**, 5 %, 10 %, 15 % | `PAD_OUTER_DEADZONE=<0..50>`: that much of the stick's edge already counts as full deflection (worn sticks) |
| Stick anti-deadzone | **Off**, 10 %, 20 %, 30 % | `PAD_ANTI_DEADZONE=<0..50>`: the smallest movement past the deadzone starts at this much, skipping the game's own deadzone |
| Trigger deadzone | **Off**, 10 %, 20 %, 30 % | `PAD_TRIGGER_DEADZONE=<0..90>`: L2 / R2 count only past this much travel (rescaled after it) |
| Turn boost | **Off**, 90, 180, 270 deg/s | `PAD_TURN_BOOST=<deg/s>`: right stick held at the edge for a moment ramps in extra turn speed (0.35 s), added like gyro/mouse turning; not while aiming |
| Modern aiming | **Off**, On | `PORT_PAD_MODERN_AIM=1`; `PORT_PAD_MODERN_CURVE=linear|<exponent 0.5..4>` (default linear, as the game); `PORT_PAD_MODERN_DZ=<0..50 %>` (default 24): round (radial, Halo MCC-style "Modern aiming") right stick: scaled round deadzone, no squircle, so the view turns in the exact direction you push and diagonals are as fast as straight. Outer / anti-deadzone still apply; the move stick is unchanged. Launcher rows *Modern aiming*, *Modern aiming curve*, *Modern aiming deadzone*; also in F9. |
| Crouch button (experimental) | **As the game**, Toggle, Hold | `PAD_CROUCH_MODE=toggle\|hold` (Circle / B): the port turns presses into a held button (toggle) or taps on press and release (hold) |
| Sprint button (experimental) | **As the game**, Toggle, Hold | `PAD_SPRINT_MODE=toggle\|hold` (L3), same way |
| Game crosshair | **On**, Off | `R3_RETICLE=0`: hides the game's own crosshair (the lines around the screen centre, and the centre dot with PlayStation Move). Scope overlays (Marksman, Deadeye and the like) still show. Turning it back on shows it at once |
| Hit markers | **On**, Off | `R3_HITMARKER=0`: hides the marker the game draws over the crosshair when a shot hits |
| Weapon wheel on keyboard & mouse (no launcher option) | **On**, Off, Left stick only | `PORT_KBM_WHEEL=0\|left`: while the weapon wheel key (Q) is held, moving the mouse toward a slot (or WASD, diagonals included) picks it, and the choice stays until you let go of Q; the view holds still meanwhile. `0` = old behaviour (only the left stick from WASD, which menu mode could take away). `left` = only the left stick (which is what the wheel reads), not also the right one |
| Number keys pick weapons (remaster; launcher *Controls › PC remaster*) | **Off**, On | `PORT_WEAPON_KEYS=1`: keys 1-9 pick the 1st..9th weapon you carry, in the order Switch weapon (Triangle) goes through them; the game does the switch itself, with its own checks (nothing happens mid-reload, with a special weapon in hand, in a vehicle or while the wheel is open). Whatever `controls.txt` puts on 1-9 (by default 1 / 2 = grenade type) is not used then; `logs\run.log` lists the dropped lines. Without the option, the launcher's *Weapon keys* rows (`WEAPON1`..`WEAPON9` in `controls.txt`, no keys by default) do the same for any key. The *Last weapon* row (`WEAPON_LAST`, no key by default) goes back to the weapon you held before, with the same checks, whether the option is on or off |

All of these are also in game (**F9**, *More PC Options*) and apply at once. The crouch / sprint conversion assumes the game's own behaviour of those buttons; leave them on *As the game* if crouching or sprinting misbehaves.

**Controllers (SDL3).** The port reads controllers through SDL3 (built in, no extra DLL): Xbox, DualShock 4, DualSense, DualShock 3 (with its Windows driver), Switch Pro and Joy-Con work directly, over USB or Bluetooth. **DSX, DS4Windows and Steam Input are not needed**, and work best closed: they can hide the real controller from other programs (HidHide) and show only their virtual Xbox pad. If they run anyway and the port sees both the real controller and the tool's virtual copy, the copy is recognised by its mirrored input and ignored, so it doesn't become a ghost player 2 (with local co-op off, the default, a second controller never becomes player 2 anyway). Controllers can be plugged in and out at any time, no restart, up to 8. Rumble works on every pad that has it (DualSense included), and a DualShock 4 / DualSense light bar shows the player's colour (player 1 blue, player 2 red). If SDL3 can't start, the port falls back to XInput automatically (`logs\run.log` shows `[cellPad] controllers: SDL3` or `SDL3 could not start`; a build made without SDL3 says `controllers: XInput only`). If a controller isn't seen, `logs\run.log` lists every controller SDL3 found (`[pad-sdl3] controller 1: ...`), controllers it can't use, and notes when HidHide or a Steam setting may be hiding one.

**Button prompts by controller type:** with *Controller button prompts = Auto*, a PlayStation pad (DualShock 3/4, DualSense) shows PlayStation symbols and an Xbox or other pad shows Xbox letters. Switch controllers are read by button position (the bottom button is Cross); with *Nintendo button layout = Nintendo style* A (right) confirms and B cancels as on a Switch, and the prompts show the Xbox-style letters. Under Steam Input the real controller type is used when SDL reports it; otherwise set the prompts by hand.

**Gyro aiming** (DualShock 4, DualSense, Switch Pro, Joy-Con; off by default): turning the controller turns the view, added directly to the camera like the mouse (smooth, not limited by the stick). *While aiming* only uses it with the Aim button (L1 / LB) held. Leave the controller still for about a second after it connects so the resting drift is calibrated. In split-screen co-op each player's gyro moves only their own view (as a right-stick input, like the second player's mouse).

| Option (launcher Controls page / in game *More PC Options*) | Values | Variable |
|---|---|---|
| Controller support | **SDL3**, XInput | `PAD_BACKEND=sdl3\|xinput` (restart). `sdl2` is accepted and uses SDL3 |
| Gyro aiming | **Off**, On, While aiming | `PAD_GYRO=0\|1\|aim` |
| Gyro sensitivity | **2x**, 0.5x-6x | `PAD_GYRO_SENS=<0.05..20>` (view degrees per controller degree) |
| Gyro vertical | **Normal**, Inverted | `PAD_GYRO_INVERT_Y=1` (on top of the game's own invert setting) |
| Gyro turning axis | **Controller**, Player | `PAD_GYRO_SPACE=local\|player` (player = yaw around gravity, works flat or upright) |
| Gyro calibration | **On connect**, Off | `PAD_GYRO_CALIBRATE=0` turns off the 1 s still-calibration |
| Sixaxis motion (remaster; launcher *Controls › PC remaster*) | **Off**, On | `PAD_SIXAXIS=1` sends the pad's real accelerometer / gyro to the game's Sixaxis words (tilt / shake prompts); SDL3 controllers only |
| Light bar | **Player colour**, Off | `PAD_LIGHTBAR=0` |
| Nintendo button layout | **By position**, Nintendo style | `PAD_NINTENDO_SWAP=1` |
| Vibration | **100 %**, 75 %, 50 %, 25 %, Off | `PAD_RUMBLE=<0..100>` (`off` = 0): both motors scaled; Off also tells the game rumble is off (system setting). Also in the game's Options (*PC SETTINGS*) |
| Confirm button | **Cross**, Circle | `PS3_ENTER_BUTTON=circle`: the PS3 system setting the game reads at start (Japanese layout: Circle accepts, Cross goes back). Keyboard Enter / Esc / Backspace keep meaning confirm / back in menus. Restart; a menu that hard-codes its buttons ignores it |
| Controller in the background | **Auto**, On, Off | `PAD_BACKGROUND_INPUT=1\|0`: Auto = controllers keep working while another window has the focus only with *Keep running* or *Mute only* in the background (SDL's background-events hint is always on; the port decides) |
| Button prompts: Nintendo | (Controller button prompts) | `R2_PAD_GLYPHS=nintendo`: Switch-style A / B / X / Y prompts (by position: A right, B bottom; with *Nintendo button layout = Nintendo style* the letters follow the swapped buttons). *Auto* picks it for a Switch controller |
| (no launcher option) | **On** | `PAD_DEDUP=0` keeps virtual duplicates (DSX / Steam Input / DS4Windows / ViGEm) as separate controllers. With it on, a controller that connects while another one is playing joins once it is used on its own; one that copies several different inputs of the other controller is ignored until several different buttons are pressed on it while the other controller is untouched (and is still watched after that) |
| (no launcher option) | **360** | `PAD_GYRO_STICK_DPS=<deg/s>`: gyro speed that equals a full right stick (co-op / classic mouse aiming, where gyro drives the stick) |

With `PAD_BACKEND=xinput` the old behaviour returns: XInput only (up to four), PlayStation pads through DS4Windows / Steam Input, no gyro or light bar.

## Local co-op

Two players on one PC, split-screen, as on PS3. No PSN account is needed: the port provides a second local user.

**Starting it:** in the launcher, Controls page, set **Local co-op (split-screen)** to **On** (it is off by default, so a second controller, or a virtual copy of your controller made by DSX / DS4Windows / Steam Input, can't start split-screen by itself). Plug in two controllers (or one, with *Player 2 uses keyboard and mouse*). Main menu → **Campaign** → the co-op / split-screen option. On the lobby screen, press **START on the second controller** (or Enter / Esc on the keyboard for a keyboard player 2): on PS3 this opens the "select a user" box; the port answers it at once with a local user named **Player 2**, and player 2 is in. Start the chapter and the screen splits.

Resistance 3 counts at most two local players, ignores PlayStation Move pads, and won't let one user join twice (so player 2 is always the second local user).

**Who is who:**

- With local co-op off (the default): one player. Player 1 = the keyboard and mouse plus **the controller you used last**: pick up any connected controller and press a button, and it takes over. The game never sees a second controller.
- With local co-op on: player 1 = the keyboard and mouse plus the first controller found.
- Player 2 = the next controller. A controller keeps its player while it stays plugged in. A controller plugged in later takes the lowest free player; when one is unplugged, its player has no input until it is plugged back.
- With two local players the direct mouse look is off. The mouse then moves the keyboard player's view like a right stick (it would otherwise turn both heroes).

**Options** (launcher, Controls page; or `settings.bat`):

| Option | Values | Variable |
|---|---|---|
| Local co-op (split-screen) | **Off**, On | `PAD_COOP=1`: a second controller can join as player 2. Off (`PAD_COOP=0` or unset): the game sees only player 1, and extra controllers (or duplicate virtual pads from DSX / Steam Input / DS4Windows) can't join. *Player 2 controller* and *Player 2 uses keyboard and mouse* apply when it is On (outside the launcher, with `PAD_COOP` not set at all, setting `PAD_P2_CONTROLLER` or `PAD_P2_KEYBOARD` turns it on) |
| Player 1 controller | **Automatic**, Controller 1-8 | `PAD_P1_CONTROLLER=<1..8>`: the controller that is player 1 (SDL3: in the order they were connected; XInput: 1-4, Windows' XInput order). Automatic = the controller used last (co-op off) or the first one found (co-op on) |
| Player 2 controller | **Automatic**, Controller 1-8 | `PAD_P2_CONTROLLER=<1..8>`: the controller that is player 2 (numbered as above) |
| Player 2 uses keyboard and mouse | **Off**, On | `PAD_P2_KEYBOARD=1`: player 1 = the first controller only, player 2 = keyboard and mouse |
| (no launcher option) | **2** | `PS3_LOCAL_USERS=<1..4>`: local users the game sees. `1` = player 2 can't sign in. `PS3_USER2_NAME=<name>` renames player 2 |

`logs\run.log` shows which controller each player got (`[cellPad] player 2 <- controller 2`) and when the game counts two local players (`[coop] local players: 2`).

**Known limits:** Player 2's progress and settings are not saved separately (as on PS3 for a guest player). If you use NVIDIA DLSS, it may not work right in split-screen. Turn it off (or use FSR / no upscaler) for co-op if the image smears or one half looks wrong.

## Online (experimental)

Off by default; nothing here touches the network unless you turn it on. This is groundwork, not working online play: see the limits below.

**Turning it on:** launcher, Controls page → **Online (experimental)** → On (or `set PORT_ONLINE=1`). Copy `online.ini.example` to `online.ini` next to `run.bat` and put in **your own** RPCN account (make one with RPCS3 first; the port never creates accounts). `online.ini` is ignored by git; never share it.

What it does with `PORT_ONLINE=1`:

- Turns on real sockets for the game (`PS3_NET_ONLINE=1`).
- With `rpcn_user` and `rpcn_password` set, the game is told it is signed in, as that RPCN name. When the game asks for a sign-in ticket, the port connects to `rpcn_host` (TLS, port 31313), logs in and gets the ticket from RPCN, as RPCS3 does.
- Sends the game's server lookups (`gethostbyname`, and the HTTP requests the game makes through `cellHttp`) to `host.<name> = <ip>` entries first, then to the `dns =` server (for community revival servers that are reached through a custom DNS), then to Windows' DNS. HTTP keeps the original name in the `Host:` header.
- Provides the socket calls the game's own server code imports (`sendmsg`, `recvmsg`, `inet_ntop`, `gethostbyaddr`) on top of the usual ones.

| Variable / `online.ini` key | Meaning |
|---|---|
| `PORT_ONLINE=1` | Turn it on (default off) |
| `PORT_ONLINE_CONFIG=<path>` | Read another file instead of `online.ini` |
| `PORT_ONLINE_PROBE=1` | At start-up, only check that `rpcn_host` answers (TLS + server version; no login). The result is in `logs\run.log` (`[online] probe`) |
| `rpcn_host`, `rpcn_user`, `rpcn_password`, `rpcn_token` | RPCN server (default port 31313) and your account. The password and token are never written to the log |
| `dns` | IPv4 address of a DNS server for the game's lookups |
| `host.<name>` | Fixed IPv4 address for one host name |

`logs\run.log` lines start with `[online]` (config read, sign-in state, ticket requests) and `[sys_net] gethostbyname` (each server name the game looks up and where it went).
**Limits:** Resistance 3's official servers are shut down and there is no known community server, so there is nothing to play online against yet. The port only signs in and fetches tickets; matchmaking, voice and NAT are untested and some online functions are still stubs. R3 does not use RPCN rooms (NP Matching2) or Medius: it talks to Insomniac's own "MR" universe/galaxy servers (ports 12350/12351 by default) and to an HTTP login server, so a LAN mode needs a stand-in for those servers. That stand-in does not exist yet (the protocol is not reverse-engineered).
