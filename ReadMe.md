# Half-LifeX - Beta 0.91 (64 MB branch)

Half-Life 1 and Half-Life: Blue Shift on the original Xbox, using Xash3D and FakeGLx (OpenGL on top of Direct3D 8).

This is a fork of [brentdc-nz/Half-LifeX](https://github.com/brentdc-nz/Half-LifeX), the original Xbox port. The engine
is Xash3D 0.99 by Uncle Mike, the OpenGL layer is FakeGLx, the client is XashXT and the server is the Valve SDK. This
fork adds the 64 MB memory work, the game-pad-friendly menus and the testing tools described below.

This branch changes the original port so that the whole single-player campaigns of **Half-Life** and **Half-Life: Blue
Shift** run on a **stock, unmodded 64 MB Xbox**, with no game assets edited or removed. It also has a pad-friendly menu
system and a few tools for testing.

The game can be played in 480p and 720p with the HD models. You can try to play in 1080i, but you won't get far and you'll prefer 720p.

The game data is not included. Copy the `valve` folder from your own copy of Half-Life next to the XBE. For Blue Shift,
see [Setting up Blue Shift](#setting-up-blue-shift) below. Use the original Half-Life data (the campaign in `pak0.pak`). The data of the newer
Steam release does not work with this build.

## What works

- **Half-Life:** all 95 campaign maps (Black Mesa Inbound to Conclusion) load, save and open the pause menu on a 64 MB
  console, at 480p and at 720p. A scripted visit of every map ran without a crash. With the default Compact textures the
  lowest free memory on any map while loading was about 7 MB (median 12 MB) at 480p and 2.5 MB (median 7.7 MB) at 720p,
  both on `c5a1`.
- **Blue Shift:** all 37 maps (Tram to the outro, and the six Hazard Course maps) load, save and open the pause menu, at
  480p and at 720p. Lowest free memory while loading with Compact textures: 6.2 MB at 480p and 1.7 MB at 720p, both on
  `ba_power1` (median 11.9 MB at 480p, 7.6 MB at 720p). It has only been run through the memory tour, not played start to
  finish, and three entities its maps use are missing (see Known issues). For the Cheats menu's map list it needs a `maplist.txt` (see [Setting up Blue Shift](#setting-up-blue-shift)).
- **Saving and loading:** quick save, named saves, load, delete. Saves show up in the Xbox dashboard.
- **Menus:** every menu can be used with the pad (see below). Mouse-only things are hidden.
- **128 MB consoles** are unaffected, but only the 64 MB settings have been tuned.
- Not tested: Opposing Force (not supported), loading PC saves, multiplayer (hidden from the menu).

## Setting up Blue Shift

Blue Shift runs from the same XBE. The game data is not included, so you need your own copy of Blue Shift.

1. Copy the `bshift` folder from your Blue Shift install next to the XBE, **and rename it `valve`**. (The engine always
   reads the folder called `valve`, so to play Blue Shift use a separate game folder with its own XBE. this may change later.)
2. To fill out the levels in the cheats menu, create a text file called **`maplist.txt`** (exactly that name, no
   underscore) **inside that `valve` folder**, next to `pak0.pak`, and copy the list below into it. On the console that is `D:\valve\maplist.txt`.
3. Optional: for a title screen background, put a **`splashlogo.bmp`** next to the XBE (the same folder as `default.xbe`,
   not inside `valve`). Use a 640x480 BMP, 24-bit or 8-bit. If it isn't there, the game uses Blue Shift's own
   splash picture.
4. Start the game. With `enable_cheats.txt` present (see below) the Cheats menu now lists the Blue Shift chapters and maps.

**Do you need `maplist.txt`?** Only for the Cheats menu's map list and the memory tour. The game itself plays without it
(a new game, chapters, saves and level changes do not use it). Without it the Cheats menu builds its list from the `.bsp`
files in `maps/` using Half-Life's chapter names, so Blue Shift's maps are listed in alphabetical order with no chapter names, and the memory tour, which only recognises Half-Life's `c1a1`-style map names without a list, finds no maps to visit.

**What goes in it:** one line per chapter, written `Chapter name | map map map`. The maps are listed in play order, and
the memory tour visits them in this order too. A line starting with `//` is a comment, and a map that is not in the game
is skipped. This is the whole file for Blue Shift:

```
// Half-Life: Blue Shift - maps for the memory tour (in this order) and labels for the Cheats menu.
// One chapter per line: Chapter name | map map map
Tram | ba_tram1 ba_tram2 ba_tram3
Security | ba_security1 ba_security2
Maintenance | ba_maint ba_elevator
Canal | ba_canal1 ba_canal1b ba_canal2 ba_canal3
Yard | ba_yard1 ba_yard2 ba_yard3a ba_yard3b ba_yard3 ba_yard4 ba_yard4a ba_yard5 ba_yard5a
Teleport | ba_teleport1 ba_teleport2
Xen | ba_xen1 ba_xen2 ba_xen3 ba_xen4 ba_xen5 ba_xen6
Power | ba_power1 ba_power2
Finale | ba_outro
Hazard Course | ba_hazard1 ba_hazard2 ba_hazard3 ba_hazard4 ba_hazard5 ba_hazard6
```

The same file format works for any other game folder, for example to reorder or rename Half-Life's chapters.

## HD models (optional)

The PC "Half-Life HD pack" works on the console. Copy its pak files into the game's `valve` folder; the engine loads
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
| A | Use |
| B | Weapon slot 5 (hand grenade, satchel, tripmine, snark) |
| X | Reload |
| Y | Flashlight |
| Left trigger | Jump |
| Right trigger | Fire |
| White | Alternate fire |
| Black | Walk (hold: the left stick is scaled to 30% and the right stick slows down, for fine aiming) |
| D-pad left / right | Previous / next weapon slot |
| D-pad up / down | Previous / next weapon |
| Left stick click | Duck (hold) |
| Right stick click | **Lock On**: tap to lock the view onto the closest enemy in front of you, tap again to let go |
| Back | Quick save |

A weapon chosen with the D-pad is selected by firing, as on the PC. There is no quick load button; use the Load menu.

In menus: up / down / left / right move the focus, **A** activates, **B** goes back, the triggers page through lists,
**Y** deletes a save in the Save and Load screens. A on an action in Controls waits for the next button; Start cancels.
In an Ok / Cancel prompt, **A** is always Ok and **B** is always Cancel; there is nothing to highlight.

In a game the menu's last item is **Quit to main menu** (after a confirmation). The title menu has no Quit, as no
Xbox game exits to the dashboard from its own menu.

## Files next to the XBE (all optional)

Create these empty files in the game folder (`D:\` when the game runs). Without them none of it is visible.

| File | Effect |
|---|---|
| `enable_cheats.txt` | Adds a **Cheats** button to the in-game main menu and turns `sv_cheats` on. God mode, No clip, No target, Low gravity, All weapons, Health + armor, and a list of every map (with the chapter name; for Blue Shift see [Setting up Blue Shift](#setting-up-blue-shift)) that changes level and keeps your inventory. Jumping into a map skips what the game does on arrival, so some start positions need No clip. |
| `enable_log.txt` | The game writes `halflifex.log` in the game folder. Each line starts with the free memory in KB. Memory reports (pools, large allocations, textures) are written when a level loads, when the client becomes active, on a fatal error and with the `memreport` command. The log is flushed on every line, so a crash doesn't lose it. This should only work on OG XBOX hardware when the game is run from the HDD. From a disc image use the Cheats menu's Log to control (below).|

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

**Not usable on a real console yet:** a real memory card is very slow to write, and the log is flushed on every line,
so the game freezes for seconds during level loads (a load stalled the sound for 8.8 s and was given up on). Use
the hard drive (`enable_log.txt`) on hardware. Card logging is for emulators such as xemu, where it works well.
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
[startmap] [seconds]` command). It visits every campaign map from the highlighted one, stays 15 seconds in each (in god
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
- **Title screen background:** `splashlogo.bmp` next to the XBE, then Half-Life's `gfx/shell/splashlogo`, then the
  game's own `splash` picture. Blue Shift has no `splashlogo` of its own and used to show the missing-texture squares.
- **Log to** in the Cheats menu: starts the log on the hard drive or a memory card, for discs that can't be written
  (see above).
- **Blue Shift:** its maps load (the engine reads its BSP files, whose lumps are in a different order), the map list and
  the memory tour can use a `maplist.txt`, and the game library has a spawn table for the entities Blue Shift adds.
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
  - **Walk aim slow down:** how much holding Walk (Black) slows the right stick, for fine aiming (10% to 100%; 40% by
    default, so the stick runs at 40% of its speed).
  - **Invert look:** pushing the right stick up looks down.
  - **Crosshair:** shows or hides the crosshair.
  - **Autoaim:** the game's bullet aim assist (`sv_aim`) on or off.

  The old **Adv controls** button is the mouse and keyboard screen, kept for when those are supported. Controls has
  one **Done** button (bindings are saved as you set them, so there is nothing to cancel).
- **Lock On** (right stick click by default, listed in Controls as "Lock on to enemy (tap)"): the view turns smoothly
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
- Blue Shift: `env_warpball`, `trigger_playerfreeze` and `monster_rosenberg` are not in the game library this build
  links (the log says `No spawn function for ...`), so the warp effects and the scenes that use them are missing.
- Saves from the older Xbox builds (save format 0.65) can't be loaded (this engine uses 0.71, like PC Steam saves); they
  are ignored and left alone. Loading PC saves has not been tested.
- A save made with under 1 MB free has no thumbnail.
- There is an older 64 MB build out there that runs on stock Xboxes with model textures disabled to fit into memory.

## Building

These included libraries need to be compiled first:

- Client: XashXT client, as the Valve version has a closed source library for VGUI.
- Server: the Valve SDK server library v2.3.
- MenuUI: the main menu for Xash3D, replicating the original WON menu.

Then build the Engine. The Xbox XDK (build 5933 with Visual Studio .NET 2003 was used) is required and is not included.

## Developer notes

- [notes/memory_savings.html](https://htmlpreview.github.io/?https://github.com/BAD-AL/Half-LifeX/blob/xbox-menus/notes/memory_savings.html): every memory reduction, how it was measured, and the memory tour results for all 95 campaign maps.
- [notes/menus_and_controller.html](https://htmlpreview.github.io/?https://github.com/BAD-AL/Half-LifeX/blob/xbox-menus/notes/menus_and_controller.html): how the menus were reworked for the pad, and how the cheats menu works.
