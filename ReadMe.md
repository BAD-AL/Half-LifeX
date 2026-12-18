# Half-LifeX - 1.0 (64 MB)  ([BAD-AL Branch](https://github.com/BAD-AL/Half-LifeX))
 

Half-Life 1, Half-Life: Blue Shift and Half-Life: Opposing Force on the original Xbox, using Xash3D and FakeGLx (OpenGL on top of Direct3D 8).

This is a fork of [brentdc-nz/Half-LifeX](https://github.com/brentdc-nz/Half-LifeX), the original Xbox port. The engine
is Xash3D 0.99 by Uncle Mike, the OpenGL layer is FakeGLx, the client is XashXT and the server is the Valve SDK. This
fork adds the 64 MB memory work, the game-pad-friendly menus and the testing tools described below.

This branch changes the original port so that the whole single-player campaigns of **Half-Life**, **Half-Life: Blue
Shift** and **Half-Life: Opposing Force** run on a **stock, unmodded 64 MB Xbox**, with no game assets edited or
removed. It also has a pad-friendly menu system, a game selector and a few tools for testing.

The game can be played in 480p and 720p with the HD models. You can try to play in 1080i, but you won't get far and you'll prefer 720p. If you're playing through a map in 480p and see free memory over 5 MB, it's probably fine to play that map in 720p.

The game data is not included. Copy the game folders from your own copies of the games next to the XBE (`valve`,
`bshift`, `gearbox`), as they are installed: the original disc releases and the Steam releases both work. See
[Setting up the games](#setting-up-the-games) below.

## What works

- **Half-Life:** all 95 campaign maps (Black Mesa Inbound to Conclusion) load, save and open the pause menu on a 64 MB
  console, at 480p and at 720p. A scripted visit of every map ran without a crash. With the default Compact textures the
  lowest free memory on any map while loading was about 7 MB (median 12 MB) at 480p and 2.5 MB (median 7.7 MB) at 720p,
  both on `c5a1`.
- **Blue Shift:** all 37 maps (Tram to the outro, and the six Hazard Course maps) load, save and open the pause menu, at
  480p and at 720p. Lowest free memory while loading with Compact textures: 6.2 MB at 480p and 1.7 MB at 720p, both on
  `ba_power1` (median 11.9 MB at 480p, 7.6 MB at 720p). That tour was on the disc release; it has been run through the
  memory tour and played in parts, not start to finish. The Steam release, which runs its own game library, has the three
  entities the disc release's library lacks (see Known issues).
- **Opposing Force:** all 38 campaign maps (Boot camp to the end) load, save and open the pause menu on the Steam
  release with its HD pack, with no crash. All its weapons make their sounds and effects, and the M249 and the sniper rifle
  can be selected. Lowest free memory while playing (latest tour, 480p, with the HD pack): 1.6 MB on `of4a3` (little
  headroom, so expect trouble there in a long fight), then 2.7 MB on `of4a2`, 3.6 MB on `of1a1`, and 3.8-3.9 MB on
  `of3a5`, `of4a4` and `of5a4`; the other maps have 5.5 MB or more. The Opposing Force
  server code is the game's own `opfor.dll`, run by a small loader inside the XBE; see
  [notes/opfor_changes.html](notes/opfor_changes.html).
- **Saving and loading:** quick save, named saves, load, delete. Saves show up in the Xbox dashboard.
- **Menus:** every menu can be used with the pad (see below), and with a USB keyboard and mouse.
- **128 MB consoles** are unaffected, but only the 64 MB settings have been tuned.
- Not tested: loading PC saves; multiplayer (hidden from the menu). Mods are not supported.
- The Steam releases have been started and played in parts; full playthroughs are still under way.

## Setting up the games

Each game is a folder next to `default.xbe`, named as it is in the install: **`valve`** (Half-Life), **`bshift`** (Blue
Shift) and **`gearbox`** (Opposing Force). Nothing needs to be renamed or edited. Steam releases (loose files, no `.pak`)
and disc releases both work. A folder counts as a game when it holds `config.cfg`, `progs.dat`, a `pak0.pak`,
`liblist.gam` or `gameinfo.txt`. You can also try adding mod folders next to the valve folder, some of them do work well.

- With two or more games, the main menu has a **game spinner**: left / right go through the games (with a picture and
  the name), A restarts into the one shown. New game, Hazard course and Load game belong to the game that is running and
  are grayed while another one is shown. The picture is `gamelogo.bmp` (or `.tga`) in the game's folder, any size up to
  768 KB; without one the running game shows its own title picture. Saves are kept separately per game.
- **Which game code runs:** Half-Life (`valve`) runs the library built into the XBE, which has all the memory work. Any
  other game runs **its own retail game DLL** (`<game>\dlls\opfor.dll` or `hl.dll`) through a small loader in the XBE.
  The DLLs of the Sierra disc releases of Blue Shift and Team Fortress are too old for this engine (game interface 138);
  for those the built-in library is used instead, so a few Blue Shift entities are missing (see Known issues). The Steam
  Blue Shift DLL and `opfor.dll` work.
- **Saves are not interchangeable** between the built-in library and a retail DLL (they name the game functions
  differently). After the DLL in use changes for a folder, start a new game; an old save loads with scripted things (doors,
  triggers) dead.
- **Menu pictures:** the Steam folders do not contain the menu pictures (check boxes, arrows, slider and so on). This
  repository ships free replacements (CC0, public domain) in `deploy_assets\UI`: copy that `UI` folder next to
  `default.xbe` (it becomes `D:\UI\gfx\shell\`, which every game falls back to). To use Valve's own pictures instead,
  copy them from the CD version's `valve\gfx\shell` (or `bshift`, `gearbox`) over the files there;
  `deploy_assets\UI\README.txt` explains this. Without these pictures the menu draws with missing textures. For every
  way to change the look (title background, game pictures, colors, fonts) see
  [notes/customize-look.html](notes/customize-look.html).
- **Memory:** a game folder is only read. Settings and saves go to the Xbox's own storage (see Storage below).

## HD models (optional)

**Steam HD packs.** The Steam releases come with `valve_hd`, `bshift_hd` and `gearbox_hd` folders. Copy one next to the
game's folder (`D:\valve_hd`, `D:\gearbox_hd`): it is searched in front of the game's own files, read only, and the log
says `HD pack: ...`. A game other than Half-Life also uses `valve_hd` behind its own files. The folder name must be
exact; rename or delete the folder to switch the pack off. It costs memory (`gearbox_hd` is 11 MB of models, sounds and
sprites): the Opposing Force tour above ran with it.

**The PC "Half-Life HD pack" (pak files).** Copy its pak files into the game's `valve` folder; the engine loads
every `.pak` in the folder and a later one replaces files of the same name in an earlier one. The pack also brings new
weapon icons in the weapon selector (its `640hud` sprites). Both tours below ran at 720p with Compact textures and
every map passed. See `notes/memory_savings.html` for the numbers.

- **Half-Life:** add the pack's `pak1.pak` (7.8 MB) next to `pak0.pak`, which stays as it is. It adds HD Barney, the
  scientists, the soldiers and other monsters, and the weapon models. It costs memory: about 0.55 MB less free on every
  map (median lowest free while loading 7.1 MB, against 7.7 MB). The tightest map (`c4a3`) still keeps about 2 MB.
- **Blue Shift:** replace `pak2.pak` with the pack's (9.9 MB; keep the original as a backup). It replaces the
  scientists, guards, zombies and the weapon models too. Here every map has more free memory than with the original,
  about 0.7 MB on average, because the HD first-person weapon models are smaller.

## Screenshots

![Title menu](notes/img/main-menu.png)
![Pause menu in a game](notes/img/in-game-menu.png)
![Cheats menu](notes/img/cheats-menu.png)
![In game with the debug readout](notes/img/in-game-debug.png)
![Blue Shift, load game](notes/img/blue-shift-load-game.png)

## Controls

Default buttons (Configuration / Controls / "Use defaults" restores them; an existing `config.cfg` keeps its own
bindings until then):

| Button | Action |
|---|---|
| Start | Pause menu (always; it can't be rebound) |
| A | Jump |
| B | **Lock On** (inspired by the PS2 version): tap to lock the view onto the closest enemy in front of you, tap again to let go |
| X | Reload |
| Y | Use |
| Left trigger | Duck (hold) |
| Right trigger | Fire |
| Black | Alternate fire |
| White | (nothing) |
| Left stick click | **Toggle walk**: tap to walk (the left stick is scaled to 30% and the right stick slows down, for fine aiming), tap again to run; a message shows the state |
| Right stick click | Flashlight |
| D-pad up | Weapon slot 5 (hand grenade, satchel, tripmine, snark) |
| D-pad down | Last weapon |
| D-pad left / right | Previous / next weapon |
| Back | Quick save |

A weapon chosen with the D-pad is selected by firing, as on the PC. There is no quick load button; use the Load menu.

In menus: up / down / left / right move the focus, **A** activates, **B** goes back, the triggers page through lists,
**Y** deletes a save in the Save and Load screens. A on an action in Controls waits for the next button; Start cancels.
In an Ok / Cancel prompt, **A** is always Ok and **B** is always Cancel; there is nothing to highlight.

In a game the menu's last item is **Quit to main menu** (after a confirmation). The title menu has no Quit, as no
Xbox game exits to the dashboard from its own menu.

### Keyboard and mouse

A USB keyboard and mouse work with a controller-port-to-USB adapter (not all USB devices will work, I tested with older HP Keyboard and older HP mouse with older USB 2.0 HUB). They are used together with the pad, and the left stick adds to the keys, so you can mix them. Keys that have no binding get these defaults ("Use defaults" restores them, and so does an empty slot in an existing `config.cfg`):

| Key | Action |
|---|---|
| W / S | Forward / back |
| A / D | Strafe left / right |
| Arrow up / down | Forward / back |
| Arrow left / right | Turn |
| Space | Jump |
| Ctrl | Duck (hold) |
| Shift | Walk (hold) |
| E | Use |
| R | Reload |
| F | Flashlight |
| Q | Last weapon |
| 1 to 7 | Weapon slots 1 to 7 |
| F5 / F9 | Quick save / quick load |
| Mouse left / right | Fire / alternate fire |
| Mouse wheel | Previous / next weapon (only on mice that report the wheel) |
| Mouse movement | Look (always free look) |

Rebinding a key in Controls with the keyboard has not been tested. The mouse speed is the **Mouse sensitivity** slider in
Controls, **Adv controls**; **Reverse mouse** there turns the up and down axis. **Look spring** (the view returns to
level when you move forward) works for the pad and the keys too. Mouse look, Look strafe and Mouse filter would do
nothing with the USB mouse, so that screen hides them. In menus the mouse moves a small arrow (it
shows for a few seconds after the mouse moved); a left click selects. Enter is A and Esc is B in the Ok / Cancel
prompts. There is no console, so the `` ` `` key does nothing.

A key that is held while a level loads is let go when the game comes back (the keyboard queue overflows during a long
load); hold it again if you still want it.

To see what the keyboard sends, put an empty file `kb_debug.txt` in the game folder: every key, button press and move
value is then written to the log (`enable_log.txt`).

## Files next to the XBE (all optional)

Create these empty files in the game folder (`D:\` when the game runs). Without them none of it is visible.

| File | Effect |
|---|---|
| `enable_cheats.txt` | Adds a **Cheats** button to the in-game main menu and turns `sv_cheats` on. God mode, No clip, No target, Low gravity, All weapons, Health + armor, and a list of every map (with the map's title) that changes level and keeps your inventory. Jumping into a map skips what the game does on arrival, so some start positions need No clip. Lines you add to the file become a **Commands** button with a list of your own console commands (up to 32): `Label | command` (several commands split by `;`) or just the command; blank lines and lines starting with `//` or `#` are skipped. Example: `Moon gravity | sv_gravity 200`. |
| `enable_log.txt` | The game writes `halflifex.log` in the game folder. Each line starts with the free memory in KB. Memory reports (pools, large allocations, textures) are written when a level loads, when the client becomes active, on a fatal error and with the `memreport` command. The log is flushed about once a second (every line for the first 30 seconds, and at once for crash information), so a crash loses at most the last second. This should only work on OG XBOX hardware when the game is run from the HDD. From a disc image use the Cheats menu's Log to control (below).|
|tests/ (folder) | We have the ability to run some tests. they are kept as .cfg files in the test folder. More infor about testing is under the test folder.|

**Logging to a memory card (or from an ISO):** `enable_log.txt` needs a game folder that can be written. From a disc
image it can't, so with `enable_cheats.txt` present the Cheats menu has a **Log to** control (below Done): None, HDD,
or a memory card in a controller slot (1A, 1B, 2A ... 4B, as port and top/bottom slot). Only devices that exist can be
chosen. The log starts when you leave the Cheats menu (Done, B, or the Memory tour button), and after that the device
is locked and shown in the control. On a card the log is a "Half-LifeX log" save with `halflifex.log` (and the
previous run as `halflifex.old.log`). For xemu, the [XBMUT web tool](https://bad-al.github.io/xbmut_web/) creates
memory card images, lists what is on them and exports the log. On a real console, browse to the memory unit's drive letter in a file manager such as UnleashX and copy the log off. The card needs
3 MB free: if it has less, but would have enough once our own old logs are deleted, they are deleted (a message says so),
otherwise the log isn't started and a message says how much room there is. A card log stops at 2.75 MB with a "Log
stopped: card is full" message and the control shows "(full)" (a whole Memory tour is well under that).

**Memory card logging is not usable on a real console:** a real memory card is very slow to write. Use the hard drive (`enable_log.txt`) on hardware. 
Card logging is for emulators such as xemu, where it works well.
Tested in xemu with cards in two slots, the log rotation, the Memory tour and the deletion of old logs; the 2.75 MB
stop has not been tested.

Where a card shows up (port and slot, as in the Log to control, and the drive letter UnleashX gives it):

| Control | Controller port | Slot | Drive |
|---|---|---|---|
| 1A | 1 | top | `H:` |
| 1B | 1 | bottom | `I:` |
| 2A | 2 | top | `J:` |
| 2B | 2 | bottom | `K:` |
| 3A | 3 | top | `L:` |
| 3B | 3 | bottom | `M:` |
| 4A | 4 | top | `N:` |
| 4B | 4 | bottom | `O:` |

A drive letter only exists while a card is in that slot, and the card only appears in the Log to control (and in a file
manager) when it is inserted; open the Cheats menu again after inserting one. The letters are the ones UnleashX
shows; go by the port and slot if a letter doesn't match. The log is at
`<drive>:\5641484C\<12-character save id>\halflifex.log`.

**Memory tour:** with the log running (either way), the Cheats menu has a **Memory tour** button (or use the `maptour
[startmap] [seconds]` command). It visits every campaign map of the running game (Half-Life `c1a1`..., Opposing Force `of1a1`..., Blue Shift `ba_...`) from the highlighted one, stays 15 seconds in each (in god
mode), saves, opens and closes the pause menu, and writes one line per map to the log:
`TOUR map=c1a1 loadmin=..KB active=..KB playmin=..KB save=ok menu=ok`. `TOUR begin <map>` is written before each load,
so after a crash the last one names the map. `maptour stop` ends it. A whole run takes about half an hour.

The FPS counter and the free-memory readout at the top right of the screen are off by default. Turn them on with "Show
debug info" in Configuration / Video / Video options. (A `config.cfg` saved by an earlier build keeps its old setting.)

## What changed from the original port

- **Memory:** about 30 MB of waste was removed (buffers sized for a PC, menu art, 32-bit textures, save buffers, the old
  level kept in memory during a level change, and more) so that the campaign fits. Details and measurements:
  [notes/memory_savings.html](https://htmlpreview.github.io/?https://github.com/BAD-AL/Half-LifeX/blob/xbox-menus/notes/memory_savings.html), which also lists the ideas not done yet.
- **Texture Quality** can be set in Video options, **Textures**: Auto (default), Best (32-bit), Balanced (16-bit) or Compact
  (DXT compressed, 4-8 bits per pixel). Auto picks Compact on a 64 MB console. It applies to the next level that loads
  (`gl_xbox_16bit`: -1 auto, 0 32-bit, 1 16-bit, 2 DXT). Lightmaps, fonts, menu and HUD art stay uncompressed. Compact
  freed about 5.6 MB per map on average compared with 16-bit, and the difference is hard to see.
- **Title screen background:** `splashlogo.bmp` next to the XBE (one picture for every game), then the game's own
  `gfx/shell/splashlogo`, then its `splash` picture. Use a 640x480 BMP. More in
  [notes/customize-look.html](notes/customize-look.html).
- **Several games from one XBE:** a game spinner on the main menu (see Setting up the games). Opposing Force, mods and
  the Steam Blue Shift run their own retail game DLL, mapped into the XBE by a small loader. Sierra disc DLLs (interface 138) fall back to the built-in library.
- **Opposing Force client events:** the built-in client plays the sound, view animation and effects for the Desert Eagle,
  knife, pipe wrench, M249, sniper rifle, shock roach, spore launcher and displacer, shows night vision, and has 7 weapon
  slots (it had 5, which left the M249 unselectable).
- **Steam data:** loose game folders work. The Xbox kernel only takes backslashes in paths, so loose files in subfolders
  (`maps`, `models`, `sound`, `sprites`, `events`, `gfx`, `media`) are opened with them.
- **XBE icon:** the Half-Life logo as title image and save image, shown by dashboards such as UnleashX.
- **Lock-on in the engine:** it works with every game's DLL, not only the built-in library.
- **Log to** in the Cheats menu: starts the log on the hard drive or a memory card, for discs that can't be written
  (see above).
- **Blue Shift:** its maps load (the engine reads its BSP files, whose lumps are in a different order), the map list and
  the memory tour work without a list (a `maplist.txt` only sets the order), and the built-in game library has a spawn
  table for the entities Blue Shift adds.
- **Storage:** the game folder is only read. Settings (`config.cfg`, `video.cfg`, `opengl.cfg`) go to `T:` and saves go
  to a "Half-LifeX saves" container in `U:`, so the dashboard shows and can delete them. Title ID `0x5641484C`. If `T:`
  or `U:` can't be set up everything stays in the game folder. A `config.cfg` or `save` folder in the game folder is
  ignored.
- **Menus and controller:** reworked for the pad; buttons and titles are drawn as text instead of the original menu pictures, to save about 7 MB of texture memory (so the menus look different from the PC game); Console, Multiplayer, Custom
  Game, Update, Video modes, the sound interpolation / DSP options, "simple sky" and "allow materials" are hidden.
  New game and Hazard Course are not offered over a running game. Any controller button without a binding gets the
  default action above, so a PC `config.cfg` can't leave the pad dead.
- **720p:** Video options, Resolution (480p / 720p), applied the next time the game starts. Needs an HDTV cable and 720p
  enabled in the dashboard, otherwise it starts at 480p. At 720p the anti-aliasing is off. It costs a steady 4.6-4.8 MB
  of memory on Half-Life and 4.4-4.5 MB on Blue Shift; both tours pass every map, with 2.5 MB free at the lowest on
  Half-Life (`c5a1`, loading) and 1.7 MB on Blue Shift (`ba_power1`).
- **1080i** (Resolution, third setting) is there for fun and is not guarded. It needs an HDTV cable and 1080i enabled in the
  dashboard. It costs about 17 MB more memory than 480p (13 MB more than 720p), so it fits a 128 MB console (30-50 MB
  free in xemu with 128 MB) but not a 64 MB one: on real 64 MB hardware it reaches the menu and loads a level with
  1.4 MB free, runs at about 20 fps and runs out of memory on the next level change. It doesn't look better than 720p,
  and 720p runs much better. Use 720p.
- **Controller options** (Controls, **Adv Controller**) sets how the pad plays:
  - **Look speed:** how fast the right stick turns the view (1 to 6).
  - **Walk aim slow down:** how much Walk (a tap on the left stick click) slows the right stick, for fine aiming (10% to
    100%; 40% by default, so the stick runs at 40% of its speed).
  - **Invert look:** pushing the right stick up looks down.
  - **Crosshair:** shows or hides the crosshair.
  - **Autoaim:** the game's bullet aim assist (`sv_aim`) on or off.

  The **Adv controls** button is the mouse and keyboard screen (Mouse sensitivity, Reverse mouse, Look spring, Crosshair and Autoaim; see above).
  Controls has one **Done** button (bindings are saved as you set them, so there is nothing to cancel).
- **Lock On** (B by default, listed in Controls as "Lock on to enemy (tap)"): the view turns smoothly
  onto the closest visible enemy in front of you and follows it until you tap again, it dies, or it stays out of sight
  for 1.5 s. Friends are not targeted. The game's bullet aim assist is unchanged. The PS2 version of Half-Life also had
  a lock-on feature, but this is not the same implementation: it is our own, written for this port.
- **Settings are saved when you leave the screen** (Controls after every change, Controller options, Audio and Video
  options with Done or B), because the console never quits and the engine's save on exit never ran. A **Settings saved**
  box appears in the top right corner for two seconds.
- **Clear settings** (Configuration): after a confirmation (A is Ok, B is Cancel) it deletes `config.cfg`, `video.cfg`
  and `opengl.cfg` from `T:` and returns to the dashboard. The next start uses the defaults. Saved games are not touched.
- **Font Select** (Configuration): shows the title and button font and the small menu text sizes, with the screen
  resolution. The **D-pad** (left and right) steps through nine looks (font size 0, 1 or 2, scale, bold, smoothing); the caption names the
  look, and the one you stop on is kept. It's for judging readability, for example at 720p.
- **Screen shots:** the Controls list has "Take screen shot". It writes a BMP at the current resolution to
  `Screenshots` next to the XBE (`D:` when the game runs, so it needs the game on the hard drive, not an ISO), named
  `<map>_0000.bmp`, `<map>_0001.bmp` and so on. It takes a few seconds, and on a 64 MB console the memory is tight at 720p.
- **Loading screens are silent:** the sound output is stopped while a level loads and restarted afterwards. Before, the
  old audio looped for a few seconds in the middle of a load.
- **Saves that don't fit in memory** are refused with a message instead of stopping the game.
- **Weapon prediction is off** (`cl_lw` is read-only and 0): this client can't play predicted weapon events, so with
  the engine default there was no gun sound or muzzle flash.
- **Logging, cheats and memory tour** as described above.

## Known issues

- Free memory is tightest on `c5a1`, `c4a3` and `c2a5f` (Half-Life) and `ba_power1` and `ba_power2` (Blue Shift): 6-7 MB
  while loading at 480p with Compact textures, and 1.7-3 MB at 720p (`ba_power1` is the lowest, 1.7 MB). With Balanced
  textures several of these went below 1 MB at 480p. Combat may need more than the tour's idle 15 seconds show; use 480p
  if a map runs out. Dying and reloading on `ba_power1` at 720p has not been tested (it ran out of memory there with
  16-bit textures at 480p).
- Blue Shift from the disc release: `env_warpball`, `trigger_playerfreeze` and `monster_rosenberg` are not in the game
  library built into the XBE (the log says `No spawn function for ...`), so the warp effects and the scenes that use
  them are missing. The Steam release runs its own DLL, which has them.
- Opposing Force `of4a3` has about 1.6 MB free while playing at 480p (and 1.0 MB at the lowest point of loading). Combat uses more than the tour's idle 15 seconds
  show; it has not been played through at length.
- A save written under one game DLL (the built-in library or a retail DLL) can't be loaded under the other; start a
  new game. For example the Steam Blue Shift DLL could not restore the quick save of an earlier build: its doors and
  triggers stayed dead.
- Penguin and the Egon effect of Opposing Force (multiplayer only) have no client handler.
- Saves from the older Xbox builds (save format 0.65) can't be loaded (this engine uses 0.71, like PC Steam saves); they
  are ignored and left alone. Loading PC saves has not been tested.
- A save made with under 1 MB free has no thumbnail.
- There is an older 64 MB build out there that runs on stock Xboxes with model textures disabled to fit into memory.


## Test tools (for developers)

Scripts that run the game and the menus by themselves, check what they find and write the results to the log. They are
off unless the folder `D:\tests` exists next to `default.xbe`; without it nothing is registered and the menu has no Tests
item. The scripts to run are in [test/tests](test/tests) (copy that folder with its subfolders to `D:\tests`). They are sorted by
what they need: `any` (menu or game), `menu`, `game`, `prompts` (a person takes part) and `manual` (set up or run by hand).

- **Run them:** the main menu (and the pause menu in a game) has a **Tests** item. It lists the scripts of one folder: the spinner
  picks the folder (it starts on `menu + any` in the menu and `game + any` in a game), **A** runs the script highlighted.
  **Run all** runs the scripts of the folder shown, in turn, and shows a summary; it is greyed out for `manual`, whose scripts
  are run one at a time. A script that needs special conditions is not in `menu` or `game`: it sits in `prompts`, and asks
  you to set things up first (for example `prompts/game_move_open_floor` asks you to stand on open floor, best on `ba_yard5a`). **Watch the test** (on by default) slows the menu scripts so a person can follow them. A running test
  shows its name and step at the top left, and a white "DO:" line when it needs a person to do something.
- **Results:** the log (`enable_log.txt`, or **Log to** in Cheats) gets `TEST <name> step=<n> PASS|FAIL|SKIP|INFO code=<n>`
  lines and `TEST <name> END pass= fail= skip=`. `bun test/analysis/check_test_log_cli.js <halflifex.log>` reads them and
  prints a report ([test/analysis/README.html](test/analysis/README.html)). With the log on, the main menu has a
  **Quit game** button, so a test run can end cleanly and the whole log is written.
- **What there is:** framework checks (`fw_*`), menu scripts (`ui_*`: navigation, audio values, hidden options, the Controls list, the Tests folders, screen
  pictures, pixel colors), game scripts (`game_*`: keyboard, mouse, pad movement, cheats, save and load, pictures,
  default bindings), system scripts (`sys_*`: memory and frame rate, the tight map of Opposing Force, aborting a
  test with keys held, a full shutdown). The `prompts` folder holds the scripts that need a person (`game_usb_keyboard`,
  `game_usb_mouse`, `game_move_open_floor`); `manual` holds the abort and shutdown scripts, `sys_tight_opfor` (Opposing Force
  only) and `game_key_after_restart` (needs a restart). A few scripts that fail on purpose or are diagnostics also stay out of
  Run all (`// runall: skip` in the script's first lines). Run from the console: `testrun game/game_save_load`,
  `testrunall game any`.
- **Stalls:** a running test that makes no progress for 4 s logs `stall? ...` lines (the wait it is in, the command buffer
  depth and the next line), so a stuck script names itself in the log.
- **Skips are not failures:** a script that needs another game, the menu or a game, a USB device or free memory ends with
  `SKIP` and a code (200 another game, 201 wrong mode, 202 no device, 203 not enough memory).
- **Pictures:** `testsnap <name> [w h]` writes `D:\shots\<name>.bmp` (default: the screen size, 3.5 MB of free memory
  needed; a smaller size such as 320 240 needs far less, and the script gets a SKIP when there is no room).
- **Writing a script:** [notes/test_theory/README.html](notes/test_theory/README.html) lists the commands (`testbegin`,
  `testexpect`, `testwaitfor`, `kbm_inject`, `padinject`, `ui_press`, ...) and the getters; the scripts in `test/tests`
  are working examples. The plan and what was built in each phase: [notes/TestPlan.html](notes/TestPlan.html).

The settings files are not written while a test runs (a script that changes a setting puts it back at its end).
## Building

These included libraries need to be compiled first:

- Client: XashXT client, as the Valve version has a closed source library for VGUI.
- Server: the Valve SDK server library v2.3.
- MenuUI: the main menu for Xash3D, replicating the original WON menu.

Then build the Engine. The Xbox XDK (build 5933 with Visual Studio .NET 2003 was used) is required and is not included.
