/* The main menu screen (handler 0x4c9610, under the dialog procedure 0x4de310): the header ("Main menu", the
 * big title button, the small exit button), the `logoRC_Main` picture at the top right, the eight menu buttons,
 * the current player's card (0x4a7050), and in the middle the tracks' shots (`&SHS` 0x64c, every 4 s the next of
 * a track's four shots, then the next track) with the track's name and description under them; now and then
 * (one in five track changes) the shots give way to a turning 3D car (`&APV` 0x64d) with the car's name and
 * description. Places come from Settings\dlgMAIN.ini. When the screen comes up it picks the player of config
 * `Player` / `Name` (making one: screen 0x4d1d10, menuplayer.c) and starts the attract-mode
 * timer (0x26d after 180 s, not with -dev: the demo race on Beach_1; the Demo play button sends 0x26d after the
 * slide-out).
 * Modern ([Mods] ModsMenu=1, the default): the "Demo play" button (slot 6, 0x2723 / 0x649, never greyed out in
 * the original) reads "Mods" and opens the Mods screen (src\game\menumods.c); the attract-mode timer is kept, so
 * the demo race still comes after 180 s untouched. */
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "rhw.h"
#include "gmrdlg.h"
#include "gmrwidget.h"
#include "gamefont.h"
#include "gminput.h"
#include "gmload.h"
#include "music.h"
#include "players.h"
#include "modcars.h"
#include "gameinfo.h"
#include "gmrapv.h"
#include "carsetup.h"
#include "settings.h"
#include "modern.h"
#include "luamod.h"
#include "modreload.h"
#include "devmode.h"
#ifdef RC_NATIVE_RENDER
#include "menu3d.h"
#endif

static TEXTURE *s_logo;            /* 0x14a48f8 logoRC_Main */
static int s_logoState;             /* 0x14a4b40 -2 hidden, 1 fading in, 0 shown, -1 fading out */
static float s_logoTime;            /* 0x14a4a1c */
static const float s_logoRect[4] = {0.84f, 0.0f, 1.0f, 0.21333334f};   /* 0x56f010 */
static int s_firstTop = 1;          /* 0x56efd8 the player not picked yet */

MENUSHOTS g_menuShots;              /* 0x14a4b4c .. 0x14a4b60 (also the Multiplayer screen's, menumulti.c) */
#define s_shotTime g_menuShots.time
#define s_shot g_menuShots.shot
#define s_track g_menuShots.track
#define s_car g_menuShots.car
#define s_shotIndex g_menuShots.index
#define s_carShown g_menuShots.carShown

static char s_infoHeader[0x20];     /* 0x14a4a20 / 0x14a49fc */
static char s_info[0x100];          /* 0x14a48fc / 0x14a4a40 */

/* the menu's buttons: text, id (0x4c9677 ...) */
static const struct {
    unsigned text;
    int id;
} s_buttons[8] = {{0x2743, 0x643}, {0x271e, 0x644}, {0x2742, 0x645}, {0x2793, 0x64a},
                  {0x2725, 0x646}, {0x273c, 0x647}, {0x2723, 0x649}, {0x2724, 0x648}};

/* modern (Lua API 1.9 rc.registerMenu): with n mod entries (1 or 2) the menu has 8 + n buttons in the same span:
 * the game's eight keep their order and ids, the entries stand between Mods and Credits (ids 0x6f0 + i; user). A button's left edge
 * follows the menu's curve (the original rectangles' x by their y). Without entries the original layout. */
#define MENU_MOD_ID 0x6f0
static char s_modLabel[2][64];

static void modLayout(int k, int total, float *r)
{
    static const float y0[8] = {0.215f, 0.29f, 0.365f, 0.44f, 0.515f, 0.59f, 0.6983333f, 0.7733333f};
    static const float x0[8] = {0.725f, 0.7525f, 0.77f, 0.78375f, 0.79125f, 0.795f, 0.79f, 0.78f};
    float h = total > 9 ? 0.058f : 0.0633333f, top = 0.215f, bottom = 0.8366667f, y, x;
    int i;
    y = top + (bottom - h - top) * (float)k / (float)(total - 1);
    x = x0[7];
    for (i = 0; i < 7; i++)
        if (y <= y0[i + 1]) {
            x = x0[i] + (x0[i + 1] - x0[i]) * (y - y0[i]) / (y0[i + 1] - y0[i]);
            break;
        }
    r[0] = x, r[1] = y, r[2] = x + 0.3f, r[3] = y + h;
}

/* @ 0x4ca6f0  the track's name and description under the shots */
static int trackTexts(GMPGROUP *g, int track, int shot)
{
    GMPADDR *a;
    if (!g || track < 0 || track > 9 || shot < 0 || shot > 3)
        return 0;
    trackInfo(track, s_infoHeader, NULL, NULL, NULL, s_info);
    if (!(a = gmpGroupFind(g, GMR_STT, 0x64e)))
        return 0;
    gmrStaticSetText(a, (UINT_PTR)s_infoHeader);
    if (!(a = gmpGroupFind(g, GMR_STT, 0x64f)))
        return 0;
    gmrStaticSetText(a, (UINT_PTR)s_info);
    return 1;
}

/* @ 0x4ca780  the car's name and description */
static int carTexts(GMPGROUP *g, int car)
{
    GMPADDR *a;
    if (!g || car < 0 || car > 0x18)
        return 0;
    carInfo(car, s_infoHeader, NULL, NULL, NULL, s_info);
    if (!(a = gmpGroupFind(g, GMR_STT, 0x64e)))
        return 0;
    gmrStaticSetText(a, (UINT_PTR)s_infoHeader);
    if (!(a = gmpGroupFind(g, GMR_STT, 0x64f)))
        return 0;
    gmrStaticSetText(a, (UINT_PTR)s_info);
    return 1;
}

/* @ 0x4ca500  the shots, the car and the texts placed by Settings\dlgMAIN.ini; the strips beside the shots */
static int layout(GMPGROUP *g)
{
    static const struct { int id; unsigned cls; const char *key; } parts[4] = {
        {0x64c, GMR_SHS, "shotListTracks"}, {0x64d, GMR_APV, "animPrevCar"}, {0x64e, GMR_STT, "staticInfoHeader"},
        {0x64f, GMR_STT, "staticInfo"}};
    float r[4], left[4], right[4], space;
    GMPADDR *shots;
    int i, v;
    for (i = 0; i < 4; i++) {
        GMPADDR *a = gmpGroupFind(g, parts[i].cls, parts[i].id);
        if (!a || !gmrDialogLayout(a, "dlgMAIN", parts[i].key))
            return 0;
    }
    shots = gmpGroupFind(g, GMR_SHS, 0x64c);
    gmpGetRect(shots, r);
    if (!setGetInt("dlgMAIN", "shotListTracksBoundL", &v))
        return 0;
    left[0] = (float)v * 0.00125f;
    if (!setGetInt("dlgMAIN", "shotListTracksBoundR", &v))
        return 0;
    right[2] = (float)v * 0.00125f;
    if (!setGetInt("dlgMAIN", "shotListTracksBoundUp", &v))
        return 0;
    left[1] = right[1] = (float)v * 0.0016666667f;
    if (!setGetInt("dlgMAIN", "shotListTracksBoundSY", &v))
        return 0;
    left[3] = right[3] = (float)v * 0.0016666667f + left[1];
    if (!setGetInt("dlgMAIN", "shotListTracksBoundSpace", &v))
        return 0;
    space = (float)v * 0.00125f;
    left[2] = r[0] - space;
    right[0] = r[2] + space;
    gmrShotListSetStrips(shots, left, right, 0.1275f, space);
    return 1;
}

/* @ 0x4ca100  the shots of the ten tracks (four each), the car preview and the two texts */
static void createShots(GMPGROUP *g)
{
    static const float uv[4] = {0.109375f, 0.203125f, 0.890625f, 0.79296875f};    /* 0x56efe0 */
    float r[4] = {0.4375f, 0.645f, 0.68625f, 0.8983333f}, left[4], right[4];
    char name[0x20];
    GMPADDR *a;
    int t, k;
    a = gmpGroupCreateMember(g, GMR_SHS, 0x64c, 6);
    gmpSetRect(a, r);
    gmpSetColor(a, 0xffffffffu);
    gmrShotListSetUV(a, uv);
    gmrShotListSetExtTex(a, 1);
    gmrShotListSetNoClip(a, 0);
    gmrShotListClear(a);
    for (t = 0; t < 10; t++)
        if (trackShotName(t, 0, name) > 3)
            for (k = 0; k < 4; k++) {
                trackShotName(t, k, name);
                gmrShotListAdd(a, NULL, name, k);
            }
    gmrShotListSelect(a, s_shotIndex, 0);
    left[0] = 0.03125f, left[1] = 0.67f, left[2] = r[0] - 0.00625f, left[3] = 0.7966667f;
    right[0] = r[2] + 0.00625f, right[1] = 0.67f, right[2] = 0.75f, right[3] = 0.7966667f;
    s_carShown = 0;
    gmrShotListSetStrips(a, left, right, 0.1275f, 0.00625f);
    a = gmpGroupCreateMember(g, GMR_APV, 0x64d, 0x1006);
    gmpSetRect(a, r);
    gmrApvSet(a, g_menuCar[0], g_menuCam[0]);
    gmrApvHide(a, 1);
    gmpGetRect(a, r);
    gmpSendMsg(a, GMP_SET_RECT, r, NULL);
    a = gmpGroupCreateMember(g, GMR_STT, 0x64e, 6);
    gmpSetRect(a, r);
    gmrStaticSetStyle(a, g_fontSmash26, 0x200001, 0xffffff, 2);
    gmrStaticSetLine(a, 0x400000, 0xffffff);
    a = gmpGroupCreateMember(g, GMR_STT, 0x64f, 6);
    gmpSetRect(a, r);
    gmrStaticSetStyle(a, g_fontSmash20, 1, 0xffffff, 2);
    trackTexts(g, s_track, s_shot);
    layout(g);
    gmrPlayerCardLayout(g);
}

/* @ 0x4ca350 */
static void destroyShots(GMPGROUP *g)
{
    gmpDestroyAddressPtr(gmpGroupFind(g, GMR_SHS, 0x64c));
    gmpDestroyAddressPtr(gmpGroupFind(g, GMR_APV, 0x64d));
}

/* @ 0x4ca800  start at the current track's first shot, with a random car */
int menuMainStartShots(void)
{
    s_shotTime = 0.0f;
    s_shot = 0;
    s_track = gsGetTrack();
    if ((int)((float)rand() * 3.051851e-05f * 3.0f) < 0)
        s_car = 0;
    else if ((int)((float)rand() * 3.051851e-05f * 3.0f) > 2)
        s_car = 2;
    else
        s_car = (int)((float)rand() * 3.051851e-05f * 3.0f);
    s_shotIndex = s_track * 4;
    if (s_car >= 0 && s_car < 3)
        return 1;
    s_car = 0;
    return 0;
}

/* @ 0x4ca070  the player keeps the menu's choices (a car it has, the track; and is saved) */
static int keepChoices(void)
{
    PLAYER *p = plrGetCurrent();
    int car = gsGetCar(), track = gsGetTrack(), i;
    if (!p)
        return 0;
    if (!p->cars[car].owned && !(modLookSelected() > 2 && modLookBase(modLookSelected()) == car &&
                                 modGarageRec(p, modLookSelected()) && modGarageRec(p, modLookSelected())->owned))
        /* (modern, Lua API 1.15: kept when the chosen added look of that car was bought in the garage) */
        for (i = 0; i < 3; i++)
            if (p->cars[i].owned) {
                gsSetCar(car = i);
                break;
            }
    p->track = track;
    if (gsGetMode() == 1) {
        p->laps = gsGetLaps();
        p->value27e0 = gsGetValue();
    }
    p->car = car;
    plrSave(p);
    return 1;
}

/* the car instead of the shots (or back) */
static void showCar(GMPGROUP *g, GMPADDR *shots, int on)
{
    GMPADDR *apv = gmpGroupFind(g, GMR_APV, 0x64d);
    s_carShown = on;
    gmrShotListHideMain(shots, on);
    gmrApvHide(apv, !on);
    if (on) {
        carSetup(1, -1, g_menuCar[s_car], g_menuCar[s_car], s_car, 0, 0, 0, 0);
        gmrApvSet(apv, g_menuCar[s_car], g_menuCam[s_car]);
        carTexts(g, s_car);
    }
}

/* GMP_TIMER: the next shot every 4 s; after a track's four, the next track or (one in five) the next car */
static void nextShot(GMPGROUP *g)
{
    GMPADDR *a = gmpGroupFind(g, GMR_SHS, 0x64c);
    if (!a || !gmpIsVisible(a))
        return;
    gmpGetColor(a);
    if (!(s_shotTime > -1e-6f))
        return;
    s_shotTime += g_gmp.dt;
    if (!(s_shotTime > 4.0f))
        return;
    s_shotIndex = (s_shotIndex + 1) % gmrShotListCount(a);
    gmrShotListSelect(a, s_shotIndex, 1);
    s_shot++;
    s_shotTime = 0.0f;
    if (s_shot != 4)
        return;
    s_track = (s_track + 1) % 10;
    s_shot = 0;
    if (gmrShotListMainShown(a) && rand() % 5 < 1) {
        s_car = (s_car + 1) % 3;
        showCar(g, a, 1);
        return;
    }
    showCar(g, a, 0);
    if (!gmrShotListMainShown(a))
        gmpAnimColor(a, 3, 0, 0xff, 0.1f, 0, 1);
    trackTexts(g, s_track, s_shot);
}

/* modern (the Mods screen's live reload, src\modern\modreload.c): after a reload of the language table the menu's
 * header and buttons take their texts again (they copied them when made) */
static void retext(GMPGROUP *g)
{
    static unsigned epoch;
    int i;
    if (epoch == modsReloadEpoch())
        return;
    epoch = modsReloadEpoch();
    gmrHeaderSetText(gmpGroupFind(g, GMR_HDR, 0x640), 0x2716);
    gmrButtonSetText(gmpGroupFind(g, GMR_BTN, 0x641), 0x2717);
    gmrButtonSetText(gmpGroupFind(g, GMR_BTN, 0x642), 0x2714);
    for (i = 0; i < 8; i++)
        gmrButtonSetText(gmpGroupFind(g, GMR_BTN, s_buttons[i].id),
                         s_buttons[i].id == 0x649 && g_modern.modsMenu ? menuModsLabel() : s_buttons[i].text);
}

/* GMP_SCREEN_TOP: the player, the buttons that need one, the shots or the car as they were */
static int screenTop(GMPGROUP *g, GMPADDR *self)
{
    PLAYER *p;
    GMPADDR *a;
    float r[4];
    int net = 0;
    if (!g_devMode)
        gmpSetTimer(self, 0x26d, 180.0f, NULL, 0, self, 1);
    if (s_firstTop) {
        char name[0x10] = "";
        s_firstTop = 0;
        cfgGetStr("Player", "Name", name, sizeof(name));
        p = plrFind(name);
        if (!p) {                               /* 0x4c97d8: no such player: the player screen, no demo timer */
            logLevel(2, "Main menu: no player \"%s\": the player screen\n", name);
            gmpPushScreen(gmrDialogProc, (void *)menuPlayerProc, 6);
            gmpKillTimer(self, 0x26d);
            return 1;
        }
        plrSetCurrent(p);
    }
    keepChoices();
    retext(g);
    p = plrGetCurrent();
    if (p)
        gmrPlayerCardSet(g, p, 1);
    gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x644), p != NULL);
    gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x641), 1);
    a = gmpGroupFind(g, GMR_APV, 0x64d);
    gmpGetRect(a, r);
    gmpSendMsg(a, GMP_SET_RECT, r, NULL);
    gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x64a), !cfgGetInt(NULL, "NET_Init", &net) || net != 0);
    a = gmpGroupFind(g, GMR_SHS, 0x64c);
    if (a && gmpIsVisible(a)) {
        s_shotIndex = s_shot + s_track * 4;
        gmrShotListSelect(a, s_shotIndex, 0);
    }
    gmrShotListHideMain(a, s_carShown);
    a = gmpGroupFind(g, GMR_APV, 0x64d);
    gmrApvHide(a, s_carShown == 0);
    carSetup(1, -1, g_menuCar[s_car], g_menuCar[s_car], s_car, 0, 0, 0, 0);
    gmrApvSet(a, g_menuCar[s_car], g_menuCam[s_car]);
    if (s_carShown)
        carTexts(g, s_car);
    else
        trackTexts(g, s_track, s_shot);
    return 1;
}

/* @ 0x4ca390  the buttons: slide the menu out (0x268), then 0x26a opens the next screen; Exit asks first
 * (message box 0x4cb930: 0x2a66, Yes 0x2718, No 0x2719, then 0x266 with 0x64b quits) */
static void menuMainAction(GMPGROUP *g, int id)
{
    if (id >= MENU_MOD_ID && id < MENU_MOD_ID + 2) {    /* modern (Lua rc.registerMenu): a mod's entry */
        luaMenuSelect(id - MENU_MOD_ID);
        return;
    }
    switch (id) {
    case 0x641:                                 /* Race / Quick race */
    case 0x644:
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuQuickProc);
        break;
    case 0x646:                                 /* Change player 0x4d1d10 (menuplayer.c) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuPlayerProc);
        break;
    case 0x648:                                 /* Credits 0x4c3f50 (menucredits.c) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuCreditsProc);
        break;
    case 0x645:                                 /* Ghost race 0x4d3100 (menuquick.c; the ghost cars: racers.c) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuGhostProc);
        break;
    case 0x643:                                 /* Championship 0x4be260 (menuchamp.c) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuChampProc);
        break;
    case 0x64a:                                 /* Multiplayer 0x4cda30 (menumulti.c) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuMultiProc);
        break;
    case 0x649:                                 /* Demo play: 0x4deb70(g, 0.5, 0x268, 0, 0x26d, 0) */
        if (g_modern.modsMenu) {                /* modern ([Mods] ModsMenu): the Mods screen (menumods.c) */
            gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuModsProc);
            break;
        }
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26d, NULL);     /* the slide-out, then the demo race (0x26d) */
        break;
    case 0x647:                                /* Options */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuOptionsProc);
        break;
    case 0x642:                                 /* Exit: "Are you sure?" Yes / No */
        gmrMessageBox(g, 0x2a66, 0x2718, 0x2719, 0x64b);
        break;
    }
}

#ifdef RC_NATIVE_RENDER
/* native renderer (Lua API 1.27 preview, not in the original): a mod's 3D menu scene with its own pages (rc.menu3d{menu =
 * ...}, src\modern\menu3d.c) puts the current page's entries into the menu's button slots instead of the eight
 * buttons; the header's big Race button, the player's card and the logo stay. An entry opens another page (the
 * buttons slide out and the next page's slide in, as between screens), calls a function of the mod, or does an
 * action: the original buttons' own actions (menuMainAction with their ids, so their screens, conditions and
 * timers are the original's), or a screen those open and then a click on that screen's own button (Host, Join, Two
 * players of the Multiplayer screen; the Options screen's tabs), or the garage screen as the Quick race's Garage
 * button opens it. The small Exit button (and Esc) goes back a page; on the first page it is the original Exit.
 * Without such a mod, or with [Modern] Menu3d=0, the menu is the original's. */
static const struct {
    const char *name;
    int id;                             /* the main menu's button (menuMainAction), 0 none */
    GMPPROC proc;                       /* then a click on this screen's button */
    int click;
} s_m3Actions[] = {
    {"quickrace", 0x644, NULL, 0}, {"championship", 0x643, NULL, 0}, {"ghost", 0x645, NULL, 0},
    {"players", 0x646, NULL, 0}, {"multiplayer", 0x64a, NULL, 0}, {"options", 0x647, NULL, 0},
    {"mods", 0, NULL, 0}, {"credits", 0x648, NULL, 0}, {"exit", 0x642, NULL, 0},
    {"host", 0x64a, menuMultiProc, 0xedb}, {"join", 0x64a, menuMultiProc, 0xedc},
    {"twoplayers", 0x64a, menuMultiProc, 0xedd},
    {"options.video", 0x647, menuOptionsProc, 0x6a7}, {"options.cockpit", 0x647, menuOptionsProc, 0x6a8},
    {"options.sound", 0x647, menuOptionsProc, 0x6a9}, {"options.input", 0x647, menuOptionsProc, 0x6aa},
    {"options.controls", 0x647, menuOptionsProc, 0x6ab}, {"options.advanced", 0x647, menuOptionsProc, 0x6ac},
    {"options.chat", 0x647, menuOptionsProc, 0x6ad}, {"options.visual", 0x647, menuOptionsProc, 0x6ae},
    {"garage", 0, NULL, 0}, {"modsettings", 0, NULL, 0}};
static unsigned s_m3Epoch;
static int s_m3Built;                   /* the buttons in the slots are a page's */
static char s_m3Label[MENU3D_ITEMS][64];
static char s_m3Title[64];

static int m3Action(const char *name)
{
    int i;
    for (i = 0; i < (int)(sizeof(s_m3Actions) / sizeof(s_m3Actions[0])); i++)
        if (!_stricmp(s_m3Actions[i].name, name))
            return i;
    return -1;
}

/* the scene's own mod's Settings page (rc.options): 0 / 1 = a folder / zip mod with options, -1 none */
static int m3ModZip(void)
{
    const char *mod = menu3dMenuOwner();
    if (!mod[0])
        return -1;
    return menuModOptsAvailable(mod, 0) ? 0 : menuModOptsAvailable(mod, 1) ? 1 : -1;
}

/* an entry's action can be done now (the conditions of the original buttons: Quick race needs a player, Multiplayer
 * the network; the garage a player; the mod's Settings page when it has options; Visual options only with
 * [Restored] VisualOptions) */
static int m3Enabled(const char *name)
{
    int a = m3Action(name), net = 0;
    if (a < 0)
        return name[0] == 0 || !_stricmp(name, "back");    /* (a page, a function of the mod, back a page) */
    if (s_m3Actions[a].id == 0x644 || !_stricmp(name, "garage"))
        return plrGetCurrent() != NULL;
    if (s_m3Actions[a].id == 0x64a)
        return !cfgGetInt(NULL, "NET_Init", &net) || net != 0;
    if (!_stricmp(name, "modsettings"))
        return m3ModZip() >= 0;
    if (s_m3Actions[a].click == 0x6ae)
        return g_modern.visualOptions;
    return 1;
}

static void m3Drop(GMPGROUP *g, int id)
{
    GMPADDR *a = gmpGroupFind(g, GMR_BTN, id);
    if (a)
        gmpDestroyAddressPtr(a);
}

/* the slots' buttons made again: the page's entries, or the original eight (and the mods' entries) as
 * GMP_INIT_DIALOG makes them */
static void m3Build(GMPGROUP *g)
{
    int i, n;
    s_m3Epoch = menu3dMenuEpoch();
    for (i = 0; i < 8; i++)
        m3Drop(g, s_buttons[i].id);
    for (i = 0; i < 2; i++)
        m3Drop(g, MENU_MOD_ID + i);
    for (i = 0; i < MENU3D_ITEMS; i++)
        m3Drop(g, MENU3D_ITEM_ID + i);
    s_m3Built = menu3dMenuOn();
    if (s_m3Built) {
        n = menu3dMenuCount();
        for (i = 0; i < n; i++) {
            GMPADDR *a;
            menu3dMenuLabel(i, s_m3Label[i], sizeof(s_m3Label[i]));
            gmrDialogButton(g, i, (UINT_PTR)s_m3Label[i], MENU3D_ITEM_ID + i, 1, 0, 0);
            a = gmpGroupFind(g, GMR_BTN, MENU3D_ITEM_ID + i);
            gmpGroupSetSelectable(g, a, m3Enabled(menu3dMenuAction(i)));
        }
        if (menu3dMenuTitle(s_m3Title, sizeof(s_m3Title)))
            gmrHeaderSetText(gmpGroupFind(g, GMR_HDR, 0x640), (UINT_PTR)s_m3Title);
        else
            gmrHeaderSetText(gmpGroupFind(g, GMR_HDR, 0x640), 0x2716);
        /* the small Exit button goes a page back on the inner pages ("Main menu") */
        gmrButtonSetText(gmpGroupFind(g, GMR_BTN, 0x642), menu3dMenuDepth() ? 0x2716 : 0x2714);
    } else {
        gmrHeaderSetText(gmpGroupFind(g, GMR_HDR, 0x640), 0x2716);
        gmrButtonSetText(gmpGroupFind(g, GMR_BTN, 0x642), 0x2714);
        if (luaMenuCount() > 0) {
            int k = luaMenuCount() > 2 ? 2 : luaMenuCount();
            float r[4];
            for (i = 0; i < 8 + k; i++) {
                int b = i < 7 ? i : i < 7 + k ? -1 : 7;
                modLayout(i, 8 + k, r);
                if (b >= 0)
                    gmrDialogButtonAt(g, i, r, s_buttons[b].id == 0x649 && g_modern.modsMenu ? menuModsLabel() :
                                      s_buttons[b].text, s_buttons[b].id);
                else {
                    luaMenuLabel(i - 7, s_modLabel[i - 7], sizeof(s_modLabel[0]));
                    gmrDialogButtonAt(g, i, r, (UINT_PTR)s_modLabel[i - 7], MENU_MOD_ID + i - 7);
                }
            }
        } else
            for (i = 0; i < 8; i++)
                gmrDialogButton(g, i, s_buttons[i].id == 0x649 && g_modern.modsMenu ? menuModsLabel() :
                                s_buttons[i].text, s_buttons[i].id, 1, 0, 0);
        gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x644), plrGetCurrent() != NULL);
        {
            int net = 0;
            gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x64a), !cfgGetInt(NULL, "NET_Init", &net) || net != 0);
        }
    }
}

/* the track shots, their texts and the car preview hidden under a page menu (menu.shots = false, the default) */
static void m3Shots(GMPGROUP *g)
{
    static const struct { unsigned cls; int id; } w[4] = {{GMR_SHS, 0x64c}, {GMR_APV, 0x64d}, {GMR_STT, 0x64e},
                                                          {GMR_STT, 0x64f}};
    int i, show = !s_m3Built || menu3dMenuShots();
    for (i = 0; i < 4; i++) {
        GMPADDR *a = gmpGroupFind(g, w[i].cls, w[i].id);
        if (a)
            gmpShowAddress(a, show);
    }
}

/* GMP_NOTIFY of the main menu with a page menu: 1 = handled */
static int m3Notify(GMPGROUP *g, int id)
{
    char action[32];
    int a, r;
    if (!s_m3Built)
        return 0;
    if (id == 0x642) {
        if (menu3dMenuBack()) {                 /* (an inner page: back a page) */
            gmrDialogTimer(g, 0.5f, 0x268, NULL, MENU3D_PAGE_MSG, NULL);
            return 1;
        }
        menu3dMenuExitAsked(1);                 /* (the first page: the original Exit question) */
        return 0;
    }
    if (id < MENU3D_ITEM_ID || id >= MENU3D_ITEM_ID + MENU3D_ITEMS)
        return 0;
    r = menu3dMenuSelect(id - MENU3D_ITEM_ID, action, sizeof(action));
    if (r == 1) {
        gmrDialogTimer(g, 0.5f, 0x268, NULL, MENU3D_PAGE_MSG, NULL);
        return 1;
    }
    if (r != 2)
        return 1;
    if ((a = m3Action(action)) < 0) {
        logWarn("Main menu: the 3D menu's entry %s is no action of the game", action);
        return 1;
    }
    if (!m3Enabled(action))
        return 1;
    logLevel(5, "Main menu: the 3D menu's entry %s\n", action);
    if (!_stricmp(action, "garage")) {          /* (as the Quick race's Garage button 0x70e: 0x4d3420) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuGarageProc);
        return 1;
    }
    if (!_stricmp(action, "mods")) {            /* (the Mods screen, as menuMainAction's 0x649 opens it with
                                                 * [Mods] ModsMenu, menumods.c) */
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuModsProc);
        return 1;
    }
    if (!_stricmp(action, "modsettings")) {     /* (the scene's mod's Settings page, as the Mods screen's
                                                 * Settings button opens it: menumods.c ID_SETTINGS) */
        menuModOptsFor(menu3dMenuOwner(), m3ModZip());
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuModOptsProc);
        return 1;
    }
    if (s_m3Actions[a].id == 0x642)
        menu3dMenuExitAsked(1);
    if (s_m3Actions[a].proc)
        menu3dMenuClickLater(s_m3Actions[a].proc, s_m3Actions[a].click);
    menuMainAction(g, s_m3Actions[a].id);
    return 1;
}
#endif

/* rebuild only, a test aid (default off): RCCARSRE_MENU=<a main menu button's id in hex, e.g. 644 Quick race, 643
 * Championship, 645 Ghost race> presses that button once, 1.5 s after the main menu first shows, so a screen can
 * be checked by frame dumps without key or mouse input; RCCARSRE_PAGE (menuTestPage) picks the screen's page */
static void testMenu(GMPGROUP *g)
{
    static int done;
    static float wait = 1.5f;
    const char *v;
    if (gmpGetTopScreen() == g && menuModsTestReenter(g_gmp.dt)) {     /* RCCARSRE_MODSTEST (menumods.c) */
        logMsg("Main menu: RCCARSRE_MODSTEST: the Mods screen again");
        menuMainAction(g, 0x649);
        return;
    }
    if (!getenv("RCCARSRE_MENU") && getenv("RCCARSRE_SPLIT"))
        v = "64a";                      /* RCCARSRE_SPLIT (menumulti.c): Multiplayer first */
    else
        v = getenv("RCCARSRE_MENU");
    if (done || !v)
        return;
    if ((wait -= g_gmp.dt) > 0.0f)
        return;
    done = 1;
    logMsg("Main menu: RCCARSRE_MENU: button 0x%x", (int)strtol(v, NULL, 16));
    menuMainAction(g, (int)strtol(v, NULL, 16));
}

/* rebuild only, a test aid (default off): RCCARSRE_PAGE=<a page tab's id in hex, e.g. 70c Map and info, 70d Track
 * stats of the Quick race; 770 / 771 of the Championship> opens that page first when it is one of first .. last
 * (once per start) */
int menuTestPage(int first, int last)
{
    static int done;
    const char *v = getenv("RCCARSRE_PAGE");
    int page;
    if (done || !v)
        return first;
    page = (int)strtol(v, NULL, 16);
    if (page < first || page > last)
        return first;
    done = 1;
    logMsg("RCCARSRE_PAGE: page 0x%x", page);
    return page;
}

/* @ 0x4c9610 */
int menuMainProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMPGROUP *g = (GMPGROUP *)user;
    int i;
    unsigned color;
    switch (msg) {
    case GMP_INIT_DIALOG:
        if (gsGetTrack() > 9)                   /* (modern: a mod's added track is the Quick race's only) */
            gsSetTrack(0);
        gmrDialogHeader(g, 0x2716, 0x640, 0x2717, 0x641, 0x2714, 0x642);
        s_logo = texFind("logoRC_Main");
        if (luaMenuCount() > 0) {               /* modern (Lua rc.registerMenu): 8 + the mods' entries */
            int n = luaMenuCount() > 2 ? 2 : luaMenuCount();
            float r[4];
            for (i = 0; i < 8 + n; i++) {           /* (the entries stand between Mods and Credits: Credits last) */
                int b = i < 7 ? i : i < 7 + n ? -1 : 7;
                modLayout(i, 8 + n, r);
                if (b >= 0)
                    gmrDialogButtonAt(g, i, r, s_buttons[b].id == 0x649 && g_modern.modsMenu ? menuModsLabel() :
                                      s_buttons[b].text, s_buttons[b].id);
                else {
                    luaMenuLabel(i - 7, s_modLabel[i - 7], sizeof(s_modLabel[0]));
                    gmrDialogButtonAt(g, i, r, (UINT_PTR)s_modLabel[i - 7], MENU_MOD_ID + i - 7);
                }
            }
        } else
        for (i = 0; i < 8; i++)                 /* modern ([Mods] ModsMenu): Demo play's slot is "Mods" */
            gmrDialogButton(g, i, s_buttons[i].id == 0x649 && g_modern.modsMenu ? menuModsLabel() : s_buttons[i].text,
                            s_buttons[i].id, 1, 0, 0);
        g_gameFlags &= ~0xc0u;
        gmrPlayerCardCreate(g);
        createShots(g);
        menuMainStartShots();
#ifdef RC_NATIVE_RENDER
        s_m3Built = 0;
        s_m3Epoch = menu3dMenuEpoch();
        if (menu3dMenuOn())                     /* (native renderer: a mod's page menu in the slots) */
            m3Build(g);
        m3Shots(g);
#endif
        return 1;
    case GMP_TERM_DIALOG:
        gmrPlayerCardDestroy(g);
        destroyShots(g);
        return 1;
    case GMP_TIMER:
        if (s_logoState == -1) {
            s_logoTime -= g_gmp.dt;
            if (s_logoTime < 0.0f)
                s_logoState = -2;
        } else if (s_logoState == 1) {
            s_logoTime += g_gmp.dt;
            if (0.5f < s_logoTime)
                s_logoState = 0;
        }
        nextShot(g);
#ifdef RC_NATIVE_RENDER
        if (gmpGetTopScreen() == g && !gmpGroupIsBusy(g) && s_m3Epoch != menu3dMenuEpoch()) {
            m3Build(g);                         /* (native renderer: the page menu came, went or was reloaded) */
            m3Shots(g);
            gmrDialogTimer(g, 0.5f, 0x267, NULL, 0x269, NULL);     /* (the new buttons slide in) */
        }
#endif
        testMenu(g);
        if (g_dev && gmpGetTopScreen() == g)    /* (modern developer mode: -tracks, -test model, `track`) */
            devMenuTick(g);
        return 1;
    case GMP_SCREEN_TOP:
#ifdef RC_NATIVE_RENDER
        if (s_m3Built || s_m3Epoch != menu3dMenuEpoch()) {
            int r = screenTop(g, self);
            if (gmpGetTopScreen() == g)
                m3Build(g);                     /* (native renderer: the page's entries, title and conditions again) */
            m3Shots(g);
            return r;
        }
#endif
        return screenTop(g, self);
    case GMP_RENDER_ITEM:
        if (s_logoState == -2)
            return 1;
        if (s_logoState == 0)
            color = 0xffffffffu;
        else {
            unsigned c = (unsigned)(int)(s_logoTime * 510.0f) & 0xff;
            color = c << 24 | c << 16 | c << 8 | c;
        }
        {
            float r[4];
            memcpy(r, s_logoRect, sizeof(r));
            r[0] += r2dUiEdgeFractionX();
            r[2] += r2dUiEdgeFractionX();
            r2dSprite(r, s_logo, color, 4, NULL);
        }
        return 1;
    case 0x65:                                  /* the screen's name at the top left */
        gmrDrawTitle(0x2a30);
        return 1;
    case 0x89:                                  /* another screen over the menu */
        gmpKillTimer(self, 0x26d);
        gmpPushScreen(gmrDialogProc, param, 6);
        return 1;
    case 0x267:
        s_logoTime = 0.0f;
        s_logoState = 1;
        return 1;
    case 0x268:
        s_logoTime = 0.5f;
        s_logoState = -1;
        return 1;
    case 0x26a:                                 /* after sliding out: the next screen */
        if (param)
            gmpPushScreen(gmrDialogProc, param, 6);
        return 1;
    case 0x26d:                                 /* 180 s untouched, or Demo play after the slide-out (0x4c9b8e): the
                                                 * demo race - mode 6, track 0, the screens closed, the race's input,
                                                 * the music stopped, Beach_1 with its DemoEntry script (which sets
                                                 * NextDemoRace, EnterDemo = flag 0x200, and chains Country_3 /
                                                 * Country_4 by LoadMap); the five demo cars: racers.c demoRacer */
        logLevel(5, "Main menu: the demo race (mode 6, Beach_1 / DemoEntry)\n");
        gsSetMode(6);                           /* 0x4a4da0 */
        gsSetTrack(0);                          /* 0x4a4d60 */
        gmpCloseScreens(0);                     /* 0x43fc20 */
        gmsiSetMode(2);                         /* 0x4e5070(2) */
        musicStop();                            /* 0x486080 */
        gmLoadMap("Beach_1", "DemoEntry");      /* 0x48c500 */
        return 1;
    case 0x266:                                 /* the message box's answer: Yes to Exit quits (GUNL mode 4) */
        if (param && *(const int *)param == 0x64b) {
            gmpPopScreen(g, 1, 1, 1);
            gmUnload(4);
            return 0;
        }
        return 1;
    case GMP_NOTIFY:                            /* a button pressed: 0x4ca390 */
        gmpKillTimer(self, 0x26d);
#ifdef RC_NATIVE_RENDER
        if (m3Notify(g, from ? from->nmb : 0))  /* (native renderer: a page menu's entry) */
            return 1;
#endif
        menuMainAction(g, from ? from->nmb : 0);
        return 1;
#ifdef RC_NATIVE_RENDER
    case MENU3D_PAGE_MSG:                       /* (native renderer: the page slid out: the next one slides in) */
        m3Build(g);
        m3Shots(g);
        gmrDialogTimer(g, 0.5f, 0x267, NULL, 0x269, NULL);
        return 1;
#endif
    case 0x8c:                                  /* -dev: Esc closes the main menu */
        if (inpFired((const INPUTMAP *)param, INP_ESC) && g_devMode) {
            gmpPopScreen(g, 1, 1, 1);
            return 0;
        }
        return 1;
    }
    return 1;
}
