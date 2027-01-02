/* The race's cockpit widget (GMR_Cockpit, class '&CCK', address 0x2714; handler 0x4af170, draw 0x4afed0;
 * map: research\reimpl\race_logic_R6.md section 7): the place picture, the "Lap" picture with the lap counter, the
 * race time, the lap time's band and the message slot (3 / 2 / 1 / GO / Finish / best lap ...).
 * Every rectangle is in fractions of the screen (0x471380), as in the original: the pictures stretch with the
 * resolution in both axes; the positions come from the Cockpit / Cockpit_time sliders, pixel positions of an
 * 800 x 600 layout (x 0.00125, y 0.0016666667). The texts are drawn by the game fonts (cock_num, Smash20), whose
 * letters are pixel sized; modern: they follow RcCarsRe.ini UiScale like every other text (font.c), 1 = the
 * original.
 *
 * Interim (left out or simplified):
 *  - the cockpit's own camera (0x149e5e0, its pass 0x457010 / 0x457060 around the draw) is made at the first draw
 *    and freed with the address (the original: the class messages 0x69 / 0x6a, not sent by the rebuild); the
 *    screenshot message 0x65; (the 3D arrow 0x4b10b0, the racer list 0x4afd60 and the split screen's
 *    draw 0x4b0ab0 / 0x4b0e00 - the middle bar and each player's cockpit at the slots 1 / 2 - are rebuilt below)
 *  - the messages raised by the draw every frame are the reset zone (`msg_low_signal`, car data + 0xe814),
 *    "Great hit!" / "Hit!" (+ 0x56ec / + 0x56e8: the two halves of `msg_hits`, set by the crash measure and the
 *    class-pair responses, racers.c) and the wrong way (0x149e608, with A_CP 0x27c); the pause message 1 is
 *    raised by the race screen while the quick pause is on (src\game\racepause.c racePauseSign);
 *  - the textures are looked up at the first draw (the original: at message 0x69).
 * The gauges widget 0x2715 (0x4b1720: speed / boost dials) is at the end of this file; the results screen is
 * src\game\raceresults.c; the map widget is src\game\maprace.c. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "tex.h"
#include "rend.h"
#include "rhw.h"
#include "drv.h"
#include "gmrdlg.h"
#include "gmrwidget.h"
#include "font.h"
#include "gamefont.h"
#include "gameinfo.h"
#include "settings.h"
#include "players.h"
#include "racers.h"
#include "racelogic.h"
#include "modern.h"
#include "r3d_camera.h"
#include "r3dobj.h"
#include "r3dscene.h"
#include "gmview.h"
#include "vr.h"
#include "placeholder.h"
#include "luafx.h"
#include "luamode.h"

void mtxSetRotY(float *m, float deg);                               /* 0x40cc60 (src\math\vec.c) */
void mtxScale(float *m, float x, float y, float z, int mode);       /* 0x40c9a0 */

#define GMR_CCK GMP_FOURCC('&', 'C', 'C', 'K')

GMPADDR *g_cockpit;                 /* '&CCK' 0x2714 */

static TEXTURE *s_texPlace[6];      /* 0x149e538 place1 .. place6 */
static TEXTURE *s_texLap;           /* 0x149e558 "lap" */
static TEXTURE *s_texMsg[6];        /* 0x149e560 */
static int s_texDone;
static float s_sinceStart = -1.0f;  /* 0x149e554 seconds since the start (-1 before; counts once it is >= 0) */

/* the views' values: index 0 the single view, 1 / 2 the split screen's halves */
static int s_place[3];              /* 0x149e5ec */
static int s_lap[3] = {1, 1, 1};    /* 0x56d408 */
static float s_lapTime[3];          /* 0x149e5f8 */
static float s_totalTime;           /* 0x149e604 */
static float s_bannerTime[3];       /* 0x149e658 the lap time shown by the band */
static float s_bannerTimer[3];      /* 0x149e664 5 -> 0 */
static int s_wrongWay[2];           /* 0x149e608 the views' wrong-way flags (0x4e9070) */
static float s_fade;                /* 0x149e6cc (set to 1 by Show3 and the map's load; its reader is not known) */

/* the settings (0x85) */
static float s_placePos[3][2];      /* 0x149e610 */
static float s_lapPos[3][2];        /* 0x149e628 */
static float s_lapNumPos[3][2];     /* 0x149e640 */
static float s_timeTotalY[2];       /* 0x149e670 */
static float s_timeLapY[3];         /* 0x149e678 */
static float s_msgOffsetY[3];       /* 0x149e684 */
static float s_lapBlink = 1.0f;     /* 0x56d448 timeLapBlinkInSec */

/* the message slots */
static int s_msg[3] = {-1, -1, -1}; /* 0x56d730 */
static int s_msgPop[3];             /* 0x149e690 */
static float s_msgTimer[3];         /* 0x149e69c */
static float s_msgLinger[3];        /* 0x149e6a8 */
static float s_msgTotal[3];         /* 0x149e6b4 */
static int s_msgSound[3];           /* 0x149e6c0 */

static const char *const s_msgTexName[6] = {    /* 0x56d44c (0x40 bytes each) */
    "msg_low_signal", "msg_pause", "msg_wrong_way", "msg_hits", "msg_321_s_f", "msg_bestlap"};
/* the messages: 0 low signal, 1 pause, 2 wrong way, 3 "Hit!", 4 "Great hit!", 5 "3", 6 "2", 7 "1", 8 "Finish",
 * 9 "GO", 10 best lap */
static const float s_msgSize[11][2] = {         /* 0x56d5d0 */
    {0.64f, 0.21333334f}, {0.32f, 0.21333334f}, {0.64f, 0.21333334f}, {0.32f, 0.21333334f}, {0.32f, 0.21333334f},
    {0.16f, 0.21333334f}, {0.16f, 0.21333334f}, {0.0925f, 0.21333334f}, {0.3875f, 0.21333334f},
    {0.48f, 0.21333334f}, {0.64f, 0.21333334f}};
static const int s_msgTex[11] = {0, 1, 2, 3, 3, 4, 4, 4, 4, 4, 5};             /* 0x56d628 */
static const unsigned s_msgPrio[11] = {0, 9, 0, 3, 3, 0, 0, 0, 5, 0, 0};       /* 0x56d654 */
static const float s_msgUv[11][4] = {           /* 0x56d680 */
    {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 0.5f},
    {0.0f, 0.5f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.25f, 0.5f}, {0.0f, 0.5f, 0.25f, 1.0f}, {0.25f, 0.5f, 0.395f, 1.0f},
    {0.395f, 0.5f, 1.0f, 1.0f}, {0.25f, 0.0f, 1.0f, 0.5f}, {0.0f, 0.0f, 1.0f, 1.0f}};
/* the split screen's middle bar (0x4b0ab0 / 0x4b0e00) */
static TEXTURE *s_texSplitBar;      /* 0x149e5e4 split_uzel */
static TEXTURE *s_texSplitArrows;   /* 0x149e5e8 split_arrows */
static const float s_splitBoxX = 0.2f;                          /* 0x56d3a0 the box's centre */
static const float s_splitUvBox[4] = {0.03125f, 0.0f, 0.96875f, 1.0f};     /* 0x56d370 */
static const float s_splitUvLeft[4] = {0.03125f, 0.0f, 0.0625f, 1.0f};     /* 0x56d380 */
static const float s_splitUvRight[4] = {0.9375f, 0.0f, 0.96875f, 1.0f};    /* 0x56d390 */
static const float s_splitUv[6][4] = {          /* 0x56d3a8: the track, the two parts, a tick, player 0, player 1 */
    {0.0f, 0.0f, 1.0f, 0.125f}, {0.0f, 0.125f, 1.0f, 0.25f}, {0.0f, 0.25f, 1.0f, 0.375f},
    {0.375f, 0.375f, 0.625f, 0.5f}, {0.25f, 0.5f, 0.75f, 0.6875f}, {0.25f, 0.6875f, 0.75f, 0.875f}};
static const float s_picSize[2] = {0.16f, 0.21333334f};        /* 0x56d418 / 0x56d430 the place / lap pictures */
static const float s_uvFull[4] = {0.0f, 0.0f, 1.0f, 1.0f};     /* 0x56d420 / 0x56d438 */

/* @ 0x4afcc0  a message into the slots 0 and 1 (sel 0) or 2: taken when the slot holds another message and is
 * free, or the message is -1, or the held one's priority is not higher */
void cockpitMessage(int sel, int msg, float time, float linger, int pop)
{
    int i, lo = sel == 0 ? 0 : 2, hi = sel == 0 ? 1 : 2;
    for (i = lo; i <= hi; i++) {
        int cur = s_msg[i];
        if (cur != msg && (cur == -1 || msg == -1 || s_msgPrio[cur] <= s_msgPrio[msg])) {
            s_msg[i] = msg;
            s_msgPop[i] = pop;
            s_msgTimer[i] = time;
            s_msgSound[i] = 1;
            s_msgLinger[i] = linger;
            s_msgTotal[i] = time;
        }
    }
}

/* @ 0x4afc70  the lap time's band: 5 s */
void cockpitLapBanner(int sel, float lapTime)
{
    if (sel == 0) {
        s_bannerTimer[1] = 5.0f;
        s_bannerTime[1] = lapTime;
        s_bannerTime[0] = lapTime;
        s_bannerTimer[0] = 5.0f;
        return;
    }
    s_bannerTimer[2] = 5.0f;
    s_bannerTime[2] = lapTime;
}

/* @ 0x4afec0 */
void cockpitSetWrongWay(int view, int on)
{
    s_wrongWay[view] = on;
}

/* @ 0x4afc60 */
void cockpitFadeStart(void)
{
    s_fade = 1.0f;
}

/* @ 0x4afe50  a view's racer: the largest race time fed, the place, lap and lap time */
void cockpitFeedView(const RACERREC *r, int view)
{
    if (s_totalTime <= r->raceTime)
        s_totalTime = r->raceTime;
    if (view == 0) {
        s_place[1] = s_place[0] = r->place;
        s_lap[1] = s_lap[0] = r->lap;
        s_lapTime[1] = s_lapTime[0] = r->lapTime;
        return;
    }
    s_place[2] = r->place;
    s_lap[2] = r->lap;
    s_lapTime[2] = r->lapTime;
}

/* rebuild only (modern Lua rc.race().time, src\modern\luamod.c): the value 0x4afed0's top timer formats (a ghost
 * race's lap time, else the largest race time fed), view 0 / 1 */
float cockpitHudTime(int view)
{
    return (g_gameFlags & 0xc0) ? s_lapTime[view == 1 ? 2 : 0] : s_totalTime;
}

/* @ 0x4af170 message 0x85  the sliders: pixel positions of the 800 x 600 layout */
static void cockpitSettings(void)
{
    static const char *const suffix[3] = {"", "_0", "_1"};
    char key[0x20];
    int i;
    for (i = 0; i < 3; i++) {
        sprintf(key, "placePosX%s", suffix[i]);
        setGetFloat("Cockpit", key, &s_placePos[i][0]);
        sprintf(key, "placePosY%s", suffix[i]);
        setGetFloat("Cockpit", key, &s_placePos[i][1]);
        s_placePos[i][0] = s_placePos[i][0] * 0.00125f;                 /* [0x5547c0] */
        s_placePos[i][1] = s_placePos[i][1] * 0.0016666667f;            /* [0x554754] */
        sprintf(key, "lapPosX%s", suffix[i]);
        setGetFloat("Cockpit", key, &s_lapPos[i][0]);
        sprintf(key, "lapPosY%s", suffix[i]);
        setGetFloat("Cockpit", key, &s_lapPos[i][1]);
        s_lapPos[i][0] = s_lapPos[i][0] * 0.00125f;
        s_lapPos[i][1] = s_lapPos[i][1] * 0.0016666667f;
        sprintf(key, "lapNumPosX%s", suffix[i]);
        setGetFloat("Cockpit", key, &s_lapNumPos[i][0]);
        sprintf(key, "lapNumPosY%s", suffix[i]);
        setGetFloat("Cockpit", key, &s_lapNumPos[i][1]);
        s_lapNumPos[i][0] = s_lapNumPos[i][0] * 0.00125f;
        s_lapNumPos[i][1] = s_lapNumPos[i][1] * 0.0016666667f;
        sprintf(key, "timeLapPosY%s", suffix[i]);
        setGetFloat("Cockpit_time", key, &s_timeLapY[i]);
        s_timeLapY[i] = s_timeLapY[i] * 0.0016666667f;
    }
    setGetFloat("Cockpit_time", "timeLapBlinkInSec", &s_lapBlink);
    setGetFloat("Cockpit_time", "timeTotalPosY", &s_timeTotalY[0]);
    setGetFloat("Cockpit_time", "timeTotalPosY_0", &s_timeTotalY[1]);
    s_timeTotalY[0] = s_timeTotalY[0] * 0.0016666667f;
    s_timeTotalY[1] = s_timeTotalY[1] * 0.0016666667f;
    setGetFloat("Cockpit", "msgOffsetY", &s_msgOffsetY[0]);
    s_msgOffsetY[0] = s_msgOffsetY[0] * 0.0016666667f;
    setGetFloat("Cockpit_split", "msgOffsetY_0", &s_msgOffsetY[1]);
    setGetFloat("Cockpit_split", "msgOffsetY_1", &s_msgOffsetY[2]);
    s_msgOffsetY[1] = s_msgOffsetY[1] * 0.0016666667f;
    s_msgOffsetY[2] = s_msgOffsetY[2] * 0.0016666667f;
    logLevel(5, "COCKPIT: place %.4f %.4f, lap %.4f %.4f, lap number %.4f %.4f, time y %.4f, lap time y %.4f "
             "blink %.2f, message y %.4f\n", s_placePos[0][0], s_placePos[0][1], s_lapPos[0][0], s_lapPos[0][1],
             s_lapNumPos[0][0], s_lapNumPos[0][1], s_timeTotalY[0], s_timeLapY[0], s_lapBlink, s_msgOffsetY[0]);
}

/* @ 0x4af170 message 0x69 (the address's): the textures by name */
static void cockpitTextures(void)
{
    char name[0x20];
    int i, n = 0;
    for (i = 0; i < 6; i++) {
        if (!s_texPlace[i]) {
            sprintf(name, "place%d", i + 1);
            s_texPlace[i] = texFind(name);
        }
        if (!s_texMsg[i])
            s_texMsg[i] = texFind(s_msgTexName[i]);
        n += (s_texPlace[i] != NULL) + (s_texMsg[i] != NULL);
    }
    if (!s_texLap)
        s_texLap = texFind("lap");
    /* (0x4af5c5: the split screen's bar; the original's mode test lets them be looked up in every mode) */
    if (!s_texSplitBar && !(s_texSplitBar = texFind("split_uzel")))
        logErr("Can't find \"split_uzel\" texture");
    if (!s_texSplitArrows && !(s_texSplitArrows = texFind("split_arrows")))
        logErr("Can't find \"split_arrows\" texture");
    logLevel(5, "COCKPIT: %i of 12 place / message textures, lap %s, cock_num %s\n", n, s_texLap ? "ok" : "missing",
             g_fontCockpit && fontReady(g_fontCockpit) ? "ok" : "missing");
}

/* @ 0x4b12f0  a message's picture, centred in x; y by the slot (0: the screen's middle, 1 / 2: the halves') plus
 * the slot's offset; scaled about its centre */
static void cockpitMessageDraw(int msg, float scale, int slot)
{
    TEXTURE *tex = s_texMsg[s_msgTex[msg]];
    float r[4], y;
    if (!tex)
        return;
    r[0] = (1.0f - s_msgSize[msg][0]) * 0.5f;
    r[2] = r[0] + s_msgSize[msg][0];
    if (slot == 0)
        y = 1.0f - s_msgSize[msg][1];
    else {
        y = 0.5f - s_msgSize[msg][1];
        if (slot != 1)
            y = y + 1.0f;
    }
    r[1] = y * 0.5f + s_msgOffsetY[slot];
    r[3] = r[1] + s_msgSize[msg][1];
    if (rectScaleAboutCentre(r, scale)) {
        hudScaleBegin(0.5f, (r[1] + r[3]) * 0.5f);     /* modern, HudScale: about the picture's own centre */
        r2dSprite(r, tex, 0xffffffffu, 4, s_msgUv[msg]);
        hudScaleEnd();
    }
}

/* ---- the racer list (0x4afd60 the feed, the end of 0x4afed0 the draw; config Cockpit / ShowList) ---- */

typedef struct LISTENT {            /* 0x149e580, 0x10 bytes each */
    const RACECAR *car;             /* +0x00 the controller record (car data + 0x5d3c; its +0x3c is the car) */
    int place;                      /* +0x04 */
    float time;                     /* +0x08 the race time */
    float gap;                      /* +0x0c seconds to player 0 (positive: ahead of the player) */
} LISTENT;

static LISTENT s_list[6];           /* 0x149e580 */
static int s_listN;                 /* 0x149e550 */
static float s_listTimer;           /* 0x149e57c 0 .. 4 s */
static TEXTURE *s_texPanel[2];      /* 0x149e470 `messagebox`, 0x149e474 `messagebox_empty` */
static const float s_listRect[4] = {0.01375f, 0.13166667f, 0.22125f, 0.40833333f};     /* 0x56d740 */
static const float s_panelUv[2][9][4] = {       /* 0x56d090 (with the middle), 0x56d120 (the frame only) */
    {{0.0f, 0.0f, 0.125f, 0.25f}, {0.125f, 0.0f, 0.25f, 0.25f}, {0.125f, 0.0f, 0.0f, 0.25f},
     {0.125f, 0.25f, 0.0f, 0.5f}, {0.125f, 0.75f, 0.0f, 1.0f}, {0.125f, 0.75f, 0.25f, 1.0f},
     {0.0f, 0.75f, 0.125f, 1.0f}, {0.0f, 0.25f, 0.125f, 0.5f}, {0.4f, 0.4f, 0.41f, 0.41f}},
    {{0.0f, 0.0f, 0.25f, 0.25f}, {0.25f, 0.0f, 0.5f, 0.25f}, {0.25f, 0.0f, 0.0f, 0.25f},
     {0.25f, 0.25f, 0.0f, 0.5f}, {0.25f, 0.75f, 0.0f, 1.0f}, {0.25f, 0.75f, 0.5f, 1.0f},
     {0.0f, 0.75f, 0.25f, 1.0f}, {0.0f, 0.25f, 0.25f, 0.5f}, {0.0f, 0.0f, 0.0f, 0.0f}}};

#define PX(v) ((v) * g_modern.uiScale)  /* modern: the pixel sizes times UiScale (1 = the original), as the texts */

/* @ 0x4acc30  a panel: the corners (32 x 32 pixels) and edges of `messagebox` with its middle (kind 0), or of
 * `messagebox_empty` without one (kind 1: the frame drawn over the panel's content) */
int g_gmrPanelFit;                  /* rebuild only: the next frame's corners in the 800 x 600 layout's fractions */

void gmrPanelFrame(const float *rect, int kind, unsigned color, int mode)
{
    const float (*uv)[4] = s_panelUv[kind != 0];
    TEXTURE *tex;
    float cx = PX(32.0f) / (float)g_screenW, cy = PX(32.0f) / (float)g_screenH, r[4];
    if (g_gmrPanelFit && g_modern.gaugeFix) {
        /* Modern (RcCarsRe.ini [Fixes] GaugeFix): the map's window is cut in fractions of its widget to fit
         * corners of 32 pixels on the 800 x 600 screen; on another screen the frame's fixed pixels leave a gap
         * around the map. Here the corners keep their share of the screen, so the frame fits the window. */
        cx = 32.0f / 800.0f;
        cy = 32.0f / 600.0f;
    }
    g_gmrPanelFit = 0;
    if (!s_texPanel[kind != 0])
        s_texPanel[kind != 0] = texFind(kind == 0 ? "messagebox" : "messagebox_empty");
    tex = s_texPanel[kind != 0];
    if (!tex)
        return;
    r[0] = rect[0], r[1] = rect[1], r[2] = cx + rect[0], r[3] = cy + rect[1];
    r2dSprite(r, tex, color, mode, uv[0]);
    r[0] = r[2], r[2] = rect[2] - cx;
    r2dSprite(r, tex, color, mode, uv[1]);
    r[0] = r[2], r[2] = rect[2];
    r2dSprite(r, tex, color, mode, uv[2]);
    r[1] = cy + rect[1], r[3] = rect[3] - cy;
    r2dSprite(r, tex, color, mode, uv[3]);
    r[1] = r[3], r[3] = rect[3];
    r2dSprite(r, tex, color, mode, uv[4]);
    r[0] = cx + rect[0], r[2] = rect[2] - cx;
    r2dSprite(r, tex, color, mode, uv[5]);
    r[2] = r[0], r[0] = rect[0];
    r2dSprite(r, tex, color, mode, uv[6]);
    r[1] = cy + rect[1], r[3] = rect[3] - cy;
    r2dSprite(r, tex, color, mode, uv[7]);
    if (kind == 0) {
        r[0] = cx + rect[0], r[1] = cy + rect[1], r[2] = rect[2] - cx, r[3] = rect[3] - cy;
        r2dSprite(r, tex, color, mode, uv[8]);
    }
}

/* @ 0x4afd60  the racer table (in placing order) into the list: car, place, race time, gap; then the gaps of
 * finished cars: both the car and player 0 finished: the difference of their race times; one of them finished:
 * the gap plus that difference */
void cockpitFeedList(int n, const RACERREC *tab)
{
    int i, p = -1;
    s_listN = n;
    for (i = 0; i < n && i < 6; i++) {
        s_list[i].car = tab[i].car;
        s_list[i].place = tab[i].place;
        s_list[i].time = tab[i].raceTime;
        s_list[i].gap = tab[i].gap;
        if (tab[i].car == racersPlayerCar(0))
            p = i;
    }
    if (p < 0)
        return;
    for (i = 0; i < n && i < 6; i++) {
        if (i == p)
            continue;
        if (tab[i].state == 2) {
            if (tab[p].state == 2)
                s_list[i].gap = tab[p].raceTime - tab[i].raceTime;
            else
                s_list[i].gap = (tab[p].raceTime - tab[i].raceTime) + s_list[i].gap;
        } else if (tab[p].state == 2) {
            s_list[i].gap = (tab[p].raceTime - tab[i].raceTime) + s_list[i].gap;
        }
    }
}

/* @ 0x4afed0 (0x4b0580 - its end)  the list: a panel at the upper left; a row for each racer in placing order: an
 * arrow mark (lit for the player), the name, and the gap to the player ("+" behind, "-" ahead, m:ss.cc; "---" for
 * the player) in Smash20, with a rule under the row; white for the player, grey for the others except a racing
 * car within 7 m of the player during the first 2 s of every 4 (once the race has run 10 s). The 4 s timer is
 * advanced once per row, as in the original. Modern: the pixel sizes (insets, row step) times UiScale. */
static void cockpitListDraw(void)
{
    const RACECAR *player = racersPlayerCar(0);
    float px[4], colW, x0, y0, x1, y1, pp[3] = {0.0f, 0.0f, 0.0f}, R[4], fr[4];
    char text[0x100];
    int i, narrow = (float)g_screenW <= 640.0f;
    gmrPanelFrame(s_listRect, 0, 0xffffffffu, 4);
    r2dToScreen(s_listRect, px);
    colW = PX(narrow ? 50.0f : 70.0f);
    x0 = px[0] + PX(23.0f);
    x1 = px[2] - colW;
    y0 = PX(narrow ? 4.0f : 10.0f) + px[1];
    y1 = px[3] - PX(10.0f);
    for (i = 0; i < s_listN && i < 6; i++) {
        const RACECAR *car = s_list[i].car;
        unsigned color = 0xffffffffu, flags, modeColor = 0;
        int own;
        s_listTimer = modernGameDt() + s_listTimer;     /* (modern PauseFreeze: stands under the pause) */
        if (s_listTimer > 4.0f)
            s_listTimer = s_listTimer - 4.0f;
        if (!car)                   /* (rebuild: an entry without a car is skipped) */
            continue;
        if (player)
            memcpy(pp, player->matrix + 12, sizeof(pp));
        own = car == player;
        if (!own) {
            const float *q = car->matrix + 12;
            float d = sqrtf((q[0] - pp[0]) * (q[0] - pp[0]) + (q[1] - pp[1]) * (q[1] - pp[1]) +
                            (q[2] - pp[2]) * (q[2] - pp[2]));
            if (s_sinceStart <= 10.0f || car->state != 1 || d >= 7.0f || s_listTimer > 2.0f)
                color = 0xff7f7f7fu;
        }
        gmrArrowMark(color, (x0 - PX(10.0f)) / (float)g_screenW, (y0 + PX(15.0f)) / (float)g_screenH, own, 1, 0);
        R[0] = x1, R[1] = y0, R[2] = colW + x1, R[3] = y1;
        if (modeListText(car->index, &modeColor)) {   /* (modern game modes: rc.mode.listText instead of the gap) */
            lstrcpynA(text, modeListText(car->index, &modeColor), sizeof(text));
            flags = 0x10001;
            fontDrawTextF(g_fontSmash20, text, R, flags, own || color == 0xffffffffu ? modeColor :
                          (modeColor & 0xffffffu) | 0xb0000000u);
            goto listName;
        }
        if (own) {
            if (narrow)
                R[0] = x1 + PX(10.0f);
            strcpy(text, "---");    /* 0x56d9d8 */
            flags = 0x10001;
        } else {
            float gap = s_list[i].gap;
            if (gap < -599.999f)
                gap = -599.999f;
            else if (gap > 599.999f)
                gap = 599.999f;
            flags = 1;
            if (narrow) {
                if (gap <= 0.0f) {
                    R[0] = x1 + PX(10.0f);
                    timeFormat(fabsf(gap), text, 4);
                } else {
                    R[0] = x1 + PX(5.0f);
                    text[0] = '-';
                    timeFormat(fabsf(gap), text + 1, 4);
                }
            } else {
                text[0] = gap > 0.0f ? '-' : '+';
                timeFormat(fabsf(gap), text + 1, 3);
            }
            if (s_list[i].gap < -1e+06f) {
                strcpy(text, "---");
                flags = 0x10001;
            }
        }
        fontDrawTextF(g_fontSmash20, text, R, flags, color);
listName:
        R[2] = R[0] - PX(2.0f);
        R[0] = x0;
        fontDrawTextF(g_fontSmash20, car->name, R, 1, color);
        if (narrow) {
            y0 = y0 + PX(19.0f);
        } else {
            y0 = y0 + PX(23.0f);
            R[2] = R[2] - PX(10.0f);
            R[1] = R[1] + PX(23.0f);
            r2dFromScreen(R, fr);
            gmrRule(fr, color, 1, 0x100000);
        }
        if (y1 <= y0 + PX(19.0f))
            break;
    }
    gmrPanelFrame(s_listRect, 1, 0xffffffffu, 4);
}

/* @ 0x4afed0  player's cockpit (player -1: the single view, the slots and positions of index 0; 0 / 1: the split
 * screen's halves, index 1 / 2): place, "Lap" and the lap counter, the race time (the single view's at the top,
 * player 0's in the split screen's middle bar; none for player 1), the lap time's band, the message, the racer list
 * (single view only). (Modern HudScale anchors: the single view's corners; in the split screen the halves'.) */
static void cockpitDraw(int player)
{
    int iv = player + 1, p = player < 0 ? 0 : player;
    const RACECAR *car = racersPlayerCar(p);
    float r[4], px[4], top = iv == 2 ? 0.5f : 0.0f;
    char text[0x100], t[0x20];
    int laps;
    if (!car)
        return;
    if (s_place[iv] >= 0 && s_place[iv] < 6 && s_texPlace[s_place[iv]] && !modeNoCheckpoints() &&
        !hudPartHidden(HUDP_PLACE)) {   /* (modern Lua rc.hudParts{place = false}) */
        /* (modern game modes: no place picture without checkpoints) */
        r[0] = s_placePos[iv][0];
        r[1] = s_placePos[iv][1];
        r[2] = s_picSize[0] + r[0];
        r[3] = s_picSize[1] + r[1];
        hudScaleBegin(0.0f, top);           /* modern, HudScale: the place sign hangs on the top left corner */
        r2dSprite(r, s_texPlace[s_place[iv]], 0xffffffffu, 4, s_uvFull);
        hudScaleEnd();
    }
    if (modeNoLaps() || hudPartHidden(HUDP_LAP))    /* (modern game modes: laps = false, no lap sign and counter;
                                                     * rc.hudParts{lap = false}) */
        goto noLaps;
    hudScaleBegin(1.0f, top);               /* (the lap sign and its counter: the top right corner) */
    r[0] = s_lapPos[iv][0];
    r[1] = s_lapPos[iv][1];
    r[2] = s_picSize[0] + r[0];
    r[3] = s_picSize[1] + r[1];
    if (s_texLap)
        r2dSprite(r, s_texLap, 0xffffffffu, 4, s_uvFull);
    r[0] = s_lapNumPos[iv][0];
    r[1] = s_lapNumPos[iv][1];
    r[2] = 1.0f;
    r[3] = 1.0f;
    if (!(g_gameFlags & 0xc0) && gsGetMode() != 10) {
        int lap = s_lap[iv];
        laps = gsGetLaps();
        if (laps <= lap)
            lap = laps;
        sprintf(text, "%i/%i", lap, laps);
    } else {
        sprintf(text, "%i", s_lap[iv]);
    }
    r2dToScreen(r, px);
    fontDrawTextF(g_fontCockpit, text, px, 1, 0xffffffffu);
    hudScaleEnd();
noLaps:
    if (iv < 2 && !hudPartHidden(HUDP_TIMER)) {    /* (modern Lua rc.hudParts{timer = false}) */
        unsigned align, timeColor = 0xffffffffu;
        float left;
        timeFormat((g_gameFlags & 0xc0) ? s_lapTime[iv] : s_totalTime, text, 3);
        if (modeHudTime(&left)) {           /* (modern game modes: rc.mode.timer's remaining time, red in its last
                                             * 10 s) */
            timeFormat(left, text, 3);
            if (left < 10.0f)
                timeColor = 0xffff4040u;
        }
        if (iv == 0) {
            align = 0x10001;
            r[0] = 0.0f;
            r[1] = s_timeTotalY[0];
            r[2] = 1.0f;
            r[3] = 1.0f;
        } else {                            /* the split screen: in the middle bar, left of its box */
            align = 0x110001;
            r[0] = (float)(PX(4.0f) / (double)(float)g_screenW);     /* (pixels: modern UiScale) */
            r[2] = (float)((double)s_splitBoxX - PX(16.0f) / (double)(float)g_screenW);
            r[1] = (float)((0.5f - PX(32.0f) / (double)(float)g_screenH) + s_timeTotalY[1]);
            r[3] = (float)(PX(32.0f) / (double)(float)g_screenH + s_timeTotalY[1] + 0.5f);
        }
        r2dToScreen(r, px);
        hudScaleBegin(iv == 0 ? 0.5f : 0.0f, iv == 0 ? 0.0f : 0.5f);    /* (the top edge's middle / the bar) */
        fontDrawTextF(g_fontCockpit, text, px, align, timeColor);
        hudScaleEnd();
    }
    r[0] = 0.0f;
    r[1] = 0.0f;
    r[2] = 1.0f;
    r[3] = 1.0f;
    r2dToScreen(r, px);                     /* (only the band's y is taken below) */
    /* the lap time's band (0x4b01b8 - 0x4b02fe): the colour blinks white / dark grey timeLapBlinkInSec times a
     * second, the alpha fades in and out over 0.1 s */
    if (s_bannerTimer[iv] > 0.0f) {
        static const unsigned cols[2] = {0xffffffu, 0x282828u};
        float T = s_bannerTimer[iv], v = T * s_lapBlink, alpha = 1.0f;
        int k = (int)v;
        unsigned col = v - (float)k < 0.5f ? cols[k & 1] : cols[(k + 1) & 1];
        char lapWord[0x40];
        if (T > 4.9f)
            alpha = 1.0f - (5.0f - T) * 10.0f;
        else if (T < 0.1f)
            alpha = T * 10.0f;
        px[1] = s_timeLapY[iv] * (float)g_screenH;
        timeFormat(s_bannerTime[iv], t, 3);
        lapWord[0] = 0;
        crsGetString(NULL, 0xa3ac, lapWord, sizeof(lapWord));       /* "lap" */
        sprintf(text, "%s %s", lapWord, t);
        hudScaleBegin(0.5f, s_timeLapY[iv]);    /* (the lap time's band: about its own top middle) */
        fontDrawTextF(g_fontSmash20, text, px, 0x10000, (((unsigned)(int)(alpha * 255.0f) & 0xff) << 24) | col);
        hudScaleEnd();
    }
    /* 0x4b0301: one message a frame for a car that has not finished: the reset zone ("low signal"), else
     * "Great hit!" (car data + 0x56ec), else "Hit!" (+ 0x56e8) - both 1.0 s, no linger, no pop - else the wrong
     * way (the player's selector: 0 the slots 0 / 1, 1 the slot 2) */
    if (car->state != 2) {
        int hit, great;
        racersHitFlags(car, &hit, &great);
        if (car->inZone || car->lowSignal)  /* (lowSignal: modern, the PS2 levels' LowSignalVol) */
            cockpitMessage(p, 0, 1.0f, 0.0f, 0);
        else if (great)
            cockpitMessage(p, 4, 1.0f, 0.0f, 0);
        else if (hit)
            cockpitMessage(p, 3, 1.0f, 0.0f, 0);
        else if (s_wrongWay[p])
            cockpitMessage(p, 2, 1.5f, 4.0f, 1);
    }
    if (s_msg[iv] != -1 && s_msgTimer[iv] > 0.0f) {
        float scale = 1.0f;
        if (s_msgPop[iv] == 1) {        /* the pop: from nothing to the full size in the first 0.8 s */
            float a = s_msgTotal[iv] <= 0.8f ? s_msgTotal[iv] : 0.8f;
            if (s_msgTotal[iv] - a < s_msgTimer[iv])
                scale = (s_msgTotal[iv] - s_msgTimer[iv]) / a;
            else
                scale = 1.0f;
            if (s_msg[iv] == 2 && s_msgSound[iv]) {
                raceCpSound(0x27c);
                s_msgSound[iv] = 0;
            }
        }
        cockpitMessageDraw(s_msg[iv], scale, iv);
    }
    if (s_sinceStart < 10.0f && (g_gameFlags & 0x200) &&      /* 0x4b0255: the demo race's sign, blinking in the
                                                                 * first 10 s (shown in 1 .. 2, 3 .. 4, .. 9 .. 10) */
        ((1.0f < s_sinceStart && s_sinceStart < 2.0f) || (3.0f < s_sinceStart && s_sinceStart < 4.0f) ||
         (5.0f < s_sinceStart && s_sinceStart < 6.0f) || (7.0f < s_sinceStart && s_sinceStart < 8.0f) ||
         9.0f < s_sinceStart)) {
        static const float demoRect[4] = {0.3f, 0.125f, 0.7f, 0.18333334f};    /* 0x3e99999a .. 0x3e3bbbbc */
        crsGetString(NULL, 0xa3af, text, sizeof(text));    /* "Press <Enter> to load next demo..." */
        r2dToScreen(demoRect, px);
        fontDrawTextF(g_fontSmash20, text, px, 0x10001, 0xffffffffu);
    }
    if (iv == 0)
        modeHudDraw();                     /* (modern game modes: the mode's countdown and message) */
    if (iv == 0 && cockpitSwitch("ShowList") && !hudPartHidden(HUDP_LIST)) {  /* (rc.hudParts{racerList}) */
        hudScaleBegin(0.0f, 0.0f);          /* (the racer list: the top left corner, as the place sign over it,
                                             * so the gap between the two shrinks with them) */
        cockpitListDraw();
        hudScaleEnd();
    }
}

/* @ 0x4b0e00  the split screen's track bar from x0 to x1 about y: the track (16 pixels high), the parts (pairs of
 * shares), the ticks (16 pixels wide), player 1's marker below the bar (pl1), player 0's above it (pl0); every
 * picture of split_arrows */
static void splitBarDraw(float x0, float x1, float y, const float *parts1, int n1, const float *parts2, int n2,
                         const float *ticks, int nTicks, const float *pl0, int n0, const float *pl1, int nPl1)
{
    float w = x1 - x0, bar[4], r[4];
    double px = PX(1.0) / (double)(float)g_screenW, py = PX(1.0) / (double)(float)g_screenH;   /* (pixels; modern
                                                                                                 * UiScale) */
    bar[0] = x0;
    bar[2] = x1;
    bar[1] = (float)(y - 8.0f * py);
    bar[3] = (float)(8.0f * py + y);
    r2dSprite(bar, s_texSplitArrows, 0xffffffffu, 4, s_splitUv[0]);
    for (; n1 > 0; n1--, parts1 += 2) {
        r[0] = w * parts1[0] + bar[0], r[1] = bar[1], r[2] = w * parts1[1] + bar[0], r[3] = bar[3];
        r2dSprite(r, s_texSplitArrows, 0xffffffffu, 4, s_splitUv[1]);
    }
    for (; n2 > 0; n2--, parts2 += 2) {
        r[0] = w * parts2[0] + bar[0], r[1] = bar[1], r[2] = w * parts2[1] + bar[0], r[3] = bar[3];
        r2dSprite(r, s_texSplitArrows, 0xffffffffu, 4, s_splitUv[2]);
    }
    for (; nTicks > 0; nTicks--, ticks++) {
        float c = w * ticks[0] + bar[0];
        r[1] = bar[1], r[3] = bar[3];
        r[2] = (float)(8.0f * px + c);
        r[0] = (float)(c - 8.0f * px);
        r2dSprite(r, s_texSplitArrows, 0xffffffffu, 4, s_splitUv[3]);
    }
    for (; nPl1 > 0; nPl1--, pl1++) {
        float c = w * pl1[0] + bar[0];
        r[2] = (float)(16.0f * px + c);
        r[0] = (float)(c - 16.0f * px);
        r[1] = (float)(y - 8.0f * py);
        r[3] = (float)(16.0f * py + y);
        r2dSprite(r, s_texSplitArrows, 0xffffffffu, 4, s_splitUv[5]);
    }
    for (; n0 > 0; n0--, pl0++) {
        float c = w * pl0[0] + bar[0];
        r[2] = (float)(16.0f * px + c);
        r[0] = (float)(c - 16.0f * px);
        r[1] = (float)(y - 16.0f * py);
        r[3] = (float)(8.0f * py + y);
        r2dSprite(r, s_texSplitArrows, 0xffffffffu, 4, s_splitUv[4]);
    }
}

/* @ 0x4b0ab0  the split screen (modes 9 / 10): the gap between the views cleared, the middle bar (split_uzel: its
 * box at x 0.2 and the strips to both edges), on it the track bar - mode 9: the laps' ticks, the part both players
 * have driven and the leader's lead, each player's share of the race's distance (0x4ea0a0; no bar outside 1 .. 7
 * laps); mode 10: the lead as a share of the lag (0x4ea170) about the middle - then each player's cockpit
 * (0x4afed0 with the player) */
static void cockpitSplitDraw(void)
{
    R3D_CAMERA *v0 = viewGet(0), *v1 = viewGet(1);
    double px, py;
    float box[4], strip[4], lo, hi, mark0, mark1, ticks[8], part1[2], part2[2];
    int nTicks;
    if (!v0 || !v1)
        return;
    px = PX(1.0) / (double)(float)g_screenW;   /* (the original's pixels; modern: times UiScale, 1 = the original) */
    py = PX(1.0) / (double)(float)g_screenH;
    rhwClearRect(1, 1, 0, (int)(v0->vpX < v1->vpX ? v0->vpX : v1->vpX), (int)v0->vpH,
                 (int)((v0->vpX + v0->vpW) > (v1->vpX + v1->vpW) ? (v0->vpX + v0->vpW) : (v1->vpX + v1->vpW)),
                 (int)v1->vpY);
    box[0] = (float)(s_splitBoxX - 30.0f * px);
    box[1] = (float)(0.5f - 32.0f * py);
    box[2] = (float)(30.0f * px + s_splitBoxX);
    box[3] = (float)(32.0f * py + 0.5f);
    if (s_texSplitBar)
        r2dSprite(box, s_texSplitBar, 0xffffffffu, 4, s_splitUvBox);
    strip[1] = box[1], strip[3] = box[3];
    strip[0] = 0.0f;
    strip[2] = (float)(2.0f * px + box[0]);
    if (s_texSplitBar)
        r2dSprite(strip, s_texSplitBar, 0xffffffffu, 4, s_splitUvLeft);
    strip[2] = 1.0f;
    strip[0] = (float)(box[2] - 2.0f * px);
    if (s_texSplitBar)
        r2dSprite(strip, s_texSplitBar, 0xffffffffu, 4, s_splitUvRight);
    if (gsGetMode() == 9) {
        float s0 = 0.0f, s1 = 0.0f, k;
        int ok0 = raceDoneShare(racersPlayerCar(0), &s0), ok1 = raceDoneShare(racersPlayerCar(1), &s1);
        int laps = gsGetLaps(), i;
        if ((!ok0 && !ok1) || laps < 1 || laps > 7)
            goto cockpits;
        mark0 = s0;
        mark1 = s1;
        hi = s0 > s1 ? s0 : s1;
        lo = s0 > s1 ? s1 : s0;
        k = 1.0f / (float)laps;
        ticks[0] = 0.0f;
        for (i = 1; i < laps; i++)
            ticks[i] = k + ticks[i - 1];
        ticks[laps] = 1.0f;
        nTicks = laps + 1;
    } else {
        double v = raceLagShare();
        lo = (float)(0.5f - fabs(v) * 0.5f);
        hi = (float)(fabs(v) * 0.5f + 0.5f);
        mark0 = v < 0.0 ? lo : hi;
        mark1 = v < 0.0 ? hi : lo;
        ticks[0] = 0.0f;
        ticks[1] = 1.0f;
        nTicks = 2;
    }
    part1[0] = 0.0f, part1[1] = lo;
    part2[0] = lo, part2[1] = hi;
    if (s_texSplitArrows)
        splitBarDraw((float)(2.0f * px + strip[0]), (float)(strip[2] - 32.0f * px), 0.5f, part1, 1, part2, 1,
                     ticks, nTicks, &mark0, 1, &mark1, 1);
cockpits:
    cockpitDraw(0);
    cockpitDraw(1);
}

/* the config values Cockpit / DirectArrow, ShowMap, ShowList (the Cockpit options page writes them, 0x4c85b0).
 * Interim: the original registers them with the default 1 (0x4e27d0); the rebuild's config store has no
 * registered defaults, so a variable that is not there counts as 1. */
int cockpitSwitch(const char *name)
{
    int v = 0;
    if (!cfgGetInt("Cockpit", name, &v))
        return 1;
    return v != 0;
}

/* ---- the 3D direction arrow (0x4b10b0; its camera 0x4b1470) ----
 * An instance of the database model `Arrow` (RCCarsDB\cockpit.sb: two chevrons) at the origin, turned about y by
 * the view's arrow angle (the signed angle from the camera's direction to the track's, 0x4e9070), seen by its own
 * camera in a small viewport at the screen's lower middle (sliders `arrow`: CX / CY / Len in hundredths of the
 * screen, the camera at (0, pos_y, pos_z) looking at (0, cos, sin) of dir - 90 degrees, AngleVert, NearPlane).
 * Its faces `extru9` / `extru9_3` take the colour of the way left to the next checkpoint: green far away, yellow,
 * red at the checkpoint (arrowColor). The depth buffer is cleared in the viewport first. The arrow is not drawn
 * while its blink timer is above 0.25 (0x4e9650: it blinks near a checkpoint and on the wrong way). */

static R3D_CAMERA *s_arrowCam;      /* 0x149e55c */
static R3D_CAMERA *s_cockCam;       /* 0x149e5e0 the cockpit's own camera: its pass holds the cockpit's draw */

/* @ 0x4af170 message 0x84 (the class camera's part). The cockpit's 2D sprites can be edge-anchored outside
 * the fitted 4:3 canvas, so the camera's clip viewport must cover the physical target, not just that canvas.
 * The separate 3D direction-arrow camera keeps its own fitted viewport in arrowCamSettings(). */
static void cockCamWindow(void)
{
    int w, h;
    if (!s_cockCam)
        return;
    r2dUiPhysicalSize(&w, &h);
    camSetViewport(s_cockCam, 0.0f, 0.0f, (float)w, (float)h);
}
static R3DINST *s_arrowInst;        /* 0x149e578 */
static R3DOBJ *s_arrowObj[2];       /* 0x149e534 `extru9`, 0x149e530 `extru9_3` */
static int s_arrowLogged;           /* rebuild only */

typedef struct ARROWFIND {
    const char *name;
    R3DOBJ *found;
} ARROWFIND;

static int arrowFindProc(R3DOBJ *o, void *param)
{
    ARROWFIND *f = (ARROWFIND *)param;
    if (!strcmp(o->name, f->name)) {
        f->found = o;
        return 0;
    }
    return objForAllChild(o, arrowFindProc, param);
}

/* @ 0x4513e0  an object of the tree by its name */
static R3DOBJ *arrowFind(R3DOBJ *root, const char *name)
{
    ARROWFIND f;
    f.name = name;
    f.found = NULL;
    if (root)
        arrowFindProc(root, &f);
    return f.found;
}

/* @ 0x4b1470  the arrow camera from the sliders `arrow` */
static void arrowCamSettings(void)
{
    R3D_CAMERA *cam = s_arrowCam;
    float r[4], px[4], y = 0.0f, z = 0.0f, t[3];
    int v, cx, cy;
    if (!cam)
        return;
    if (setGetInt("arrow", "NearPlane", &v))
        camSetZn(cam, (float)((double)(unsigned)v * 0.001f));
    if (setGetInt("arrow", "AngleVert", &v))
        camSetFovY(cam, (float)(unsigned)v, 1.0f);
    if (setGetInt("arrow", "CX", &cx) && setGetInt("arrow", "CY", &cy) && setGetInt("arrow", "Len", &v)) {
        float len = (float)((double)(unsigned)v * 0.01f);
        r[0] = (float)((double)(unsigned)cx * 0.01f) - len * 0.5f;
        r[1] = (float)((double)(unsigned)cy * 0.01f) - len * 0.5f;
        r[2] = len;
        r[3] = len;
        r2dToScreen(r, px);
        /* modern, HudScale: the arrow's viewport about the bottom edge's middle, as its brackets */
        hudScaleRect(0.5f, 1.0f, &px[0], &px[1], &px[2], &px[3]);
        camSetUiViewport(cam, px[0], px[1], px[2], px[3]);
    }
    if (setGetInt("arrow", "pos_y", &v))
        y = (float)(((double)(unsigned)v - 200.0f) * 0.01f);
    if (setGetInt("arrow", "pos_z", &v))
        z = (float)(((double)(unsigned)v - 200.0f) * 0.01f);
    camSetPos(cam, 0.0f, y, z);
    if (setGetInt("arrow", "dir", &v)) {
        double a = ((double)(unsigned)v - 90.0f) * 0.017453292f;
        t[0] = 0.0f;
        t[1] = (float)cos(a);
        t[2] = (float)sin(a);
        camLookAt(cam, t);
    }
}

/* @ 0x4af170 message 0x6b (the arrow's part)  the model and its instance. (Rebuild only: a missing model or mesh
 * is logged and the map starts without the arrow; the original fails the map's start. A model that exists nowhere
 * gets the placeholder (src\modern\placeholder.c), whose one object takes both meshes' parts.) */
static void arrowInitMap(void)
{
    R3DPROTO *p = g_scene ? gmLoadProtoPh(NULL, g_scene, "Arrow", NULL) : NULL;
    s_arrowInst = NULL;
    s_arrowObj[0] = s_arrowObj[1] = NULL;
    s_arrowLogged = 0;
    if (!p) {
        logErr("can't find cockpit arrow model");
        return;
    }
    s_arrowInst = instCreate(g_scene, p, NULL);
    if (!s_arrowInst) {
        logErr("can'create cockpit arrow");
        return;
    }
    if (phIsProto(p) && s_arrowInst->root->child && s_arrowInst->root->child->child)
        s_arrowObj[0] = s_arrowObj[1] = s_arrowInst->root->child->child;    /* (the placeholder's object) */
    else {
        s_arrowObj[0] = arrowFind(s_arrowInst->root, "extru9");
        s_arrowObj[1] = arrowFind(s_arrowInst->root, "extru9_3");
    }
    if (!s_arrowObj[0] || !s_arrowObj[1]) {
        logErr("can't locate extru9 and extru9_3 on cockpit arrow");
        s_arrowInst = NULL;
        return;
    }
    s_arrowObj[0]->draw |= 0x100;
    s_arrowObj[1]->draw |= 0x100;
}

/* @ 0x4b10b0 */
static void cockpitArrow3D(void)
{
    R3D_CAMERA *cam;
    float angle, zero, value, scale, m[16];
    int show = 0, mode = gsGetMode();
    if (mode == 9 || mode == 10 || !racersPlayerCar(0))
        return;
    if (!s_arrowInst || !raceArrowGet(0, &angle, &zero, &value, &scale, &show) || !s_arrowInst->root)
        return;
    if (show) {
        R3DOBJ *child;
        unsigned color;
        mtxSetRotY(m, angle);
        instSetMatrix(s_arrowInst, m, MTX_SET);
        child = s_arrowInst->root->child;
        if (!child)
            return;
        mtxScale(child->local, scale, scale, scale, MTX_SET);
        color = arrowColor(value);
        s_arrowObj[0]->color = color;
        s_arrowObj[1]->color = color;
    }
    cam = s_arrowCam;
    if (!cam)
        return;
    arrowCamSettings();             /* rebuild the viewport in the current logical UI canvas */
    if (d8VrWorld()) {              /* (modern VR: into the HUD's band under the screen, off the car; vr.h) */
        float vpY = cam->vpY;
        camSetViewport(cam, cam->vpX, vpY + VR_HUD_BAND * (float)g_screenH, cam->vpW, cam->vpH);
        rendCamBegin(cam);
        rhwClearRect(1, 0, 0, (int)cam->vpX, (int)cam->vpY, (int)cam->vpW + (int)cam->vpX,
                     (int)cam->vpH + (int)cam->vpY);
        if (show)
            rendInstDraw(s_arrowInst, NULL);
        rendCamEnd();
        camSetViewport(cam, cam->vpX, vpY, cam->vpW, cam->vpH);
        return;
    }
    rendCamBegin(cam);
    rhwClearRect(1, 0, 0, (int)cam->vpX, (int)cam->vpY, (int)cam->vpW + (int)cam->vpX,
                 (int)cam->vpH + (int)cam->vpY);
    if (show)
        rendInstDraw(s_arrowInst, NULL);
    rendCamEnd();
    if (!s_arrowLogged && show) {       /* rebuild only */
        s_arrowLogged = 1;
        logLevel(5, "COCKPIT: 3D arrow drawn: angle %.1f, value %.2f, viewport %.0f %.0f %.0f x %.0f\n", angle,
                 value, cam->vpX, cam->vpY, cam->vpW, cam->vpH);
    }
}

/* @ 0x4af170 */
static int cockpitProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    static const float s_full[4] = {0.0f, 0.0f, 1.0f, 1.0f};      /* 0x564830 */
    int res = 0, i;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        gmpSetRect(self, s_full);
        gmpSetColor(self, 0xffffffffu);
        s_arrowCam = camCreate();
        arrowCamSettings();             /* 0x4b1470 */
        cockpitSettings();              /* (the original reads the sliders at 0x85 only; rebuild: also here) */
        return 1;
    case GMP_DESTROY:
        if (s_arrowCam) {
            camFree(s_arrowCam);
            s_arrowCam = NULL;
        }
        if (s_cockCam) {                /* (the original: at the class message 0x6a, see GMP_RENDER_ITEM) */
            camFree(s_cockCam);
            s_cockCam = NULL;
        }
        gmpSetUserData(self, NULL);
        return 1;
    case GMP_TIMER: {               /* (the original's message 3 comes also while the gmp is idle: the timers run on
                                     * under the pause; modern PauseFreeze: modernGameDt is 0 then) */
        float dt = modernGameDt();
        if (s_sinceStart >= 0.0f)
            s_sinceStart = dt + s_sinceStart;
        for (i = 0; i < 3; i++)
            if (s_msg[i] != -1) {
                s_msgTimer[i] = s_msgTimer[i] - dt;
                if (s_msgTimer[i] < -s_msgLinger[i])
                    s_msg[i] = -1;
            }
        for (i = 0; i < 3; i++)
            if (s_bannerTimer[i] > 0.0f)
                s_bannerTimer[i] = s_bannerTimer[i] - dt;
        if (s_fade > 1e-06f) {
            s_fade = s_fade - dt * 0.5f;
            if (s_fade <= 1e-06f)
                s_fade = 0.0f;
        }
        return 1;
    }
    case 4:
    case GMP_TIMER_CLASS:
        return 1;
    case GMP_RENDER_ITEM:
        if (luaFxHudHidden())           /* (modern Lua rc.hud(false)) */
            return 1;
        if (racersPlayerCar(0)) {
            int pass;
            if (!s_texDone) {
                s_texDone = 1;
                cockpitTextures();
            }
            /* 0x4af23d: the draw inside the cockpit camera's pass (0x457010 / 0x457060). The camera is made by the
             * class message 0x69 (0x405d00) and freed by 0x6a, which the rebuild does not send: interim, it is
             * made here at the first draw with 0x84's whole-screen viewport and freed with the address. Modern VR
             * draws the HUD into its own band (vr.h): no pass there. */
            if (!s_cockCam)
                s_cockCam = camCreate();
            if (s_cockCam)
                cockCamWindow();     /* the viewport follows the fitted canvas after a resolution change */
            pass = s_cockCam && !d8VrWorld();
            if (pass) {
                g_drvHudPass = 1;
                rendCamBegin(s_cockCam);
            }
            if (gsGetMode() == 9 || gsGetMode() == 10)
                cockpitSplitDraw();     /* 0x4af32c */
            else
                cockpitDraw(-1);
            if (pass) {
                rendCamEnd();
                g_drvHudPass = 0;
            }
            raceScriptRendered();       /* interim for GLEX's first 0x68: a frame has been drawn */
            if (cockpitSwitch("DirectArrow") && !modeNoCheckpoints() && !hudPartHidden(HUDP_GPS))
                /* (modern game modes: no GPS arrow; rc.hudParts{gps = false}) */
                cockpitArrow3D();
        }
        return 1;
    case GMP_INIT_MAP:
        s_msg[0] = s_msg[1] = s_msg[2] = -1;
        s_wrongWay[0] = s_wrongWay[1] = 0;
        s_listN = 0;
        arrowInitMap();
        s_sinceStart = -1.0f;
        s_fade = 1.0f;
        return 1;
    case GMP_TERM_MAP:
        s_arrowInst = NULL;             /* (the instance goes with the scene) */
        s_arrowObj[0] = s_arrowObj[1] = NULL;
        s_listN = 0;
        memset(s_list, 0, sizeof(s_list));
        s_fade = 1.0f;
        return 1;
    case GMP_INIT:
        s_totalTime = 0.0f;
        arrowCamSettings();
        return 1;
    case GMP_TERM:
        return 1;
    case 0x84:                          /* the screen's size changed: the cockpit camera's viewport, the arrow's */
        cockCamWindow();
        arrowCamSettings();
        return 1;
    case 0x85:
        arrowCamSettings();
        cockpitSettings();
        return 1;
    case 0x259:
        s_totalTime = 0.0f;
        s_sinceStart = 0.0f;
        return 1;
    case 0x27e:
        for (i = 0; i < 3; i++) {
            s_bannerTimer[i] = 0.0f;
            s_msgTimer[i] = s_msgLinger[i] = s_msgTotal[i] = 0.0f;
            s_msgSound[i] = 0;
            s_msg[i] = -1;
        }
        s_sinceStart = 0.0f;
        s_totalTime = 0.0f;
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* the '&CCK' 0x2714 part of 0x4a5f60 (the class is registered with the handler; priority as the other widgets) */
int cockpitCreate(void)
{
    static int classDone;
    if (!classDone) {
        if (!gmpRegisterClass(GMR_CCK, "GMR_Cockpit", cockpitProc, 99))
            return 0;
        classDone = 1;
    }
    g_cockpit = gmpCreateAddress(GMR_CCK, 0x2714, 2, NULL, NULL, 99);
    return g_cockpit != NULL;
}

void cockpitDestroy(void)
{
    if (gmpFindAddress(GMR_CCK, 0x2714))
        gmpDestroyAddress(GMR_CCK, 0x2714);
    g_cockpit = NULL;
}

/* ---- the gauges: '&CCK' 0x2715 with its own handler 0x4b1720 (map section 7.4) ----
 * Two dials: the booster's charge at the lower left (0 .. 100) and the speed at the lower right (0 .. 50 km/h,
 * drawn mirrored), each `cockpit_sp1` with two sectors of `cockpit_sp2` (the lit one up to the value, the second
 * from the mark: the charge's maximum / the top speed), two needles of `cockpit_sp4` and the number with its unit.
 * The split screen (modes 9 / 10): one dial per view (0x4b3210 / 0x4b3400, `split_sp1` .. 4) with the booster's and
 * the speed's halves. Interim: the textures are looked up at the map's start and again at the draw when one is
 * missing (the original fails the map's start instead). */

GMPADDR *g_dials;                   /* 0x149afbc */

static TEXTURE *s_texDial;          /* 0x149eaf0 cockpit_sp1 */
static TEXTURE *s_texSector;        /* 0x149eaf4 = 0x149eaf8 cockpit_sp2 */
static TEXTURE *s_texNeedle;        /* 0x149eb00 cockpit_sp4 */
static float s_dialSpeed;           /* 0x149eb04 km/h */
static float s_dialMark;            /* 0x149eb18 */
static float s_dialCharge;          /* 0x149e6e4 */
static float s_dialChargeMax;       /* 0x149eafc */
static float s_dialShift[2];        /* 0x149eb30 / 0x149eb34 indicatorShiftX / Y in screen fractions */
static float s_dialAngMin = -45.0f; /* 0x56dad0 indicatorAngMin */
static float s_dialAngMax = 135.0f; /* 0x56dad4 indicatorAngMax */
static int s_dialLogged;            /* rebuild only */

static const float s_dialBoostRect[4] = {-0.025f, 0.64f, 0.295f, 1.0666667f};      /* 0x56da30 */
static const float s_dialSpeedRect[4] = {0.705f, 0.64f, 1.025f, 1.0666667f};       /* 0x56da40 */
static const float s_dialNumRect[4] = {0.33203125f, 0.3125f, 0.66796875f, 0.65234375f};    /* 0x56da50 */
static const float s_needleA[4] = {0.48046875f, 0.0f, 0.51953125f, 0.5f};          /* 0x56da60 */
static const float s_needleAUv[4] = {0.34375f, 0.0f, 0.65625f, 1.0f};              /* 0x56da70 */
static const float s_needleAShift = 8.0f;                                          /* 0x56da80 */
static const float s_needleB[4] = {0.484375f, 0.0f, 0.515625f, 0.5f};              /* 0x56da88 */
static const float s_needleBUv[4] = {0.375f, 0.0f, 0.625f, 1.0f};                  /* 0x56da98 */
static const float s_needleBShift = -9.0f;                                         /* 0x56daa8 */
static const float s_dialUv[4] = {0.0f, 0.0f, 1.0f, 1.0f};                         /* 0x56dab0 */
static const float s_dialUvMirror[4] = {1.0f, 0.0f, 0.0f, 1.0f};                   /* 0x56dac0 */

/* the split screen's dials (modes 9 / 10) */
static TEXTURE *s_texSplit[4];      /* 0x149eb08 .. 0x149eb14 split_sp1 (face), sp2, sp3 (sectors), sp4 (needle) */
static float s_splitSpeed[2];       /* 0x149eb1c the views' speed */
static float s_splitMark[2];        /* 0x149eae8 */
static float s_splitCharge[2];      /* 0x149e6d0 */
static float s_splitChargeMax[2];   /* 0x149e6d8 */
static float s_splitAng[4] = {-45.0f, 135.0f, -45.0f, -225.0f};    /* 0x56db28 / 0x56db30 / 0x56db2c / 0x56db34:
                                     * indicatorAngMin_0, AngMax_0 (the booster), AngMin_1, AngMax_1 (the speed) */
static float s_splitShift[2][2];    /* 0x149eb60 .. 0x149eb6c the views' indicatorShiftX / Y_0 / _1 */
static const float s_splitNeedleA[4] = {0.48046875f, 0.0f, 0.51953125f, 0.5f};     /* 0x56db38 */
static const float s_splitNeedleAUv[4] = {0.34375f, 0.0f, 0.65625f, 1.0f};         /* 0x56db48 (shift 4) */
static const float s_splitNeedleB[4] = {0.484375f, 0.0f, 0.515625f, 0.5f};         /* 0x56db60 */
static const float s_splitNeedleBUv[4] = {0.375f, 0.0f, 0.625f, 1.0f};             /* 0x56db70 (shift -6) */

/* @ 0x4b2130  a view's values: the speed, its mark, the booster's charge and its maximum (the single view's, or in
 * the split screen modes 9 / 10 the view's own) */
void dialsFeed(int view, float speed, float mark, float charge, float chargeMax)
{
    int mode = gsGetMode();
    if (mode == 9 || mode == 10) {
        if (view >= 0 && view < 2) {
            s_splitSpeed[view] = speed;
            s_splitMark[view] = mark;
            s_splitCharge[view] = charge;
            s_splitChargeMax[view] = chargeMax;
        }
        return;
    }
    s_dialSpeed = speed;
    s_dialMark = mark;
    s_dialCharge = charge;
    s_dialChargeMax = chargeMax;
}

static void dialVertex(RENDVERTEX *v, float x, float y, float tu, float tv)
{
    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->color = 0xffffffffu;
    v->u0 = tu;
    v->v0 = tv;
}

static void dialMaterial(RENDMAT *m, TEXTURE *tex)
{
    memset(m, 0, sizeof(*m));
    m->flags = 0x200003;
    m->nLayers = 1;
    m->layer[0] = tex;
    m->slot[0] = 0;
}

/* @ 0x4b2740  a sector of the dial as a fan (0x4b28a0, or 0x4b2ad0 for kind 1, whose texture coordinates are
 * turned over, 1 - uv, with `flag`); x mirrored about the dial's middle when mirror is 0 */
static void dialSector(TEXTURE *tex, const float *rect, float ang, int kind, int mirror, int flag)
{
    float centre[2], uv[8], pos[8];
    RENDVERTEX v[4];
    RENDMAT m;
    int n = 0, i, ok;
    centre[0] = (rect[0] + rect[2]) * 0.5f;
    centre[1] = (rect[3] + rect[1]) * 0.5f;
    if (kind == 0)
        ok = dialSectorA(ang, rect, centre, uv, pos, &n);
    else
        ok = dialSectorB(ang, rect, centre, uv, pos, &n, flag);
    if (!ok)
        return;
    dialMaterial(&m, tex);
    for (i = 0; i < n; i++) {
        float x;
        if (kind != 0 && flag != 0) {
            uv[i * 2] = 1.0f - uv[i * 2];
            uv[i * 2 + 1] = 1.0f - uv[i * 2 + 1];
        }
        if (mirror == 0)
            x = ((rect[0] + rect[2]) - pos[i * 2]) * (float)g_screenW;
        else
            x = (float)g_screenW * pos[i * 2];
        dialVertex(&v[i], x, (float)g_screenH * pos[i * 2 + 1], uv[i * 2], uv[i * 2 + 1]);
    }
    rendSetState(&m);
    rendPoly(n, v, NULL);
}

/* @ 0x4b2490  a needle (the geometry: racemath.c dialNeedleQuad) */
static void dialNeedle(TEXTURE *tex, const float *rect, const float *part, const float *uvIn, float shift,
                       float ang, int mirror)
{
    float xy[8], uv[8];
    RENDVERTEX v[4];
    RENDMAT m;
    int i;
    float rw = (rect[2] - rect[0]) * (float)g_screenW, rh = (rect[3] - rect[1]) * (float)g_screenH;
    if (g_modern.gaugeFix && rw > 1.0f && rh > 1.0f && fabsf(rw - rh) > 0.5f) {
        /* Modern (RcCarsRe.ini [Fixes] GaugeFix): the original turns the needle in pixels, on a circle of the
         * dial's height, while the dial and its sectors stretch with the screen; off a 4:3 picture the needle
         * leaves the ring. Here it is turned on a screen as wide as makes the dial square, then x is stretched
         * back, so the needle follows the dial's ellipse at the sectors' angle. */
        int w = (int)((float)g_screenW * rh / rw + 0.5f);
        dialNeedleQuad(rect, part, uvIn, shift, ang, mirror, w, g_screenH, xy, uv);
        for (i = 0; i < 4; i++)
            xy[i * 2] *= (float)g_screenW / (float)w;
    } else
        dialNeedleQuad(rect, part, uvIn, shift, ang, mirror, g_screenW, g_screenH, xy, uv);
    dialMaterial(&m, tex);
    for (i = 0; i < 4; i++)
        dialVertex(&v[i], xy[i * 2], xy[i * 2 + 1], uv[i * 2], uv[i * 2 + 1]);
    rendSetState(&m);
    rendPoly(4, v, NULL);
}

/* @ 0x4b2380  a dial: the face, the lit sector up to v1, the second sector from v2, the needles at v2 and v1 */
static void dialDraw(float a0, float a1, float v1, float v2, float full, const float *rect, const float *uv,
                     int mirror)
{
    float d1, d2;
    r2dSprite(rect, s_texDial, 0xffffffffu, 4, uv);
    if (fabsf(full) >= 1e-06f)
        d1 = ((a1 - a0) * v1) / full;
    else
        d1 = 0.0f;
    dialSector(s_texSector, rect, d1 + a0, 0, mirror, 1);
    if (fabsf(full) >= 1e-06f)
        d2 = ((a1 - a0) * v2) / full;
    else
        d2 = 0.0f;
    dialSector(s_texSector, rect, d2 + a0, 1, mirror, 1);
    dialNeedle(s_texNeedle, rect, s_needleB, s_needleBUv, s_needleBShift, d2 + a0, mirror);
    dialNeedle(s_texNeedle, rect, s_needleA, s_needleAUv, s_needleAShift, d1 + a0, mirror);
}

/* @ 0x4b21a0  the dial's number (the value truncated, cock_num) over a rule and its unit (Smash26) in the
 * dial's middle; the rectangle is first made 2 pixels taller at the top and 6 at the bottom (in place) */
static void dialNumber(float *rect, float value, unsigned color, unsigned unitId)
{
    char unit[0x100], text[0x100];
    float a[4], b[4], px[4], x0, x1, y0, y1, ym;
    rect[1] = rect[1] - 2.0f / (float)g_screenH;
    rect[3] = 6.0f / (float)g_screenH + rect[3];
    unit[0] = 0;
    crsGetString(NULL, unitId, unit, sizeof(unit));
    x0 = ((rect[2] - rect[0]) * s_dialNumRect[0] + rect[0]) - 4.0f / (float)g_screenW;
    x1 = (rect[2] - rect[0]) * s_dialNumRect[2] + rect[0] + 4.0f / (float)g_screenW;
    y0 = (rect[3] - rect[1]) * s_dialNumRect[1] + rect[1];
    y1 = (rect[3] - rect[1]) * s_dialNumRect[3] + rect[1];
    ym = (rect[3] + rect[1]) * 0.5f;
    a[0] = x0, a[1] = y0, a[2] = x1, a[3] = ym;
    r2dToScreen(a, px);
    px[1] = px[1] - 2.0f;
    sprintf(text, "%i", (int)value);
    fontDrawTextF(g_fontCockpit, text, px, 0x210000, color);
    gmrRule(a, color, 2, 0x400000);
    b[0] = 2.0f / (float)g_screenW + x0;
    b[1] = ym;
    b[2] = 2.0f / (float)g_screenW + x1;
    b[3] = y1 - 5.0f / (float)g_screenH;
    r2dToScreen(b, px);
    fontDrawTextF(g_fontSmash26, unit, px, 0x210001, color);
}

/* ---- the overtaking signs (0x4b2ed0, feed 0x4b2100 from 0x4eb4d0; drawn with Cockpit / DirectArrow) ----
 * Texture `overtaking`: its right three quarters are a bracket, drawn 0.12 of the screen wide on each side of the
 * 3D arrow (the right one mirrored); its left quarter is a pointer, drawn only while a car is within 5 m on that
 * side: a strip 0.04 wide next to the bracket, turned about the sign's position by the angle between
 * overtakingAngMin (strength 0) and overtakingAngMax (strength 1). */

static TEXTURE *s_texOvertake;      /* 0x149e6e0 */
static int s_overFlags;             /* 0x149eb58 1: the first (left) sign points, 2: the second */
static float s_overStrength[2];     /* 0x149eb50 / 0x149eb54 */
static float s_overOffX;            /* 0x149eb38 overtakingBRectOffsetX */
static float s_overPos[2][2];       /* 0x149eb40 Left, 0x149eb48 Right */
static float s_overAng[2] = {25.0f, -24.0f};       /* 0x56db08 / 0x56db0c overtakingAngMin / Max */
static const float s_overStrip[2] = {0.04f, 0.21333334f};      /* 0x56dae0 the pointer's width and height */
static const float s_overSize[2] = {0.12f, 0.21333334f};       /* 0x56dad8 the bracket's */
static const float s_overUvBracket[4] = {0.25f, 0.0f, 1.0f, 1.0f};     /* 0x56dae8 */
static const float s_overUvPointer[4] = {0.0f, 0.0f, 0.25f, 1.0f};     /* 0x56daf8 */

/* @ 0x4b2100 */
void dialsOvertaking(int flags, float strength)
{
    s_overFlags = flags;
    if (flags & 1)
        s_overStrength[0] = strength;
    else if (flags & 2)
        s_overStrength[1] = strength;
}

/* @ 0x4b2ed0  one sign: the pointer when `active`, then the bracket (side 1: left of pos, 0: right, mirrored) */
static void overtakeDraw(float strength, int active, float angMin, float angMax, float lo, float hi,
                         const float *pos, const float *uvBracket, const float *uvPointer, int side)
{
    float r[4];
    if (active) {
        float ang, p[4][2], uv[4][2], m[9], rad, c, s, x0, x1, y0, y1, wTurn;
        RENDVERTEX v[4];
        RENDMAT mat;
        int i, j;
        if (strength < lo)
            ang = angMin;
        else if (strength > hi)
            ang = angMax;
        else if (fabsf(hi - lo) < 1e-06f)
            ang = 0.0f;
        else
            ang = ((angMax - angMin) * (strength - lo)) / (hi - lo) + angMin;
        if (side == 0)
            ang = -ang;
        if (side != 0) {
            x0 = s_overOffX - s_overStrip[0];
            x1 = s_overOffX;
        } else {
            x0 = s_overStrip[0] - s_overOffX;
            x1 = -s_overOffX;
        }
        y0 = s_overStrip[1] * -0.5f;
        y1 = s_overStrip[1] * 0.5f;
        p[0][0] = x0, p[0][1] = y0;
        p[1][0] = x1, p[1][1] = y0;
        p[2][0] = x1, p[2][1] = y1;
        p[3][0] = x0, p[3][1] = y1;
        uv[0][0] = uvPointer[0], uv[0][1] = uvPointer[1];
        uv[1][0] = uvPointer[2], uv[1][1] = uvPointer[1];
        uv[2][0] = uvPointer[2], uv[2][1] = uvPointer[3];
        uv[3][0] = uvPointer[0], uv[3][1] = uvPointer[3];
        for (i = 0; i < 9; i++)         /* 0x408bd0: the 3 x 3 turn by ang degrees (as racemath.c dialNeedleQuad) */
            m[i] = 0.0f;
        rad = ang * 0.017453292f;
        c = cosf(rad);
        s = sinf(rad);
        m[8] = 1.0f;
        m[0] = c;
        m[1] = -s;
        m[3] = s;
        m[4] = c;
        /* Modern (RcCarsRe.ini [Fixes] GaugeFix, as the dials' needles): the original turns the pointer in
         * pixels while the bracket stretches with the screen, so off a 4:3 picture the pointer leaves the
         * bracket. Here it is turned on a screen as wide as 4:3 of its height (the layout's shape, 800 x 600),
         * then x is stretched back. */
        wTurn = (float)g_screenW;
        if (g_modern.gaugeFix && fabsf((float)g_screenW - (float)g_screenH * (4.0f / 3.0f)) > 0.5f)
            wTurn = (float)g_screenH * (4.0f / 3.0f);
        for (i = 0; i < 4; i++) {
            float o[2];
            p[i][0] = wTurn * p[i][0];
            p[i][1] = (float)g_screenH * p[i][1];
            for (j = 0; j < 2; j++)
                o[j] = m[6 + j] + (m[j] * p[i][0] + m[j + 3] * p[i][1]);
            o[0] = o[0] * ((float)g_screenW / wTurn);
            dialVertex(&v[i], (float)g_screenW * pos[0] + o[0], (float)g_screenH * pos[1] + o[1], uv[i][0],
                       uv[i][1]);
        }
        dialMaterial(&mat, s_texOvertake);
        rendSetState(&mat);
        rendPoly(4, v, NULL);
    }
    if (side != 0)
        r[0] = pos[0] - s_overSize[0];
    else
        r[0] = s_overSize[0] + pos[0];
    r[1] = pos[1] - s_overSize[1] * 0.5f;
    r[2] = pos[0];
    r[3] = r[1] + s_overSize[1];
    r2dSprite(r, s_texOvertake, 0xffffffffu, 4, uvBracket);
}

static int dialsTextures(void)
{
    if (!s_texOvertake)
        s_texOvertake = texFind("overtaking");
    if (!s_texDial)
        s_texDial = texFind("cockpit_sp1");
    if (!s_texSector)
        s_texSector = texFind("cockpit_sp2");
    if (!s_texNeedle)
        s_texNeedle = texFind("cockpit_sp4");
    return s_texDial && s_texSector && s_texNeedle;
}

/* @ 0x4b1720 message 0x6b, modes 9 / 10  the split screen's dial textures split_sp1 .. 4 (rebuild: looked up again
 * at the draw while one is missing) */
static int splitDialsTextures(void)
{
    static const char *const names[4] = {"split_sp1", "split_sp2", "split_sp3", "split_sp4"};
    int i;
    for (i = 0; i < 4; i++)
        if (!s_texSplit[i])
            s_texSplit[i] = texFind(names[i]);
    return s_texSplit[0] && s_texSplit[1] && s_texSplit[2] && s_texSplit[3];
}

/* @ 0x4b1720 message 0x85  the sliders: the dials' shift (the slider values as pixels of the 800 x 600 layout)
 * and the angles of an empty / a full dial */
static void dialsSettings(void)
{
    int sx = 0, sy = 0;
    setGetInt("Cockpit", "indicatorShiftX", &sx);
    setGetInt("Cockpit", "indicatorShiftY", &sy);
    s_dialShift[0] = (float)sx * 0.00125f;                      /* [0x5547c0] */
    s_dialShift[1] = (float)(unsigned)sy * 0.0016666667f;       /* [0x554754] */
    setGetFloat("Cockpit", "indicatorAngMin", &s_dialAngMin);
    setGetFloat("Cockpit", "indicatorAngMax", &s_dialAngMax);
    setGetFloat("Cockpit", "overtakingAngMin", &s_overAng[0]);
    setGetFloat("Cockpit", "overtakingAngMax", &s_overAng[1]);
    setGetFloat("Cockpit", "overtakingBRectOffsetX", &s_overOffX);
    s_overOffX = s_overOffX * 0.00125f;
    setGetFloat("Cockpit", "overtakingLeftPosX", &s_overPos[0][0]);
    setGetFloat("Cockpit", "overtakingLeftPosY", &s_overPos[0][1]);
    s_overPos[0][0] = s_overPos[0][0] * 0.00125f;
    s_overPos[0][1] = s_overPos[0][1] * 0.0016666667f;
    setGetFloat("Cockpit", "overtakingRightPosX", &s_overPos[1][0]);
    setGetFloat("Cockpit", "overtakingRightPosY", &s_overPos[1][1]);
    s_overPos[1][0] = s_overPos[1][0] * 0.00125f;
    s_overPos[1][1] = s_overPos[1][1] * 0.0016666667f;
    /* the split screen's (Cockpit_split): the boost dial's angles (_0), the speed dial's (_1), the views' shifts
     * (the slider less 200, as pixels of the 800 x 600 layout) */
    setGetFloat("Cockpit_split", "indicatorAngMin_0", &s_splitAng[0]);
    setGetFloat("Cockpit_split", "indicatorAngMax_0", &s_splitAng[1]);
    setGetFloat("Cockpit_split", "indicatorAngMin_1", &s_splitAng[2]);
    setGetFloat("Cockpit_split", "indicatorAngMax_1", &s_splitAng[3]);
    for (sx = 0; sx < 2; sx++) {
        int x = 0, y = 0;
        setGetInt("Cockpit_split", sx ? "indicatorShiftX_1" : "indicatorShiftX_0", &x);
        setGetInt("Cockpit_split", sx ? "indicatorShiftY_1" : "indicatorShiftY_0", &y);
        s_splitShift[sx][0] = (float)(x - 200) * 0.00125f;
        s_splitShift[sx][1] = (float)(y - 200) * 0.0016666667f;
    }
    logLevel(5, "COCKPIT: dials shift %.4f %.4f, angles %.1f .. %.1f; split %.1f .. %.1f / %.1f .. %.1f, shifts "
             "%.4f %.4f / %.4f %.4f\n", s_dialShift[0], s_dialShift[1], s_dialAngMin, s_dialAngMax, s_splitAng[0],
             s_splitAng[1], s_splitAng[2], s_splitAng[3], s_splitShift[0][0], s_splitShift[0][1],
             s_splitShift[1][0], s_splitShift[1][1]);
}

/* @ 0x4b3210  the split screen's dial of a view (split_sp1 .. 4): one face, the booster's half (angles a0 .. a1:
 * the maximum's sector of split_sp3, the charge's of split_sp2, their needles) and the speed's half (b0 .. b1, the
 * sectors of the other kind: the mark and the speed); none of them mirrored */
static void splitDialDraw(float a0, float a1, float b0, float b1, float charge, float chargeMax, float fullA,
                          float speed, float mark, float fullB, const float *rect, const float *uv)
{
    float ang[4];
    r2dSprite(rect, s_texSplit[0], 0xffffffffu, 4, uv);
    splitDialAngles(a0, a1, b0, b1, charge, chargeMax, fullA, speed, mark, fullB, ang);    /* (hudmath.c) */
    dialSector(s_texSplit[2], rect, ang[0], 0, 0, 1);
    dialSector(s_texSplit[1], rect, ang[1], 0, 0, 1);
    dialNeedle(s_texSplit[3], rect, s_splitNeedleB, s_splitNeedleBUv, -6.0f, ang[0], 0);
    dialNeedle(s_texSplit[3], rect, s_splitNeedleA, s_splitNeedleAUv, 4.0f, ang[1], 0);
    dialSector(s_texSplit[2], rect, ang[2], 1, 0, 0);
    dialSector(s_texSplit[1], rect, ang[3], 1, 0, 0);
    dialNeedle(s_texSplit[3], rect, s_splitNeedleB, s_splitNeedleBUv, -6.0f, ang[2], 0);
    dialNeedle(s_texSplit[3], rect, s_splitNeedleA, s_splitNeedleAUv, 4.0f, ang[3], 0);
}

/* @ 0x4b3400  the split dial's numbers: a rule across its upper half (70 pixels in from both sides), the booster's
 * charge over it and the speed under it (cock_num), their units beside them (Smash26) */
static void splitDialNumbers(const float *rect, unsigned color, float charge, const char *boostUnit, float speed,
                             const char *speedUnit)
{
    float a[4], b[4], px[4];
    char text[0x100];
    a[1] = rect[1];
    /* (the pixel offsets times the modern UiScale, 1 = the original; the x offset of the charge's box is in screen
     * heights in the original too) */
    a[0] = (float)(PX(70.0f) / (double)(float)g_screenW + rect[0]);
    a[2] = (float)(rect[2] - PX(70.0f) / (double)(float)g_screenW);
    a[3] = (rect[3] - a[1]) * 0.5f + a[1];
    gmrRule(a, color, 2, 0x400000);
    b[1] = a[1];
    b[0] = a[0];
    b[3] = a[3];
    b[2] = (float)(PX(3.0f) / (double)(float)g_screenH + (a[2] - a[0]) * 0.5f + a[0]);
    r2dToScreen(b, px);
    sprintf(text, "%i", (int)charge);
    fontDrawTextF(g_fontCockpit, text, px, 0x220000, color);
    b[3] = rect[3];
    b[1] = (float)(PX(9.0f) / (double)(float)g_screenH + a[3]);
    r2dToScreen(b, px);
    sprintf(text, "%i", (int)speed);
    fontDrawTextF(g_fontCockpit, text, px, 0x20000, color);
    b[1] = a[1];
    b[2] = a[2];
    b[0] = (float)(PX(2.0f) / (double)(float)g_screenW + (a[2] - a[0]) * 0.5f + a[0]);
    b[3] = (float)(a[3] - PX(3.0f) / (double)(float)g_screenH);
    r2dToScreen(b, px);
    fontDrawTextF(g_fontSmash26, boostUnit, px, 0x200001, color);
    b[3] = rect[3];
    b[1] = (float)(PX(9.0f) / (double)(float)g_screenH + a[3]);
    r2dToScreen(b, px);
    fontDrawTextF(g_fontSmash26, speedUnit, px, 1, color);
}

/* @ 0x4b1720 message 0x16, modes 9 / 10  the views' dials: 255 x 255 pixels at the view's shift from the left
 * edge, its bottom at the half's bottom (the mirrored face 0x56db18) */
static void splitDialsDraw(void)
{
    static const float uv[4] = {1.0f, 0.0f, 0.0f, 1.0f};       /* 0x56db18 */
    char kmh[0x40], boost[0x40];
    float r[4];
    int v;
    for (v = 0; v < 2; v++) {
        r[0] = s_splitShift[v][0];
        r[2] = (float)(PX(255.0f) / (double)(float)g_screenW + s_splitShift[v][0]);   /* (modern: x UiScale) */
        r[3] = s_splitShift[v][1] + (v ? 1.0f : 0.5f);
        r[1] = (float)(r[3] - PX(255.0f) / (double)(float)g_screenH);
        splitDialDraw(s_splitAng[0], s_splitAng[1], s_splitAng[2], s_splitAng[3], s_splitCharge[v],
                      s_splitChargeMax[v], 100.0f, s_splitSpeed[v], s_splitMark[v], 50.0f, r, uv);
        kmh[0] = boost[0] = 0;
        crsGetString(NULL, 0xa3ad, kmh, sizeof(kmh));       /* "km/h" */
        crsGetString(NULL, 0xa3ae, boost, sizeof(boost));   /* "boost" */
        splitDialNumbers(r, 0xefffffffu, s_splitCharge[v], boost, s_splitSpeed[v], kmh);
    }
}

/* @ 0x4b1720 */
static int dialsProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    static const float s_full[4] = {0.0f, 0.0f, 1.0f, 1.0f};      /* 0x564830 */
    float boost[4], speed[4];
    int res = 0, mode;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        gmpSetRect(self, s_full);
        gmpSetColor(self, 0xffffffffu);
        dialsSettings();                /* (the original reads them at 0x85 only; rebuild: also here) */
        return 1;
    case GMP_RENDER_ITEM:
        if (luaFxHudHidden())           /* (modern Lua rc.hud(false)) */
            return 1;
        mode = gsGetMode();
        if (mode == 9 || mode == 10) {  /* the split screen's dials (0x4b3210 / 0x4b3400) */
            if (splitDialsTextures())
                splitDialsDraw();
            return 1;
        }
        if (!dialsTextures())
            return 1;
        boost[0] = s_dialBoostRect[0] - s_dialShift[0];
        boost[2] = s_dialBoostRect[2] - s_dialShift[0];
        boost[1] = s_dialShift[1] + s_dialBoostRect[1];
        boost[3] = s_dialShift[1] + s_dialBoostRect[3];
        speed[0] = s_dialSpeedRect[0] + s_dialShift[0];
        speed[2] = s_dialShift[0] + s_dialSpeedRect[2];
        speed[1] = s_dialShift[1] + s_dialSpeedRect[1];
        speed[3] = s_dialSpeedRect[3] + s_dialShift[1];
        /* modern, HudScale: the boost dial about the bottom left corner, the speed dial about the bottom right
         * one, the overtaking signs about the bottom edge's middle (the 3D arrow's anchor) */
        hudScaleBegin(0.0f, 1.0f);          /* (modern Lua rc.hudParts{boost = false, speedo = false}) */
        if (!hudPartHidden(HUDP_BOOST))
            dialDraw(s_dialAngMin, s_dialAngMax, s_dialCharge, s_dialChargeMax, 100.0f, boost, s_dialUv, 1);
        hudScaleBegin(1.0f, 1.0f);
        if (!hudPartHidden(HUDP_SPEEDO)) {
            dialDraw(s_dialAngMin, s_dialAngMax, s_dialSpeed, s_dialMark, 50.0f, speed, s_dialUvMirror, 0);
            dialNumber(speed, s_dialSpeed, 0xefffffffu, 0xa3ad);    /* "km/h" */
        }
        hudScaleBegin(0.0f, 1.0f);
        if (!hudPartHidden(HUDP_BOOST))
            dialNumber(boost, s_dialCharge, 0xefffffffu, 0xa3ae);   /* "boost" */
        hudScaleEnd();
        if (cockpitSwitch("DirectArrow") && s_texOvertake) {
            /* (modern VR: the brackets with the 3D arrow into the HUD's band under the screen; vr.h) */
            float drop = d8VrWorld() ? VR_HUD_BAND : 0.0f, posL[2], posR[2];
            posL[0] = s_overPos[0][0], posL[1] = s_overPos[0][1] + drop;
            posR[0] = s_overPos[1][0], posR[1] = s_overPos[1][1] + drop;
            hudScaleBegin(0.5f, 1.0f + drop);
            overtakeDraw(s_overStrength[0], s_overFlags & 1, s_overAng[0], s_overAng[1], 0.0f, 1.0f, posL,
                         s_overUvBracket, s_overUvPointer, 1);
            overtakeDraw(s_overStrength[1], s_overFlags & 2, s_overAng[0], s_overAng[1], 0.0f, 1.0f, posR,
                         s_overUvBracket, s_overUvPointer, 0);
            hudScaleEnd();
        }
        if (!s_dialLogged) {            /* rebuild only */
            s_dialLogged = 1;
            logLevel(5, "COCKPIT: gauges drawn: speed %.1f km/h (mark %.0f), boost %.1f of %.0f\n", s_dialSpeed,
                     s_dialMark, s_dialCharge, s_dialChargeMax);
        }
        return 1;
    case GMP_INIT_MAP:
        s_dialLogged = 0;
        dialsTextures();
        return 1;
    case GMP_TERM_MAP:
        s_texDial = s_texSector = s_texNeedle = NULL;
        memset(s_texSplit, 0, sizeof(s_texSplit));
        s_texOvertake = NULL;           /* (rebuild: looked up again with the others) */
        s_overFlags = 0;
        return 1;
    case GMP_INIT:
        s_dialSpeed = s_dialMark = s_dialCharge = s_dialChargeMax = 0.0f;
        return 1;
    case 0x85:
        dialsSettings();
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* the '&CCK' 0x2715 part of 0x4a5f60 */
int dialsCreate(void)
{
    g_dials = gmpCreateAddress(GMR_CCK, 0x2715, 2, dialsProc, NULL, 99);
    return g_dials != NULL;
}

void dialsDestroy(void)
{
    if (gmpFindAddress(GMR_CCK, 0x2715))
        gmpDestroyAddress(GMR_CCK, 0x2715);
    g_dials = NULL;
}
