# RC Cars source reconstruction

Goal: C source that compiles back into a working `RCCARS.exe`, reconstructed function by function and
verified against the original binary.

## Layout

| Path | Content |
|---|---|
| `include\` | shared headers: `rc_base.h` (`ORIG()` access to not-yet-reconstructed globals, matrix types), struct layouts (`r3d_camera.h`, ...) |
| `src\<module>\*.c` | reconstructed functions; each one names its original address in a comment `@ 0x40c7f0` |
| `src\plat\`, `compat\linux\` | (new code) the platform layer's Win32 / SDL3 implementations; the Win32 base types for the Linux compiler |
| `harness\peload.c` | maps the original `RCCARS.exe` at its fixed base 0x400000 into a test process (sections + imports, entry point not run) |
| `harness\difftest.c` | calls every reconstructed function and the original side by side with random inputs, compares the results bit for bit |
| `harness\gmptest.c` | behaviour test of the gmp message system: the same random scenarios on the original and the rebuild, every handler call and the whole state compared after every step (`difftest.exe <exe> <iters> gmp` runs only this) |
| `tools\inventory.py` | function inventory (`inventory.csv`: address, size, region, name, source file) and progress per region |
| `build.bat` | builds `out\difftest.exe` with Visual Studio's x86 compiler |

## Build and test

```
build.bat
out\difftest.exe D:\Games\RcCars\RCCARS.exe 20000
python -I tools\inventory.py
```

The test program restarts itself suspended and reserves 0x400000-0x1665000 in the child before it runs (the
heap or stack of a normal start can sit there), then maps the original image and runs the comparisons.
The original CRT is never started; the test hands it the process heap in "system heap" mode (`_crtheap`
0x165eec8, `__active_heap` 0x165eecc = 1) so original functions that allocate memory can be called.
Exit code 0 = every function matched.

## The rebuilt game: out\RcCarsRe.exe

```
build_game.bat
cd D:\Games\RcCars
D:\Games\RcCars\_re\rebuild\out\RcCarsRe.exe
```

A 64-bit exe (see `ROADMAP.md`). It takes the game data (Config.gm, RCCars.crs, Scripts\, Tracks\, Language\)
from its own folder or, as here, from the current directory, and writes `game_dbg.log` next to itself. Both
installs work: the old DVD one with loose folders, and the Steam one, whose Scripts, Settings, Sound and textures
are in the encrypted `RCCars.pack` (read by `src\tio\tiopack.c` like the original's tio packs; for the Steam
data the intro script is `intro.ini` instead of `intro1.ini`, and a missing language falls back to English).
CRSGame20.dll is not loaded (a 64-bit exe cannot): the parts the game uses are rebuilt in `src\crsdll`.
What it does so far, in the original's order:

- `WinMain` / `gmMain` (0x48b5b0 / 0x48b600): log, single-instance check (`CRS_GAMES_MAINHWND`),
  `crsInitApp(0, 0, 0x108)`, game events 0-2 (icon 0x65, application name, RCCars.crs), config.gm;
- the main window (0x48ba40: same class, style 0x2cb0000, 640x480 scaled by the monitor DPI, icon from the
  original's resources via `tools\extract_icon.py`) and the main loop with the frame timer thread
  (0x48bc10 / 0x48c4d0). Modern default: on the first start (no `Display` key in `RcCarsRe.ini`) the exe takes
  the primary monitor's resolution, writes `Display=borderless`, `Width`, `Height` into `RcCarsRe.ini` next to
  itself, and from then on the window is a borderless popup covering the monitor (`Display=window` gives the
  original window back);
- the gmp message system (`src\gmp\gmp.c`, 0x43e2c0 - 0x4412e0, all of it) set up by game event 3, the frame tick
  (0x48bdc0: elapsed time, `gmpCallFrame`, the GMP_TIMER_CLASS / GMP_TIMER / 0x80 / 0x8a broadcasts, the smoothed
  frame time) and the system addresses `&DLL` (0x4896a0, with the DLL's `&CMD` address) and `&STA` (0x489a90);
- the startup sequencer (0x48a2a0) driven by `&STA`: steps 0..110 with the original numbers and names, one per
  frame; reconstructed are SHOW_SPLASH (the "Please wait..." dialog `CRSShowStartup` with the language table
  titles), RENDER, RHW, HWDRIVER, SYS_ADDR_RENDER, SHOW_WND, AFTER_SHOW (intro), HARDWARE, HW_WAIT, TEX_PRELOAD,
  REND_SYS (without the system font and the interface addresses), REND_USER (the game fonts), USER1, TEX_ALL,
  INIT_APP, SLIDER_CHANGE and LAST, after which `&STA` destroys itself; a failing step reports the failure and
  quits; at exit the shutdown (0x489bd0) unwinds the rebuilt steps in reverse;
- the language table (`crsLoadTable` / `crsGetString`, 0x401410 / 0x401510);
- the intro (game event 0xf, `src\game\intro.c`, 0x4a1da0 - 0x4a3120): `Scripts\intro1.ini`, `Tracks\Intro.dat`
  (MPEG-1) played by DirectShow in the window resized to 800x600 (full screen when `VIDEO_RunInWindow` is 0),
  volume from `SoundBkVolume`, Esc skips. In borderless mode the window keeps its size and the video is shown
  with its aspect ratio, centred. Started with `-novid` (modern, not in the original) the videos are skipped and
  the main menu comes straight after the loading screen;
- RcCarsRe.ini (regrouped 2026-12-29): `[General]`, `[Display]`, `[Graphics]`, `[Lighting]`, `[Surfaces]`, `[Cars]`, `[Nature]`, `[Weather]`,
  `[Controls]`, `[Sound]`, `[Network]`, `[Discord]`, `[Mods]`, `[Gameplay]`, `[Fixes]` (corrections of the original, 0 = original),
  `[Restored]` (cut content of the original brought back, 0 = as shipped), and `[VR]` / `[Vulkan]` in the exe that has them. Every
  key has the values it takes behind its value, on the same line. One table (`src\modern\inilayout.c`) holds each key's section,
  default and text. An older ini is brought into this layout at the first start: the values stay as they are, unknown keys are
  kept, removed ones (`[D3D12]`, `[RayTracing]`) are left out, and the file before that stays as `RcCarsRe.ini.old`;
- `[Restored]` (2026-11-17; `_re\research\CUT_CONTENT.md`): **TunnelReverb=1** (default; B2): the original's car sound
  code asks for the I3DL2 reverb preset 0xe ("stone corridor", table 0x5690e0) while a player's car is inside a
  `car_tunnel` volume (0x509cc0 / 0x50ae60 / 0x50a380 -> 0x494190 -> 0x4941d0 -> 0x493db0), but only for channels
  with SNCH flag 0x10, which no shipped SNCH has. All of it is rebuilt (`src\game\carsnd.c`, `src\sound\snd.c`); the
  switch makes the player cars' channels as if they had the flag on a level with such volumes (only beach_3, the
  underground passage `car_tunnel_1`) and fades the reverb's level in / out over 0.5 s. Windows: DirectSound FX on
  DSBCAPS_CTRLFX buffers as the original; where the I3DL2 DMO is not registered (SetFX 0x80040154, as on the
  development PC's Windows 11) the rebuild's own reverb (`src\sound\sndmix.c`, also linked into the Win32 exe) feeds a
  48 kHz return buffer from the FX channels' PCM. SDL3 / Linux: the same reverb in the software mixer. Test aids:
  `RCCARSRE_SNDWAV=<file.wav>` (SDL build: the mixer's output to a WAV), `RCCARSRE_SNDDIAG` (the Win32 return's peak);
  `tools\build_sndmixtest.bat` renders `out\linux\sndmix_flyby_reverb.wav`. **VisualOptions=1** (default; B5): an
  eighth Options tab "Visual options" (0x27a6) with one No / Yes row per `Video/VIDEO_*` switch from the original's
  unused strings (`src\game\menuoptvis.c` lists the mapping); a changed row sets `Video/VIDEO_CustomFx` (rebuild only,
  in `Saves\RCCars.crs`) so the quality switches 0x4acec0 leave those switches alone until Render / SFX quality is
  changed again. Detailer (A10) has no visible effect yet. Test aids: `RCCARSRE_MENU=647 RCCARSRE_PAGE=6ae` opens the
  page, `RCCARSRE_VISTEST=<row id>=<0|1>` sets a row;
- the sun and lens flare ('SUN$', 0x478bf0 - 0x479e80, `src\game\sunflare.c`, `sunmath.c`; rebuilt 2026-11-17,
  CUT_CONTENT A7): original behaviour behind Video/VIDEO_Sun (on in the shipped game): the level's MARK `SUN_AF` as a
  `sun_disc` quad at its depth, a line test every TimeShootRay s fades the five flare elements in / out, the 22
  sliders of `Settings\LENS_FLARE.ini`; drawn through the renderer's sorted queue (screen-space material kind
  0x20000000 of 0x45b300, now rebuilt in `rend.c`), so Direct3D 11, Vulkan and VR get it. Test aid
  `RCCARSRE_SUNLOG=1` (the flare's state, alpha, places and the line test's time once a second);
- more of the original rebuilt 2026-11-17 (CUT_CONTENT A3 / A4 / A9 / A14, original behaviour behind the original's
  switches, no new key): the ambient water splashes at the levels' `water_splash_<n>` marks (`src\game\wspl.c`, beach_1,
  beach_3, country_3; Video / VIDEO_Stream); the pause menu's texture quality now reloads the textures (`gmrender.c`,
  0x48f640 state 6); the turning radars (beach_4, urban_2), the rising and sinking submarine (beach_4), the hatch smoke
  above the KOOLER objects and the trees' no-collision flag (`src\game\envfx.c`; VIDEO_AnimObj, VIDEO_HatchSmokeEff);
  the walkers pick a car up and throw it (1 time in 5 of their reactions, `people.c`). Test aids: the dev console's
  `pause` (the pause menu without input, then `pick c82 <0|1|2>` / `click c8d`), `RCCARSRE_PEOPLEGRAB=1` (a walker
  always chooses the grab when it may);
- the renderer, on **Direct3D 11** or **Vulkan** (`[Display] Renderer=d3d11|vulkan`, default d3d11; the 0.4.0 release exe is Direct3D 11 only, without Vulkan; the Vulkan-only keys in `[Vulkan]`: Device, PresentMode, Validation; a Direct3D 12 backend with ray tracing existed 2026-11-17 .. 18 and was removed - `research\reimpl\raytracing_plan.md`; the command line's `-mute`: no sound at all, for test runs beside other work; tone mapping and bloom over the 3D picture, before the HUD: `ToneMap` (aces | filmic | reinhard | off), `Exposure`, `Saturation`, `Contrast`, `Bloom`, `BloomStrength`, `BloomThreshold` (2026-11-18, research
eimpl\postfx.md); 2026-11-16:
  `src\render\d3d8emu.c` is the backend-neutral front end, `d8d3d11.c` the Direct3D 11 backend, `vkrender.c` +
  `vkmem.c` + `vkwin32.c` the Vulkan 1.3 one with GLSL shaders in `src\render\shaders` compiled into `vkshaders.h`
  by `tools\build_shaders.bat`; see `_re\research\reimpl\vulkan.md`; 2026-11-17: `d8d3d12.c` + `d8d3d12x.c` the Direct3D 12
  one, the same HLSL as Direct3D 11 compiled for shader model 5.1, falling back to Direct3D 11 when it cannot start and
  with Vr=1; see `_re\research\reimpl\d3d12.md`): the emulation of the Direct3D 8 device calls of the original
  driver (render / texture-stage states with their Direct3D 8 numbers, a fixed-function pixel shader for the
  texture stages and alpha test, pre-transformed vertices with Direct3D 8 pixel centres, triangle fans and line
  lists, textures, clear, present; the 3D path: vertex and index buffers of the original's 16 FVFs with a vertex
  shader per FVF, the world / view / projection transforms, viewports, the fixed-function lights and material, z
  bias); on top of it the original driver logic (`drv.c`: material states, blend modes, texture stages, filters,
  default states, polygons, lines; `drv3d.c`: the camera pass, the objects' vertex buffers and their draw), the
  renderer front end (`rend.c`, with the 3D pass: camera begin / end, instances, object trees, culling, the
  blended objects' queue), the
  texture manager (`tex.c`, CSI pictures from the texture folders or the pack), the rhw layer (`rhw.c`: one
  driver, one mode = the game resolution, the original's command numbers) and the 2D sprites and rectangles;
- modern texture depth (2026-11-17, not in the original; `[Surfaces]`, **all off by default**, both renderers;
  `src\modern\texdepth.c`, `_re\research\reimpl\texture_depth.md`): `NormalMaps=0|1` + `NormalStrength=1` (0 .. 4) +
  `TyreNormalStrength=2` (0 .. 4: the cars' tyres and wheels) - a normal / height / gloss companion made at upload
  from every 3D model texture's luminance (Sobel, the same mip chain; tiny, sky, see-through, flat textures, light maps
  and the 2D path left out), lit per pixel through a frame from screen-space derivatives (no tangents in the original
  vertices; rotating wheels need nothing extra) as a factor about 1 under the level's sun / the car light;
  `DetailTexture=0|1` + `DetailStrength=0.25` - a procedural grain on the level's surfaces near the camera;
  `Specular=0|1` + `SpecularStrength=1` - a highlight from a gloss guessed per texel (water / metal / wet sand shine,
  grass / sand matte); `Parallax=0|1` + `ParallaxScale=0.02` (metres) - parallax occlusion (5 .. 12 steps) on the
  ground textures (surface bits / names, up-facing pixels) within 15 m. Overrides: `<name>_n` (normal map, DirectX
  green) / `<name>_h` (height) through the texture folders or a mod (.png / .dds / .csi) replace the derived maps.
  Test aids `RCCARSRE_TDDEBUG=1|2|3` (normal / relief factor / gloss as colour), `RCCARSRE_TDTOGGLE=<s>` (effects off
  and on every s seconds, the mean frame times logged);
- SSAO (`[Graphics] SSAO=0|1`, `SsaoRadius=0.25`, `SsaoStrength=0.8`; not in the original; both renderers): soft
  contact darkening under and beside cars, people and props, the level's own creases faintly (its light maps hold
  them). Until 2026-11-17 it had no visible effect: the linear depth's sign was wrong (`max(d - _33, 1e-7)`, d - _33 is
  always negative with the game's projection), so every pixel got ao = 0; fixed in d8d3d11.c and shaders\ao.frag
  (vkshaders.h regenerated). Test aid `RCCARSRE_AODEBUG=1`: the AO term itself is written over the opaque scene as
  grey (white = none, black = full; the blended objects, water, particles and HUD are still drawn over it);
- the engine's renderer start (`src\core\gmrender.c`): driver choice, `_GM_INIT_HARDWARE`, the `GRND` address
  with its loading machine (texture folders from the language folder and the config.gm path table, hardware
  start, VIDEO options, window placement, preload) and the render part of the frame tick (swap, begin scene,
  clear, GMP_RENDER, end scene);
- bitmap fonts (`src\render\font.c`: glyph grids, ink widths, layout with alignment / "..." / colours, drawing)
  and the game's Smash20 / Smash26 fonts from the language folder (`src\game\gamefont.c`);
- the loading screen (game event 0x13): Desktop and the logos, stretched over the whole screen like the original
  at widescreen modes, and "Loading..." in Smash26;
- the scene database (`src\mod\modb.c`, interim reader of the `.sb` object tree: classes, headers, names,
  user keys, embedded GLTX pictures) for `_GM_INIT_DATABASE` / `_GM_INIT_DBTEX` (`src\core\gmdb.c`: every
  GLTX a texture, so the system font `albet16` and the cockpit digits `cock_num` load), and the `G_IF` address
  (`src\game\gmr.c`) with the interface textures of `RCCarsDB\Interface.sb` / `RaceTextures.sb`, loaded
  before the menus by game event 0x12;
- the spline table of `_GM_INIT_SPLINES` (`src\anim\splfile.c`: `.spl` text and `.bspl` files of `Splines`)
  and the Bezier spline evaluation (`src\anim\spline.c`);
- the **main menu**: the menus' dialog procedure (`src\game\gmrdlg.c`: the `Podl_*` background, sliding the
  widgets in, header and button helpers), the button and header widgets (`src\game\gmrbtn.c`: pedestals,
  the `ButtonsTextures` atlas, focus / press animations along the `Button*Spline` curves, texts in the Smash
  fonts) and the main menu screen (`src\game\menumain.c`: "Main menu" header, `logoRC_Main`, the eight menu
  buttons, Race and Exit), pushed by game event 0x12;
- input in the menus: the `GINP` address with the menu actions of the original's action map (`src\core\gminput.c`:
  the original's key codes from its DIK table; arrows / Tab / Shift+Tab move the focus, Enter presses, Esc /
  Backspace the back button, Alt+Enter to `GRND`) and the mouse address `GMSI` (`src\game\gmsi.c`: the Windows
  cursor like the original in a window, enter / leave / click messages to the widget under it). Interim: the
  keyboard is read from the window's key messages (scan codes) instead of DirectInput;
- Exit: the menus' message box (`src\game\gmrmsg.c`: the dimmed screen, the `messagebox` frame, a static text
  widget and the message box buttons) asks "Quit from game?", and Yes quits through the unload address `GUNL`
  (`src\core\gmunload.c`);
- the Options screen (`src\game\menuopt.c`): the header, the seven tab radio buttons and the switching
  between them, back to the main menu, and all seven pages: Video options / Advanced video
  (`src\game\menuoptvideo.c`, with the quality switches 0x4acec0), Cockpit options (`menuoptcock.c`), Sound FX
  (`menuoptsound.c`), Input devices (`menuoptinput.c`), Customize controls (`menuoptctrl.c`), Chat messages
  (`menuoptchat.c`); their settings reach `Saves\RCCars.crs` at the exit;
- modern, not in the original: mods (`src\modern\modfs.c`, `docs\MODDING.md`; `[Mods] Mods`) and the main menu's
  **Mods** screen in the "Demo play" slot (`src\game\menumods.c`, `[Mods] ModsMenu=1`): the mods found, on / off,
  the load order (the top wins), file / replaced / undecodable counts, Refresh (the mods folders listed again),
  Apply into `RcCarsRe.ini` and loaded at once (`src\modern\modreload.c`: textures, sounds, music, settings, texts,
  fonts, faces, scripts; `*.gm`, the scene databases and `Splines\` need a restart); a mod file that fails falls back
  to the game's own; test aid `RCCARSRE_MODSTEST` (menumods.c);
- modern UiScale (`RcCarsRe.ini [Display] UiScale`, `auto` by default since 2026-11-15 (2 before), a number 0.5 .. 8
  = a fixed factor, 1 = the original): the fonts' scale factor (the original's own, always 1.0 there), the message
  box's and panels' pixel sizes, the widgets' arrows / marks / insets, the light beams' sizes and the HUD's pixel
  parts (HudScale on top); `auto` = min(width / 1280, height / 720) of the render size (1 at 1280 x 720, 1.5 at
  1920 x 1080, 2 at 2560 x 1440), recomputed by `modernUiScaleUpdate` when the render size is set (rhw.c r2dInit,
  gmrender.c), the fonts follow it at once (FONT.scale 0, font.c `fscale`);
- the main menu complete (`src\game\menumain.c`): the light beams over the background (`src\game\gmrdlg.c`),
  the current player's card (`src\game\gmrplayer.c`: face, name, rank, car, play time, score and money; the
  profiles are read and written by `src\game\players.c` / `plrfile.c` only in the rebuild's own `Saves\` folder, see
  "Saves"; the player screen is `src\game\menuplayer.c`, Credits `src\game\menucredits.c`, the Ghost race screen
  `menuGhostProc` in `src\game\menuquick.c`, the Championship screen with Training `src\game\menuchamp.c` and
  its pre-race screen `src\game\menuchrace.c`, the champion's screen and the in-race "Congratulations" dialog
  `src\game\menuchampwin.c`, the level scripts with their camera moves `src\game\glex.c`, and the profile's records after a race / lap `src\game\champmath.c`, saved), the tracks'
  shots with the
  sliding thumbnail strips (`&SHS`, `src\game\gmrshot.c`) and the track's name and description, now and then
  the turning 3D car with its name and description (`&APV`, `src\game\gmrapv.c`, drawn through the engine's
  3D path; its upgrades and paint by `src\game\carsetup.c`); places from
  `Settings\dlgMAIN.ini` / `dlgPLRSCOMM.ini` (`src\core\settings.c`), texts and number formats in
  `src\game\gameinfo.c`. Interim: when `RCCars.crs` names no player (the Steam release) the first profile plays
  until the player screen is rebuilt;
- the race start: the Quick race screen (`src\game\menuquick.c`: header, Race, the four tabs) with its Race summary
  page (`src\game\menuracesum.c`: the track's shot with its choice arrows, name, description and "Closed", the
  number of laps, the opponents' skill, the car's choice with its upgrades and the turning car; places from
  `Settings\dlgRACESUM.ini`, the choices to the game system when the page closes) on the enum widget `&ENM`
  (`src\game\gmrenum.c`: animated scroll, arrows, fade and slide in / out, arrow sounds),
  the `RACE` address with the championship and AI layout tables and the start checks (`src\game\race.c`), the
  level loading `GLOA` (`src\core\gmload.c`: 53 steps, the level's database, models, prototypes and textures) with
  the game's hooks (`src\game\mapevent.c`, gmMapEvent 0x4dfc10: the loading screen with the track's map, four shots,
  its name and the progress bar `&PGS` of `src\game\gmrpgs.c`; the level's static environment converted into the
  scene, `src\r3d\scene.c` mod2ConvertEnv), the race screen (`src\game\racescr.c`: the scene `&SCN` of
  `src\core\gmscene.c` draws the views, so the track is shown; the water of `src\game\water.c` ('WTRL': the sea's
  meshes out of the static pass, moved by the original's two sine waves with moving texture coordinates and the
  colours by height and coast (WLOD_<level>_<object> settings); interim: waves every frame instead of key frames,
  only the coarsest level of detail (no refinement near the camera, so no coast alpha yet), the foam faces not
  sorted); interim: one camera behind the player's start, no cars yet, Esc back to
  the menus) and the unloading `GUNL` (`src\core\gmunload.c`) back to the main menu with the Quick race screen;
- the music (`src\sound\music.c`, 'GSMP'): `autoexec.gm` runs through the command handlers (`gmRunScript`, the
  tokenizer `src\tio\tiocmd.c`), its `TrackMP map` lines fill the track list, and DirectShow plays the menus' MP3s
  by `Sound/Snd_Style`, one after the other, `SoundBkVolume` / `Use_BkSound` from the game's sound address 'GSND'
  (`src\sound\sound.c`); the race's map track comes with the level scripts (`SNDTrack`);
- the interface sounds (`src\sound\snd.c`, interim DirectSound 8 layer): the `Dialog sounds` / `Control sounds`
  channels of Interface.sb and gmrPlaySound (0x4ddcf0): button focus and press, the race button's hover and press,
  the message box, the screen changes. The sound files are found as `<name>.wav` (Steam pack) or `<name>.au`
  (DVD; both RIFF WAVE).

Modern options (`RcCarsRe.ini`, see `src\modern\modern.c`): `TexQual` (0: the best texture folders
first, -1 the game's setting), `TexThreads` (auto: the mods' textures decoded on every logical processor at a map's load, `src\modern\texpar.c`; 1 the original serial loading), `ShowFps` (frame rate at the top right), `ShowVersion` (RcCarsRe's version faint at
the menus' bottom left, `include\version.h`), `AntiAlias` (off, fxaa, msaa2, msaa4: a
multisampled scene target resolved into the back buffer, or an FXAA pass, in `src\render\d3d8emu.c`), `FpsLimit`
(original: the original's Sleep timer, about 64 fps; off: no cap; a number: that many fps from a high-resolution
timer; with anything but original the frame time is measured by QueryPerformanceCounter and kept as a float), `VSync`
(on, off, game), `HdFont` / `HdFontBold` (installed TrueType families for the regular Smash20 and bold Smash26 faces; HdFontBold
empty inherits HdFont; each face may be switched off independently; Windows uses normal/bold GDI weights and Linux
asks fontconfig for regular/bold variants; the default family is Impact), the menus' letters redrawn into pages
2 x UiScale times larger (UiScale=auto: the factor when the font is made), each letter fitted to the original's box with its shadow, so
the layout stays the original's; `src\modern\hdfont.c`), `Shadows` (original: the original's blob under the
players' cars; off; realtime: a shadow map of the dynamic objects, `src\modern\rtshadow.c`, with `ShadowMapSize`,
`ShadowRange`, `ShadowAzimuth`, `ShadowElevation`, `ShadowDir`, `ShadowAmbient`, `ShadowBias`), `CreatureShadows`
(1: with Shadows=original the walkers, guards, dogs, seagulls, crabs and spiders - the PS2 bugs and animals too - get
a round soft blob under them, the game's own spot texture `shex_wht`, `src\modern\npcshadow.c`; 0: none, the
original), `SolidAnimals` (1, default: a Spider-class model at least 0.4 m long - the extension mod's PS2 pigs and
hens - is a solid body of spheres the cars stop against, never squashed, `src\game\spider.c`; 0: every spider is the
original's small squashable sphere; the bugs and frogs stay squashable either way), `CrocoCatch` (1, default: a
Dog-class crocodile - a prototype named Croco*, the extension mod's PS2 crocodiles - catches a local player's car
that comes within 0.7 m of its jaws, holds it 2.5 s and throws it aside, then rests 6 s, `src\game\dog.c`; 0: the PC
dog's chase and bark only), `KnightAI` (1, default: a Dog-class knight - a prototype named Knight* whose level
instance has the script section "Knight", the extension mod's PS2 RUINS knights - runs the PS2 knight's own logic:
it waits at its home until the race's 60 s or a hit, walks round inside its 20 m sphere avoiding walls, and kicks a
car within 0.8 m with its mace, "%s: was smacked", `src\game\dog.c`; 0: the PC dog's chase and bark), `EngineFollowsThrottle` (1, default: with an analogue throttle pressed under 0.9 the
engine's acceleration recording is kept to the car's speed and the wheel-spin howl stays off, `src\game\carsnd.c`;
0: the original's full-throttle sound for any pressed throttle), `LmTintVertex` (1, default: on a converted
level's face, which has no light map, the props' and creatures' tint reads the face's baked vertex colours,
`src\game\lmtint.c`; 0: full light there as in the original), `LmTint` (0 leaves
out the original's light map tint of the dynamic objects, for comparisons), `GhostFix` (the Usual ghost race starts
with an empty ghost, the Multicar records' track folder is made) and `GhostAlpha` (0 .. 1, 0.4: the ghost cars
see-through, silent, without shadow, effects and collisions; 1 = the original's solid ghosts; `src\game\ghost.c`,
`racersDrawGhosts`). `src\core\gmwin.c` logs the frames and the game time against the wall clock when the loop ends.

Debug aids (not in the original): with the environment variable `RCCARSRE_FRAMEDUMP=<folder>` the exe saves every
30th presented frame (`RCCARSRE_FRAMEDUMP_EVERY` changes the interval, `RCCARSRE_FRAMEDUMP_START` the first frame,
`RCCARSRE_FRAMEDUMP_MAX` the count, 40 by default) as `frame_NNNN.bmp`, taken from its own back buffer, so the
output can be checked without capturing the screen. `RCCARSRE_TRACK=<0 .. 9>` makes the Quick race's Race start
that track whatever the page chose (0 beach_1, 1 country_3, 2 beach_3, 3 urban_2, 4 country_2, 5 beach_2,
6 urban_1, 7 country_1, 8 country_4, 9 beach_4; `src\game\menuquick.c`; unset: off). `RCCARSRE_MENU=<main menu
button id in hex>` presses that button once 1.5 s after the main menu shows (644 Quick race, 643 Championship, 645
Ghost race) and `RCCARSRE_PAGE=<tab id in hex>` opens those screens on that page (70b .. 70d, 76f .. 771), so screens
can be checked by frame dumps without key input (`src\game\menumain.c`). A crash writes its exception and address
(`RcCarsRe.exe+0x...`, look it up in `out\RcCarsRe.map`) into `game_dbg.log`. With `-debug 6` the log also shows
the interface sounds, the mouse clicks and the button presses. The test drivers in `tools` (`menutest.ps1`,
`qrtest.ps1`, `racetest.ps1`) start the exe with `-novid`; `-Intro` plays the intro.

Interim parts (marked in the sources): the configuration store (`cfg.c`, until the crss/tio variable lists are
rebuilt), the tio ini reader (`ini.c`), language selection from the registry, COM initialisation, the failure
dialog of a failed start, the sound effects' driver (`snd.c`: DirectSound buffers instead of the original's own
mixer), the database reader (`modb.c`, until the mod
library's per-class converters are rebuilt), the game system addresses of game event 0xb other than `G_IF`, the
slider-file reader (`settings.c`, until CRSSettingsRead is rebuilt) and the driver's 3D internals (`drv3d.c`: one
vertex buffer per object instead of the original's shared pools; the pass procedures of 0x463360 are rebuilt but
without the environment passes and fog; no scene lights yet; see NOTES.md "3D draw path" and
`research\reimpl\compatibility_notes.md`).
The file layer and the scene database are the original's now: tio handles and binary chunk streams (`src\tio\tio.c`), the mod library with its kind registry, loader, external files and the DESC, FOLD, GLTX, MODL, CAMR, SPLN and MESH kinds (`src\mod\mod.c`).
The 3D models follow the original's path: MESH objects become render objects (`src\r3d\r3dobj.c`: mod2ConvertObj,
packets, shader lists, copies, world matrices, vertex normals), the startup models become scene prototypes at
`_GM_INIT_LOAD_MOD` and the menu's cars are scene instances (`src\r3d\scene.c`).
Next: the race itself: the level's game objects (LOAD_INST, the classes' 0x68 draw), the racers (0x4a5430) and
their cameras, the collision and the car physics; the rest of the 3D draw path (the environment
map, the scene lights, fog, the detail pass); (the Quick race pages Map and info / Track stats are done:
`src\game\menumapinfo.c`, `src\game\menutrackstat.c`; the tables' scroll bar `&VSB` `src\game\gmrvsb.c`; the garage
`src\game\menugarage.c`), the other menu screens behind the buttons (see `research\reimpl\mainmenu_handoff.md`), the console's `Set`
command, the DirectInput keyboard.

## Saves

The rebuild never writes into the game folders. Its saves live next to the exe in `Saves\` (the same for the DVD and
the Steam copy; `src\game\saves.c`):

| What | Original file | Rebuild |
|---|---|---|
| player profiles | `Players\<name>.scp` + `.bak` | `Saves\Players\<name>.scp` + `.bak`, the original's format (writer 0x4e7fe0 ported bit for bit, `harness\plrtest.c`) |
| ghost records | `GhostRecords\<track folder>\Track<n>_Car<m>.scg` | `Saves\GhostRecords\<track folder>\`, the original's format (writer 0x502180 ported bit for bit, `harness\ghosttest.c`; the game's records copied there, read only, when first looked for; `src\game\ghost.c`) |
| configuration | `RCCars.crs` + `.bak` | `Saves\RCCars.crs` + `.bak`, written when the pause menu closes with changes and at exit by the port of 0x403f40 (`src\core\crsfile.c`). Startup reads the saved copy first and falls back to the original game file. |

At the first start (no `*.scp` in `Saves\Players`) the game's own profiles are copied there (read only), so the
original game can still load its own files and ours (the format is the same: copy a `Saves\Players\*.scp` back by
hand if wanted). Every writer and deleter asks `savesMayWrite` and refuses paths outside `Saves\`.
Test aids (rebuild only, off by default): `RCCARSRE_SAVES=<folder>` uses another save folder,
`RCCARSRE_ORIGPLAYERS=<folder>` makes the first-start copy look there instead of the PlayerPath folders.
`tools\keytest.ps1 -Keys "down*6,enter,text:Name,enter"` drives the menus with keys and typed characters.

## Controllers

The input layer is the original's (`src\core\gminput.c`, `src\core\inpjoy.c`, `src\core\inpdi.c`): devices with
per-key values in the engine's key codes, action maps with bindings matched every frame, the menu map, the race's
layouts chosen by `Input/Player1Layout` (0 arrows / Space / B / R / Shift, 1 W A S D, 2 .. 4 the joystick layouts,
anything else the `RCCars.crs` Player1 bindings) and the analogue controls (a joystick axis steers the wheels
directly through the `Joy1Sens` curve, throttle and brake take the axis value). Joysticks come through DirectInput 8
as in the original (on in a race only when their name is `Input/Joy1Name`). The keyboard still comes from the
window's key messages. Details and evidence: `research\reimpl\compatibility_notes.md`.

Modern gamepads (`[Controls] Gamepad=1`, `src\modern\gamepad.c`, `src\modern\padhid.c`): Xbox controllers (XInput),
DualShock 4 and DualSense (USB and Bluetooth, own HID code), plugged in or out at any time; the first pad is player
1's in a one-player race; in the split screen (Multiplayer -> Two players) see `SplitInput` below (each player's
joystick bindings answer only the player's own pad, rumble / light bar / triggers per pad). Default mapping when the player's controls have no joystick binding
(`GamepadMap=default`):

| Pad (Xbox / PlayStation) | Race | Menus |
|---|---|---|
| left stick | steer (analogue) | move the focus |
| D-pad | steer (digital) | move the focus |
| RT / R2 | throttle (analogue) | |
| LT / L2 | brake / reverse (analogue) | |
| A / Cross | jump | Enter |
| B / Circle | brake | Esc (back) |
| X / Square | boost | |
| Y / Triangle | reset to the track | |
| Start / Options | pause menu | Esc (back) |
| right stick | (modern `PadCamera`) swing the camera around the car | |
| R3 (right stick click) | (modern `PadCamera`) look back while held | |
| Back / Share | (unused: the game has no camera switch) | |

Keys (`RcCarsRe.ini [Controls]`, written when missing): `Gamepad` 1 / 0 (0: DirectInput joysticks only, the original),
`GamepadDeadzone` game (the game's joystick dead zone, the pause menu's slider) or 0 .. 0.9 of the stick's travel,
`GamepadMap` default / none, `Rumble` 0 .. 1 (0.7; every hit the game reacts to - other cars, stones and props,
people, dogs, crabs, spiders, guards, road cars, walls / rocks / fences, bullets - by the impact speed, landings,
the booster), `RumbleWater` 0 .. 1 (times Rumble: driving through water by its drag, the splash),
`AdaptiveTriggers` 1 / 0 (DualSense: a resistance by the binding; the gas trigger also feels the front wheels, `TriggerWheels`), `LightBar` gps / place
(or 1) / off (or 0) (DualSense / DualShock 4: `gps`, the default since 2026-11-15, the colour of the HUD's direction
arrow while your car races, eased at 10 Hz, each split-screen player's pad by their own arrow; `place` green,
yellow, orange, red by your place; the menus (the lobby too): yellow 255 170 0 like their background; pause keeps
the race's colour; a mod's Lua `rc.lightBar` wins while set). At every exit (quit, window close, crash, the -dev
console's close) the pads get a last report: motors 0, triggers free, the default blue light bar, no player LED.
`PadSpeaker` 1 / 0 (0) and `PadSpeakerVolume` 0 .. 1 (0.8): the sounds of what the player's own car hits (cans, buckets, balls, people,
dogs, cars, walls: the very file the game plays, louder for a harder hit) also from his DualSense's speaker, over USB only;
over Bluetooth nothing sounds there. The PC's sound stays as it is. `TriggerWheels` 0 / 1 / 2 (1): the front wheels on the
gas trigger - nothing, only bumps and the start of a wheelspin as single pulses, or their turning all the time (it can be heard).
`PadHaptics` 1 / 0 and `PadHapticsVolume` 0 .. 1: every bullet impact (the same sound, the same distance gain: full
within 8 m, nothing beyond 40 m) on the DualSense's voice coils - over Bluetooth through report 0x32 (s8 stereo at
3000 Hz, 32 frames every 10.67 ms, written by a worker thread; while it plays the 0x31 reports leave the vibration
flags out when the motors are at 0), over USB on the 4-channel endpoint's channels 3 / 4. Needs Rumble above 0; off
in the background and while the race is paused; a DualShock 4 has no voice coils (its rumble pulses on a hit as
before). Dev command `padhaptics [name] [player] [gain]`; Lua `rc.padHaptics`. **Credit:** the DualSense Bluetooth
haptics protocol knowledge comes from SAxense by egormanga / Sdore (MPL-2.0, https://github.com/egormanga/SAxense,
https://apps.sdore.me/SAxense); our implementation is our own (src\modern\padhid.c padHidHapticsReport). The USB
layout follows facts shown by streetpea / chiaki-ng.
`CountdownRumble` 1 / 0: a short pulse on each player's pad at the race countdown's 3, 2, 1 (the race script's
Show3 / Show2 / Show1, with its numbers and beep) and a long strong one at GO; a DualSense through its voice coils
when PadHaptics plays, else and on DualShock 4 / Xbox pads the motors; Lua `onCountdown(n)`. Outside the split
screen every pad steers player 1, and the pad used last gets player 1's feedback (light bar, rumble, triggers,
PadSpeaker / PadHaptics); the other pads show the menu yellow. The DualShock 4's motor levels go through
0.2 + 0.8 sqrt(v) (its motors barely turn at low duty). Intro videos: a pad's A / B / Start skips the playing part
like Esc (test aid `RCCARSRE_PADFAKE`). `HapticsMenu` 0 .. 1 (1): the menus felt in the pad that steers them: move, accept, back,
a value to its side, its end stop, a refusal (coils, else short motor pulses).
Lua API 1.2 (src\modern\luafx.c; no built-in photo mode, the example mod `photo_mode` builds one): `rc.input`
(keys, mouse, pads, capture - the race's maps and Esc's pause menu get nothing while a script captures), `rc.pause`
(0x83 {1, 1} and the gmp idle like the quick pause, no sign; refused in network races), `rc.timeScale` (0.05 .. 1),
`rc.hud(false)` (cockpit, dials, map, chat lines, ShowFps not drawn), `rc.screenshot` (the -dev screenshot's PNG of
the frame drawn after the call, the script HUD left out), `rc.camera{roll =}` and the camera while paused (gmwin.c).
All released at the race's end, leaving the race, a mod reload and a script's error / switch-off. Test aid
`RCCARSRE_LUAINPUT`. The game log names every pad found
(`PAD: ... connected: slot N`). The Options screen's "Input devices" and "Customize controls" pages are the
original's (the bindings are captured from the keyboard and the player's joystick and saved in `Saves\RCCars.crs`
Player1 / Player2). Not done: on-screen button prompts.

Camera on the right stick (`[Controls] PadCamera=1`, `src\modern\padcam.c`, not in the original, which has only the
follow camera): in a race the right stick's sideways position swings the camera around the car (full deflection
`PadCameraYaw` = 180 degrees: in front of the car, looking at its nose), up / down lowers / raises it (elevation 3 ..
72 degrees about the car; `PadCameraInvertY=1` swaps), R3 held looks back. Let go, it swings back behind the car in
`PadCameraReturn` seconds (0.6) and is then the original camera exactly; `PadCameraSpeed` (1) is how fast it follows
the stick. The original camera's own line-of-sight raise, water lift and tilt act on the turned camera; while turned
it is also kept in front of walls between it and the car and above the ground. Off in VR unless `VrPadCamera=1`;
off when the player's own bindings use the right stick (R3: the look back); the scripted cameras (countdown
fly-bys, ChampionshipWin) are not touched. `PadCamera=0` is the original. Test aid (rebuild only, off):
`RCCARSRE_PADCAM=<yaw>,<pitch>[;<yaw>,<pitch> ...]` fakes the stick (3 s per entry).

Camera on the mouse (`[Controls] MouseCamera=1`, `src\modern\padcam.c`, not in the original): for keyboard players, in
a race moving the mouse swings player 1's camera around the car like the right stick (the same orbit, limits, wall
and ground fix; no look back). The motion is read as raw input, the cursor is hidden and kept inside the window
while the race view is in front; in the menus, the pause menu and the results page the mouse is the menus' as
before. After `MouseCameraReturnDelay` seconds (1) without motion the camera swings back behind the car (at
`PadCameraReturn`'s pace). `MouseCameraSensitivity` (1; 0.1 .. 10), `MouseCameraInvertY` (0: mouse forward lowers
the camera, like the stick). Stick and mouse together: the one used last wins. Off in VR and for scripted cameras.
In the split screen the mouse is player 1's (with `SplitInput=padpad`: the view of the player who drives with the
keyboard, by the input each player used last; both on pads: none).

Split screen input (`[Controls] SplitInput`, replaces the earlier `SplitPads`; `src\core\gminput.c`):
`kbpad` (default) - player 1 drives with the keyboard (player 1's layout: arrows, Shift boost, Space jump, B brake,
R reset, or the player's own bindings) and the mouse camera, and also with a second controller; player 2 with the
first controller; no key reaches player 2's car. `padpad` - controller 1 player 1, controller 2 player 2, the keyboard
to whoever drives with it (both layouts' keys then drive that car). With two keyboards connected (either mode) keyboard
1 drives player 1 and keyboard 2 player 2, each with the player 1 style keys (the keyboards are told apart by Raw
Input and numbered by their first key press since the start, so the keyboard used in the menus is keyboard 1; one
unplugged leaves, the other moves up); controllers then 1 -> player 1, 2 -> player 2. The Two players set-up screen
shows the assignment at the bottom. The menus take every keyboard as before; one-player races are unchanged. (A
hidden `SplitInput=original` keeps the original's shared maps, where both players' layouts read the whole keyboard and
every controller.)

## Developer mode

Not in the original's form (the user's wish, 2026-11-15; `src\modern\devmode.c`, `src\modern\devview.c`). Only with
`-dev` on the command line; without it none of this exists (no console, no overlay, no commands, no Saves\Dev).

The original's own `-dev` (gmcParseCmdLine 0x488320) is kept: no intro, no loading screens, no menu music, no demo
timer in the main menu, Esc closes the main menu, F11 quits, `Config.gm` FixedTime / VIDEO_FrontBuf, `debug.gm`. The
original's `-dev` does not show the main menu (its in-game engine console takes the screen); that console is not
rebuilt, so the rebuild shows the main menu all the same. `-dev -nomenu` is the original's startup (console `menu`
opens the main menu).

| Switch | What |
|---|---|
| `-dev` | a console window "RcCarsRe console": the log as it is written (errors red, warnings yellow, traces grey) and typed commands (run between frames). Closing it quits the game. In the game, a missing file (a texture, sound, model or other file not found) or an error shows as red text at the top left for 6 s. Saves go to `Saves\Dev`, a fresh copy of `Saves` made at the start, so nothing done in a dev session reaches the real profiles. |
| `-logs` | (with `-dev`) every log level, to `out\game_dbg.log` and the console; the file is buffered and flushed once a frame and at the exit / a crash. Alone it does nothing (the log says so). |
| `-tracks <track>` | (with `-dev`) a Quick race on that track at once with the profile's current car: `beach_1` .. `country_4`, the display name (`Surf`, `Fort` ...) or `1` .. `10` (`tracks` lists them). After the race the menus come back. Needs a chosen profile (the player screen comes first otherwise). |
| `-test model <name>` | (with `-dev`) the model viewer (below); with `-tracks` it opens in that level 2 s after the race shows. |
| `-nomenu` | (with `-dev`) the original's `-dev` startup without the main menu. |
| `-devkeep` | (with `-dev`) keep the last session's `Saves\Dev` instead of a fresh copy. |

Console commands (`help` lists them): `quit`, `menu`, `track <name>` / `tracks`, `car <0..2>` (the next `track`'s car),
`model <name>` / `models [filter]`, `set <key> <value>` / `get <key>` / `keys` (the live ini keys: ShowFps,
UiScale, HudScale, FpsLimit, MenuFpsLimit, VSync, Shadows and the shadow tuning, SSAO, Reflections, WaterFx, PointLights, LmTint,
HorPlus, GaugeFix, AlphaCutout, AiExhaust, GhostAlpha, PauseFreeze, Rumble, PadCamera*, MouseCamera*; this session
only, `RcCarsRe.ini` is not written; there is no Fov key), `fps`, `timescale <x>` (0.01 .. 10), `freecam` (the race
camera detached: W A S D, Q / E down / up, Shift faster, mouse or arrow keys look; the car keeps its controls),
`noclip` (the car flies: no collisions, no gravity, Forw / Back along the heading, Left / Right and the mouse turn,
Jump / Space / RB up, Brake / Ctrl / LB down, Boost faster; checkpoints do not count meanwhile; off: it drops where it
is, or is put back on the track when it is in the air or inside something; in a race the V key toggles it too,
unless V is one of the player's bindings; where the level has no ground or sea, e.g. behind the cliffs, the screen
shows the plain grey background of the original's -dev mode), `wireframe`, `showcoll` (the cars' collision spheres), `pos`,
`tp <x> <y> <z>`, `cp <n>`, `reset`, `finish` / `win`, `cash <n>` (Saves\Dev only), `screenshot` (PNG into
`out\Screenshots`), `reload mods`, `dirt <0..5|x>` (the original's console `dt0` .. `dt5` / `dtx`), `log <level>`,
`logs`, `missing`, `music`, `clear` (the overlay), `lua [<mod>] <code>` (Lua code in a mod's script state, docs/modding/LUA_SCRIPTING.en.md; `lua` lists the mods with scripts). The console colours only the error lines (red) and the warning lines (yellow, also missing files); the folder mods' `.lua` files are reloaded when they change (hot reload).

Model viewer: a model of the scene or of the database (`Car1` .. `Car3`, their LODs, people, `Dog`, props, road cars,
the Arrow: `models` lists the names) alone on a grey background, or in the race's level in front of the car. Mouse
drag / arrow keys / the pad's right stick turn the camera, wheel / + - / LB RB zoom, Space / N the next animation, B
the previous, PgUp / PgDn the other models, Home resets the view, Esc closes. The bottom line shows the name,
vertices, faces, objects, textures, size and the animation.

Test aid (default off): `RCCARSRE_DEVCMDS="cmd;cmd;..."` queues console commands at the start (`wait <s>` delays the
next one), e.g. `RCCARSRE_DEVCMDS="wait 6;track beach_1;wait 30;noclip;wait 3;screenshot;quit"`. For the menus
(src\game\menutest.c): `click <hex id>` (a click on the top screen's button; 8fd / 8fe a message box's answers),
`mclick <hex id>` (the same through the menus' mouse dispatcher: hit test and busy state), `pick <hex id> <value>`
(an enum's choice), `garage` (the open garage's state into the log), `pad <A|B|X|Y|LB|RB|BACK|START|UP|DOWN|LEFT|
RIGHT|LUP|LDOWN|LLEFT|LRIGHT[+...]|-|off>` (pad slot 0 held in that state at the gamepad layer, the real pads masked
until `pad off`), e.g.
`RCCARSRE_DEVCMDS="wait 7;click 643;wait 3;click 772;wait 3;click 7d4;wait 2.5;click 9c4;wait 1.5;click 8fd;wait 2;garage;quit"`
(Championship, Garage, Upgrade booster, Upgrade, Yes). With `RCCARSRE_SAVES=<scratch folder>` the -dev session writes
only into <scratch folder>\Dev.

## SDL3 build and the Linux port (phase 2, work in progress)

Not in the original. The platform layer `include\plat.h` puts the window, its event loop, keys / text / mouse, the
clock, the error box and the Vulkan surface behind one interface: `src\plat\plat_win32.c` + `src\render\vkwin32.c`
in the normal build (unchanged behaviour), `src\plat\plat_sdl.c` + `src\render\vksdl.c` in the SDL3 build.

```
tools\build_sdl3.bat          (once: SDL 3.4.20 static -> out\sdl3\SDL3-static.lib; build_game_sdl.bat calls it)
build_game_sdl.bat            (out\RcCarsRe_sdl.exe: build_vulkan.bat's SRC with the SDL platform files, Vulkan)
```

The Vulkan / VR build (2026-12-29): the released exe, `RcCarsRe.exe`, has a native Direct3D 11 renderer (`src\native`, design and
measurements in `research\reimpl\testapp_native_render.md`): Direct3D 11 only, no Vulkan and no VR (`Renderer=vulkan` and `Vr=1` are
ignored there, with a log line). It keeps its compiled shaders in `RcCarsRe.shadercache` beside itself. The earlier renderer, the
Direct3D 8 emulation with its Direct3D 11 and Vulkan backends and VR, is built as a second exe; the SDL and Linux builds use it too.
The 3D menu is off by default (`Menu3d` is not written to the ini; a player adds `Menu3d=1` under `[Modern]` by hand).

```
build_game.bat [exe]          (out\RcCarsRe.exe or the exe given: build_vulkan.bat's SRC without the emulation, with src\native)
build_vulkan.bat              (out\RcCarsRe_vulkan.exe)
```

New sources go into `build_vulkan.bat`'s SRC only: `build_game_sdl.bat` and `build_game.bat` read that line. The SDL exe reads
`RcCarsRe.ini` next to itself (in `out\` the same file as `RcCarsRe.exe`) and always starts Vulkan (Direct3D 11 is
its fallback). Linux tools (Zig 0.17.1 in `_re\tools\zig`, see its PROVENANCE.txt):

```
build_game_linux.bat          (the game for Linux: out\linux\RcCarsRe, an x86_64 ELF; tools\build_linux.py, zig cc;
                               then the Steam Deck package out\linux\deck\ + rccarsre-deck.tar.gz, tools\make_deck.py;
                               `build_game_linux.bat --fresh`: an empty compiler cache, so every warning shows)
tools\build_upnptest.bat      (the Linux UPnP client's parsers, offline)
tools\build_pathtest.bat      (the Linux case-insensitive path resolution over a made-up tree, offline)
python tools\linux_probe.py   (every source compiled for x86_64 Linux; the Win32 work list -> _re\research\linux\probe.txt)
tools\build_sdl3_linux.bat    (a link-time libSDL3.so.0 for Linux -> out\linux\sdl3)
tools\linux_link.bat          (out\linux\rcre_linuxprobe: the platform layer + Vulkan surface as a Linux ELF)
tools\build_sndmixtest.bat    (the SDL audio mixer's offline test -> out\linux\sndmix_flyby.wav)
```

Checks of the platform pieces (each builds a small console program; nothing is installed):

```
tools\build_initest.bat <scratch> <ini files...>   (our ini reader / writer src\plat\platini.c against Windows' profile functions, on copies)
tools\build_sha256test.bat    (src\plat\sha256.c against the FIPS vectors and BCrypt)
python tools\linux_res.py     (res\rccars.rc's RCDATA as C arrays for Linux -> out\linux\gen\platres.c)
```

Direct3D 12 for one run: `tools\rendertest.ps1 -Renderer d3d12` (RCCARSRE_RENDERER); its debug layer (d3d12SDKLayers.dll
of Windows' Graphics Tools) with `-Ini 'Debug=1'`, GPU-based validation with `-Ini 'Debug=2'` (RCCARSRE_INI gives the
the former `[D3D12]` keys too): the messages go to the log as `d3d12 debug: ...`, counted at the end. `RCCARSRE_D3D12FAIL=1`
checks the fallback to Direct3D 11, `RCCARSRE_D3D12STATS=1` logs per-frame counts.

Vulkan validation for one run (the layer is in `_re\tools\vulkan-validation`, not installed): set
`VK_ADD_LAYER_PATH=D:\Games\RcCars\_re\tools\vulkan-validation` and `RCCARSRE_VKVALIDATION=1` in the run's environment
(`tools\rendertest.ps1 -Env 'RCCARSRE_VKVALIDATION=1'` after setting VK_ADD_LAYER_PATH); its messages go to the log
as `vulkan validation: ...`. The SDL3 build plays the effects through `include\dsmix.h` (DirectSound's subset) on the
software mixer, the music through `include\dshowmix.h` (DirectShow's subset) on dr_mp3 (`src\sound\musmix.c`), the
pads through SDL_Gamepad (`gamepad.c`'s SDL part; `inpdi_sdl.c` and `padspk_sdl.c` replace inpdi.c / padspk.c);
the Win32 build keeps DirectSound, DirectShow, XInput / HID and DirectInput. The Linux build adds stb_image(_write) /
stb_truetype (`third_party\stb_headers`) for mod images, screenshots and HdFont, Discord over its Unix socket, UPnP
through `src\net\upnpc.c`, no VR (`vr_none.c`); both SDL builds play the intro with pl_mpeg (`introvid_sdl.c`) and
read other controllers through SDL_Joystick (`inpdi_sdl.c`); the Steam Deck launcher is `tools\deck\rccarsre.sh`
(see `tools\deck\README_DECK.md`); to run it: `out\linux\RcCarsRe` in the game's data folder, SDL3 and a Vulkan 1.3
driver on the system (`_re\research\reimpl\linux.md` 9). Both builds read and write `RcCarsRe.ini` with our own code
(`src\plat\platini.c`, Windows' rules). `compat\linux\` holds the Win32 base types for the Linux compiler only. Status, evidence and the remaining Win32
modules: `_re\research\reimpl\linux.md`. Test aid: `RCCARSRE_KEYTEST=<frame>:<vk hex>[,<frame>:c<char hex>...]`
sends key messages to the game's own window (both builds; compares their keyboard paths by frame dumps).

## VR (OpenXR)

Not in the original. `-vr` on the command line or `[VR] Vr=1` in `RcCarsRe.ini` plays the race in a headset
through OpenXR (SteamVR, Virtual Desktop's VDXR, any runtime with `XR_KHR_D3D11_enable`); `src\modern\vr.c`
(OpenXR), `src\render\d3d8emu.c` (eye / HUD targets, blits, mirror), `src\core\gmscene.c` (the view per eye),
`src\render\drv3d.c` (the eyes' asymmetric projection). The Khronos loader (`third_party\openxr`, 1.1.65) is
delay-loaded: with `Vr=0` and no `-vr` no OpenXR function is called and `openxr_loader.dll` is never loaded (the
exe also starts without the DLL); `build_vulkan.bat` copies it into `out\`. The 0.4.0 release exe (the native Direct3D 11
build, see the Vulkan / VR build above) has no VR: `Vr=1` is ignored, with a log line.

| Key (`[VR]`, written when missing) | Values |
|---|---|
| `Vr` | 0 (default) / 1 |
| `VrHud` | `camera` (default): the race HUD head-locked, a quad 1.8 m in front of the eyes as wide as 75 % of the headset's horizontal field of view (kept within 50 .. 90 degrees); `car`: a 0.9 m panel 0.45 m above and 0.5 m ahead of the car, turning with it |
| `VrFov` | 30 .. 100 (default 100): the share of the headset's field of view drawn (tangents x share, images shrunk alike); below 100 a soft dark edge |

- The race: the race camera (the original follow camera, its own smoothing, pitch and roll) is the rig; each eye =
  the rig x the head's pose relative to the recentred pose, 1 real metre = 1 game metre (the game works in metres;
  the camera rides 0.5 .. 1.5 m behind the RC car). Stereo per eye with the runtime's asymmetric fields of view;
  the realtime shadow map and the reflection cubes are drawn once (first eye) and reused, SSAO, the fog, point lights
  and the sea's planar mirror per eye.
- The pause menu, the results and message boxes over a race: the race stays in stereo (frozen under the pause)
  and the menu is a quad 1.8 m ahead, 60 degrees wide, world-locked where the head looked when it opened.
- The 3D direction arrow and its overtaking brackets go into a band under the HUD (the HUD target and quad are
  20 % taller in VR), so they no longer cover the car; the desktop mirror shows the HUD without that band.
- Main menus, split screen, loading: the normal picture on a virtual screen 1.6 m in front (1.6 m wide), input as
  always.
- Recentre (the eyes' midpoint onto the race camera, ahead = the camera's direction; heading and position): by
  itself when the race view starts (also after the pause menu / results) and when the race camera jumps more than
  1.5 m in a frame (a reset to the track); by hand F8 (game window in front) or both stick clicks of pad 1
  together; the runtime's recentre also works.
- The desktop window mirrors the left eye (cropped) with the HUD over it, presented without a vsync wait.
- Frame rate: paced by the headset (`xrWaitFrame`), at most 120 fps (`XR_FB_display_refresh_rate` asks for 120 Hz
  or less when the display runs faster; else the frames are capped); `FpsLimit` / `VSync` are ignored while the
  session runs; the game's dt follows the runtime's predicted display times (the original's smoothing and clamp).
- The headset's focus lost (taken off, the runtime's menu) during a race: the pause menu, as Esc.
- No runtime / headset, or the runtime quits: a `vr:` log line and the desktop game as without VR.
- Test aid: `RCCARSRE_VRFAKE=1` (`=2` the right eye in the mirror) runs the VR path with a simulated headset and no
  runtime; `RCCARSRE_VRFAKE_YAW` / `_PITCH` turn the simulated head (degrees).

## Discord

Not in the original. Rich Presence through the Discord desktop client's local IPC pipe, without the Discord SDK or
any download: `src\modern\discord.c` (worker thread, game state), `src\modern\discordmsg.c` (frames and JSON, tested
by `harness\discordtest.c`), `include\discord.h`. Frames are little-endian `{int32 opcode, int32 length}` + UTF-8
JSON on `\\.\pipe\discord-ipc-0` .. `-9`: opcode 0 handshake `{"v":1,"client_id":"<id>"}` (answered by
`DISPATCH` / `READY`), opcode 1 `SET_ACTIVITY` frames (each answered with its nonce; `evt":"ERROR"` on a refusal),
2 close, 3 ping (answered with 4 pong). Closing the pipe (game exit) clears the presence.

| Key (`[Discord]`, written when missing) | Values |
|---|---|
| `Discord` | 1 (default) / 0: no pipe is touched |
| `DiscordAppId` | `1571370043525038261` (default: the user's application with the art assets) |
| `DiscordLanguage` | `auto` (default: the game's language table) / `english` / `hungarian` / `russian` / `polish` |
| `Language` | `english` (default) / `hungarian` / `russian` (or another installed `Language\Game\<name>.tbl`) / `auto`: the game's language from the registry `HKCU\Software\CREAT Studio\SmashCars\Language` as before (`src\core\lang.c` `crsLoadLanguage`); nothing is written back |

- What is shown: menus: "In the menus", the `icon` picture. Race: details = the mode (`gsGetMode` 0x4a4db0: Quick
  Race, Ghost Race, Training, Championship, Demo, Network Race, Split Screen; " · VR" while the VR session runs),
  state = "<track> · Lap x/y · Place p/n" ("On the grid" before GO), the elapsed time since GO (the race clock: it
  restarts with Race again and follows the pause), large picture the track's key (`beach_1` .. `urban_2`) with the
  track's name, small picture `icon` "RC Cars". Paused: "<track> · Paused" without the time. Results: "<track> ·
  Finished: place p of n". The track names are the game's own strings 40000 + i (`trackInfo` 0x4a8b10), from the
  presence language's table when it is installed (else the game's), converted from its code page (1250 Hungarian /
  Polish, 1251 Russian, 1252 English) to UTF-8.
- Texts in English, Hungarian, Russian, Polish (written for the rebuild, in `discord.c`).
- Threads: the main thread compares a small key once a frame (screen, mode, track, lap, place, VR, race generation)
  and hands a changed activity to the worker; the worker does all I/O (overlapped reads, writes with a 2 s limit),
  sends the newest activity at most every 4 s, reconnects every 15 s when Discord is not running or restarts
  (logged once), and logs `READY`, each `SET_ACTIVITY` and its answer (`Discord:` lines in `out\game_dbg.log`).
- Multiplayer: `DCACTIVITY` has `party` {id, size} and `secrets` {join, match}, written to the JSON only when set;
  unused until the network race is rebuilt.

## Rules for reconstructed code

- Compile for x87 (`/arch:IA32 /fp:precise`): the original is Visual C++ 6.0 (SP5/SP6, compiler build 8966)
  x87 code. Floating-point expressions keep the original operand and summation order, intermediates that the
  original stores to memory are rounded to `float`, the others are kept in `double`. With that, results match
  bit for bit (all current tests: 0 ULP).
- Transcendentals use the x87 instructions like the original (`src\math\x87.c`: `fsin`, `fcos`, `fptan`, and
  `acos` the way the VC6 CRT computes it).
- Globals that are not reconstructed yet are reached with `ORIG(type, address)`; when a module's data is
  reconstructed those become real variables.
- Struct layouts are declared with explicit padding and a compile-time offset check.

## Regions of the original

| Range | Content | Plan |
|---|---|---|
| 0x401000-0x535c70 | game and engine code, 4527 functions, 1.18 MB | reconstruct |
| 0x535c70-0x539f60 | D3DX8 (statically linked) | link `d3dx8.lib` from the DirectX 8 SDK or reimplement the few used calls |
| 0x539f60-0x546000 | IJG libjpeg | build libjpeg 6b from source |
| 0x546000-0x554000 | MSVC6 C runtime (entry 0x54a39a) | the compiler's own CRT |

The boundary 0x535c70 comes from the call graph: nothing at or above it calls game code except the CRT entry
calling `WinMain`. Initialised data (.data 128 KB + 17 MB zero-initialised), .rdata tables and the resources
still have to be reconstructed; `CRSGame20.dll` is loaded at run time and can stay as it is.

## Status

See `python -I tools\inventory.py` (650 game functions, 184.2 KB, 15.58 %). Reconstructed and verified so far:
CREAT Studio images (`src\image\csi.c`: loading, formats, pixels, fills; checked on the game's textures),
pack files of the Steam release (`src\tio\tiopack.c`, decryption bit-exact),
the gmp message system (`src\gmp\gmp.c`: addresses, classes, send / broadcast / post, timers, frame, focus
slots, colour animations, groups, screen stack; behaviour identical to the original in `harness\gmptest.c`),
view frustum from the camera and frustum culling of boxes / oriented boxes / prisms (`src\math\frustum.c`),
memory wrappers (`src\core\mem.c`), spline creation (`src\anim\spline.c`),
matrix library (multiply, apply, translate, scale, rotations, TRS, from basis / axes, view from axes),
vector/quaternion helpers (normalise, length, multiply, to-matrix, slerp), angle wrapping and approach,
geometry (`src\math\geom.c`: box corners and point-in-box, quantise/dequantise, direction / vector / quaternion
packing, triangle normal and area, 2D polygon winding and convexity), vector angles (`angle.c`), 2D side and
point-in-polygon tests (`poly2d.c`), renderer camera (window, viewport, near plane, moves, look-at, level, view
transforms, update, orthonormal inverse), game mode / lap count, surface ids, face layer slots.
Rebuilt and checked by running the game (no side-by-side test yet): the renderer chain from the material states
to the Direct3D 11 layer, the texture manager, the rhw layer, the fonts, the renderer start and the loading screen,
the database textures, the interface textures, the splines and the menu widgets and screens.

Values the original returns unrounded in ST0 are compared at double width (`cmp_doubles`); float results are
compared bit for bit, +0 and -0 count as different.
