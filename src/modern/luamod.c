/* The mods' Lua scripts (modern, not in the original game: the original has no scripting for mods; the user's wish
 * 2026-11-15). RcCarsRe.ini [Mods] LuaScripts=1 switches it on, LuaBudget=<n> is the number of Lua instructions one
 * event call may run. The language is Lua 5.4.9 (third_party\lua, unmodified, MIT licence), compiled without its
 * io, os, package and debug libraries. docs\modding\LUA_SCRIPTING.en.md is the modders' reference.
 *
 * Loading: every mod that modfs.c loaded (folder or zip; the Mods screen's order, the lowest priority first, so a
 * higher one's onLoad runs after it) gets a lua_State of its own: the mods never see each other's globals. Its
 * entry scripts are the *.lua files of the mod's root and of its scripts\ folder (by name); files deeper down are
 * read only by rc.include. Then the script's global onLoad() runs.
 * The sandbox: base (without dofile / loadfile; load only text chunks; collectgarbage only "count"; print to the
 * log), table, string (without string.dump), math, utf8, coroutine, an os table with copies of clock / time / date,
 * and the rc table below. A custom allocator caps each state at LUA_MEM_LIMIT; a count hook aborts a call that runs
 * more than LuaBudget instructions. An error is logged (logErr: the log, the -dev console in red, the -dev overlay)
 * and the call is dropped; after LUA_MAX_ERRORS errors the mod's scripts are switched off (logged). A script
 * reads the race (rc.race, rc.car, rc.player, rc.screen) and acts locally (HUD items drawn this frame, one-shot
 * sounds, the log, its own settings file Saves\Mods\<mod>.ini next to the exe); the script of the running game mode
 * also decides about the race (needOwner, luamode.c), and every script can start, leave or pause a race, change its
 * speed and add spin to a car (rc.startRace, rc.leaveRace, rc.pause, rc.timeScale, rc.addSpin). Scripts can not write
 * files of the game, the mods or the player saves, but one can disable its own mod (rc.disableSelf). In a network race
 * the host's script of the mode decides, and what it decides is sent to the clients (netmode.c).
 *
 * Events: the script's global functions listed in pushSupportedEvents, called when they exist (their parameters are
 * in the reference). The race code calls the luaEv* hooks at the places named in luamod.h (after the original's own
 * work, never changing it); onOvertake is read from the places once a frame here. With no script loaded the hooks
 * return at once.
 * API 1.1 also has local effects (src\modern\luafx.c: rc.camera / cameraInfo, rc.fog, rc.sun, rc.lights, rc.water
 * with their rc.reset*; reset at the race's end, when the race is left and at a reload), the pad's feedback through
 * gamepad.c (rc.rumble, rc.lightBar, rc.triggers: never past the player's Rumble / LightBar / AdaptiveTriggers) and
 * rc.stats (Saves\Mods\<mod>.stats.ini next to the exe, at most STATS_MAX keys, written at the race's end, when the
 * race is left, at a reload and at the exit: whenever the mod's state is closed).
 *
 * Developer mode (-dev): `lua [<mod>] <code>` on the console; the folder mods' *.lua files are watched (once a
 * second) and a mod whose scripts changed is loaded again (hot reload). */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include "lua.h"
#include "plat.h"
#include "lauxlib.h"
#include "lualib.h"
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "modern.h"
#include "modfs.h"
#include "moddisable.h"
#include "modconv.h"
#include "dds.h"
#include "csi.h"
#include "tex.h"
#include "rhw.h"
#include "font.h"
#include "gamefont.h"
#include "snd.h"
#include "music.h"
#include "players.h"
#include "gmload.h"
#include "gmrdlg.h"
#include "race.h"
#include "racers.h"
#include "racelogic.h"
#include "devmode.h"
#include "vr.h"
#include "gamepad.h"
#include "gameinfo.h"
#include "luafx.h"
#include "luamod.h"
#include "luapage.h"
#include "luamode.h"
#include "modeitem.h"
#include "modcars.h"
#include "modtracks.h"
#include "r3dscene.h"
#include "roadcar.h"
#include "weather.h"
#include "night.h"
#include "ptlight.h"
#include "carparts.h"
#include "gmnet.h"
#ifdef RC_NATIVE_RENDER
#include "menu3d.h"
#include "hotreload.h"
#endif

#define LUA_MEM_LIMIT (64u << 20)   /* bytes per mod */
#define LUA_MAX_ERRORS 5            /* errors before a mod's scripts are switched off */
#define LUA_HOOK_STEP 1000          /* the count hook's step in instructions */
#ifdef RC_NATIVE_RENDER             /* (1.26 and 1.27 need the native renderer, so the other builds stay 1.25; rc.events
                                     * tells which later events they have) */
#define LUA_API_VERSION "1.31"
#else
#define LUA_API_VERSION "1.25"
#endif
/* (the API's history: 1.16, 2026-12-03: rc.weather, rc.carLamps, rc.carPart; 1.17, 2026-12-04:
                                 * rc.carLamps kind "siren"; 1.18, 2026-12-04: rc.checkpoint; 1.19, 2026-12-04:
                                 * rc.carTires; 1.20, 2026-12-05: rc.registerWeather, rc.weather's id; 1.21, 2026-12-05:
                                 * rc.veil; 1.22, 2026-12-07: onMenu "lobby", "nethost", "netjoin"; 1.23, 2026-12-11:
                                 * registerMode's objects, rc.modeItem and the class ModeItem;
                                 * 1.24, 2026-12-11: registerMode's tracks; 1.25, 2026-12-11: registerMode's
                                 * airTricks, rc.car().trick, onLanding; 1.26, 2026-12-13, native renderer only: rc.addLight, rc.objectPose;
                                 * 1.27, 2026-12-13, native renderer only: rc.menu3d, rc.menu3dCamera / Model / Light / Info,
                                 * onMenu3dFrame, onReload and the hot reload;
                                 * 1.28, 2026-12-29: registerWeather's hideNpcs list and rain.dust (every build),
                                 * rain.sizeMin / sizeMean / sizeMax / wind / drips and snow.carFill / trackFill
                                 * (native renderer only);
                                 * 1.29, 2026-12-30, every build: onProfile, rc.events;
                                 * 1.30, 2026-12-30, every build: native menu pages, Championship entries, career snapshots
                                 * and onCareer;
                                 * 1.31, 2027-01-02, every build: rc.mods, rc.disableSelf) */
#define STATS_MAX 1000              /* rc.stats keys per mod */
#define CARS_MAX 64                 /* the racers the per-car event state follows */
#define JUMP_MIN 0.25f              /* seconds in the air before onJump (bumps do not count) */
#define COLL_GAP 0.5                /* seconds: one onCollision per pair while the contact goes on */
#define HUD_MAX 512
#define MAX_TEX 64
#define MAX_SND 32

typedef struct LUATEX {
    char name[96];
    TEXTURE *tex;                   /* NULL: not found (asked once) */
    int own;                        /* made here (destroyed with the state) */
} LUATEX;

typedef struct LUASND {
    char name[96];
    void *wave;                     /* the RIFF WAVE PCM of the mod's own file, NULL: none of the mod's own */
    unsigned size;
    int game;                       /* the game's sound of that name */
    int missing;                    /* neither: warned once */
} LUASND;

typedef struct LUAMOD {
    char name[MAX_PATH];            /* modfs's name (without .zip) */
    int zip;
    int index;                      /* modfs's index (modsOwnInfo) */
    lua_State *L;                   /* NULL: no scripts, or switched off */
    size_t mem;                     /* bytes allocated by the state */
    long long used;                 /* instructions of the current call */
    int over;                       /* the current call ran over the budget */
    int warnedNear;                 /* "close to the budget" warned */
    int errors;
    int off;                        /* switched off after the errors */
    int depth;                      /* calls in progress (no events into a running call) */
    int incDepth;                   /* rc.include nesting */
    unsigned stamp;                 /* the folder's *.lua (hot reload) */
    int scripts;                    /* entry scripts loaded */
    char ini[MAX_PATH];             /* Saves\Mods\<name>.ini */
    LUAOPTION *opts;
    int nOpts;
    LUATEX tex[MAX_TEX];
    int nTex;
    LUASND snd[MAX_SND];
    int nSnd;
    char stats[MAX_PATH];           /* Saves\Mods\<name>.stats.ini */
    int statsLoaded;                /* the registry's "rc.stats" table was read from the file */
    int statsDirty;                 /* changed since the last write */
    int nStats;
    struct {                        /* (API 1.4) its sounds with handles (snd.c), stopped with the state / the race */
        unsigned h;
        int car;                    /* placed at a car (followed), -1 */
        int placed;                 /* placed in the world (car or pos) */
        char object[0x20];          /* (API 1.14) placed at the level's object of this name (followed), "" */
        float pos[3], minDist, maxDist;
    } loops[16];
    int loopsWarned;
} LUAMOD;

enum { HUD_TEXT, HUD_RECT, HUD_IMAGE };
typedef struct HUDITEM {
    int kind;
    float x, y, w, h;               /* 800 x 600 virtual units */
    unsigned color;
    float size;
    int align;                      /* 0 left, 1 centre, 2 right */
    float uv[4];
    TEXTURE *tex;
    char text[256];
} HUDITEM;

static LUAMOD *s_mods;
static int s_n;
static int s_started;
static HUDITEM s_hud[HUD_MAX];
static int s_nHud, s_hudFull;
static char s_menu[32] = "";
static int s_raceEnded;             /* onRaceEnd called for this race */
static double s_watchTime;
static int s_noCount;               /* the -dev console's errors are not counted against the mod */
/* API 1.1's per-car events (luaEvCarStep), the overtakes (read once a frame), the collisions' pairs, the pause */
static struct {
    int seen, ground, boost, jumped;
    float air;
} s_car[CARS_MAX];
static int s_place[CARS_MAX], s_placeOk;
static double s_pairTime[CARS_MAX][CARS_MAX + 1];   /* the last onCollision of a pair (the road cars: CARS_MAX) */
static int s_paused;                /* onPause called, onResume not yet */
static int s_inRace;                /* the race screen was up last frame */
static int s_againDue;              /* (API 1.4) "Race again": the release at the next frame */

static double nowSec(void)
{
    LARGE_INTEGER f, c;
    f.QuadPart = platCounterFreq();
    c.QuadPart = platCounter();
    return (double)c.QuadPart / (double)f.QuadPart;
}

static void raceEventsReset(void)
{
    memset(s_car, 0, sizeof(s_car));
    memset(s_pairTime, 0, sizeof(s_pairTime));
    s_placeOk = 0;
}

static LUAMOD *modOf(lua_State *L)
{
    return *(LUAMOD **)lua_getextraspace(L);
}

/* ---- the texts: UTF-8 of the scripts into the game table's code page ---- */

static int langIndex(void)
{
    if (!_stricmp(g_langName, "Hungarian"))
        return 1;
    if (!_stricmp(g_langName, "Russian"))
        return 2;
    if (!_strnicmp(g_langName, "Pol", 3))
        return 3;
    return 0;
}

static const char *const s_langCode[4] = {"en", "hu", "ru", "pl"};

static void toLanguage(const char *in, char *out, int size, int lang)
{
    static const UINT cp[4] = {1252, 1250, 1251, 1250};
    if (platUtf8ToCp(cp[lang], in, out, size) <= 0)
        lstrcpynA(out, in, size);           /* not UTF-8: as it is */
    out[size - 1] = 0;
}

static void toGame(const char *in, char *out, int size)
{
    toLanguage(in, out, size, langIndex());
}

/* Copy labels at registration, including the translations needed if the language changes later. */
void luaPageText(lua_State *L, int idx, char *out, int size, int lang)
{
    char buf[1024];
    int table = lua_istable(L, idx);
    size_t n;
    const char *s;
    idx = lua_absindex(L, idx);
    if (table) {
        int i;
        for (i = -1; i < 4; i++) {
            lua_pushstring(L, s_langCode[i < 0 ? lang : i]);
            if (lua_rawget(L, idx) != LUA_TNIL)
                break;
            lua_pop(L, 1);
        }
        if (i == 4)
            luaL_error(L, "page label needs a translation");
        idx = lua_gettop(L);
    }
    luaL_checktype(L, idx, LUA_TSTRING);
    s = lua_tolstring(L, idx, &n);
    if (n >= sizeof(buf) || strlen(s) != n)
        luaL_error(L, "invalid or oversized page text");
    toLanguage(s, buf, sizeof(buf), lang);
    if (strlen(buf) >= (size_t)size)
        luaL_error(L, "page text exceeds %d characters", size - 1);
    strcpy(out, buf);
    if (table)
        lua_pop(L, 1);
}

/* (exported for the game modes, luamode.h) */
int luaLangIndex(void)
{
    return langIndex();
}

void luaTextToGame(const char *utf8, char *out, int size)
{
    toGame(utf8, out, size);
}

/* the text of a language table at idx ({en = .., hu = .., ru = .., pl = ..}): the current language's, else the
 * English one, else the first string there is; a string (or number) as it is. Pushed (1), or nothing (0). */
static int pickText(lua_State *L, int idx)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) == LUA_TSTRING || lua_type(L, idx) == LUA_TNUMBER) {
        lua_pushstring(L, lua_tostring(L, idx));
        return 1;
    }
    if (lua_type(L, idx) != LUA_TTABLE)
        return 0;
    if (lua_getfield(L, idx, s_langCode[langIndex()]) == LUA_TSTRING)
        return 1;
    lua_pop(L, 1);
    if (lua_getfield(L, idx, "en") == LUA_TSTRING)
        return 1;
    lua_pop(L, 1);
    lua_pushnil(L);
    while (lua_next(L, idx)) {
        if (lua_type(L, -1) == LUA_TSTRING) {
            lua_remove(L, -2);
            return 1;
        }
        lua_pop(L, 1);
    }
    return 0;
}

/* the other way: a text of the game (its table's code page) into UTF-8 for the scripts */
static void fromGame(const char *in, char *out, int size)
{
    static const UINT cp[4] = {1252, 1250, 1251, 1250};
    if (platCpToUtf8(cp[langIndex()], in, out, size) <= 0)
        lstrcpynA(out, in, size);
    out[size - 1] = 0;
}

/* ---- the allocator, the budget, the calls ---- */

static void *luaAlloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
    LUAMOD *m = (LUAMOD *)ud;
    if (!ptr)
        osize = 0;
    if (nsize == 0) {
        free(ptr);
        m->mem -= osize;
        return NULL;
    }
    if (nsize > osize && m->mem - osize + nsize > LUA_MEM_LIMIT)
        return NULL;                        /* Lua raises "not enough memory" */
    ptr = realloc(ptr, nsize);
    if (ptr)
        m->mem = m->mem - osize + nsize;
    return ptr;
}

static void luaHook(lua_State *L, lua_Debug *ar)
{
    LUAMOD *m = modOf(L);
    (void)ar;
    m->used += LUA_HOOK_STEP;
    if (m->used > (long long)g_modern.luaBudget) {
        m->over = 1;
        luaL_error(L, "instruction budget exceeded (LuaBudget=%d)", g_modern.luaBudget);
    }
}

static void statsFlush(LUAMOD *m);
static void loopsStop(LUAMOD *m);
static void levelSoundReleaseFor(LUAMOD *m);
static LUAMOD *modeOwner(void);
static void pathForget(LUAMOD *m);
static void retexRelease(LUAMOD *m);

static void menuEntriesDrop(LUAMOD *m);         /* (API 1.9, below) */

static void closeState(LUAMOD *m)
{
    int i;
    if (m->L) {
        if (modeOwner() == m)
            modeReleaseResults();               /* (API 1.4: a held end ends at once) */
        modeUnregisterOwner(m->name, m->zip);   /* (API 1.4: its game modes; a running race keeps its copy) */
        modCarUnregisterOwner(m->name, m->zip); /* (API 1.6: its added cars) */
        menuEntriesDrop(m);                     /* (API 1.9: its main menu entries) */
        luaPagesDrop(m->L);
        modTrackUnregisterOwner(m->name, m->zip);   /* (API 1.10: its added tracks) */
        weatherUnregisterOwner(m->name, m->zip);    /* (API 1.20: its weathers) */
        loopsStop(m);                           /* (API 1.4: its looped sounds) */
        hudPartsRelease();                      /* (API 1.4: rc.hudParts) */
        retexRelease(m);                        /* (API 1.4: rc.replaceTexture) */
        levelSoundReleaseFor(m);                /* (API 1.4: rc.levelAmbient) */
        pathForget(m);                          /* (API 1.4: its camera path; luaFxReleaseControls frees the camera) */
#ifdef RC_NATIVE_RENDER
        menu3dOwnerGone(m->name);               /* (API 1.27, native renderer: its menu scene) */
#endif
        statsFlush(m);                      /* (rc.stats: written whenever the state goes) */
        lua_close(m->L);
        luaFxReleaseControls();             /* (API 1.2: a closed or switched-off script never leaves the game paused,
                                             * without its HUD, captured or with its camera) */
        luaFxCamSet(NULL);
    }
    m->statsLoaded = 0;
    m->statsDirty = 0;
    m->nStats = 0;
    m->L = NULL;
    for (i = 0; i < m->nTex; i++)
        if (m->tex[i].own && m->tex[i].tex)
            texDestroy(m->tex[i].tex);
    m->nTex = 0;
    for (i = 0; i < m->nSnd; i++)
        memFree(m->snd[i].wave);
    m->nSnd = 0;
    memFree(m->opts);
    m->opts = NULL;
    m->nOpts = 0;
    m->mem = 0;
    m->scripts = 0;
}

/* the mod's scripts closed until they are loaded again */
static void switchOff(LUAMOD *m)
{
    m->off = 1;
    s_nHud = 0;                             /* (this frame's items may point at its textures) */
    closeState(m);
}

/* an error of a call: logged (red on the -dev console and overlay), counted; the mod switched off after
 * LUA_MAX_ERRORS */
static void callError(LUAMOD *m, const char *what)
{
    const char *msg = lua_tostring(m->L, -1);
    char first[600];
    lstrcpynA(first, msg ? msg : "(error object is not a string)", sizeof(first));
    if (strchr(first, '\n'))
        *strchr(first, '\n') = 0;
    logErr("Lua [%s] %s: %s", m->name, what, first);
    if (msg && strchr(msg, '\n'))
        logLevel(5, "Lua [%s] %s: %s\n", m->name, what, msg);   /* (the traceback, in the log) */
    lua_pop(m->L, 1);
    if (s_noCount)
        return;
    if (++m->errors >= LUA_MAX_ERRORS) {
        logErr("Lua [%s]: mod scripts disabled after %i errors (fix them, then Apply in the Mods screen%s)",
               m->name, m->errors, g_dev ? " or save the file: hot reload" : "");
        switchOff(m);
    }
}

static int msgHandler(lua_State *L)
{
    const char *msg = lua_tostring(L, 1);
    if (!msg)
        msg = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
    luaL_traceback(L, L, msg, 1);
    return 1;
}

/* the function on the top with its nargs arguments below it ... called: 1 ok (nres results left), 0 failed, or the
 * mod disabled itself */
static int pcallBudget(LUAMOD *m, int nargs, int nres, const char *what)
{
    lua_State *L = m->L;
    int base = lua_gettop(L) - nargs, r;
    lua_pushcfunction(L, msgHandler);
    lua_insert(L, base);
    m->used = 0;
    m->over = 0;
    m->depth++;
    r = lua_pcall(L, nargs, nres, base);
    m->depth--;
    lua_remove(L, base);
    if (r != LUA_OK)
        callError(m, what);
    else if (!m->warnedNear && m->used * 10 > (long long)g_modern.luaBudget * 8) {
        m->warnedNear = 1;
        logWarn("Lua [%s] %s: close to the instruction budget (%lld of LuaBudget=%d)", m->name, what, m->used,
                g_modern.luaBudget);
    }
    if (m->L && !m->depth && modsDisableAsked(m->name, m->zip)) {
        switchOff(m);
        return 0;
    }
    return r == LUA_OK;
}

/* A failed onBack allows the page to close. A fifth error can destroy L inside pcallBudget. */
int luaPageCall(lua_State *L, int nargs, int back, const char *name)
{
    LUAMOD *m = modOf(L);
    int keep;
    if (m->depth || m->off) {
        lua_pop(L, nargs + 1);
        return 0;
    }
    if (!pcallBudget(m, nargs, back, name) || !back)
        return 0;
    keep = lua_isboolean(L, -1) && lua_toboolean(L, -1);
    lua_pop(L, 1);
    return keep;
}

/* the global function name pushed: 1 when there is one (else nothing pushed) */
static int getEvent(LUAMOD *m, const char *name)
{
    if (!m->L || m->off || m->depth)
        return 0;
    if (lua_getglobal(m->L, name) == LUA_TFUNCTION)
        return 1;
    lua_pop(m->L, 1);
    return 0;
}

/* ---- the sandbox's base functions ---- */

static void joinArgs(lua_State *L, char *out, int size)
{
    int n = lua_gettop(L), i;
    size_t at = 0;
    out[0] = 0;
    for (i = 1; i <= n; i++) {
        size_t l;
        const char *s = luaL_tolstring(L, i, &l);
        if (i > 1 && at + 1 < (size_t)size)
            out[at++] = '\t';
        if (at + l >= (size_t)size)
            l = (size_t)size - at - 1;
        memcpy(out + at, s, l);
        at += l;
        out[at] = 0;
        lua_pop(L, 1);
    }
}

static int fnPrint(lua_State *L)
{
    char buf[1000];
    joinArgs(L, buf, sizeof(buf));
    logMsg("Lua [%s]: %s", modOf(L)->name, buf);
    return 0;
}

static int fnWarn(lua_State *L)
{
    char buf[1000];
    joinArgs(L, buf, sizeof(buf));
    logWarn("Lua [%s] warning: %s", modOf(L)->name, buf);
    return 0;
}

static int fnCollect(lua_State *L)
{
    const char *opt = luaL_optstring(L, 1, "count");
    if (strcmp(opt, "count"))
        return luaL_error(L, "collectgarbage: only \"count\" is allowed in mod scripts");
    lua_pushnumber(L, (lua_Number)lua_gc(L, LUA_GCCOUNT, 0) + (lua_Number)lua_gc(L, LUA_GCCOUNTB, 0) / 1024.0);
    return 1;
}

/* load(text [, chunkname [, mode [, env]]]): text chunks only (a string; no binary chunks, no reader function) */
static int fnLoad(lua_State *L)
{
    size_t l;
    const char *s = luaL_checklstring(L, 1, &l);
    const char *name = luaL_optstring(L, 2, "=(load)");
    int r;
    if (!lua_isnoneornil(L, 3) && strcmp(luaL_checkstring(L, 3), "t"))
        return luaL_error(L, "load: only text chunks (mode \"t\") in mod scripts");
    r = luaL_loadbufferx(L, s, l, name, "t");
    if (r != LUA_OK) {
        luaL_pushfail(L);
        lua_insert(L, -2);
        return 2;
    }
    if (!lua_isnone(L, 4)) {
        lua_pushvalue(L, 4);
        if (!lua_setupvalue(L, -2, 1))
            lua_pop(L, 1);
    }
    return 1;
}

/* os.clock / os.time / os.date: copies of loslib's without the rest of os */
static int fnClock(lua_State *L)
{
    lua_pushnumber(L, (lua_Number)clock() / (lua_Number)CLOCKS_PER_SEC);
    return 1;
}

static int getField(lua_State *L, const char *key, int d, int need)
{
    int isnum, t = lua_getfield(L, -1, key);
    lua_Integer v = lua_tointegerx(L, -1, &isnum);
    lua_pop(L, 1);
    if (!isnum) {
        if (t != LUA_TNIL || need)
            return luaL_error(L, "os.time: field '%s' missing or not an integer", key);
        return d;
    }
    return (int)v;
}

static int fnTime(lua_State *L)
{
    time_t t;
    if (lua_isnoneornil(L, 1))
        t = time(NULL);
    else {
        struct tm ts;
        luaL_checktype(L, 1, LUA_TTABLE);
        lua_settop(L, 1);
        memset(&ts, 0, sizeof(ts));
        ts.tm_year = getField(L, "year", -1, 1) - 1900;
        ts.tm_mon = getField(L, "month", -1, 1) - 1;
        ts.tm_mday = getField(L, "day", -1, 1);
        ts.tm_hour = getField(L, "hour", 12, 0);
        ts.tm_min = getField(L, "min", 0, 0);
        ts.tm_sec = getField(L, "sec", 0, 0);
        ts.tm_isdst = -1;
        t = mktime(&ts);
    }
    if (t == (time_t)-1)
        luaL_pushfail(L);
    else
        lua_pushinteger(L, (lua_Integer)t);
    return 1;
}

static void setField(lua_State *L, const char *k, int v)
{
    lua_pushinteger(L, v);
    lua_setfield(L, -2, k);
}

static int fnDate(lua_State *L)
{
    const char *f = luaL_optstring(L, 1, "%c");
    time_t t = luaL_opt(L, (time_t)luaL_checkinteger, 2, time(NULL));
    struct tm tmv, *tp;
    luaL_Buffer b;
    int utc = *f == '!';
    if (utc)
        f++;
    tp = (utc ? gmtime_s(&tmv, &t) : localtime_s(&tmv, &t)) == 0 ? &tmv : NULL;
    if (!tp)
        return luaL_error(L, "os.date: the time can not be represented");
    if (!strcmp(f, "*t")) {
        lua_createtable(L, 0, 9);
        setField(L, "year", tp->tm_year + 1900);
        setField(L, "month", tp->tm_mon + 1);
        setField(L, "day", tp->tm_mday);
        setField(L, "hour", tp->tm_hour);
        setField(L, "min", tp->tm_min);
        setField(L, "sec", tp->tm_sec);
        setField(L, "yday", tp->tm_yday + 1);
        setField(L, "wday", tp->tm_wday + 1);
        lua_pushboolean(L, tp->tm_isdst > 0);
        lua_setfield(L, -2, "isdst");
        return 1;
    }
    luaL_buffinit(L, &b);
    for (; *f; f++) {
        char conv[4], out[256];
        size_t n;
        if (*f != '%') {
            luaL_addchar(&b, *f);
            continue;
        }
        if (!f[1] || !strchr("aAbBcdHIjmMpSUwWxXyYzZ%", f[1]))  /* (the CRT's strftime aborts on others) */
            return luaL_error(L, "os.date: invalid conversion specifier '%%%c'", f[1] ? f[1] : ' ');
        conv[0] = '%', conv[1] = f[1], conv[2] = 0;
        n = strftime(out, sizeof(out), conv, tp);
        luaL_addlstring(&b, out, n);
        f++;
    }
    luaL_pushresult(&b);
    return 1;
}

/* ---- rc: files of the own mod ---- */

static int fnReadFile(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *path = luaL_checkstring(L, 1);
    unsigned size = 0;
    char *d = (char *)modsOwnRead(m->index, path, &size);
    if (!d) {
        luaL_pushfail(L);
        lua_pushfstring(L, "%s: not in this mod", path);
        return 2;
    }
    lua_pushlstring(L, d, size);
    memFree(d);
    return 1;
}

/* rc.readUserFile(suffix) (API 1.2): the player's own file Saves\Mods\<mod>.<suffix> next to the exe (e.g.
 * "controls.ini": a copy that survives mod updates), or nil, message. Only that folder and the mod's own name:
 * suffix of letters, digits, _ . -, at most 40 */
static int fnReadUserFile(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *suf = luaL_checkstring(L, 1);
    char path[MAX_PATH], *dot;
    FILE *f;
    long n;
    size_t i, l = strlen(suf);
    luaL_Buffer b;
    if (!l || l > 40 || suf[0] == '.')
        return luaL_error(L, "rc.readUserFile: bad name '%s'", suf);
    for (i = 0; i < l; i++)
        if (!(isalnum((unsigned char)suf[i]) || suf[i] == '_' || suf[i] == '.' || suf[i] == '-') ||
            (suf[i] == '.' && suf[i + 1] == '.'))
            return luaL_error(L, "rc.readUserFile: bad name '%s' (letters, digits, _ . -)", suf);
    lstrcpynA(path, m->ini, sizeof(path));      /* Saves\Mods\<mod>[.zip].ini -> Saves\Mods\<mod>[.zip].<suffix> */
    dot = strrchr(path, '.');
    if (!dot || (size_t)(dot - path) + 1 + l + 1 > sizeof(path))
        return luaL_error(L, "rc.readUserFile: path too long");
    lstrcpyA(dot + 1, suf);
    if (!(f = fopen(path, "rb"))) {
        luaL_pushfail(L);
        lua_pushfstring(L, "%s: not there", path);
        return 2;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || n > (1 << 20)) {
        fclose(f);
        return luaL_error(L, "rc.readUserFile: %s is larger than 1 MB", path);
    }
    luaL_buffinit(L, &b);
    {
        char *p = luaL_prepbuffsize(&b, (size_t)n);
        size_t got = fread(p, 1, (size_t)n, f);
        luaL_addsize(&b, got);
    }
    fclose(f);
    luaL_pushresult(&b);
    return 1;
}

/* a script of the mod run (once: its results are kept in the registry's table "rc.loaded" by its key); results
 * on the stack, 1 ok; on failure an error message on the stack, 0 */
static int runScript(lua_State *L, const char *rel, int *nres)
{
    LUAMOD *m = modOf(L);
    char key[MAX_PATH], chunk[MAX_PATH + 64], *s;
    unsigned size = 0;
    char *d;
    int top;
    lstrcpynA(key, rel, sizeof(key));
    for (s = key; *s; s++)
        *s = *s == '/' ? '\\' : (*s >= 'A' && *s <= 'Z' ? (char)(*s - 'A' + 'a') : *s);
    lua_getfield(L, LUA_REGISTRYINDEX, "rc.loaded");
    if (lua_getfield(L, -1, key) != LUA_TNIL) {     /* already run: its result */
        lua_remove(L, -2);
        *nres = 1;
        return 1;
    }
    lua_pop(L, 2);
    if (m->incDepth > 16) {
        lua_pushfstring(L, "rc.include: %s: nested too deep", rel);
        return 0;
    }
    if (!(d = (char *)modsOwnRead(m->index, key, &size))) {
        lua_pushfstring(L, "rc.include: %s: not in this mod", rel);
        return 0;
    }
    _snprintf(chunk, sizeof(chunk), "@%s/%s", m->name, key);
    chunk[sizeof(chunk) - 1] = 0;
    for (s = chunk; *s; s++)
        if (*s == '\\')
            *s = '/';
    top = lua_gettop(L);
    if (luaL_loadbufferx(L, d, size, chunk, "t") != LUA_OK) {
        memFree(d);
        return 0;
    }
    memFree(d);
    m->incDepth++;
    lua_call(L, 0, 1);                      /* (errors go to the caller's pcall) */
    m->incDepth--;
    lua_getfield(L, LUA_REGISTRYINDEX, "rc.loaded");
    if (lua_isnil(L, -2)) {
        lua_pushboolean(L, 1);
        lua_replace(L, -3);
    }
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, key);
    lua_pop(L, 1);
    *nres = lua_gettop(L) - top;
    return 1;
}

static int fnInclude(lua_State *L)
{
    const char *rel = luaL_checkstring(L, 1);
    int n = 0;
    lua_settop(L, 1);
    if (!runScript(L, rel, &n))
        return lua_error(L);
    return n;
}

/* ---- rc: settings (Saves\Mods\<mod>.ini next to the exe, section [Settings]) ---- */

static void iniPath(LUAMOD *m)
{
    char dir[MAX_PATH], *slash, name[MAX_PATH], *c;
    platExePath(dir, MAX_PATH - 64);
    slash = strrchr(dir, '\\');
    if (slash)
        slash[1] = 0;
    lstrcpynA(name, m->name, sizeof(name));
    for (c = name; *c; c++)
        if (strchr("\\/:*?\"<>|", *c) || (unsigned char)*c < 32)
            *c = '_';
    _snprintf(m->ini, sizeof(m->ini), "%sSaves\\Mods\\%s%s.ini", dir, name, m->zip ? ".zip" : "");
    m->ini[sizeof(m->ini) - 1] = 0;
    _snprintf(m->stats, sizeof(m->stats), "%sSaves\\Mods\\%s%s.stats.ini", dir, name, m->zip ? ".zip" : "");
    m->stats[sizeof(m->stats) - 1] = 0;
}

/* a texture's name of an added track's picture / loading / shots / map (API 1.14): a key, or one under folders of
 * the mod's Textures ("maps\cuba_pic" or "maps/cuba_pic": the user keeps the tracks' pictures in Textures\maps);
 * no "..", no drive, no leading or doubled separator. texCopyName gives it with backslashes. */
static int texNameOk(const char *k)
{
    size_t n = strlen(k), i;
    if (!n || n > 63 || k[0] == '/' || k[0] == '\\' || strstr(k, ".."))
        return 0;
    for (i = 0; i < n; i++) {
        int sep = k[i] == '/' || k[i] == '\\';
        if (sep && (i + 1 == n || k[i + 1] == '/' || k[i + 1] == '\\'))
            return 0;
        if (!(sep || isalnum((unsigned char)k[i]) || k[i] == '_' || k[i] == '.' || k[i] == '-'))
            return 0;
    }
    return 1;
}

static void texCopyName(char *dst, const char *s, int size)
{
    lstrcpynA(dst, s ? s : "", size);
    for (; *dst; dst++)
        if (*dst == '/')
            *dst = '\\';
}

static int keyOk(const char *k)
{
    size_t n = strlen(k), i;
    if (!n || n > 63)
        return 0;
    for (i = 0; i < n; i++)
        if (!(isalnum((unsigned char)k[i]) || k[i] == '_' || k[i] == '.' || k[i] == '-'))
            return 0;
    return 1;
}

static int readSetting(LUAMOD *m, const char *key, char *out, int size)
{
    out[0] = 0;
    platIniGetString("Settings", key, "\x01", out, size, m->ini);
    return strcmp(out, "\x01") != 0;
}

/* Saves and Saves\Mods next to the exe made (for a file of that folder) */
static void makeModsDir(const char *file)
{
    char dir[MAX_PATH], *slash;
    lstrcpynA(dir, file, sizeof(dir));
    slash = strrchr(dir, '\\');
    if (slash) {
        *slash = 0;
        slash = strrchr(dir, '\\');
        if (slash) {
            *slash = 0;
            platMkdir(dir);    /* Saves */
            *slash = '\\';
        }
        platMkdir(dir);        /* Saves\Mods */
    }
}

static void writeSetting(LUAMOD *m, const char *key, const char *value)
{
    makeModsDir(m->ini);
    if (!platIniWrite("Settings", key, value, m->ini))
        logWarn("Lua [%s]: the setting %s can't be written to %s", m->name, key, m->ini);
}

/* a stored text pushed as the default's type: boolean, number or string */
static void pushTyped(lua_State *L, const char *s, int type)
{
    if (type == LUA_TBOOLEAN)
        lua_pushboolean(L, !_stricmp(s, "true") || !strcmp(s, "1") || !_stricmp(s, "on") || !_stricmp(s, "yes"));
    else if (type != LUA_TNUMBER || !lua_stringtonumber(L, s))
        lua_pushstring(L, s);           /* (lua_stringtonumber pushed the number when it read one) */
}

static const LUAOPTION *findOpt(LUAMOD *m, const char *key)
{
    int i;
    for (i = 0; i < m->nOpts; i++)
        if (!strcmp(m->opts[i].key, key))
            return &m->opts[i];
    return NULL;
}

static int fnSetting(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *key = luaL_checkstring(L, 1);
    char v[1100];
    int t = lua_type(L, 2);
    if (!keyOk(key))
        return luaL_error(L, "rc.setting: bad key '%s' (letters, digits, _ . -, at most 63)", key);
    if (netModeRole() == 2 && modeActive() && modeOwner() == m &&
        netModeOption(modeActiveDef()->id, key, v, sizeof(v))) {    /* (API 1.5: a network client, the host's value) */
        if (t == LUA_TNONE || t == LUA_TNIL) {
            const LUAOPTION *o = findOpt(m, key);
            t = o && o->type == LUAOPT_BOOL ? LUA_TBOOLEAN : o && o->type == LUAOPT_SLIDER ? LUA_TNUMBER :
                LUA_TSTRING;
        }
        pushTyped(L, v, t);
        return 1;
    }
    if (readSetting(m, key, v, sizeof(v))) {
        if (t == LUA_TNONE || t == LUA_TNIL) {      /* no default: an option's type, else a string */
            const LUAOPTION *o = findOpt(m, key);
            t = o && o->type == LUAOPT_BOOL ? LUA_TBOOLEAN : o && o->type == LUAOPT_SLIDER ? LUA_TNUMBER :
                LUA_TSTRING;
        }
        pushTyped(L, v, t);
        return 1;
    }
    if (t == LUA_TNONE || t == LUA_TNIL) {
        const LUAOPTION *o = findOpt(m, key);       /* an option's default */
        if (!o) {
            lua_pushnil(L);
            return 1;
        }
        pushTyped(L, o->def, o->type == LUAOPT_BOOL ? LUA_TBOOLEAN : o->type == LUAOPT_SLIDER ? LUA_TNUMBER :
                  LUA_TSTRING);
        return 1;
    }
    lua_pushvalue(L, 2);
    return 1;
}

static void valueText(lua_State *L, int idx, char *out, int size)
{
    if (lua_type(L, idx) == LUA_TBOOLEAN)
        lstrcpynA(out, lua_toboolean(L, idx) ? "true" : "false", size);
    else if (lua_type(L, idx) == LUA_TNUMBER) {
        if (lua_isinteger(L, idx))
            _snprintf(out, size, "%lld", (long long)lua_tointeger(L, idx));
        else
            _snprintf(out, size, "%.14g", (double)lua_tonumber(L, idx));
        out[size - 1] = 0;
    } else
        lstrcpynA(out, lua_tostring(L, idx) ? lua_tostring(L, idx) : "", size);
}

static int fnSetSetting(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *key = luaL_checkstring(L, 1);
    char v[1100];
    int t = lua_type(L, 2);
    if (!keyOk(key))
        return luaL_error(L, "rc.setSetting: bad key '%s' (letters, digits, _ . -, at most 63)", key);
    if (t == LUA_TNIL || t == LUA_TNONE) {
        writeSetting(m, key, NULL);
        return 0;
    }
    if (t != LUA_TBOOLEAN && t != LUA_TNUMBER && t != LUA_TSTRING)
        return luaL_error(L, "rc.setSetting: the value must be a boolean, a number or a string");
    if (t == LUA_TSTRING && lua_rawlen(L, 2) > 1000)
        return luaL_error(L, "rc.setSetting: the value is longer than 1000 bytes");
    valueText(L, 2, v, sizeof(v));
    if (strpbrk(v, "\r\n"))
        return luaL_error(L, "rc.setSetting: the value can't hold line breaks");
    writeSetting(m, key, v);
    return 0;
}

/* ---- rc.stats (API 1.1): Saves\Mods\<mod>.stats.ini next to the exe, apart from the settings and never in a
 * player save. Section [Stats]: key=<number> or key="<text>" (\\ \" \n \r escaped). Kept in the registry's table
 * "rc.stats" (read from the file at the first rc.stats call), written in one go when the state closes or at the
 * race's end / when the race is left (statsFlush), only when something changed. ---- */

/* the registry's table pushed; read from the file the first time (called inside a protected call) */
static void statsTable(LUAMOD *m)
{
    lua_State *L = m->L;
    FILE *f;
    char line[2300], val[2100];
    int inSec = 0, bad = 0;
    if (lua_getfield(L, LUA_REGISTRYINDEX, "rc.stats") == LUA_TTABLE)
        return;
    lua_pop(L, 1);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, "rc.stats");
    m->nStats = 0;
    m->statsLoaded = 1;
    if (!(f = fopen(m->stats, "rb")))
        return;
    while (fgets(line, sizeof(line), f)) {
        char *k = line, *eq, *v, *e;
        line[strcspn(line, "\r\n")] = 0;
        while (*k == ' ' || *k == '\t')
            k++;
        if (!*k || *k == ';' || *k == '#')
            continue;
        if (*k == '[') {
            inSec = !_strnicmp(k, "[Stats]", 7);
            continue;
        }
        if (!inSec || !(eq = strchr(k, '=')))
            continue;
        *eq = 0;
        v = eq + 1;
        for (e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--)
            *e = 0;
        while (*v == ' ' || *v == '\t')
            v++;
        if (!keyOk(k) || m->nStats >= STATS_MAX) {
            bad++;
            continue;
        }
        if (*v == '"') {
            size_t n = 0;
            for (v++; *v && *v != '"' && n + 1 < sizeof(val); v++) {
                if (*v == '\\' && v[1]) {
                    v++;
                    val[n++] = *v == 'n' ? '\n' : *v == 'r' ? '\r' : *v;
                } else
                    val[n++] = *v;
            }
            lua_pushlstring(L, val, n);
        } else if (!lua_stringtonumber(L, v)) {
            bad++;
            continue;
        }
        lua_setfield(L, -2, k);
        m->nStats++;
    }
    fclose(f);
    logLevel(5, "Lua [%s]: rc.stats: %i value(s) read from %s%s\n", m->name, m->nStats, m->stats,
             bad ? " (bad lines left out)" : "");
}

static int cmpKey(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* the file written (a protected call: the registry's table walked, the keys sorted) */
static int statsWriteL(lua_State *L)
{
    LUAMOD *m = modOf(L);
    static const char *keys[STATS_MAX];
    char tmp[MAX_PATH + 8];
    FILE *f;
    int n = 0, i;
    if (lua_getfield(L, LUA_REGISTRYINDEX, "rc.stats") != LUA_TTABLE)
        return 0;
    lua_pushnil(L);
    while (lua_next(L, 1)) {
        if (lua_type(L, -2) == LUA_TSTRING && n < STATS_MAX)
            keys[n++] = lua_tostring(L, -2);
        lua_pop(L, 1);
    }
    qsort((void *)keys, (size_t)n, sizeof(keys[0]), cmpKey);
    makeModsDir(m->stats);
    _snprintf(tmp, sizeof(tmp), "%s.tmp", m->stats);
    tmp[sizeof(tmp) - 1] = 0;
    if (!(f = fopen(tmp, "wb"))) {
        logWarn("Lua [%s]: rc.stats can't be written to %s", m->name, m->stats);
        return 0;
    }
    fprintf(f, "; the statistics of the mod %s (its scripts' rc.stats), written by RcCarsRe\r\n[Stats]\r\n", m->name);
    for (i = 0; i < n; i++) {
        lua_getfield(L, 1, keys[i]);
        if (lua_type(L, -1) == LUA_TNUMBER) {
            if (lua_isinteger(L, -1))
                fprintf(f, "%s=%lld\r\n", keys[i], (long long)lua_tointeger(L, -1));
            else
                fprintf(f, "%s=%.14g\r\n", keys[i], (double)lua_tonumber(L, -1));
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            size_t l, k;
            const char *s = lua_tolstring(L, -1, &l);
            fprintf(f, "%s=\"", keys[i]);
            for (k = 0; k < l; k++) {
                char c = s[k];
                if (c == '\\' || c == '"')
                    fputc('\\', f), fputc(c, f);
                else if (c == '\n')
                    fputs("\\n", f);
                else if (c == '\r')
                    fputs("\\r", f);
                else if (c)
                    fputc(c, f);
            }
            fputs("\"\r\n", f);
        }
        lua_pop(L, 1);
    }
    fclose(f);
    if (!platMoveReplace(tmp, m->stats)) {
        platDeleteFile(tmp);
        logWarn("Lua [%s]: rc.stats can't be written to %s", m->name, m->stats);
        return 0;
    }
    logLevel(5, "Lua [%s]: rc.stats: %i value(s) written to %s\n", m->name, n, m->stats);
    return 0;
}

static void statsFlush(LUAMOD *m)
{
    if (!m->L || !m->statsDirty)
        return;
    m->statsDirty = 0;
    lua_pushcfunction(m->L, statsWriteL);
    if (lua_pcall(m->L, 0, 0, 0) != LUA_OK) {
        logWarn("Lua [%s]: rc.stats: %s", m->name, lua_tostring(m->L, -1) ? lua_tostring(m->L, -1) : "error");
        lua_pop(m->L, 1);
    }
}

static const char *statsKey(lua_State *L, const char *fn)
{
    const char *key = luaL_checkstring(L, 1);
    if (!keyOk(key))
        luaL_error(L, "rc.stats.%s: bad key '%s' (letters, digits, _ . -, at most 63)", fn, key);
    return key;
}

/* rc.stats.get(key [, default]) */
static int fnStatsGet(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *key = statsKey(L, "get");
    lua_settop(L, 2);                       /* (no default: nil) */
    statsTable(m);
    if (lua_getfield(L, -1, key) == LUA_TNIL) {
        lua_pop(L, 1);
        lua_pushvalue(L, 2);
    }
    return 1;
}

/* the value on the top stored under key (nil deletes); the table at -2 */
static void statsPut(lua_State *L, LUAMOD *m, const char *key, const char *fn)
{
    int had, nil = lua_isnil(L, -1);
    had = lua_getfield(L, -2, key) != LUA_TNIL;
    lua_pop(L, 1);
    if (!had && !nil && m->nStats >= STATS_MAX)
        luaL_error(L, "rc.stats.%s: at most %d keys per mod", fn, STATS_MAX);
    lua_setfield(L, -2, key);
    m->nStats += !had && !nil ? 1 : had && nil ? -1 : 0;
    m->statsDirty = 1;
}

/* rc.stats.set(key, value): a number or a string (at most 1000 bytes); nil deletes */
static int fnStatsSet(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *key = statsKey(L, "set");
    int t = lua_type(L, 2);
    if (t != LUA_TNUMBER && t != LUA_TSTRING && t != LUA_TNIL && t != LUA_TNONE)
        return luaL_error(L, "rc.stats.set: the value must be a number or a string (nil deletes)");
    if (t == LUA_TSTRING && lua_rawlen(L, 2) > 1000)
        return luaL_error(L, "rc.stats.set: the value is longer than 1000 bytes");
    lua_settop(L, 2);
    statsTable(m);
    lua_pushvalue(L, 2);
    statsPut(L, m, key, "set");
    return 0;
}

/* rc.stats.add(key [, n = 1]): the number grown by n (a missing key counts as 0); the new value */
static int fnStatsAdd(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *key = statsKey(L, "add");
    lua_Number n = luaL_optnumber(L, 2, 1.0);
    int t;
    lua_settop(L, 2);
    statsTable(m);
    t = lua_getfield(L, -1, key);
    if (t != LUA_TNIL && t != LUA_TNUMBER)
        return luaL_error(L, "rc.stats.add: %s holds a string, not a number", key);
    if (t == LUA_TNIL) {
        lua_pop(L, 1);
        lua_pushinteger(L, 0);
    }
    if (lua_isinteger(L, -1) && lua_isinteger(L, 2))
        lua_pushinteger(L, lua_tointeger(L, -1) + lua_tointeger(L, 2));
    else if (lua_isinteger(L, -1) && !lua_isnil(L, 2))
        lua_pushnumber(L, (lua_Number)lua_tointeger(L, -1) + n);
    else if (lua_isinteger(L, -1))
        lua_pushinteger(L, lua_tointeger(L, -1) + 1);
    else
        lua_pushnumber(L, lua_tonumber(L, -1) + n);
    lua_remove(L, -2);
    lua_pushvalue(L, -1);
    lua_insert(L, 2);                       /* (the result kept below the table) */
    statsPut(L, m, key, "add");
    lua_settop(L, 2);
    return 1;
}

/* a label: a string, or a table by language ({en = "..", hu = "..", ru = "..", pl = ".."}) */
static void labelOf(lua_State *L, int idx, const char *fallback, char *out, int size)
{
    if ((lua_type(L, idx) == LUA_TSTRING || lua_type(L, idx) == LUA_TTABLE) && pickText(L, idx)) {
        toGame(lua_tostring(L, -1), out, size);     /* (API 1.4: English, then the first one, as the fallback) */
        lua_pop(L, 1);
        return;
    }
    toGame(fallback, out, size);
}

/* rc.options{ {key=, type="bool"|"slider"|"enum", label=, default=, min=, max=, step=, values={..}}, ... } */
static int fnOptions(lua_State *L)
{
    LUAMOD *m = modOf(L);
    LUAOPTION *o;
    int n, i, k;
    luaL_checktype(L, 1, LUA_TTABLE);
    n = (int)lua_rawlen(L, 1);
    if (n > 64)
        return luaL_error(L, "rc.options: at most 64 options");
    o = n ? (LUAOPTION *)memCalloc((size_t)n, sizeof(LUAOPTION)) : NULL;
    if (n && !o)
        return luaL_error(L, "rc.options: out of memory");
    for (i = 0; i < n; i++) {
        const char *type, *key;
        LUAOPTION *p = &o[i];
        lua_rawgeti(L, 1, i + 1);
        if (!lua_istable(L, -1)) {
            memFree(o);
            return luaL_error(L, "rc.options: entry %d is not a table", i + 1);
        }
        lua_getfield(L, -1, "key");
        key = lua_tostring(L, -1);
        if (!key || !keyOk(key)) {
            memFree(o);
            return luaL_error(L, "rc.options: entry %d: bad or missing key", i + 1);
        }
        lstrcpynA(p->key, key, sizeof(p->key));
        lua_pop(L, 1);
        lua_getfield(L, -1, "type");
        type = luaL_optstring(L, -1, "bool");
        p->type = !strcmp(type, "slider") ? LUAOPT_SLIDER : !strcmp(type, "enum") ? LUAOPT_ENUM : LUAOPT_BOOL;
        if (strcmp(type, "bool") && strcmp(type, "slider") && strcmp(type, "enum")) {
            memFree(o);
            return luaL_error(L, "rc.options: %s: type must be \"bool\", \"slider\" or \"enum\"", p->key);
        }
        lua_pop(L, 1);
        lua_getfield(L, -1, "perPlayer");       /* (API 1.5: not the host's value in a network race) */
        p->perPlayer = lua_toboolean(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, -1, "label");
        labelOf(L, lua_gettop(L), p->key, p->label, sizeof(p->label));
        lua_pop(L, 1);
        if (p->type == LUAOPT_SLIDER) {
            lua_getfield(L, -1, "min");
            p->min = luaL_optnumber(L, -1, 0);
            lua_getfield(L, -2, "max");
            p->max = luaL_optnumber(L, -1, 10);
            lua_getfield(L, -3, "step");
            p->step = luaL_optnumber(L, -1, 1);
            lua_pop(L, 3);
            if (!(p->max > p->min) || !(p->step > 0) || (p->max - p->min) / p->step > 1000) {
                memFree(o);
                return luaL_error(L, "rc.options: %s: needs min < max, step > 0, at most 1000 steps", p->key);
            }
        } else if (p->type == LUAOPT_ENUM) {
            lua_getfield(L, -1, "values");
            if (!lua_istable(L, -1) || !lua_rawlen(L, -1)) {
                memFree(o);
                return luaL_error(L, "rc.options: %s: an enum needs values = { ... }", p->key);
            }
            p->nValues = (int)lua_rawlen(L, -1) < LUAOPT_VALUES ? (int)lua_rawlen(L, -1) : LUAOPT_VALUES;
            for (k = 0; k < p->nValues; k++) {
                lua_rawgeti(L, -1, k + 1);
                valueText(L, -1, p->values[k], sizeof(p->values[k]));
                toGame(p->values[k], p->shown[k], sizeof(p->shown[k]));
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
            lua_getfield(L, -1, "labels");          /* (optional texts shown instead of the values) */
            if (lua_istable(L, -1))
                for (k = 0; k < p->nValues; k++) {
                    lua_rawgeti(L, -1, k + 1);
                    if (lua_isstring(L, -1) || lua_istable(L, -1))
                        labelOf(L, lua_gettop(L), p->values[k], p->shown[k], sizeof(p->shown[k]));
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
        }
        lua_getfield(L, -1, "default");
        if (!lua_isnil(L, -1))
            valueText(L, -1, p->def, sizeof(p->def));
        else if (p->type == LUAOPT_BOOL)
            lstrcpynA(p->def, "false", sizeof(p->def));
        else if (p->type == LUAOPT_SLIDER)
            _snprintf(p->def, sizeof(p->def), "%.14g", p->min);
        else
            lstrcpynA(p->def, p->values[0], sizeof(p->def));
        lua_pop(L, 2);
    }
    memFree(m->opts);
    m->opts = o;
    m->nOpts = n;
    logLevel(5, "Lua [%s]: %i option(s) declared (the Mods screen's Settings page)\n", m->name, n);
    return 0;
}

/* ---- rc: what the scripts read ---- */

static const char *raceState(void)
{
    int lap, place, fp, state = 0, count, gen;
    float elapsed = -1.0f;
    if (!gmRaceScreen())
        return "menu";
    if (resultsShowing())
        return "results";
    if (gmpIsGMPIdle())
        return "paused";
    racePlayerStatus(&lap, &place, &fp, &state, &count, &gen, &elapsed);
    if (state == 2)
        return "finished";
    return elapsed < 0.0f ? "prestart" : "racing";
}

static void pushRace(lua_State *L)
{
    int lap, place, fp, state, count = 0, gen;
    float elapsed = -1.0f;
    int in = gmRaceScreen() != NULL;
    GMMAP *map = in ? gmGetMap() : NULL;
    if (in)
        racePlayerStatus(&lap, &place, &fp, &state, &count, &gen, &elapsed);
    lua_createtable(L, 0, 8);
    lua_pushstring(L, map ? map->name : "");
    lua_setfield(L, -2, "track");
    lua_pushinteger(L, in ? gsGetTrack() + 1 : 0);
    lua_setfield(L, -2, "trackIndex");
    lua_pushinteger(L, in ? gsGetLaps() : 0);
    lua_setfield(L, -2, "laps");
    /* (API 1.1: the HUD's top timer, cockpit.c 0x4afed0; before GO -1) */
    lua_pushnumber(L, in && elapsed >= 0.0f ? cockpitHudTime(0) : -1.0);
    lua_setfield(L, -2, "time");
    lua_pushstring(L, raceState());
    lua_setfield(L, -2, "state");
    lua_pushinteger(L, in ? racersCarCount() : 0);
    lua_setfield(L, -2, "cars");
    lua_pushinteger(L, in ? gsGetMode() : 0);
    lua_setfield(L, -2, "mode");
    lua_pushinteger(L, in ? raceCpCount() : 0);
    lua_setfield(L, -2, "checkpoints");
}

static int fnRace(lua_State *L)
{
    pushRace(L);
    return 1;
}

/* racer i (0 ..) as a table, or nil */
static int pushCar(lua_State *L, int i)
{
    RACECAR *car = gmRaceScreen() ? racersCar(i) : NULL;
    int kind = 0, player = -1, gear = 0, place = 0, lap = 0;
    float kmh = 0.0f, lapTime = 0.0f, best = 2e6f;
    if (!car || !racersScriptInfo(i, &kind, &player, &gear, &kmh)) {
        lua_pushnil(L);
        return 1;
    }
    raceGetRacer(car, &place, NULL, &lapTime, &best, &lap);
    lua_createtable(L, 0, 16);
    lua_pushinteger(L, i + 1);
    lua_setfield(L, -2, "index");
    lua_pushnumber(L, car->matrix ? car->matrix[12] : 0.0f);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, car->matrix ? car->matrix[13] : 0.0f);
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, car->matrix ? car->matrix[14] : 0.0f);
    lua_setfield(L, -2, "z");
    lua_pushnumber(L, kmh);
    lua_setfield(L, -2, "speed");
    lua_pushinteger(L, gear);
    lua_setfield(L, -2, "gear");
    {   /* (API 1.8) the time without a wheel on the ground and the vertical speed: a car with its own
         * physics step (the players'); 0 for the others */
        float air, vy;
        racersScriptAir(i, &air, &vy);
        lua_pushnumber(L, air);
        lua_setfield(L, -2, "airTime");
        lua_pushnumber(L, vy);
        lua_setfield(L, -2, "vy");
        if (car->matrix) {      /* (API 1.9) the car's forward and up axes, its angular velocity (world, rad/s) */
            static const char *const nm[3] = {"x", "y", "z"};
            float w[3];
            int a, k;
            racersScriptSpin(i, w, NULL);
            for (a = 0; a < 3; a++) {
                lua_createtable(L, 0, 3);
                for (k = 0; k < 3; k++) {
                    lua_pushnumber(L, a == 0 ? car->matrix[8 + k] : a == 1 ? car->matrix[4 + k] : w[k]);
                    lua_setfield(L, -2, nm[k]);
                }
                lua_setfield(L, -2, a == 0 ? "dir" : a == 1 ? "up" : "spin");
            }
        }
    }
    {   /* (API 1.25) the air tricks' turns of the current / last airtime (src\modern\airtrick.c; a local player's
         * car, zeros for the others) */
        static const char *const nm[3] = {"pitch", "roll", "yaw"};
        float tr[3];
        int active, k;
        racersScriptTrick(i, tr, &active);
        lua_createtable(L, 0, 4);
        lua_pushboolean(L, active);
        lua_setfield(L, -2, "active");
        for (k = 0; k < 3; k++) {
            lua_pushnumber(L, tr[k]);
            lua_setfield(L, -2, nm[k]);
        }
        lua_setfield(L, -2, "trick");
    }
    lua_pushinteger(L, lap);
    lua_setfield(L, -2, "lap");
    lua_pushnumber(L, lapTime);
    lua_setfield(L, -2, "lapTime");
    {   /* (API 1.1) the racer's race time (racelogic.c 0x4ea440: since GO, standing once it finished) */
        const RACERREC *rr = raceFindRacer(car);
        lua_pushnumber(L, rr ? rr->raceTime : 0.0f);
        lua_setfield(L, -2, "raceTime");
    }
    if (best < 1e6f) {
        lua_pushnumber(L, best);
        lua_setfield(L, -2, "bestLap");
    }
    lua_pushinteger(L, place + 1);
    lua_setfield(L, -2, "place");
    lua_pushboolean(L, kind == 0);
    lua_setfield(L, -2, "isPlayer");
    lua_pushboolean(L, kind == 1 || kind == 3);
    lua_setfield(L, -2, "isAi");
    lua_pushboolean(L, kind == 2);
    lua_setfield(L, -2, "isGhost");
    if (player >= 0) {
        lua_pushinteger(L, player + 1);
        lua_setfield(L, -2, "player");
    }
    lua_pushboolean(L, car->state == 2);
    lua_setfield(L, -2, "finished");
    lua_pushstring(L, car->name ? car->name : "");
    lua_setfield(L, -2, "name");
    if (i < MODE_CARS) {                    /* (API 1.4, the game modes) */
        unsigned con = modeContacts(i);
        int k, n = 0;
        lua_pushinteger(L, modeTeam(i));
        lua_setfield(L, -2, "team");
        lua_pushstring(L, modeCarModel(i));      /* ("" its own car) */
        lua_setfield(L, -2, "model");
        lua_pushinteger(L, modeCarPaint(i) + 1);    /* (0 its own) */
        lua_setfield(L, -2, "paint");
        lua_pushboolean(L, modeFrozen(i));
        lua_setfield(L, -2, "frozen");
        lua_newtable(L);
        for (k = 0; k < MODE_CARS; k++)
            if (con & (1u << k)) {
                lua_pushinteger(L, k + 1);
                lua_rawseti(L, -2, ++n);
            }
        lua_setfield(L, -2, "contacts");
    }
    return 1;
}

/* rc.formatTime(seconds [, "short"]): the game's own time text (gameinfo.c 0x49eca0: format 3 "m:ss.hh" as the
 * HUD's timer, "short" format 4 "m:ss"); a negative time with a "-" */
static int fnFormatTime(lua_State *L)
{
    float t = (float)luaL_checknumber(L, 1);
    const char *f = luaL_optstring(L, 2, "");
    char out[64];
    out[0] = t < 0.0f ? '-' : 0;
    timeFormat(fabsf(t), out + (t < 0.0f), !strcmp(f, "short") ? 4 : 3);
    lua_pushstring(L, out);
    return 1;
}

static int fnCar(lua_State *L)
{
    return pushCar(L, (int)luaL_checkinteger(L, 1) - 1);
}

static int fnPlayer(lua_State *L)
{
    int n = (int)luaL_optinteger(L, 1, 1);
    RACECAR *car = gmRaceScreen() && (n == 1 || n == 2) ? racersPlayerCar(n - 1) : NULL;
    if (!car) {
        lua_pushnil(L);
        return 1;
    }
    return pushCar(L, car->index);
}

static int fnScreen(lua_State *L)
{
    int mode = gmRaceScreen() ? gsGetMode() : 0;
    lua_createtable(L, 0, 5);
    lua_pushinteger(L, g_screenW);
    lua_setfield(L, -2, "w");
    lua_pushinteger(L, g_screenH);
    lua_setfield(L, -2, "h");
    lua_pushstring(L, s_menu);
    lua_setfield(L, -2, "menu");
    lua_pushboolean(L, g_modern.vr && vrRunning());
    lua_setfield(L, -2, "vr");
    lua_pushboolean(L, mode == 9 || mode == 10);
    lua_setfield(L, -2, "split");
    return 1;
}

/* ---- rc: the actions (all local: this frame's HUD, a sound, the log) ---- */

static unsigned colorArg(lua_State *L, int idx, unsigned def)
{
    if (lua_isnoneornil(L, idx))
        return def;
    if (lua_isinteger(L, idx))
        return (unsigned)(lua_tointeger(L, idx) & 0xffffffff);
    return (unsigned)(long long)luaL_checknumber(L, idx);
}

static HUDITEM *hudAdd(LUAMOD *m, int kind)
{
    HUDITEM *h;
    if (s_nHud >= HUD_MAX) {
        if (!s_hudFull)
            logWarn("Lua [%s]: more than %i HUD items this frame; the rest are dropped", m->name, HUD_MAX);
        s_hudFull = 1;
        return NULL;
    }
    h = &s_hud[s_nHud++];
    memset(h, 0, sizeof(*h));
    h->kind = kind;
    return h;
}

/* the HUD font and its scale for a text of `size` (as luaModsDraw draws it); NULL without a font */
static FONT *hudFont(float size, float *scale)
{
    FONT *f = g_fontSmash20 && fontReady(g_fontSmash20) ? g_fontSmash20 : g_sysFont;
    float base;
    if (!f || !fontReady(f))
        return NULL;
    base = f->scale > 0.0f ? f->scale : g_modern.uiScale;
    *scale = base * size * (g_modern.hudScale > 0.0f ? g_modern.hudScale : 1.0f);
    return f;
}

/* rc.hudText(x, y, text, color, size, align): align = "left" (default), "center" / "centre", "right", or (API 1.4)
 * a table {align = ...} */
static int fnHudText(lua_State *L)
{
    LUAMOD *m = modOf(L);
    float x = (float)luaL_checknumber(L, 1), y = (float)luaL_checknumber(L, 2);
    const char *t, *al = "left";
    HUDITEM *h;
    lua_settop(L, 6);                       /* (API 1.4 fix: luaL_tolstring pushes its string; with fewer than 6
                                             * arguments it landed on the size's / align's place) */
    if (lua_type(L, 6) == LUA_TSTRING)
        al = lua_tostring(L, 6);
    else if (lua_istable(L, 6)) {
        lua_getfield(L, 6, "align");
        if (lua_type(L, -1) == LUA_TSTRING)
            al = lua_tostring(L, -1);       /* (a literal kept by the table, which stays on the stack) */
        lua_pop(L, 1);
        if (strcmp(al, "center") && strcmp(al, "centre") && strcmp(al, "right"))
            al = "left";
    }
    t = luaL_tolstring(L, 3, NULL);
    if (!(h = hudAdd(m, HUD_TEXT)))
        return 0;
    h->x = x, h->y = y;
    h->color = colorArg(L, 4, 0xffffffffu);
    h->size = (float)luaL_optnumber(L, 5, 1.0);
    if (!(h->size > 0.05f && h->size < 20.0f))
        h->size = 1.0f;
    h->align = !strcmp(al, "center") || !strcmp(al, "centre") ? 1 : !strcmp(al, "right") ? 2 : 0;
    toGame(t, h->text, sizeof(h->text));
    return 0;
}

/* rc.textWidth(text [, size]) (API 1.4): the width of a rc.hudText text in the 800 x 600 units, at the size (the
 * UI scale and HudScale included, as it is drawn) */
static int fnTextWidth(lua_State *L)
{
    char text[256];
    float size = (float)luaL_optnumber(L, 2, 1.0), scale, keep;
    FONT *f = hudFont(size > 0.05f && size < 20.0f ? size : 1.0f, &scale);
    int w;
    toGame(luaL_tolstring(L, 1, NULL), text, sizeof(text));
    if (!f || g_screenW <= 0) {
        lua_pushnumber(L, 0.0);
        return 1;
    }
    keep = f->scale;
    f->scale = scale;
    w = fontTextWidth(f, text, FONT_PROP);
    f->scale = keep;
    lua_pushnumber(L, (double)w * 800.0 / (double)g_screenW);
    return 1;
}

static int fnHudRect(lua_State *L)
{
    HUDITEM *h = hudAdd(modOf(L), HUD_RECT);
    if (!h)
        return 0;
    h->x = (float)luaL_checknumber(L, 1), h->y = (float)luaL_checknumber(L, 2);
    h->w = (float)luaL_checknumber(L, 3), h->h = (float)luaL_checknumber(L, 4);
    h->color = colorArg(L, 5, 0x80000000u);
    return 0;
}

/* a picture file's bytes into a csi picture (.csi as it is; .png through WIC; .dds through dds.c) */
static csiPICTURE *pictureOf(const unsigned char *d, unsigned n, const char *what, LUAMOD *m)
{
    char err[160];
    unsigned size = 0;
    void *csi = NULL;
    csiPICTURE *pic;
    if (n >= 8 && !memcmp(d, "\x89PNG\r\n\x1a\n", 8)) {
        unsigned char *px = NULL;
        int w, h;
        if (!imgWicDecode(d, n, &w, &h, &px, err, sizeof(err))) {
            logWarn("Lua [%s]: %s can't be decoded (%s)", m->name, what, err);
            return NULL;
        }
        csi = imgMakeCsi(w, h, &px, 1, &size);
        memFree(px);
    } else if (imgIsHdr(d, n)) {            /* (.hdr / .exr: modimg.c) */
        unsigned char *px = NULL;
        int w, h;
        if (!imgHdrDecode(d, n, &w, &h, &px, err, sizeof(err))) {
            logWarn("Lua [%s]: %s can't be decoded (%s)", m->name, what, err);
            return NULL;
        }
        csi = imgMakeCsi(w, h, &px, 1, &size);
        memFree(px);
    } else if (n >= 4 && !memcmp(d, "DDS ", 4)) {
        DDSIMAGE img;
        if (!ddsDecode(d, n, &img, err, sizeof(err))) {
            logWarn("Lua [%s]: %s can't be decoded (%s)", m->name, what, err);
            return NULL;
        }
        csi = imgMakeCsi(img.width, img.height, img.level[0], img.mips, &size);
        ddsFree(&img);
    } else
        return csiLoadPictureMem(d, n);
    if (!csi)
        return NULL;
    pic = csiLoadPictureMem((const unsigned char *)csi, size);
    memFree(csi);
    return pic;
}

/* the texture of a name: the mod's own picture (the name as a path, with .png / .dds / .csi, also under
 * textures\), else the game's texture of that name; NULL (warned once) when neither */
static TEXTURE *textureOf(LUAMOD *m, const char *name)
{
    static const char *const ext[] = {"", ".png", ".dds", ".csi", ".hdr", ".exr"};
    static const char *const dir[] = {"", "textures\\"};
    char path[MAX_PATH];
    LUATEX *e;
    int i, k;
    for (i = 0; i < m->nTex; i++)
        if (!_stricmp(m->tex[i].name, name))
            return m->tex[i].tex;
    if (m->nTex >= MAX_TEX) {
        logWarn("Lua [%s]: more than %i HUD pictures; %s is not loaded", m->name, MAX_TEX, name);
        return NULL;
    }
    e = &m->tex[m->nTex++];
    memset(e, 0, sizeof(*e));
    lstrcpynA(e->name, name, sizeof(e->name));
    for (k = 0; k < 2 && !e->tex; k++)
        for (i = 0; i < 6 && !e->tex; i++) {
            unsigned size = 0;
            unsigned char *d;
            csiPICTURE *pic;
            _snprintf(path, sizeof(path), "%s%s%s", dir[k], name, ext[i]);
            path[sizeof(path) - 1] = 0;
            if (!(d = (unsigned char *)modsOwnRead(m->index, path, &size)))
                continue;
            pic = pictureOf(d, size, path, m);
            memFree(d);
            if (pic) {
                char tname[0x30];
                _snprintf(tname, sizeof(tname), "LuaTex%p_%i", (void *)m, m->nTex);
                tname[sizeof(tname) - 1] = 0;
                if ((e->tex = texCreate(tname, 3, 0)) != NULL) {
                    texSetPicture(e->tex, pic, 1);
                    if (!texLoad(e->tex, NULL)) {
                        texDestroy(e->tex);
                        e->tex = NULL;
                    } else
                        e->own = 1;
                }
                csiDestroyImage(pic);
                logLevel(5, "Lua [%s]: HUD picture %s from the mod's %s%s\n", m->name, name, path,
                         e->tex ? "" : " (can't be uploaded)");
            }
        }
    if (!e->tex && (e->tex = texFind(name)) == NULL && texFindFile(name, NULL)) {
        if ((e->tex = texCreate(name, 3, 0)) != NULL) {
            if (texLoad(e->tex, NULL))
                e->own = 1;
            else {
                texDestroy(e->tex);
                e->tex = NULL;
            }
        }
    }
    if (!e->tex)
        logWarn("Lua [%s]: rc.hudImage: texture %s not found (neither in the mod nor in the game)", m->name, name);
    return e->tex;
}

static int fnHudImage(lua_State *L)
{
    LUAMOD *m = modOf(L);
    float x = (float)luaL_checknumber(L, 1), y = (float)luaL_checknumber(L, 2);
    float w = (float)luaL_checknumber(L, 3), hh = (float)luaL_checknumber(L, 4);
    const char *name = luaL_checkstring(L, 5);
    TEXTURE *t = textureOf(m, name);
    HUDITEM *h;
    if (!t || !(h = hudAdd(m, HUD_IMAGE)))
        return 0;
    h->x = x, h->y = y, h->w = w, h->h = hh;
    h->tex = t;
    h->color = colorArg(L, 6, 0xffffffffu);
    h->uv[0] = (float)luaL_optnumber(L, 7, 0.0);
    h->uv[1] = (float)luaL_optnumber(L, 8, 0.0);
    h->uv[2] = (float)luaL_optnumber(L, 9, 1.0);
    h->uv[3] = (float)luaL_optnumber(L, 10, 1.0);
    return 0;
}

/* rc.playSound(name [, volume 0 .. 1]): the mod's own sound file (name as a path, with .wav / .ogg / .mp3 / .au,
 * also under sounds\ and sound\), else the game's sound of that name */
/* the mod's sound record of a name (its own file decoded once, else marked as the game's); NULL: no room */
static LUASND *soundOf(LUAMOD *m, const char *name)
{
    static const char *const ext[] = {"", ".wav", ".ogg", ".mp3", ".au"};
    static const char *const dir[] = {"", "sounds\\", "sound\\"};
    LUASND *e = NULL;
    int i, k;
    for (i = 0; i < m->nSnd; i++)
        if (!_stricmp(m->snd[i].name, name))
            e = &m->snd[i];
    if (!e) {
        LUASND tmp;
        memset(&tmp, 0, sizeof(tmp));
        lstrcpynA(tmp.name, name, sizeof(tmp.name));
        for (k = 0; k < 3 && !tmp.wave; k++)
            for (i = 0; i < 5 && !tmp.wave; i++) {
                char path[MAX_PATH], err[160];
                unsigned size = 0, out = 0;
                int conv = 0;
                unsigned char *d;
                const char *x;
                _snprintf(path, sizeof(path), "%s%s%s", dir[k], name, ext[i]);
                path[sizeof(path) - 1] = 0;
                if (!(d = (unsigned char *)modsOwnRead(m->index, path, &size)))
                    continue;
                x = strrchr(path, '.');
                tmp.wave = sndMakeWave(d, size, x ? x + 1 : "wav", &out, &conv, err, sizeof(err));
                tmp.size = out;
                memFree(d);
                if (!tmp.wave)
                    logWarn("Lua [%s]: rc.playSound: %s can't be decoded (%s)", m->name, path, err);
                else
                    logLevel(5, "Lua [%s]: sound %s from the mod's %s\n", m->name, name, path);
            }
        if (!tmp.wave)
            tmp.game = 1;
        if (m->nSnd < MAX_SND) {
            m->snd[m->nSnd] = tmp;
            e = &m->snd[m->nSnd++];
        } else {
            memFree(tmp.wave);
            logWarn("Lua [%s]: more than %i sounds; %s is not kept", m->name, MAX_SND, name);
            return NULL;
        }
    }
    return e;
}

static void loopsStop(LUAMOD *m)
{
    int i;
    for (i = 0; i < 16; i++)
        if (m->loops[i].h) {
            sndWaveStop(m->loops[i].h);
            m->loops[i].h = 0;
        }
}

/* once a frame: the placed sounds follow their car and the listeners (the cameras); finished ones are let go */
static void loopsPlace(LUAMOD *m)
{
    int i;
    for (i = 0; i < 16; i++) {
        float *p = m->loops[i].pos;
        if (!m->loops[i].h)
            continue;
        if (!sndWavePlaying(m->loops[i].h)) {
            m->loops[i].h = 0;
            continue;
        }
        if (!m->loops[i].placed)
            continue;
        if (m->loops[i].car >= 0) {
            RACECAR *c = gmRaceScreen() ? racersCar(m->loops[i].car) : NULL;
            if (c && c->matrix)
                memcpy(p, c->matrix + 12, 12);
        } else if (m->loops[i].object[0]) {     /* (API 1.14) */
            R3DINST *o = gmRaceScreen() && g_scene ? instFindName(g_scene, m->loops[i].object) : NULL;
            if (o)
                memcpy(p, o->matrix + 12, 12);
        }
        sndWavePlace(m->loops[i].h, p, m->loops[i].minDist, m->loops[i].maxDist);
    }
}

/* a {x, y, z} (or {x =, y =, z =}) at field k of the table at t */
static int vecField(lua_State *L, int t, const char *k, float *out)
{
    int ok = 0, j;
    lua_getfield(L, t, k);
    if (lua_istable(L, -1)) {
        ok = 1;
        for (j = 0; j < 3; j++) {
            lua_rawgeti(L, -1, j + 1);
            if (!lua_isnumber(L, -1)) {
                lua_pop(L, 1);
                lua_getfield(L, -1, j == 0 ? "x" : j == 1 ? "y" : "z");
            }
            ok &= lua_isnumber(L, -1);
            out[j] = (float)lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return ok;
}

/* ---- rc.replaceTexture (API 1.4): a game texture's picture swapped for a mod file's while the script wants it ---- */

#define RETEX_MAX 64
static struct {
    char name[0x30];                /* the game texture's name */
    LUAMOD *owner;
    unsigned flags;                 /* its TEXF_KEEP before */
} s_retex[RETEX_MAX];
static int s_nRetex;

/* the game's own picture again: the swapped one dropped, the texture loaded from the game's (or a replacing mod's)
 * file as at the level's load; a texture that went with its level is only forgotten */
static void retexRestoreAt(int i)
{
    TEXTURE *t = texFind(s_retex[i].name);
    if (t) {
        texSetPicture(t, NULL, 0);
        t->flags = (t->flags & ~TEXF_KEEP) | (s_retex[i].flags & TEXF_KEEP);
        if (!texLoad(t, NULL))
            logWarn("Lua: rc.restoreTexture: %s could not be loaded again", s_retex[i].name);
    }
    logLevel(5, "Lua: texture %s restored%s\n", s_retex[i].name, t ? "" : " (gone with its level)");
    s_retex[i] = s_retex[--s_nRetex];
}

/* every swap of a mod (NULL: of every mod) restored */
static void retexRelease(LUAMOD *m)
{
    int i;
    for (i = s_nRetex - 1; i >= 0; i--)
        if (!m || s_retex[i].owner == m)
            retexRestoreAt(i);
}

/* rc.replaceTexture(gameTexture, modFile): the game texture of that name shows the mod's picture (.png / .dds / .csi,
 * the name as a path, also under textures\ or skins\) with its own mip levels as the game makes them; true when
 * done. Kept through a texture reload (the picture is kept with the texture); given back by rc.restoreTexture(name),
 * rc.restoreTextures(), and when the race is left, at Race again, at a reload and when the mod's scripts stop. */
static int fnReplaceTexture(lua_State *L)
{
    static const char *const ext[] = {"", ".png", ".dds", ".csi", ".hdr", ".exr"};
    static const char *const dir[] = {"", "textures\\", "skins\\"};
    LUAMOD *m = modOf(L);
    const char *name = luaL_checkstring(L, 1), *file = luaL_checkstring(L, 2);
    TEXTURE *t = texFind(name);
    csiPICTURE *pic = NULL;
    char path[MAX_PATH];
    int i, k, at = -1, ok;
    if (!t) {
        logWarn("Lua [%s]: rc.replaceTexture: no game texture %s is loaded now", m->name, name);
        lua_pushboolean(L, 0);
        return 1;
    }
    for (k = 0; k < 3 && !pic; k++)
        for (i = 0; i < 6 && !pic; i++) {
            unsigned size = 0;
            unsigned char *d;
            _snprintf(path, sizeof(path), "%s%s%s", dir[k], file, ext[i]);
            path[sizeof(path) - 1] = 0;
            if ((d = (unsigned char *)modsOwnRead(m->index, path, &size)) != NULL) {
                pic = pictureOf(d, size, path, m);
                memFree(d);
            }
        }
    if (!pic) {
        logWarn("Lua [%s]: rc.replaceTexture: %s not found in the mod (or not a picture)", m->name, file);
        lua_pushboolean(L, 0);
        return 1;
    }
    for (i = 0; i < s_nRetex; i++)
        if (!_stricmp(s_retex[i].name, t->name))
            at = i;
    if (at < 0) {
        if (s_nRetex >= RETEX_MAX) {
            csiDestroyImage(pic);
            return luaL_error(L, "rc.replaceTexture: at most %d textures", RETEX_MAX);
        }
        at = s_nRetex++;
        lstrcpynA(s_retex[at].name, t->name, sizeof(s_retex[at].name));
        s_retex[at].flags = t->flags;
    }
    s_retex[at].owner = m;
    ok = texSetPicture(t, pic, 1) && texLoad(t, NULL);     /* (keep: a texture reload uploads it again) */
    csiDestroyImage(pic);
    logLevel(5, "Lua [%s]: texture %s shows the mod's %s%s\n", m->name, t->name, path, ok ? "" : " (upload failed)");
    if (!ok)
        retexRestoreAt(at);
    lua_pushboolean(L, ok);
    return 1;
}

/* rc.restoreTexture(gameTexture) / rc.restoreTextures(): the game's picture again (the latter: every one of the mod) */
static int fnRestoreTexture(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    int i;
    for (i = s_nRetex - 1; i >= 0; i--)
        if (!_stricmp(s_retex[i].name, name))
            retexRestoreAt(i);
    return 0;
}

static int fnRestoreTextures(lua_State *L)
{
    retexRelease(modOf(L));
    return 0;
}

/* rc.playSound(name [, volume]): once (true when it plays). (API 1.4) rc.playSound(name, {volume =, loop =, car =,
 * pos = {x, y, z}, minDist =, maxDist =, pan =, panTo = {x, y, z}}): its handle (false when it does not play):
 * looped until rc.stopSound(handle); placed at a car (it follows it) or a point as the game places its point
 * sounds (full volume within minDist (5) of the nearest camera, then down to -20 dB at maxDist (60) and no lower,
 * panned by its direction; in the split screen not panned); or panned (-1 .. 1) or towards a point. At most 16 a mod
 * at a time (more are left out with a warning); stopped when the race is left, at a reload and with the mod's state. */
static int fnPlaySound(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *name = luaL_checkstring(L, 1);
    double vol = 1.0;
    int loop = 0, slot = -1, i, tracked = lua_istable(L, 2), car = -1, placed = 0, panTo = 0, hasPan = 0;
    char object[0x20] = "";
    float dB, pos[3] = {0, 0, 0}, to[3], minDist = 5.0f, maxDist = 60.0f, pan = 0.0f;
    LUASND *e;
    unsigned h = 0;
    if (tracked) {
        lua_getfield(L, 2, "volume");
        vol = luaL_optnumber(L, -1, 1.0);
        lua_getfield(L, 2, "loop");
        loop = lua_toboolean(L, -1);
        lua_getfield(L, 2, "car");
        car = lua_isnil(L, -1) ? -1 : (int)luaL_checkinteger(L, -1) - 1;
        lua_getfield(L, 2, "minDist");
        minDist = (float)luaL_optnumber(L, -1, 5.0);
        lua_getfield(L, 2, "maxDist");
        maxDist = (float)luaL_optnumber(L, -1, 60.0);
        lua_getfield(L, 2, "pan");
        hasPan = lua_isnumber(L, -1);
        pan = (float)lua_tonumber(L, -1);
        lua_pop(L, 6);
        lua_getfield(L, 2, "object");      /* (API 1.14) a level object's name: the sound follows it */
        if (lua_isstring(L, -1))
            lstrcpynA(object, lua_tostring(L, -1), sizeof(object));
        lua_pop(L, 1);
        if (car >= 0) {
            RACECAR *c = gmRaceScreen() ? racersCar(car) : NULL;
            if (!c || !c->matrix)
                return luaL_error(L, "rc.playSound: no car %d in this race", car + 1);
            memcpy(pos, c->matrix + 12, 12);
            placed = 1;
        } else if (object[0]) {
            R3DINST *o = gmRaceScreen() && g_scene ? instFindName(g_scene, object) : NULL;
            if (!o)
                return luaL_error(L, "rc.playSound: no object %s in this level", object);
            memcpy(pos, o->matrix + 12, 12);
            placed = 1;
        } else
            placed = vecField(L, 2, "pos", pos);
        panTo = vecField(L, 2, "panTo", to);
        if (maxDist < minDist + 0.1f)
            maxDist = minDist + 0.1f;
    } else
        vol = luaL_optnumber(L, 2, 1.0);
    dB = vol <= 0.0001 ? -100.0f : vol >= 1.0 ? 0.0f : (float)(20.0 * log10(vol));
    if (!(e = soundOf(m, name)))
        return 0;
    if (tracked) {
        for (i = 0; i < 16 && slot < 0; i++)
            if (!m->loops[i].h || !sndWavePlaying(m->loops[i].h))
                slot = i;
        if (slot < 0) {                     /* (not an error: the sound is left out) */
            if (!m->loopsWarned++)
                logWarn("Lua [%s]: rc.playSound: more than 16 sounds with handles at a time; %s left out", m->name,
                        name);
            lua_pushboolean(L, 0);
            return 1;
        }
    }
    if (e->wave)
        h = sndPlayWaveH3((const unsigned char *)e->wave, e->size, dB, loop, placed);
    else if (!e->missing) {
        unsigned size = 0;
        unsigned char *d = tracked ? sndGameSoundFile(name, &size) : NULL;
        if (d) {
            h = sndPlayWaveH3(d, size, dB, loop, placed);
            memFree(d);
        } else if (!tracked)
            h = (unsigned)sndPlayGameSound(name, dB);
        if (!h && sndRunning()) {
            e->missing = 1;
            logWarn("Lua [%s]: rc.playSound: sound %s not found (neither in the mod nor in the game)", m->name,
                    name);
        }
    }
    if (tracked && h) {
        m->loops[slot].h = h;
        m->loops[slot].car = car;
        m->loops[slot].placed = placed;
        lstrcpynA(m->loops[slot].object, car < 0 ? object : "", sizeof(m->loops[slot].object));
        memcpy(m->loops[slot].pos, pos, sizeof(pos));
        m->loops[slot].minDist = minDist;
        m->loops[slot].maxDist = maxDist;
        if (placed)
            sndWavePlace(h, pos, minDist, maxDist);
        else if (panTo)
            logLevel(5, "Lua [%s]: %s panned %+.2f (the direction's cosine to the camera's right)%c", m->name, name,
                     sndWavePanTo(h, to), 10);
        else if (hasPan)
            sndWavePan(h, pan);
        lua_pushinteger(L, (lua_Integer)h);
    } else
        lua_pushboolean(L, h != 0);
    return 1;
}

/* rc.leaveRace() (API 1.14): the race is left as the pause menu's Quit does it (0x4c7xxx pauseAbort: gmUnload(3),
 * nothing saved), at the start of the next frame; a single player race only. True when it is asked for. */
static int s_leaveDue;

static int fnLeaveRace(lua_State *L)
{
    int ok = gmRaceScreen() && (g_gameFlags & 0x20) && gsGetMode() != 7 && gsGetMode() != 8;
    if (ok)
        s_leaveDue = 1;
    lua_pushboolean(L, ok);
    return 1;
}

/* rc.stopSound(handle): a sound of rc.playSound{..} stopped */
static int fnStopSound(lua_State *L)
{
    LUAMOD *m = modOf(L);
    unsigned h = (unsigned)luaL_optinteger(L, 1, 0);
    int i;
    for (i = 0; i < 16; i++)
        if (h && m->loops[i].h == h) {
            sndWaveStop(h);
            m->loops[i].h = 0;
        }
    return 0;
}

/* a file name against a pattern of * and ? (any case) */
static int wildMatch(const char *p, const char *s)
{
    for (; *p; p++, s++) {
        if (*p == '*') {
            for (; *s; s++)
                if (wildMatch(p + 1, s))
                    return 1;
            return wildMatch(p + 1, s);
        }
        if (!*s || (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)))
            return 0;
    }
    return !*s;
}

/* rc.listModFiles(folder, pattern): (API 1.4) the mod's own files directly in that folder whose names match the
 * pattern (* and ?, any case), sorted; an empty one (or a .wav of 44 bytes or less: a header without sound) is left
 * out with a warning */
static int fnListModFiles(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *dir = luaL_checkstring(L, 1), *pat = luaL_optstring(L, 2, "*"), *dot = strrchr(pat, '.');
    char **list = NULL, folder[MAX_PATH];
    int n, i, k = 0, dl;
    lstrcpynA(folder, dir, sizeof(folder) - 1);
    for (i = 0; folder[i]; i++)
        if (folder[i] == '/')
            folder[i] = '\\';
    dl = (int)strlen(folder);
    if (dl && folder[dl - 1] != '\\')
        folder[dl++] = '\\', folder[dl] = 0;
    n = modsOwnList(m->index, dot && !strchr(dot, '*') && !strchr(dot, '?') ? dot + 1 : NULL, &list);
    lua_newtable(L);
    for (i = 0; i < n; i++) {
        const char *rel = list[i], *file = rel + dl;
        unsigned size = 0;
        void *d;
        if ((int)strlen(rel) <= dl || _strnicmp(rel, folder, (size_t)dl) || strchr(file, '\\') ||
            !wildMatch(pat, file))
            continue;
        d = modsOwnRead(m->index, rel, &size);
        memFree(d);
        if (!size || (size <= 44 && strlen(file) > 4 && !_stricmp(file + strlen(file) - 4, ".wav"))) {
            logWarn("Lua [%s]: rc.listModFiles: %s is empty (%u bytes): left out", m->name, rel, size);
            continue;
        }
        lua_pushstring(L, file);
        lua_rawseti(L, -2, ++k);
    }
    modsOwnListFree(list, n);
    return 1;
}

/* rc.levelAmbient(on [, music]): (API 1.4, the game modes) on = false mutes the level's ambience (the map's and its
 * objects' sounds, the sea, the streams; the cars, the effects and the scripts' sounds stay); music = dB for the
 * race's music (0 as set, -100 silent; the menus' music is never changed). Released when the race is left, at a
 * reload and when the mod's scripts stop. */
static int s_ambientOwner = -1;     /* the mod that changed them (its index in s_mods), -1 none */

static void levelSoundRelease(void)
{
    if (s_ambientOwner < 0)
        return;
    sndAmbientMute(0);
    musicDuck(0.0f);
    s_ambientOwner = -1;
}

static void levelSoundReleaseFor(LUAMOD *m)
{
    if (s_ambientOwner == (int)(m - s_mods))
        levelSoundRelease();
}

static int fnLevelAmbient(lua_State *L)
{
    LUAMOD *m = modOf(L);
    int on = lua_isnone(L, 1) ? 1 : lua_toboolean(L, 1);
    float music = (float)luaL_optnumber(L, 2, 0.0);
    if (!gmRaceScreen())
        return luaL_error(L, "rc.levelAmbient: only in a race");
    if (music > 0.0f)
        music = 0.0f;
    else if (music < -100.0f)
        music = -100.0f;
    sndAmbientMute(!on);
    musicDuck(music);
    s_ambientOwner = on && music == 0.0f ? -1 : (int)(m - s_mods);
    logLevel(5, "Lua [%s]: rc.levelAmbient(%s, music %+.0f dB)\n", m->name, on ? "on" : "off", music);
    return 0;
}

/* rc.padSound(name [, player [, volume]]) (API 1.1): the sound (the mod's own file or the game's, as rc.playSound)
 * through the player's DualSense / DualShock 4 speaker ([Controls] PadSpeaker, USB only: src\modern\padspk.c);
 * true when it plays */
static int fnPadSound(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *name = luaL_checkstring(L, 1);
    int player = (int)luaL_optinteger(L, 2, 1) - 1;
    float vol = (float)luaL_optnumber(L, 3, 1.0);
    LUASND *e = soundOf(m, name);
    char key[200];
    int ok = 0;
    if (player != 0 && player != 1)
        return luaL_error(L, "rc.padSound: player must be 1 or 2");
    vol = vol < 0.0f ? 0.0f : vol > 1.0f ? 1.0f : vol;
    if (e && e->wave) {
        _snprintf(key, sizeof(key), "%s:%s", m->name, name);
        key[sizeof(key) - 1] = 0;
        ok = padSpeakerPlay(player, key, (const unsigned char *)e->wave, e->size, vol);
    } else if (e)
        ok = padSpeakerPlayGame(player, name, vol);
    lua_pushboolean(L, ok);
    return 1;
}

/* rc.padHaptics(name [, player [, volume]]) (API 1.1): the sound on the player's DualSense voice coils ([Controls]
 * PadHaptics, src\modern\padspk.c); true when it plays */
static int fnPadHaptics(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *name = luaL_checkstring(L, 1);
    int player = (int)luaL_optinteger(L, 2, 1) - 1;
    float vol = (float)luaL_optnumber(L, 3, 1.0);
    LUASND *e = soundOf(m, name);
    char key[200];
    int ok = 0;
    if (player != 0 && player != 1)
        return luaL_error(L, "rc.padHaptics: player must be 1 or 2");
    vol = vol < 0.0f ? 0.0f : vol > 1.0f ? 1.0f : vol;
    if (e && e->wave) {
        _snprintf(key, sizeof(key), "%s:%s", m->name, name);
        key[sizeof(key) - 1] = 0;
        ok = padHapticsPlay(player, key, (const unsigned char *)e->wave, e->size, vol);
    } else if (e)
        ok = padHapticsPlayGame(player, name, vol);
    lua_pushboolean(L, ok);
    return 1;
}

/* ---- rc: API 1.1's local effects (src\modern\luafx.c) and the pad's feedback (gamepad.c) ---- */

/* a field of the table at idx as a number: 1 when there is one (finite) */
static int optNum(lua_State *L, int idx, const char *key, float *out)
{
    int ok = 0;
    if (lua_getfield(L, idx, key) != LUA_TNIL) {
        lua_Number v;
        if (!lua_isnumber(L, -1))
            return luaL_error(L, "%s: a number is needed", key);
        v = lua_tonumber(L, -1);
        if (!(v == v) || v > 1e9 || v < -1e9)
            return luaL_error(L, "%s: out of range", key);
        *out = (float)v;
        ok = 1;
    }
    lua_pop(L, 1);
    return ok;
}

/* a field of the table at idx as a vector: {x, y, z} or {x = , y = , z = }; 1 when there is one */
static int optVec(lua_State *L, int idx, const char *key, float *out)
{
    int i, ok = 0;
    if (lua_getfield(L, idx, key) != LUA_TNIL) {
        int t = lua_gettop(L);
        static const char *const xyz[3] = {"x", "y", "z"};
        if (!lua_istable(L, t))
            return luaL_error(L, "%s: a table {x, y, z} is needed", key);
        for (i = 0; i < 3; i++) {
            if (lua_rawgeti(L, t, i + 1) == LUA_TNIL) {
                lua_pop(L, 1);
                lua_getfield(L, t, xyz[i]);
            }
            if (!lua_isnumber(L, -1))
                return luaL_error(L, "%s: the component %s is not a number", key, xyz[i]);
            out[i] = (float)lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
        ok = 1;
    }
    lua_pop(L, 1);
    return ok;
}

static unsigned rgbArg(lua_State *L, int idx, const char *key, int *has)
{
    unsigned c = 0;
    *has = 0;
    if (lua_getfield(L, idx, key) != LUA_TNIL) {
        if (!lua_isnumber(L, -1))
            return (unsigned)luaL_error(L, "%s: a colour 0xRRGGBB is needed", key);
        c = (unsigned)(lua_tointeger(L, -1) & 0xffffff);
        *has = 1;
    }
    lua_pop(L, 1);
    return c;
}

/* rc.camera{pos =, offset =, target =, car =, fov =, blend =} / rc.camera(nil) */
static void pathStop(void);

static int fnCamera(lua_State *L)
{
    LUACAMREQ r;
    float car = 0.0f;
    pathStop();                             /* (API 1.4: a camera path ends) */
    if (lua_isnoneornil(L, 1)) {
        luaFxCamSet(NULL);
        return 0;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&r, 0, sizeof(r));
    r.car = -1;
    r.hasPos = optVec(L, 1, "pos", r.pos);
    r.hasOffset = optVec(L, 1, "offset", r.offset);
    r.hasTarget = optVec(L, 1, "target", r.target);
    if (optNum(L, 1, "car", &car)) {
        r.car = (int)car - 1;
        if (!gmRaceScreen() || !racersCar(r.car))
            return luaL_error(L, "rc.camera: car %d is not in the race", (int)car);
    }
    if (r.hasOffset && r.car < 0)
        return luaL_error(L, "rc.camera: offset needs car = <n>");
    if (optNum(L, 1, "fov", &r.fov) && (r.fov < 10.0f || r.fov > 150.0f))
        return luaL_error(L, "rc.camera: fov must be 10 .. 150 degrees");
    if (optNum(L, 1, "blend", &r.blend))
        r.blend = r.blend < 0.0f ? 0.0f : r.blend > 30.0f ? 30.0f : r.blend;
    optNum(L, 1, "roll", &r.roll);          /* (API 1.2) */
    luaFxCamSet(&r);
    return 0;
}

/* rc.cameraPath{points = {{pos =, target =, fov =, roll =}, ...}, duration =, ease =, blend =} (API 1.4): player 1's
 * race camera flies through the points (a Catmull-Rom curve through the places and through the targets; fov and
 * roll go linearly) in `duration` seconds of real time, `ease` = "inout" (default: slow at both ends), "in", "out" or
 * "linear", from the game's camera in `blend` seconds; then it stays at the last point until rc.camera / another
 * path / rc.cameraPath(nil) (back to the game's camera). At most 16 points; it ends with the race. */
#undef PATH_MAX                     /* (Linux: limits.h has one; this is the camera path's own) */
#define PATH_MAX 16
static struct {
    int on, n, ease;
    float pos[PATH_MAX][3], tgt[PATH_MAX][3], fov[PATH_MAX], roll[PATH_MAX];
    float t, dur, blend;
    LUAMOD *owner;
} s_path;

static void pathForget(LUAMOD *m)
{
    if (s_path.owner == m)
        s_path.on = 0, s_path.owner = NULL;
}

static void pathStop(void)
{
    if (s_path.on)
        luaFxCamSet(NULL);
    s_path.on = 0;
    s_path.owner = NULL;
}

static float catmull(float p0, float p1, float p2, float p3, float t)
{
    return 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                   (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t);
}

/* once a frame: the camera on its path */
static void pathFrame(float dt)
{
    LUACAMREQ r;
    float u, f;
    int seg, k, a, b, c, d, n = s_path.n;
    if (!s_path.on)
        return;
    if (!gmRaceScreen()) {
        pathStop();
        return;
    }
    s_path.t += dt;
    u = s_path.dur > 0.0f ? s_path.t / s_path.dur : 1.0f;
    if (u > 1.0f)
        u = 1.0f;
    if (s_path.ease == 1)                   /* inout */
        u = u * u * (3.0f - 2.0f * u);
    else if (s_path.ease == 2)              /* in */
        u = u * u;
    else if (s_path.ease == 3)              /* out */
        u = 1.0f - (1.0f - u) * (1.0f - u);
    f = u * (float)(n - 1);
    seg = (int)f;
    if (seg >= n - 1)
        seg = n - 2;
    f -= (float)seg;
    a = seg > 0 ? seg - 1 : 0, b = seg, c = seg + 1, d = seg + 2 < n ? seg + 2 : n - 1;
    memset(&r, 0, sizeof(r));
    r.car = -1;
    r.hasPos = r.hasTarget = 1;
    for (k = 0; k < 3; k++) {
        r.pos[k] = catmull(s_path.pos[a][k], s_path.pos[b][k], s_path.pos[c][k], s_path.pos[d][k], f);
        r.target[k] = catmull(s_path.tgt[a][k], s_path.tgt[b][k], s_path.tgt[c][k], s_path.tgt[d][k], f);
    }
    r.fov = s_path.fov[b] + (s_path.fov[c] - s_path.fov[b]) * f;
    if (r.fov > 0.0f && r.fov < 10.0f)
        r.fov = 10.0f;
    r.roll = s_path.roll[b] + (s_path.roll[c] - s_path.roll[b]) * f;
    r.blend = s_path.blend;
    luaFxCamSet(&r);
}

static int fnCameraPath(lua_State *L)
{
    const char *ease;
    int i, n;
    if (lua_isnoneornil(L, 1)) {
        pathStop();
        return 0;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!gmRaceScreen())
        return luaL_error(L, "rc.cameraPath: only in a race");
    lua_getfield(L, 1, "points");
    if (!lua_istable(L, -1) || (n = (int)lua_rawlen(L, -1)) < 1)
        return luaL_error(L, "rc.cameraPath: points = {{pos =, target =}, ...} needed");
    if (n > PATH_MAX)
        n = PATH_MAX;
    for (i = 0; i < n; i++) {
        int t;
        lua_rawgeti(L, -1, i + 1);
        t = lua_gettop(L);
        if (!lua_istable(L, t) || !vecField(L, t, "pos", s_path.pos[i]) || !vecField(L, t, "target", s_path.tgt[i]))
            return luaL_error(L, "rc.cameraPath: point %d needs pos = {x, y, z} and target = {x, y, z}", i + 1);
        lua_getfield(L, t, "fov");
        s_path.fov[i] = (float)luaL_optnumber(L, -1, 0.0);
        lua_getfield(L, t, "roll");
        s_path.roll[i] = (float)luaL_optnumber(L, -1, 0.0);
        lua_settop(L, t - 1);
    }
    lua_pop(L, 1);
    if (n == 1) {                           /* (one point: it stays there) */
        memcpy(s_path.pos[1], s_path.pos[0], 12), memcpy(s_path.tgt[1], s_path.tgt[0], 12);
        s_path.fov[1] = s_path.fov[0], s_path.roll[1] = s_path.roll[0];
        n = 2;
    }
    lua_getfield(L, 1, "duration");
    s_path.dur = (float)luaL_optnumber(L, -1, 10.0);
    lua_getfield(L, 1, "blend");
    s_path.blend = (float)luaL_optnumber(L, -1, 0.0);
    lua_getfield(L, 1, "ease");
    ease = luaL_optstring(L, -1, "inout");
    lua_pop(L, 3);
    s_path.ease = !strcmp(ease, "linear") ? 0 : !strcmp(ease, "in") ? 2 : !strcmp(ease, "out") ? 3 : 1;
    s_path.n = n;
    s_path.t = 0.0f;
    s_path.on = 1;
    s_path.owner = modOf(L);
    pathFrame(0.0f);
    return 0;
}

/* rc.cameraInfo(): {pos = {x, y, z}, dir = {x, y, z}, fov, override, blend} of player 1's race camera, or nil */
static int fnCameraInfo(lua_State *L)
{
    float p[3], d[3], fov, blend;
    int over, i;
    if (!gmRaceScreen() || !luaFxCamInfo(p, d, &fov, &over, &blend)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 5);
    lua_createtable(L, 3, 3);
    for (i = 0; i < 3; i++) {
        lua_pushnumber(L, p[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_pushnumber(L, p[0]), lua_setfield(L, -2, "x");
    lua_pushnumber(L, p[1]), lua_setfield(L, -2, "y");
    lua_pushnumber(L, p[2]), lua_setfield(L, -2, "z");
    lua_setfield(L, -2, "pos");
    lua_createtable(L, 3, 3);
    for (i = 0; i < 3; i++) {
        lua_pushnumber(L, d[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_pushnumber(L, d[0]), lua_setfield(L, -2, "x");
    lua_pushnumber(L, d[1]), lua_setfield(L, -2, "y");
    lua_pushnumber(L, d[2]), lua_setfield(L, -2, "z");
    lua_setfield(L, -2, "dir");
    lua_pushnumber(L, fov);
    lua_setfield(L, -2, "fov");
    lua_pushboolean(L, over);
    lua_setfield(L, -2, "override");
    lua_pushnumber(L, blend);
    lua_setfield(L, -2, "blend");
    return 1;
}

/* rc.fog{color =, near =, far =, density =} / rc.fog(nil) / rc.resetFog() */
static int fnFog(lua_State *L)
{
    LUAFOGREQ f;
    if (lua_isnoneornil(L, 1)) {
        luaFxFogSet(NULL);
        return 0;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&f, 0, sizeof(f));
    f.color = rgbArg(L, 1, "color", &f.hasColor);
    f.hasNear = optNum(L, 1, "near", &f.nearZ);
    f.hasFar = optNum(L, 1, "far", &f.farZ);
    f.hasDensity = optNum(L, 1, "density", &f.density);
    if (f.hasDensity && (f.density < 0.0f || f.density > 1.0f))
        return luaL_error(L, "rc.fog: density must be 0 .. 1 (per metre)");
    if (f.hasNear && f.hasFar && !(f.farZ > f.nearZ))
        return luaL_error(L, "rc.fog: far must be beyond near");
    luaFxFogSet(&f);
    {   /* (API 1.4) true when the game's fog shows: Config.gm VIDEO_UseFog and the Video options' fog */
        int v = 0, on = cfgGetInt(NULL, "VIDEO_UseFog", &v) && v && cfgGetInt("Video", "VIDEO_Fog", &v) && v;
        static int warned;
        if (!on && !warned) {
            warned = 1;
            logWarn("Lua [%s]: rc.fog: the game's fog is off (Options / Video), the script's fog does not show",
                    modOf(L)->name);
        }
        lua_pushboolean(L, on);
    }
    return 1;
}

static int fnResetFog(lua_State *L)
{
    (void)L;
    luaFxFogSet(NULL);
    return 0;
}

/* rc.checkpoint(n) (API 1.18, a modder's request): the track's checkpoint n (1 = cp_1, the start / finish line, as
 * onCheckpoint's index) as {index, name, x, y, z, distance}: its mark's place in the cars' world coordinates
 * (racelogic.c raceCpGet 0x4e9a00) and its distance along the track from cp_1 in metres; nil outside a race or for
 * a checkpoint the track does not have. A game mode with checkpoints = false still has them (only unused). */
static int fnCheckpoint(lua_State *L)
{
    int n = (int)luaL_checkinteger(L, 1);
    float pos[3], dist = 0.0f;
    char name[16];
    if (!gmRaceScreen() || !raceCpGet(n - 1, pos, &dist)) {
        lua_pushnil(L);
        return 1;
    }
    sprintf(name, "cp_%d", n);
    lua_createtable(L, 0, 6);
    lua_pushinteger(L, n);
    lua_setfield(L, -2, "index");
    lua_pushstring(L, name);
    lua_setfield(L, -2, "name");
    lua_pushnumber(L, pos[0]);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, pos[1]);
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, pos[2]);
    lua_setfield(L, -2, "z");
    lua_pushnumber(L, dist);
    lua_setfield(L, -2, "distance");
    return 1;
}

/* rc.weather() (API 1.16; 1.20): this race's weather (weather.c weatherActive): its row value (0 the track's own,
 * Default; also outside a Quick race) and its id ("default", or the id a mod registered) */
static int fnWeather(lua_State *L)
{
    int w = weatherActive();
    const char *id = weatherId(w);
    lua_pushinteger(L, w);
    lua_pushstring(L, id ? id : "default");
    return 2;
}

/* rc.registerWeather's readers: a table's field (absent: the default) */
static float wxNum(lua_State *L, int t, const char *k, float def)
{
    float v = def;
    if (lua_getfield(L, t, k) == LUA_TNUMBER)
        v = (float)lua_tonumber(L, -1);
    lua_pop(L, 1);
    return v;
}

static int wxBool(lua_State *L, int t, const char *k, int def)
{
    int v = def, ty = lua_getfield(L, t, k);
    if (ty == LUA_TBOOLEAN)
        v = lua_toboolean(L, -1);
    else if (ty == LUA_TNUMBER)
        v = lua_tonumber(L, -1) != 0;
    lua_pop(L, 1);
    return v;
}

static void wxStr(lua_State *L, int t, const char *k, char *out, int size, int sound)
{
    if (lua_getfield(L, t, k) == LUA_TSTRING) {
        const char *s = lua_tostring(L, -1);
        if (strlen(s) >= (size_t)size || (sound && !keyOk(s)))
            luaL_error(L, "rc.registerWeather: %s must be a name of letters, digits, _ . - (up to %d)", k, size - 1);
        lstrcpynA(out, s, size);
    }
    lua_pop(L, 1);
}

/* a colour: 0xRRGGBB or {r, g, b} (0 .. 255) */
static unsigned wxColor(lua_State *L, int t, const char *k, unsigned def)
{
    unsigned v = def;
    int ty = lua_getfield(L, t, k);
    if (ty == LUA_TNUMBER)
        v = (unsigned)lua_tointeger(L, -1) & 0xffffffu;
    else if (ty == LUA_TTABLE) {
        int i, top = lua_gettop(L);
        v = 0;
        for (i = 1; i <= 3; i++) {
            lua_Number c = (lua_rawgeti(L, top, i), lua_tonumber(L, -1));
            lua_pop(L, 1);
            v |= (unsigned)(c < 0 ? 0 : c > 255 ? 255 : c) << (24 - 8 * i);
        }
    }
    lua_pop(L, 1);
    return v;
}

/* a sub-table: its index (1: there; true counts as an empty one), 0 absent / false */
static int wxSub(lua_State *L, int t, const char *k)
{
    int ty = lua_getfield(L, t, k);
    if (ty == LUA_TTABLE)
        return lua_gettop(L);
    if (ty == LUA_TBOOLEAN && lua_toboolean(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        return lua_gettop(L);
    }
    lua_pop(L, 1);
    return 0;
}

/* rc.registerWeather{id =, name =, rain =, lightning =, textureSuffix =, sky =, fog =, veil =, overcast =, grip =,
 * hideNpcs =, lamps =, snow =, ice =} (API 1.20, 2026-12-05: since then the exe has no weather of its own - the
 * "weather" mod registers Rain, Storm, Fog, Night and Snow): a value of the Weather row, after the registered ones
 * (a known id: replaced), with the effects of weather.c / night.c / snow.c (weather.h WEATHERDEF; the reference
 * docs\modding\LUA_SCRIPTING.en.md). Call it from onLoad. */
static int fnRegisterWeather(lua_State *L)
{
    LUAMOD *m = modOf(L);
    WEATHERDEF d;
    const char *s;
    int k, sub;
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&d, 0, sizeof(d));
    lua_getfield(L, 1, "id");
    s = lua_tostring(L, -1);
    if (!s || !keyOk(s) || strlen(s) >= sizeof(d.id) || !_stricmp(s, "default"))
        return luaL_error(L, "rc.registerWeather: id must be a name of letters, digits, _ . - (up to 31), not \"default\"");
    lstrcpynA(d.id, s, sizeof(d.id));
    lua_pop(L, 1);
    lua_getfield(L, 1, "name");             /* a string (every language) or a language table */
    for (k = 0; k < 4; k++) {
        if (lua_type(L, -1) == LUA_TSTRING)
            lstrcpynA(d.name[k], lua_tostring(L, -1), sizeof(d.name[k]));
        else if (lua_type(L, -1) == LUA_TTABLE) {
            lua_getfield(L, -1, s_langCode[k]);
            if (lua_type(L, -1) == LUA_TSTRING)
                lstrcpynA(d.name[k], lua_tostring(L, -1), sizeof(d.name[k]));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    if ((sub = wxSub(L, 1, "rain")) != 0) {
        d.rain = 1;
        d.rainDrops = (int)wxNum(L, sub, "drops", 700.0f);
        d.rainFall = wxNum(L, sub, "fall", 7.5f);
        d.rainFull = wxBool(L, sub, "full", 0);
        d.rainCarSplashes = wxNum(L, sub, "carSplashes", 50.0f);
        d.rainVolume = wxNum(L, sub, "volume", -5.0f);
        wxStr(L, sub, "sound", d.rainSound, sizeof(d.rainSound), 1);
        d.rainSizeMin = wxNum(L, sub, "sizeMin", 0.5f);     /* (API 1.28) */
        d.rainSizeMean = wxNum(L, sub, "sizeMean", 1.3f);
        d.rainSizeMax = wxNum(L, sub, "sizeMax", 4.0f);
        d.rainWind = wxNum(L, sub, "wind", 1.0f);
        d.rainDrips = wxNum(L, sub, "drips", 1.0f);
        d.rainDust = wxNum(L, sub, "dust", wxBool(L, sub, "dust", 0) ? 1.0f : 0.0f);     /* (true or 0 .. 1) */
        if (!(d.rainSizeMin >= 0.1f && d.rainSizeMin <= d.rainSizeMean && d.rainSizeMean <= d.rainSizeMax &&
              d.rainSizeMax <= 8.0f && d.rainWind >= 0.0f && d.rainWind <= 4.0f && d.rainDrips >= 0.0f &&
              d.rainDrips <= 4.0f && d.rainDust >= 0.0f && d.rainDust <= 1.0f))
            return luaL_error(L, "rc.registerWeather: rain.sizeMin <= sizeMean <= sizeMax must be 0.1 .. 8 (mm), "
                                 "rain.wind and rain.drips 0 .. 4, rain.dust true or 0 .. 1");
        if (d.rainDrops < 1 || d.rainDrops > 1400 || !(d.rainFall >= 0.5f && d.rainFall <= 40.0f))
            return luaL_error(L, "rc.registerWeather: rain.drops must be 1 .. 1400, rain.fall 0.5 .. 40");
        lua_pop(L, 1);
    }
    if ((sub = wxSub(L, 1, "lightning")) != 0) {
        d.lightning = 1;
        d.strikeMin = wxNum(L, sub, "min", 5.0f);
        d.strikeMax = wxNum(L, sub, "max", 14.0f);
        if (!(d.strikeMin >= 0.5f && d.strikeMax >= d.strikeMin && d.strikeMax <= 600.0f))
            return luaL_error(L, "rc.registerWeather: lightning.min / max must be 0.5 <= min <= max <= 600 (s)");
        if (lua_getfield(L, sub, "thunder") == LUA_TSTRING) {
            wxStr(L, sub, "thunder", d.thunder[0], sizeof(d.thunder[0]), 1);
            d.nThunder = 1;
        } else if (lua_type(L, -1) == LUA_TTABLE) {
            int top = lua_gettop(L), i;
            for (i = 1; i <= WEATHER_THUNDERS; i++) {
                lua_rawgeti(L, top, i);
                s = lua_tostring(L, -1);
                if (s) {
                    if (!keyOk(s) || strlen(s) >= sizeof(d.thunder[0]))
                        return luaL_error(L, "rc.registerWeather: lightning.thunder: sound names (up to 31)");
                    lstrcpynA(d.thunder[d.nThunder++], s, sizeof(d.thunder[0]));
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 2);
    }
    wxStr(L, 1, "textureSuffix", d.texSuffix, sizeof(d.texSuffix), 1);
    if ((sub = wxSub(L, 1, "sky")) != 0) {
        d.skyTint = 1;
        d.skyKeep = wxNum(L, sub, "keep", 0.4f);
        d.skyDark = wxNum(L, sub, "dark", 0.72f);
        lua_pop(L, 1);
    }
    if ((sub = wxSub(L, 1, "fog")) != 0) {
        d.fog = 1;
        d.fogColor = wxColor(L, sub, "color", 0x80868cu);
        d.fogBlend = wxNum(L, sub, "blend", 0.5f);
        d.fogDensity = wxNum(L, sub, "density", 0.0f);
        lua_pop(L, 1);
    }
    if ((sub = wxSub(L, 1, "veil")) != 0) {
        d.veilColor = wxColor(L, sub, "color", 0x2a313au);
        d.veilAlpha = wxNum(L, sub, "alpha", 46.0f);
        d.veilByRain = wxBool(L, sub, "byRain", 0);
        lua_pop(L, 1);
    }
    d.overcast = wxBool(L, 1, "overcast", 0);
    d.grip = wxNum(L, 1, "grip", 1.0f);
    if (lua_getfield(L, 1, "hideNpcs") == LUA_TTABLE) {     /* (API 1.28: only these classes or models) */
        const int most = (int)(sizeof(d.hideList) / sizeof(d.hideList[0]));
        int top = lua_gettop(L), n = (int)lua_rawlen(L, top), i;
        if (n > most)
            return luaL_error(L, "rc.registerWeather: hideNpcs takes up to %d names", most);
        for (i = 0; i < n; i++) {
            if (lua_rawgeti(L, top, i + 1) != LUA_TSTRING || !lua_tostring(L, -1)[0] || strlen(lua_tostring(L, -1)) >= sizeof(d.hideList[0]))
                return luaL_error(L, "rc.registerWeather: hideNpcs must be true or a list of class or model names (up to %d characters)",
                                  (int)sizeof(d.hideList[0]) - 1);
            lstrcpynA(d.hideList[i], lua_tostring(L, -1), sizeof(d.hideList[0]));
            lua_pop(L, 1);
        }
        d.hideNpcs = n ? 2 : 0;
        lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
        d.hideNpcs = wxBool(L, 1, "hideNpcs", 0);
    }
    if ((sub = wxSub(L, 1, "lamps")) != 0) {
        d.lamps = 1;
        d.moon = wxBool(L, sub, "moon", 0);
        d.light[0] = d.moon ? 0.30f : 0.80f;
        d.light[1] = d.moon ? 0.34f : 0.82f;
        d.light[2] = d.moon ? 0.47f : 0.88f;
        if (lua_getfield(L, sub, "light") == LUA_TTABLE) {
            int top = lua_gettop(L), i;
            for (i = 0; i < 3; i++) {
                lua_rawgeti(L, top, i + 1);
                if (lua_type(L, -1) == LUA_TNUMBER)
                    d.light[i] = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 2);
    }
    if ((sub = wxSub(L, 1, "snow")) != 0) {
        d.snow = 1;
        d.snowFlakes = (int)wxNum(L, sub, "flakes", 2400.0f);
        d.snowCover = wxNum(L, sub, "cover", 0.85f);
        d.snowCoverMax = wxNum(L, sub, "coverMax", d.snowCover);
        d.snowCoverTime = wxNum(L, sub, "coverTime", 90.0f);
        d.snowGrip = wxNum(L, sub, "grip", 0.8f);
        d.snowSpin = wxNum(L, sub, "spin", 9.0f);
        d.tracks = wxBool(L, sub, "tracks", 1);
        if (lua_getfield(L, sub, "dust") != LUA_TNIL && !(lua_type(L, -1) == LUA_TBOOLEAN && !lua_toboolean(L, -1))) {
            d.dust = 1;
            d.dustColor = lua_type(L, -1) == LUA_TBOOLEAN ? 0xecf0f8u : wxColor(L, sub, "dust", 0xecf0f8u);
        }
        lua_pop(L, 1);
        d.snowCarFill = wxNum(L, sub, "carFill", 300.0f);       /* (API 1.28) */
        d.snowTrackFill = wxNum(L, sub, "trackFill", 180.0f);
        if (!(d.snowCarFill >= 1.0f && d.snowCarFill <= 36000.0f && d.snowTrackFill >= 1.0f && d.snowTrackFill <= 36000.0f))
            return luaL_error(L, "rc.registerWeather: snow.carFill and trackFill must be 1 .. 36000 (seconds)");
        if (d.snowFlakes < 0 || d.snowFlakes > 4000)
            return luaL_error(L, "rc.registerWeather: snow.flakes must be 0 .. 4000");
        lua_pop(L, 1);
    }
    if ((sub = wxSub(L, 1, "ice")) != 0) {
        d.freeze = 1;
        d.iceGrip = wxNum(L, sub, "grip", 0.25f);
        d.iceSpin = wxNum(L, sub, "spin", 16.0f);
        lua_pop(L, 1);
    }
    lstrcpynA(d.owner, m->name, sizeof(d.owner));
    d.ownerZip = m->zip;
    if (!weatherRegister(&d))
        return luaL_error(L, "rc.registerWeather: no room (at most %d weathers)", WEATHER_MAX - 1);
    lua_pushinteger(L, weatherFind(d.id));
    return 1;
}

#define CARLAMPS_MAX 12             /* (night.c NL_PART_MAX / 2: the places of a kind) */

/* rc.carLamps(car, kind, places, size) (API 1.16; the Night weather, src\modern\night.c nightCarLamps): a car
 * model's lamps instead of its model's FAR* / *LAMP* meshes and its body box. car: the model's name (a car
 * instance's, e.g. a registered model's, or its model root's, e.g. "OVERKILL_MERG"); kind "head" | "tail" |
 * "roof" | "siren" (1.17: beacons, lit - a flashing orange glow and its light - only while the car boosts); places: {{x, y, z}, ...} in the car's own metres (x right, y up, z forward, from its origin), at most 12
 * ({}: no lamps of that kind; nil: the automatic ones again); size: a lamp's diameter in metres (0.024 when left
 * out). Holds for the session, later races too. true when set, false when 32 cars already have their own. */
static int fnCarLamps(lua_State *L)
{
    static const char *const kinds[] = {"head", "tail", "roof", "siren", NULL};
    float pos[CARLAMPS_MAX][3], size;
    const char *car;
    int kind, n = -1, i, k;
    luaL_checktype(L, 1, LUA_TSTRING);
    car = lua_tostring(L, 1);
    if (!car[0])
        return luaL_error(L, "rc.carLamps: the car's model name is empty");
    kind = luaL_checkoption(L, 2, NULL, kinds);
    size = (float)luaL_optnumber(L, 4, 0.0);
    if (!(size >= 0.0f && size <= 1.0f))
        return luaL_error(L, "rc.carLamps: size must be 0 .. 1 (metres)");
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        n = (int)lua_rawlen(L, 3);
        if (n > CARLAMPS_MAX)
            return luaL_error(L, "rc.carLamps: at most %d %s lamps", CARLAMPS_MAX, kinds[kind]);
        for (i = 0; i < n; i++) {
            if (lua_rawgeti(L, 3, i + 1) != LUA_TTABLE)
                return luaL_error(L, "rc.carLamps: place %d is not {x, y, z}", i + 1);
            for (k = 0; k < 3; k++) {
                lua_Number v;
                int ok;
                lua_rawgeti(L, -1, k + 1);
                v = lua_tonumberx(L, -1, &ok);
                lua_pop(L, 1);
                if (!ok || !(v >= -10.0 && v <= 10.0))
                    return luaL_error(L, "rc.carLamps: place %d needs three numbers in metres (-10 .. 10)", i + 1);
                pos[i][k] = (float)v;
            }
            lua_pop(L, 1);
        }
    }
    lua_pushboolean(L, nightCarLamps(car, kind, (const float (*)[3])pos, n, size));
    return 1;
}

/* rc.carPart(car, "engine" | "booster" | "antenna", level, {move = {x, y, z}, rotate = {x, y, z}, scale = s})
 * (modern): an upgrade slot (engine level n = booster_<n>, booster level n = compressor_<n>) or the antenna (level
 * ignored, move only) of a car model placed in the model's space, as the car parts editor saves it
 * (scripts/lib/carparts.lua); src\modern\carparts.c */
static int fnCarPart(lua_State *L)
{
    static const char *const kinds[] = {"engine", "booster", "antenna", NULL};
    float v[2][3] = {{0, 0, 0}, {0, 0, 0}}, scale = 1.0f;
    const char *car = luaL_checkstring(L, 1), *keys[2] = {"move", "rotate"};
    int kind = luaL_checkoption(L, 2, NULL, kinds), level = (int)luaL_optinteger(L, 3, 1), j, k;
    char node[0x20];
    if (!car[0])
        return luaL_error(L, "rc.carPart: the car's model name is empty");
    if (kind < 2 && (level < 1 || level > 4))
        return luaL_error(L, "rc.carPart: level must be 1 .. 4");
    luaL_checktype(L, 4, LUA_TTABLE);
    for (j = 0; j < 2; j++) {
        if (lua_getfield(L, 4, keys[j]) == LUA_TTABLE)
            for (k = 0; k < 3; k++) {
                lua_Number x;
                int ok;
                lua_rawgeti(L, -1, k + 1);
                x = lua_tonumberx(L, -1, &ok);
                lua_pop(L, 1);
                if (!ok || !(x >= -1000.0 && x <= 1000.0))
                    return luaL_error(L, "rc.carPart: %s needs three numbers", keys[j]);
                v[j][k] = (float)x;
            }
        lua_pop(L, 1);
    }
    if (lua_getfield(L, 4, "scale") != LUA_TNIL)
        scale = (float)luaL_checknumber(L, -1);
    lua_pop(L, 1);
    if (!(scale > 0.01f && scale < 100.0f))
        return luaL_error(L, "rc.carPart: scale must be 0.01 .. 100");
    if (kind == 2) {
        strcpy(node, "ANTENNA");
        v[1][0] = v[1][1] = v[1][2] = 0.0f, scale = 1.0f;
    } else
        sprintf(node, kind == 0 ? "booster_%d" : "compressor_%d", level);
    lua_pushboolean(L, carPartSet(car, node, v[0], v[1], scale));
    return 1;
}

/* rc.carTires(car, texture) (API 1.19; src\modern\modcars.c modCarTiresApply): an added car model's tyre texture by
 * the tyre upgrade, as the game's cars change theirs (tire3 -> tire3_<n>): level 1 is `texture` (the one on the
 * model), levels 2 .. 4 are <texture>_2 .. <texture>_4 of the mod's Textures (a missing one: the level below) */
static int fnCarTires(lua_State *L)
{
    const char *car = luaL_checkstring(L, 1), *tex = luaL_checkstring(L, 2);
    if (!car[0] || !tex[0])
        return luaL_error(L, "rc.carTires: the car's model name and the texture's name are needed");
    lua_pushboolean(L, modCarTiresSet(car, tex));
    return 1;
}

/* rc.sun{dir = {x, y, z}} (towards the sun) / rc.sun{elevation =, azimuth =} (degrees) / rc.sun(nil) */
static int fnSun(lua_State *L)
{
    float d[3], el = 75.0f, az = 0.0f, l;
    if (lua_isnoneornil(L, 1)) {
        luaFxSunSet(NULL);
        return 0;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!optVec(L, 1, "dir", d)) {
        int hasEl = optNum(L, 1, "elevation", &el), hasAz = optNum(L, 1, "azimuth", &az);
        if (!hasEl && !hasAz)
            return luaL_error(L, "rc.sun: dir = {x, y, z} or elevation / azimuth (degrees) needed");
        el = el < -90.0f ? -90.0f : el > 90.0f ? 90.0f : el;
        d[0] = sinf(az * 0.017453292f) * cosf(el * 0.017453292f);
        d[1] = sinf(el * 0.017453292f);
        d[2] = cosf(az * 0.017453292f) * cosf(el * 0.017453292f);
    }
    l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(l > 1e-6f))
        return luaL_error(L, "rc.sun: dir must not be zero");
    luaFxSunSet(d);
    return 0;
}

static int fnResetSun(lua_State *L)
{
    (void)L;
    luaFxSunSet(NULL);
    return 0;
}

/* rc.lights{intensity =, color =}: the levels' point lights ([Lighting] PointLights=1); true when they are on */
static int fnLights(lua_State *L)
{
    float k = 1.0f;
    int hasK, hasC;
    unsigned c;
    if (lua_isnoneornil(L, 1)) {
        luaFxLightsSet(0, 1.0f, 0, 0);
        lua_pushboolean(L, g_modern.pointLights);
        return 1;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    hasK = optNum(L, 1, "intensity", &k);
    c = rgbArg(L, 1, "color", &hasC);
    if (hasK && (k < 0.0f || k > 8.0f))
        return luaL_error(L, "rc.lights: intensity must be 0 .. 8");
    luaFxLightsSet(hasK, k, hasC, c);
    lua_pushboolean(L, g_modern.pointLights);
    return 1;
}

static int fnResetLights(lua_State *L)
{
    (void)L;
    luaFxLightsSet(0, 1.0f, 0, 0);
    return 0;
}

#ifdef RC_NATIVE_RENDER
/* API 1.26 (native renderer preview) rc.addLight{level =, pos = {x, y, z}, color = 0xRRGGBB, intensity =, range =, dir = {x, y, z}, cone =}:
 * a light of a level (its file name without .sb), lit whenever that level runs (ptlight.c ptLightModAdd); a point
 * light, or with dir a spot of cone degrees (the full angle); the colour times intensity (0 .. 16) is what it adds at
 * its place, fading to nothing at range m. True when kept (at most 64 lights of all mods) */
static int fnAddLight(lua_State *L)
{
    float pos[3], dir[3], k = 1.0f, range = 5.0f, cone = 0.0f, rgb[3];
    int hasC, hasDir, i;
    unsigned c;
    const char *level;
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getfield(L, 1, "level");
    level = lua_tostring(L, -1);
    if (!level || !level[0] || strlen(level) >= 32)
        return luaL_error(L, "rc.addLight: level must be a level's name");
    /* (the level's string stays on the stack while it is used) */
    if (!optVec(L, 1, "pos", pos))
        return luaL_error(L, "rc.addLight: pos = {x, y, z} is needed");
    c = rgbArg(L, 1, "color", &hasC);
    if (!hasC)
        c = 0xffffff;
    optNum(L, 1, "intensity", &k);
    optNum(L, 1, "range", &range);
    optNum(L, 1, "cone", &cone);
    hasDir = optVec(L, 1, "dir", dir);
    if (!(k >= 0.0f && k <= 16.0f))
        return luaL_error(L, "rc.addLight: intensity must be 0 .. 16");
    if (!(range >= 0.1f && range <= 200.0f))
        return luaL_error(L, "rc.addLight: range must be 0.1 .. 200 m");
    if (hasDir && !(cone >= 1.0f && cone <= 179.0f))
        return luaL_error(L, "rc.addLight: a spot light's cone must be 1 .. 179 degrees");
    for (i = 0; i < 3; i++)
        rgb[i] = (float)((c >> (16 - 8 * i)) & 0xff) / 255.0f * k;
    i = ptLightModAdd(level, pos, rgb, range, hasDir ? dir : NULL,
                      hasDir ? cosf(cone * 0.5f * 3.14159265f / 180.0f) : 0.0f);
    lua_pushboolean(L, i >= 0);
    return 1;
}
#endif

/* rc.water{color = 0xRRGGBB (a tint), alpha = 0 .. 1 (times the sea's own)} */
static int fnWater(lua_State *L)
{
    float a = 1.0f;
    int hasA, hasC;
    unsigned c;
    if (lua_isnoneornil(L, 1)) {
        luaFxWaterSet(0, 0, 0, 1.0f);
        return 0;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    c = rgbArg(L, 1, "color", &hasC);
    hasA = optNum(L, 1, "alpha", &a);
    if (hasA && (a < 0.0f || a > 1.0f))
        return luaL_error(L, "rc.water: alpha must be 0 .. 1");
    luaFxWaterSet(hasC, c, hasA, a);
    return 0;
}

static int fnResetWater(lua_State *L)
{
    (void)L;
    luaFxWaterSet(0, 0, 0, 1.0f);
    return 0;
}

/* (1.21) rc.veil{color = 0xRRGGBB, alpha = 0 .. 1}: that colour over the finished 3D view, under the game's HUD and
 * the script's own; rc.veil(nil) takes it away. Dropped with the other scene overrides (luaFxResetAll). */
static int fnVeil(lua_State *L)
{
    float a = 0.5f;
    int hasC;
    unsigned c;
    if (lua_isnoneornil(L, 1)) {
        luaFxVeilSet(0);
        return 0;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    c = rgbArg(L, 1, "color", &hasC);
    optNum(L, 1, "alpha", &a);
    if (a < 0.0f || a > 1.0f)
        return luaL_error(L, "rc.veil: alpha must be 0 .. 1");
    if (!hasC)
        return luaL_error(L, "rc.veil: color is needed");
    luaFxVeilSet((unsigned)(a * 255.0f + 0.5f) << 24 | (c & 0xffffffu));
    return 0;
}

/* the optional player argument (1 or 2, default 1) as 0 / 1 */
static int playerArg(lua_State *L, int idx)
{
    int p = (int)luaL_optinteger(L, idx, 1);
    if (p != 1 && p != 2)
        return luaL_error(L, "player must be 1 or 2");
    return p - 1;
}

/* rc.rumble(strength 0 .. 1, seconds [, player]): a pulse while the player's car races; true when a pad feels it */
static int fnRumble(lua_State *L)
{
    float s = (float)luaL_checknumber(L, 1), sec = (float)luaL_checknumber(L, 2);
    lua_pushboolean(L, padScriptRumble(playerArg(L, 3), s, sec));
    return 1;
}

/* rc.lightBar(r, g, b [, player]) 0 .. 255 each / rc.lightBar(nil [, player]); true when a pad shows it */
static int fnLightBar(lua_State *L)
{
    if (lua_isnoneornil(L, 1)) {
        lua_pushboolean(L, padScriptLightBar(playerArg(L, 2), 0, 0, 0, 0));
        return 1;
    }
    lua_pushboolean(L, padScriptLightBar(playerArg(L, 4), 1, (int)luaL_checkinteger(L, 1),
                                         (int)luaL_checkinteger(L, 2), (int)luaL_checkinteger(L, 3)));
    return 1;
}

/* a trigger's effect: nil / "off", or {mode = "resistance", start = 0 .. 1, force = 0 .. 1} (the DualSense's
 * continuous resistance, effect mode 0x01, as gamepad.c's own) */
static int triggerArg(lua_State *L, int idx, const char *key, unsigned char *out)
{
    const char *mode;
    float start = 0.0f, force = 0.5f;
    int t = lua_getfield(L, idx, key);
    memset(out, 0, 11);
    out[0] = 0x05;
    if (t == LUA_TNIL || (t == LUA_TSTRING && !strcmp(lua_tostring(L, -1), "off"))) {
        lua_pop(L, 1);
        return t != LUA_TNIL;
    }
    if (t != LUA_TTABLE)
        return luaL_error(L, "rc.triggers: %s must be \"off\" or {mode = \"resistance\", start =, force =}", key);
    lua_getfield(L, -1, "mode");
    mode = luaL_optstring(L, -1, "resistance");
    if (strcmp(mode, "resistance") && strcmp(mode, "off"))
        return luaL_error(L, "rc.triggers: %s: mode must be \"resistance\" or \"off\"", key);
    lua_pop(L, 1);
    if (!strcmp(mode, "resistance")) {
        optNum(L, lua_gettop(L), "start", &start);
        optNum(L, lua_gettop(L), "force", &force);
        start = start < 0.0f ? 0.0f : start > 1.0f ? 1.0f : start;
        force = force < 0.0f ? 0.0f : force > 1.0f ? 1.0f : force;
        out[0] = 0x01;
        out[1] = (unsigned char)(start * 255.0f + 0.5f);
        out[2] = (unsigned char)(force * 255.0f + 0.5f);
    }
    lua_pop(L, 1);
    return 1;
}

/* ---- API 1.2: input, pause, time, HUD, screenshot (src\modern\luafx.c) ---- */

static int fnInputKey(lua_State *L)
{
    int r = luaFxKey(luaL_checkstring(L, 1), 0);
    if (r < 0)
        return luaL_error(L, "rc.input.key: unknown key name '%s'", lua_tostring(L, 1));
    lua_pushboolean(L, r);
    return 1;
}

static int fnInputPressed(lua_State *L)
{
    int r = luaFxKey(luaL_checkstring(L, 1), 1);
    if (r < 0)
        return luaL_error(L, "rc.input.pressed: unknown key name '%s'", lua_tostring(L, 1));
    lua_pushboolean(L, r);
    return 1;
}

/* rc.input.mouse(): {dx, dy, wheel, left, right, middle} of this frame */
static int fnInputMouse(lua_State *L)
{
    int dx, dy, wheel, b;
    luaFxMouse(&dx, &dy, &wheel, &b);
    lua_createtable(L, 0, 6);
    lua_pushinteger(L, dx), lua_setfield(L, -2, "dx");
    lua_pushinteger(L, dy), lua_setfield(L, -2, "dy");
    lua_pushnumber(L, wheel / 120.0), lua_setfield(L, -2, "wheel");
    lua_pushboolean(L, b & 1), lua_setfield(L, -2, "left");
    lua_pushboolean(L, b & 2), lua_setfield(L, -2, "right");
    lua_pushboolean(L, b & 4), lua_setfield(L, -2, "middle");
    return 1;
}

/* rc.input.pad([player]): {lx, ly, rx, ry, lt, rt, kind, buttons = {..}, pressed = {..}} or nil */
static int fnInputPad(lua_State *L)
{
    static const char *const dir[4] = {"up", "right", "down", "left"};
    PADSTATE st;
    unsigned pressed, bit;
    int kind, i;
    const char *name;
    if (!luaFxPad(playerArg(L, 1), &st, &pressed, &kind)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 10);
    lua_pushnumber(L, st.lx), lua_setfield(L, -2, "lx");
    lua_pushnumber(L, -st.ly), lua_setfield(L, -2, "ly");     /* (up positive) */
    lua_pushnumber(L, st.rx), lua_setfield(L, -2, "rx");
    lua_pushnumber(L, -st.ry), lua_setfield(L, -2, "ry");
    lua_pushnumber(L, st.lt), lua_setfield(L, -2, "lt");
    lua_pushnumber(L, st.rt), lua_setfield(L, -2, "rt");
    lua_pushstring(L, kind == PADHID_DS4 ? "ds4" : kind == PADHID_DUALSENSE ? "dualsense" : "xinput");
    lua_setfield(L, -2, "kind");
    for (i = 0; i < 2; i++) {
        unsigned b = i ? pressed : st.buttons;
        int k;
        lua_createtable(L, 0, 32);
        for (k = 0; (name = luaFxPadButtonName(k, &bit)) != NULL; k++) {
            lua_pushboolean(L, (b & bit) != 0);
            lua_setfield(L, -2, name);
        }
        if (!i)                             /* (the D-pad held: up / right / down / left) */
            for (k = 0; k < 4; k++) {
                int d = st.dpad;
                lua_pushboolean(L, d >= 0 && (d == 2 * k || d == (2 * k + 1) % 8 || d == (2 * k + 7) % 8));
                lua_setfield(L, -2, dir[k]);
            }
        lua_setfield(L, -2, i ? "pressed" : "buttons");
    }
    return 1;
}

/* rc.input.capture(on): the race's controls and Esc's pause menu leave the input to the script */
static int fnInputCapture(lua_State *L)
{
    luaFxCapture(lua_toboolean(L, 1));
    return 0;
}

/* rc.pause(on): true when done (false in a network race) */
static int fnPause(lua_State *L)
{
    lua_pushboolean(L, luaFxPause(lua_toboolean(L, 1)));
    return 1;
}

/* ---- API 1.9: the mods' main menu entries, a race started by a script, object hits, the cars' attitude ---- */
#define MENU_ENTRIES LUA_MENU_CHAMP
static struct {
    LUAMOD *m;
    char id[32];
    char name[4][64];
    int ref;                        /* the registry's reference of onSelect */
} s_menuEntry[MENU_ENTRIES + 1];
static int s_nMenuEntry;

static struct {
    int due;                        /* a start asked for by rc.startRace */
    float wait;
    int track, car, look, laps, mode;
    int paint;                      /* (API 1.14) the look's skin 1 .., 0 the player's own choice */
} s_raceReq;

int menuQuickDevStart(int track, int car);          /* menuquick.c */

static void menuEntriesDrop(LUAMOD *m)
{
    int i, n = 0;
    for (i = 0; i < s_nMenuEntry; i++) {
        if (s_menuEntry[i].m != m)
            s_menuEntry[n++] = s_menuEntry[i];
        else
            luaL_unref(m->L, LUA_REGISTRYINDEX, s_menuEntry[i].ref);
    }
    s_nMenuEntry = n;
    if (s_menuEntry[LUA_MENU_CHAMP].m == m) {
        luaL_unref(m->L, LUA_REGISTRYINDEX, s_menuEntry[LUA_MENU_CHAMP].ref);
        memset(&s_menuEntry[LUA_MENU_CHAMP], 0, sizeof(s_menuEntry[0]));
    }
}

int luaMenuCount(void)
{
    return s_nMenuEntry;
}

void luaMenuLabel(int i, char *out, int size)
{
    const char *t;
    out[0] = 0;
    if (i < 0 || (i >= s_nMenuEntry && i != LUA_MENU_CHAMP) || !s_menuEntry[i].m)
        return;
    t = s_menuEntry[i].name[luaLangIndex()];
    if (!t[0])
        t = s_menuEntry[i].name[0];
    luaTextToGame(t, out, size);
}

void luaMenuSelect(int i)
{
    LUAMOD *m;
    if (i < 0 || (i >= s_nMenuEntry && i != LUA_MENU_CHAMP))
        return;
    m = s_menuEntry[i].m;
    if (!m || !m->L || m->off || m->depth)
        return;
    logLevel(5, "Lua: menu entry %s of the mod %s\n", s_menuEntry[i].id, m->name);
    lua_rawgeti(m->L, LUA_REGISTRYINDEX, s_menuEntry[i].ref);
    if (!lua_isfunction(m->L, -1)) {
        lua_pop(m->L, 1);
        return;
    }
    pcallBudget(m, 0, 0, "onSelect");
}

/* rc.registerMenu{id =, name = <text or language table>, screen = "main" or "championship", onSelect = function} */
static int fnRegisterMenu(lua_State *L)
{
    LUAMOD *m = modOf(L);
    const char *s;
    int i, k, slot = -1, champ;
    char names[4][64] = {{0}};
    const char *screen;
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getfield(L, 1, "screen");
    screen = luaL_optstring(L, -1, "main");
    champ = !strcmp(screen, "championship");
    if (!champ && strcmp(screen, "main"))
        return luaL_error(L, "rc.registerMenu: expected main or championship");
    lua_pop(L, 1);
    if (lua_getfield(L, 1, "onSelect") != LUA_TFUNCTION)
        return luaL_error(L, "rc.registerMenu: onSelect must be a function");
    /* Finish reading script fields before changing a slot or releasing its previous callback. */
    lua_getfield(L, 1, "name");
    for (k = 0; k < 4; k++) {
        if (lua_type(L, -1) == LUA_TSTRING)
            lstrcpynA(names[k], lua_tostring(L, -1), sizeof(names[k]));
        else if (lua_istable(L, -1)) {
            lua_getfield(L, -1, s_langCode[k]);
            if (lua_type(L, -1) == LUA_TSTRING)
                lstrcpynA(names[k], lua_tostring(L, -1), sizeof(names[k]));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, 1, "id");
    s = lua_tostring(L, -1);
    if (!s || !keyOk(s) || strlen(s) >= sizeof(s_menuEntry[0].id))
        return luaL_error(L, "rc.registerMenu: id must be a name of letters, digits, _ . - (up to 31)");
    if (champ) {
        slot = LUA_MENU_CHAMP;
        if (s_menuEntry[slot].m && (s_menuEntry[slot].m != m || strcmp(s_menuEntry[slot].id, s))) {
            logWarn("Lua: rc.registerMenu: the Championship slot is taken");
            lua_pushboolean(L, 0);
            return 1;
        }
    }
    for (i = 0; !champ && i < s_nMenuEntry; i++)
        if (s_menuEntry[i].m == m && !strcmp(s_menuEntry[i].id, s))
            slot = i;
    if (slot < 0) {
        if (s_nMenuEntry >= MENU_ENTRIES) {
            logWarn("Lua: rc.registerMenu: the main menu has room for %d mod entries, %s of %s is left out", MENU_ENTRIES,
                    s, m->name);
            lua_pushboolean(L, 0);
            return 1;
        }
        slot = s_nMenuEntry++;
        memset(&s_menuEntry[slot], 0, sizeof(s_menuEntry[slot]));
    } else if (s_menuEntry[slot].m)
        luaL_unref(L, LUA_REGISTRYINDEX, s_menuEntry[slot].ref);
    s_menuEntry[slot].m = m;
    lstrcpynA(s_menuEntry[slot].id, s, sizeof(s_menuEntry[slot].id));
    lua_pop(L, 1);
    memcpy(s_menuEntry[slot].name, names, sizeof(names));
    if (!s_menuEntry[slot].name[0][0])
        lstrcpynA(s_menuEntry[slot].name[0], s_menuEntry[slot].id, sizeof(s_menuEntry[slot].name[0]));
    s_menuEntry[slot].ref = luaL_ref(L, LUA_REGISTRYINDEX);
    logLevel(5, "Lua: menu entry %s registered by the mod %s\n", s_menuEntry[slot].id, m->name);
    lua_pushboolean(L, 1);
    return 1;
}

/* rc.registerTrack{id =, name =, description =, level =, picture =, loading =, shots = {..}, ai =} (API 1.10): a
 * track of the mod for the Quick race page. level: the level database's name (RCCarsDB/<level>.sb); picture: the
 * selection picture's texture; loading: the loading screen's big picture; shots: up to four more small pictures of
 * the loading screen; ai: an AI layout script in Scripts/ (like AIlayouts.ini, section AIRace1). */
static int fnRegisterTrack(lua_State *L)
{
    LUAMOD *m = modOf(L);
    MODTRACK t;
    const char *s;
    int i, k;
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&t, 0, sizeof(t));
    lua_getfield(L, 1, "id");
    s = lua_tostring(L, -1);
    if (!s || !keyOk(s) || strlen(s) >= sizeof(t.id))
        return luaL_error(L, "rc.registerTrack: id must be a name of letters, digits, _ . - (up to 31)");
    lstrcpynA(t.id, s, sizeof(t.id));
    lua_pop(L, 1);
    for (i = 0; i < 2; i++) {               /* name, description: a string (every language) or a language table */
        int size = i == 0 ? 64 : 256, top;
        lua_getfield(L, 1, i == 0 ? "name" : "description");
        top = lua_gettop(L);
        for (k = 0; k < 4; k++) {
            char *dst = i == 0 ? t.name[k] : t.desc[k];
            if (lua_type(L, top) == LUA_TSTRING)
                lstrcpynA(dst, lua_tostring(L, top), size);
            else if (lua_type(L, top) == LUA_TTABLE) {
                lua_getfield(L, top, s_langCode[k]);
                if (lua_type(L, -1) == LUA_TSTRING)
                    lstrcpynA(dst, lua_tostring(L, -1), size);
                lua_pop(L, 1);
            }
        }
        lua_settop(L, top - 1);
    }
    if (!t.name[0][0])
        lstrcpynA(t.name[0], t.id, sizeof(t.name[0]));
    lua_getfield(L, 1, "level");
    s = lua_tostring(L, -1);
    if (!s || !keyOk(s) || strlen(s) >= sizeof(t.level))
        return luaL_error(L, "rc.registerTrack: level must be the level database's name (RCCarsDB/<level>.sb, up to 31)");
    lstrcpynA(t.level, s, sizeof(t.level));
    lua_pop(L, 1);
    for (i = 0; i < 2; i++) {
        char *dst = i == 0 ? t.picture : t.loading;
        lua_getfield(L, 1, i == 0 ? "picture" : "loading");
        s = lua_tostring(L, -1);
        if (s && (!texNameOk(s) || strlen(s) >= sizeof(t.picture)))
            return luaL_error(L, "rc.registerTrack: %s must be a texture's name (up to 31)", i == 0 ? "picture" : "loading");
        texCopyName(dst, s, sizeof(t.picture));
        lua_pop(L, 1);
    }
    lua_getfield(L, 1, "shots");
    if (lua_istable(L, -1))
        for (k = 0; k < 4; k++) {
            lua_rawgeti(L, -1, k + 1);
            s = lua_tostring(L, -1);
            if (s && (!texNameOk(s) || strlen(s) >= sizeof(t.shot[0])))
                return luaL_error(L, "rc.registerTrack: shots must be texture names (up to 31)");
            texCopyName(t.shot[k], s, sizeof(t.shot[0]));
            lua_pop(L, 1);
        }
    lua_pop(L, 1);
    if (!t.picture[0] && (t.loading[0] || t.shot[0][0]))
        return luaL_error(L, "rc.registerTrack: loading / shots need picture too");
    lua_getfield(L, 1, "ai");
    s = lua_tostring(L, -1);
    if (s && (strlen(s) >= sizeof(t.ai) || strstr(s, "..") || strchr(s, ':') || strchr(s, '/') || strchr(s, '\\')))
        return luaL_error(L, "rc.registerTrack: ai must be a file name in Scripts/, e.g. mytrack_ai.ini");
    lstrcpynA(t.ai, s ? s : "", sizeof(t.ai));
    lua_pop(L, 1);
    /* (API 1.14) map = {picture = "<texture>", points = {{x, z, u, v}, {x, z, u, v}, {x, z, u, v}}}: the race
     * screen's map; u, v from 0 .. 1 on the picture (top left 0, 0), three points not on one line */
    lua_getfield(L, 1, "map");
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "picture");
        s = lua_tostring(L, -1);
        if (!s || !texNameOk(s) || strlen(s) >= sizeof(t.map))
            return luaL_error(L, "rc.registerTrack: map.picture must be a texture's name (up to 31)");
        texCopyName(t.map, s, sizeof(t.map));
        lua_pop(L, 1);
        lua_getfield(L, -1, "points");
        if (!lua_istable(L, -1) || lua_rawlen(L, -1) != 3)
            return luaL_error(L, "rc.registerTrack: map.points must be three {x, z, u, v}");
        for (k = 0; k < 3; k++) {
            int j;
            float v[4];
            lua_rawgeti(L, -1, k + 1);
            for (j = 0; j < 4; j++) {
                lua_rawgeti(L, -1, j + 1);
                if (!lua_isnumber(L, -1))
                    return luaL_error(L, "rc.registerTrack: map.points must be three {x, z, u, v}");
                v[j] = (float)lua_tonumber(L, -1);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
            t.mapWorld[k * 2] = v[0], t.mapWorld[k * 2 + 1] = v[1];
            t.mapPic[k * 2] = v[2], t.mapPic[k * 2 + 1] = v[3];
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    lstrcpynA(t.owner, m->name, sizeof(t.owner));
    t.ownerZip = m->zip;
    if (!modTrackRegister(&t))
        return luaL_error(L, "rc.registerTrack: out of memory");
    lua_pushboolean(L, 1);
    return 1;
}

/* rc.startRace{track =, car =, laps =, mode =}: a Quick race from the menus. track: beach_1 .. country_4, a display
 * name or 1 .. 10; car: 1 .. 3, "Overkill" / "Buggy" / "Warhammer" or an added car's / body's id (default: the
 * player's); laps: the Quick race's laps; mode: a registered game mode's id (default: a plain race). True when
 * the start is queued (it happens within a second, once the menus are idle); false with a reason otherwise. */
static int fnStartRace(lua_State *L)
{
    int track, car = -1, look = -1, laps = 0, mode = -1;
    const char *s;
    luaL_checktype(L, 1, LUA_TTABLE);
    if (gmRaceScreen() || netModeRole() || !plrGetCurrent()) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, gmRaceScreen() ? "a race is running" : netModeRole() ? "a network game" : "no player chosen");
        return 2;
    }
    lua_getfield(L, 1, "track");
    if (lua_type(L, -1) == LUA_TNUMBER) {
        char num[16];
        wsprintfA(num, "%d", (int)lua_tointeger(L, -1));
        track = devTrackIndex(num);
    } else if ((track = modTrackFind(lua_tostring(L, -1))) < 0)     /* (1.10: an added track's id first) */
        track = devTrackIndex(lua_tostring(L, -1));
    lua_pop(L, 1);
    if (track < 0 || (track > 9 && !modTrackValid(track)))
        return luaL_error(L, "rc.startRace: track must be one of the game's ten (beach_1 .. country_4, or 1 .. 10) "
                             "or an added track's id");
    lua_getfield(L, 1, "car");
    if (lua_type(L, -1) == LUA_TNUMBER)
        car = (int)lua_tointeger(L, -1) - 1;
    else if ((s = lua_tostring(L, -1)) != NULL) {
        car = modeCarModelIndex(s);
        if (car < 0 && (look = modLookFind(s)) >= 0)
            car = modLookBase(look);
        if (car < 0)
            return luaL_error(L, "rc.startRace: no car %s", s);
    }
    lua_pop(L, 1);
    if (car > 2)
        return luaL_error(L, "rc.startRace: car must be 1 .. 3, a game car's name or an added car's id");
    lua_getfield(L, 1, "laps");
    laps = (int)luaL_optinteger(L, -1, 0);
    lua_pop(L, 1);
    lua_getfield(L, 1, "mode");
    if ((s = lua_tostring(L, -1)) != NULL && (mode = modeFindId(s)) < 0)
        return luaL_error(L, "rc.startRace: no game mode %s", s);
    lua_pop(L, 1);
    lua_getfield(L, 1, "paint");        /* (API 1.14) the car's / body's skin, 1 .. as the Quick race's chooser */
    s_raceReq.paint = (int)luaL_optinteger(L, -1, 0);
    lua_pop(L, 1);
    s_raceReq.due = 1;
    s_raceReq.wait = 0.3f;
    s_raceReq.track = track, s_raceReq.car = car, s_raceReq.look = look, s_raceReq.laps = laps, s_raceReq.mode = mode;
    lua_pushboolean(L, 1);
    return 1;
}

static void raceReqFrame(float dt)
{
    if (!s_raceReq.due)
        return;
    if (gmRaceScreen() || (g_gameFlags & 0x30) || !gmpGetTopScreen() || gmHwBusy() || !plrGetCurrent())
        return;
    if ((s_raceReq.wait -= dt > 0.25f ? 0.25f : dt) > 0.0f)
        return;
    s_raceReq.due = 0;
    if (s_raceReq.laps > 0)
        gsSetLaps(s_raceReq.laps);
    modeSelect(s_raceReq.mode);
    if (s_raceReq.car >= 0)
        modLookSelect(s_raceReq.look >= 0 ? s_raceReq.look : s_raceReq.car);
    if (s_raceReq.look >= 0)            /* (API 1.15: a script's race drives the look whether bought or not) */
        modGarageFreeLook(s_raceReq.look);
    if (s_raceReq.car >= 0 && s_raceReq.paint > 0)
        modSkinSelect(s_raceReq.paint - 1);
    logLevel(5, "Lua: rc.startRace: track %i, car %i, look %i, laps %i, mode %i\n", s_raceReq.track, s_raceReq.car,
             s_raceReq.look, s_raceReq.laps, s_raceReq.mode);
    if (!menuQuickDevStart(s_raceReq.track, s_raceReq.car))
        logWarn("Lua: rc.startRace: the race could not start");
}

/* rc.registerModel(name, file): a model of the mod's own database file under a name the game's database does not
 * list (API 1.11): a level's INST objects can then name it as their prototype (a prop of an added track). file is
 * a path under the game's folder as mods give it ("RCCarsDB\\my_props.sb"); true when it was taken. */
static int fnRegisterModel(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1), *file = luaL_checkstring(L, 2);
    size_t nl = strlen(name), fl = strlen(file);
    if (!nl || nl > 62 || !fl || fl > 126 || strstr(file, "..") || strchr(file, ':') || file[0] == '\\' || file[0] == '/')
        return luaL_error(L, "rc.registerModel: a name of 1 .. 62 characters and a relative file path are needed");
    modExtraModel(name, file);
    logMsg("Lua: %s: the model %s registered from %s", modOf(L)->name, name, file);
    lua_pushboolean(L, 1);
    return 1;
}

/* rc.addSpin(car, x, y, z): the car's angular velocity changed by that (world axes, rad/s); a car with its own
 * physics step, not in a network race. True when it was done. */
static int fnAddSpin(lua_State *L)
{
    int car = (int)luaL_checkinteger(L, 1) - 1;
    float add[3], w[3];
    add[0] = (float)luaL_checknumber(L, 2), add[1] = (float)luaL_checknumber(L, 3), add[2] = (float)luaL_checknumber(L, 4);
    lua_pushboolean(L, gmRaceScreen() && !netModeRole() && racersScriptSpin(car, w, add));
    return 1;
}

static int fnTimeScale(lua_State *L)
{
    lua_pushboolean(L, luaFxSetTimeScale((float)luaL_checknumber(L, 1)));
    return 1;
}

static int fnHud(lua_State *L)
{
    luaFxHud(lua_isnoneornil(L, 1) ? 1 : lua_toboolean(L, 1));
    return 0;
}

/* rc.graphics{shadows =, reflections =} (API 1.3): "original" / "realtime" / "off", this session only (the ini is
 * not written; back to its values at the race's end, a reload, a script's error); rc.graphics(): the current values */
static int fnGraphics(lua_State *L)
{
    static const char *const sh[] = {"original", "off", "realtime", NULL};   /* SHADOWS_* order */
    static const char *const rf[] = {"original", "realtime", "off", NULL};   /* REFL_* order */
    int s = -1, r = -1;
    if (lua_istable(L, 1)) {
        if (lua_getfield(L, 1, "shadows") != LUA_TNIL)
            s = luaL_checkoption(L, -1, NULL, sh);
        lua_pop(L, 1);
        if (lua_getfield(L, 1, "reflections") != LUA_TNIL)
            r = luaL_checkoption(L, -1, NULL, rf);
        lua_pop(L, 1);
        luaFxGraphics(s, r);
    } else if (!lua_isnoneornil(L, 1))
        return luaL_error(L, "rc.graphics: a table {shadows =, reflections =} or nothing");
    luaFxGraphicsGet(&s, &r);
    lua_createtable(L, 0, 2);
    lua_pushstring(L, sh[s >= 0 && s < 3 ? s : 0]);
    lua_setfield(L, -2, "shadows");
    lua_pushstring(L, rf[r >= 0 && r < 3 ? r : 0]);
    lua_setfield(L, -2, "reflections");
    return 1;
}

/* rc.screenshot{hideScriptHud = true, scale = 1}: the PNG's file name (only scale 1 is made) */
static int fnScreenshot(lua_State *L)
{
    int hide = 1;
    float scale = 1.0f;
    const char *path, *base;
    if (lua_istable(L, 1)) {
        if (lua_getfield(L, 1, "hideScriptHud") != LUA_TNIL)
            hide = lua_toboolean(L, -1);
        lua_pop(L, 1);
        optNum(L, 1, "scale", &scale);
        if (scale != 1.0f)
            logWarn("Lua [%s]: rc.screenshot: only scale = 1 is made (the frame as it is shown)", modOf(L)->name);
    }
    path = luaFxScreenshot(hide);
    base = strrchr(path, '\\');
    logMsg("Lua [%s]: rc.screenshot: %s", modOf(L)->name, path);
    lua_pushstring(L, base ? base + 1 : path);
    return 1;
}

/* rc.triggers{right =, left =, player =} / rc.triggers(nil [, player]); true when a DualSense takes it */
static int fnTriggers(lua_State *L)
{
    unsigned char r[11], l[11];
    int pl;
    if (lua_isnoneornil(L, 1)) {
        lua_pushboolean(L, padScriptTriggers(playerArg(L, 2), NULL, NULL));
        return 1;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_getfield(L, 1, "player");
    pl = playerArg(L, lua_gettop(L));
    lua_pop(L, 1);
    triggerArg(L, 1, "right", r);
    triggerArg(L, 1, "left", l);
    lua_pushboolean(L, padScriptTriggers(pl, r, l));
    return 1;
}

/* ---- the states ---- */

/* ---- API 1.4: the texts by language, the game modes (src\modern\luamode.c, modeai.c, modecar.c) ---- */

/* rc.lang(): "en", "hu", "ru", "pl", or the language folder's name in lower case for another language */
static int fnLang(lua_State *L)
{
    char low[64];
    int i;
    if (langIndex() != 0 || !_stricmp(g_langName, "English")) {
        lua_pushstring(L, s_langCode[langIndex()]);
        return 1;
    }
    for (i = 0; g_langName[i] && i < (int)sizeof(low) - 1; i++)
        low[i] = (char)tolower((unsigned char)g_langName[i]);
    low[i] = 0;
    lua_pushstring(L, low[0] ? low : "en");
    return 1;
}

/* rc.text(t): the text of a {en =, hu =, ru =, pl =} table in the current language (English, then the first there
 * is, as the fallback); a string as it is; nil for nothing */
static int fnText(lua_State *L)
{
    if (!pickText(L, 1))
        lua_pushnil(L);
    return 1;
}

/* a text argument (a string, a number or a language table) into the game's code page; 0: none */
static int textArg(lua_State *L, int idx, char *out, int size)
{
    out[0] = 0;
    if (lua_isnoneornil(L, idx))
        return 0;
    if (lua_type(L, idx) == LUA_TNUMBER) {
        toGame(lua_tostring(L, idx), out, size);
        return 1;
    }
    if (!pickText(L, idx))
        return 0;
    toGame(lua_tostring(L, -1), out, size);
    lua_pop(L, 1);
    return 1;
}

/* the mod that registered the active mode, NULL none */
static LUAMOD *modeOwner(void)
{
    const MODEDEF *d = modeActiveDef();
    int i;
    for (i = 0; d && i < s_n; i++)
        if (s_mods[i].zip == d->ownerZip && !_stricmp(s_mods[i].name, d->owner))
            return &s_mods[i];
    return NULL;
}

/* the calls that change the race's mode: only the active mode's own script (luaL_error otherwise) */
static void needOwner(lua_State *L, const char *fn)
{
    if (!modeActive())
        luaL_error(L, "%s: no game mode runs in this race", fn);
    if (modeOwner() != modOf(L))
        luaL_error(L, "%s: only the mod of the running mode (%s) may call it", fn, modeActiveDef()->id);
}

/* a racer argument (1 ..) as its index, error when there is no such car */
static int carArg(lua_State *L, int idx)
{
    int i = (int)luaL_checkinteger(L, idx) - 1;
    if (!gmRaceScreen() || i < 0 || i >= racersCarCount() || i >= MODE_CARS || !racersCar(i))
        luaL_error(L, "no car %d in this race", i + 1);
    return i;
}

static int boolField(lua_State *L, int t, const char *k, int d)
{
    int v;
    lua_getfield(L, t, k);
    v = lua_isnil(L, -1) ? d : lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}

/* the HUD parts' names (rc.hudParts, registerMode's hud) */
static const struct {
    const char *name;
    unsigned bit;
} s_hudPartNames[] = {{"racerList", HUDP_LIST}, {"place", HUDP_PLACE}, {"lap", HUDP_LAP}, {"gps", HUDP_GPS},
                      {"map", HUDP_MAP}, {"timer", HUDP_TIMER}, {"speedo", HUDP_SPEEDO}, {"boost", HUDP_BOOST},
                      {"wrongWay", HUDP_WRONGWAY}};

/* the table at t: hide (false given) and mask (given at all) */
static void hudPartsArg(lua_State *L, int t, unsigned *hide, unsigned *mask)
{
    int i;
    *hide = *mask = 0;
    for (i = 0; i < (int)(sizeof(s_hudPartNames) / sizeof(s_hudPartNames[0])); i++) {
        lua_getfield(L, t, s_hudPartNames[i].name);
        if (!lua_isnil(L, -1)) {
            *mask |= s_hudPartNames[i].bit;
            if (!lua_toboolean(L, -1))
                *hide |= s_hudPartNames[i].bit;
        }
        lua_pop(L, 1);
    }
}

/* rc.hudParts{racerList =, place =, lap =, gps =, map =, timer =, speedo =, boost =} (API 1.4): false hides that part
 * of the game's HUD, true shows it again (missing ones stay); without an argument the table of what shows now.
 * Released when the race is left, at Race again, at a reload and when the scripts stop. */
static int fnHudParts(lua_State *L)
{
    int i;
    if (lua_istable(L, 1)) {
        unsigned hide, mask;
        hudPartsArg(L, 1, &hide, &mask);
        hudPartsSet(hide, mask);
        logLevel(5, "Lua [%s]: rc.hudParts: hidden 0x%x\n", modOf(L)->name, hudPartsScript());
        return 0;
    }
    lua_newtable(L);
    for (i = 0; i < (int)(sizeof(s_hudPartNames) / sizeof(s_hudPartNames[0])); i++) {
        lua_pushboolean(L, !hudPartHidden(s_hudPartNames[i].bit));
        lua_setfield(L, -2, s_hudPartNames[i].name);
    }
    return 1;
}

/* rc.registerMode{id =, name =, description =, minCars =, maxCars =, checkpoints =, laps =, ai =} (in onLoad) */
static int fnRegisterMode(lua_State *L)
{
    LUAMOD *m = modOf(L);
    MODEDEF d;
    const char *id, *ai;
    int i;
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&d, 0, sizeof(d));
    lua_getfield(L, 1, "id");
    id = lua_tostring(L, -1);
    if (!id || !keyOk(id) || strlen(id) >= sizeof(d.id))
        return luaL_error(L, "rc.registerMode: id must be a name of letters, digits, _ . - (up to 31)");
    lstrcpynA(d.id, id, sizeof(d.id));
    lua_pop(L, 1);
    for (i = 0; i < 2; i++) {               /* name, description: a string (every language) or a language table */
        int k, size = i == 0 ? 64 : 256, t;
        lua_getfield(L, 1, i == 0 ? "name" : "description");
        t = lua_gettop(L);
        for (k = 0; k < 4; k++) {
            char *dst = i == 0 ? d.name[k] : d.desc[k];
            if (lua_type(L, t) == LUA_TSTRING)
                lstrcpynA(dst, lua_tostring(L, t), size);
            else if (lua_type(L, t) == LUA_TTABLE) {
                lua_getfield(L, t, s_langCode[k]);
                if (lua_type(L, -1) == LUA_TSTRING)
                    lstrcpynA(dst, lua_tostring(L, -1), size);
                lua_pop(L, 1);
            }
        }
        if (lua_type(L, t) == LUA_TTABLE && !(i == 0 ? d.name[0][0] : d.desc[0][0]) && pickText(L, t)) {
            lstrcpynA(i == 0 ? d.name[0] : d.desc[0], lua_tostring(L, -1), size);  /* (no English: the first one) */
            lua_pop(L, 1);
        }
        lua_settop(L, t - 1);
    }
    lua_getfield(L, 1, "minCars");
    d.minCars = (int)luaL_optinteger(L, -1, 1);
    lua_getfield(L, 1, "maxCars");
    d.maxCars = (int)luaL_optinteger(L, -1, MODE_CARS);
    lua_pop(L, 2);
    if (d.minCars < 1 || d.minCars > MODE_CARS || d.maxCars < d.minCars || d.maxCars > MODE_CARS)
        return luaL_error(L, "rc.registerMode: needs 1 <= minCars <= maxCars <= %d", MODE_CARS);
    d.checkpoints = boolField(L, 1, "checkpoints", 1);
    d.laps = boolField(L, 1, "laps", d.checkpoints);
    lua_getfield(L, 1, "ai");
    ai = luaL_optstring(L, -1, "race");
    if (strcmp(ai, "race") && strcmp(ai, "script"))
        return luaL_error(L, "rc.registerMode: ai must be \"race\" or \"script\"");
    d.aiScript = !strcmp(ai, "script");
    lua_pop(L, 1);
    d.respawn = boolField(L, 1, "respawn", 1);
    d.hidden = boolField(L, 1, "hidden", 0);
    lua_getfield(L, 1, "aiPace");             /* (1.23) the AI cars' speed coefficient in the mode */
    d.aiPace = (float)luaL_optnumber(L, -1, 0.0);
    lua_pop(L, 1);
    if (d.aiPace != 0.0f && (d.aiPace < 0.5f || d.aiPace > 2.0f))
        return luaL_error(L, "rc.registerMode: aiPace must be 0.5 .. 2");
    d.aiCatchUp = boolField(L, 1, "aiCatchUp", 1);
    d.airTricks = boolField(L, 1, "airTricks", 0);  /* (1.25) Jump held in the air spins the players' cars */
    lua_getfield(L, 1, "objects");            /* (1.23) the level objects of this mode only: their name prefix */
    if (!lua_isnil(L, -1)) {
        const char *pre = luaL_checkstring(L, -1);
        if (!*pre || strlen(pre) >= sizeof(d.objPrefix))
            return luaL_error(L, "rc.registerMode: objects must be a name prefix of 1 .. %d characters",
                              (int)sizeof(d.objPrefix) - 1);
        lstrcpynA(d.objPrefix, pre, sizeof(d.objPrefix));
    }
    lua_pop(L, 1);
    lua_getfield(L, 1, "tracks");             /* (1.24) the tracks the mode is offered on (none: every track) */
    if (lua_istable(L, -1)) {
        int t = lua_gettop(L), k, n = (int)lua_rawlen(L, t);
        if (n > (int)(sizeof(d.tracks) / sizeof(d.tracks[0])))
            return luaL_error(L, "rc.registerMode: at most %d tracks", (int)(sizeof(d.tracks) / sizeof(d.tracks[0])));
        for (k = 1; k <= n; k++) {
            const char *tn;
            lua_rawgeti(L, t, k);
            tn = lua_tostring(L, -1);
            if (!tn || !*tn || strlen(tn) >= sizeof(d.tracks[0]))
                return luaL_error(L, "rc.registerMode: tracks must be a list of track names / ids (up to 31 characters)");
            lstrcpynA(d.tracks[d.nTracks++], tn, sizeof(d.tracks[0]));
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, -1))
        return luaL_error(L, "rc.registerMode: tracks must be a list");
    lua_pop(L, 1);
    lua_getfield(L, 1, "hud");                /* hud = {racerList = false, ...}: the HUD parts the mode hides */
    if (lua_istable(L, -1)) {
        unsigned mask;
        hudPartsArg(L, lua_gettop(L), &d.hudHide, &mask);
    }
    lua_pop(L, 1);
    lstrcpynA(d.owner, m->name, sizeof(d.owner));
    d.ownerZip = m->zip;
    if (!modeRegister(&d))
        return luaL_error(L, "rc.registerMode: at most %d modes", MODE_MAX);
    lua_pushboolean(L, 1);
    return 1;
}

/* rc.registerCar{id =, name =, description =, base = "Overkill" | "Buggy" | "Warhammer", file = "RCCarsDB\\x.sb",
 * model = "MyCar", skin = "mycar_sk", paints = 3} (API 1.6): a car of the mod's own models added to the Quick
 * race's car chooser (include/modcars.h). It drives as its base car. The file is a scene database of the mod with
 * the models <model>, <model>LOD1 .. <model>LOD3; the paints are the textures <skin>1 .. <skin><paints>, which the
 * model must list. API 1.15: price, upgrades and upgradeText sell it in the garage (carGarage below). */
/* rc.registerCar's physics = {speedBaseMax = 30, wheelRad = {..}, bodyPos = {{x, y, z}, ..}} and physicsScale =
 * {..}: the car's own physics settings over its base car's (carset.c carProfileSet's names; a list's elements by
 * their order, a list of lists flattened) */
static void physAdd(MODCAR *c, const char *prefix, const char *key, int index, double v)
{
    if (c->nPhys >= 96 || strlen(prefix) + strlen(key) >= sizeof(c->phys[0].key))
        return;
    wsprintfA(c->phys[c->nPhys].key, "%s%s", prefix, key);
    c->phys[c->nPhys].index = (short)index;
    c->phys[c->nPhys++].value = (float)v;
}

static void physTable(lua_State *L, MODCAR *c, const char *field, const char *prefix)
{
    int t;
    lua_getfield(L, 1, field);
    t = lua_gettop(L);
    if (lua_istable(L, t)) {
        lua_pushnil(L);
        while (lua_next(L, t)) {
            const char *key = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : NULL;
            if (key && lua_type(L, -1) == LUA_TNUMBER)
                physAdd(c, prefix, key, 0, lua_tonumber(L, -1));
            else if (key && lua_istable(L, -1)) {
                int n = (int)lua_rawlen(L, -1), k, idx = 0;
                for (k = 1; k <= n; k++) {
                    lua_rawgeti(L, -1, k);
                    if (lua_istable(L, -1)) {
                        int n2 = (int)lua_rawlen(L, -1), q;
                        for (q = 1; q <= n2; q++) {
                            lua_rawgeti(L, -1, q);
                            if (lua_type(L, -1) == LUA_TNUMBER)
                                physAdd(c, prefix, key, idx, lua_tonumber(L, -1));
                            idx++;
                            lua_pop(L, 1);
                        }
                    } else {
                        if (lua_type(L, -1) == LUA_TNUMBER)
                            physAdd(c, prefix, key, idx, lua_tonumber(L, -1));
                        idx++;
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_settop(L, t - 1);
}

/* a string (every language) or a language table {en =, hu =, ru =, pl =} at idx into four buffers of `size` bytes
 * `stride` apart */
static void langTexts(lua_State *L, int idx, char *dst, int size, int stride)
{
    int k;
    idx = lua_absindex(L, idx);
    for (k = 0; k < 4; k++) {
        if (lua_type(L, idx) == LUA_TSTRING)
            lstrcpynA(dst + k * stride, lua_tostring(L, idx), size);
        else if (lua_type(L, idx) == LUA_TTABLE) {
            lua_getfield(L, idx, s_langCode[k]);
            if (lua_type(L, -1) == LUA_TSTRING)
                lstrcpynA(dst + k * stride, lua_tostring(L, -1), size);
            lua_pop(L, 1);
        }
    }
}

/* (API 1.15) the garage of rc.registerCar / registerBody: price = <cash> sells the look in the garage (it must be
 * bought there to race it in the Quick race and the championship); upgrades = {booster = {p1, p2, p3}, engine =
 * {..}, tires = {..}} the levels the garage sells of each part and their prices (fewer than three: only those
 * levels, {} none; a number n: n levels at the base car's prices; a part not named: three at the base car's);
 * upgradeText = {booster = {<level 1>, <level 2>, <level 3>}, ..} the levels' descriptions (strings or language
 * tables; a level without one shows the game's own part text). Without price the look stays free with its car. */
static int carGarage(lua_State *L, MODCAR *c, int isBody)
{
    static const char *const kind[3] = {"booster", "engine", "tires"};
    const char *who = isBody ? "rc.registerBody" : "rc.registerCar";
    int k, q, t;
    c->price = -1;
    for (k = 0; k < 3; k++) {
        c->levels[k] = 3;
        for (q = 0; q < 3; q++)
            c->levelPrice[k][q] = -1;
    }
    lua_getfield(L, 1, "price");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER || lua_tonumber(L, -1) < 0 || lua_tonumber(L, -1) > 100000000)
            return luaL_error(L, "%s: price must be a number of cash, 0 .. 100000000", who);
        c->price = (int)lua_tonumber(L, -1);
    }
    lua_pop(L, 1);
    lua_getfield(L, 1, "upgrades");
    t = lua_gettop(L);
    if (lua_istable(L, t)) {
        for (k = 0; k < 3; k++) {
            lua_getfield(L, t, kind[k]);
            if (lua_type(L, -1) == LUA_TNUMBER) {
                if (lua_tonumber(L, -1) < 0 || lua_tonumber(L, -1) > 3)
                    return luaL_error(L, "%s: upgrades.%s must be 0 .. 3 levels or a list of up to 3 prices", who,
                                      kind[k]);
                c->levels[k] = (int)lua_tonumber(L, -1);
            } else if (lua_istable(L, -1)) {
                int n = (int)lua_rawlen(L, -1);
                if (n > 3)
                    return luaL_error(L, "%s: upgrades.%s has at most 3 levels", who, kind[k]);
                c->levels[k] = n;
                for (q = 0; q < n; q++) {
                    lua_rawgeti(L, -1, q + 1);
                    if (lua_type(L, -1) != LUA_TNUMBER || lua_tonumber(L, -1) < 0 || lua_tonumber(L, -1) > 100000000)
                        return luaL_error(L, "%s: upgrades.%s[%d] must be a price, 0 .. 100000000", who, kind[k],
                                          q + 1);
                    c->levelPrice[k][q] = (int)lua_tonumber(L, -1);
                    lua_pop(L, 1);
                }
            } else if (!lua_isnil(L, -1))
                return luaL_error(L, "%s: upgrades.%s must be a list of prices or a number of levels", who, kind[k]);
            lua_pop(L, 1);
        }
    } else if (!lua_isnil(L, t))
        return luaL_error(L, "%s: upgrades must be {booster = {..}, engine = {..}, tires = {..}}", who);
    lua_settop(L, t - 1);
    lua_getfield(L, 1, "upgradeText");
    t = lua_gettop(L);
    if (lua_istable(L, t))
        for (k = 0; k < 3; k++) {
            lua_getfield(L, t, kind[k]);
            if (lua_istable(L, -1))
                for (q = 0; q < 3; q++) {
                    lua_rawgeti(L, -1, q + 1);
                    langTexts(L, -1, c->upText[k][q][0], MODCAR_UPTEXT, MODCAR_UPTEXT);
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
        }
    lua_settop(L, t - 1);
    return 0;
}

static int regCar(lua_State *L, int isBody)
{
    LUAMOD *m = modOf(L);
    static MODCAR c;                        /* (static: 1.15's texts made the record too big for the stack's taste) */
    const char *s;
    int i;
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&c, 0, sizeof(c));
    lua_getfield(L, 1, "id");
    s = lua_tostring(L, -1);
    if (!s || !keyOk(s) || strlen(s) >= sizeof(c.id))
        return luaL_error(L, "rc.registerCar: id must be a name of letters, digits, _ . - (up to 31)");
    lstrcpynA(c.id, s, sizeof(c.id));
    lua_pop(L, 1);
    for (i = 0; i < 2; i++) {               /* name, description: a string (every language) or a language table */
        int k, size = i == 0 ? 64 : 256, t;
        lua_getfield(L, 1, i == 0 ? "name" : "description");
        t = lua_gettop(L);
        for (k = 0; k < 4; k++) {
            char *dst = i == 0 ? c.name[k] : c.desc[k];
            if (lua_type(L, t) == LUA_TSTRING)
                lstrcpynA(dst, lua_tostring(L, t), size);
            else if (lua_type(L, t) == LUA_TTABLE) {
                lua_getfield(L, t, s_langCode[k]);
                if (lua_type(L, -1) == LUA_TSTRING)
                    lstrcpynA(dst, lua_tostring(L, -1), size);
                lua_pop(L, 1);
            }
        }
        lua_settop(L, t - 1);
    }
    lua_getfield(L, 1, isBody ? "car" : "base");
    c.base = lua_type(L, -1) == LUA_TNUMBER ? (int)lua_tointeger(L, -1) - 1 : modeCarModelIndex(lua_tostring(L, -1));
    if (isBody) {                           /* one of the game's cars, or an added car's id */
        if (c.base >= 0 && c.base <= 2)
            wsprintfA(c.car, "%d", c.base + 1);
        else if ((s = lua_tostring(L, -1)) != NULL && keyOk(s) && strlen(s) < sizeof(c.car))
            lstrcpynA(c.car, s, sizeof(c.car));
        else
            return luaL_error(L, "rc.registerBody: car must be \"Overkill\", \"Buggy\", \"Warhammer\" or an added "
                                 "car's id");
        c.base = 0;
    } else if (c.base < 0 || c.base > 2)
        return luaL_error(L, "rc.registerCar: base must be \"Overkill\", \"Buggy\" or \"Warhammer\" (or 1 .. 3)");
    lua_pop(L, 1);
    lua_getfield(L, 1, "file");
    s = lua_tostring(L, -1);
    if (!s || !*s || strlen(s) >= sizeof(c.file) || strstr(s, "..") || strchr(s, ':') || s[0] == '/' || s[0] == '\\')
        return luaL_error(L, "rc.registerCar: file must be a path inside the game folder, e.g. RCCarsDB/mycar.sb");
    lstrcpynA(c.file, s, sizeof(c.file));
    for (i = 0; c.file[i]; i++)
        if (c.file[i] == '/')
            c.file[i] = '\\';
    lua_pop(L, 1);
    lua_getfield(L, 1, "model");
    s = lua_tostring(L, -1);
    if (!s || !keyOk(s) || strlen(s) >= sizeof(c.model))
        return luaL_error(L, "rc.registerCar: model must be a name of letters, digits, _ . - (up to 23)");
    lstrcpynA(c.model, s, sizeof(c.model));
    lua_pop(L, 1);
    lua_getfield(L, 1, "skin");
    s = lua_tostring(L, -1);
    if (s && (!keyOk(s) || strlen(s) >= sizeof(c.skin)))
        return luaL_error(L, "rc.registerCar: skin must be a texture name's beginning (up to 39)");
    lstrcpynA(c.skin, s ? s : "", sizeof(c.skin));
    lua_pop(L, 1);
    lua_getfield(L, 1, "paints");
    c.paints = (int)luaL_optinteger(L, -1, c.skin[0] ? 1 : 0);
    lua_pop(L, 1);
    if (c.paints < 0 || c.paints > 8)
        return luaL_error(L, "rc.registerCar: paints must be 0 .. 8");
    if (!isBody) {
        physTable(L, &c, "physics", "");        /* values in the engine's units */
        physTable(L, &c, "physicsScale", "*");  /* factors on the base car's values */
    }
    lua_getfield(L, 1, "sound");            /* (1.7) which game car's sound set: a name or 1 .. 3 */
    if (!lua_isnil(L, -1)) {
        int sc = lua_type(L, -1) == LUA_TNUMBER ? (int)lua_tointeger(L, -1) - 1 : modeCarModelIndex(lua_tostring(L, -1));
        if (sc < 0 || sc > 2)
            return luaL_error(L, "rc.register%s: sound must be \"Overkill\", \"Buggy\" or \"Warhammer\" (or 1 .. 3)",
                              isBody ? "Body" : "Car");
        c.soundCar = sc + 1;
    }
    lua_pop(L, 1);
    lua_getfield(L, 1, "sounds");           /* (1.7) {<the game's sound name> = "<file name in Sound/>"} */
    if (lua_istable(L, -1)) {
        int t = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, t)) {
            const char *from = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : NULL;
            const char *to = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : NULL;
            if (!from || !to || !keyOk(from) || !keyOk(to) || strlen(from) >= sizeof(c.sounds[0].from) ||
                strlen(to) >= sizeof(c.sounds[0].to))
                return luaL_error(L, "rc.register%s: sounds must be {name = \"file name\"}, names of letters, "
                                     "digits, _ . - (up to 39)", isBody ? "Body" : "Car");
            if (c.nSounds >= MODCAR_SOUNDS)
                return luaL_error(L, "rc.register%s: at most %d sounds", isBody ? "Body" : "Car", MODCAR_SOUNDS);
            lstrcpynA(c.sounds[c.nSounds].from, from, sizeof(c.sounds[0].from));
            lstrcpynA(c.sounds[c.nSounds].to, to, sizeof(c.sounds[0].to));
            c.nSounds++;
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    carGarage(L, &c, isBody);               /* (1.15) price, upgrades, upgradeText */
    lstrcpynA(c.owner, m->name, sizeof(c.owner));
    c.ownerZip = m->zip;
    if (!(isBody ? modBodyRegister(&c) : modCarRegister(&c)))
        return luaL_error(L, "rc.register%s: at most %d", isBody ? "Body" : "Car", isBody ? MODBODY_MAX : MODCAR_MAX);
    lua_pushboolean(L, 1);
    return 1;
}

static int fnRegisterCar(lua_State *L)
{
    return regCar(L, 0);
}

/* rc.registerBody{id =, name =, car = "Buggy" | <an added car's id>, file =, model =, skin =, paints =} (API 1.6):
 * another body for one of the game's cars or for an added car: the same chassis, physics and upgrades, its own
 * models (<model>, <model>LOD1 .. 3 in the mod's database file) and paints. The Quick race's car chooser lists it
 * after its car. */
static int fnRegisterBody(lua_State *L)
{
    return regCar(L, 1);
}

/* rc.registerSkin{car = "Buggy" | <an added car's id> [, body = <an added body's id>], name =, texture = "tex"
 * [, texture2 = "texb"]} (API 1.6): one more paint for the car's own body or for the added body, picked in the
 * Quick race's Skin row. texture2 is the B texture of the game's Buggy and Warhammer (their bodies have two). */
static int fnRegisterSkin(lua_State *L)
{
    LUAMOD *m = modOf(L);
    MODSKIN k;
    const char *s;
    int i, base;
    luaL_checktype(L, 1, LUA_TTABLE);
    memset(&k, 0, sizeof(k));
    lua_getfield(L, 1, "car");
    base = lua_type(L, -1) == LUA_TNUMBER ? (int)lua_tointeger(L, -1) - 1 : modeCarModelIndex(lua_tostring(L, -1));
    if (base >= 0 && base <= 2)
        wsprintfA(k.car, "%d", base + 1);
    else if ((s = lua_tostring(L, -1)) != NULL && keyOk(s) && strlen(s) < sizeof(k.car))
        lstrcpynA(k.car, s, sizeof(k.car));
    lua_pop(L, 1);
    lua_getfield(L, 1, "body");
    s = lua_tostring(L, -1);
    if (s && (!keyOk(s) || strlen(s) >= sizeof(k.body)))
        return luaL_error(L, "rc.registerSkin: body must be an added body's id");
    lstrcpynA(k.body, s ? s : "", sizeof(k.body));
    lua_pop(L, 1);
    if (!k.car[0] && !k.body[0])
        return luaL_error(L, "rc.registerSkin: needs car = \"Overkill\" | \"Buggy\" | \"Warhammer\" | an added car's "
                             "id, or body = an added body's id");
    for (i = 0; i < 2; i++) {
        lua_getfield(L, 1, i ? "texture2" : "texture");
        s = lua_tostring(L, -1);
        if ((!s && i == 0) || (s && (!keyOk(s) || strlen(s) >= sizeof(k.tex[0]))))
            return luaL_error(L, "rc.registerSkin: texture must be a texture's name (letters, digits, _ . -, up to 39)");
        lstrcpynA(k.tex[i], s ? s : "", sizeof(k.tex[i]));
        lua_pop(L, 1);
    }
    lua_getfield(L, 1, "name");
    for (i = 0; i < 4; i++) {
        if (lua_type(L, -1) == LUA_TSTRING)
            lstrcpynA(k.name[i], lua_tostring(L, -1), sizeof(k.name[i]));
        else if (lua_type(L, -1) == LUA_TTABLE) {
            lua_getfield(L, -1, s_langCode[i]);
            if (lua_type(L, -1) == LUA_TSTRING)
                lstrcpynA(k.name[i], lua_tostring(L, -1), sizeof(k.name[i]));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    lstrcpynA(k.owner, m->name, sizeof(k.owner));
    k.ownerZip = m->zip;
    if (!modSkinRegister(&k))
        return luaL_error(L, "rc.registerSkin: at most %d skins", MODSKIN_MAX);
    lua_pushboolean(L, 1);
    return 1;
}

/* rc.mode.holdStart(on) (API 1.13): the start's countdown (3, 2, 1, GO of the race script, glex.c) waits while on,
 * for an intro (a camera flight, texts) before the race. Off by itself after 90 s of game frames, when the race is
 * left or the mode's race comes up again; a single player race only (the network's start is the host's). */
static int s_holdStart;
static float s_holdTime;

static int fnModeHoldStart(lua_State *L)
{
    needOwner(L, "rc.mode.holdStart");
    s_holdStart = lua_toboolean(L, 1) && !(gsGetMode() == 7 || gsGetMode() == 8);
    s_holdTime = 0.0f;
    logMsg("Game modes: the start's countdown %s", s_holdStart ? "held" : "released");
    lua_pushboolean(L, s_holdStart);
    return 1;
}

int luaModeStartHeld(void)
{
    if (!s_holdStart)
        return 0;
    if (!s_inRace || !modeActiveDef() || s_holdTime > 90.0f) {
        s_holdStart = 0;
        logMsg("Game modes: the start's countdown released (time out or the race left)");
        return 0;
    }
    return 1;
}

/* rc.mode.countdown(seconds [, text]) */
static int fnModeCountdown(lua_State *L)
{
    char t[64];
    needOwner(L, "rc.mode.countdown");
    textArg(L, 2, t, sizeof(t));
    modeSetCountdown((float)luaL_checknumber(L, 1), t);
    return 0;
}

/* rc.mode.message(text [, seconds [, color]]) */
static int fnModeMessage(lua_State *L)
{
    char t[MODE_TEXT];
    needOwner(L, "rc.mode.message");
    textArg(L, 1, t, sizeof(t));
    modeSetMessage(t, (float)luaL_optnumber(L, 2, 3.0), colorArg(L, 3, 0xffffffffu));
    return 0;
}

/* rc.mode.timer(seconds | nil) */
static int fnModeTimer(lua_State *L)
{
    needOwner(L, "rc.mode.timer");
    modeSetTimer(lua_isnoneornil(L, 1) ? 0.0f : (float)luaL_checknumber(L, 1));
    return 0;
}

/* rc.mode.timeLeft(): seconds, nil without a timer */
static int fnModeTimeLeft(lua_State *L)
{
    float t = modeTimeLeft();
    if (t < 0.0f)
        lua_pushnil(L);
    else
        lua_pushnumber(L, t);
    return 1;
}

/* rc.mode.clock(): seconds since the mode's start (racing time, not while paused) */
static int fnModeClock(lua_State *L)
{
    lua_pushnumber(L, modeStarted() ? modeClock() : 0.0);
    return 1;
}

/* rc.mode.host() (API 1.5): this machine's script decides the round - always true outside the network, in a
 * network race only on the host */
static int fnModeHost(lua_State *L)
{
    lua_pushboolean(L, modeHost());
    return 1;
}

/* rc.mode.send(name, ...) (API 1.5): the deciding script tells every machine what it decided: onModeEvent(name, ...)
 * is called here at once (inside this call) and on every client of a network race when the message arrives. The
 * arguments: nil, booleans, numbers and strings, at most 32, 1000 bytes packed. On a client: nothing, false.
 * The packed form (netmode.c EVENT): {u8 count, then per value u8 type (0 nil, 1 false, 2 true, 3 integer + 8 bytes,
 * 4 number + 8 bytes, 5 string + u16 length + its bytes)}. */
#define NETEV_MAX 1000
static struct {
    int size;
    unsigned char b[NETEV_MAX];
} s_netEv[32];
static int s_nNetEv;

static int fnModeSend(lua_State *L)
{
    unsigned char b[NETEV_MAX];
    int n = lua_gettop(L), i, len = 1;
    needOwner(L, "rc.mode.send");
    luaL_checkstring(L, 1);
    if (!modeHost()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (n > 32)
        return luaL_error(L, "rc.mode.send: at most 32 values");
    b[0] = (unsigned char)n;
    for (i = 1; i <= n; i++) {
        int t = lua_type(L, i);
        size_t sl = 0;
        const char *s = t == LUA_TSTRING ? lua_tolstring(L, i, &sl) : NULL;
        if (len + 11 + (int)sl > NETEV_MAX || sl > 0xffff)
            return luaL_error(L, "rc.mode.send: the values are too long (at most %d bytes packed)", NETEV_MAX);
        if (t == LUA_TNIL || t == LUA_TNONE)
            b[len++] = 0;
        else if (t == LUA_TBOOLEAN)
            b[len++] = lua_toboolean(L, i) ? 2 : 1;
        else if (t == LUA_TNUMBER && lua_isinteger(L, i)) {
            long long v = (long long)lua_tointeger(L, i);
            b[len++] = 3;
            memcpy(b + len, &v, 8);
            len += 8;
        } else if (t == LUA_TNUMBER) {
            double v = lua_tonumber(L, i);
            b[len++] = 4;
            memcpy(b + len, &v, 8);
            len += 8;
        } else if (t == LUA_TSTRING) {
            unsigned short l = (unsigned short)sl;
            b[len++] = 5;
            memcpy(b + len, &l, 2);
            memcpy(b + len + 2, s, sl);
            len += 2 + (int)sl;
        } else
            return luaL_error(L, "rc.mode.send: value %d is a %s (nil, booleans, numbers and strings only)", i,
                              luaL_typename(L, i));
    }
    netModeSendEvent(b, len);               /* (the host of a network race; nothing else) */
    if (lua_getglobal(L, "onModeEvent") == LUA_TFUNCTION) {
        for (i = 1; i <= n; i++)
            lua_pushvalue(L, i);
        lua_call(L, n, 0);
    } else
        lua_pop(L, 1);
    lua_pushboolean(L, 1);
    return 1;
}

/* netmode.c: the host's rc.mode.send arrived (a client); kept for the frame's script time */
void luaNetModeEvent(const unsigned char *blob, int size)
{
    if (size < 1 || size > NETEV_MAX)
        return;
    if (s_nNetEv >= 32) {
        logWarn("Lua: more than 32 of the host's mode events wait: one dropped");
        return;
    }
    s_netEv[s_nNetEv].size = size;
    memcpy(s_netEv[s_nNetEv].b, blob, (size_t)size);
    s_nNetEv++;
}

/* the waiting events of the host to the mode's mod: onModeEvent(name, ...) */
static int getEvent(LUAMOD *m, const char *name);
static void netEventsRun(void)
{
    LUAMOD *o = modeOwner();
    int k;
    for (k = 0; k < s_nNetEv; k++) {
        const unsigned char *b = s_netEv[k].b;
        int size = s_netEv[k].size, n = b[0], len = 1, i, ok = 1;
        if (!o || !getEvent(o, "onModeEvent"))
            continue;
        for (i = 0; i < n && ok; i++) {
            int t = len < size ? b[len++] : -1;
            if (t == 0)
                lua_pushnil(o->L);
            else if (t == 1 || t == 2)
                lua_pushboolean(o->L, t == 2);
            else if (t == 3 && len + 8 <= size) {
                long long v;
                memcpy(&v, b + len, 8);
                len += 8;
                lua_pushinteger(o->L, (lua_Integer)v);
            } else if (t == 4 && len + 8 <= size) {
                double v;
                memcpy(&v, b + len, 8);
                len += 8;
                lua_pushnumber(o->L, v);
            } else if (t == 5 && len + 2 <= size) {
                unsigned short l;
                memcpy(&l, b + len, 2);
                if (len + 2 + l > size)
                    ok = 0;
                else {
                    lua_pushlstring(o->L, (const char *)b + len + 2, l);
                    len += 2 + l;
                }
            } else
                ok = 0;
            if (!ok)
                lua_pop(o->L, i);           /* (the values pushed so far) */
        }
        if (!ok) {
            lua_pop(o->L, 1);               /* (the function) */
            logWarn("Lua: a broken mode event from the host dropped");
            continue;
        }
        logLevel(5, "Game modes (network): onModeEvent \"%s\" from the host (%i value(s))\n",
                 n > 0 && lua_type(o->L, -n) == LUA_TSTRING ? lua_tostring(o->L, -n) : "?", n);
        pcallBudget(o, n, 0, "onModeEvent");
    }
    s_nNetEv = 0;
}

/* netmode.c: the values the host of a network race sends for the mode's mod: "key=value\n" of every option that
 * is not perPlayer (the stored value, else the default); the bytes written, without the ending 0 */
int luaModeOptionsPack(const char *modeId, char *out, int size)
{
    const MODEDEF *d = modeDef(modeFindId(modeId));
    LUAMOD *m = NULL;
    int i, len = 0;
    out[0] = 0;
    for (i = 0; d && i < s_n; i++)
        if (s_mods[i].zip == d->ownerZip && !_stricmp(s_mods[i].name, d->owner))
            m = &s_mods[i];
    for (i = 0; m && i < m->nOpts; i++) {
        char v[1100], line[1200];
        int l;
        if (m->opts[i].perPlayer)
            continue;
        if (!readSetting(m, m->opts[i].key, v, sizeof(v)))
            lstrcpynA(v, m->opts[i].def, sizeof(v));
        if (strchr(v, '\n') || strchr(v, '\r'))
            continue;
        l = _snprintf(line, sizeof(line) - 1, "%s=%s\n", m->opts[i].key, v);
        if (l < 0 || len + l >= size)
            continue;
        memcpy(out + len, line, (size_t)l);
        len += l;
        out[len] = 0;
    }
    return len;
}

/* rc.mode.active(): the running mode's id, nil in a normal race */
static int fnModeActive(lua_State *L)
{
    if (modeActive())
        lua_pushstring(L, modeActiveDef()->id);
    else
        lua_pushnil(L);
    return 1;
}

static int s_modeEndDue;            /* rc.mode.finish called: onModeEnd in the next frame (not inside the call) */

/* rc.mode.finish({{car =, place =, text =}, ...} [, title]) */
static int fnModeFinish(lua_State *L)
{
    MODERESULT r[MODE_CARS];
    char title[64];
    int n = 0, i, cnt;
    needOwner(L, "rc.mode.finish");
    if (modeFinished())
        return 0;
    luaL_checktype(L, 1, LUA_TTABLE);
    cnt = (int)lua_rawlen(L, 1);
    for (i = 0; i < cnt && n < MODE_CARS; i++) {
        lua_rawgeti(L, 1, i + 1);
        if (lua_istable(L, -1)) {
            int t = lua_gettop(L);
            lua_getfield(L, t, "car");
            r[n].car = (int)luaL_optinteger(L, -1, 0) - 1;
            lua_getfield(L, t, "place");
            r[n].place = (int)luaL_optinteger(L, -1, n + 1);
            lua_pop(L, 2);
            lua_getfield(L, t, "text");
            textArg(L, lua_gettop(L), r[n].text, sizeof(r[n].text));
            lua_pop(L, 1);
            if (r[n].car >= 0 && r[n].car < racersCarCount())
                n++;
        }
        lua_pop(L, 1);
    }
    if (lua_istable(L, 3)) {                /* {resultsDelay = s}: the results page that much later */
        lua_getfield(L, 3, "resultsDelay");
        modeHoldResults((float)luaL_optnumber(L, -1, 0.0));
        lua_getfield(L, 3, "holdResults");     /* (until rc.mode.showResults) */
        if (lua_toboolean(L, -1))
            modeHoldResults(1e9f);
        lua_pop(L, 2);
    }
    if (!textArg(L, 2, title, sizeof(title)))
        modeNameForGame(modeActiveDef(), title, sizeof(title));
    modeSetResults(r, n, title);
    s_modeEndDue = 1;
    logMsg("Lua [%s]: rc.mode.finish: %i result(s), \"%s\"", modOf(L)->name, n, title);
    raceModeFinishAll();
    return 0;
}

/* rc.mode.respawn(on): the game's resets of the cars (water, bounds, the reset volumes, a flip that fails, the
 * player's Reset key, a stuck AI) on or off for this race; off, onRespawnBlocked(car, reason) tells the mode */
static int fnModeRespawn(lua_State *L)
{
    needOwner(L, "rc.mode.respawn");
    modeSetRespawn(lua_isnone(L, 1) ? 1 : lua_toboolean(L, 1));
    return 0;
}

/* rc.mode.respawnCar(car): the mode puts the car back on the nearest point of the AI's driving lines */
static int fnModeRespawnCar(lua_State *L)
{
    int c;
    needOwner(L, "rc.mode.respawnCar");
    c = carArg(L, 1);
    lua_pushboolean(L, modeRespawnCar(c));
    return 1;
}

/* rc.mode.holdEnd{seconds =, skippable =}: (after rc.mode.finish) the game's results page comes `seconds` (default
 * 20, at most 60) later; skippable = false (the default): the player's keys and buttons do nothing meanwhile (no
 * pause menu either); rc.mode.showResults ends the hold earlier. A script error or the mod's reload ends it at once. */
static int fnModeHoldEnd(lua_State *L)
{
    float sec = 20.0f;
    int skippable = 0;
    needOwner(L, "rc.mode.holdEnd");
    if (lua_istable(L, 1)) {
        lua_getfield(L, 1, "seconds");
        sec = (float)luaL_optnumber(L, -1, 20.0);
        lua_pop(L, 1);
        skippable = boolField(L, 1, "skippable", 0);
    }
    if (sec > 60.0f)
        sec = 60.0f;
    modeHoldEnd(sec, skippable);
    return 0;
}

/* rc.soundPlaying(handle): true while a sound of rc.playSound{..} plays */
static int fnSoundPlaying(lua_State *L)
{
    lua_pushboolean(L, sndWavePlaying((unsigned)luaL_optinteger(L, 1, 0)));
    return 1;
}

/* rc.mode.showResults(): a results page held by rc.mode.finish{resultsDelay} comes now */
static int fnModeShowResults(lua_State *L)
{
    needOwner(L, "rc.mode.showResults");
    modeReleaseResults();
    return 0;
}

/* rc.mode.freeze(car, on) */
static int fnModeFreeze(lua_State *L)
{
    int c;
    needOwner(L, "rc.mode.freeze");
    c = carArg(L, 1);
    modeSetFreeze(c, lua_isnone(L, 2) ? 1 : lua_toboolean(L, 2));
    return 0;
}

/* rc.mode.listText(car, text | nil [, color]) */
static int fnModeListText(lua_State *L)
{
    char t[48];
    int c, on;
    needOwner(L, "rc.mode.listText");
    c = carArg(L, 1);
    on = textArg(L, 2, t, sizeof(t));
    modeSetListText(c, t, colorArg(L, 3, 0xffffffffu), on);
    return 0;
}

/* rc.setCarTeam(car, n) */
static int fnSetCarTeam(lua_State *L)
{
    int c;
    needOwner(L, "rc.setCarTeam");
    c = carArg(L, 1);
    modeSetTeam(c, (int)luaL_checkinteger(L, 2));
    return 0;
}

/* rc.setCar(car, {model = "Overkill" | "Buggy" | "Warhammer", paint = 1 .. 4, physics = true}) / rc.setCar(car, nil):
 * the racer drives on as another RC car of the game (src\modern\modecar.c), or as its own again */
static int fnSetCar(lua_State *L)
{
    int c, model = -1, paint = 0, physics = 1;
    needOwner(L, "rc.setCar");
    c = carArg(L, 1);
    if (lua_istable(L, 2)) {
        const char *name;
        lua_getfield(L, 2, "model");
        name = lua_tostring(L, -1);
        model = modeCarModelIndex(name);
        lua_pop(L, 1);
        if (model < 0)
            return luaL_error(L, "rc.setCar: model must be \"Overkill\", \"Buggy\" or \"Warhammer\"");
        lua_getfield(L, 2, "paint");
        paint = (int)luaL_optinteger(L, -1, 1) - 1;
        lua_pop(L, 1);
        if (paint < 0 || paint > 3)
            return luaL_error(L, "rc.setCar: paint must be 1 .. 4");
        physics = boolField(L, 2, "physics", 1);
    } else if (!lua_isnoneornil(L, 2))
        return luaL_error(L, "rc.setCar: a table {model =, paint =} or nil");
    if (netModeRole()) {                    /* (API 1.5, the network: a car's physics is its own machine's; here
                                             * another machine's car only looks like the model) */
        RACECAR *own = racersPlayerCar(0);
        if (!own || own->index != c)
            physics = 0;
    }
    lua_pushboolean(L, modeCarSet(c, model, paint, physics));
    return 1;
}

/* rc.carName(car) */
static int fnCarName(lua_State *L)
{
    char out[0x100];
    RACECAR *rc;
    int c = carArg(L, 1);
    rc = racersCar(c);
    fromGame(rc && rc->name ? rc->name : "", out, sizeof(out));
    lua_pushstring(L, out);
    return 1;
}

/* rc.object(name) (API 1.14): a level object (an instance of the level's database) by its name in the race:
 * {x =, y =, z =, roadcar = true / false, driving = true / false (a road car on its path)}, nil when there is none */
static int fnObject(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    R3DINST *o = gmRaceScreen() && g_scene ? instFindName(g_scene, name) : NULL;
    int driving = 0, rdc;
    if (!o) {
        lua_pushnil(L);
        return 1;
    }
    rdc = roadcarState(name, &driving);
    lua_createtable(L, 0, 5);
    lua_pushnumber(L, o->matrix[12]);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, o->matrix[13]);
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, o->matrix[14]);
    lua_setfield(L, -2, "z");
    lua_pushboolean(L, rdc);
    lua_setfield(L, -2, "roadcar");
    lua_pushboolean(L, driving);
    lua_setfield(L, -2, "driving");
    return 1;
}

#ifdef RC_NATIVE_RENDER
/* API 1.26 (native renderer preview) rc.objectPose(name, matrix): a level object (an instance by its name) placed by a 4 x 4
 * matrix of 16 numbers (the game's row form: x axis, y axis, z axis, place - each with a 4th number 0, 0, 0, 1),
 * as the RcCarsRe-Blender add-on's animation player (scripts\lib\rcb_anim.lua) sets it every frame from the
 * Blender keys; true when the race has that object. The instance's own physics (a prop that rolls) may move it
 * again; its collision follows the matrix as the game's own moved instances do (instSetMatrix 0x44c8e0). */
static int fnObjectPose(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    R3DINST *o = gmRaceScreen() && g_scene ? instFindName(g_scene, name) : NULL;
    float m[16];
    int k;
    luaL_checktype(L, 2, LUA_TTABLE);
    for (k = 0; k < 16; k++) {
        lua_Number v;
        lua_rawgeti(L, 2, k + 1);
        if (!lua_isnumber(L, -1))
            return luaL_error(L, "rc.objectPose: the matrix needs 16 numbers");
        v = lua_tonumber(L, -1);
        if (!(v == v) || v > 1e6 || v < -1e6)
            return luaL_error(L, "rc.objectPose: a number out of range");
        m[k] = (float)v;
        lua_pop(L, 1);
    }
    if (o)
        instSetMatrix(o, m, 0);
    lua_pushboolean(L, o != NULL);
    return 1;
}
#endif

/* rc.modeItem(name [, on]) (API 1.23): a level object of the class ModeItem (a game mode's pickup, modeitem.c)
 * shown (true) or hidden (false); returns true when the level has that item. Without on: true / false whether it
 * shows, nil when there is no such item */
static int fnModeItem(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    if (lua_isnoneornil(L, 2)) {
        int k = gmRaceScreen() ? modeItemShown(name) : -1;
        if (k < 0)
            lua_pushnil(L);
        else
            lua_pushboolean(L, k);
        return 1;
    }
    lua_pushboolean(L, gmRaceScreen() && modeItemShow(name, lua_toboolean(L, 2)));
    return 1;
}

/* rc.roadcarSound(name, on) (API 1.14): the road car's own class sound (the level's Roadcar channel) off or on
 * again, for a script that gives it a sound of its own (rc.playSound{object = name}); true when the level has that
 * road car. Kept until the level is left. */
static int fnRoadcarSound(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    lua_pushboolean(L, gmRaceScreen() && roadcarSetSound(name, lua_isnone(L, 2) || lua_toboolean(L, 2)));
    return 1;
}

/* rc.distance(car1, car2): metres between the two cars */
static int fnDistance(lua_State *L)
{
    int a = carArg(L, 1), b = carArg(L, 2);
    const float *p = racersCar(a)->matrix, *q = racersCar(b)->matrix;
    float x, y, z;
    if (!p || !q)
        return 0;
    x = p[12] - q[12], y = p[13] - q[13], z = p[14] - q[14];
    lua_pushnumber(L, sqrtf(x * x + y * y + z * z));
    return 1;
}

/* a list of cars {1, 3, ..} at field k of the table at t as a bit set (racer i: bit i), the car itself left out */
static unsigned carSetField(lua_State *L, int t, const char *k, int self)
{
    unsigned set = 0;
    lua_getfield(L, t, k);
    if (lua_istable(L, -1)) {
        int i, n = (int)lua_rawlen(L, -1);
        for (i = 1; i <= n; i++) {
            int c;
            lua_rawgeti(L, -1, i);
            c = (int)lua_tointeger(L, -1) - 1;
            lua_pop(L, 1);
            if (c >= 0 && c < MODE_CARS && c != self)
                set |= 1u << c;
        }
    }
    lua_pop(L, 1);
    return set;
}

/* rc.ai(car, {mode = "chase" | "flee" | "stop" | "path", target =, targets = {..}, from = {..}, speed =, caution =}) */
static int fnAi(lua_State *L)
{
    int c, kind = 0, player = -1, gear = 0, mode, target = -1;
    float kmh = 0.0f, speed, caution;
    unsigned from = 0;
    const char *ms;
    needOwner(L, "rc.ai");
    if (!modeActiveDef()->aiScript)
        return luaL_error(L, "rc.ai: the mode was registered with ai = \"race\"");
    c = carArg(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    if (!racersScriptInfo(c, &kind, &player, &gear, &kmh) || (kind != 1 && kind != 3)) {
        lua_pushboolean(L, 0);              /* (a player's car is not driven by the script) */
        return 1;
    }
    lua_getfield(L, 2, "mode");
    ms = luaL_optstring(L, -1, "path");
    mode = !strcmp(ms, "chase") ? MODEAI_CHASE : !strcmp(ms, "flee") ? MODEAI_FLEE : !strcmp(ms, "stop") ? MODEAI_STOP :
           !strcmp(ms, "path") ? MODEAI_PATH : -1;
    lua_pop(L, 1);
    if (mode < 0)
        return luaL_error(L, "rc.ai: mode must be \"chase\", \"flee\", \"stop\" or \"path\"");
    lua_getfield(L, 2, "speed");
    speed = (float)luaL_optnumber(L, -1, 1.0);
    lua_getfield(L, 2, "caution");
    caution = (float)luaL_optnumber(L, -1, 6.0);
    lua_pop(L, 2);
    if (mode == MODEAI_CHASE) {
        lua_getfield(L, 2, "target");
        if (!lua_isnil(L, -1)) {
            target = (int)luaL_checkinteger(L, -1) - 1;
            if (target < 0 || target >= racersCarCount() || target == c)
                return luaL_error(L, "rc.ai: target must be another car");
        }
        lua_pop(L, 1);
        from = carSetField(L, 2, "targets", c);
    } else if (mode == MODEAI_FLEE)
        from = carSetField(L, 2, "from", c);
    modeSetAi(c, mode, target, from, speed, caution);
    lua_pushboolean(L, 1);
    return 1;
}

/* onModeStart(info) / onModeFrame(dt) / onModeTimer() / onModeEnd(): only to the active mode's mod */
static void modeEvent(const char *name, int withInfo, double dt, int withDt)
{
    LUAMOD *m = modeOwner();
    if (!m || !getEvent(m, name))
        return;
    if (withInfo) {
        const MODEDEF *d = modeActiveDef();
        RACECAR *p = racersPlayerCar(0);
        pushRace(m->L);
        lua_pushstring(m->L, d->id);
        lua_setfield(m->L, -2, "id");
        lua_pushinteger(m->L, p ? p->index + 1 : 0);
        lua_setfield(m->L, -2, "player");
        lua_pushinteger(m->L, d->minCars);
        lua_setfield(m->L, -2, "minCars");
        lua_pushinteger(m->L, d->maxCars);
        lua_setfield(m->L, -2, "maxCars");
        lua_pushboolean(m->L, netModeRole() != 0);  /* (API 1.5) */
        lua_setfield(m->L, -2, "network");
        lua_pushboolean(m->L, modeHost());
        lua_setfield(m->L, -2, "host");
        pcallBudget(m, 1, 0, name);
    } else if (withDt) {
        lua_pushnumber(m->L, dt);
        pcallBudget(m, 1, 0, name);
    } else
        pcallBudget(m, 0, 0, name);
}

/* Only the values exposed by rc.career count as changes. In particular, ignore lap records and paint. */
typedef struct CAREER {
    const PLAYER *profile;
    char name[16];
    int cash, points, car;
    int owned[3], parts[3][3], places[10];
} CAREER;

static void careerRead(CAREER *c)
{
    const PLAYER *p = plrGetCurrent();
    int i;
    memset(c, 0, sizeof(*c));
    if (!p)
        return;
    c->profile = p;
    lstrcpynA(c->name, p->name, sizeof(c->name));
    c->cash = p->points;
    c->points = p->score;
    c->car = p->car + 1;
    for (i = 0; i < 3; i++) {
        c->owned[i] = !!p->cars[i].owned;
        memcpy(c->parts[i], p->cars[i].value, sizeof(c->parts[i]));
    }
    for (i = 0; i < 10; i++)
        if (p->tracks[i].place != 0x7fffffff)
            c->places[i] = p->tracks[i].place + 1;
}

static int fnCareer(lua_State *L)
{
    CAREER c;
    char name[64];
    int i;
    careerRead(&c);
    if (!c.profile) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 6);
    fromGame(c.name, name, sizeof(name));
    lua_pushstring(L, name);
    lua_setfield(L, -2, "name");
    setField(L, "cash", c.cash);
    setField(L, "points", c.points);
    setField(L, "car", c.car);
    lua_createtable(L, 3, 0);
    for (i = 0; i < 3; i++) {
        lua_createtable(L, 0, 4);
        lua_pushboolean(L, c.owned[i]);
        lua_setfield(L, -2, "owned");
        setField(L, "booster", c.parts[i][0]);
        setField(L, "engine", c.parts[i][1]);
        setField(L, "tires", c.parts[i][2]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "cars");
    lua_createtable(L, 10, 0);
    for (i = 0; i < 10; i++)
        if (c.places[i]) {
            lua_pushinteger(L, c.places[i]);
            lua_rawseti(L, -2, i + 1);
        }
    lua_setfield(L, -2, "places");
    return 1;
}

/* rc.mods() (API 1.31): every mod in the Mods screen's order, and whether files that are read only at the start differ
 * from those the game started with */
static int fnMods(lua_State *L)
{
    const LUAMOD *m = modOf(L);
    int n = modsListCount(), i;
    lua_createtable(L, n, 0);
    for (i = 0; i < n; i++) {
        MODSTAT mod;
        char title[3 * sizeof(mod.name)], ignored[sizeof(mod.name)];
        modsListGet(i, &mod);
        if (mod.title[0])
            lstrcpynA(title, mod.title, sizeof(title));
        else if (platUtf8ToCp(1252, mod.name, ignored, sizeof(ignored)) > 0)
            lstrcpynA(title, mod.name, sizeof(title));
        else                                /* a file name is not always UTF-8 */
            fromGame(mod.name, title, sizeof(title));
        lua_createtable(L, 0, 4);
        lua_pushstring(L, mod.name);
        lua_setfield(L, -2, "name");
        lua_pushstring(L, title);
        lua_setfield(L, -2, "title");
        lua_pushboolean(L, mod.loaded);
        lua_setfield(L, -2, "loaded");
        lua_pushboolean(L, mod.zip == m->zip && !_stricmp(mod.name, m->name));
        lua_setfield(L, -2, "own");
        lua_rawseti(L, -2, i + 1);
    }
    lua_pushboolean(L, modsRestartNeeded() != 0);
    return 2;
}

/* rc.disableSelf([notice]) (API 1.31): pcallBudget closes the scripts when the running call returns, moddisable.c does
 * the rest */
static int fnDisableSelf(lua_State *L)
{
    LUAMOD *m = modOf(L);
    char *notice = modsDisableAsk(m->name, m->zip);     /* first: an error below must not leave the mod enabled */
    char utf8[4 * MODS_NOTICE_MAX], text[sizeof(utf8)];
    if (!notice)
        return luaL_error(L, "rc.disableSelf: out of memory");
    notice[0] = 0;
    if (pickText(L, 1)) {
        const char *s = lua_tostring(L, -1);
        size_t n = strlen(s);
        if (n >= sizeof(utf8))
            for (n = sizeof(utf8) - 1; n && ((unsigned char)s[n] & 0xc0) == 0x80; n--)
                ;                           /* (cut between two characters, or the text is no UTF-8 any more) */
        memcpy(utf8, s, n);
        utf8[n] = 0;
        toGame(utf8, text, sizeof(text));
        lstrcpynA(notice, text, MODS_NOTICE_MAX);
    } else if (!lua_isnoneornil(L, 1))
        logWarn("Lua [%s]: rc.disableSelf: the notice is neither a text nor a language table", m->name);
    logMsg("Lua [%s]: rc.disableSelf: %s", m->name, notice[0] ? notice : "no notice");
    return 0;
}

static void setFuncs(lua_State *L, const luaL_Reg *r)
{
    luaL_setfuncs(L, r, 0);
}

/* rc.events: the set of the events this build calls, {onLoad = true, ...}; an event missing here looks unsupported to
 * the scripts */
static void pushSupportedEvents(lua_State *L)
{
    static const char *const events[] = {
        "onLoad", "onMenu", "onRaceStart", "onFrame", "onLap", "onCheckpoint", "onHit", "onWater", "onRespawn",
        "onObjectHit", "onRaceEnd", "onOptionChanged", "onBoost", "onJump", "onLand", "onLanding", "onOvertake",
        "onCollision", "onDogAttack", "onPause", "onResume", "onChat", "onCountdown", "onProfile", "onCareer",
        "onModeLoad", "onModeStart", "onModeFrame", "onModeTimer", "onModeEnd", "onModeEvent", "onRespawnBlocked",
#ifdef RC_NATIVE_RENDER
        "onMenu3dFrame", "onReload",
#endif
        NULL};
    int i;
    lua_newtable(L);
    for (i = 0; events[i]; i++) {
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, events[i]);
    }
}

static void openSandbox(LUAMOD *m)
{
    static const luaL_Reg rcFuncs[] = {
        {"race", fnRace}, {"car", fnCar}, {"player", fnPlayer}, {"screen", fnScreen},
        {"hudText", fnHudText}, {"hudRect", fnHudRect}, {"hudImage", fnHudImage}, {"playSound", fnPlaySound},
        {"log", fnPrint}, {"warn", fnWarn}, {"setting", fnSetting}, {"setSetting", fnSetSetting},
        {"options", fnOptions}, {"readFile", fnReadFile}, {"readUserFile", fnReadUserFile}, {"include", fnInclude},
        {"camera", fnCamera}, {"cameraInfo", fnCameraInfo}, {"fog", fnFog}, {"resetFog", fnResetFog},
        {"sun", fnSun}, {"resetSun", fnResetSun}, {"lights", fnLights}, {"resetLights", fnResetLights},
        {"water", fnWater}, {"resetWater", fnResetWater}, {"veil", fnVeil}, {"rumble", fnRumble}, {"lightBar", fnLightBar},
        {"triggers", fnTriggers}, {"formatTime", fnFormatTime}, {"padSound", fnPadSound}, {"padHaptics", fnPadHaptics},
        {"pause", fnPause}, {"timeScale", fnTimeScale}, {"registerMenu", fnRegisterMenu}, {"registerTrack", fnRegisterTrack}, {"registerModel", fnRegisterModel}, {"startRace", fnStartRace}, {"addSpin", fnAddSpin}, {"hud", fnHud}, {"screenshot", fnScreenshot},
        {"graphics", fnGraphics}, {"lang", fnLang}, {"text", fnText}, {"registerMode", fnRegisterMode}, {"registerCar", fnRegisterCar}, {"registerBody", fnRegisterBody}, {"registerSkin", fnRegisterSkin},
        {"setCar", fnSetCar}, {"setCarTeam", fnSetCarTeam}, {"carName", fnCarName}, {"distance", fnDistance}, {"leaveRace", fnLeaveRace}, {"object", fnObject}, {"modeItem", fnModeItem}, {"roadcarSound", fnRoadcarSound},
        {"ai", fnAi}, {"stopSound", fnStopSound}, {"listModFiles", fnListModFiles},
        {"levelAmbient", fnLevelAmbient}, {"cameraPath", fnCameraPath},
        {"soundPlaying", fnSoundPlaying}, {"hudParts", fnHudParts}, {"textWidth", fnTextWidth},
        {"replaceTexture", fnReplaceTexture}, {"restoreTexture", fnRestoreTexture},
        {"restoreTextures", fnRestoreTextures}, {"weather", fnWeather}, {"registerWeather", fnRegisterWeather}, {"carLamps", fnCarLamps}, {"carPart", fnCarPart}, {"carTires", fnCarTires},
        {"checkpoint", fnCheckpoint},
        {"career", fnCareer}, {"registerPage", luaRegisterPage}, {"updatePage", luaUpdatePage},
        {"openPage", luaOpenPage}, {"closePage", luaClosePage}, {"messageBox", luaMessageBox},
        {"mods", fnMods}, {"disableSelf", fnDisableSelf},
#ifdef RC_NATIVE_RENDER
        {"addLight", fnAddLight}, {"objectPose", fnObjectPose},
#endif
        {NULL, NULL}};
    static const luaL_Reg modeFuncs[] = {{"countdown", fnModeCountdown}, {"holdStart", fnModeHoldStart},
                                         {"message", fnModeMessage},
                                         {"timer", fnModeTimer}, {"timeLeft", fnModeTimeLeft}, {"clock", fnModeClock},
                                         {"active", fnModeActive}, {"finish", fnModeFinish}, {"freeze", fnModeFreeze},
                                         {"host", fnModeHost}, {"send", fnModeSend},
                                         {"listText", fnModeListText}, {"respawn", fnModeRespawn},
                                         {"respawnCar", fnModeRespawnCar}, {"showResults", fnModeShowResults},
                                         {"holdEnd", fnModeHoldEnd},
                                         {NULL, NULL}};
    static const luaL_Reg inputFuncs[] = {{"key", fnInputKey}, {"pressed", fnInputPressed}, {"mouse", fnInputMouse},
                                          {"pad", fnInputPad}, {"capture", fnInputCapture}, {NULL, NULL}};
    static const luaL_Reg statsFuncs[] = {{"get", fnStatsGet}, {"set", fnStatsSet}, {"add", fnStatsAdd},
                                          {NULL, NULL}};
    static const luaL_Reg osFuncs[] = {{"clock", fnClock}, {"time", fnTime}, {"date", fnDate}, {NULL, NULL}};
    static const char *const drop[] = {"dofile", "loadfile", "require", "module", NULL};
    lua_State *L = m->L;
    int i;
    *(LUAMOD **)lua_getextraspace(L) = m;
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1);
    lua_settop(L, 0);
    for (i = 0; drop[i]; i++) {
        lua_pushnil(L);
        lua_setglobal(L, drop[i]);
    }
    lua_getglobal(L, LUA_STRLIBNAME);
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");            /* (binary chunks can't be loaded anyway) */
    lua_pop(L, 1);
    lua_pushcfunction(L, fnPrint);
    lua_setglobal(L, "print");
    lua_pushcfunction(L, fnWarn);
    lua_setglobal(L, "warn");
    lua_pushcfunction(L, fnCollect);
    lua_setglobal(L, "collectgarbage");
    lua_pushcfunction(L, fnLoad);
    lua_setglobal(L, "load");
    lua_newtable(L);
    setFuncs(L, osFuncs);
    lua_setglobal(L, "os");
    lua_newtable(L);
    setFuncs(L, rcFuncs);
    lua_pushstring(L, LUA_API_VERSION);
    lua_setfield(L, -2, "version");
    lua_pushstring(L, m->name);
    lua_setfield(L, -2, "modName");
    pushSupportedEvents(L);
    lua_setfield(L, -2, "events");
    lua_newtable(L);
    setFuncs(L, statsFuncs);
    lua_setfield(L, -2, "stats");
    lua_newtable(L);
    setFuncs(L, inputFuncs);
    lua_setfield(L, -2, "input");
    lua_newtable(L);
    setFuncs(L, modeFuncs);
    lua_setfield(L, -2, "mode");
#ifdef RC_NATIVE_RENDER
    menu3dLuaRegister(L, m->name);          /* (API 1.27, native renderer: rc.menu3d ...) */
#endif
    lua_setglobal(L, "rc");
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "rc.loaded");
    lua_sethook(L, luaHook, LUA_MASKCOUNT, LUA_HOOK_STEP);
}

/* the mod's state made and its entry scripts run, then onLoad(); 1 when scripts were found */
/* the hot reload's stamp: the folder mod's *.lua, and (API 1.2) its *.ini / *.txt (a script's data files, e.g.
 * photo_mode's controls.ini) */
static unsigned scriptStamp(LUAMOD *m)
{
    unsigned a = modsOwnStamp(m->index, "lua");
#ifdef RC_NATIVE_RENDER                     /* (API 1.27, native renderer: a script's *.json too, e.g. carparts.json) */
    return a ? a ^ modsOwnStamp(m->index, "ini") * 31u ^ modsOwnStamp(m->index, "txt") * 131u ^
                   modsOwnStamp(m->index, "json") * 1031u : 0u;
#else
    return a ? a ^ modsOwnStamp(m->index, "ini") * 31u ^ modsOwnStamp(m->index, "txt") * 131u : 0u;
#endif
}

static int loadMod(LUAMOD *m)
{
    char **list = NULL;
    int n, i;
    m->off = 0;
    m->errors = 0;
    m->warnedNear = 0;
    m->stamp = scriptStamp(m);
    if (modsDisableAsked(m->name, m->zip)) {
        m->off = 1;
        return 0;
    }
    n = modsOwnList(m->index, "lua", &list);
    for (i = 0; i < n; i++) {
        const char *k = list[i], *sl = strchr(k, '\\');
        int entry = !sl || (!strncmp(k, "scripts\\", 8) && !strchr(k + 8, '\\'));
        if (!entry)
            continue;
        if (!m->L) {
            if (!(m->L = lua_newstate(luaAlloc, m))) {
                logErr("Lua [%s]: no Lua state (out of memory)", m->name);
                break;
            }
            openSandbox(m);
        }
        lua_pushcfunction(m->L, fnInclude);
        lua_pushstring(m->L, k);
        if (pcallBudget(m, 1, 0, k))
            m->scripts++;
        if (!m->L)
            break;                              /* (switched off by the errors) */
        logMsg("Lua [%s]: %s loaded", m->name, k);
    }
    modsOwnListFree(list, n);
    if (m->L && getEvent(m, "onLoad"))
        pcallBudget(m, 0, 0, "onLoad");
    if (m->L)
        logMsg("Lua [%s]: %i script(s), %u KB", m->name, m->scripts, (unsigned)(m->mem >> 10));
    return m->L != NULL;
}

#ifdef RC_NATIVE_RENDER
/* (API 1.27, native renderer) the hot reload of a mod whose script defines onReload: its state is kept (its globals, so a
 * script's `state = state or {}` survives), what it registered is dropped as when the state closes (modes, cars,
 * menu entries, tracks, weathers, sounds, HUD parts and pictures, replaced textures, ambience, camera path, menu
 * scene, options), its entry scripts run again (rc.include's cache emptied) and onReload() is called instead of
 * onLoad (a script calls its own setup from it). 1 done, 0: the state is gone (the errors switched it off). */
static int reloadInPlace(LUAMOD *m)
{
    char **list = NULL;
    int n, i;
    if (modeOwner() == m)
        modeReleaseResults();
    modeUnregisterOwner(m->name, m->zip);
    modCarUnregisterOwner(m->name, m->zip);
    menuEntriesDrop(m);
    luaPagesDrop(m->L);
    modTrackUnregisterOwner(m->name, m->zip);
    weatherUnregisterOwner(m->name, m->zip);
    loopsStop(m);
    hudPartsRelease();
    retexRelease(m);
    levelSoundReleaseFor(m);
    pathForget(m);
    menu3dOwnerGone(m->name);
    luaFxReleaseControls();
    luaFxCamSet(NULL);
    for (i = 0; i < m->nTex; i++)
        if (m->tex[i].own && m->tex[i].tex)
            texDestroy(m->tex[i].tex);
    m->nTex = 0;
    memFree(m->opts);
    m->opts = NULL;
    m->nOpts = 0;
    m->off = 0;
    m->errors = 0;
    m->warnedNear = 0;
    m->scripts = 0;
    m->stamp = scriptStamp(m);
    lua_newtable(m->L);
    lua_setfield(m->L, LUA_REGISTRYINDEX, "rc.loaded");
    n = modsOwnList(m->index, "lua", &list);
    for (i = 0; i < n && m->L; i++) {
        const char *k = list[i], *sl = strchr(k, '\\');
        if (sl && (strncmp(k, "scripts\\", 8) || strchr(k + 8, '\\')))
            continue;
        lua_pushcfunction(m->L, fnInclude);
        lua_pushstring(m->L, k);
        if (pcallBudget(m, 1, 0, k))
            m->scripts++;
    }
    modsOwnListFree(list, n);
    if (m->L && getEvent(m, "onReload"))
        pcallBudget(m, 0, 0, "onReload");
    if (m->L)
        logMsg("Lua [%s]: hot reload with the state kept: %i script(s) run again, onReload called, %u KB", m->name,
               m->scripts, (unsigned)(m->mem >> 10));
    return m->L != NULL;
}

/* (API 1.27, native renderer) for menu3d.c: the top screen's name (as onMenu gives it); onMenu3dFrame(dt) to every mod with
 * one, while a menu scene shows */
static const char *screenName(void);
const char *luaMenuScreen(void)
{
    return screenName();
}

void luaEvMenu3dFrame(float dt)
{
    LUAMOD *m;
    for (m = s_mods; m && m < s_mods + s_n; m++) {
        if (!getEvent(m, "onMenu3dFrame"))
            continue;
        lua_pushnumber(m->L, dt);
        pcallBudget(m, 1, 0, "onMenu3dFrame");
    }
}

/* (menu3d.c, the mod's main menu pages) a function of the mod's state kept in its registry (luaL_ref) called with no
 * arguments, as an rc.registerMenu entry's onSelect; 0 when the mod or its state is gone */
int luaModCallRef(const char *mod, int ref, const char *what)
{
    LUAMOD *m;
    for (m = s_mods; m && m < s_mods + s_n; m++) {
        if (_stricmp(m->name, mod) || !m->L || m->off || m->depth)
            continue;
        lua_rawgeti(m->L, LUA_REGISTRYINDEX, ref);
        if (!lua_isfunction(m->L, -1)) {
            lua_pop(m->L, 1);
            return 0;
        }
        pcallBudget(m, 0, 0, what);
        return 1;
    }
    return 0;
}

/* (hotreload.c) a picture changed: the scripts' HUD pictures are read again at their next use */
void luaModsDropPictures(void)
{
    LUAMOD *m;
    int i;
    s_nHud = 0;                             /* (this frame's items may point at them) */
    for (m = s_mods; m && m < s_mods + s_n; m++) {
        for (i = 0; i < m->nTex; i++)
            if (m->tex[i].own && m->tex[i].tex)
                texDestroy(m->tex[i].tex);
        m->nTex = 0;
    }
}
#endif

static void loadAll(void)
{
    int i, n = modsOwnCount(), on = 0;
    s_started = 1;
    s_mods = NULL;
    s_n = 0;
    if (!g_modern.luaScripts) {
        logMsg("Lua: off (RcCarsRe.ini [Mods] LuaScripts=0)");
        return;
    }
    if (n <= 0)
        return;
    s_mods = (LUAMOD *)memCalloc((size_t)n, sizeof(LUAMOD));
    if (!s_mods)
        return;
    for (i = 0; i < n; i++) {                   /* the lowest priority first */
        LUAMOD *m = &s_mods[s_n];
        if (!modsOwnInfo(i, m->name, sizeof(m->name), &m->zip, NULL, 0))
            continue;
        m->index = i;
        iniPath(m);
        s_n++;
        on += loadMod(m);
    }
    logMsg("Lua: %s, %i mod(s) with scripts (LuaBudget=%i instructions a call, %u MB a mod)", LUA_RELEASE, on,
           g_modern.luaBudget, LUA_MEM_LIMIT >> 20);
}

static void closeAll(void)
{
    int i;
    for (i = 0; i < s_n; i++)
        closeState(&s_mods[i]);
    memFree(s_mods);
    s_mods = NULL;
    s_n = 0;
    s_nHud = 0;
    sndOneShotsStop();
    luaFxResetAll(1);                       /* (API 1.1: the scripts' camera, fog, sun, lights, water) */
    padScriptReset();                       /* (their light bar and trigger effects) */
    s_paused = 0;
}

void luaModsTerm(void)
{
    if (s_n)
        logMsg("Lua: the scripts' states closed");
    closeAll();
}

int luaModsReload(void)
{
    int i, n = 0;
    closeAll();
    loadAll();
    for (i = 0; i < s_n; i++)
        n += s_mods[i].L != NULL;
    return n;
}

/* ---- the events ---- */

#define EACH_MOD(m) for (m = s_mods; m && m < s_mods + s_n; m++)

static void careerFrame(void)
{
    static CAREER last;
    CAREER now;
    LUAMOD *m;
    careerRead(&now);
    if (!memcmp(&last, &now, sizeof(now)))
        return;
    memcpy(&last, &now, sizeof(last));
    EACH_MOD(m)
        if (getEvent(m, "onCareer"))
            pcallBudget(m, 0, 0, "onCareer");
}

static void evCar(const char *name, int car, int nExtra, double a, double b)
{
    LUAMOD *m;
    EACH_MOD(m) {
        if (!getEvent(m, name))
            continue;
        lua_pushinteger(m->L, car + 1);
        if (nExtra > 0)
            lua_pushnumber(m->L, a);
        if (nExtra > 1)
            lua_pushnumber(m->L, b);
        pcallBudget(m, 1 + nExtra, 0, name);
    }
}

/* racelogic.c raceScriptRaceAgain (RACE 0x27e: the results' "Race again", the pause menu's restart, the
 * network's race again): everything the scripts hold is released at the next frame, as when the race is left */
void luaEvRaceAgain(void)
{
    s_againDue = 1;
}

void luaEvRaceStart(void)
{
    LUAMOD *m;
    s_raceEnded = 0;
    raceEventsReset();
    s_modeEndDue = 0;
    EACH_MOD(m) {
        if (!getEvent(m, "onRaceStart"))
            continue;
        pushRace(m->L);
        pcallBudget(m, 1, 0, "onRaceStart");
    }
    if (modeActive()) {                     /* (API 1.4: the game mode's start, to its own mod only) */
        modeStart();
        logMsg("Game modes: onModeStart of \"%s\" (%i car(s))", modeActiveDef()->id, racersCarCount());
        modeEvent("onModeStart", 1, 0.0, 0);
    }
}

void luaEvRaceEnd(int n, const RACERREC *tab)
{
    LUAMOD *m;
    int i;
    if (s_raceEnded || !s_n)
        return;
    s_raceEnded = 1;
    if (!modeActive()) {                    /* (API 1.4: a game mode's look and controls stay on its end screen (its
                                             * end shot); the race's leaving, "Race again" and a reload still reset
                                             * them) */
        luaFxResetAll(1);                   /* (API 1.1: the race's fog / sun / lights / water, the camera; onRaceEnd
                                             * may set new) */
        luaFxReleaseControls();             /* (API 1.2: pause, HUD, capture, time scale) */
    }
    EACH_MOD(m) {
        if (!getEvent(m, "onRaceEnd"))
            continue;
        lua_createtable(m->L, n, 0);
        for (i = 0; i < n; i++) {
            const RACERREC *r = &tab[i];
            if (!r->car)
                continue;
            lua_createtable(m->L, 0, 8);
            lua_pushinteger(m->L, r->car->index + 1);
            lua_setfield(m->L, -2, "car");
            lua_pushinteger(m->L, i + 1);
            lua_setfield(m->L, -2, "place");
            lua_pushboolean(m->L, r->state == 2);
            lua_setfield(m->L, -2, "finished");
            lua_pushnumber(m->L, r->raceTime);
            lua_setfield(m->L, -2, "time");
            if (r->bestLap < 1e6f) {
                lua_pushnumber(m->L, r->bestLap);
                lua_setfield(m->L, -2, "bestLap");
            }
            lua_pushinteger(m->L, r->lap);
            lua_setfield(m->L, -2, "lap");
            lua_pushstring(m->L, r->car->name ? r->car->name : "");
            lua_setfield(m->L, -2, "name");
            lua_rawseti(m->L, -2, i + 1);
        }
        pcallBudget(m, 1, 0, "onRaceEnd");
    }
    EACH_MOD(m)
        statsFlush(m);                      /* (rc.stats: written at the race's end) */
}

void luaEvLap(int car, int lap, float lapTime)
{
    if (s_n)
        evCar("onLap", car, 2, (double)lap, (double)lapTime);
}

void luaEvCheckpoint(int car, int cp)
{
    if (s_n)
        evCar("onCheckpoint", car, 1, (double)cp, 0.0);
}

void luaEvHit(int car, int strength)
{
    if (s_n)
        evCar("onHit", car, 1, (double)strength, 0.0);
}

/* racers.c carStoneHit: a car knocked a loose object of the level (a can, a ball, a bottle ...): onObjectHit(car,
 * name), once per knock (the object is marked until its hit sound has played) */
void luaEvObjectHit(int car, const char *name)
{
    LUAMOD *m;
    if (!s_n)
        return;
    EACH_MOD(m) {
        if (!getEvent(m, "onObjectHit"))
            continue;
        lua_pushinteger(m->L, car + 1);
        lua_pushstring(m->L, name ? name : "");
        pcallBudget(m, 2, 0, "onObjectHit");
    }
}

void luaEvWater(int car)
{
    if (s_n)
        evCar("onWater", car, 0, 0.0, 0.0);
}

void luaEvRespawn(int car)
{
    if (s_n)
        evCar("onRespawn", car, 0, 0.0, 0.0);
}

/* ---- API 1.1's events ---- */

/* a boolean as the event's second argument (onBoost) */
static void evCarBool(const char *name, int car, int on)
{
    LUAMOD *m;
    EACH_MOD(m) {
        if (!getEvent(m, name))
            continue;
        lua_pushinteger(m->L, car + 1);
        lua_pushboolean(m->L, on);
        pcallBudget(m, 2, 0, name);
    }
}

void luaEvCarStep(int car, int onGround, int boosting, float dt)
{
    RACECAR *rc;
    if (!s_n || car < 0 || car >= CARS_MAX)
        return;
    rc = racersCar(car);
    if (!s_car[car].seen) {                 /* (the first step: the state as it is, no events) */
        s_car[car].seen = 1;
        s_car[car].ground = onGround;
        s_car[car].boost = boosting;
        return;
    }
    if (boosting != s_car[car].boost) {
        s_car[car].boost = boosting;
        evCarBool("onBoost", car, boosting);
    }
    if (!rc || rc->state != 1) {            /* (racing only: not the cars' settling at the start) */
        s_car[car].ground = onGround;
        s_car[car].air = 0.0f;
        s_car[car].jumped = 0;
        return;
    }
    if (!onGround) {
        s_car[car].air += dt;
        if (!s_car[car].jumped && s_car[car].air >= JUMP_MIN) {
            s_car[car].jumped = 1;
            evCar("onJump", car, 0, 0.0, 0.0);
        }
    } else {
        if (s_car[car].jumped)
            evCar("onLand", car, 1, (double)s_car[car].air, 0.0);
        s_car[car].jumped = 0;
        s_car[car].air = 0.0f;
    }
    s_car[car].ground = onGround;
}

/* API 1.25: onLanding(car, {airTime, pitch, roll, yaw, upDot}): a local player's car touched down after at least
 * 0.3 s in the air (racers.c; the turns of src\modern\airtrick.c), in every mode */
void luaEvLanding(int car, float airTime, const float *turns, float upDot)
{
    static const char *const nm[3] = {"pitch", "roll", "yaw"};
    LUAMOD *m;
    int k;
    if (!s_n)
        return;
    EACH_MOD(m) {
        if (!getEvent(m, "onLanding"))
            continue;
        lua_pushinteger(m->L, car + 1);
        lua_createtable(m->L, 0, 5);
        lua_pushnumber(m->L, airTime);
        lua_setfield(m->L, -2, "airTime");
        for (k = 0; k < 3; k++) {
            lua_pushnumber(m->L, turns[k]);
            lua_setfield(m->L, -2, nm[k]);
        }
        lua_pushnumber(m->L, upDot);
        lua_setfield(m->L, -2, "upDot");
        pcallBudget(m, 2, 0, "onLanding");
    }
}

/* onCollision(car1, car2, strength, kind): car2 nil for a road car; one call per pair while a contact goes on */
static void evCollision(int a, int b, float kmh)
{
    LUAMOD *m;
    double now = nowSec();
    int bi = b < 0 ? CARS_MAX : b;
    if (a < 0 || a >= CARS_MAX || b >= CARS_MAX)
        return;
    if (now - s_pairTime[a][bi] < COLL_GAP) {
        s_pairTime[a][bi] = now;
        return;
    }
    s_pairTime[a][bi] = now;
    EACH_MOD(m) {
        if (!getEvent(m, "onCollision"))
            continue;
        lua_pushinteger(m->L, a + 1);
        if (b >= 0)
            lua_pushinteger(m->L, b + 1);
        else
            lua_pushnil(m->L);
        lua_pushnumber(m->L, kmh);
        lua_pushstring(m->L, b >= 0 ? "car" : "roadcar");
        pcallBudget(m, 4, 0, "onCollision");
    }
}

void luaEvCollision(int car1, int car2, float kmh)
{
    modeContact(car1, car2);                /* (API 1.4: rc.car(i).contacts of this frame) */
    netModeReportContact(car1, car2, kmh);  /* (API 1.5: a network client's own car's contact to the host's script) */
    if (s_n)
        evCollision(car1, car2, kmh);
}

/* a car's collision object as its racer's number, -1 when it is none of them */
static int carOf(const struct COLLOBJ *o)
{
    int i, n = racersCarCount();
    for (i = 0; o && i < n; i++) {
        struct COLLOBJ *c = NULL;
        if (racerCar(i, NULL, NULL, NULL, &c) && c == o)
            return i;
    }
    return -1;
}

void luaEvRoadcarHit(const struct COLLOBJ *car, float kmh)
{
    if (s_n)
        evCollision(carOf(car), -1, kmh);
}

void luaEvDogAttack(const struct COLLOBJ *car)
{
    int i;
    if (s_n && (i = carOf(car)) >= 0)
        evCar("onDogAttack", i, 0, 0.0, 0.0);
}

/* onCountdown(n): the race script's countdown, 3, 2, 1 and 0 at GO (glex.c) */
void luaEvCountdown(int n)
{
    LUAMOD *m;
    if (!s_n)
        return;
    EACH_MOD(m) {
        if (!getEvent(m, "onCountdown"))
            continue;
        lua_pushinteger(m->L, n);
        pcallBudget(m, 1, 0, "onCountdown");
    }
}

void luaEvPause(int on, int quick)
{
    LUAMOD *m;
    if (!s_n || on == s_paused)
        return;
    s_paused = on;
    EACH_MOD(m) {
        if (!getEvent(m, on ? "onPause" : "onResume"))
            continue;
        if (on)
            lua_pushstring(m->L, quick ? "quick" : "menu");
        pcallBudget(m, on ? 1 : 0, 0, on ? "onPause" : "onResume");
    }
}

void luaEvChat(const char *text, int split)
{
    LUAMOD *m;
    char name[0x40], line[0x40], u8name[0x100], u8line[0x100];
    size_t len;
    if (!s_n || !text)
        return;
    len = strlen(text);
    name[0] = 0;
    lstrcpynA(line, text, sizeof(line));
    if (split > 1 && (size_t)split <= len && text[split - 1] == '>') {     /* "name>text" (netadmin.c) */
        lstrcpynA(name, text, split < (int)sizeof(name) ? split : (int)sizeof(name));
        lstrcpynA(line, text + split, sizeof(line));
    }
    fromGame(name, u8name, sizeof(u8name));
    fromGame(line, u8line, sizeof(u8line));
    EACH_MOD(m) {
        if (!getEvent(m, "onChat"))
            continue;
        lua_pushstring(m->L, u8name);
        lua_pushstring(m->L, u8line);
        pcallBudget(m, 2, 0, "onChat");
    }
}

/* onProfile(event, name): "created" (menuplayer.c, the player screen made a profile) or "newchampionship"
 * (menuchamp.c, the profile started again); after the change, not when the player cancels or declines */
void luaEvProfile(const char *event, const char *name)
{
    LUAMOD *m;
    char u8name[0x100];
    if (!s_n)
        return;
    fromGame(name, u8name, sizeof(u8name));
    EACH_MOD(m) {
        if (!getEvent(m, "onProfile"))
            continue;
        lua_pushstring(m->L, event);
        lua_pushstring(m->L, u8name);
        pcallBudget(m, 2, 0, "onProfile");
    }
}

/* onOvertake(car, other, newPlace): once a frame while racing, from the places (racelogic.c 0x4ea290): a car that
 * moved up into the place another car held, which that car lost */
static void overtakes(void)
{
    int n = racersCarCount(), i, j, now[CARS_MAX];
    LUAMOD *m;
    if (n > CARS_MAX)
        n = CARS_MAX;
    for (i = 0; i < n; i++) {
        RACECAR *c = racersCar(i);
        now[i] = -1;
        if (c && !raceGetRacer(c, &now[i], NULL, NULL, NULL, NULL))
            now[i] = -1;
    }
    if (s_placeOk)
        for (i = 0; i < n; i++) {
            if (now[i] < 0 || s_place[i] < 0 || now[i] >= s_place[i])
                continue;
            for (j = 0; j < n; j++) {
                if (j == i || s_place[j] != now[i] || now[j] <= now[i])
                    continue;
                EACH_MOD(m) {
                    if (!getEvent(m, "onOvertake"))
                        continue;
                    lua_pushinteger(m->L, i + 1);
                    lua_pushinteger(m->L, j + 1);
                    lua_pushinteger(m->L, now[i] + 1);
                    pcallBudget(m, 3, 0, "onOvertake");
                }
            }
        }
    memcpy(s_place, now, sizeof(int) * (size_t)n);
    for (i = n; i < CARS_MAX; i++)
        s_place[i] = -1;
    s_placeOk = 1;
}

/* the top screen's name for onMenu */
static const char *screenName(void)
{
    static const struct {
        GMPPROC proc;
        const char *name;
    } k[] = {
        {luaPageProc, "modpage"}, {menuMainProc, "main"}, {menuOptionsProc, "options"}, {menuQuickProc, "quickrace"},
        {menuMultiProc, "multiplayer"}, {menuTwoPlayersProc, "twoplayers"}, {menuTwoSetupProc, "twosetup"},
        {menuPlayerProc, "players"}, {menuCreditsProc, "credits"}, {menuGhostProc, "ghost"},
        {menuGarageProc, "garage"}, {menuChampProc, "championship"}, {menuChampWinProc, "champwin"},
        {menuModsProc, "mods"}, {menuModOptsProc, "modsettings"}, {racePauseHandler, "pause"},
        /* (API 1.22, 2026-12-07: the network pages had no name, "other", so a mode script never saw its round end
         * in the lobby: the zombies example kept the last round's state into the next one) */
        {menuNetLobbyProc, "lobby"}, {menuNetCreateProc, "nethost"}, {menuNetJoinProc, "netjoin"}};
    GMPGROUP *top = gmpGetTopScreen();
    GMPPROC h;
    int i;
    if (!top)
        return "none";
    if (top == gmRaceScreen())
        return "race";
    if (resultsShowing())
        return "results";
    if (top->addr && top->addr->proc == menuNewPlayerProc)
        return "newplayer";
    h = gmrDialogHandler(top);
    for (i = 0; i < (int)(sizeof(k) / sizeof(k[0])); i++)
        if (h == k[i].proc)
            return k[i].name;
    return "other";
}

/* (2026-12-04, the frame times of the PS2 tracks: with -dev one frame a second took 8 .. 9 ms of game time on every
 * track - the hot reload hashed the folder mods' whole trees, the extension's 1600 files three times.) Windows: a
 * change notification on each folder mod's tree says whether anything changed since the last look; the tree is
 * hashed only then (and once after the watch starts). 1 = look at the stamp; no watch (another system, an error):
 * always, as before. */
#ifdef _WIN32
#define WATCH_MAX 64
static struct {
    HANDLE h;
    char path[MAX_PATH];
} s_watch[WATCH_MAX];
#endif

static int watchChanged(int k, const LUAMOD *m)
{
#ifdef _WIN32
    char path[MAX_PATH];
    if (k < 0 || k >= WATCH_MAX || !modsOwnInfo(m->index, NULL, 0, NULL, path, sizeof(path)) || !path[0])
        return 1;
    if (s_watch[k].h && lstrcmpiA(s_watch[k].path, path)) {     /* (the mods were listed again: another folder) */
        FindCloseChangeNotification(s_watch[k].h);
        s_watch[k].h = NULL;
    }
    if (!s_watch[k].h) {
        HANDLE h = FindFirstChangeNotificationA(path, TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                                                FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
        if (h == INVALID_HANDLE_VALUE || !h)
            return 1;
        s_watch[k].h = h;
        lstrcpynA(s_watch[k].path, path, sizeof(s_watch[k].path));
        return 1;
    }
    if (WaitForSingleObject(s_watch[k].h, 0) != WAIT_OBJECT_0)
        return 0;
    FindNextChangeNotification(s_watch[k].h);
    return 1;
#else
    (void)k, (void)m;
    return 1;
#endif
}

/* -dev: a folder mod whose *.lua changed on the disk loaded again */
static void hotReload(void)
{
    LARGE_INTEGER f, c;
    double now;
    int i;
    f.QuadPart = platCounterFreq();
    c.QuadPart = platCounter();
    now = (double)c.QuadPart / (double)f.QuadPart;
    if (now - s_watchTime < 1.0)
        return;
    s_watchTime = now;
    for (i = 0; i < s_n; i++) {
        LUAMOD *m = &s_mods[i];
        unsigned st;
        if (m->zip || m->depth || !watchChanged(i, m) || !(st = scriptStamp(m)) || st == m->stamp)
            continue;
        logMsg("Lua [%s]: the scripts changed on the disk: hot reload", m->name);
        s_nHud = 0;                             /* (this frame's items may point at its textures) */
#ifdef RC_NATIVE_RENDER
        if (m->L && !m->off && getEvent(m, "onReload")) {   /* (API 1.27, native renderer: the state kept) */
            lua_pop(m->L, 1);
            reloadInPlace(m);
            continue;
        }
#endif
        closeState(m);
        luaFxResetAll(1);                       /* (the overrides are global: every mod's go) */
        padScriptReset();
        loadMod(m);
    }
}

void luaModsFrame(float dt)
{
    LUAMOD *m;
    const char *menu;
    if (!s_started)
        loadAll();
    if (!s_n) {
        luaPagesFrame();                         /* a reload may have removed the last page owner */
        return;
    }
#ifdef RC_NATIVE_RENDER
    if (hotReloadOn())                          /* (native renderer: [Mods] HotReload, auto = -dev as before) */
        hotReload();
#else
    if (g_dev)
        hotReload();
#endif
    if (s_inRace != (gmRaceScreen() != NULL)) {  /* (API 1.1: leaving the race drops the overrides, saves stats) */
        s_inRace = gmRaceScreen() != NULL;
        raceEventsReset();
        if (!s_inRace) {
            modeRaceLeave();                    /* (API 1.4: no game mode outside the race) */
            s_nNetEv = 0;
            EACH_MOD(m)
                loopsStop(m);                   /* (API 1.4: the looped sounds end with the race) */
            levelSoundRelease();                /* (API 1.4: the level's ambience and the music back) */
            hudPartsRelease();                  /* (API 1.4: rc.hudParts) */
            retexRelease(NULL);                 /* (API 1.4: rc.replaceTexture) */
            s_modeEndDue = 0;
            luaFxResetAll(1);
            luaFxReleaseControls();             /* (API 1.2: pause, HUD, capture, time scale) */
            s_paused = 0;
            EACH_MOD(m)
                statsFlush(m);
        }
    }
    if (s_leaveDue) {                           /* (API 1.14: rc.leaveRace) */
        s_leaveDue = 0;
        if (gmRaceScreen() && (g_gameFlags & 0x20)) {
            logMsg("Lua: rc.leaveRace: the race is left (as the pause menu's Quit)");
            gmUnload(3);
            return;
        }
    }
    luaFxInputFrame();                          /* (API 1.2: rc.input's state of this frame) */
    raceReqFrame(dt);                           /* (API 1.9: rc.startRace) */
    if (s_holdStart)                            /* (API 1.13: rc.mode.holdStart's time out counts game frames) */
        s_holdTime += dt;
    if (s_againDue) {                           /* (API 1.4: "Race again" releases everything as leaving the race
                                                 * does, before the new start's countdown) */
        s_againDue = 0;
        raceEventsReset();
        pathStop();
        luaFxResetAll(1);
        luaFxReleaseControls();
        luaFxCamSet(NULL);
        EACH_MOD(m)
            loopsStop(m);
        levelSoundRelease();
        hudPartsRelease();
        retexRelease(NULL);
        s_paused = 0;
        s_modeEndDue = 0;
        s_nNetEv = 0;
        logMsg("Lua: race again: the scripts' camera, path, pause, HUD, input, look, sounds and ambience released");
    }
    if (s_inRace && modeTakeLoad()) {           /* (API 1.4: the mode's race came up / "Race again": its look from
                                                 * the first frame, before the start's countdown) */
        luaFxResetAll(1);
        s_holdStart = 0;                        /* (API 1.13: rc.mode.holdStart is the new race's to set) */
        logMsg("Game modes: onModeLoad of \"%s\"", modeActiveDef()->id);
        modeEvent("onModeLoad", 1, 0.0, 0);
    }
    if (s_inRace && !strcmp(raceState(), "racing"))
        overtakes();
    careerFrame();
    menu = screenName();
    if (strcmp(menu, s_menu)) {
        lstrcpynA(s_menu, menu, sizeof(s_menu));
        logLevel(5, "Lua: onMenu(\"%s\")\n", s_menu);
        EACH_MOD(m) {
            if (!getEvent(m, "onMenu"))
                continue;
            lua_pushstring(m->L, s_menu);
            pcallBudget(m, 1, 0, "onMenu");
        }
    }
    EACH_MOD(m) {
        if (!getEvent(m, "onFrame"))
            continue;
        lua_pushnumber(m->L, dt);
        pcallBudget(m, 1, 0, "onFrame");
    }
    if (modeActive()) {                         /* (API 1.4: the game mode's frame, to its own mod only) */
        int racing = s_inRace && !strcmp(raceState(), "racing");
        if (modeStarted())
            netEventsRun();                     /* (API 1.5: a network client, the host's rc.mode.send) */
        if (racing && modeStarted() && !modeFinished()) {
            modeFrame(dt);
            if (modeTimerFired()) {
                logMsg("Game modes: the timer of \"%s\" ran out at %.2f s", modeActiveDef()->id, modeClock());
                modeEvent("onModeTimer", 0, 0.0, 0);
            }
            modeEvent("onModeFrame", 0, dt, 1);
            modeAiFrame(dt);
        } else if (modeStarted() && !gmpIsGMPIdle())
            modeFrame(dt);                      /* (after the finish: the message and countdown run out) */
        if (s_modeEndDue) {
            s_modeEndDue = 0;
            modeEvent("onModeEnd", 0, 0.0, 0);
            statsFlush(modeOwner() ? modeOwner() : &s_mods[0]);
        }
        if (!gmpIsGMPIdle())
            modeCarFrame(dt);
        {   /* onRespawnBlocked(car, reason): the game's resets the mode blocked (queued in the physics' step) */
            int car;
            char why[16];
            LUAMOD *o = modeOwner();
            while (modeTakeBlocked(&car, why, sizeof(why)))
                if (o && getEvent(o, "onRespawnBlocked")) {
                    lua_pushinteger(o->L, car + 1);
                    lua_pushstring(o->L, why);
                    pcallBudget(o, 2, 0, "onRespawnBlocked");
                }
        }
    }
    EACH_MOD(m)
        loopsPlace(m);                          /* (API 1.4: the placed sounds follow their cars and the cameras) */
    pathFrame(dt);                              /* (API 1.4: rc.cameraPath) */
    modeContactsClear();
    luaPagesFrame();                            /* apply script changes before the next input dispatch */
}

/* the HUD items of the frame: 800 x 600 virtual units over the physical screen (the split screen's too; in VR
 * the HUD layer, as the frame rate display). gmwin suspends the fitted built-in UI canvas for this draw; the
 * scripts' coordinates therefore keep spanning the full display on widescreen modes. Text size remains at the
 * normal UI scale x HudScale x item size. */
void luaModsDraw(void)
{
    float sx = (float)g_screenW / 800.0f, sy = (float)g_screenH / 600.0f;
    int i;
    if (luaFxShotHidesHud()) {              /* (API 1.2 rc.screenshot{hideScriptHud}: this frame is the shot) */
        s_nHud = 0;
        s_hudFull = 0;
        return;
    }
    for (i = 0; i < s_nHud; i++) {
        HUDITEM *h = &s_hud[i];
        float r[4];
        if (h->kind == HUD_RECT || h->kind == HUD_IMAGE) {
            r[0] = h->x / 800.0f, r[1] = h->y / 600.0f;
            r[2] = (h->x + h->w) / 800.0f, r[3] = (h->y + h->h) / 600.0f;
            if (h->kind == HUD_RECT)
                r2dRect(r, h->color, 4);
            else
                r2dSprite(r, h->tex, h->color, 4, h->uv);
        } else {
            FONT *f = g_fontSmash20 && fontReady(g_fontSmash20) ? g_fontSmash20 : g_sysFont;
            float keep, base;
            if (!f || !fontReady(f))
                continue;
            keep = f->scale;
            base = keep > 0.0f ? keep : g_modern.uiScale;
            f->scale = base * h->size * (g_modern.hudScale > 0.0f ? g_modern.hudScale : 1.0f);
            r[1] = h->y * sy;
            r[3] = (float)g_screenH;
            if (h->align == 0)
                r[0] = h->x * sx, r[2] = (float)g_screenW * 4.0f;
            else if (h->align == 2)
                r[0] = -(float)g_screenW * 4.0f, r[2] = h->x * sx;
            else
                r[0] = h->x * sx - (float)g_screenW * 4.0f, r[2] = h->x * sx + (float)g_screenW * 4.0f;
            fontDrawTextF(f, h->text, r, FONT_PROP | (h->align == 1 ? FONT_HCENTER : h->align == 2 ? FONT_RIGHT : 0),
                          h->color);
            f->scale = keep;
        }
    }
    s_nHud = 0;
    s_hudFull = 0;
}

/* ---- the developer console ---- */

void luaDevCommand(const char *args)
{
    char name[MAX_PATH];
    const char *code = args, *sp;
    LUAMOD *m = NULL;
    lua_State *L;
    int i, top, n, r;
    while (*code == ' ' || *code == '\t')
        code++;
    if (!*code) {
        devConsolePrint("lua: %i mod(s) with scripts%s", s_n, g_modern.luaScripts ? "" : " (LuaScripts=0)");
        for (i = 0; i < s_n; i++)
            devConsolePrint("  %s%s: %s, %i script(s), %u KB, %i error(s)", s_mods[i].name, s_mods[i].zip ? ".zip" : "",
                            s_mods[i].L ? "running" : s_mods[i].off ? "switched off" : "no scripts",
                            s_mods[i].scripts, (unsigned)(s_mods[i].mem >> 10), s_mods[i].errors);
        devConsolePrint("lua [<mod>] <code>: runs the code in the mod's state (default: the last loaded)");
        return;
    }
    sp = code + strcspn(code, " \t");
    lstrcpynA(name, code, (int)(sp - code + 1) < (int)sizeof(name) ? (int)(sp - code + 1) : (int)sizeof(name));
    for (i = 0; i < s_n; i++)
        if (s_mods[i].L && !_stricmp(s_mods[i].name, name)) {
            m = &s_mods[i];
            code = sp;
            while (*code == ' ' || *code == '\t')
                code++;
        }
    for (i = s_n - 1; !m && i >= 0; i--)
        if (s_mods[i].L)
            m = &s_mods[i];
    if (!m) {
        devConsolePrint("lua: no mod with running scripts");
        return;
    }
    L = m->L;
    top = lua_gettop(L);
    {   /* an expression first ("return <code>"), then as statements */
        size_t l = strlen(code);
        char *ret = (char *)memAlloc(l + 8);
        r = 1;
        if (ret) {
            memcpy(ret, "return ", 7);
            memcpy(ret + 7, code, l + 1);
            r = luaL_loadbufferx(L, ret, l + 7, "=console", "t");
            memFree(ret);
        }
        if (r != LUA_OK) {
            if (ret)
                lua_pop(L, 1);
            if (luaL_loadbufferx(L, code, l, "=console", "t") != LUA_OK) {
                s_noCount = 1;
                callError(m, "console");
                s_noCount = 0;
                return;
            }
        }
    }
    s_noCount = 1;
    r = pcallBudget(m, 0, LUA_MULTRET, "console");
    s_noCount = 0;
    if (!r)
        return;
    n = lua_gettop(L) - top;
    if (n > 0) {
        char out[1000];
        joinArgs(L, out, sizeof(out));      /* (the results are the only values above top here when top is 0) */
        lua_settop(L, top);
        devConsolePrint("[%s] %s", m->name, out);
        logMsg("Lua [%s] console: %s", m->name, out);
    } else
        devConsolePrint("[%s] ok", m->name);
}

/* ---- the Mods screen's settings page (src\game\menumodopts.c) ---- */

static LUAMOD *findMod(const char *name, int zip)
{
    int i;
    for (i = 0; i < s_n; i++)
        if (s_mods[i].zip == zip && !_stricmp(s_mods[i].name, name) && s_mods[i].L)
            return &s_mods[i];
    return NULL;
}

int luaModOptions(const char *name, int zip, const LUAOPTION **out)
{
    LUAMOD *m = findMod(name, zip);
    *out = m ? m->opts : NULL;
    return m ? m->nOpts : 0;
}

void luaModOptionGet(const char *name, int zip, int i, char *value, int size)
{
    LUAMOD *m = findMod(name, zip);
    value[0] = 0;
    if (!m || i < 0 || i >= m->nOpts)
        return;
    if (!readSetting(m, m->opts[i].key, value, size))
        lstrcpynA(value, m->opts[i].def, size);
}

void luaModOptionSet(const char *name, int zip, int i, const char *value)
{
    LUAMOD *m = findMod(name, zip);
    char key[64];
    int type;
    if (!m || i < 0 || i >= m->nOpts)
        return;
    lstrcpynA(key, m->opts[i].key, sizeof(key));
    type = m->opts[i].type;
    writeSetting(m, key, value);
    logLevel(5, "Lua [%s]: option %s = %s\n", m->name, key, value);
    if (!getEvent(m, "onOptionChanged"))
        return;
    lua_pushstring(m->L, key);
    pushTyped(m->L, value, type == LUAOPT_BOOL ? LUA_TBOOLEAN : type == LUAOPT_SLIDER ? LUA_TNUMBER : LUA_TSTRING);
    pcallBudget(m, 2, 0, "onOptionChanged");
}
