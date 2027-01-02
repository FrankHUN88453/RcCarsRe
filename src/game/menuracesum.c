/* The Race summary page of the Quick race screen (0x4d3530 - 0x4d4590; the ghost race's too): the track's shot
 * with its choice arrows, its name, description and "Closed" when the player may not race it; the number of laps
 * and the opponents' skill (quick race) or the ghost race's type with its explanation; the car's choice with its
 * name and upgrades and the turning car. Places from Settings\dlgRACESUM.ini (dlgRACESUM_GHOST.ini). The page
 * gets every message of its screen (the group is the 4th argument); the choices go to the game system when the
 * page closes. */
#include "gm.h"
#include "gmp.h"
#include "gamefont.h"
#include "gameinfo.h"
#include "gmrwidget.h"
#include "gmrdlg.h"
#include "gmrapv.h"
#include "modcars.h"
#include "modtracks.h"
#include "r3dobj.h"
#include "r3dscene.h"
#include "carsetup.h"
#include "players.h"
#include "race.h"
#include "luamod.h"
#include "luamode.h"
#include "modern.h"
#include "weather.h"

enum {
    RS_SHOT = 0x960, RS_TRACK, RS_TRACK_NAME, RS_TRACK_INFO, RS_LAPS, RS_SKILL, RS_CAR_VIEW, RS_CAR,
    RS_CAR_NAME, RS_CAR_INFO, RS_CLOSED, RS_GHOST_TYPE, RS_GHOST_EXPLAIN,
    RS_MODE,                        /* rebuild only (modern game modes): the Mode chooser */
    RS_SKIN,                        /* rebuild only (modern added skins): the Skin row */
    RS_WEATHER                      /* rebuild only (modern Weather, src\modern\weather.c): the Weather row */
};

typedef struct RSLAYOUT {           /* 0x10 bytes */
    int id;
    unsigned cls;
    const char *key;
    unsigned unused;
} RSLAYOUT;

static const RSLAYOUT s_layout[] = {    /* 0x56f910 */
    {RS_SHOT, GMR_SHS, "shotTrack", 0}, {RS_TRACK, GMR_ENM, "enumTrack", 0},
    {RS_TRACK_NAME, GMR_STT, "staticTrackName", 0}, {RS_TRACK_INFO, GMR_STT, "staticTrackInfo", 0},
    {RS_LAPS, GMR_ENM, "enumNLaps", 0}, {RS_SKILL, GMR_ENM, "enumSkill", 0},
    {RS_CAR_VIEW, GMR_APV, "animCar", 0}, {RS_CAR, GMR_ENM, "enumCar", 0},
    {RS_CAR_NAME, GMR_STT, "staticCarName", 0}, {RS_CAR_INFO, GMR_STT, "staticCarInfo", 0},
    {RS_CLOSED, GMR_STT, "staticClosedInfo", 0}, {0, 0, NULL, 0}};
static const RSLAYOUT s_layoutGhost[] = {   /* 0x56f9d0 */
    {RS_GHOST_TYPE, GMR_ENM, "enumGhostType", 0}, {RS_GHOST_EXPLAIN, GMR_STT, "staticGhostTypeExplain", 0},
    {0, 0, NULL, 0}};

static const float s_shotUV[4] = {0.109375f, 0.203125f, 0.890625f, 0.79296875f};    /* 0x56f900 */

static char s_carName[0x100];       /* 0x14a5f60 */
static char s_booster[0x100];       /* 0x14a5c60 */
static char s_engine[0x100];        /* 0x14a5d60 */
static char s_tires[0x100];         /* 0x14a5e60 */

static GMPADDR *member(GMPGROUP *g, unsigned cls, int id, unsigned flags, float x0, float y0, float x1, float y1)
{
    GMPADDR *a = gmpGroupCreateMember(g, cls, id, flags);
    const float r[4] = {x0, y0, x1, y1};
    gmpSetRect(a, r);
    return a;
}

/* rebuild only (modern game modes, src\modern\luamode.c; not in the original): the Quick race's Mode chooser under the
 * opponents' skill, in the skill row's style, when a mod registered a mode: Race (the original's race), then the
 * modes by their names in the current language (English, then any, as the fallback). Value 0 Race, i + 1 mode i. */
static char s_modeNames[MODE_MAX][64];

static int modeRowShown(void)
{
    int i, n = modeCount();
    for (i = 0; i < n && i < MODE_MAX; i++)
        if (!modeDef(i)->hidden)
            return 1;
    return 0;
}

/* the row's entries: Race, then the modes offered on the chosen track (API 1.24, registerMode's tracks; 2026-12-11,
 * the user: Hot Pot only on Siberia and Jungle Beat, as on the PS2); made again when the track changes */
static void modeRowFill(GMPADDR *a)
{
    static const char *const race[4] = {"Race", "Verseny", "\xc3\xee\xed\xea\xe0", "Wy\x9c" "cig"};
    int l = luaLangIndex(), i, n = modeCount(), track = gsGetTrack(), sel = modeSelected(), pos = 0;
    if (l < 0 || l > 3)
        l = 0;
    gmrEnumClear(a);
    gmrEnumAdd(a, (UINT_PTR)race[l], 0);
    for (i = 0; i < n && i < MODE_MAX; i++) {
        if (modeDef(i)->hidden || !modeOnTrack(modeDef(i), track))
            continue;
        modeNameForGame(modeDef(i), s_modeNames[i], sizeof(s_modeNames[i]));
        gmrEnumAdd(a, (UINT_PTR)s_modeNames[i], i + 1);
    }
    /* the row's place of the selected mode (a hidden one or one not offered here: Race) */
    if (sel >= 0 && sel < n && !modeDef(sel)->hidden && modeOnTrack(modeDef(sel), track))
        for (i = 0, pos = 1; i < sel; i++)
            if (!modeDef(i)->hidden && modeOnTrack(modeDef(i), track))
                pos++;
    if (sel >= 0 && pos == 0)
        modeSelect(-1);
    gmrEnumSelect(a, pos, 0);
    logLevel(5, "Quick race: the Mode row offers %i mode(s) on the track %i\n", gmrEnumCount(a) - 1, track);
}

static void modeRow(GMPGROUP *g, float y)
{
    /* (English, Hungarian, Russian, Polish in the game's code pages 1252 / 1250 / 1251 / 1250: "Mode" / "Mod" /
     * "Rezhim" / "Tryb", "Race" / "Verseny" / "Gonka" / "Wyscig", with their accents) */
    static const char *const label[4] = {"Mode", "M\xf3" "d", "\xd0\xe5\xe6\xe8\xec", "Tryb"};
    static const char *const race[4] = {"Race", "Verseny", "\xc3\xee\xed\xea\xe0", "Wy\x9c" "cig"};
    int l = luaLangIndex(), i, n = modeCount(), shown = 0;
    GMPADDR *a;
    for (i = 0; i < n && i < MODE_MAX; i++)     /* (a hidden mode is started by its mod only, rc.startRace) */
        if (!modeDef(i)->hidden)
            shown++;
    if (shown <= 0)
        return;
    a = member(g, GMR_ENM, RS_MODE, 0x2006, 0.14375f, y, 0.55625f, y + 0.041666668f);
    gmrEnumSetup(a, (UINT_PTR)label[l], NULL, 0.605f, 1);
    (void)race;
    modeRowFill(a);
}

/* rebuild only (modern Weather, src\modern\weather.c; not in the original): the Quick race's Weather row in the
 * skill row's style, [Weather] Weather=1 and a mod's weathers (since 2026-12-05 the exe has none of its own: the
 * extension mod's Rain, Storm, Fog, Night, Snow): Default (the track's own weather: the original's, no change) first
 * (the user's wish 2026-12-03: "the default is the track's own, set beforehand"), then the registered ones; the
 * choice holds for the races started from the page (weatherChoose) */
static void weatherRow(GMPGROUP *g, float y)
{
    /* (English, Hungarian, Russian, Polish in the game's code pages 1252 / 1250 / 1251 / 1250) */
    static const char *const label[4] = {"Weather", "Id\xf5j\xe1r\xe1s", "\xcf\xee\xe3\xee\xe4\xe0", "Pogoda"};
    int l = luaLangIndex(), i;
    GMPADDR *a;
    if (l < 0 || l > 3)
        l = 0;
    a = member(g, GMR_ENM, RS_WEATHER, 0x2006, 0.14375f, y, 0.55625f, y + 0.041666668f);
    gmrEnumSetup(a, (UINT_PTR)label[l], NULL, 0.605f, 1);
    for (i = 0; i < weatherCount(); i++)
        gmrEnumAdd(a, (UINT_PTR)weatherRowName(i), WEATHER_CLEAR + i);
    gmrEnumSelectValue(a, weatherChoice(), 0);
}

/* @ 0x4d43e0  the places of the Settings files */
static int layout(GMPGROUP *g)
{
    static const struct {
        const RSLAYOUT *table;
        const char *section;
    } files[2] = {{s_layout, "dlgRACESUM"}, {s_layoutGhost, "dlgRACESUM_GHOST"}};
    const RSLAYOUT *l;
    GMPADDR *a;
    int f;
    if (!g)
        return 0;
    for (f = 0; f < 2; f++)
        for (l = files[f].table; l->key; l++) {
            if (!(a = gmpGroupFind(g, l->cls, l->id)))
                continue;
            if (!gmrDialogLayout(a, files[f].section, l->key))
                return 0;
            if ((a->id == GMP_FOURCC('&', 'E', 'D', 'T') || a->id == GMR_ENM) &&
                !gmrDialogEnumLayout(a, files[f].section, l->key))
                return 0;
        }
    return 1;
}

/* rebuild only: the page offers the mods' tracks, cars, bodies and skins in the Quick race (mode 1) and, since
 * 2026-12-10 (Aeralise asked for mod content in ghost mode), in the Ghost race (mode 2; 3 while it starts) */
static int modsShown(int mode)
{
    return mode == 1 || mode == 2 || mode == 3;
}

/* @ 0x4d40f0  the chosen track: its shot (sliding unless first), its texts, closed or not */
static void trackChanged(GMPGROUP *g, int first)
{
    char name[0x40], text[0x100];
    int track = gmrEnumGetIndex(gmpGroupFind(g, GMR_ENM, RS_TRACK));
    GMPADDR *a;
    PLAYER *p;
    gmrShotListSelect(gmpGroupFind(g, GMR_SHS, RS_SHOT), track, first == 0);
    name[0] = text[0] = 0;
    trackInfo(track, name, NULL, text, NULL, NULL);
    gmrStaticSetText(gmpGroupFind(g, GMR_STT, RS_TRACK_NAME), (UINT_PTR)name);
    gmrStaticSetText(gmpGroupFind(g, GMR_STT, RS_TRACK_INFO), (UINT_PTR)text);
    gsSetTrack(track);
    if ((a = gmpGroupFind(g, GMR_ENM, RS_MODE)) != NULL)   /* (modern, API 1.24: the track's modes) */
        modeRowFill(a);
    if ((a = gmpGroupFind(g, GMR_STT, RS_CLOSED)) != NULL && (p = plrGetCurrent()) != NULL) {
        gmrStaticSetText(a, plrTrackOpen(p, track) ? (UINT_PTR)"" : 0xa097);
        gmpGroupBroadcast(g, 0x279, NULL, 0, NULL);
    }
}

/* rebuild only (modern added cars, bodies and skins, src\modern\modcars.c): the car chooser's value is a look:
 * 0 .. 2 the game's car, 100 + n the added car n, 200 + n the added body n (the game system's car is then the
 * car it drives as) */
static void carChosen(int v)
{
    modGarageFreeLook(-1);          /* (API 1.15: the player's own choice: a look sold in the garage must be owned) */
    modLookSelect(v);
    gsSetCar(modLookBase(modLookSelected()));
}

/* the Skin row under the preview: "-" (the profile's paint), then the look's skins; shown when the mods added
 * anything */
static char s_skinNames[MODSKIN_LOOK_MAX][64];     /* (24 until 2026-12-10, Aeralise's report) */

static void skinRow(GMPGROUP *g, int look)
{
    GMPADDR *a = gmpGroupFind(g, GMR_ENM, RS_SKIN);
    int i, n = modSkinCount(look);
    if (!a)
        return;
    gmrEnumClear(a);
    gmrEnumAdd(a, (UINT_PTR)"-", -1);
    for (i = 0; i < n && i < MODSKIN_LOOK_MAX; i++) {
        modSkinName(look, i, s_skinNames[i], sizeof(s_skinNames[i]));
        gmrEnumAdd(a, (UINT_PTR)s_skinNames[i], i);
    }
    gmrEnumSelectValue(a, modSkinSelected(), 0);
}

/* @ 0x4d4200  the chosen car: its preview, name and upgrades ("Unavailable" when the player has not got it), the
 * Garage button only for an own car */
static void carChanged(GMPGROUP *g)
{
    PLAYER *p = plrGetCurrent();
    int car = gsGetCar(), mode;
    GMPADDR *info;
    int look = modLookSelected();   /* (modern added cars, bodies and skins: a look on the car it drives as) */
    struct R3DINST *view = NULL;
    PLAYERCAR *rec;
    if (modLookBase(look) != car)
        modLookSelect(look = car);
    /* (modern, Lua API 1.15: a look sold in the garage has its own record in the profile, src\modern\modcars.c;
     * every other look the game's car's) */
    rec = p ? (modGarageSold(look) ? modGarageRec(p, look) : NULL) : NULL;
    if (p && !rec)
        rec = &p->cars[car];
    gmrEnumSelectValue(gmpGroupFind(g, GMR_ENM, RS_CAR), look, 0);
    carInfo(car, s_carName, NULL, NULL, NULL, NULL);
    if (look > 2) {
        char nm[64];
        modLookName(look, nm, sizeof(nm));
        if (look >= LOOK_BODY && modLookBase(look) == car && strlen(s_carName) + strlen(nm) + 4 < sizeof(s_carName) &&
            look - LOOK_BODY >= 0) {
            /* (a body: "<its car> - <the body>"; an added car's body shows that car's name by modLookName of it) */
            lstrcatA(s_carName, " - ");
            lstrcatA(s_carName, nm);
        } else
            lstrcpynA(s_carName, nm, sizeof(s_carName));
        view = modCarPreview(look);
        if (view) {                 /* (the base car's upgrades on it, or its own: only the chosen parts show) */
            const PLAYERCAR *pc = rec && rec->owned ? rec : NULL;
            carSetup(0, -1, view, view, car, pc ? (unsigned)pc->value[1] & 3 : 0, pc ? (unsigned)pc->value[0] & 3 : 0,
                     pc ? (unsigned)pc->value[2] & 3 : 0, 0);
        }
    }
    skinRow(g, look);
    gmrApvSet(gmpGroupFind(g, GMR_APV, RS_CAR_VIEW), view ? view : g_menuCar[car], g_menuCam[car]);
    info = gmpGroupFind(g, GMR_STT, RS_CAR_INFO);
    if (!p)
        return;
    mode = gsGetMode();
    if (!rec->owned && mode != 2 && mode != 3)
        gmrStaticSetText(info, (UINT_PTR)"%s", crsConvertPtr(0xa092));
    else {
        boosterInfo(car, rec->value[0], NULL, NULL, s_booster, NULL);
        engineInfo(car, rec->value[1], NULL, NULL, s_engine, NULL);
        tiresInfo(car, rec->value[2], NULL, NULL, s_tires, NULL);
        gmrStaticSetText(info, (UINT_PTR)"%s\n%s: %s\n%s: %s\n%s: %s", s_carName, crsConvertPtr(0xa08d), s_booster,
                         crsConvertPtr(0xa08e), s_engine, crsConvertPtr(0xa08f), s_tires);
    }
    if (p->cars[car].owned)
        carSetupPlayer(p, car);
    else
        carSetup(1, -1, g_menuCar[car], g_menuCar[car], car, 0, 0, 0, 0);
    if (modCarCount()) {            /* (modern: the chosen skin, after the game's own paint) */
        struct R3DINST *shown = view ? view : g_menuCar[car];
        modCarPaint(look, shown, rec->owned ? rec->value[3] : 0);
        if (shown)
            objSetDirty(shown->root, 0xffffffffu);
    }
    gsSetCar(car);
    gmpGroupBroadcast(g, 0x279, NULL, 0, NULL);
    gmpGroupSetSelectable(g, gmrDialogSlotButton(g, 3), rec->owned);
}

/* @ 0x4d3e70  the choices of the game system */
static int showChoices(GMPGROUP *g)
{
    int mode = gsGetMode(), laps;
    GMPADDR *a;
    {   /* rebuild only, a test aid (default off): RCCARSRE_MODTRACK=<id> chooses that added track on the Quick race
         * page (modern added tracks, src\modern\modtracks.c) */
        const char *force = getenv("RCCARSRE_MODTRACK");
        if (force && *force && modsShown(mode) && modTrackFind(force) >= 0)
            gsSetTrack(modTrackFind(force));
    }
    gmrEnumSelect(gmpGroupFind(g, GMR_ENM, RS_TRACK), gsGetTrack(), 0);
    if (mode == 1) {
        laps = gsGetLaps();
        gmrEnumSelectValue(gmpGroupFind(g, GMR_ENM, RS_LAPS), laps, 0);
        a = gmpGroupFind(g, GMR_ENM, RS_SKILL);
        gmrEnumSelect(a, 0, 0);
        gmrEnumSelect(a, gsGetValue(), 0);
    }
    {   /* rebuild only (modern added cars): a choice whose base is no longer the game system's car is dropped;
         * the test aid RCCARSRE_MODCAR=<id> (default off) chooses that added car on the page */
        const char *force = getenv("RCCARSRE_MODCAR"), *fs = getenv("RCCARSRE_MODSKIN");
        if (modLookBase(modLookSelected()) != gsGetCar() || !modsShown(mode))
            modLookSelect(gsGetCar());
        if (force && *force && modsShown(mode) && modLookFind(force) >= 0 && !getenv("RCCARSRE_CAR")) {
            /* (with RCCARSRE_CAR too the page keeps its car, so a locked base still starts; the race takes both) */
            modLookSelect(modLookFind(force));
            gsSetCar(modLookBase(modLookSelected()));
        }
        if (fs && *fs && modsShown(mode))
            modSkinSelect(atoi(fs) - 1);
    }
    gmrEnumSelectValue(gmpGroupFind(g, GMR_ENM, RS_CAR), gsGetCar(), 0);
    trackChanged(g, 1);
    carChanged(g);
    return 1;
}

/* @ 0x4d3720  the page's widgets */
static int create(GMPGROUP *g)
{
    char name[0x20];
    int mode = gsGetMode(), i, ghost;
    GMPADDR *a, *b;
    member(g, GMR_APV, RS_CAR_VIEW, 0x1006, 0.36375f, 0.425f, 0.86687505f, 0.9616667f);
    a = member(g, GMR_SHS, RS_SHOT, 6, 0.1375f, 0.13666667f, 0.3825f, 0.39166665f);
    {
        float r[4] = {0.1375f, 0.13666667f, 0.3825f, 0.39166665f};
        gmrShotListSetStrips(a, r, r, 0.0f, 0.0f);
    }
    gmrShotListSetUV(a, s_shotUV);
    gmrShotListSetExtTex(a, 1);
    for (i = 0; i < 10 + (modsShown(mode) ? modTrackCount() : 0); i++) {  /* (modern: + the mods' tracks) */
        trackShotName(i, 0, name);
        gmrShotListAdd(a, NULL, name, i);
    }
    gmrShotListSelect(a, 0, 0);
    a = member(g, GMR_ENM, RS_TRACK, 0x2006, 0.08875f, 0.31833333f, 0.43f, 0.35999998f);
    gmrEnumSetup(a, (UINT_PTR)"", NULL, 0.0f, 1);
    for (i = 0; i < 10 + (modsShown(mode) ? modTrackCount() : 0); i++)
        gmrEnumAdd(a, (UINT_PTR)"", i);
    gmrEnumSelect(a, 0, 0);
    gmrEnumSetSlide(a, 0);
    a = member(g, GMR_STT, RS_TRACK_NAME, 6, 0.40375f, 0.111666664f, 0.6275f, 0.17833334f);
    gmrStaticSetStyle(a, g_fontSmash26, 0x200001, 0xd0d0d0, 2);
    gmrStaticSetLine(a, 0x400000, -1);
    a = member(g, GMR_STT, RS_TRACK_INFO, 6, 0.40375f, 0.18666667f, 0.6775f, 0.30833334f);
    gmrStaticSetStyle(a, g_fontSmash20, 1, 0xd0d0d0, 2);
    if (mode == 1) {
        a = member(g, GMR_ENM, RS_LAPS, 0x2006, 0.14375f, 0.44166666f, 0.55625f, 0.48333332f);
        gmrEnumSetup(a, 0xa090, NULL, 0.605f, 1);
        {
            char lapsText[4];
            for (i = 1; i <= 99; i++) {
                _snprintf(lapsText, sizeof(lapsText), "%d", i);
                gmrEnumAdd(a, (UINT_PTR)lapsText, i);
            }
        }
        a = member(g, GMR_ENM, RS_SKILL, 0x2006, 0.14375f, 0.5f, 0.55625f, 0.54166667f);
        gmrEnumSetup(a, 0xa091, NULL, 0.605f, 1);
        gmrEnumAdd(a, 0xa093, 0);
        gmrEnumAdd(a, 0xa094, 1);
        gmrEnumAdd(a, 0xa095, 2);
        gmrEnumAdd(a, 0xa096, 3);
        /* (modern game modes, modern Weather: under the skill the Weather row, then the Mode row; with both the
         * rows are a little closer, the car's name below stays where it is; made top to bottom, as the group's
         * focus moves in the members' order: 2026-12-10, the user: the controller went from the skill to the Mode
         * row past the Weather row, which was made after the Mode row) */
        if (weatherRowShown())
            weatherRow(g, modeRowShown() ? 0.54666668f : 0.55833334f);
        modeRow(g, weatherRowShown() ? 0.59333336f : 0.55833334f);
    } else {                                        /* the ghost race's type */
        a = member(g, GMR_ENM, RS_GHOST_TYPE, 0x2006, 0.14375f, 0.44166666f, 0.55625f, 0.48333332f);
        gmrEnumSetup(a, 0xa09c, NULL, 0.585f, 1);
        gmrEnumAdd(a, 0xa098, 0xa09a);
        gmrEnumAdd(a, 0xa099, 0xa09b);
        b = member(g, GMR_STT, RS_GHOST_EXPLAIN, 6, 0.14375f, 0.44166666f, 0.55625f, 0.48333332f);
        gmrStaticSetStyle(b, g_fontSmash20, 0x20001, 0xffffff, 2);
        gmrStaticSetText(b, 0xa08c);
        if (!cfgGetInt("Player", "GhostMode", &ghost) || (ghost != 0 && ghost != 1))
            return 0;
        gmrEnumSelect(a, ghost, 0);
        gmrStaticSetText(b, (UINT_PTR)gmrEnumGetValue(a, ghost));
    }
    a = member(g, GMR_STT, RS_CAR_NAME, 6, 0.14375f, 0.645f, 0.38125f, 0.68666667f);
    gmrStaticSetStyle(a, g_fontSmash26, 0x200001, 0xd0d0d0, 2);
    gmrStaticSetLine(a, 0x400000, -1);
    gmrStaticSetText(a, 0xa08c);
    a = member(g, GMR_STT, RS_CAR_INFO, 6, 0.14375f, 0.70333335f, 0.38125f, 0.96666664f);
    gmrStaticSetStyle(a, g_fontSmash20, 0x20001, 0xd0d0d0, 2);
    a = member(g, GMR_ENM, RS_CAR, 0x2006, 0.3925f, 0.65833336f, 0.765f, 0.70000005f);
    gmrEnumSetup(a, (UINT_PTR)"", NULL, 0.0f, 1);
    if (modCarCount() && modsShown(gsGetMode())) {
        /* rebuild only (modern added cars, bodies and skins): the looks, each of the game's cars followed by
         * its added bodies, then the added cars with theirs; and the Skin row under the preview */
        static const char *const label[4] = {"Skin", "Fest\xe9s", "\xd0\xe0\xf1\xea\xf0\xe0\xf1\xea\xe0", "Malowanie"};
        int looks[80], n = modLookList(looks, 80), i;
        GMPADDR *sk;
        for (i = 0; i < n; i++)
            gmrEnumAdd(a, (UINT_PTR)"", looks[i]);
        sk = member(g, GMR_ENM, RS_SKIN, 0x2006, 0.3925f, 0.9f, 0.765f, 0.94166667f);
        gmrEnumSetup(sk, (UINT_PTR)label[luaLangIndex()], NULL, 0.45f, 1);
        gmrEnumAdd(sk, (UINT_PTR)"-", -1);
    } else {
        gmrEnumAdd(a, (UINT_PTR)"", 0);
        gmrEnumAdd(a, (UINT_PTR)"", 2);
        gmrEnumAdd(a, (UINT_PTR)"", 1);
    }
    gmrEnumSelect(a, 0, 0);
    gmrEnumSetSlide(a, 0);
    a = member(g, GMR_STT, RS_CLOSED, 6, 0.14875f, 0.80666667f, 0.37375f, 0.84833336f);
    gmrStaticSetStyle(a, g_fontSmash20, 0x110001, 0xffffff, 0);
    layout(g);
    return showChoices(g);
}

/* @ 0x4d3f60  the choices to the game system */
static int storeChoices(GMPGROUP *g)
{
    int mode = gsGetMode(), i;
    GMPADDR *a;
    gsSetTrack(gmrEnumGetIndex(gmpGroupFind(g, GMR_ENM, RS_TRACK)));
    if (mode == 1) {
        a = gmpGroupFind(g, GMR_ENM, RS_LAPS);
        gsSetLaps(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
        gsSetValue(gmrEnumGetIndex(gmpGroupFind(g, GMR_ENM, RS_SKILL)));
        if ((a = gmpGroupFind(g, GMR_ENM, RS_MODE)) != NULL)   /* (modern game modes) */
            modeSelect(gmrEnumGetValue(a, gmrEnumGetIndex(a)) - 1);
        if ((a = gmpGroupFind(g, GMR_ENM, RS_WEATHER)) != NULL)    /* (modern Weather) */
            weatherChoose(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
    } else {
        i = gmrEnumGetIndex(gmpGroupFind(g, GMR_ENM, RS_GHOST_TYPE));
        if (i != 0 && i != 1)
            return 0;
        cfgSetInt("Player", "GhostMode", i);
    }
    a = gmpGroupFind(g, GMR_ENM, RS_CAR);
    carChosen(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
    return 1;
}

/* @ 0x4d3d30 */
static void destroy(GMPGROUP *g)
{
    static const struct {
        unsigned cls;
        int id;
    } w[] = {{GMR_SHS, RS_SHOT}, {GMR_ENM, RS_TRACK}, {GMR_STT, RS_TRACK_NAME}, {GMR_STT, RS_TRACK_INFO},
             {GMR_ENM, RS_LAPS}, {GMR_ENM, RS_SKILL}, {GMR_ENM, RS_GHOST_TYPE}, {GMR_STT, RS_GHOST_EXPLAIN},
             {GMR_STT, RS_CAR_NAME}, {GMR_STT, RS_CAR_INFO}, {GMR_APV, RS_CAR_VIEW}, {GMR_ENM, RS_CAR},
             {GMR_STT, RS_CLOSED}, {GMR_ENM, RS_MODE}, {GMR_ENM, RS_SKIN}, {GMR_ENM, RS_WEATHER}};
    int i;
    GMPADDR *a;
    storeChoices(g);
    for (i = 0; i < (int)(sizeof(w) / sizeof(w[0])); i++)
        if ((a = gmpGroupFind(g, w[i].cls, w[i].id)) != NULL)
            gmpDestroyAddressPtr(a);
}

/* @ 0x4d4050  GMP_NOTIFY: the track, the car or the ghost race's type chosen */
static int notify(GMPGROUP *g, GMPADDR *from)
{
    int id = from ? from->nmb : 0;
    if (from && from->id == GMR_ENM)
        logLevel(6, "Race summary: 0x%x chose %i\n", id, gmrEnumGetIndex(from));
    if (id == RS_TRACK)
        trackChanged(g, 0);
    else if (id == RS_CAR) {
        carChosen(gmrEnumGetValue(from, gmrEnumGetIndex(from)));
        carChanged(g);
    } else if (id == RS_MODE)                       /* (modern game modes) */
        modeSelect(gmrEnumGetValue(from, gmrEnumGetIndex(from)) - 1);
    else if (id == RS_WEATHER)                      /* (modern Weather) */
        weatherChoose(gmrEnumGetValue(from, gmrEnumGetIndex(from)));
    else if (id == RS_SKIN) {                       /* (modern added skins) */
        modSkinSelect(gmrEnumGetValue(from, gmrEnumGetIndex(from)));
        carChanged(g);
    } else if (id == RS_GHOST_TYPE)
        gmrStaticSetText(gmpGroupFind(g, GMR_STT, RS_GHOST_EXPLAIN),
                         (UINT_PTR)gmrEnumGetValue(from, gmrEnumGetIndex(from)));
    return 1;
}

/* @ 0x4d3530 */
int menuRaceSumProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    GMPADDR *a;
    float r[4];
    (void)param;
    switch (msg) {
    case GMP_TIMER:                                 /* the texts of the focused choice light up */
        gmrDialogLinkColor(g, RS_CAR, RS_CAR_NAME);
        gmrDialogLinkColor(g, RS_CAR, RS_CAR_INFO);
        gmrDialogLinkColor(g, RS_TRACK, RS_TRACK_NAME);
        gmrDialogLinkColor(g, RS_TRACK, RS_TRACK_INFO);
        gmrDialogLinkColor(g, RS_TRACK, RS_CLOSED);
        gmrDialogLinkColor(g, RS_GHOST_TYPE, RS_GHOST_EXPLAIN);
        {   /* rebuild only, a test aid (default off): RCCARSRE_SKINSEQ=<skin>,<skin>,.. (1 = the first skin, 0 = "-")
             * chooses those skins on the Skin row one after another, one a second from 2 s after the page opened,
             * as the row's arrows do (the choice, GMP_NOTIFY) - the preview can be checked by frame dumps */
            static float t;
            static int step;
            const char *e = getenv("RCCARSRE_SKINSEQ");
            if (e && (a = gmpGroupFind(g, GMR_ENM, RS_SKIN)) != NULL && (t += g_gmp.dt) > 2.0f + (float)step) {
                int k = step, v = -1;
                while (k-- > 0 && e)
                    if ((e = strchr(e, ',')) != NULL)
                        e++;
                if (e && *e) {
                    v = atoi(e) - 1;
                    gmrEnumSelectValue(a, v, 0);
                    logMsg("RCCARSRE_SKINSEQ: step %i, skin %i (%s)", step, v + 1,
                           gmrEnumGetIndex(a) >= 0 ? "chosen" : "not on the row");
                    notify(g, a);
                }
                step++;
            }
        }
        return 1;
    case GMP_INIT_DIALOG:
        if (!create(g))
            return 0;
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_TERM_DIALOG:
        destroy(g);
        return 1;
    case GMP_SCREEN_TOP:                            /* back from another screen: the car's view again */
        if (!(a = gmpGroupFind(g, GMR_APV, RS_CAR_VIEW)))
            return 0;
        gmpGetRect(a, r);
        gmpSendMsg(a, GMP_SET_RECT, r, NULL);
        carChanged(g);
        return 1;
    case GMP_NOTIFY:
        return notify(g, from);
    }
    return 1;
}
