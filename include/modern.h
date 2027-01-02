/* Modernisation options of the rebuilt exe (RcCarsRe.ini); see src\modern\modern.c. */
#ifndef MODERN_H
#define MODERN_H

#include <windows.h>

enum {
    DISPLAY_WINDOW,     /* the original: a 640 x 480 window (DPI scaled) */
    DISPLAY_BORDERLESS, /* a borderless window covering the primary monitor */
    DISPLAY_FULLSCREEN  /* the same as DISPLAY_BORDERLESS (modernBorderless) */
};

enum { AA_OFF, AA_FXAA, AA_MSAA2, AA_MSAA4 };    /* anti-aliasing (the original: off) */

typedef struct MODERN {
    int dpiScale;       /* window sizes follow the monitor DPI */
    int display;        /* DISPLAY_* */
    int width, height;  /* game resolution; on the first start the primary monitor's */
    float uiScale;      /* text and pixel-sized menu parts; 1 = the original; with UiScale=auto the current factor */
    int texQual;        /* the texture folders' quality (0 high .. 2 low); -1 the game's VIDEO_TexQual */
    int showFps;        /* the frame rate at the top right */
    int antiAlias;      /* AA_* */
    int noVideo;        /* command line -novid: no intro videos, straight to the main menu */
    int mute;           /* command line -mute: no sound at all (effects, music, the intro videos' sound) */
    int fpsLimit;       /* FPS_ORIGINAL: the original timer (about 64 fps); FPS_NOLIMIT; else frames per second */
    int vsync;          /* -1 the game's VIDEO_VSync, 0 off, 1 on */
    char hdFont[64];    /* the regular TrueType family for Smash20; "" = the original pages */
    char hdFontBold[64];/* the bold TrueType family for Smash26; empty inherits HdFont; "off" = original pages */
    int horPlus;        /* the race views keep the 4:3 picture's vertical field of view and widen with the view */
    int hideConstr;     /* an untextured level mesh named CONSTR* without the CONSTR flag is hidden (beach_1) */
    int ghostFix;       /* the ghost race: the Usual ghost starts empty (not with the start profile) and the
                         * Multicar records' track folder is made in Saves\GhostRecords */
    float ghostAlpha;   /* 0 .. 1 the ghost cars drawn see-through (1: the original's solid ghost) */
    int shotsHitObjects; /* the guards' and the Btr's bullets stop at the level's objects (the original: only the
                         * level geometry; its instance pass 0x455950 is never called) */
    int guardShotSync;  /* the guard fires only in his "shoot" sequence's aiming pose (restarted for a burst), and a
                         * client plays the host's shots with the guard's own network delay (src\game\guard.c,
                         * burst.c; the original fires on the watcher's timer whatever the pose) */
    int muzzleFlash;    /* a short flash at the guards' and the Btr's muzzle at each shot (src\modern\muzzle.c; the
                         * original has none) */
    int gaugeFix;       /* the dials' needles follow the dial's shape when it is not square on the screen */
    int alphaCutout;    /* blended objects without z writes: their solid texels (alpha >= 0xc0) first, with z writes */
    int additiveFog;    /* AdditiveFog: 1 (default) added objects fade into the fog with FOGCOLOR black (drv.c) */
    int anisotropy;     /* 2 .. 16: linear mipmapped textures filtered anisotropically; 0 / 1: the game's filters */
    int aiExhaust;      /* the AI cars get the exhaust smoke too (the original: the players' cars only) */
    int backgroundSound;    /* the effects heard while the window is not in front (0: muted, snd.c sndUpdate) */
    int masterVolume;       /* 0 .. 100, the master volume at the start (MasterVolume, default 50) */
    /* [Sound] (2026-12-29, all 0 by default: DirectSound as before; any of them on: the own mixer, sndfx.c) */
    int engineSound;        /* the live engine (engsnd.c) */
    int soundSpaces;        /* rooms and echoes from the level's geometry */
    int soundOcclusion;     /* sources behind walls, the air's distance, under water */
    float ambience;         /* 0 .. 1 the added ambience's level (sndamb.c) */
    int weatherSound;       /* rain by what it falls on, thunder by its distance, wind, snow */
    int soundDoppler;       /* with the listener's own speed */
    int soundVariety;       /* no two hits alike */
    int soundMix;           /* ducking and a limiter */
    int headphones;         /* binaural 3D */
    int shadows;        /* SHADOWS_*: the original's projected blob shadows, none, or the shadow map */
    int lmTint;         /* the original's light map tint of the dynamic objects (0: left out, for comparisons) */
    int lmTintVertex;   /* 1 (default): without a light map the tint reads a converted level's vertex colours */
    int creatureShadows;    /* the living things' blob shadow in the Shadows=original mode (npcshadow.c; 0: none, the original) */
    int solidAnimals;       /* a Spider-class model bigger than a bug (the PS2 pigs / hens) is a solid body, not squashed
                             * (spider.c; 0: every spider is the original's squashable sphere) */
    /* Shadows=realtime (src\modern\rtshadow.c) */
    int shadowMapSize;      /* the depth map's side in texels */
    float shadowRange;      /* the side of the square the map covers, in metres */
    float shadowAzimuth;    /* degrees about Y, from +Z towards +X: where the light comes from */
    float shadowElevation;  /* degrees above the horizon */
    float shadowMinElevation;   /* ShadowDir=marker: the marker's sun raised to at least this many degrees */
    int shadowDirMarker;    /* the direction from the level's SUN_AF marker instead */
    float shadowAmbient;    /* how dark a shadow gets (the light left, 0 .. 1); < 0: from the level's light maps */
    float shadowBias;       /* the depth compare's constant bias in millimetres */
    float shadowSoft;       /* the filter's radius in centimetres (at least a texel of each cascade) */
    int shadowSelf;         /* ShadowSelf: the instances' own realtime shadow soft (1) or none on them (0) */
    int shadowCasters;      /* ShadowCasters: SHADOWCAST_ALL (the level's meshes cast too) or SHADOWCAST_DYNAMIC */
    /* SSAO (d3d8emu.c; not in the original) */
    int ssao;               /* screen-space ambient occlusion on (1) / off (0) */
    float ssaoRadius;       /* its sampling radius in metres */
    float ssaoStrength;     /* its strength */
    /* tone mapping and bloom (added 2026-11-18; d8PostFx) */
    int toneMap;            /* 0 off | 1 aces | 2 filmic | 3 reinhard */
    float exposure, saturation, contrast;
    int bloom;              /* 1: bright parts glow */
    float bloomStrength, bloomThreshold;
    int shadowCascades;     /* 1 .. SHADOW_CASCADES_MAX maps, finer near the camera; 1: the single map */
    float shadowSplit;      /* the cascades' split: the logarithmic split's weight against the even one, 0 .. 1 */
    float hudScale;     /* the race HUD's elements scaled about their screen anchors; 1 = the original size */
    /* Reflections (src\modern\reflect.c) */
    int reflections;        /* REFL_*: the original's cube, a realtime cube around the player's car, none */
    int reflectCubeSize;    /* the realtime cube's face in texels (64 .. 1024) */
    int reflectCubeRate;    /* its faces drawn again per frame (1 .. 6) */
    float reflectWater;     /* the water's planar reflection's resolution (fraction of the screen; 0: none) */
    int waterFx;            /* the water pass over the original's sea (with Reflections=realtime) */
    int reflectAiCars;      /* the nearest AI cars (0 .. 5) with a realtime cube of their own */
    /* PointLights (experimental, src\modern\ptlight.c) */
    int pointLights;        /* the lamps of the levels light their surroundings per pixel (0: off) */
    float pointLightRange;  /* a light's reach in metres (the falloff ends there) */
    float pointLightGain;   /* its strength */
    float pointLightFlicker;    /* 0 .. 1: how much a flame's light flickers */
    /* Texture depth (src\modern\texdepth.c, d3d8emu.c; added 2026-11-17, not in the original; every key off by
     * default: with all of them off nothing is generated, compiled or bound and the picture is the one before) */
    int normalMaps;         /* 1: a normal map derived from each model texture perturbs the lighting per pixel */
    float normalStrength;   /* 0 .. 4: its strength (1 default) */
    float tyreNormalStrength;   /* 0 .. 4: the strength on the cars' tyre / wheel textures (2 default) */
    int detailTexture;      /* 1: a fine procedural noise on the level's surfaces near the camera */
    float detailStrength;   /* 0 .. 1: its contrast (0.25 default) */
    int specular;           /* 1: a specular highlight from a gloss guessed from each texture */
    float specularStrength; /* 0 .. 4 (1 default) */
    int parallax;           /* 1: parallax occlusion mapping on the ground / track textures near the camera */
    float parallaxScale;    /* 0.005 .. 0.2: the relief's depth in metres (0.02 default) */
    /* Mods (src\modern\modfs.c, docs\MODDING.md) */
    int mods;               /* 1: the mods folder next to the exe is read; 0: the game's files only (the original) */
    char modOrder[4096];    /* comma-separated mod names, the list's top first: the first wins (the rest by name
                             * below them) */
    char modsDisabled[4096];    /* comma-separated mod names that are not loaded */
    int modsMenu;           /* 1: the main menu's "Demo play" item is the Mods screen (src\game\menumods.c); 0: the
                             * original's item */
    int modGarage;          /* 1: the mods' cars / bodies with a price are bought and tuned in the garage (Lua API
                             * 1.15, src\modern\modcars.c; their purchases in Saves\ModCars); 0: free with their car */
    /* Lua scripts of the mods (src\modern\luamod.c, docs\modding\LUA_SCRIPTING.en.md; added 2026-11-15) */
    int luaScripts;         /* 1: the enabled mods' *.lua files run in a sandbox; 0: no script is read */
    int luaBudget;          /* the Lua instructions one event call may run before it is aborted */
    int carDetail;          /* 1: the cars' simple models (LOD2 / LOD3) five times as far away (carenv.c) */
#ifdef RC_NATIVE_RENDER     /* (native renderer only for now) */
    int propShadows;        /* 1: the level's standing objects cast realtime shadows (src\native\npropshadow.c) */
    int menu3d;             /* 0 (default, never written to the ini): 1 = a mod's script may show a 3D scene behind the menus (Lua API 1.27
                             * rc.menu3d, src\modern\menu3d.c); 0: never (the original menus whatever the mods ask) */
    int hotReload;          /* -1 auto (default: with -dev), 1 always, 0 never: the folder mods' changed files picked
                             * up while the game runs (src\modern\hotreload.c) */
    /* the material system and the depth effects ([Graphics], each 0 by default, 2026-12-28;
     * research\reimpl\material_system.md) */
    int materials;          /* 1: the textures' relief from materials (src\modern\material.c) instead of every 3D
                             * texture's derived one; needs a texture depth key (NormalMaps / Parallax / Specular) */
    int detailLayers;       /* 1: the procedural detail layers (pebbles, grains ..); needs Materials */
    int depthTracks;        /* 1: 3D ruts in the deformable surfaces' tyre traces; needs Materials */
    int depthParticles;     /* 1: soft, lit exhaust smoke and wheel dust */
    int depthClouds;        /* 1: volumetric clouds over the sky dome */
    int atmosphere;         /* 1: the air over the distant land (natmo.c airPass) */
    int sky;                /* 1: the present sky refined: a smooth filter, dithered, a round sun (natmo.c) */
    int grass;              /* 1: 3D grass on the grass materials; needs Materials */
    int foliage;            /* 1: fuller foliage (coverage-keeping mips, crown light, wind); needs Materials */
    int gi;                 /* 1: one bounce of the sun's light (screen space) */
    int volumetrics;        /* 1: sun shafts through fog / haze (needs Shadows=realtime) */
    int lampLights;         /* 1: every lamp of the levels casts light */
    int smoothGeometry;     /* 1: the wheels' tyres made truly round (nsmooth.c); nothing else is changed */
    int trackDirt;          /* 1: the wheels carry sand and mud onto hard ground (cartrace.c dirtCarry) */
    int groundBlend;        /* 1: the foot of rocks and ramps runs into the loose ground (ngndblend.c) */
    int depthGrids;         /* 1: lattices, wire fences, railings, grates with real thickness (ngrid.c) */
    int fur3d;              /* 1: the dog's coat as real hair (nfur.c) */
    int footIk;             /* 1: the feet of people and dogs follow the ground (nfootik.c) */
    int depthDirt;          /* 1: the dirt on the cars with a thickness and a relief (ndirt.c) */
    int subsurface;         /* 1: light in and through skin, fur, cloth, paper, balls (nsss.c) */
    int wetness;            /* = rain3d: wet, glossy surfaces and puddles in rain / storm; needs Materials */
    int rain3d;             /* 1: the rain's drops in the whole space, impacts by the surface (nrain.c) */
    int carWater;           /* 1: water that stands or runs on the car bodies by their slope (nrain.c) */
    int snow3d;             /* 1: the snow falls in the world and gathers on the cars (nrain.c, nsnowcar.h) */
#endif
    /* Gamepads (src\modern\gamepad.c, src\core\gminput.c) */
    int gamepad;            /* 1: XInput, DualShock 4, DualSense pads (hot-plug, menus); 0: DirectInput only */
    float gamepadDeadzone;  /* < 0: the original's Input/Joy1DZone (the pause menu's slider); 0 .. 0.9 of the axis */
    int gamepadMap;         /* 1 (default): the pad's default bindings when the player's map has no joystick key */
    float rumble;           /* 0 .. 1: the motors' strength (0: none) */
    float rumbleWater;      /* 0 .. 1: the water's part of it (the drag in water, the splash), times rumble */
    int adaptiveTriggers;   /* DualSense: resistance on R2 (throttle) and L2 (brake) in a race */
    int padSpeaker;         /* 1: the sounds of what the car hits also from the Sony pad's speaker (USB only) */
    float padSpeakerVolume; /* 0 .. 1: times the effects' volume */
    int padHaptics;         /* 1: the shots also on the DualSense's voice coils (Bluetooth report 0x32, USB ch. 3 / 4) */
    float padHapticsVolume; /* 0 .. 1 */
    float hapticsRoad;      /* 0 .. 1: the ground and the slides in the haptics (and their share of the motors) */
    float hapticsEngine;    /* 0 .. 1: the engine and the booster in the haptics */
    float hapticsMenu;      /* 0 .. 1 the menus' moves, accept, back, .. in the pad (1 as tuned, 0 off) */
    int triggerWheels;      /* the front wheels on the gas's trigger: 0 not, 1 single pulses (bumps, a slip), 2 all the time */
    float triggerStrength;  /* 0 .. 1: the adaptive triggers' force */
    int countdownRumble;    /* 1: a pulse on the pads at the race's countdown 3, 2, 1 and GO */
    int netRaceMessages;    /* 1: the race's chat lines (laps, finish, resets, hits) also in the network race (chat.c chatGate) */
    int boostNeedsThrottle; /* 1 (default): the booster fires only with a real throttle and no Brake / Back held */
    int crocoCatch;         /* 1 (default): a Dog-class crocodile (prototype Croco*) catches a player's car (dog.c) */
    int knightAI;           /* 1 (default): a Dog-class knight (prototype Knight*, script section "Knight") runs the
                             * PS2 knight's own logic (dog.c KnightAI); 0: the dog's */
    int engineFollowsThrottle;  /* 1 (default): with a partly pressed analogue throttle the engine sound keeps to the
                                 * car's speed, no wheel-spin howl (carsnd.c); 0: the original's full-throttle sound */
    int resetReleasesGrab;  /* 1 (default): a reset takes the car out of a walker's hand (the camera stays sane) */
    int startSettleFix;     /* 1 (default): the start's settling keeps the car's place and heading (no drift) */
    int waitingForPlayers;  /* 1 (default): a chat line "Waiting for players... k/n: <names>" at the network start
                             * until every player's level is loaded (race.c); 0 none */
    int grabCameraFollows;  /* 1 (default): the normal follow camera while a walker holds / throws the car */
    int lightBar;           /* LIGHTBAR_*: DualSense / DualShock 4 light bar: off, by the player's place, or the race's
                             * GPS arrow colour while racing (the place otherwise) */
    int splitPads;          /* split screen (modes 9 / 10): a player's joystick bindings answer only the player's own
                             * device (pad slot 0 / 1, Input/Joy1Name / Joy2Name); 0: the original (every joystick
                             * that is on drives both players' joystick bindings); = splitInput != SPLITIN_ORIGINAL */
    int splitInput;         /* SPLITIN_*: [Controls] SplitInput, who drives with what in the split screen */
    /* PadCamera (src\modern\padcam.c; added 2026-11-15) */
    int padCamera;          /* 1: the pad's right stick orbits the race camera about the car, R3 looks back */
    float padCameraSpeed;   /* 0.1 .. 5: how fast the camera follows the stick (1 = a time constant of 0.08 s) */
    int padCameraInvertY;   /* 0: stick up = the camera lower (looking up), 1: stick up = the camera higher */
    float padCameraReturn;  /* 0 .. 5 s: the time to swing back behind the car after the stick is let go */
    float padCameraYaw;     /* 30 .. 180 degrees about the car at full sideways deflection */
    int vrPadCamera;        /* VR: 0 (default) the stick orbit off (the head looks around), 1 on */
    /* MouseCamera (src\modern\padcam.c; added 2026-11-15) */
    int mouseCamera;        /* 1: in a race the mouse orbits the race camera about the car (player 1's view) */
    float mouseCameraSens;  /* 0.1 .. 10: degrees per mouse count x 0.15 (1 = default) */
    int mouseCameraInvertY; /* 0: mouse forward = the camera lower (looks up, like the stick), 1: the other way */
    float mouseCameraReturnDelay;   /* 0 .. 10 s without mouse motion before the camera swings back */
    /* PauseFreeze (added 2026-11-15) */
    int pauseFreeze;        /* 1: everything of the race stands while the gmp is idle (pause menu, quick pause), also
                             * what the original keeps animating there (HUD timers, the checkpoint markers' blink, the
                             * chat's ages); 0: the original */
    /* VR through OpenXR (src\modern\vr.c, include\vr.h; added 2026-11-15) */
    int vr;                 /* 1: [VR] Vr=1 or the command line's -vr; 0: the desktop only (no OpenXR call) */
    int vrHud;              /* VRHUD_CAMERA (the HUD head-locked) | VRHUD_CAR (a panel over the car), vr.h */
    int vrFov;              /* 30 .. 100: the share of the headset's field of view that is drawn (percent) */
    /* Discord Rich Presence (src\modern\discord.c, include\discord.h; added 2026-11-15) */
    int discord;            /* 1: the presence through the Discord client's local pipe; 0: no pipe is touched */
    char discordAppId[32];  /* the Discord application's id (the user's own application by default) */
    int discordLang;        /* DCLANG_*: the presence's texts (DCLANG_AUTO: the game's language) */
    /* Language (lang.c crsLoadLanguage; added 2026-11-15) */
    char language[32];      /* the game table's name ("English" ..); "" = auto: the registry's choice (the original) */
    /* UiScale=auto (added 2026-11-15) */
    int uiScaleAuto;        /* 1: uiScale = min(w / 1280, h / 720) of the 2D render size (modernUiScaleUpdate) */
    /* internal (src\modern\placeholder.c; not documented in the ini): Placeholders=0, read only, not written */
    int noPlaceholders;     /* 1: a file that exists nowhere fails as in the original; 0 (default): a stand-in */
    /* Renderer (added 2026-11-16, src\render\vk*.c) */
    int renderer;           /* RENDERER_D3D11 (default) | RENDERER_VULKAN: the backend under d3d8emu.c's interface */
    /* [Vulkan] section (added 2026-11-17, src\render\vkrender.c) */
    char vkDevice[64];      /* "" = auto (discrete GPU first) | a part of the GPU's name, e.g. "RTX" or "Radeon" */
    int vkPresent;          /* VKPRESENT_*: the swapchain's present mode (AUTO: FIFO with VSync, else MAILBOX / IMMEDIATE) */
    int vkValidation;       /* 1: VK_LAYER_KHRONOS_validation when installed (messages to the log); 0 (default) */
    /* [Restored] section (added 2026-11-17): cut content of the original brought back (research\CUT_CONTENT.md) */
    int tunnelReverb;       /* TunnelReverb: 1 (default) the player cars' sound channels take the tunnel reverb (B2:
                             * as if their SNCH had flag 0x10; faded in / out); 0: the original data (never heard) */
    int visualOptions;      /* VisualOptions: 1 (default) the Options screen's "Visual options" page (B5: a toggle
                             * per VIDEO_* switch); 0: the original Options screen */
    int showVersion;        /* [General] ShowVersion: 1 (default, added 2026-11-21) RcCarsRe's version faint at the
                             * menus' bottom left (gmrdlg.c); 0: the original (none) */
    /* Weather (src\modern\weather.c; added 2026-12-03) */
    int weather;            /* Weather: 1 (default) the Quick race page's Weather row (Default and the mods' weathers); 0: the
                             * original page, always dry */
    int weatherNpcs;        /* WeatherNpcs: 0 (default) no people or animals in rain and storm; 1: they stay */
    int weatherGrip;        /* WeatherGrip: 1 (default) the tyres grip less in rain (x 0.85) and storm (x 0.8); 0 */
    int lampShadows;        /* LampShadows (2026-12-04): 1 (default) the night's / storm's head lamps of the two cars
                             * nearest to the camera cast shadows (needs Shadows=realtime); 0: no lamp shadows */
    int texThreads;         /* [Graphics] TexThreads (added 2026-12-03, src\modern\texpar.c): 0 = auto (default, every
                             * logical processor) the mods' textures decoded on that many threads at a map's load;
                             * 1 = the original serial loading; 2 .. 65 a fixed count */
    int uiAspectFix;        /* 1: centred 4:3 UI canvas, 0: stretch UI over the full render area */
    float uiEdgeAspect;     /* 0: auto (physical aspect); otherwise cap edge-anchored menus, shot strips and race HUD */
    int menuFps;        /* (2027-01-02) MenuFpsLimit: the menus' and the pause's frames per second, 0 as in the race */
} MODERN;

enum { VKPRESENT_AUTO, VKPRESENT_FIFO, VKPRESENT_MAILBOX, VKPRESENT_IMMEDIATE };

/* RcCarsRe.ini sections (added 2026-11-17): the options once all under [Modern] are split into [Graphics], [Fixes]
 * and the renderers' own sections ([Vulkan]); the rest stays in [Modern]. Reading a key by its old
 * section "Modern" finds it in its new section; a value still under [Modern] (an older ini) is moved there once. */
const char *modernIniSection(const char *key);
unsigned modernIniGet(const char *key, const char *def, char *out, unsigned size, const char *path);
int modernIniPut(const char *key, const char *value, const char *path);

enum { RENDERER_D3D11, RENDERER_VULKAN };

enum { SPLITIN_ORIGINAL, SPLITIN_KBPAD, SPLITIN_PADPAD };
enum { LIGHTBAR_OFF, LIGHTBAR_PLACE, LIGHTBAR_GPS };   /* [Controls] LightBar 0 / off, 1 / place, gps */

enum { DCLANG_AUTO, DCLANG_ENGLISH, DCLANG_HUNGARIAN, DCLANG_RUSSIAN, DCLANG_POLISH };

enum { SHADOWS_ORIGINAL, SHADOWS_OFF, SHADOWS_REALTIME };
enum { SHADOWCAST_ALL, SHADOWCAST_DYNAMIC };
enum { REFL_ORIGINAL, REFL_REALTIME, REFL_OFF };

#define SHADOW_CASCADES_MAX 4

#define FPS_ORIGINAL (-1)
#define FPS_NOLIMIT 0

extern MODERN g_modern;

void modernLoad(void);
int modernScale(HWND hwnd, int pixels);
int modernBorderless(void);
void modernMonitorRect(RECT *r);
void modernFitAspect(const RECT *area, int w, int h, RECT *out);
/* UiScale=auto: g_modern.uiScale from the logical UI canvas (nothing with a fixed UiScale) */
void modernUiScaleUpdate(int w, int h);
/* 1 when the menus keep the original's sizes: a fixed UiScale of 1 (auto never, even where its factor is 1) */
int modernUiOriginal(void);
/* HudScale: the 2D output between the two calls is scaled about the anchor (in fractions of the screen) */
void hudScaleBegin(float anchorX, float anchorY);
void hudScaleEnd(void);
/* HudScale for a pixel rectangle x, y, w, h (the 3D arrow's viewport) */
void hudScaleRect(float anchorX, float anchorY, float *x, float *y, float *w, float *h);
/* PauseFreeze: 1 while the race is paused and PauseFreeze is on (the gmp idle: the pause menu, the quick pause) */
int modernPaused(void);
/* SplitInput: the pad slot of a player (split screen kbpad: player 1 slot 1, player 2 slot 0; else the player) */
int modernPadSlot(int player);
/* the frame's dt, or 0 while modernPaused (for what the original advances under the pause) */
float modernGameDt(void);
/* the modern effects' one clock in seconds (water fx, reflections, point lights, rumble): advanced by the frame's dt
 * once a frame (modernClockTick from gmFrameTick), standing while the gmp is idle (whatever PauseFreeze says: these
 * effects are not in the original) */
double modernClock(void);
void modernClockTick(void);
/* the Mods screen's Apply (src\game\menumods.c): [Mods] Mods, ModOrder and ModsDisabled written into RcCarsRe.ini
 * (read at the next start; g_modern keeps this start's values); 1 when written */
int modernSaveMods(int mods, const char *order, const char *disabled);
void modernApplyMasterVolume(void);     /* MasterVolume onto the primary buffer (after sndInit) */
void modernSaveMasterVolume(int v);     /* the Options' Master volume slider: 0 .. 100 into RcCarsRe.ini */

#endif
