# RcCarsRe

**English** | [Magyar](README.hu.md) | [Русский](README.ru.md) | [Polski](README.pl.md)

RcCarsRe is a fan project that rebuilds the executable of the 2003 PC game **RC Cars** (Creat Studio) from
reconstructed C source, so the game can run on today's systems and be modified.

![RcCarsRe: a Quick race on the first beach track](docs/preview.webp)

*A Quick race in the rebuilt exe at 2560 x 1440, with realtime shadows and reflections switched on.*

> This repository holds the reconstructed C source, this description and the documentation; the **Windows build of the exe** is on the [Releases](https://github.com/FrankHUN88453/RcCarsRe/releases/latest) page.
> No part of the original game will ever be published here.

## Download and install (Windows)

1. Download `RcCarsRe.exe` from the latest [release](https://github.com/FrankHUN88453/RcCarsRe/releases/latest).
2. Copy it into your RC Cars folder, next to the original `RCCARS.exe` (the DVD install or the Steam release).
   The exe uses that folder's game data; it does not work without an installed copy of the game.
3. Start `RcCarsRe.exe`. On the first start it writes `RcCarsRe.ini` next to itself with every option and its values.
   (It can also be started from another folder with `-gamedir "<the game's folder>"`.)

Windows 10 / 11, 64-bit, a Direct3D 11 capable graphics card. The exe is not digitally signed, so Windows SmartScreen
may warn about an unknown publisher. Checksums: `SHA256SUMS.txt` in the release; the third-party
libraries and their licences: `THIRD_PARTY_LICENSES.txt` in the release (in the source, each `third_party` folder holds
its own licence files). The original
`RCCARS.exe` and your saves stay untouched; the two exes can be used side by side.

## What it is

- A new `RcCarsRe.exe`, written in C from the documented behaviour of the original game.
- It uses the data files of an installed, legally owned copy of the game (the DVD release or the Steam release).
  It does not work without one.
- The goal is behaviour faithful to the original. Core routines are compared bit for bit against the original's
  functions in a test harness.
- Modern changes are optional and can be switched in `RcCarsRe.ini`, which lists every option and its values.

## Modern options

- The game's Direct3D 8 drawing ported to a native Direct3D 11 renderer
- Native resolution, borderless window, wide-screen field of view, UI and HUD scaling
- Anti-aliasing (MSAA / FXAA), anisotropic filtering, best texture quality
- Realtime shadows (cascaded shadow maps) in place of the original blob shadows
- Realtime reflections on the cars and an improved sea (mirror image, fresnel, see-through shallows)
- Frame rate limit and VSync settings (no 64 fps cap), FPS counter; with VSync off the frame rate is uncapped, with
  no refresh-rate cap (DXGI tearing)
- The menus run at 60 fps and the intro videos at 30 fps; the race uses the player's frame limit
- The first start defaults to 1920 x 1080 borderless (clamped to the monitor)
- HD menu font with separate regular (`HdFont`, Smash20) and bold (`HdFontBold`, Smash26) faces; an empty
  `HdFontBold` inherits the `HdFont` family and selects its bold weight
- HUD fixes for wide screens
- Screen-space ambient occlusion (SSAO), realtime point lights for lamps and lanterns
- 1280 x 800 (Steam Deck) and any other resolution; menus and HUD scale with the window
- Xbox, PlayStation 4 and DualSense controllers: rumble, DualSense adaptive triggers, a light bar that follows the
  race's GPS arrow (yellow in the menus), shots felt through the DualSense haptics;
  the pad is reset when the game quits
- Split screen for two players (keyboard and mouse or two pads), mouse camera
- Discord status in four languages (VR through OpenXR and the Vulkan renderer are not in 0.4.0's exe; their options
  are ignored)
- A Weather row in Quick races and network races (the host sets it); the weathers themselves come from mods.
  Emissive textures for lamps painted on a car
- New in 0.4.0, off by default and switched on one by one in `RcCarsRe.ini`: materials with relief, 3D tyre tracks, 3D
  grass and fuller trees, fur for the dogs, bounced light, light beams, lamps that give light, 3D rain and snow, 3D
  dust, smoke and clouds (they need a strong graphics card when all of them are on)
- DualSense: what you hit can sound from the controller's speaker (`PadSpeaker=1`, USB cable only)
- Lua API 1.31 for mods: a mod's 3D main menu scene (off by default; add `Menu3d=1` by hand under `[Modern]` in
  `RcCarsRe.ini`), mod hot reload with `-dev`, lights and object animation from the RcCarsRe-Blender add-on

## Multiplayer

Up to six players over LAN, by direct IP or through a Discord invite, with our own UDP network code (no
DirectPlay, no cross-play with the original exe). The host maps its port with UPnP when the router allows it. In the
lobby and in the race there is a chat, and the host has server commands (kick, ban, say, track and laps) and votes.
Two copies can run on one PC for testing. How it works:
[English](docs/MULTIPLAYER.md) | [Magyar](docs/MULTIPLAYER.hu.md) | [Русский](docs/MULTIPLAYER.ru.md) | [Polski](docs/MULTIPLAYER.pl.md).

Open games are on the **[internet list](https://frankhun88453.github.io/RcCarsRe/)** and in the game's Join game screen; `/list` in the lobby's chat puts
yours there ([how](docs/serverlist.md)).

Players appear with their Steam name, and with their Steam picture on the results page; without Steam the campaign
profile's name and picture are used. They are read from the Steam client's files on the PC and sent only to the players
of the session; `SteamProfile=0` turns this off. Every player needs the same RcCarsRe version.

## Mods

Game files can be replaced from a `mods` folder next to the exe: folders or zip archives, textures as CSI, PNG or
DDS, sounds and music as AU, WAV, MP3 or OGG, with no size limits. The Mods menu orders and switches them and applies
the changes without a restart. How it works:
[English](docs/MODDING.md) | [Magyar](docs/MODDING.hu.md) | [Русский](docs/MODDING.ru.md) | [Polski](docs/MODDING.pl.md).

## Mod scripting (Lua)

Mods can carry small, sandboxed Lua scripts: HUD texts and pictures, sounds, lap and checkpoint events and a
settings page in the Mods menu. Scripts act only locally (HUD, sound, log); they cannot change the race or the game's
files. Documentation with the full API and example mods (events, camera, fog, sun and water, rumble and light bar, own stats, a photo mode, and
**Zombies**, a whole new game mode built only from the API: new modes appear in the Quick race's Mode row):
[English](docs/modding/LUA_SCRIPTING.en.md) | [Magyar](docs/modding/LUA_SCRIPTING.hu.md) |
[Русский](docs/modding/LUA_SCRIPTING.ru.md) | [Polski](docs/modding/LUA_SCRIPTING.pl.md).
Lua 5.4 is used under the MIT licence ([LUA_LICENSE.txt](docs/modding/LUA_LICENSE.txt)).

**RC Cars and Smash Cars (PS2).** What differs between the PC game and its PlayStation 2 version (cars, physics, jets, air tricks, sounds, levels), found while the PS2 cars and the tutorial level were brought into the rebuilt game as mods:
[English](docs/PS2_DIFFERENCES.md) | [Magyar](docs/PS2_DIFFERENCES.hu.md) | [Русский](docs/PS2_DIFFERENCES.ru.md) | [Polski](docs/PS2_DIFFERENCES.pl.md).

## Status

Work in progress. Quick races and the championship can be played from start to finish, and network races work over
LAN, by direct IP and over the Internet (UPnP or a forwarded port, Discord invites) with the host's world shared;
garage purchases are not ready yet.

| Area | State |
|---|---|
| Intro, main menu, Options, Quick race screens | working |
| Music, interface and race sounds | working |
| Level loading and rendering, sea, coast foam, streams, waterfalls | working |
| Player car physics: collisions, suspension, tyres, engine, steering, antenna | working |
| AI opponents | working (their original path choice is in progress) |
| Race: countdown, laps, checkpoints, placings, HUD, map, racer list, results table | working |
| Props with physics, people, seagulls, crabs, dogs, traffic, guards, spiders, vultures | working, being refined |
| Car effects: tyre tracks, dust, exhaust smoke, dirt, water splashes | working |
| Fog, pause menu | working |
| Guards' and armoured car's shots | in progress |
| Championship with prize money, player profiles, saves in the original format | working |
| Garage | screens working, purchases in progress |
| Split screen for two players; Xbox, PlayStation 4 and DualSense controllers with rumble | working |
| VR (OpenXR), Discord status | Discord working; VR not in the current exe |
| Network multiplayer: LAN, direct IP, Discord invite, UPnP, chat, server commands and votes | working (the host's traffic, people, dogs, guards, crabs, props and shots are synchronised) |
| Mod support (`mods` folder, Mods menu, Lua scripts) | working |

## Building from source

The repository root holds the reconstructed C source: `src`, `include`, `harness`, `res`, `third_party` (Lua, the
OpenXR SDK, SDL3, glslang, stb, dr_libs, pl_mpeg, volk, the Vulkan headers), `tools` and the build scripts.

- Requires Visual Studio 2026 (18) Community with the "Desktop development with C++" workload; the scripts call its
  `vcvars64.bat` / `vcvars32.bat` at the default install path.
- `build_game.bat` builds the released exe with the native Direct3D 11 renderer (`out\RcCarsRe.exe`).
- `build_vulkan.bat` builds the older exe that emulates Direct3D 8, with the Direct3D 11 / Vulkan backends and VR
  (`out\RcCarsRe_vulkan.exe`; kept for reference).
- `build.bat` builds the 32-bit differential test harness `out\difftest.exe`. It compares functions with the original
  `RCCARS.exe`, so it needs an installed copy of the game.
- More about the source and the tests: [README_tech.md](README_tech.md).

The source is a reconstruction from the original's behaviour (a derivative work). It holds no game data; running it
needs the data of a legally owned copy of the game.

## What this repository will not contain

- The original game's executable, libraries, levels, models, textures, sounds or any other asset
- Tools for bypassing copy protection, or cheats
- The PS2 cars and the PS2 tutorial level converted for the rebuilt game (they are made from a privately owned disc)

## Legal

RC Cars and all related names and assets belong to their respective owners. This is an unofficial,
non-commercial project that is not affiliated with or endorsed by them. You need your own legally obtained copy
of the game to use it. The preview picture shows the rebuilt exe running with the original game's data.

## Languages

This description is available in English, Hungarian, Russian and Polish. The English version is the reference.
