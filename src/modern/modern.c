/* Modernisation options of the rebuilt exe (not in the original). Read from RcCarsRe.ini next to the exe
 * (the sections are in src\modern\inilayout.c):
 *   DpiScale=1          window sizes follow the monitor's DPI (0 = the original pixel sizes)
 *   Display=borderless  window (the original 640 x 480 window), borderless (covers the primary monitor) or
 *                       fullscreen (the same as borderless)
 *   Width=, Height=     game resolution
 *   UiScale=auto        text (the fonts' scale factor, 1.0 in the original) and the menus' pixel-sized parts
 *                       (the message box, panels, marks, the HUD's pixel parts before HudScale) this many times
 *                       larger; a number 0.5 .. 8 is a fixed factor (1 = the original sizes); auto (the default
 *                       since 2026-11-15) = min(width / 1280, height / 720) of the logical UI canvas
 *   UiAspectFix=1       keep menus and UI in a centred 4:3 canvas; edge-anchored race HUD parts move to the virtual
 *                       edges selected by UiEdgeAspect; 0 = stretch the interface to the whole picture
 *   UiEdgeAspect=auto   maximum aspect ratio used to spread edge-anchored menus, screenshot strips and race HUD: auto, 4:3, 16:9,
 *                       21:9 or 32:9 (a fixed ratio also keeps ultrawide layouts from spreading too far)
 *   TexQual=0           the texture folders' quality in place of the game's Video/VIDEO_TexQual (0 high:
 *                       Textures.1 first, 1 medium, 2 low: Textures.3 first); -1 = the game's setting
 *   ShowFps=1           the frame rate and frame time at the top right (0 = off, the original)
 *   ShowVersion=1       RcCarsRe's version (include\version.h) faint at the menus' bottom left (0 = off, the original)
 *   AntiAlias=msaa4     off (the original), fxaa, msaa2 or msaa4 (fewer samples when the card has not got them)
 *   FpsLimit=off        original: the original's frame timer (Video/FPS_Limit 70 asks for Sleep(14), which the
 *                       15.6 ms Windows timer makes about 64 fps, frame time in whole ms); off: no cap; a number:
 *                       that many frames per second, paced by a high-resolution timer. Not original: the frame
 *                       time is measured to the microsecond (QueryPerformanceCounter) and kept as a float, with
 *                       the original's 51 % / 49 % smoothing and [0.0001, 0.2] s clamp.
 *   VSync=on            on / off: the swap waits for the monitor or not; game: the game's VIDEO_VSync
 *   HdFont=Impact       the regular menu letters (Smash20) drawn from this installed TrueType family into pages
 *                       K times larger; off: the original pixel pages
 *   HdFontBold=         the bold menu letters (Smash26); an installed TrueType family, empty = HdFont; off = original
 *                       pixel pages (src\modern\hdfont.c); both keep the original glyph boxes and shadows
 *   HorPlus=1           the race views' field of view: 1 keeps the vertical angle of the original's picture (80
 *                       degrees wide at 4:3, 64.4 degrees high) and lets the width follow the view's shape; 0: the
 *                       original, the 4:3 picture stretched over the view whatever its shape (src\game\carcam.c)
 *   HideConstr=1        level data correction: an untextured environment mesh named CONSTR* that lacks the CONSTR
 *                       flag (beach_1 `CONSTR_1224`, the white box at the pier's corner) is hidden like the flagged
 *                       hulls; 0: drawn as the original's code draws it (src\r3d\scene.c convertEnvChild)
 *   GaugeFix=1          the dials' needles (src\game\cockpit.c dialNeedle) are turned in the dial's own shape, so
 *                       they stay on the ring when the dial is not square on the screen (any picture that is not
 *                       4:3); 0: the original, a needle turned on a circle of the dial's height in pixels
 *   AlphaCutout=1       the blended objects that write no depth (blend mode 2: foliage, trunks, fences ..) are drawn
 *                       in two rounds (src\render\drv3d.c objDraw): the texels of alpha >= 0xc0 first, with z
 *                       writes, then the softer ones blended as before, so a solid part hides what is behind it even
 *                       when the blend queue's order (the objects' centres, far to near) is wrong for the picture
 *                       (beach_1: the palms' trunks over their own leaves); 0: the original, one blended round
 *                       without z writes, the order alone decides
 *   AdditiveFog=1       an added object (blend mode 3: a glow on black, the extension mod's AREA51 saucer lamps) is
 *                       drawn with FOGCOLOR black (src\render\drv.c drvBlendFlags), so it fades out with the
 *                       distance; 0: the original, its black turns into the fog's colour (a hazy square)
 *   HudScale=0.8        the race HUD's size (1 = the original): every element - the place sign, the race time, the
 *                       lap sign and counter, the racer list, the map, the two dials, the 3D arrow with its
 *                       brackets and pointers, the chat lines, the message pictures - is drawn scaled about its own
 *                       screen anchor (its corner / edge of the screen; the messages about their own centre), with
 *                       its texts, so it stays attached there (hudScaleBegin / hudScaleEnd below around each
 *                       element's draw in src\game\cockpit.c, maprace.c, chat.c; the transform is in
 *                       src\render\rend.c rendPoly / rendLine). 0.25 .. 2. Menus and the results are not scaled.
 *   Shadows=original    original: the original's shadows (the blob projected under the local players' cars,
 *                       src\render\shd.c); off: none; realtime: a shadow map of the dynamic objects (every car,
 *                       stones, people, seagulls, crabs, antennas) in place of the blob (src\modern\rtshadow.c,
 *                       research\graphics\shadows.md section 9), with
 *     ShadowMapSize=4096    a cascade's side in texels (256 .. 8192; at most 4096 with more than one cascade:
 *                           a 4096 layer takes 64 MB of video memory, an 8192 one 256 MB)
 *     ShadowRange=30        how far the shadow reaches, in metres: with cascades the view depth that the last
 *                           cascade ends at; with one, the side of the square around the view's near part
 *     ShadowCascades=3      1 .. 4 shadow maps (cascades), each finer near the camera: the view depth up to
 *                           ShadowRange split between them, each slice's bounding sphere in its square; 1 = the
 *                           single map of the first version (added 2026-11-14, the jagged shadow next to the car)
 *     ShadowSplit=0.9       0 .. 1, where the cascades split: the weight of the logarithmic split (more of the map
 *                           near the camera) against the even split
 *     ShadowAzimuth=0, ShadowElevation=75   where the light comes from, in degrees (the fallback: the car
 *                           light's CarLight AngleAzimuth / AngleElevation; azimuth turns from +Z towards +X)
 *     ShadowDir=fixed       marker: the direction from the level's SUN_AF marker (the lens flare's sun) instead
 *     ShadowAmbient=auto    the light left in a shadow, 0 .. 1; auto: measured from the level's light maps
 *     ShadowBias=2          the depth compare's constant bias in millimetres at the single map's texel
 *                           (ShadowRange / ShadowMapSize), scaled with each cascade's texel size; the taps also
 *                           follow the receiver's plane, so this only covers the depth map's own steps
 *     ShadowSoft=0.3        the edge's softness: the filter's radius in centimetres (16 compared taps on a disc;
 *                           the same in every cascade, but at least a texel of the cascade: 0 = the smallest).
 *                           Until 2026-11-14 the unit was the old 3 x 3 filter's tap spacing in map texels: on the
 *                           first start with ShadowCascades (that key missing) an old value is replaced by 0.3
 *     ShadowSelf=1          the instances (cars, people, animals, stones ..) under the realtime shadow: 1 = their
 *                           own shadow soft and clean (occluders nearer than 0.12 x their bounding radius along
 *                           the light ignored, a filter radius of 0.04 x it, the map looked up off the surface
 *                           along the vertex normal where they have normals, their light map tint counted as baked
 *                           light like the level's light maps, src\render\drv3d.c shadowReceive); 0 = no realtime
 *                           shadow on them at all (the level still receives); added 2026-11-15 (the user: hard,
 *                           blocky dark patches on a standing man)
 *     ShadowCasters=all     what casts the realtime shadow: all = the level's static meshes too (walls, roofs, the
 *                           pier, rocks, tunnels block the light; added 2026-11-15, the user: the shadow went
 *                           through the walls); dynamic = only the cars, characters, animals, stones (the first
 *                           version)
 *   SSAO=1              screen-space ambient occlusion (2026-11-15, the user's wish; d3d8emu.c): after the opaque
 *                       level and objects, before the blended queue, the water, particles and the HUD, a half
 *                       resolution horizon-based estimate from the scene depth with a depth-aware blur darkens
 *                       creases and contacts; weaker on light-mapped surfaces (their maps already hold baked
 *                       occlusion), faded with the fog; 0 = off (the original's picture), with
 *     SsaoRadius=0.25       the sampling radius in metres (0.05 .. 2; the cars are small)
 *     SsaoStrength=0.8      how dark the occlusion gets (0 .. 2)
 *   LmTint=1            the original's light map tint of the dynamic objects (src\game\lmtint.c); 0 leaves it
 *                       out, to compare with the frames before it existed
 *   CreatureShadows=1   with Shadows=original the living things (walkers, guards, dogs, seagulls, crabs, spiders -
 *                       the PS2 bugs and animals too) get a round soft blob under them (the game's spot texture
 *                       shex_wht), as the cars their blob (src\modern\npcshadow.c); 0 = none, the original (with
 *                       Shadows=realtime they are casters of the shadow map either way)
 *   Reflections=original   what the shiny parts reflect (src\modern\reflect.c): original: the original's fixed
 *                       cube `cubemap_racer` on every environment mapped part (car paint, chrome, upgrades, the
 *                       sea's faces that have it); realtime: the player's car (in the split screen each player's)
 *                       reflects a cube drawn around it every frame (the level, the other cars, stones, people, animals, road cars, guards, the sea; not its
 *                       own body, no particles / HUD), with the original's strengths (CarEnvMap sliders x the light
 *                       value) and blends (the near AI cars too, ReflectAiCars); off: no environment layer at all
 *     ReflectCubeSize=256   the realtime cube's face in texels (64 .. 1024)
 *     ReflectCubeRate=2     faces drawn again per frame, round robin (1 .. 6; all six on the first frame)
 *     ReflectAiCars=3       the nearest AI cars (0 .. 5) near enough to the camera for their reflection to show
 *                           (0x507d10's LOD fade) get a cube of their own (128 texels, one face a frame); the others
 *                           and ReflectAiCars=0 keep the original's cube
 *     ReflectWater=0.5      the sea's planar reflection's resolution as a fraction of the screen (0 = none,
 *                           0.1 .. 1); only with Reflections=realtime and WaterFx=1
 *     WaterFx=1             the water pass over the original's sea (with Reflections=realtime): the mirrored scene
 *                           with a fresnel term, ripples, the ground seen through shallow water and a soft shore
 *                           line; 0: only the original's sea
 *   PointLights=1       experimental (2026-11-15, a test): 1 = the levels' lamps (beach_3's / country_1 .. 3's oil
 *                       lanterns, beach_2's bulbs; found by their mesh names) light the walls, the ground and the
 *                       cars around them per pixel (src\modern\ptlight.c; at most 32 per view, no shadows); 0 = off
 *                       (the picture as without the option), with
 *     PointLightRange=3     a light's reach in metres (0.5 .. 20)
 *     PointLightGain=1      its strength (0 .. 8; half of it on light-mapped surfaces)
 *     PointLightFlicker=0   0 .. 1: how much the flames flicker (the electric bulbs a tenth of it)
 *   NormalMaps=0, DetailTexture=0, Specular=0, Parallax=0   texture depth (2026-11-17, the user's wish;
 *                       src\modern\texdepth.c, research\reimpl\texture_depth.md): normal maps derived from the 3D
 *                       textures, a fine detail grain near the camera, a guessed gloss's highlight, parallax occlusion
 *                       on the ground; each 1 = on, all off by default (then nothing is made, compiled or bound), with
 *     NormalStrength=1, TyreNormalStrength=2 (0 .. 4), DetailStrength=0.25 (0 .. 1), SpecularStrength=1 (0 .. 4),
 *     ParallaxScale=0.02    (0.005 .. 0.2 m)
 *   Mods=1             the mods next to the exe (mods\<name>\ folders, mods\<name>.zip archives) replace the game's
 *                       files of the same relative path for every reader (src\modern\modfs.c, docs\MODDING.md); 0: the
 *                       game's files only, the original. ModOrder= (optional) the load order as a list whose first
 *                       name wins every conflict (2026-11-15; before: a later name won), the mods it does not name
 *                       below them by name; ModsDisabled= (optional) names not loaded. The main menu's Mods screen
 *                       (src\game\menumods.c) writes the three keys (modernSaveMods)
 *   ModsMenu=1          the main menu's "Demo play" item (0x2723 / 0x649, its demo is not rebuilt) opens the Mods
 *                       screen instead, labelled "Mods" in the game's language; 0: the original's item
 *   ModGarage=1         (added 2026-11-21, Lua API 1.15) the mods' cars and bodies registered with a price are sold,
 *                       tuned and owned in the garage like the game's cars (src\modern\modcars.c); what a profile
 *                       bought of them is kept in <Saves>\ModCars\<profile>.ini, never in the .scp; 0: every added
 *                       car / body comes free with its base car, as before
 *   MouseCamera=1       (added 2026-11-15) in a race the mouse orbits player 1's camera about the car like the pad's
 *                       right stick (src\modern\padcam.c): raw mouse input, the cursor hidden and kept in the window
 *                       while the race view is in front (not in the pause menu, the results page, VR, scripted
 *                       cameras); MouseCameraSensitivity=1 (0.1 .. 10), MouseCameraInvertY=0, MouseCameraReturnDelay=1
 *                       (s without motion before the camera swings back, at PadCameraReturn's speed); 0: off
 *   PauseFreeze=1       while the race is paused (the gmp idle) what the original keeps moving there stands too: the
 *                       cockpit's timers and racer list blink, the checkpoint markers' blink (and the map's), the
 *                       chat lines' ages (modernPaused / modernGameDt); 0: the original. The modern effects' own clock
 *                       (modernClock: water fx, reflections, point lights, rumble) stands while the gmp is idle anyway
 *   Vr=0                1 = VR through OpenXR (src\modern\vr.c; also the command line's -vr): the race in stereo from
 *                       the race camera's point with the head's pose on top, the menus on a virtual screen, the
 *                       desktop window a mirror; no runtime / headset: a log line and the desktop. 0 = no OpenXR call
 *                       at all (openxr_loader.dll is delay-loaded and never touched), with
 *     VrHud=camera          the race HUD head-locked (a quad 1.8 m ahead, 75 % of the view wide) | car: a panel
 *     VrFov=100             30 .. 100: the share of the headset's field of view drawn (a soft dark edge below 100)
 *     VrPadCamera=0         1 = PadCamera's stick orbit in VR too (0: off there, the head looks around)
 *   PadCamera=1         the pad's right stick orbits the race camera about the car, R3 held looks back
 *                       (src\modern\padcam.c; added 2026-11-15, the user's wish); 0: the original follow camera
 *                       exactly, with
 *     PadCameraSpeed=1      0.1 .. 5: how fast the camera follows the stick
 *     PadCameraInvertY=0    0: stick up = the camera lower (looking up) | 1: stick up = the camera higher
 *     PadCameraReturn=0.6   0 .. 5 s: the swing back behind the car after the stick is let go (0: at once)
 *     PadCameraYaw=180      30 .. 180 degrees about the car at full sideways deflection (180: its front)
 *   SplitInput=kbpad    the split screen (modes 9 / 10; src\core\gminput.c; added 2026-11-15, it replaces the
 *                       earlier SplitPads=1 / 0): kbpad = player 1 the keyboard (player 1's layout, every key) and the
 *                       mouse camera, and the second pad (slot 1) too; player 2 the first pad (slot 0) and no key;
 *                       padpad = pad slot 0 player 1, slot 1 player 2, the keyboard to whoever drives with it (the
 *                       former SplitPads=1); two keyboards: one each. Hidden value original = every joystick and the
 *                       whole keyboard reach both players' maps (the original). A DirectInput joystick answers its
 *                       Joy1Name / Joy2Name player in kbpad / padpad.
 *   Renderer=d3d11     (added 2026-11-16) the renderer backend under d3d8emu.c: d3d11 (default), vulkan (Vulkan 1.3,
 *                       src\render\vkrender.c); vulkan falls back to d3d11 when it cannot start and with Vr=1 (VR
 *                       is Direct3D 11 only), with a log line. (A Direct3D 12 backend with ray tracing existed
 *                       2026-11-17 .. 18 and was removed at the user's decision - slower, not better looking, too
 *                       many faults; _re\backup\2026-11-18_dx12_raytracing_removed. Renderer=d3d12 in an ini reads
 *                       as d3d11, with a log line.) Test aid: RCCARSRE_RENDERER overrides it for one run
 *   Discord=1          Discord Rich Presence through the Discord client's local pipe (src\modern\discord.c; added
 *                       2026-11-15): the menus, the race's mode, track, lap and place, paused, the results; 0 = no pipe
 *                       is touched, with
 *     DiscordAppId=1571370043525038261   the Discord application (the user's own, with the track pictures)
 *     DiscordLanguage=auto  the presence's texts: auto = the game's language, english, hungarian, russian, polish
 *   Language=english    the game's language table (Language\Game\<name>.tbl, lang.c crsLoadLanguage; added
 *                       2026-11-15, the user's wish): english, hungarian, russian (or another installed table's name);
 *                       auto = the registry's choice HKCU\Software\CREAT Studio\SmashCars\Language, the original.
 *                       Nothing is written back (neither the registry nor RCCars.crs)
 * On the first start (no Display key) the primary monitor's resolution is taken, the display mode is set to
 * borderless and both are written to the file. Every option has a value that gives the original behaviour for
 * comparisons (DpiScale=0, Display=window, UiScale=1, TexQual=-1, ShowFps=0, AntiAlias=off, FpsLimit=original,
 * VSync=game, HdFont=off, HorPlus=0, HideConstr=0, GaugeFix=0, AlphaCutout=0, HudScale=1, Reflections=original).
 * Command line (gminit.c parseCmdLine): -mute: no sound at all (2026-11-18, for test runs); -novid skips the intro videos and goes straight to the main menu (the
 * original only has the AutoRunIntro=0 setting, and -dev, which skips the main menu too). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "gmp.h"
#include "modern.h"
#include "inilayout.h"
#include "snd.h"
#include "rend.h"
#include "rhw.h"
#include "gminput.h"
#include "font.h"
#include "gamefont.h"

/* (positional up to vsync: dpiScale, display, width, height, uiScale, texQual, showFps, antiAlias, noVideo, mute,
 * fpsLimit, vsync. The `mute` field was added on 2026-11-18 without its 0 here, so it took FPS_ORIGINAL's -1 and
 * every run was silent, with or without -mute: the user had no sound at all.) */
MODERN g_modern = {1, DISPLAY_WINDOW, 640, 480, 1.0f, -1, 0, AA_OFF, 0, 0, FPS_ORIGINAL, -1};

static const char *const s_displayNames[] = {"window", "borderless", "fullscreen"};
static const char *const s_aaNames[] = {"off", "fxaa", "msaa2", "msaa4"};

/* rebuild only, a test aid (default off): RCCARSRE_INI="Key=value;Key=value" gives those [Modern] keys for this run
 * (in place of the file's; a key given here is never written to the file), so a renderer comparison can switch
 * options without touching RcCarsRe.ini. RCCARSRE_RENDERER=<d3d11|vulkan> is the same for Renderer. */
static int iniOverride(const char *key, char *out, DWORD n)
{
    const char *e = getenv("RCCARSRE_INI"), *p;
    size_t kl = strlen(key);
    if (!_stricmp(key, "Renderer") && getenv("RCCARSRE_RENDERER") && getenv("RCCARSRE_RENDERER")[0]) {
        lstrcpynA(out, getenv("RCCARSRE_RENDERER"), (int)n);
        return 1;
    }
    for (p = e; p && *p;) {
        const char *end = strchr(p, ';'), *eq = strchr(p, '=');
        if (!end)
            end = p + strlen(p);
        if (eq && eq < end && (size_t)(eq - p) == kl && !_strnicmp(p, key, kl)) {
            size_t vl = (size_t)(end - eq - 1);
            if (vl >= n)
                vl = n - 1;
            memcpy(out, eq + 1, vl);
            out[vl] = 0;
            return 1;
        }
        p = *end ? end + 1 : end;
    }
    return 0;
}

/* the section of a key (the table is in inilayout.c since 2026-12-29); a key that is not listed stays in [Modern] */
const char *modernIniSection(const char *key)
{
    return iniLayoutSection(key);
}

/* the sections older versions kept the keys in: everything was in [Modern] until 2026-11-17, the picture's keys in
 * [Graphics] until 2026-12-29. RcCarsRe.ini itself is brought into the present layout at the start (iniLayoutUpdate);
 * this is for the instances' overlays */
static const char *const s_oldSec[] = {"Modern", "Graphics"};

/* a key's value from its section; one still in an older section is moved to the present one first, the value
 * unchanged */
unsigned modernIniGet(const char *key, const char *def, char *out, unsigned size, const char *path)
{
    const char *sec = modernIniSection(key);
    int i;
    for (i = 0; i < 2; i++) {
        char v[1024], cur[8];
        if (!_stricmp(sec, s_oldSec[i]))
            continue;
        platIniGetString(s_oldSec[i], key, "\x01", v, sizeof(v), path);
        if (!strcmp(v, "\x01"))
            continue;
        platIniGetString(sec, key, "\x01", cur, sizeof(cur), path);
        if (!strcmp(cur, "\x01"))           /* (a value already in the new section wins over the old one) */
            platIniWrite(sec, key, v, path);
        platIniWrite(s_oldSec[i], key, NULL, path);
    }
    return platIniGetString(sec, key, def, out, size, path);   /* (our own reader, src\plat\platini.c) */
}

int modernIniPut(const char *key, const char *value, const char *path)
{
    const char *sec = modernIniSection(key);
    int i;
    if (value && !iniLayoutWritten(key))    /* (an option of the other renderer: never added to the file) */
        return 1;
    for (i = 0; i < 2; i++) {
        char v[8];
        if (!_stricmp(sec, s_oldSec[i]))
            continue;
        platIniGetString(s_oldSec[i], key, "\x01", v, sizeof(v), path);
        if (strcmp(v, "\x01"))
            platIniWrite(s_oldSec[i], key, NULL, path);
    }
    return platIniWrite(sec, key, value, path);
}

static DWORD modernIniStr(LPCSTR sec, LPCSTR key, LPCSTR def, LPSTR out, DWORD n, LPCSTR path)
{
    if (n && sec && key && !_stricmp(sec, "Modern") && iniOverride(key, out, n))
        return (DWORD)strlen(out);
    if (sec && key && !_stricmp(sec, "Modern"))
        return modernIniGet(key, def, out, n, path);
    return platIniGetString(sec, key, def, out, n, path);
}

static UINT modernIniInt(LPCSTR sec, LPCSTR key, INT def, LPCSTR path)
{
    char v[64];
    if (sec && key && !_stricmp(sec, "Modern") && iniOverride(key, v, sizeof(v)))
        return (UINT)atoi(v);
    if (sec && key && !_stricmp(sec, "Modern")) {
        modernIniGet(key, "", v, sizeof(v), path);    /* (moves an old [Modern] value first) */
        sec = modernIniSection(key);
    }
    return platIniGetInt(sec, key, def, path);
}

static int modernIniWrite(const char *sec, const char *key, const char *value, const char *path)
{
    if (sec && key && !_stricmp(sec, "Modern"))
        return modernIniPut(key, value, path);
    if (key && value && !iniLayoutWritten(key))
        return 1;
    return platIniWrite(sec, key, value, path);
}

#define GetPrivateProfileStringA modernIniStr
#define GetPrivateProfileIntA modernIniInt
#define platIniWrite modernIniWrite

/* the whole primary monitor, in physical pixels (the exe is per-monitor DPI aware) */
void modernMonitorRect(RECT *r)
{
    int left, top, right, bottom;
    platMonitorRect(&left, &top, &right, &bottom);  /* (GetMonitorInfoA of the primary monitor, platsys_win32.c) */
    r->left = left, r->top = top, r->right = right, r->bottom = bottom;
}

/* a numeric key of [Graphics] (through the [Modern] name): written with def when missing; a value outside lo .. hi
 * (or not a number) gives bad */
static float iniKeyFloat(const char *path, const char *key, const char *def, float lo, float hi, float bad)
{
    char v[32];
    float f;
    GetPrivateProfileStringA("Modern", key, "", v, sizeof(v), path);
    if (!v[0]) {
        lstrcpyA(v, def);
        platIniWrite("Modern", key, v, path);
    }
    f = (float)atof(v);
    return f >= lo && f <= hi ? f : bad;
}

static void writeInt(const char *path, const char *key, int v)
{
    char s[16];
    _snprintf(s, sizeof(s), "%d", v);
    s[sizeof(s) - 1] = 0;
    platIniWrite("Modern", key, s, path);
}

static int iniMissing(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f == NULL;
}

/* UiEdgeAspect: auto follows the physical display; a fixed ratio caps how far menu pieces, screenshot strips and
 * edge-anchored race HUD parts spread beyond the fitted 4:3 canvas. Values below 4:3 are treated as 4:3; numeric
 * ratios are also accepted. */
static float uiEdgeAspectValue(const char *value)
{
    float aspect;
    if (!value || !value[0] || !_stricmp(value, "auto"))
        return 0.0f;
    if (!_stricmp(value, "4:3"))
        return 4.0f / 3.0f;
    if (!_stricmp(value, "16:9"))
        return 16.0f / 9.0f;
    if (!_stricmp(value, "21:9"))
        return 21.0f / 9.0f;
    if (!_stricmp(value, "32:9"))
        return 32.0f / 9.0f;
    aspect = (float)atof(value);
    return aspect >= 1.0f && aspect <= 4.0f ? aspect : 0.0f;
}

void modernLoad(void)
{
    char path[MAX_PATH], mode[32], scale[32], *slash;
    int i, fresh;
    void *lock = iniLayoutLock();
    platExePath(path, MAX_PATH - 16);
    slash = strrchr(path, '\\');
    if (slash)
        slash[1] = 0;
    lstrcatA(path, "RcCarsRe.ini");
    fresh = iniMissing(path);
    iniLayoutUpdate(path, 0);       /* an older file into the present groups first (inilayout.c), the values as they are */
    g_modern.dpiScale = GetPrivateProfileIntA("Modern", "DpiScale", 1, path);
    GetPrivateProfileStringA("Modern", "UiScale", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added after the first release of the file: 2 (asked for 2026-10-28); auto
                                     * since 2026-11-15 (the user: at 1280 x 720 the factor 2 made the texts overlap) */
        lstrcpyA(scale, "auto");
        platIniWrite("Modern", "UiScale", scale, path);
    }
    g_modern.uiScaleAuto = !_stricmp(scale, "auto");
    if (g_modern.uiScaleAuto)
        g_modern.uiScale = 1.0f;    /* modernUiScaleUpdate sets it from the render size (r2dInit, gmrender.c) */
    else {
        g_modern.uiScale = (float)atof(scale);
        if (!(g_modern.uiScale >= 0.5f && g_modern.uiScale <= 8.0f))
            g_modern.uiScale = 1.0f;
    }
    GetPrivateProfileStringA("Modern", "UiAspectFix", "1", scale, sizeof(scale), path);
    g_modern.uiAspectFix = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "UiEdgeAspect", "auto", scale, sizeof(scale), path);
    g_modern.uiEdgeAspect = uiEdgeAspectValue(scale);
    GetPrivateProfileStringA("Modern", "TexQual", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-11: the best textures (asked for: the car looked blurry) */
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "TexQual", scale, path);
    }
    g_modern.texQual = atoi(scale);
    if (g_modern.texQual < -1 || g_modern.texQual > 2)
        g_modern.texQual = -1;
    GetPrivateProfileStringA("Modern", "TexThreads", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-12-03 (asked for: 4K mod packs loaded slowly; src\modern\texpar.c) */
        lstrcpyA(scale, "auto");
        platIniWrite("Modern", "TexThreads", scale, path);
    }
    g_modern.texThreads = _stricmp(scale, "auto") ? atoi(scale) : 0;
    if (g_modern.texThreads < 0 || g_modern.texThreads > 65)
        g_modern.texThreads = 0;    /* (out of range: auto) */
    logMsg("Modern settings: TexThreads=%s (%i logical processor(s))", scale, platCpuCount());
    GetPrivateProfileStringA("Modern", "ShowFps", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-11 (asked for) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ShowFps", scale, path);
    }
    g_modern.showFps = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "ShowVersion", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-21 (asked for: the version faint in the menus' corner) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ShowVersion", scale, path);
    }
    g_modern.showVersion = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "AntiAlias", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-11 (asked for: FXAA, MSAA 2x / 4x) */
        lstrcpyA(scale, "msaa4");
        platIniWrite("Modern", "AntiAlias", scale, path);
    }
    g_modern.antiAlias = AA_OFF;
    for (i = 0; i < 4; i++)
        if (!_stricmp(scale, s_aaNames[i]))
            g_modern.antiAlias = i;
    GetPrivateProfileStringA("Modern", "FpsLimit", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-12 (asked for: no 64 fps cap) */
        lstrcpyA(scale, "off");
        platIniWrite("Modern", "FpsLimit", scale, path);
    }
    if (!_stricmp(scale, "original"))
        g_modern.fpsLimit = FPS_ORIGINAL;
    else if (!_stricmp(scale, "off") || atoi(scale) <= 0)
        g_modern.fpsLimit = FPS_NOLIMIT;
    else
        g_modern.fpsLimit = atoi(scale) < 10 ? 10 : atoi(scale) > 1000 ? 1000 : atoi(scale);
    GetPrivateProfileStringA("Modern", "MenuFpsLimit", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "60");
        platIniWrite("Modern", "MenuFpsLimit", scale, path);
    }
    g_modern.menuFps = atoi(scale) <= 0 ? 0 : atoi(scale) < 30 ? 30 : atoi(scale) > 1000 ? 1000 : atoi(scale);
    GetPrivateProfileStringA("Modern", "VSync", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "on");
        platIniWrite("Modern", "VSync", scale, path);
    }
    g_modern.vsync = !_stricmp(scale, "game") ? -1 : (!_stricmp(scale, "on") || atoi(scale) > 0) ? 1 : 0;
    GetPrivateProfileStringA("Modern", "HdFont", "", g_modern.hdFont, sizeof(g_modern.hdFont), path);
    if (!g_modern.hdFont[0]) {      /* added 2026-11-12 (asked for: an HD version of the game's font) */
        lstrcpyA(g_modern.hdFont, "Impact");
        platIniWrite("Modern", "HdFont", g_modern.hdFont, path);
    }
    if (!_stricmp(g_modern.hdFont, "off"))
        g_modern.hdFont[0] = 0;
    /* Empty deliberately stays empty: the bold face inherits HdFont dynamically if the user later changes it. */
    GetPrivateProfileStringA("Modern", "HdFontBold", "", g_modern.hdFontBold, sizeof(g_modern.hdFontBold), path);
    GetPrivateProfileStringA("Modern", "HorPlus", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 with the original's race camera (R2) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "HorPlus", scale, path);
    }
    g_modern.horPlus = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "HideConstr", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the white box at beach_1's pier, pier_bugs.md section 3) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "HideConstr", scale, path);
    }
    g_modern.hideConstr = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "GhostFix", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the ghost race, compatibility_notes.md "the ghost car") */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "GhostFix", scale, path);
    }
    g_modern.ghostFix = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "ShotsHitObjects", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: the bullets must not pass through objects) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ShotsHitObjects", scale, path);
    }
    g_modern.shotsHitObjects = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "MuzzleFlash", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: a flash at the guns' muzzle) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "MuzzleFlash", scale, path);
    }
    g_modern.muzzleFlash = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "GuardShotSync", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: the guard fires with his gun lowered) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "GuardShotSync", scale, path);
    }
    g_modern.guardShotSync = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "GhostAlpha", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: ghost cars see-through) */
        lstrcpyA(scale, "0.4");
        platIniWrite("Modern", "GhostAlpha", scale, path);
    }
    g_modern.ghostAlpha = (float)atof(scale);
    if (!(g_modern.ghostAlpha >= 0.0f))
        g_modern.ghostAlpha = 0.4f;
    if (g_modern.ghostAlpha > 1.0f)
        g_modern.ghostAlpha = 1.0f;
    GetPrivateProfileStringA("Modern", "Anisotropy", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the ground sharp at flat angles) */
        lstrcpyA(scale, "16");
        platIniWrite("Modern", "Anisotropy", scale, path);
    }
    g_modern.anisotropy = atoi(scale) < 0 ? 0 : atoi(scale) > 16 ? 16 : atoi(scale);
    GetPrivateProfileStringA("Modern", "AiExhaust", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the user: the opponents have no exhaust smoke) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "AiExhaust", scale, path);
    }
    g_modern.aiExhaust = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "BackgroundSound", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: after Alt+Tab the car sounds sometimes stayed off) */
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "BackgroundSound", scale, path);
    }
    g_modern.backgroundSound = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "MasterVolume", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: the master volume at 50 % by default) */
        lstrcpyA(scale, "50");
        platIniWrite("Modern", "MasterVolume", scale, path);
    }
    g_modern.masterVolume = atoi(scale);
    g_modern.masterVolume = g_modern.masterVolume < 0 ? 0 : g_modern.masterVolume > 100 ? 100 : g_modern.masterVolume;
    GetPrivateProfileStringA("Modern", "GaugeFix", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the dials' needles off the ring on a wide screen) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "GaugeFix", scale, path);
    }
    g_modern.gaugeFix = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "AlphaCutout", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (beach_1: the palms' trunks drawn over their leaves) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "AlphaCutout", scale, path);
    }
    g_modern.alphaCutout = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "AdditiveFog", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-12-10 (the extension mod's AREA51 saucer lamps: fog squares) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "AdditiveFog", scale, path);
    }
    g_modern.additiveFog = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "HudScale", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the user's test of a smaller race HUD) */
        lstrcpyA(scale, "0.8");
        platIniWrite("Modern", "HudScale", scale, path);
    }
    g_modern.hudScale = (float)atof(scale);
    if (g_modern.hudScale < 0.25f || g_modern.hudScale > 2.0f)
        g_modern.hudScale = 1.0f;
    GetPrivateProfileStringA("Modern", "Shadows", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 with the original's shadows (shadows.md stages A1 - A4) */
        lstrcpyA(scale, "original");
        platIniWrite("Modern", "Shadows", scale, path);
    }
    g_modern.shadows = !_stricmp(scale, "off") ? SHADOWS_OFF
                       : !_stricmp(scale, "realtime") ? SHADOWS_REALTIME : SHADOWS_ORIGINAL;
    g_modern.lmTint = GetPrivateProfileIntA("Modern", "LmTint", 1, path) != 0;
    g_modern.lmTintVertex = GetPrivateProfileIntA("Modern", "LmTintVertex", 1, path) != 0;  /* (2026-12-10) */
    g_modern.creatureShadows = GetPrivateProfileIntA("Modern", "CreatureShadows", 1, path) != 0;
    g_modern.solidAnimals = GetPrivateProfileIntA("Modern", "SolidAnimals", 1, path) != 0;
    /* internal (src\modern\placeholder.c): read only, never written, not in the ini's documentation */
    g_modern.noPlaceholders = GetPrivateProfileIntA("Modern", "Placeholders", 1, path) == 0;
    GetPrivateProfileStringA("Modern", "ShadowMapSize", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 with Shadows=realtime */
        lstrcpyA(scale, "4096");
        platIniWrite("Modern", "ShadowMapSize", scale, path);
    }
    g_modern.shadowMapSize = atoi(scale) < 256 ? 256 : atoi(scale) > 8192 ? 8192 : atoi(scale);
    GetPrivateProfileStringA("Modern", "ShadowRange", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "30");
        platIniWrite("Modern", "ShadowRange", scale, path);
    }
    g_modern.shadowRange = (float)atof(scale);
    if (!(g_modern.shadowRange >= 2.0f && g_modern.shadowRange <= 500.0f))
        g_modern.shadowRange = 30.0f;
    GetPrivateProfileStringA("Modern", "ShadowAzimuth", "0", scale, sizeof(scale), path);
    g_modern.shadowAzimuth = (float)atof(scale);
    GetPrivateProfileStringA("Modern", "ShadowElevation", "75", scale, sizeof(scale), path);
    g_modern.shadowElevation = (float)atof(scale);
    if (!(g_modern.shadowElevation >= 5.0f && g_modern.shadowElevation <= 90.0f))
        g_modern.shadowElevation = 75.0f;
    GetPrivateProfileStringA("Modern", "ShadowDir", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* default fixed (marker tried on 2026-11-15; the user preferred fixed) */
        lstrcpyA(scale, "fixed");
        platIniWrite("Modern", "ShadowDir", scale, path);
    }
    g_modern.shadowDirMarker = !_stricmp(scale, "marker");
    GetPrivateProfileStringA("Modern", "ShadowMinElevation", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: the marker's low sun stretched the shadows) */
        lstrcpyA(scale, "50");
        platIniWrite("Modern", "ShadowMinElevation", scale, path);
    }
    g_modern.shadowMinElevation = (float)atof(scale);
    if (!(g_modern.shadowMinElevation >= 0.0f && g_modern.shadowMinElevation <= 90.0f))
        g_modern.shadowMinElevation = 50.0f;
    GetPrivateProfileStringA("Modern", "ShadowAmbient", "auto", scale, sizeof(scale), path);
    g_modern.shadowAmbient = !_stricmp(scale, "auto") ? -1.0f : (float)atof(scale);
    if (g_modern.shadowAmbient > 1.0f)
        g_modern.shadowAmbient = 1.0f;
    GetPrivateProfileStringA("Modern", "ShadowBias", "2", scale, sizeof(scale), path);
    g_modern.shadowBias = (float)atof(scale);
    if (!(g_modern.shadowBias >= 0.0f && g_modern.shadowBias <= 100.0f))
        g_modern.shadowBias = 2.0f;
    GetPrivateProfileStringA("Modern", "ShadowCascades", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the user: the shadow next to the car is jagged) */
        lstrcpyA(scale, "3");
        platIniWrite("Modern", "ShadowCascades", scale, path);
        /* ShadowSoft's unit changed with it (texels of the single map -> cm): an old value goes */
        platIniWrite("Modern", "ShadowSoft", NULL, path);
    }
    g_modern.shadowCascades = atoi(scale) < 1 ? 1 : atoi(scale) > SHADOW_CASCADES_MAX ? SHADOW_CASCADES_MAX
                                                                                       : atoi(scale);
    GetPrivateProfileStringA("Modern", "ShadowSplit", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0.9");
        platIniWrite("Modern", "ShadowSplit", scale, path);
    }
    g_modern.shadowSplit = (float)atof(scale);
    if (!(g_modern.shadowSplit >= 0.0f && g_modern.shadowSplit <= 1.0f))
        g_modern.shadowSplit = 0.9f;
    GetPrivateProfileStringA("Modern", "ShadowSoft", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14; centimetres since the cascades (the same day) */
        lstrcpyA(scale, "0.3");
        platIniWrite("Modern", "ShadowSoft", scale, path);
    }
    g_modern.shadowSoft = (float)atof(scale);
    if (!(g_modern.shadowSoft >= 0.0f && g_modern.shadowSoft <= 8.0f))
        g_modern.shadowSoft = 0.3f;
    GetPrivateProfileStringA("Modern", "ShadowSelf", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: blocky self-shadow on a person) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ShadowSelf", scale, path);
    }
    g_modern.shadowSelf = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "ShadowCasters", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: the realtime shadow went through the walls) */
        lstrcpyA(scale, "all");
        platIniWrite("Modern", "ShadowCasters", scale, path);
    }
    g_modern.shadowCasters = !_stricmp(scale, "dynamic") ? SHADOWCAST_DYNAMIC : SHADOWCAST_ALL;
    GetPrivateProfileStringA("Modern", "SSAO", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user's wish) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "SSAO", scale, path);
    }
    g_modern.ssao = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "SsaoRadius", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0.25");
        platIniWrite("Modern", "SsaoRadius", scale, path);
    }
    g_modern.ssaoRadius = (float)atof(scale);
    if (!(g_modern.ssaoRadius >= 0.05f && g_modern.ssaoRadius <= 2.0f))
        g_modern.ssaoRadius = 0.25f;
    GetPrivateProfileStringA("Modern", "SsaoStrength", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0.8");
        platIniWrite("Modern", "SsaoStrength", scale, path);
    }
    g_modern.ssaoStrength = (float)atof(scale);
    if (!(g_modern.ssaoStrength >= 0.0f && g_modern.ssaoStrength <= 2.0f))
        g_modern.ssaoStrength = 0.8f;
    /* tone mapping and bloom (added 2026-11-18, the user: "színkezelést tónusleképezéssel és a ragyogást csináljuk
     * meg"): written when missing; ToneMap=off and Bloom=0 give the picture as before */
    GetPrivateProfileStringA("Modern", "ToneMap", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "aces");
        platIniWrite("Modern", "ToneMap", scale, path);
    }
    g_modern.toneMap = !_stricmp(scale, "aces") ? 1 : !_stricmp(scale, "filmic") ? 2 : !_stricmp(scale, "reinhard") ? 3 : 0;
    {
        static const struct { const char *key, *def; float lo, hi; int field; } f[] = {
            {"Exposure", "1", 0.25f, 4.0f, 0}, {"Saturation", "1", 0.0f, 2.0f, 1}, {"Contrast", "1", 0.5f, 2.0f, 2},
            {"BloomStrength", "0.3", 0.0f, 3.0f, 3}, {"BloomThreshold", "0.85", 0.0f, 0.99f, 4}};
        float *dst[5];
        int k;
        dst[0] = &g_modern.exposure, dst[1] = &g_modern.saturation, dst[2] = &g_modern.contrast;
        dst[3] = &g_modern.bloomStrength, dst[4] = &g_modern.bloomThreshold;
        for (k = 0; k < 5; k++) {
            GetPrivateProfileStringA("Modern", f[k].key, "", scale, sizeof(scale), path);
            if (!scale[0]) {
                lstrcpyA(scale, f[k].def);
                platIniWrite("Modern", f[k].key, scale, path);
            }
            *dst[f[k].field] = (float)atof(scale);
            if (!(*dst[f[k].field] >= f[k].lo && *dst[f[k].field] <= f[k].hi))
                *dst[f[k].field] = (float)atof(f[k].def);
        }
    }
    GetPrivateProfileStringA("Modern", "Bloom", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "Bloom", scale, path);
    }
    g_modern.bloom = atoi(scale) != 0;
    logMsg("Modern settings: ToneMap=%s Exposure=%g Saturation=%g Contrast=%g Bloom=%d BloomStrength=%g BloomThreshold=%g",
           g_modern.toneMap == 1 ? "aces" : g_modern.toneMap == 2 ? "filmic" : g_modern.toneMap == 3 ? "reinhard" : "off",
           (double)g_modern.exposure, (double)g_modern.saturation, (double)g_modern.contrast, g_modern.bloom,
           (double)g_modern.bloomStrength, (double)g_modern.bloomThreshold);
    GetPrivateProfileStringA("Modern", "Reflections", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14; the default is the original since 2026-11-16 (the user) */
        lstrcpyA(scale, "original");
        platIniWrite("Modern", "Reflections", scale, path);
    }
    g_modern.reflections = !_stricmp(scale, "off") ? REFL_OFF
                           : !_stricmp(scale, "original") ? REFL_ORIGINAL : REFL_REALTIME;
    GetPrivateProfileStringA("Modern", "ReflectCubeSize", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "256");
        platIniWrite("Modern", "ReflectCubeSize", scale, path);
    }
    g_modern.reflectCubeSize = atoi(scale) < 64 ? 64 : atoi(scale) > 1024 ? 1024 : atoi(scale);
    GetPrivateProfileStringA("Modern", "ReflectCubeRate", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "2");
        platIniWrite("Modern", "ReflectCubeRate", scale, path);
    }
    g_modern.reflectCubeRate = atoi(scale) < 1 ? 1 : atoi(scale) > 6 ? 6 : atoi(scale);
    GetPrivateProfileStringA("Modern", "ReflectWater", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0.5");
        platIniWrite("Modern", "ReflectWater", scale, path);
    }
    g_modern.reflectWater = (float)atof(scale);
    if (!(g_modern.reflectWater >= 0.1f && g_modern.reflectWater <= 1.0f))
        g_modern.reflectWater = g_modern.reflectWater > 1.0f ? 1.0f : 0.0f;
    GetPrivateProfileStringA("Modern", "WaterFx", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "WaterFx", scale, path);
    }
    g_modern.waterFx = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "ReflectAiCars", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-14 (the user: the opponents' cars should reflect too) */
        lstrcpyA(scale, "3");
        platIniWrite("Modern", "ReflectAiCars", scale, path);
    }
    g_modern.reflectAiCars = atoi(scale) < 0 ? 0 : atoi(scale) > 5 ? 5 : atoi(scale);
    GetPrivateProfileStringA("Modern", "PointLights", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15, experimental; the user then asked for it on, without flicker */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "PointLights", scale, path);
    }
    g_modern.pointLights = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "PointLightRange", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "3");
        platIniWrite("Modern", "PointLightRange", scale, path);
    }
    g_modern.pointLightRange = (float)atof(scale);
    if (!(g_modern.pointLightRange >= 0.5f && g_modern.pointLightRange <= 20.0f))
        g_modern.pointLightRange = 3.0f;
    GetPrivateProfileStringA("Modern", "PointLightGain", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "PointLightGain", scale, path);
    }
    g_modern.pointLightGain = (float)atof(scale);
    if (!(g_modern.pointLightGain >= 0.0f && g_modern.pointLightGain <= 8.0f))
        g_modern.pointLightGain = 1.0f;
    GetPrivateProfileStringA("Modern", "PointLightFlicker", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "PointLightFlicker", scale, path);
    }
    g_modern.pointLightFlicker = (float)atof(scale);
    if (!(g_modern.pointLightFlicker >= 0.0f && g_modern.pointLightFlicker <= 1.0f))
        g_modern.pointLightFlicker = 0.3f;
    /* texture depth (added 2026-11-17, src\modern\texdepth.c): all off by default */
    g_modern.normalMaps = iniKeyFloat(path, "NormalMaps", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.normalStrength = iniKeyFloat(path, "NormalStrength", "1", 0.0f, 4.0f, 1.0f);
    g_modern.tyreNormalStrength = iniKeyFloat(path, "TyreNormalStrength", "2", 0.0f, 4.0f, 2.0f);
    g_modern.detailTexture = iniKeyFloat(path, "DetailTexture", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.detailStrength = iniKeyFloat(path, "DetailStrength", "0.25", 0.0f, 1.0f, 0.25f);
    g_modern.specular = iniKeyFloat(path, "Specular", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.specularStrength = iniKeyFloat(path, "SpecularStrength", "1", 0.0f, 4.0f, 1.0f);
    g_modern.parallax = iniKeyFloat(path, "Parallax", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.parallaxScale = iniKeyFloat(path, "ParallaxScale", "0.02", 0.005f, 0.2f, 0.02f);
    GetPrivateProfileStringA("Modern", "Display", "", mode, sizeof(mode), path);
    if (!mode[0]) {                 /* first start: 1920 x 1080 borderless (the user, 2026-12-12: "alapértelmezett
                                     * felbontás 1920x1080 legyen"; before: the whole primary monitor), smaller
                                     * only on a smaller monitor */
        RECT r;
        modernMonitorRect(&r);
        g_modern.display = DISPLAY_BORDERLESS;
        g_modern.width = r.right - r.left < 1920 ? r.right - r.left : 1920;
        g_modern.height = r.bottom - r.top < 1080 ? r.bottom - r.top : 1080;
        platIniWrite("Modern", "Display", s_displayNames[g_modern.display], path);
        writeInt(path, "Width", g_modern.width);
        writeInt(path, "Height", g_modern.height);
        writeInt(path, "DpiScale", g_modern.dpiScale);
        logMsg("Modern settings: first start, %s %ix%i (primary monitor) written to %s",
               s_displayNames[g_modern.display], g_modern.width, g_modern.height, path);
    } else {
        g_modern.display = DISPLAY_WINDOW;
        for (i = 0; i < 3; i++)
            if (!_stricmp(mode, s_displayNames[i]))
                g_modern.display = i;
        g_modern.width = GetPrivateProfileIntA("Modern", "Width", 1920, path);    /* (default 1920 x 1080 since
                                                                                  * 2026-12-12; before 640 x 480) */
        g_modern.height = GetPrivateProfileIntA("Modern", "Height", 1080, path);
    }
    if (g_modern.uiScaleAuto)       /* (the factor is logged when the render size sets it) */
        lstrcpyA(scale, "auto");
    else
        _snprintf(scale, sizeof(scale), "%g", (double)g_modern.uiScale);
    scale[sizeof(scale) - 1] = 0;
    logMsg("Modern settings: DpiScale=%i Display=%s %ix%i UiScale=%s TexQual=%i ShowFps=%i AntiAlias=%s "
           "FpsLimit=%i VSync=%i HorPlus=%i HideConstr=%i (%s)",
           g_modern.dpiScale, s_displayNames[g_modern.display], g_modern.width, g_modern.height,
           scale, g_modern.texQual, g_modern.showFps, s_aaNames[g_modern.antiAlias],
           g_modern.fpsLimit, g_modern.vsync, g_modern.horPlus, g_modern.hideConstr, path);
    logMsg("Modern settings: GaugeFix=%i AlphaCutout=%i AdditiveFog=%i HudScale=%g ShowVersion=%i", g_modern.gaugeFix,
           g_modern.alphaCutout, g_modern.additiveFog, (double)g_modern.hudScale, g_modern.showVersion);
    logMsg("Modern settings: Shadows=%s LmTint=%i ShadowMapSize=%i ShadowRange=%g ShadowDir=%s ShadowAzimuth=%g "
           "ShadowElevation=%g ShadowAmbient=%s%g ShadowBias=%g ShadowCascades=%i ShadowSplit=%g ShadowSoft=%g "
           "ShadowSelf=%i",
           g_modern.shadows == SHADOWS_OFF ? "off" : g_modern.shadows == SHADOWS_REALTIME ? "realtime" : "original",
           g_modern.lmTint, g_modern.shadowMapSize, (double)g_modern.shadowRange,
           g_modern.shadowDirMarker ? "marker" : "fixed", (double)g_modern.shadowAzimuth,
           (double)g_modern.shadowElevation, g_modern.shadowAmbient < 0.0f ? "auto " : "",
           (double)g_modern.shadowAmbient, (double)g_modern.shadowBias, g_modern.shadowCascades,
           (double)g_modern.shadowSplit, (double)g_modern.shadowSoft, g_modern.shadowSelf);
    logMsg("Modern settings: ShadowCasters=%s SSAO=%i SsaoRadius=%g SsaoStrength=%g",
           g_modern.shadowCasters == SHADOWCAST_DYNAMIC ? "dynamic" : "all", g_modern.ssao,
           (double)g_modern.ssaoRadius, (double)g_modern.ssaoStrength);
    logMsg("Modern settings: Reflections=%s ReflectCubeSize=%i ReflectCubeRate=%i ReflectWater=%g WaterFx=%i "
           "ReflectAiCars=%i",
           g_modern.reflections == REFL_OFF ? "off" : g_modern.reflections == REFL_REALTIME ? "realtime" : "original",
           g_modern.reflectCubeSize, g_modern.reflectCubeRate, (double)g_modern.reflectWater, g_modern.waterFx,
           g_modern.reflectAiCars);
    logMsg("Modern settings: PointLights=%i PointLightRange=%g PointLightGain=%g PointLightFlicker=%g (experimental)",
           g_modern.pointLights, (double)g_modern.pointLightRange, (double)g_modern.pointLightGain,
           (double)g_modern.pointLightFlicker);
    logMsg("Modern settings: NormalMaps=%i NormalStrength=%g TyreNormalStrength=%g DetailTexture=%i DetailStrength=%g "
           "Specular=%i SpecularStrength=%g Parallax=%i ParallaxScale=%g", g_modern.normalMaps,
           (double)g_modern.normalStrength, (double)g_modern.tyreNormalStrength, g_modern.detailTexture,
           (double)g_modern.detailStrength, g_modern.specular, (double)g_modern.specularStrength, g_modern.parallax,
           (double)g_modern.parallaxScale);
    GetPrivateProfileStringA("Modern", "Mods", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user's mod support, src\modern\modfs.c) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "Mods", scale, path);
    }
    g_modern.mods = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "ModOrder", "", g_modern.modOrder, sizeof(g_modern.modOrder), path);
    GetPrivateProfileStringA("Modern", "ModsDisabled", "", g_modern.modsDisabled, sizeof(g_modern.modsDisabled),
                             path);
    GetPrivateProfileStringA("Modern", "ModsMenu", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the main menu's Mods screen, src\game\menumods.c) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ModsMenu", scale, path);
    }
    g_modern.modsMenu = atoi(scale) != 0;
    logMsg("Modern settings: Mods=%i ModOrder=%s ModsDisabled=%s ModsMenu=%i", g_modern.mods, g_modern.modOrder,
           g_modern.modsDisabled, g_modern.modsMenu);
    /* the mods' Lua scripts (added 2026-11-15, src\modern\luamod.c): written when missing */
    GetPrivateProfileStringA("Modern", "LuaScripts", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "LuaScripts", scale, path);
    }
    g_modern.luaScripts = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "LuaBudget", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1000000");
        platIniWrite("Modern", "LuaBudget", scale, path);
    }
    g_modern.luaBudget = atoi(scale) < 10000 ? 10000 : atoi(scale) > 100000000 ? 100000000 : atoi(scale);
    logMsg("Modern settings: LuaScripts=%i LuaBudget=%i", g_modern.luaScripts, g_modern.luaBudget);
#ifdef RC_NATIVE_RENDER
    /* (native renderer only for now, 2026-12-13) the menus' 3D scene of a mod (src\modern\menu3d.c) and the mods' hot reload
     * (src\modern\hotreload.c): written when missing */
    /* Menu3d: off unless the player adds "Menu3d=1" by hand; never written (2026-12-28: the 3D menu stays hidden) */
    GetPrivateProfileStringA("Modern", "Menu3d", "0", scale, sizeof(scale), path);
    g_modern.menu3d = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "HotReload", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "auto");
        platIniWrite("Modern", "HotReload", scale, path);
    }
    g_modern.hotReload = !_stricmp(scale, "auto") ? -1 : atoi(scale) != 0;
    logMsg("Modern settings: Menu3d=%i HotReload=%s", g_modern.menu3d, scale);
    /* (native renderer, 2026-12-28) the material system and the depth effects: each 0 by default, written when missing */
    g_modern.materials = iniKeyFloat(path, "Materials", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.detailLayers = iniKeyFloat(path, "DetailLayers", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.depthTracks = iniKeyFloat(path, "DepthTracks", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.depthParticles = iniKeyFloat(path, "DepthParticles", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.depthClouds = iniKeyFloat(path, "DepthClouds", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.grass = iniKeyFloat(path, "Grass", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.foliage = iniKeyFloat(path, "Foliage", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.gi = iniKeyFloat(path, "GI", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.volumetrics = iniKeyFloat(path, "Volumetrics", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.lampLights = iniKeyFloat(path, "LampLights", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.carDetail = iniKeyFloat(path, "CarDetail", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.propShadows = iniKeyFloat(path, "PropShadows", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: PropShadows=%i", g_modern.propShadows);
    g_modern.smoothGeometry = iniKeyFloat(path, "SmoothGeometry", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.fur3d = iniKeyFloat(path, "Fur3D", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.footIk = iniKeyFloat(path, "FootIk", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: Fur3D=%i FootIk=%i", g_modern.fur3d, g_modern.footIk);
    g_modern.subsurface = iniKeyFloat(path, "Subsurface", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: Subsurface=%i", g_modern.subsurface);
    g_modern.groundBlend = iniKeyFloat(path, "GroundBlend", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.trackDirt = iniKeyFloat(path, "TrackDirt", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: GroundBlend=%i TrackDirt=%i", g_modern.groundBlend, g_modern.trackDirt);
    g_modern.depthGrids = iniKeyFloat(path, "DepthGrids", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: DepthGrids=%i", g_modern.depthGrids);
    g_modern.depthDirt = iniKeyFloat(path, "DepthDirt", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: DepthDirt=%i", g_modern.depthDirt);
    g_modern.sky = iniKeyFloat(path, "Sky", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.atmosphere = iniKeyFloat(path, "Atmosphere", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: Sky=%i Atmosphere=%i", g_modern.sky, g_modern.atmosphere);
    g_modern.rain3d = iniKeyFloat(path, "Rain3D", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    g_modern.wetness = g_modern.rain3d;     /* (Rain3D is the one switch of the new rain: wet ground and puddles too) */
    g_modern.carWater = iniKeyFloat(path, "CarWater", "0", 0.0f, 1.0f, 0.0f) != 0.0f && g_modern.rain3d;
    g_modern.snow3d = iniKeyFloat(path, "Snow3D", "0", 0.0f, 1.0f, 0.0f) != 0.0f;
    logMsg("Modern settings: Rain3D=%i CarWater=%i Snow3D=%i", g_modern.rain3d, g_modern.carWater, g_modern.snow3d);
    if (g_modern.lampLights)        /* (LampLights: the point lights' path for every lamp, src\modern\ptlight.c; in
                                     * memory only, PointLights in the file stays as it is) */
        g_modern.pointLights = 1;
    logMsg("Modern settings: Materials=%i DetailLayers=%i DepthTracks=%i DepthParticles=%i DepthClouds=%i Grass=%i "
           "Foliage=%i GI=%i Volumetrics=%i LampLights=%i Wetness=%i SmoothGeometry=%i", g_modern.materials, g_modern.detailLayers,
           g_modern.depthTracks, g_modern.depthParticles, g_modern.depthClouds, g_modern.grass, g_modern.foliage,
           g_modern.gi, g_modern.volumetrics, g_modern.lampLights, g_modern.wetness,
           g_modern.smoothGeometry);
#endif
    /* the garage for the mods' cars (added 2026-11-21, Lua API 1.15, src\modern\modcars.c): written when missing */
    GetPrivateProfileStringA("Modern", "ModGarage", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ModGarage", scale, path);
    }
    g_modern.modGarage = atoi(scale) != 0;
    logMsg("Modern settings: ModGarage=%i", g_modern.modGarage);
    /* gamepads (added 2026-11-15, src\modern\gamepad.c): written when missing */
    GetPrivateProfileStringA("Modern", "Gamepad", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "Gamepad", scale, path);
    }
    g_modern.gamepad = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "GamepadDeadzone", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "game");
        platIniWrite("Modern", "GamepadDeadzone", scale, path);
    }
    g_modern.gamepadDeadzone = !lstrcmpiA(scale, "game") ? -1.0f : (float)atof(scale);
    if (g_modern.gamepadDeadzone > 0.9f)
        g_modern.gamepadDeadzone = 0.9f;
    GetPrivateProfileStringA("Modern", "GamepadMap", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "default");
        platIniWrite("Modern", "GamepadMap", scale, path);
    }
    g_modern.gamepadMap = lstrcmpiA(scale, "none") != 0 && lstrcmpiA(scale, "off") != 0 && lstrcmpiA(scale, "0");
    GetPrivateProfileStringA("Modern", "Rumble", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0.7");
        platIniWrite("Modern", "Rumble", scale, path);
    }
    g_modern.rumble = (float)atof(scale);
    g_modern.rumble = g_modern.rumble < 0.0f ? 0.0f : g_modern.rumble > 1.0f ? 1.0f : g_modern.rumble;
    GetPrivateProfileStringA("Modern", "RumbleWater", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "RumbleWater", scale, path);
    }
    g_modern.rumbleWater = (float)atof(scale);
    g_modern.rumbleWater = g_modern.rumbleWater < 0.0f ? 0.0f : g_modern.rumbleWater > 1.0f ? 1.0f :
                           g_modern.rumbleWater;
    GetPrivateProfileStringA("Modern", "AdaptiveTriggers", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "AdaptiveTriggers", scale, path);
    }
    g_modern.adaptiveTriggers = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "LightBar", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (gps added 2026-11-15, the new default; the old 1 / 0 keep their meaning) */
        lstrcpyA(scale, "gps");
        platIniWrite("Modern", "LightBar", scale, path);
    }
    {   /* the pads' speaker (src\modern\padspk.c): dropped by the user 2026-11-15, back 2026-12-29 (off by default) for
         * the sounds of what the car hits */
        char v[32];
        GetPrivateProfileStringA("Modern", "PadSpeaker", "", v, sizeof(v), path);
        if (!v[0]) {
            lstrcpyA(v, "0");
            platIniWrite("Modern", "PadSpeaker", v, path);
        }
        g_modern.padSpeaker = atoi(v) != 0;
        GetPrivateProfileStringA("Modern", "PadSpeakerVolume", "", v, sizeof(v), path);
        if (!v[0]) {
            lstrcpyA(v, "0.8");
            platIniWrite("Modern", "PadSpeakerVolume", v, path);
        }
        g_modern.padSpeakerVolume = (float)atof(v);
        g_modern.padSpeakerVolume = g_modern.padSpeakerVolume > 0.0f ? g_modern.padSpeakerVolume < 1.0f ?
                                    g_modern.padSpeakerVolume : 1.0f : 0.0f;
        logMsg("Modern settings: PadSpeaker=%i PadSpeakerVolume=%g", g_modern.padSpeaker, g_modern.padSpeakerVolume);
        GetPrivateProfileStringA("Modern", "PadHaptics", "", v, sizeof(v), path);
        if (!v[0]) {                /* (added 2026-11-15, src\modern\padspk.c) */
            lstrcpyA(v, "1");
            platIniWrite("Modern", "PadHaptics", v, path);
        }
        g_modern.padHaptics = atoi(v) != 0;
        GetPrivateProfileStringA("Modern", "PadHapticsVolume", "", v, sizeof(v), path);
        if (!v[0]) {
            lstrcpyA(v, "0.8");
            platIniWrite("Modern", "PadHapticsVolume", v, path);
        }
        g_modern.padHapticsVolume = (float)atof(v);
        g_modern.padHapticsVolume = g_modern.padHapticsVolume < 0.0f ? 0.0f : g_modern.padHapticsVolume > 1.0f ? 1.0f :
                                    g_modern.padHapticsVolume;
        GetPrivateProfileStringA("Modern", "CountdownRumble", "", v, sizeof(v), path);
        if (!v[0]) {                /* (added 2026-11-15, gamepad.c padCountdown) */
            lstrcpyA(v, "1");
            platIniWrite("Modern", "CountdownRumble", v, path);
        }
        g_modern.countdownRumble = atoi(v) != 0;
        logMsg("Modern settings: CountdownRumble=%i", g_modern.countdownRumble);
        GetPrivateProfileStringA("Modern", "NetRaceMessages", "", v, sizeof(v), path);
        if (!v[0]) {                /* (added 2026-12-07, players: the race's lines missing in the network) */
            lstrcpyA(v, "1");
            platIniWrite("Modern", "NetRaceMessages", v, path);
        }
        g_modern.netRaceMessages = atoi(v) != 0;
        logMsg("Modern settings: NetRaceMessages=%i", g_modern.netRaceMessages);
        logMsg("Modern settings: PadHaptics=%i PadHapticsVolume=%g", g_modern.padHaptics,
               (double)g_modern.padHapticsVolume);
        {   /* the pads' feedback from the car's state (added 2026-12-29, src\modern\padfx.c): written when missing */
            static const struct { const char *key, *def; float *to; } k[3] = {
                {"HapticsRoad", "0.6", &g_modern.hapticsRoad}, {"HapticsEngine", "0.5", &g_modern.hapticsEngine},
                {"TriggerStrength", "0.6", &g_modern.triggerStrength}};
            int i;
            for (i = 0; i < 3; i++) {
                GetPrivateProfileStringA("Modern", k[i].key, "", v, sizeof(v), path);
                if (!v[0]) {
                    lstrcpyA(v, k[i].def);
                    platIniWrite("Modern", k[i].key, v, path);
                }
                *k[i].to = (float)atof(v);
                *k[i].to = *k[i].to >= 0.0f ? (*k[i].to > 1.0f ? 1.0f : *k[i].to) : 0.0f;
            }
            GetPrivateProfileStringA("Modern", "TriggerWheels", "", v, sizeof(v), path);
            if (!v[0]) {            /* (added 2026-12-29: the user heard the trigger rattle) */
                lstrcpyA(v, "1");
                platIniWrite("Modern", "TriggerWheels", v, path);
            }
            g_modern.triggerWheels = atoi(v);
            g_modern.triggerWheels = g_modern.triggerWheels < 0 ? 0 : g_modern.triggerWheels > 2 ? 2 : g_modern.triggerWheels;
            logMsg("Modern settings: TriggerWheels=%i", g_modern.triggerWheels);
            GetPrivateProfileStringA("Modern", "HapticsMenu", "", v, sizeof(v), path);
            if (!v[0]) {
                lstrcpyA(v, "1");
                platIniWrite("Modern", "HapticsMenu", v, path);
            }
            g_modern.hapticsMenu = (float)atof(v);
            g_modern.hapticsMenu = g_modern.hapticsMenu >= 0.0f ? (g_modern.hapticsMenu > 1.0f ? 1.0f : g_modern.hapticsMenu)
                                                                : 0.0f;
            logMsg("Modern settings: HapticsRoad=%g HapticsEngine=%g HapticsMenu=%g TriggerStrength=%g",
                   (double)g_modern.hapticsRoad, (double)g_modern.hapticsEngine, (double)g_modern.hapticsMenu,
                   (double)g_modern.triggerStrength);
        }
    }
    g_modern.lightBar = !_stricmp(scale, "gps") ? LIGHTBAR_GPS : !_stricmp(scale, "place") ? LIGHTBAR_PLACE :
                        !_stricmp(scale, "off") ? LIGHTBAR_OFF : atoi(scale) != 0 ? LIGHTBAR_PLACE : LIGHTBAR_OFF;
    GetPrivateProfileStringA("Modern", "BoostNeedsThrottle", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-07, carphys.c carPhysBoost) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "BoostNeedsThrottle", scale, path);
    }
    g_modern.boostNeedsThrottle = atoi(scale) != 0;
    logMsg("Modern settings: BoostNeedsThrottle=%i", g_modern.boostNeedsThrottle);
    GetPrivateProfileStringA("Modern", "EngineFollowsThrottle", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-10, carsnd.c sndEngine / soundState) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "EngineFollowsThrottle", scale, path);
    }
    g_modern.engineFollowsThrottle = atoi(scale) != 0;
    logMsg("Modern settings: EngineFollowsThrottle=%i", g_modern.engineFollowsThrottle);
    GetPrivateProfileStringA("Modern", "CrocoCatch", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-10, dog.c crocoSetup) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "CrocoCatch", scale, path);
    }
    g_modern.crocoCatch = atoi(scale) != 0;
    logMsg("Modern settings: CrocoCatch=%i", g_modern.crocoCatch);
    GetPrivateProfileStringA("Modern", "KnightAI", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-12, dog.c KnightAI) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "KnightAI", scale, path);
    }
    g_modern.knightAI = atoi(scale) != 0;
    logMsg("Modern settings: KnightAI=%i", g_modern.knightAI);
    GetPrivateProfileStringA("Modern", "ResetReleasesGrab", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-07, carphys.c carReset / people.c peopleReact) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "ResetReleasesGrab", scale, path);
    }
    g_modern.resetReleasesGrab = atoi(scale) != 0;
    logMsg("Modern settings: ResetReleasesGrab=%i", g_modern.resetReleasesGrab);
    GetPrivateProfileStringA("Modern", "StartSettleFix", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-10, carphys.c carPhysInit: no drift in the start's settling) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "StartSettleFix", scale, path);
    }
    g_modern.startSettleFix = atoi(scale) != 0;
    logMsg("Modern settings: StartSettleFix=%i", g_modern.startSettleFix);
    GetPrivateProfileStringA("Modern", "GrabCameraFollows", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-10, racers.c: the camera while a walker holds / throws the car) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "GrabCameraFollows", scale, path);
    }
    g_modern.grabCameraFollows = atoi(scale) != 0;
    logMsg("Modern settings: GrabCameraFollows=%i", g_modern.grabCameraFollows);
    GetPrivateProfileStringA("Modern", "WaitingForPlayers", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* (added 2026-12-10, race.c: a chat line at the network start says whom it waits for) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "WaitingForPlayers", scale, path);
    }
    g_modern.waitingForPlayers = atoi(scale) != 0;
    logMsg("Modern settings: WaitingForPlayers=%i", g_modern.waitingForPlayers);
    /* the split screen's input per player (SplitPads added 2026-11-15, replaced the same day by SplitInput, the
     * user's wish; src\core\gminput.c): SplitInput written when missing (kbpad); "original" is a hidden value */
    GetPrivateProfileStringA("Modern", "SplitInput", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        char old[16];
        GetPrivateProfileStringA("Modern", "SplitPads", "", old, sizeof(old), path);
        lstrcpyA(scale, "kbpad");     /* (an old SplitPads=0 too: the shared layouts are not offered) */
        platIniWrite("Modern", "SplitInput", scale, path);
        if (old[0])
            platIniWrite("Modern", "SplitPads", NULL, path);  /* (replaced by SplitInput) */
    }
    g_modern.splitInput = !_stricmp(scale, "original") ? SPLITIN_ORIGINAL : !_stricmp(scale, "padpad") ?
                          SPLITIN_PADPAD : SPLITIN_KBPAD;
    g_modern.splitPads = g_modern.splitInput != SPLITIN_ORIGINAL;
    logMsg("Modern settings: SplitInput=%s", g_modern.splitInput == SPLITIN_ORIGINAL ? "original" :
           g_modern.splitInput == SPLITIN_PADPAD ? "padpad" : "kbpad");
    logMsg("Modern settings: Gamepad=%i GamepadDeadzone=%g GamepadMap=%s Rumble=%g RumbleWater=%g "
           "AdaptiveTriggers=%i LightBar=%s",
           g_modern.gamepad, (double)g_modern.gamepadDeadzone, g_modern.gamepadMap ? "default" : "none",
           (double)g_modern.rumble, (double)g_modern.rumbleWater, g_modern.adaptiveTriggers,
           g_modern.lightBar == LIGHTBAR_GPS ? "gps" : g_modern.lightBar == LIGHTBAR_PLACE ? "place" : "off");
    /* the pad's camera orbit (added 2026-11-15, src\modern\padcam.c): written when missing */
    GetPrivateProfileStringA("Modern", "PadCamera", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "PadCamera", scale, path);
    }
    g_modern.padCamera = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "PadCameraSpeed", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "PadCameraSpeed", scale, path);
    }
    g_modern.padCameraSpeed = (float)atof(scale);
    g_modern.padCameraSpeed = g_modern.padCameraSpeed < 0.1f ? 0.1f : g_modern.padCameraSpeed > 5.0f ? 5.0f :
                              g_modern.padCameraSpeed;
    GetPrivateProfileStringA("Modern", "PadCameraInvertY", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "PadCameraInvertY", scale, path);
    }
    g_modern.padCameraInvertY = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "PadCameraReturn", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0.6");
        platIniWrite("Modern", "PadCameraReturn", scale, path);
    }
    g_modern.padCameraReturn = (float)atof(scale);
    g_modern.padCameraReturn = g_modern.padCameraReturn < 0.0f ? 0.0f : g_modern.padCameraReturn > 5.0f ? 5.0f :
                               g_modern.padCameraReturn;
    GetPrivateProfileStringA("Modern", "PadCameraYaw", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "180");
        platIniWrite("Modern", "PadCameraYaw", scale, path);
    }
    g_modern.padCameraYaw = (float)atof(scale);
    g_modern.padCameraYaw = g_modern.padCameraYaw < 30.0f ? 30.0f : g_modern.padCameraYaw > 180.0f ? 180.0f :
                            g_modern.padCameraYaw;
    GetPrivateProfileStringA("Modern", "VrPadCamera", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "VrPadCamera", scale, path);
    }
    g_modern.vrPadCamera = atoi(scale) != 0;
    /* the mouse's camera orbit (added 2026-11-15, src\modern\padcam.c): written when missing */
    GetPrivateProfileStringA("Modern", "MouseCamera", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "MouseCamera", scale, path);
    }
    g_modern.mouseCamera = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "MouseCameraSensitivity", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "MouseCameraSensitivity", scale, path);
    }
    g_modern.mouseCameraSens = (float)atof(scale);
    g_modern.mouseCameraSens = g_modern.mouseCameraSens < 0.1f ? 0.1f : g_modern.mouseCameraSens > 10.0f ? 10.0f :
                               g_modern.mouseCameraSens;
    GetPrivateProfileStringA("Modern", "MouseCameraInvertY", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "MouseCameraInvertY", scale, path);
    }
    g_modern.mouseCameraInvertY = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "MouseCameraReturnDelay", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "MouseCameraReturnDelay", scale, path);
    }
    g_modern.mouseCameraReturnDelay = (float)atof(scale);
    g_modern.mouseCameraReturnDelay = g_modern.mouseCameraReturnDelay < 0.0f ? 0.0f :
                                      g_modern.mouseCameraReturnDelay > 10.0f ? 10.0f : g_modern.mouseCameraReturnDelay;
    logMsg("Modern settings: MouseCamera=%i MouseCameraSensitivity=%g MouseCameraInvertY=%i MouseCameraReturnDelay=%g",
           g_modern.mouseCamera, (double)g_modern.mouseCameraSens, g_modern.mouseCameraInvertY,
           (double)g_modern.mouseCameraReturnDelay);
    logMsg("Modern settings: PadCamera=%i PadCameraSpeed=%g PadCameraInvertY=%i PadCameraReturn=%g PadCameraYaw=%g "
           "VrPadCamera=%i", g_modern.padCamera, (double)g_modern.padCameraSpeed, g_modern.padCameraInvertY,
           (double)g_modern.padCameraReturn, (double)g_modern.padCameraYaw, g_modern.vrPadCamera);
    GetPrivateProfileStringA("Modern", "PauseFreeze", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15 (the user: everything must stand while paused) */
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "PauseFreeze", scale, path);
    }
    g_modern.pauseFreeze = atoi(scale) != 0;
    logMsg("Modern settings: PauseFreeze=%i", g_modern.pauseFreeze);
    /* [Restored] (added 2026-11-17): cut content of the original brought back (research\CUT_CONTENT.md B2, B5);
     * the user asked for both on by default */
    {                               /* [Sound] (added 2026-12-29): all off by default */
        static const char *const key[] = {"EngineSound", "SoundSpaces", "SoundOcclusion", "WeatherSound", "SoundDoppler",
                                          "SoundVariety", "SoundMix", "Headphones"};
        int *to[8], i;
        to[0] = &g_modern.engineSound, to[1] = &g_modern.soundSpaces, to[2] = &g_modern.soundOcclusion;
        to[3] = &g_modern.weatherSound, to[4] = &g_modern.soundDoppler, to[5] = &g_modern.soundVariety;
        to[6] = &g_modern.soundMix, to[7] = &g_modern.headphones;
        for (i = 0; i < 8; i++) {
            GetPrivateProfileStringA("Modern", key[i], "", scale, sizeof(scale), path);
            if (!scale[0]) {
                lstrcpyA(scale, "0");
                platIniWrite("Modern", key[i], scale, path);
            }
            *to[i] = atoi(scale) != 0;
        }
        platIniWrite("Modern", "SynthSounds", NULL, path);  /* (a few hours' keys: the made sounds are gone) */
        platIniWrite("Modern", "SynthMute", NULL, path);
        GetPrivateProfileStringA("Modern", "Ambience", "", scale, sizeof(scale), path);
        if (!scale[0]) {
            lstrcpyA(scale, "0");
            platIniWrite("Modern", "Ambience", scale, path);
        }
        g_modern.ambience = (float)atof(scale);
        g_modern.ambience = g_modern.ambience > 0.0f ? g_modern.ambience > 1.0f ? 1.0f : g_modern.ambience : 0.0f;
    }
    GetPrivateProfileStringA("Modern", "TunnelReverb", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "TunnelReverb", scale, path);
    }
    g_modern.tunnelReverb = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "VisualOptions", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "VisualOptions", scale, path);
    }
    g_modern.visualOptions = atoi(scale) != 0;
    logMsg("Modern settings: [Restored] TunnelReverb=%i VisualOptions=%i", g_modern.tunnelReverb,
           g_modern.visualOptions);
    /* Weather (added 2026-12-03, the user: the Quick race's weather, no people or animals in rain / storm) */
    GetPrivateProfileStringA("Modern", "Weather", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "Weather", scale, path);
    }
    g_modern.weather = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "WeatherNpcs", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "WeatherNpcs", scale, path);
    }
    g_modern.weatherNpcs = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "WeatherGrip", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "WeatherGrip", scale, path);
    }
    g_modern.weatherGrip = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "LampShadows", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "LampShadows", scale, path);
    }
    g_modern.lampShadows = atoi(scale) != 0;
    /* (WeatherDefault, 2026-12-03 for a while, removed at the user's wish: the rows start on Default, the track's own
     * weather; an ini that has it loses the line) */
    platIniWrite("Modern", "WeatherDefault", NULL, path);
    logMsg("Modern settings: Weather=%i WeatherNpcs=%i WeatherGrip=%i LampShadows=%i", g_modern.weather,
           g_modern.weatherNpcs, g_modern.weatherGrip, g_modern.lampShadows);
    GetPrivateProfileStringA("Modern", "Vr", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-15: VR through OpenXR (src\modern\vr.c) */
        lstrcpyA(scale, "0");
        platIniWrite("Modern", "Vr", scale, path);
    }
    g_modern.vr = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "VrHud", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "camera");
        platIniWrite("Modern", "VrHud", scale, path);
    }
    g_modern.vrHud = !lstrcmpiA(scale, "car") ? 1 : 0;     /* VRHUD_CAR : VRHUD_CAMERA */
    GetPrivateProfileStringA("Modern", "VrFov", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "100");
        platIniWrite("Modern", "VrFov", scale, path);
    }
    g_modern.vrFov = atoi(scale);
    g_modern.vrFov = g_modern.vrFov < 30 ? 30 : g_modern.vrFov > 100 ? 100 : g_modern.vrFov;
    logMsg("Modern settings: Vr=%i VrHud=%s VrFov=%i", g_modern.vr, g_modern.vrHud ? "car" : "camera",
           g_modern.vrFov);
    GetPrivateProfileStringA("Modern", "Renderer", "", scale, sizeof(scale), path);
    if (!scale[0]) {                /* added 2026-11-16: the Vulkan backend (src\render\vk*.c); d3d11 the default */
#ifdef _WIN32
        lstrcpyA(scale, "d3d11");
#else
        lstrcpyA(scale, "vulkan");  /* (Linux: the only renderer there) */
#endif
        platIniWrite("Modern", "Renderer", scale, path);
    }
    g_modern.renderer = !_stricmp(scale, "vulkan") ? RENDERER_VULKAN : RENDERER_D3D11;
    if (!_stricmp(scale, "d3d12"))  /* (the Direct3D 12 backend was removed 2026-11-18; the ini's value is kept) */
        logMsg("Modern settings: Renderer=d3d12 is no longer available (removed 2026-11-18): d3d11 instead");
#ifndef _WIN32
    if (g_modern.renderer != RENDERER_VULKAN) { /* (2026-11-17: no Direct3D off Windows; an ini
                                                 * copied from a Windows install said d3d11 and the start failed at
                                                 * step 88) */
        logMsg("Modern settings: Renderer=%s is not available on this system: vulkan instead (the ini is kept)",
               scale);
        /* (2026-11-17, after the first Deck runs) one hint: the values stay as they are (never rewritten) */
        logMsg("Modern settings: hint: this RcCarsRe.ini looks copied from a Windows install (Renderer=%s). Its "
               "settings are kept; for the Steam Deck rename it and start rccarsre.sh once, which writes Deck "
               "defaults (lighter: AntiAlias=fxaa, SSAO=0, PointLights=0, Shadows / Reflections original, "
               "WaterFx=0) - see README_DECK.md", scale);
        g_modern.renderer = RENDERER_VULKAN;
    }
#endif
    logMsg("Modern settings: Renderer=%s", g_modern.renderer == RENDERER_VULKAN ? "vulkan" : "d3d11");
    /* [Vulkan] (added 2026-11-17): only the Vulkan renderer reads these; written when missing */
    GetPrivateProfileStringA("Vulkan", "Device", "\x01", g_modern.vkDevice, sizeof(g_modern.vkDevice), path);
    if (!strcmp(g_modern.vkDevice, "\x01")) {
        lstrcpyA(g_modern.vkDevice, "auto");
        platIniWrite("Vulkan", "Device", g_modern.vkDevice, path);
    }
    if (!_stricmp(g_modern.vkDevice, "auto"))
        g_modern.vkDevice[0] = 0;
    GetPrivateProfileStringA("Vulkan", "PresentMode", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "auto");
        platIniWrite("Vulkan", "PresentMode", scale, path);
    }
    g_modern.vkPresent = !_stricmp(scale, "fifo") ? VKPRESENT_FIFO : !_stricmp(scale, "mailbox") ? VKPRESENT_MAILBOX
                         : !_stricmp(scale, "immediate") ? VKPRESENT_IMMEDIATE : VKPRESENT_AUTO;
    GetPrivateProfileStringA("Vulkan", "Validation", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "0");
        platIniWrite("Vulkan", "Validation", scale, path);
    }
    g_modern.vkValidation = atoi(scale) != 0;
    logMsg("Modern settings: [Vulkan] Device=%s PresentMode=%s Validation=%d",
           g_modern.vkDevice[0] ? g_modern.vkDevice : "auto",
           g_modern.vkPresent == VKPRESENT_FIFO ? "fifo" : g_modern.vkPresent == VKPRESENT_MAILBOX ? "mailbox"
           : g_modern.vkPresent == VKPRESENT_IMMEDIATE ? "immediate" : "auto", g_modern.vkValidation);
    /* Discord Rich Presence (added 2026-11-15, src\modern\discord.c): written when missing */
    GetPrivateProfileStringA("Modern", "Discord", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "1");
        platIniWrite("Modern", "Discord", scale, path);
    }
    g_modern.discord = atoi(scale) != 0;
    GetPrivateProfileStringA("Modern", "DiscordAppId", "", g_modern.discordAppId, sizeof(g_modern.discordAppId),
                             path);
    for (i = 0; g_modern.discordAppId[i]; i++)      /* a snowflake: digits only */
        if (g_modern.discordAppId[i] < '0' || g_modern.discordAppId[i] > '9')
            break;
    if (!g_modern.discordAppId[0] || g_modern.discordAppId[i]) {
        if (!g_modern.discordAppId[0]) {
            lstrcpyA(g_modern.discordAppId, "1571370043525038261");    /* the user's own Discord application */
            platIniWrite("Modern", "DiscordAppId", g_modern.discordAppId, path);
        } else
            lstrcpyA(g_modern.discordAppId, "1571370043525038261");
    }
    GetPrivateProfileStringA("Modern", "DiscordLanguage", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "auto");
        platIniWrite("Modern", "DiscordLanguage", scale, path);
    }
    g_modern.discordLang = !_stricmp(scale, "english") ? DCLANG_ENGLISH : !_stricmp(scale, "hungarian") ?
                           DCLANG_HUNGARIAN : !_stricmp(scale, "russian") ? DCLANG_RUSSIAN :
                           !_stricmp(scale, "polish") ? DCLANG_POLISH : DCLANG_AUTO;
    logMsg("Modern settings: Discord=%i DiscordAppId=%s DiscordLanguage=%s", g_modern.discord,
           g_modern.discordAppId, scale);
    /* the game's language (added 2026-11-15, lang.c crsLoadLanguage): english by default (the user's wish) */
    GetPrivateProfileStringA("Modern", "Language", "", scale, sizeof(scale), path);
    if (!scale[0]) {
        lstrcpyA(scale, "english");
        platIniWrite("Modern", "Language", scale, path);
    }
    if (!_stricmp(scale, "auto"))
        g_modern.language[0] = 0;               /* the registry's choice, as the original */
    else if (!_stricmp(scale, "english"))
        lstrcpyA(g_modern.language, "English");
    else if (!_stricmp(scale, "hungarian"))
        lstrcpyA(g_modern.language, "Hungarian");
    else if (!_stricmp(scale, "russian"))
        lstrcpyA(g_modern.language, "Russian");
    else
        lstrcpynA(g_modern.language, scale, sizeof(g_modern.language));    /* another table's name (a mod's) */
    logMsg("Modern settings: Language=%s", g_modern.language[0] ? g_modern.language : "auto");
    i = iniLayoutUpdate(path, 1);   /* what was just written gets its place and its description */
    if (i < 0)
        logMsg("Modern settings: %s could not be brought into the present layout", path);
    if (i > 0 && fresh) {           /* (the first start: the "old" file is only this start's own half-written one) */
        lstrcatA(path, ".old");
        platDeleteFile(path);
    }
    iniLayoutUnlock(lock);
}

/* MasterVolume (modern; the original keeps the master volume only on the primary buffer, never saved): applied after
 * the sound driver's start (gmevent.c event 10) and saved when the Options' Master volume slider moves */
void modernApplyMasterVolume(void)
{
    logLevel(5, "SND: MasterVolume %i applied (-mute %i)\n", g_modern.masterVolume, g_modern.mute);
    sndPrimarySetVolume((float)(g_modern.masterVolume - 100) * 0.2f);   /* the slider's own scale: (v - 100) * 0.2 dB */
}

void modernSaveMasterVolume(int v)
{
    char path[MAX_PATH], num[16], *slash;
    g_modern.masterVolume = v < 0 ? 0 : v > 100 ? 100 : v;
    platExePath(path, MAX_PATH - 16);
    slash = strrchr(path, '\\');
    if (slash)
        slash[1] = 0;
    lstrcatA(path, "RcCarsRe.ini");
    _snprintf(num, sizeof(num), "%i", g_modern.masterVolume);
    num[sizeof(num) - 1] = 0;
    platIniWrite("Modern", "MasterVolume", num, path);
}

/* the Mods screen's Apply (src\game\menumods.c) and a mod that disables itself (moddisable.c): the three keys into
 * RcCarsRe.ini next to the exe (only this file is written; the keys are read at the next start, g_modern keeps this
 * start's values) */
int modernSaveMods(int mods, const char *order, const char *disabled)
{
    char path[MAX_PATH], *slash;
    int ok;
    platExePath(path, MAX_PATH - 16);
    slash = strrchr(path, '\\');
    if (slash)
        slash[1] = 0;
    lstrcatA(path, "RcCarsRe.ini");
    ok = platIniWrite("Modern", "Mods", mods ? "1" : "0", path) &&
         platIniWrite("Modern", "ModOrder", order ? order : "", path) &&
         platIniWrite("Modern", "ModsDisabled", disabled ? disabled : "", path);
    logMsg("Mods: %s %s: Mods=%i ModOrder=%s ModsDisabled=%s", ok ? "written to" : "could not write", path,
           mods != 0, order ? order : "", disabled ? disabled : "");
    return ok;
}

/* HudScale: the 2D output from here to hudScaleEnd is scaled about the anchor, given in fractions of the screen
 * (rend.c rendHudScale); nothing with the scale 1 */
void hudScaleBegin(float anchorX, float anchorY)
{
    /* The HUD keeps the fitted canvas' 4:3 geometry. Edge-anchored parts follow the virtual edge selected by
     * UiEdgeAspect, not necessarily the physical edge: on a 32:9 display capped at 16:9 they stop at the same
     * positions as on a 16:9 display. r2dUiEdgeFractionX is relative to the logical canvas, so convert it to
     * pixels here; rend.c adds the physical 4:3 viewport offset afterwards. A centred item does not move. */
    {
        float edgeY = anchorY;
        float edgeOffsetX = r2dUiEdgeFractionX() * (float)g_screenW;
        if (edgeY < 0.0f)
            edgeY = 0.0f;
        else if (edgeY > 1.0f)
            edgeY = 1.0f;
        rendHudAnchorOffset((anchorX * 2.0f - 1.0f) * edgeOffsetX,
                           (edgeY * 2.0f - 1.0f) * (float)r2dUiOffsetY());
    }
    if (g_modern.hudScale != 1.0f && g_modern.hudScale > 0.0f)
        rendHudScale(anchorX * (float)g_screenW, anchorY * (float)g_screenH, g_modern.hudScale);
}

void hudScaleEnd(void)
{
    rendHudAnchorOffset(0.0f, 0.0f);
    rendHudScale(0.0f, 0.0f, 1.0f);
}

/* HudScale for a rectangle in pixels (x, y, width, height), about the same kind of anchor */
void hudScaleRect(float anchorX, float anchorY, float *x, float *y, float *w, float *h)
{
    float s = g_modern.hudScale, ax = anchorX * (float)g_screenW, ay = anchorY * (float)g_screenH;
    if (s == 1.0f || s <= 0.0f)
        return;
    *x = ax + (*x - ax) * s;
    *y = ay + (*y - ay) * s;
    *w = *w * s;
    *h = *h * s;
}

/* UiScale=auto: the factor from the 2D render size, called where the game sets it for good: rhw.c r2dInit (the
 * mode's start) and gmrender.c loadStep state 5 (the hardware's start / reset after a mode change, before message
 * 0x84 tells the screens the new size). Not from the VR eyes' temporary r2dSetScreen (gmscene.c drawViewVr): the
 * menus and the HUD are drawn at the desktop's size in VR too (its virtual screen / HUD quad show that picture), so
 * the desktop's factor stays (and the log is not flooded twice an eye). With UiAspectFix, use the fitted 4:3
 * canvas dimensions, not the physical widescreen backbuffer; this keeps pixel-sized text in the same proportion as
 * the menu geometry. A fixed UiScale is left alone. */
void modernUiScaleUpdate(int w, int h)
{
    float s, sh;
    if (!g_modern.uiScaleAuto || w <= 0 || h <= 0)
        return;
    if (g_modern.uiAspectFix && !g_modern.vr)
        r2dUiCanvas(w, h, &w, &h, NULL, NULL);
    s = (float)w / 1280.0f;
    sh = (float)h / 720.0f;
    if (sh < s)
        s = sh;
    s = s < 0.5f ? 0.5f : s > 8.0f ? 8.0f : s;
    g_modern.uiScale = s;
    logMsg("UiScale=auto: %g for %ix%i", (double)s, w, h);     /* (once or twice a start: r2dInit, loadStep 5) */
    fontHdRefresh(g_fontSmash20);   /* (HdFont pages made for another factor: again; before the fonts exist: nothing) */
    fontHdRefresh(g_fontSmash26);
}

/* the original's sizes: UiScale a fixed 1 (auto always takes the modern layouts, even where its factor is 1) */
int modernUiOriginal(void)
{
    return !g_modern.uiScaleAuto && g_modern.uiScale == 1.0f;
}

/* PauseFreeze: the race is paused (the gmp idle: the pause menu 0x4c73d0 pushed with flag 4, the quick pause
 * 0x4caa60) and the option asks that what the original keeps moving there stands too */
int modernPadSlot(int player)
{
    return inpSplitPadSlot(player);     /* (gminput.c: kbpad with one keyboard swaps the slots) */
}

int modernPaused(void)
{
    return g_modern.pauseFreeze && gmpIsGMPIdle();
}

float modernGameDt(void)
{
    return modernPaused() ? 0.0f : g_gmp.dt;
}

/* the modern effects' clock: the frames' dt summed while the gmp is not idle */
static double s_modernClock;

double modernClock(void)
{
    return s_modernClock;
}

void modernClockTick(void)
{
    if (!gmpIsGMPIdle())
        s_modernClock += (double)g_gmp.dt;
}

/* the main window covers the monitor without a frame */
int modernBorderless(void)
{
    return g_modern.display != DISPLAY_WINDOW;
}

/* the largest w:h rectangle centred in area */
void modernFitAspect(const RECT *area, int w, int h, RECT *out)
{
    int aw = area->right - area->left, ah = area->bottom - area->top, fw, fh;
    if (w <= 0 || h <= 0 || aw <= 0 || ah <= 0) {
        *out = *area;
        return;
    }
    if ((LONGLONG)aw * h > (LONGLONG)ah * w) {      /* wider than the picture: bars left and right */
        fh = ah;
        fw = MulDiv(ah, w, h);
    } else {
        fw = aw;
        fh = MulDiv(aw, h, w);
    }
    out->left = area->left + (aw - fw) / 2;
    out->top = area->top + (ah - fh) / 2;
    out->right = out->left + fw;
    out->bottom = out->top + fh;
}

/* DPI of the monitor the window is on (96 = 100 %); GetDpiForWindow exists from Windows 10 1607 */
static int windowDpi(HWND hwnd)
{
    return platWindowDpi(hwnd);     /* (the code moved to src\plat\platsys_win32.c unchanged) */
}

/* a size in the original's pixels -> pixels on this monitor */
int modernScale(HWND hwnd, int pixels)
{
    if (!g_modern.dpiScale)
        return pixels;
    return MulDiv(pixels, windowDpi(hwnd), 96);
}
