# Half-LifeX - Beta 0.90 (64 MB branch)

This is a port of Half-Life 1 to the original Xbox using Xash3D and FakeGLx.

The following included libraries need to be compiled first before building Half-LifeX.

- Client: Using XashXT client as the Valve version has a closed source library for VGUI.
- Server: Using the Valve SDK server library v2.3.
- MenuUI: The main menu for Xash3D to replicate the original WON menu.

## 64 MB branch (`xbox-64mb`)

Goal: run Half-Life on a **stock, unmodded 64 MB Xbox** without editing any game assets (the 128 MB limitation noted
in the original README). This branch is the work towards that.

**Status:** the Hazard Course and the first campaign levels (through `c1a1c`) play on a 64 MB Xbox, including level
changes, saving and loading. The rest of the campaign has not been played through yet, and free memory is still thin
(about 1-3 MB while playing), so later levels may still run out. Treat it as work in progress.

### Where the memory came from

The Xbox has 64 MB of RAM shared by everything: the XBE's static data (`.bss`) is committed at launch, Direct3D takes
about 5.6 MB for the device, and the rest is what the engine and the textures have to share. Nothing here removes
content; it is all waste that Xash3D left in because a PC has memory to spare, or work that no longer happens at the
same moment as something else.

| Saving | Where | Roughly |
|---|---|---|
| Lightmap buffers sized for the largest lightmap block (1024) instead of the one Xbox uses (128) | `gl_rsurf.c` | ~16 MB of `.bss` |
| Static entity array (3096 entries, ~3 KB each) cut to 128. Half-Life's game code never creates static entities, only mods do | `common.h` | ~8 MB of `.bss` (with the lightmaps, ~24 MB) |
| Client packet history sized for multiplayer (64 updates) at startup, because `maxclients` is 0 then. Single-player size is used until a server says otherwise | `cl_game.c` | ~4 MB while a map loads |
| Menu art: 69 button bitmaps, title banners and splash screens loaded for the whole session. Buttons and titles are now drawn as text with a font that is already loaded; the splash is not loaded over a running game | `MenuUI` | ~7 MB of textures |
| All textures except lightmaps uploaded as 16-bit (R5G6B5 / A4R4G4B4) on consoles with 64 MB or less. `gl_xbox_16bit` -1 auto (default), 0 off, 1 on | `FakeGLx`, `gl_image.c` | half of every texture |
| Console scrollback: 1 MB / 16384 lines to 64 KB / 1024 lines. The console cannot be opened on Xbox | `console.c` | ~1.2 MB |
| Save work buffer: 4 MB to 512 KB (the largest level state in the campaign is ~160 KB, measured over 74 saves) | `sv_save.c` | ~3.5 MB per save |
| Level change: the old level's lightmaps (~3.4 MB) and sky (~1 MB) are freed with its world instead of after the next level has loaded | `gl_rsurf.c` | ~4.4 MB at the peak of a level change |
| Saving: 32 KB file copy buffer instead of 1 MB, 64 KB globals buffer instead of 512 KB, save thumbnail read back already scaled to 320x200 instead of a full 640x480 capture | `filesystem.c`, `sv_save.c`, `FakeGLx` | a save's peak need is ~100 KB instead of ~4 MB |

### How it was found

An optional log shows where memory goes. Create an empty `enable_log.txt` next to the XBE and the game writes
`halflifex.log` (flushed on every line, so a crash does not lose it). Every line starts with the free physical memory
in KB, and a memory report lists the engine's pools, every allocation of 256 KB or more with where it was made, and
texture memory by kind with the largest textures. Memory reports are written after startup, when a level finishes
loading, when the client becomes active, on a fatal error, and with the `memreport` command. Nothing is written
without that file. Each save also logs how much of its buffer it used.

The crashes that were fixed along the way were all the same kind of problem: an allocation that fails when free memory
is low or fragmented (a save, a level change, the pause menu, the save thumbnail), with the failure not handled.
Saves that can't be allocated are now refused with a message instead of stopping the game.

### Other changes in this branch

- **Storage:** the game folder is only read. Settings (`config.cfg`, `video.cfg`, `opengl.cfg`) go to `T:` and saves go
  to a "Half-LifeX saves" save game container in `U:`, so the dashboard shows them and can delete them. The XBE has a
  title ID of `0x5641484C`. If `T:` or `U:` can't be set up, everything stays in the game folder as before.
  A `config.cfg` or `save` folder inside the game folder is ignored.
- **Weapon prediction is off** (`cl_lw` is read-only and 0). This client can't play predicted weapon events, so with the
  engine default there was no gun sound or muzzle flash.
- **Controller defaults:** any controller button without a binding gets the standard action, so a PC `config.cfg` can't
  leave the controller dead.
- **Load menu:** A loads the highlighted save, the list shows when it has focus.
- **FPS counter** (`cl_showfps`) also shows the render resolution.

### Known Issues:
- Only the Hazard Course and the early campaign levels have been tested on 64 MB. Free memory is about 1-3 MB there, so
  larger levels may still run out.
- Saves from the older Xbox builds (save format 0.65) can't be loaded by this engine (0.71, the same as PC Steam
  saves), so they are ignored and left alone in the game folder. Loading PC saves has not been tested.
- A save made with under 1 MB free has no thumbnail.
- The 128 MB builds are unaffected, but only the 64 MB settings have been tuned.
- There is an older 64MB build out there that runs on stock Xboxes with model textures disabled to allow it to fit into memory.

### Ideas not done yet
- Shorter entity history (`HISTORY_MAX` 64 to 16): about 2 MB.
- Smaller temporary entity array (~1.5 MB) and texture table (4096 slots with 256 character names, ~0.6-1 MB).
- Palettized (8-bit) textures.

### Compiled build available here (original release):
https://www.emuxtras.net/forum/viewtopic.php?f=188&t=5278
