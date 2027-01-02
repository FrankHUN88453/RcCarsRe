/* The layout of RcCarsRe.ini (new code, not in the original; 2026-12-29, the user's wish: groups, the accepted values
 * written behind each switch, no long block at the top). One table names every documented key: its section, its default
 * and the description behind the value ("DepthTracks=0  ; 0 = off, 1 = ..."). A new option: one line here.
 *
 * iniLayoutUpdate rewrites the file only when something is missing (a key, its section, its present description), so
 * a value or a comment the user edits is not touched at a normal start. An older file ([Modern] / [Graphics] of the
 * versions up to 0.3.5 with the block of comments) goes through the same way: a value is looked for in its own section
 * first, then in the sections of the older versions. Removed keys (DEAD) are left out, anything else is kept. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"
#include "inilayout.h"

#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif

enum {
    F_NATIVE = 1,       /* only the native Direct3D 11 renderer has it */
    F_EMU = 2,          /* only the exe with the Vulkan / VR renderers has it */
    F_FIRST = 4,        /* no default here: modern.c sets it at the first start (the monitor's size) */
    F_OPT = 8           /* only shown as a comment until the user sets it */
};

typedef struct INIROW {
    const char *sec, *key, *def, *text;
    int flags;
} INIROW;

static const INIROW s_row[] = {
    {"General", "Language", "english", "english, hungarian, russian (the Steam game has English only), auto = the game's own setting"},
    {"General", "PlayerName", "", "your name in races and network games, at most 10 letters (empty = the profile's name)"},
    {"General", "PlayerName2", "", "the split screen's second player (empty = Player2)"},
    {"General", "ShowFps", "1", "0 = off, 1 = frame rate at the top right"},
    {"General", "ShowVersion", "1", "0 = off, 1 = the version at the menus' bottom left"},

    {"Display", "Display", "", "window, borderless, fullscreen", F_FIRST},
    {"Display", "Width", "", "the picture's width in pixels", F_FIRST},
    {"Display", "Height", "", "the picture's height in pixels", F_FIRST},
    {"Display", "FpsLimit", "off", "off = no limit, original = about 64, or a number (10 to 1000)"},
    {"Display", "MenuFpsLimit", "60", "menus and pause: off = as in the race, or a number (30 to 1000)"},
    {"Display", "VSync", "on", "on, off, game = the game's own setting"},
#ifdef RC_NATIVE_RENDER
    {"Display", "Renderer", "d3d11", "d3d11 = Direct3D 11"},
#else
    {"Display", "Renderer", "d3d11", "d3d11 = Direct3D 11, vulkan = Vulkan"},
#endif
    {"Display", "DpiScale", "1", "0 = original window size, 1 = follows the monitor's scaling"},
    {"Display", "UiScale", "auto", "size of the menus: auto, or 0.5 to 8 (1 = original)"},
    {"Display", "UiAspectFix", "1", "1 = preserve UI proportions (race HUD parts follow UiEdgeAspect), 0 = stretch UI"},
    {"Display", "UiEdgeAspect", "auto", "maximum aspect ratio for edge-anchored menu items, screenshot strips and race HUD: auto, 4:3, 16:9, 21:9, 32:9"},
    {"Display", "HudScale", "0.8", "size of the race display: 0.25 to 2 (1 = original)"},
    {"Display", "HdFont", "Impact", "regular menu font (Smash20): an installed TrueType family, off = original"},
    {"Display", "HdFontBold", "", "bold menu font (Smash26): an installed TrueType family, empty = HdFont, off = original"},

    {"Graphics", "TexQual", "0", "textures: 0 = high, 1 = medium, 2 = low, -1 = the game's own setting"},
    {"Graphics", "TexThreads", "auto", "threads that load the mods' textures: auto, or 1 to 65"},
    {"Graphics", "AntiAlias", "msaa4", "off, fxaa, msaa2, msaa4"},
    {"Graphics", "Anisotropy", "16", "sharp ground at flat angles: 0 = original, 2 to 16"},
    {"Graphics", "SSAO", "1", "0 = off, 1 = soft contact shadows in corners and under the cars"},
    {"Graphics", "SsaoRadius", "0.25", "their reach in metres: 0.05 to 2"},
    {"Graphics", "SsaoStrength", "0.8", "their strength: 0 to 2"},
    {"Graphics", "ToneMap", "aces", "off, aces, filmic, reinhard = film-like colours"},
    {"Graphics", "Exposure", "1", "brightness: 0.25 to 4"},
    {"Graphics", "Saturation", "1", "colourfulness: 0 to 2"},
    {"Graphics", "Contrast", "1", "0.5 to 2"},
    {"Graphics", "Bloom", "1", "0 = off, 1 = bright parts glow softly"},
    {"Graphics", "BloomStrength", "0.3", "0 to 3"},
    {"Graphics", "BloomThreshold", "0.85", "how bright a pixel must be to glow: 0 to 0.99"},
    {"Graphics", "Reflections", "original", "on the player's car: off, original = a fixed picture, realtime = the scene around it"},
    {"Graphics", "ReflectCubeSize", "256", "realtime reflections, picture size: 64 to 1024"},
    {"Graphics", "ReflectCubeRate", "2", "realtime reflections, sides drawn per frame: 1 to 6"},
    {"Graphics", "ReflectAiCars", "3", "opponents' cars with realtime reflections: 0 to 5"},
    {"Graphics", "ReflectWater", "0.5", "the sea's mirror (with Reflections=realtime): 0 = off, 0.1 to 1 = its sharpness"},
    {"Graphics", "WaterFx", "1", "0 = original sea, 1 = nicer sea (with Reflections=realtime)"},
    {"Graphics", "DepthParticles", "0", "0 = original, 1 = 3D exhaust smoke and wheel dust", F_NATIVE},
    {"Graphics", "MuzzleFlash", "1", "0 = original, 1 = a flash at the guards' guns"},

    {"Lighting", "Shadows", "original", "off, original = a dark spot under the cars, realtime = real shadows"},
    {"Lighting", "ShadowMapSize", "4096", "realtime shadows, sharpness: 256 to 8192"},
    {"Lighting", "ShadowRange", "30", "realtime shadows, reach in metres: 2 to 500"},
    {"Lighting", "ShadowCascades", "3", "realtime shadows, steps from near to far: 1 to 4"},
    {"Lighting", "ShadowSplit", "0.9", "realtime shadows, more detail near the camera: 0 to 1"},
    {"Lighting", "ShadowSoft", "0.3", "realtime shadows, soft edge in cm: 0 to 8"},
    {"Lighting", "ShadowSelf", "1", "realtime shadows on the cars and people themselves: 0 = no, 1 = yes"},
    {"Lighting", "ShadowCasters", "all", "all, dynamic = only cars, people and objects cast realtime shadows"},
    {"Lighting", "PropShadows", "0", "0 = off, 1 = tables, chairs, sunshades, fences cast shadows (with Shadows=realtime)", F_NATIVE},
    {"Lighting", "ShadowDir", "fixed", "fixed = ShadowAzimuth / ShadowElevation, marker = the track's own sun"},
    {"Lighting", "ShadowMinElevation", "50", "with ShadowDir=marker, the sun's lowest height in degrees: 0 to 90"},
    {"Lighting", "ShadowAzimuth", "0", "the sun's direction in degrees", F_OPT},
    {"Lighting", "ShadowElevation", "75", "the sun's height in degrees: 5 to 90", F_OPT},
    {"Lighting", "ShadowAmbient", "auto", "light left in a realtime shadow: auto, or 0 to 1", F_OPT},
    {"Lighting", "ShadowBias", "2", "in mm, 0 to 100: raise it when surfaces get dark stripes", F_OPT},
    {"Lighting", "CreatureShadows", "1", "with Shadows=original: 0 = original, 1 = people and animals have a shadow too"},
    {"Lighting", "LmTint", "1", "0 = off, 1 = cars and objects get darker in the shade"},
    {"Lighting", "GI", "0", "0 = off, 1 = sunlight bounces from bright surfaces to the shade", F_NATIVE},
    {"Lighting", "Volumetrics", "0", "0 = off, 1 = sun and lamp beams in haze, smoke and dust (best with Shadows=realtime)", F_NATIVE},
    {"Lighting", "Atmosphere", "0", "0 = off, 1 = distant land fades into the air's colour", F_NATIVE},
    {"Lighting", "Subsurface", "0", "0 = off, 1 = light shines through thin things (parasols, flags, skin)", F_NATIVE},
    {"Lighting", "LampLights", "0", "0 = off, 1 = every lamp gives light, windows shine at night", F_NATIVE},
    {"Lighting", "LampShadows", "1", "0 = off, 1 = the head lamps cast shadows at night (with Shadows=realtime)"},
    {"Lighting", "PointLights", "1", "0 = off, 1 = simple light around the tracks' lamps"},
    {"Lighting", "PointLightRange", "3", "its reach in metres: 0.5 to 20"},
    {"Lighting", "PointLightGain", "1", "its strength: 0 to 8"},
    {"Lighting", "PointLightFlicker", "0", "flickering flames: 0 to 1"},

    {"Surfaces", "Materials", "0", "0 = off, 1 = real materials with relief (sand, rock, wood, metal ...)", F_NATIVE},
    {"Surfaces", "DetailLayers", "0", "0 = off, 1 = fine pebbles, grains and cracks close up (with Materials=1)", F_NATIVE},
    {"Surfaces", "DepthTracks", "0", "0 = original, 1 = 3D tyre tracks (with Materials=1)", F_NATIVE},
    {"Surfaces", "TrackDirt", "0", "0 = original, 1 = the wheels carry sand and mud onto wood, stone and asphalt (with DepthTracks=1)", F_NATIVE},
    {"Surfaces", "GroundBlend", "0", "0 = original, 1 = the foot of rocks, walls and ramps runs into the sand or gravel", F_NATIVE},
    {"Surfaces", "DepthGrids", "0", "0 = original, 1 = 3D lattices, fences and railings", F_NATIVE},
    {"Surfaces", "NormalMaps", "0", "0 = off, 1 = simple relief on every texture"},
    {"Surfaces", "NormalStrength", "1", "its strength: 0 to 4"},
    {"Surfaces", "TyreNormalStrength", "2", "the tyres' relief: 0 to 4"},
    {"Surfaces", "DetailTexture", "0", "0 = off, 1 = simple fine grain on the ground close up"},
    {"Surfaces", "DetailStrength", "0.25", "its strength: 0 to 1"},
    {"Surfaces", "Specular", "0", "0 = off, 1 = simple shine on water, metal and tiles"},
    {"Surfaces", "SpecularStrength", "1", "its strength: 0 to 4"},
    {"Surfaces", "Parallax", "0", "0 = off, 1 = simple depth in the ground close up"},
    {"Surfaces", "ParallaxScale", "0.02", "its depth in metres: 0.005 to 0.2"},

    {"Cars", "SmoothGeometry", "0", "0 = original, 1 = round tyres and rims", F_NATIVE},
    {"Cars", "CarDetail", "0", "0 = original, 1 = the cars keep their detailed model up to 40 m instead of 8 m", F_NATIVE},
    {"Cars", "DepthDirt", "0", "0 = original, 1 = 3D dirt on the cars", F_NATIVE},
    {"Cars", "CarWater", "0", "0 = off, 1 = water drops on the cars (with Rain3D=1)", F_NATIVE},
    {"Cars", "AiExhaust", "1", "0 = original, 1 = the opponents' cars smoke too"},
    {"Cars", "GhostAlpha", "0.4", "ghost cars: 0 = invisible to 1 = solid (original)"},

    {"Nature", "Grass", "0", "0 = off, 1 = 3D grass (with Materials=1)", F_NATIVE},
    {"Nature", "Foliage", "0", "0 = original, 1 = fuller trees and bushes in the wind (with Materials=1)", F_NATIVE},
    {"Nature", "Fur3D", "0", "0 = original, 1 = the dogs have real fur", F_NATIVE},
    {"Nature", "FootIk", "0", "0 = original, 1 = the feet of people and dogs follow the ground", F_NATIVE},
    {"Nature", "Sky", "0", "0 = original, 1 = a finer sky", F_NATIVE},
    {"Nature", "DepthClouds", "0", "0 = original, 1 = 3D clouds", F_NATIVE},

    {"Weather", "Weather", "1", "0 = original, 1 = a weather row in Quick race and the lobby (the weathers come from mods)"},
    {"Weather", "WeatherNpcs", "0", "people and animals in rain and storm: 0 = no, 1 = yes"},
    {"Weather", "WeatherGrip", "1", "0 = always the dry grip, 1 = less grip in rain, storm and snow"},
    {"Weather", "Rain3D", "0", "0 = the simple rain (fast), 1 = 3D drops, splashes, puddles and wet ground", F_NATIVE},
    {"Weather", "Snow3D", "0", "0 = the simple snow, 1 = 3D flakes, snow gathers on the cars and the ground", F_NATIVE},

    {"Controls", "Gamepad", "1", "0 = old joysticks only, 1 = Xbox, DualShock 4 and DualSense"},
    {"Controls", "GamepadMap", "default", "default = the ready-made buttons, none"},
    {"Controls", "GamepadDeadzone", "game", "game = the game's own setting, or 0 to 0.9"},
    {"Controls", "SplitInput", "kbpad", "split screen: kbpad = player 1 keyboard, player 2 pad, padpad = two pads"},
    {"Controls", "Rumble", "0.7", "all vibration: 0 = off to 1"},
    {"Controls", "RumbleWater", "1", "vibration in water: 0 to 1"},
    {"Controls", "CountdownRumble", "1", "0 = off, 1 = the 3, 2, 1, GO can be felt"},
    {"Controls", "PadHaptics", "1", "DualSense: 0 = simple motors, 1 = fine haptics (USB and Bluetooth)"},
    {"Controls", "PadHapticsVolume", "0.8", "fine haptics, all together: 0 to 1"},
    {"Controls", "PadSpeaker", "0", "0 = off, 1 = what you hit sounds from the controller (DualSense by USB cable)"},
    {"Controls", "PadSpeakerVolume", "0.8", "how loud that is: 0 to 1"},
    {"Controls", "HapticsRoad", "0.6", "fine haptics, the ground and the wheels: 0 to 1"},
    {"Controls", "HapticsEngine", "0.5", "fine haptics, the engine: 0 to 1"},
    {"Controls", "HapticsMenu", "1", "steps, accept and back in the menus: 0 = off to 1"},
    {"Controls", "AdaptiveTriggers", "1", "DualSense: 0 = off, 1 = the triggers resist"},
    {"Controls", "TriggerStrength", "0.6", "their strength: 0 to 1"},
    {"Controls", "TriggerWheels", "1", "the front wheels on the gas trigger: 0 = nothing, 1 = only bumps, 2 = the wheels' turning all the time (can be heard)"},
    {"Controls", "LightBar", "gps", "DualSense, DualShock 4: off, gps = right way, place = your position"},
    {"Controls", "PadCamera", "1", "0 = original, 1 = the right stick turns the camera"},
    {"Controls", "PadCameraSpeed", "1", "0.1 to 5"},
    {"Controls", "PadCameraInvertY", "0", "0 = normal, 1 = up and down swapped"},
    {"Controls", "PadCameraReturn", "0.6", "seconds until the camera is back behind the car: 0 to 5"},
    {"Controls", "PadCameraYaw", "180", "how far it turns, in degrees: 30 to 180"},
    {"Controls", "MouseCamera", "1", "0 = off, 1 = the mouse turns the camera"},
    {"Controls", "MouseCameraSensitivity", "1", "0.1 to 10"},
    {"Controls", "MouseCameraInvertY", "0", "0 = normal, 1 = up and down swapped"},
    {"Controls", "MouseCameraReturnDelay", "1", "seconds before the camera goes back behind the car: 0 to 10"},

    {"Sound", "MasterVolume", "50", "0 to 100 (the slider in Options saves it here)"},
    {"Sound", "BackgroundSound", "0", "sound while another window is in front: 0 = no, 1 = yes"},
    {"Sound", "EngineSound", "0", "0 = original, 1 = a richer engine sound, also in the demo race"},
    {"Sound", "SoundSpaces", "0", "0 = off, 1 = echo in tunnels, caves and halls"},
    {"Sound", "SoundOcclusion", "0", "0 = off, 1 = sounds behind walls are muffled"},
    {"Sound", "Ambience", "0", "sounds of the place (sea, wind, birds): 0 = off to 1 = loud"},
    {"Sound", "WeatherSound", "0", "0 = simple, 1 = rain and storm sound by place and surface"},
    {"Sound", "SoundDoppler", "0", "0 = off, 1 = passing cars change their pitch"},
    {"Sound", "SoundVariety", "0", "0 = original, 1 = repeated sounds differ a little"},
    {"Sound", "SoundMix", "0", "0 = original, 1 = important sounds stand out"},
    {"Sound", "Headphones", "0", "0 = speakers, 1 = 3D sound for headphones"},

    {"Network", "SteamProfile", "1", "0 = your campaign name and picture in network games, 1 = your Steam ones"},
    {"Network", "NetSessionName", "", "the name of the game you host (empty = asked on the page)"},
    {"Network", "NetPort", "2302", "UDP port of the game you host: 1024 to 65000"},
    {"Network", "NetDiscoveryPort", "2301", "UDP port of the local server list: 1024 to 65535"},
    {"Network", "NetBind", "any", "any = every network, loopback = this PC only, or a local IP address"},
    {"Network", "NetUPnP", "1", "0 = off, 1 = opens the port on the router when you host"},
    {"Network", "NetServerList", "1", "0 = Join game shows your own network only, 1 = and the internet list"},
    {"Network", "NetCarChoice", "1", "0 = original, 1 = choose car and parts in the lobby"},
    {"Network", "NetRaceMessages", "1", "0 = off, 1 = laps, records and hits in the chat"},
    {"Network", "WaitingForPlayers", "1", "0 = off, 1 = the chat says whom the start waits for"},
    {"Network", "NetChatLog", "1", "0 = off, 1 = the host saves the chat in the Logs folder"},
    {"Network", "ChatKey", "Z", "opens the chat: a letter, a digit, F1 to F12, Enter, Tab"},
    {"Network", "NetVotes", "1", "0 = off, 1 = players may start votes"},
    {"Network", "NetVoteKick", "1", "0 = off, 1 = /votekick"},
    {"Network", "NetVoteMap", "1", "0 = off, 1 = /votemap"},
    {"Network", "NetVoteKickMin", "4", "players needed for a /votekick"},
    {"Network", "NetVoteTime", "30", "a vote's length in seconds"},
    {"Network", "NetVoteCooldown", "60", "seconds between two votes of one player"},

    {"Discord", "Discord", "1", "0 = off, 1 = Discord shows what you play"},
    {"Discord", "DiscordAppId", "1571370043525038261", "the Discord application's number"},
    {"Discord", "DiscordLanguage", "auto", "auto = the game's language, english, hungarian, russian, polish"},
    {"Discord", "NetDiscordJoin", "1", "0 = off, 1 = friends can join from Discord"},
    {"Discord", "NetDiscordAutoAccept", "1", "a friend's Ask to join: 0 = a question for you, 1 = accepted at once"},

    {"Mods", "Mods", "1", "0 = the plain game, 1 = the mods folder is used"},
    {"Mods", "ModsMenu", "1", "0 = original, 1 = a Mods screen in the main menu"},
    {"Mods", "ModOrder", "", "mod names with commas, the most important first"},
    {"Mods", "ModsDisabled", "", "mod names with commas that are not loaded"},
    {"Mods", "ModGarage", "1", "0 = the mods' cars are free, 1 = they are bought and tuned in the garage"},
    {"Mods", "LuaScripts", "1", "0 = off, 1 = the mods' scripts run"},
    {"Mods", "LuaBudget", "1000000", "a script's limit in instructions: 10000 to 100000000"},
    {"Mods", "HotReload", "auto", "changed mod files are read while playing: 0 = never, 1 = always, auto = only with -dev"},

    {"Gameplay", "BoostNeedsThrottle", "1", "0 = original, 1 = the booster works only with the throttle"},
    {"Gameplay", "ResetReleasesGrab", "1", "0 = original, 1 = a reset frees the car from a person's hands"},
    {"Gameplay", "GrabCameraFollows", "1", "0 = original, 1 = the camera follows a car that is picked up"},
    {"Gameplay", "CrocoCatch", "1", "0 = off, 1 = crocodiles can catch the car"},
    {"Gameplay", "KnightAI", "1", "0 = off, 1 = the knights act as in their own game"},
    {"Gameplay", "SolidAnimals", "1", "0 = original, 1 = the car cannot drive through large animals"},

    {"Fixes", "HorPlus", "1", "0 = original (stretched), 1 = correct picture on wide screens"},
    {"Fixes", "GaugeFix", "1", "0 = original, 1 = the dials and the map fit wide screens"},
    {"Fixes", "AlphaCutout", "1", "0 = original, 1 = leaves and fences hide what is behind them"},
    {"Fixes", "AdditiveFog", "1", "0 = original, 1 = glowing lights fade in fog"},
    {"Fixes", "HideConstr", "1", "0 = original, 1 = hides a forgotten white box at a pier"},
    {"Fixes", "GhostFix", "1", "0 = original, 1 = the ghost race shows your best lap"},
    {"Fixes", "ShotsHitObjects", "1", "0 = original, 1 = bullets stop at objects"},
    {"Fixes", "GuardShotSync", "1", "0 = original, 1 = the guard shoots only with his gun raised"},
    {"Fixes", "PauseFreeze", "1", "0 = original, 1 = everything stands still in the pause"},
    {"Fixes", "StartSettleFix", "1", "0 = original, 1 = the cars do not slide before the start"},
    {"Fixes", "EngineFollowsThrottle", "1", "0 = original, 1 = the engine sound follows the throttle"},

    {"Restored", "TunnelReverb", "1", "0 = original, 1 = echo in the fort's tunnel"},
    {"Restored", "VisualOptions", "1", "0 = original, 1 = a Visual options page in Options"},

    {"VR", "Vr", "0", "0 = off, 1 = VR headset (needs openxr_loader.dll next to the exe)", F_EMU},
    {"VR", "VrHud", "camera", "the race display: camera = before your eyes, car = above the car", F_EMU},
    {"VR", "VrFov", "100", "percent of the field of view: 30 to 100", F_EMU},
    {"VR", "VrPadCamera", "0", "0 = off, 1 = the right stick turns the camera in VR", F_EMU},

    {"Vulkan", "Device", "auto", "auto, or a part of the graphics card's name", F_EMU},
    {"Vulkan", "PresentMode", "auto", "auto, fifo = VSync, mailbox, immediate", F_EMU},
    {"Vulkan", "Validation", "0", "0 = off, 1 = error messages for developers (slow)", F_EMU},
};
#define ROWS ((int)(sizeof(s_row) / sizeof(s_row[0])))

/* removed options: not carried over */
static const char *const s_deadSec[] = {"D3D12", "RayTracing"};
static const char *const s_deadKey[] = {"Wetness", "SynthSounds", "SynthMute", "WeatherDefault", "StartupDialog", "SplitPads"};

#define HEAD "; RcCarsRe settings. Edit the value between = and ; and start the game again."
static const char *const s_head[] = {
    HEAD,
    "; A new version adds its new settings by itself and keeps your values (the file before that: RcCarsRe.ini.old).",
};

static int rowHere(const INIROW *r)
{
#ifdef RC_NATIVE_RENDER
    return !(r->flags & F_EMU);
#else
    return !(r->flags & F_NATIVE);
#endif
}

static const INIROW *rowOf(const char *key)
{
    int i;
    for (i = 0; key && i < ROWS; i++)
        if (!_stricmp(key, s_row[i].key))
            return &s_row[i];
    return NULL;
}

const char *iniLayoutSection(const char *key)
{
    const INIROW *r = rowOf(key);
    return r ? r->sec : "Modern";
}

int iniLayoutWritten(const char *key)
{
    const INIROW *r = rowOf(key);
    return !r || rowHere(r);
}

/* ---- the file in memory ---- */

typedef struct ENTRY {
    char *sec, *key, *val, *note;   /* val: as written (with its quotes); note: what stands behind the "; " or NULL */
    int used;
} ENTRY;

typedef struct INIFILE {
    ENTRY *e;
    int n, cap;
    int isNew;                      /* already this layout: comments behind the values */
} INIFILE;

static char *dupRange(const char *a, const char *b)
{
    char *s;
    while (a < b && (*a == ' ' || *a == '\t'))
        a++;
    while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r'))
        b--;
    s = (char *)malloc((size_t)(b - a) + 1);
    if (s) {
        memcpy(s, a, (size_t)(b - a));
        s[b - a] = 0;
    }
    return s;
}

static void fileFree(INIFILE *f)
{
    int i;
    for (i = 0; i < f->n; i++) {
        free(f->e[i].sec), free(f->e[i].key), free(f->e[i].val), free(f->e[i].note);
    }
    free(f->e);
    memset(f, 0, sizeof(*f));
}

/* 0: no memory */
static int fileParse(INIFILE *f, const char *d, size_t len)
{
    const char *p = d, *end = d + len;
    char *sec;
    sec = (char *)malloc(8);
    if (sec)
        strcpy(sec, "Modern");      /* (a key in front of every section: no exe ever read it; kept there) */
    memset(f, 0, sizeof(*f));
    f->isNew = strstr(d, HEAD) != NULL;
    while (sec && p < end) {
        const char *e = memchr(p, '\n', (size_t)(end - p)), *s = p, *q, *c, *n;
        ENTRY *x;
        if (!e)
            e = end;
        p = e < end ? e + 1 : end;
        while (s < e && (*s == ' ' || *s == '\t'))
            s++;
        if (s >= e || *s == ';' || *s == '#')
            continue;
        if (*s == '[') {
            q = memchr(s, ']', (size_t)(e - s));
            if (q) {
                free(sec);
                sec = dupRange(s + 1, q);
            }
            continue;
        }
        q = memchr(s, '=', (size_t)(e - s));
        if (!q || q == s)
            continue;
        if (f->n == f->cap) {
            ENTRY *g = (ENTRY *)realloc(f->e, sizeof(ENTRY) * (size_t)(f->cap + 256));
            if (!g) {
                free(sec);
                return 0;
            }
            f->e = g;
            f->cap += 256;
        }
        c = q + 1 + platIniComment(q + 1, (size_t)(e - q - 1));
        for (n = c; n < e && *n != ';'; n++)
            ;
        n = n < e ? n + 1 : NULL;
        x = &f->e[f->n++];
        x->used = 0;
        x->sec = dupRange(sec, sec + strlen(sec));
        x->key = dupRange(s, q);
        x->val = dupRange(q + 1, c);
        x->note = n ? dupRange(n, e) : NULL;
        if (!x->sec || !x->key || !x->val || (n && !x->note)) {
            free(sec);
            return 0;
        }
        if (n && !f->isNew) {       /* (a name of an older file may have a " ;" in it: no comment there) */
            const INIROW *r = rowOf(x->key);
            if (r && !r->def[0] && !(r->flags & F_FIRST) && strcmp(x->note, r->text)) {
                free(x->val), free(x->note);
                x->note = NULL;
                x->val = dupRange(q + 1, e);
                if (!x->val) {
                    free(sec);
                    return 0;
                }
            }
        }
    }
    if (!sec)
        return 0;
    free(sec);
    return 1;
}

/* where an older version kept keys that have a section of their own now ([Cars], 2026-12-29, was in the last two) */
static const char *const s_oldSec[] = {"Modern", "Graphics", "Surfaces", "Weather"};
#define OLDSECS ((int)(sizeof(s_oldSec) / sizeof(s_oldSec[0])))

static int inOldSec(const char *sec)
{
    int i;
    for (i = 0; i < OLDSECS; i++)
        if (!_stricmp(sec, s_oldSec[i]))
            return 1;
    return 0;
}

/* the value of a row: its own section first, then the older ones. A key of [Vulkan] has a plain name and is looked for
 * there only */
static ENTRY *valueOf(INIFILE *f, const INIROW *r)
{
    int pass, i;
    for (pass = 0; pass <= OLDSECS; pass++) {
        const char *sec = pass ? s_oldSec[pass - 1] : r->sec;
        if (pass && !strcmp(r->sec, "Vulkan"))
            break;
        for (i = 0; i < f->n; i++)
            if (!_stricmp(f->e[i].key, r->key) && !_stricmp(f->e[i].sec, sec))
                return &f->e[i];
    }
    return NULL;
}

static int isDead(const ENTRY *e)
{
    size_t i;
    for (i = 0; i < sizeof(s_deadSec) / sizeof(s_deadSec[0]); i++)
        if (!_stricmp(e->sec, s_deadSec[i]))
            return 1;
    if (_stricmp(e->sec, "Modern") && _stricmp(e->sec, "Graphics") && _stricmp(e->sec, "Sound"))
        return 0;
    for (i = 0; i < sizeof(s_deadKey) / sizeof(s_deadKey[0]); i++)
        if (!_stricmp(e->key, s_deadKey[i]))
            return 1;
    return 0;
}

/* nothing to do: this layout's head, every row in its section with its present description, nothing removed left */
static int upToDate(INIFILE *f, const char *d)
{
    int i, k;
    if (!f->isNew)
        return 0;
    for (i = 0; i < ROWS; i++) {
        const INIROW *r = &s_row[i];
        int own = -1, seen = 0;
        if (!rowHere(r))
            continue;
        for (k = 0; k < f->n; k++)
            if (!_stricmp(f->e[k].key, r->key)) {
                if (!_stricmp(f->e[k].sec, r->sec))
                    own = k;
                else if (strcmp(r->sec, "Vulkan") && inOldSec(f->e[k].sec))
                    seen = 1;
            }
        if (seen)
            return 0;
        if (own < 0 && (r->flags & F_OPT)) {
            char line[512];
            snprintf(line, sizeof(line), ";%s=%s  ; %s", r->key, r->def, r->text);
            if (!strstr(d, line))
                return 0;
        } else if (own < 0 || !f->e[own].note || strcmp(f->e[own].note, r->text))
            return 0;
    }
    for (k = 0; k < f->n; k++)
        if (isDead(&f->e[k]))
            return 0;
    return 1;
}

typedef struct TEXT {
    char *s;
    size_t n, cap;
    int bad;
} TEXT;

static void put(TEXT *t, const char *s)
{
    size_t l = strlen(s);
    if (t->n + l + 1 > t->cap) {
        size_t cap = (t->n + l + 1) * 2 + 4096;
        char *g = (char *)realloc(t->s, cap);
        if (!g) {
            t->bad = 1;
            return;
        }
        t->s = g;
        t->cap = cap;
    }
    memcpy(t->s + t->n, s, l + 1);
    t->n += l;
}

/* a value of an older file (which had no comments behind the values) that would be cut at its " ;" gets quotes */
static void putValue(TEXT *t, const char *v)
{
    size_t l = strlen(v);
    if (platIniComment(v, l) < l && *v != '"') {
        const char *q = strchr(v, '"') ? "'" : "\"";
        put(t, q), put(t, v), put(t, q);
    } else
        put(t, v);
}

/* a section's keys that are not in the table, as they are */
static void putRest(INIFILE *f, TEXT *t, const char *sec, int head)
{
    int k;
    for (k = 0; k < f->n; k++) {
        ENTRY *e = &f->e[k];
        if (e->used || isDead(e) || _stricmp(e->sec, sec))
            continue;
        if (head)
            put(t, "\r\n["), put(t, sec), put(t, "]\r\n");
        head = 0;
        e->used = 1;
        put(t, e->key), put(t, "="), putValue(t, e->val);
        if (e->note)
            put(t, "  ; "), put(t, e->note);
        put(t, "\r\n");
    }
}

static void build(INIFILE *f, TEXT *t)
{
    const char *sec = NULL;
    int i, k;
    for (i = 0; i < ROWS; i++)      /* the table's keys, also those left over in the older sections */
        for (k = 0; k < f->n; k++)
            if (!_stricmp(f->e[k].key, s_row[i].key) && (!_stricmp(f->e[k].sec, s_row[i].sec) ||
                (strcmp(s_row[i].sec, "Vulkan") && inOldSec(f->e[k].sec))))
                f->e[k].used = 1;
    for (i = 0; i < (int)(sizeof(s_head) / sizeof(s_head[0])); i++)
        put(t, s_head[i]), put(t, "\r\n");
    for (i = 0; i < ROWS; i++) {
        const INIROW *r = &s_row[i];
        ENTRY *e = valueOf(f, r);
        if (!e && (!rowHere(r) || (r->flags & F_FIRST)))
            continue;               /* (another renderer's key: only when the file has it ... */
        if (!rowHere(r) && !strcmp(e->val, r->def))
            continue;               /* ... with a value of the user's: [VR] and [Vulkan] do nothing in this exe) */
        if (!sec || strcmp(sec, r->sec)) {
            if (sec)
                putRest(f, t, sec, 0);
            sec = r->sec;
            put(t, "\r\n["), put(t, sec), put(t, "]\r\n");
        }
        if (!e && (r->flags & F_OPT))
            put(t, ";");
        put(t, r->key), put(t, "=");
        if (e)
            putValue(t, e->val);
        else
            put(t, r->def);
        put(t, "  ; "), put(t, r->text), put(t, "\r\n");
    }
    if (sec)
        putRest(f, t, sec, 0);
    for (i = 0; i < f->n; i++)      /* the sections nobody knows */
        if (!f->e[i].used)
            putRest(f, t, f->e[i].sec, 1);
}

static unsigned long processId(void)
{
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

static int writeFile(const char *path, const char *d, size_t n)
{
    FILE *f = platFopen(path, "wb");
    int ok;
    if (!f)
        return 0;
    ok = !n || fwrite(d, 1, n, f) == n;
    if (fclose(f))
        ok = 0;
    return ok;
}

static int layoutUpdate(const char *path, int create)
{
    char *d = NULL, name[1024];
    size_t len = 0;
    INIFILE f;
    TEXT t;
    FILE *in = platFopen(path, "rb");
    int result = -1, had = in != NULL;
    if (!in && !create)
        return 0;
    if (!in && platFileAttr(path) != 0xffffffffu)        /* (there, but not to be opened now: it is not a new one) */
        return -1;
    if (in) {
        long n;
        fseek(in, 0, SEEK_END);
        n = ftell(in);
        fseek(in, 0, SEEK_SET);
        len = n > 0 ? (size_t)n : 0;
        d = (char *)malloc(len + 1);
        if (!d || (len && fread(d, 1, len, in) != len)) {
            fclose(in);             /* (not readable now: nothing is written over it) */
            free(d);
            return -1;
        }
        fclose(in);
        d[len] = 0;
    }
    memset(&t, 0, sizeof(t));
    if (!fileParse(&f, d ? d : "", len))
        goto done;
    if (had && upToDate(&f, d)) {
        result = 0;
        goto done;
    }
    build(&f, &t);
    if (t.bad || !t.s)
        goto done;
    if (had && len == t.n && !memcmp(d, t.s, len)) {
        result = 0;
        goto done;
    }
    if (had && len) {               /* the old file first, whole */
        snprintf(name, sizeof(name), "%s.old", path);
        if (!writeFile(name, d, len))
            goto done;
    }
    snprintf(name, sizeof(name), "%s.%lu.tmp", path, processId());
    if (!writeFile(name, t.s, t.n) || !platMoveReplace(name, path)) {
        platDeleteFile(name);
        goto done;
    }
    result = 1;
done:
    fileFree(&f);
    free(t.s);
    free(d);
    return result;
}

/* one instance of the game at a time: several started together after an update all bring the file up to date, and while one put its
 * new file in the old one's place another found none and made a new one of the defaults (2026-12-29: all of the user's settings
 * were lost so; 10 of 400 tries). modernLoad holds it from its first look at the file to its last. NULL: no lock (taken 10 s) */
void *iniLayoutLock(void)
{
#ifdef _WIN32
    HANDLE m = CreateMutexA(NULL, FALSE, "Local\\RcCarsReIniLayout");
    if (m && WaitForSingleObject(m, 10000) == WAIT_TIMEOUT) {
        CloseHandle(m);
        m = NULL;
    }
    return m;
#else
    return NULL;
#endif
}

void iniLayoutUnlock(void *m)
{
#ifdef _WIN32
    if (m) {
        ReleaseMutex((HANDLE)m);
        CloseHandle((HANDLE)m);
    }
#else
    (void)m;
#endif
}

int iniLayoutUpdate(const char *path, int create)
{
    void *m = iniLayoutLock();
    int r = layoutUpdate(path, create);
    iniLayoutUnlock(m);
    return r;
}
