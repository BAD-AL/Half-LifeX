# Half-LifeX - Beta 0.91 (64 MB branch)

Half-Life 1 on the original Xbox, using Xash3D and FakeGLx (OpenGL on top of Direct3D 8).

This is a fork of [brentdc-nz/Half-LifeX](https://github.com/brentdc-nz/Half-LifeX), the original Xbox port. The engine
is Xash3D 0.99 by Uncle Mike, the OpenGL layer is FakeGLx, the client is XashXT and the server is the Valve SDK. This
fork adds the 64 MB memory work, the pad-friendly menus and the testing tools described below.

This branch changes the original port so that the whole single-player campaign runs on a **stock, unmodded 64 MB
Xbox**, with no game assets edited or removed. It also has a pad-friendly menu system and a few tools for testing.

The game data is not included. Copy the `valve` folder from your own copy of Half-Life next to the XBE. Use the
original Half-Life data (the campaign in `pak0.pak`). The data of the newer Steam release does not work with this build.

## What works

- **Campaign:** all 95 campaign maps (Black Mesa Inbound to Conclusion) load, save and open the pause menu on a 64 MB
  console. A scripted visit of every map ran without a crash, and with the default Compact textures the lowest free
  memory on any map while loading was about 7 MB (median 12 MB). The Hazard Course works.
- **Saving and loading:** quick save, named saves, load, delete. Saves show up in the Xbox dashboard.
- **Menus:** every menu can be used with the pad (see below). Mouse-only things are hidden.
- **128 MB consoles** are unaffected, but only the 64 MB settings have been tuned.
- **Blue Shift** (your own copy of its files, put in the `valve` folder with a `maplist.txt`) passed the memory tour on
  all 37 maps with Compact textures. It has only been played through the tour, not start to finish.
- Not tested: Opposing Force (not supported), loading PC saves, multiplayer (hidden from the menu).

## Screenshots

![Title menu](notes/img/main-menu.png)
![Pause menu in a game](notes/img/in-game-menu.png)
![Cheats menu](notes/img/cheats-menu.png)
![In game with the debug readout](notes/img/in-game-debug.png)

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
| Black | Walk (hold: the left stick is scaled to 30%) |
| D-pad left / right | Previous / next weapon slot |
| D-pad up / down | Previous / next weapon |
| Left stick click | Centre the view |
| Right stick click | Duck (hold) |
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
| `enable_cheats.txt` | Adds a **Cheats** button to the in-game main menu and turns `sv_cheats` on. God mode, No clip, No target, Low gravity, All weapons, Health + armor, and a list of every map (with the chapter name) that changes level and keeps your inventory. Jumping into a map skips what the game does on arrival, so some start positions need No clip. |
| `enable_log.txt` | The game writes `halflifex.log` in the game folder. Each line starts with the free memory in KB. Memory reports (pools, large allocations, textures) are written when a level loads, when the client becomes active, on a fatal error and with the `memreport` command. The log is flushed on every line, so a crash doesn't lose it. This should only work on OG XBOX hardware when the game is run from the HDD.|

**Memory tour:** with both files present, the Cheats menu has a **Memory tour** button (or use the `maptour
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
- **Textures** can be set in Video options, **Textures**: Auto (default), Best (32-bit), Balanced (16-bit) or Compact
  (DXT compressed, 4-8 bits per pixel). Auto picks Compact on a 64 MB console. It applies to the next level that loads
  (`gl_xbox_16bit`: -1 auto, 0 32-bit, 1 16-bit, 2 DXT). Lightmaps, fonts, menu and HUD art stay uncompressed. Compact
  freed about 5.6 MB per map on average compared with 16-bit, and the difference is hard to see.
- **Storage:** the game folder is only read. Settings (`config.cfg`, `video.cfg`, `opengl.cfg`) go to `T:` and saves go
  to a "Half-LifeX saves" container in `U:`, so the dashboard shows and can delete them. Title ID `0x5641484C`. If `T:`
  or `U:` can't be set up everything stays in the game folder. A `config.cfg` or `save` folder in the game folder is
  ignored.
- **Menus and controller:** reworked for the pad; buttons and titles are drawn as text instead of the original menu pictures, to save about 7 MB of texture memory (so the menus look different from the PC game); Console, Multiplayer, Custom
  Game, Update, Video modes, the sound interpolation / DSP options, "simple sky" and "allow materials" are hidden.
  New game and Hazard Course are not offered over a running game. Any controller button without a binding gets the
  default action above, so a PC `config.cfg` can't leave the pad dead.
- **Saves that don't fit in memory** are refused with a message instead of stopping the game.
- **Weapon prediction is off** (`cl_lw` is read-only and 0): this client can't play predicted weapon events, so with
  the engine default there was no gun sound or muzzle flash.
- **Logging, cheats and memory tour** as described above.

## Known issues

- Free memory is tightest on `c5a1`, `c4a3` and `c2a5f` (about 7 MB while loading with Compact textures; with Balanced
  textures they went below 1 MB). Combat may need more than the tour's idle 15 seconds show.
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
