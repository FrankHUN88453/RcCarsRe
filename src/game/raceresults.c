/* The race's results screen: the page 0x4c45f0 on the dialog procedure 0x4de690, pushed by the finish script's
 * `ShowTable` (0x4e1d90 case 30: 0x43fa50(0x4de690, 0x4c45f0, 0, -1); `LevelFinish` = "3 ShowTable": 3 s after
 * the player's car finished, 0x4a5210), its widgets 0x4c5090, its layout from Settings\dlgFINISH (0x4c5c50), the
 * table feed (0x4c48a0 -> 0x4c48e0, every frame from the race's frame 0x4ea440: the rows follow the race - a racer
 * still driving shows its running time and moves up as it finishes) and the table widget `&TBL` (0x4bc200 ..
 * 0x4bd290, its draw 0x4bcd70). Read from the disassembly / decompile of 0x4c45f0, 0x4c5090, 0x4c5c50, 0x4c48e0,
 * 0x4c5600, 0x4c5af0, 0x4bcd70, 0x4bd290 and the table setters.
 *
 * The page (over the running race: flags 0, the race stays drawn below it):
 *  - the screen dimmed (0x471490 0x7f000020), the panel 0x56ece8 in the `messagebox` frame (0x4acc30 kind 0) in
 *    the page's colour; the page fades in in 0.5 s (and its widgets with 0x26f);
 *  - the table 0x170e: 7 columns (face, name, place, race time, gap, best lap, average speed); the header row
 *    "Player" (0xa154) | "" | "Place" 0xa155 | "Time" 0xa156 | "Gap" 0xa157 | "Best lap" 0xa158 | "Av. speed" 0xa159
 *    in Smash26, a rule under the header (flag 0x100000) and one under the table (0x400000), an arrow mark at every
 *    row (flags2 1: red for the player's row, grey for the others), the player's row white, the others 0xd0d0d0,
 *    the names underlined (cell flag 0x400000), the face picture in the first column (message 0x275 -> 0x4c5af0);
 *  - the buttons 0x170c (0x2714, the message box's button look 0) and 0x170d (0x2753, look 1) of `&MBB`; in the
 *    championship (mode 5) the second one cannot be chosen (0x43f5a0);
 *  - the championship's parts (made in every mode, filled in mode 5 by 0x4c48e0, bonusFeed): the bonus table 0x170f
 *    ("Hit bonus (%i hits):" / "Gap bonus (%i sec):" with their points), "Max bonus allowed" 0x1710, the score line
 *    0x1711 .. 0x1713 ("Race score:", the prize + the bonus in the cockpit font, "$/points") and "Prize cash" /
 *    "No prize money" 0x1714; places from dlgFINISH (staticBonusGained, staticBonusGainedCash, tableBonus,
 *    staticBonusCash, tableBonusWidth0 .. 4; 0x1710 keeps its own);
 *  - the first button and the back action (Esc) fade the page out in 0.5 s, then 0x26b: the page goes and the
 *    level is unloaded (0x48c5e0(3), the menus come back); the second button fades out, then 0x26d: the page goes
 *    and the race reset 0x27e is broadcast (sorted, 0x20): RACE (0x4e9e50 the records, the script `RaceAgain`:
 *    3, 2, 1, GO), the cars (0x4fcbd0: back to the start), the HUD, the chat and the level objects.
 *
 * The profile: 0x4c57c0 at 0x26b (the track's best race, the play time, the race count, the distance, in the
 * championship the prize, the place and the champion flag; saved) and 0x4c5660 at every lap the player closes (the
 * best lap) - resultsRecordProfile / resultsLapRecord below. The rebuild saves only into <exe dir>\Saves\Players
 * (plrSave); the game's Players\*.scp are never written.
 * The page runs on the race screens' dialog procedure 0x4de690 (gmrdlg.c gmrRaceDialogProc) with 0x4c45f0 as its
 * handler: the handler's GMP_RENDER dims (0x7f000020), draws the panel and sends 0x265 (the table draws), then
 * 0x4de690 dims once more (0x5f000000) and sends 0x265 again (the table is drawn twice, as in the original) and
 * the engine's procedure 0x48eae0 -> 0x43fc70 sends GMP_RENDER_ITEM, which draws the `&MBB` buttons.
 * Interim:
 *  - the table widget `&TBL` (GMR_Table 0x4bbd80) is a gmp object of its own class here, but only its parts used
 *    by this page: one table (the class keeps its rows in this file, the original 0x30 bytes per widget), no
 *    mouse / keyboard (0x69 .. 0x7a, 0x8c, 0x274: the results table is not selectable), no scroll bar
 *    (0x4bc360); the face cell is drawn directly (the original sends 0x275 to the page, which calls 0x4c5af0);
 *  - the network's page 0x4cc770 (modes 7 / 8: its table 0x16ab fed by 0x4ccc40, the buttons 0x16a8 / 0x16aa /
 *    0x16a9, Settings\dlgMULTI_FINISH) is not rebuilt as a page of its own: its chat box 0x16ac and line 0x16ad
 *    (resultsNetChat) and its camera icons (faceDraw) are put on this page;
 *  - test aid (rebuild only, default off): RCCARSRE_RESULTS=<s> shows the page <s> seconds after GO without the
 *    race being finished (racelogic.c), RCCARSRE_RESULTS_RELOAD=1 then unloads and reloads every texture 2 s
 *    after the page came up (the device-reset path) to check that the faces survive it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gmnet.h"
#include "plat.h"
#include "chat.h"
#include "race.h"
#include "gm.h"
#include "gmp.h"
#include "rhw.h"
#include "tex.h"
#include "font.h"
#include "gamefont.h"
#include "gameinfo.h"
#include "gminput.h"
#include "gmrdlg.h"
#include "gmrwidget.h"
#include "gmr.h"
#include "settings.h"
#include "players.h"
#include "faces.h"
#include "netface.h"
#include "racers.h"
#include "racelogic.h"
#include "race.h"
#include "chat.h"
#include "champ.h"
#include "luamode.h"
#include "gmview.h"

#define COLS 7
#define ROWS 6

typedef struct TBLCELL {            /* 0x18 bytes: a cell of the table (0x4bc6d0 / 0x4bc7d0) */
    FONT *font;                     /* +0x00 */
    unsigned fontFlags;             /* +0x04 */
    unsigned color;                 /* +0x08 */
    unsigned flags;                 /* +0x0c 0x400000 a rule under the text, 0x100000 over it */
    char text[0x40];                /* +0x10 (a pointer to a copy) */
    int span;                       /* +0x14 bit 0: the text runs to the table's right edge (never set) */
} TBLCELL;

typedef struct TBLROW {             /* 0xc bytes: + 0 the cells, + 4 the height, + 8 the picture */
    TBLCELL cell[COLS];
    float height;
    TEXTURE *face;                  /* 0x4bc9e0: the face texture (0x4e5cf0) */
    int netFace;                    /* (modern) a network player's: 1 the campaign's, 2 Steam's (square) */
    int cam;                        /* (modern) the camera icon: a player who can be watched, still racing */
} TBLROW;

static TBLROW s_head;               /* table + 0x14 the header row (0x4bc670), + 0x18 its height */
static TBLROW s_rows[ROWS];         /* table + 0x10 */
static int s_nRows;                 /* table + 0x0c */
static int s_selected = -1;         /* table + 0x20 (0x4bc9a0): the player's row */
static float s_width[COLS] = {0.07f, 0.23f, 0.15f, 0.15f, 0.15f, 0.15f, 0.1f};  /* + 0x08 (0x4c5090's table) */
static float s_itemHeight = 0.14f;  /* 0x56ecf8 */
static float s_mordaShift;          /* 0x14a48e8 tableMordaShift */
static float s_panel[4] = {0.1f, 0.1f, 0.9f, 0.9f};    /* 0x56ece8 */
static const unsigned s_tblFlags = 0x500000;           /* + 0x28 (0x4bc200): the header's rule, the bottom rule */
static const int s_tblFlags2 = 1;                      /* + 0x2c: the rows' arrow marks */
static GMPGROUP *s_screen;          /* the page */
static GMPADDR *s_table;            /* 0x14a47d0 the table widget 0x170e (`&TBL`); the feed fills it while it is
                                     * there */
static int s_on;                    /* the table widget exists (0x14a47d0 != 0) */
static float s_reloadTime = -1.0f;  /* (rebuild only: the test aid RCCARSRE_RESULTS_RELOAD) */
static float s_againAid = -1.0f;    /* (rebuild only: the test aid RCCARSRE_RACEAGAIN) */
/* the network's spectating (0x4cc770's table 0x16ab, 0x4ccc40 / 0x4cda00 / 0x4cd5a0; 2026-12-07, players: "need
 * spectator buttons near every player as the original screen does"): every row's car (the row's data, the car's
 * object), the car the camera was sent to by a click (0x14a4de8) and the camera icon (0x4ad1e0: skin_ik_vse) */
static GMPADDR *s_rowObj[ROWS];
static GMPADDR *s_watched;
static int s_netRows;               /* the rows show the camera icon (modes 7 / 8) */

static const float s_full[4] = {0.0f, 0.0f, 1.0f, 1.0f};               /* 0x564830 */
static int s_bonus;                 /* 0x14a48e4 the championship's bonus money (0 at the page's start; the mode-5
                                     * branch of 0x4c48e0 sets it every frame: champBonus) */
static GMPADDR *s_table2;           /* 0x14a47cc the bonus table 0x170f (hits / gap bonus) */
static GMPADDR *s_sCash;            /* 0x14a47d4 0x1714 "Prize cash: <money>" / "No prize money" */
static GMPADDR *s_sLabel;           /* 0x14a47d8 0x1711 "Race score:" */
static GMPADDR *s_sScore;           /* 0x14a47dc 0x1712 the race score */
static GMPADDR *s_sCur;             /* 0x14a47e0 0x1713 "$/points" */
static GMPADDR *s_sMax;             /* 0x14a43b0 0x1710 "Max bonus allowed: <money>" */
static char s_txtLabel[0x100];      /* 0x14a44cc */
static char s_txtScore[0x100];      /* 0x14a45cc */
static char s_txtCur[0x100];        /* 0x14a46cc */
int g_champion;                     /* 0x14a43c8 the championship won (1st on track 9): 0x4e0930 opens 0x4c14b0 */

/* ---- the profile's records (0x4c5660, 0x4c57c0); saved by plrSave = 0x4e7fe0 into Saves\Players only ---- */

/* @ 0x4c5660  a lap closed by the player's car (0x4eb4aa): player 0's best lap of the race (racer record + 0x2c)
 * against the profile's best lap of the track (PLAYERTRACK + 0x000); a better one is kept with the car, its parts
 * and the date, and the chat line 0x4e84 ("%s set new lap record %s" for the player's own car). Not in the demo race
 * (0x149a710 & 0x200) and not in the modes 0, 6, 9, 10. Not saved here (0x4c57c0 saves). */
int resultsLapRecord(void)
{
    PLAYER *p;
    RACECAR *car;
    const RACERREC *rec;
    SYSTEMTIME st;
    char text[0x40];
    int track;
    switch (gsGetMode()) {
    case 1: case 2: case 3: case 4: case 5: case 7: case 8:
        break;
    default:
        return 1;
    }
    if (g_gameFlags & 0x200)
        return 1;
    if (!(p = plrGetCurrent()) || !(car = racersPlayerCar(0)) || !(rec = raceFindRacer(car)))
        return 0;
    track = gsGetTrack();
    if (track < 0 || track >= 10)               /* (the original indexes without a check) */
        return 1;
    platLocalTime((PLATTIME *)&st);
    if (champLapRecord(p, track, gsGetCar(), rec->bestLap, &st)) {      /* champmath.c */
        if (chatGate(car->type, 0, 1))
            chatLine(1, 0x4e84, car->name, timeFormat(p->tracks[track].best.time, text, 3));
        logLevel(5, "RACE: the profile's lap record on track %i: %.2f s (0x4c5660)\n", track,
                 p->tracks[track].best.time);
    }
    return 1;
}

/* @ 0x4c57c0  the results page closed after a race (0x4c476d): player 0's race time against the profile's best race
 * of this lap count (PLAYERTRACK + 0x58 + laps * 0x2c, chat line 0x4e85), the track's total time, the play time
 * (+ the race time too), the race count, the way driven (the car's odometer, also the profile's total); in
 * the championship (mode 5) the prize of places 1 .. 3 (championship.ini Place1 .. 3 + the bonus 0x14a48e4) onto the
 * cash and the score, the track's best place, the best prize (PLAYERTRACK + 0x2c: the prize as a float, 2e6 none),
 * and a win on track 9 makes the champion (0x14a43c8). Then the profile is saved (Saves\Players only).
 * Kept quirk: the best race's parts are copied from the car the track's best lap was set with (+0x168, 0x4c5888), not
 * from the car just raced. The legacy profile has only races[0..19], so a 20 .. 99-lap race has no per-count best-time
 * slot; its totals, play time, race count, distance and any applicable prize are still recorded. */
void resultsRecordProfile(void)
{
    PLAYER *p;
    RACECAR *car;
    RACERREC rec;
    const RACERREC *r;
    SYSTEMTIME st;
    char text[0x40];
    int track, laps, prize = 0, prizes[3] = {0, 0, 0}, res;
    if ((g_gameFlags & 0x200) || !(p = plrGetCurrent()) || !(car = racersPlayerCar(0)) || !(r = raceFindRacer(car)))
        return;
    rec = *r;                                   /* 0x4ea310: a copy of the record */
    track = gsGetTrack();
    laps = gsGetLaps();
    if (track < 0 || track >= 10 || laps < 0 || laps > 99) {
        logLevel(2, "RACE: profile: track %i / %i laps not recorded (0x4c57c0)\n", track, laps);
        return;
    }
    platLocalTime((PLATTIME *)&st);
    if (gsGetMode() == 5 && rec.place >= 0 && rec.place < 3)
        trackCosts(track, NULL, NULL, prizes);  /* 0x4a9090 (Place1 .. 3) */
    res = champRaceRecord(p, track, laps, gsGetMode(), gsGetCar(), rec.raceTime, rec.place, car->odometer, s_bonus,
                          prizes, &st, &prize);                         /* champmath.c */
    if ((res & 1) && chatGate(car->type, 0, 1))
        chatLine(1, 0x4e85, car->name, timeFormat(rec.raceTime, text, 3));
    if (res & 2)
        g_champion = 1;
    logLevel(5, "RACE: profile: track %i race %.2f s, place %i, prize %i, cash %i, score %i (0x4c57c0)\n", track,
             rec.raceTime, rec.place, prize, p->points, p->score);
    plrSave(p);
}

/* ---- the table's setters (0x4bc5a0, 0x4bc6d0, 0x4bc7d0) ---- */

static void cellSet(TBLCELL *c, FONT *font, unsigned fontFlags, unsigned color, unsigned flags, const char *text)
{
    c->font = font;
    c->fontFlags = fontFlags;
    c->color = color;
    c->flags = flags;
    lstrcpynA(c->text, text, sizeof(c->text));
}

/* the GMPA_VISIBLE bit set / cleared in place (0x4c4c0b / 0x4c502d: or / and [addr + 0xc], 4 after the magic check) */
static void showRaw(GMPADDR *a, int on)
{
    if (a && a->magic == GMP_MAGIC) {
        if (on)
            a->flags |= GMPA_VISIBLE;
        else
            a->flags &= ~GMPA_VISIBLE;
    }
}

/* a text's width and its font's line height in the font's pixels at the original's scale 1 (the rebuild's fonts carry
 * UiScale in FONT.scale - 0 with UiScale=auto, font.c fscale - the original's are always 1.0) */
static int origWidth(FONT *f, const char *s, int *lineH)
{
    float keep;
    int w;
    if (!f) {
        *lineH = 0;
        return 0;
    }
    keep = f->scale;
    f->scale = 1.0f;
    w = fontTextWidth(f, s, 1);
    *lineH = fontLineHeight(f);
    f->scale = keep;
    return w;
}

/* @ 0x4c4bd7  0x4c48e0's championship part (mode 5), every frame: with the player 1st .. 3rd and a racer behind,
 * the bonus table shows "Hit bonus (%i hits):" with 5 points a hit and "Gap bonus (%i sec):" with 5 points a second
 * to the next racer, "Max bonus allowed: <Place3>", "Prize cash: <the place's prize>", "Race score: <prize + bonus>
 * $/points" centred (champBonusRects), and the bonus (at most Place3) goes to 0x14a48e4 (champBonus); else the table
 * is hidden, the score line empty and "No prize money" (0xa168). */
static void bonusFeed(int n, const RACERREC *tab, int me)
{
    const RACECAR *player = racersPlayerCar(0);
    CHAMPBONUS b;
    char cash[0x20], maxText[0x20];
    float r[3][4];
    int prizes[3] = {0, 0, 0}, currency = 0, w[3], h[3], i;
    GMPADDR *st[3];
    if (!s_table2 || !s_sCash)
        return;
    if (me < 0 || me >= 3 || me >= n - 1 || !tab[me + 1].car) {
        showRaw(s_table2, 0);
        gmrStaticSetText(s_sLabel, (UINT_PTR)"");
        gmrStaticSetText(s_sScore, (UINT_PTR)"");
        gmrStaticSetText(s_sCur, (UINT_PTR)"");
        gmrStaticSetText(s_sCash, 0xa168);
        return;
    }
    showRaw(s_table2, 1);
    trackCosts(gsGetTrack(), NULL, NULL, prizes);               /* 0x4a9090 (the original: twice) */
    moneyText((float)prizes[me], cash, sizeof(cash));
    champBonus(tab[me].raceTime, tab[me + 1].raceTime, (float)racersHitCount(player), prizes[me], prizes[2], &b);
    moneyText((float)prizes[2], maxText, sizeof(maxText));
    gmrStaticSetText(s_sMax, 0xa166, maxText);
    gmrTableSetCell(s_table2, 0, 0, g_fontSmash20, 0x200001, 0xffffffu, 0x400000, 0xa162, b.hits);
    gmrTableSetCell(s_table2, 0, 1, g_fontSmash20, 0x210001, 0xffffffu, 0, (UINT_PTR)"%i", b.hitPts);
    gmrTableSetCell(s_table2, 0, 3, g_fontSmash20, 0x200001, 0xffffffu, 0x400000, 0xa164, b.gap);
    gmrTableSetCell(s_table2, 0, 4, g_fontSmash20, 0x210001, 0xffffffu, 0, (UINT_PTR)"%i", b.gapPts);
    gmrTableSelect(s_table2, 1);
    sprintf(s_txtLabel, "%s:", crsConvertPtr(0xa15d));
    gmrStaticSetText(s_sLabel, (UINT_PTR)"%s", s_txtLabel);
    sprintf(s_txtScore, "%i", b.score);
    gmrStaticSetText(s_sScore, (UINT_PTR)"%s", s_txtScore);
    cfgGetInt(NULL, "Currency", &currency);                     /* 0x404770(0, 0, "Currency") */
    if (currency == 0)
        sprintf(s_txtCur, "$/%s", crsConvertPtr(0xa1bc));
    else if (currency == 1)
        sprintf(s_txtCur, "\x88/%s", crsConvertPtr(0xa1bc));   /* 0x56edf8 */
    else
        sprintf(s_txtCur, "%s", crsConvertPtr(0xa1bc));
    gmrStaticSetText(s_sCur, (UINT_PTR)"%s", s_txtCur);
    /* the line centred: the texts' widths in the fonts' pixels (0x46fe80 / 0x46fd60) taken as 640 x 480 units
     * (champBonusRects). Modern (UiScale): measured at the fonts' scale 1, the original's (with UiScale 2 the
     * doubled widths pushed the label and the currency far out and the score's line onto the buttons) */
    w[0] = origWidth(g_fontSmash26, s_txtLabel, &h[0]);
    w[1] = origWidth(g_fontCockpit, s_txtScore, &h[1]);
    w[2] = origWidth(g_fontSmash20, s_txtCur, &h[2]);
    st[0] = s_sLabel, st[1] = s_sScore, st[2] = s_sCur;
    for (i = 0; i < 3; i++)
        gmpGetRect(st[i], r[i]);
    champBonusRects(w, h, r);
    for (i = 0; i < 3; i++)
        gmpSetRect(st[i], r[i]);
    gmrStaticSetText(s_sCash, (UINT_PTR)"%s: %s", crsConvertPtr(0xa15c), cash);
    s_bonus = b.bonus;
}

/* rebuild only (modern game modes, src\modern\luamode.c; not in the original): the rows of rc.mode.finish's
 * results in their order: the face, the name, the place and the mode's text (in the time column, widened over the
 * gap / best lap / speed columns); the header's time column shows the mode's title. 0: no mode
 * results (the race's own rows). */
static int modeFeed(void)
{
    const MODERESULT *res;
    const char *title;
    const RACECAR *player = racersPlayerCar(0);
    char text[0x40];
    int n = modeResults(&res, &title), i;
    if (n <= 0)
        return 0;
    if (n > ROWS)
        n = ROWS;
    if (s_width[4] > 0.0f || s_width[5] > 0.0f || s_width[6] > 0.0f) {    /* (the layout's widths: the text over
                                                                         * the last four columns) */
        s_width[3] += s_width[4] + s_width[5] + s_width[6];
        s_width[4] = s_width[5] = s_width[6] = 0.0f;
    }
    s_nRows = 0;
    for (i = 0; i < n; i++) {
        TBLROW *r = &s_rows[s_nRows];
        const RACECAR *car = racersCar(res[i].car);
        if (!car)
            continue;
        memset(r, 0, sizeof(*r));
        r->height = s_itemHeight;
        r->face = faceTexture(car->face);
        if (gsGetMode() == 7 || gsGetMode() == 8) {     /* (a network race of a mod's mode: the players' pictures) */
            int steam = 0;
            TEXTURE *t = netFaceTexture(car->index, &steam);
            if (t)
                r->face = t, r->netFace = 1 + steam;
        }
        cellSet(&r->cell[1], g_fontSmash20, 0x100001, 0xffffffffu, 0x400000, car->name ? car->name : "");
        sprintf(text, "%i", res[i].place);
        cellSet(&r->cell[2], g_fontSmash20, 0x110001, 0xffffffffu, 0, text);
        cellSet(&r->cell[3], g_fontSmash20, 0x100001, 0xffffffffu, 0, res[i].text);
        if (car == player)
            s_selected = s_nRows;
        s_nRows++;
    }
    if (title && title[0])
        cellSet(&s_head.cell[3], g_fontSmash26, 0x200001, 0xffffffu, 0, title);
    return 1;
}

/* @ 0x4c48a0 -> 0x4c48e0 (the network's modes 7 / 8: 0x4ccc40)  the rows from the racers in the table's order
 * (their places); nothing while the page is not up */
void resultsFeed(int n, const RACERREC *tab)
{
    const RACECAR *player = racersPlayerCar(0);
    char text[0x100], unit[0x40];
    int i, me = -1, mode = gsGetMode();
    if (!s_on)
        return;
    if (modeFeed())                     /* (modern game modes: rc.mode.finish's rows) */
        return;
    if (n > ROWS)
        n = ROWS;
    while (s_nRows < n) {                       /* 0x4bc5a0(table, 0x56ecf8, 0) */
        memset(&s_rows[s_nRows], 0, sizeof(TBLROW));
        s_rows[s_nRows].height = s_itemHeight;
        s_nRows++;
    }
    unit[0] = 0;
    crsGetString(NULL, 0xa15b, unit, sizeof(unit));     /* "km/h" */
    for (i = 0; i < n; i++) {
        TBLROW *r = &s_rows[i];
        const RACECAR *car = tab[i].car;
        float best = tab[i].bestLap;
        if (!car)
            break;
        r->face = faceTexture(car->face);       /* 0x4bc9e0(table, i, 0x4e5cf0(controller + 0x30)) */
        s_rowObj[i] = car->obj;
        if (mode == 7 || mode == 8)             /* 0x4ccc40: the row's data is the car (+ 0xf4), the first column
                                                 * the camera icon (0x275 -> 0x4cd5a0) */
        {   /* (modern, 2026-12-29, the user: everyone's Steam picture; the icon goes to its corner) */
            int steam = 0;
            r->face = netFaceTexture(car->index, &steam);
            r->netFace = r->face ? 1 + steam : 0;
            /* (the user, 2026-12-29: the icon only where there is something to watch; the row's click stays) */
            r->cam = car != player && tab[i].state != 2;
        }
        cellSet(&r->cell[1], g_fontSmash20, 0x100001, 0xffffffffu, 0x400000, car->name ? car->name : "");
        sprintf(text, "%i", i + 1);
        cellSet(&r->cell[2], g_fontSmash20, 0x110001, 0xffffffffu, 0, text);
        if (!(0.0f <= best))
            best = 0.0f;
        else if (599.99f < best)
            best = 599.99f;
        timeFormat(tab[i].raceTime, text, 3);
        cellSet(&r->cell[3], g_fontSmash20, 0x110001, 0xffffffffu, 0, text);
        timeFormat(best, text, 3);
        cellSet(&r->cell[5], g_fontSmash20, 0x110001, 0xffffffffu, 0, text);
        sprintf(text, "%3.2f %s", (double)(tab[i].avgSpeed * 3.6f), unit);     /* 0x50bab0 */
        cellSet(&r->cell[6], g_fontSmash20, 0x110001, 0xffffffffu, 0, text);
        if (car == player) {                    /* 0x4bc9a0(table, i) */
            s_selected = i;
            me = i;
        }
    }
    for (i = 0; i < n && tab[i].car; i++) {     /* the gap to the player: "---" in the player's row, else +- */
        if (i == me || me < 0) {                /* (me < 0: the original reads before the table; rebuild: "---") */
            text[0] = 0;
            crsGetString(NULL, 0xa15a, text, sizeof(text));
        } else {
            float pt = tab[me].raceTime;
            text[0] = tab[i].raceTime <= pt ? '-' : '+';
            timeFormat(fabsf(tab[i].raceTime - pt), text + 1, 3);
        }
        cellSet(&s_rows[i].cell[4], g_fontSmash20, 0x110001, 0xffffffffu, 0, text);
    }
    s_netRows = mode == 7 || mode == 8;
    if (s_netRows && s_watched)                 /* 0x4ccc40's end: the row of the watched car (0x4bc8b0) selected */
        for (i = 0; i < n && tab[i].car; i++)
            if (s_rowObj[i] == s_watched)
                s_selected = i;
    if (gsGetMode() == 5)
        bonusFeed(n, tab, me);
}

/* ---- the table's draw (0x4bcd70) ---- */

/* @ 0x4c5af0  (the page's message 0x275 for a cell without text) the face picture in the first column: the
 * cell less tableMordaShift on the right, at most 0.5948276 of its height wide and 1.6811594 of that high,
 * centred; the picture's top 0.6171875 (the face; the rest of the 128 x 256 picture is not shown) */
static void faceDraw(TEXTURE *face, int col, const float *cell, unsigned alpha)
{
    static const float uv[4] = {0.0f, 0.0f, 1.0f, 0.6171875f};
    float r[4], x1, w, h, cy;
    int mode = gsGetMode();
    if (mode == 9 || mode == 10 || col != 0 || !face)
        return;
    x1 = cell[2] - s_mordaShift;
    w = x1 - cell[0];
    h = cell[3] - cell[1];
    if (h * 0.5948276f <= w)
        w = h * 0.5948276f;
    if (w * 1.6811594f <= h)
        h = w * 1.6811594f;
    r[2] = (x1 + cell[0] + w) * 0.5f;
    cy = (h + cell[1] + cell[3]) * 0.5f;
    r[3] = cy;
    r[0] = r[2] - w;
    r[1] = cy - h;
    r2dSprite(r, face, alpha | 0xffffffu, 4, uv);
}

/* @ 0x4cd5a0  (the network page's 0x275) the camera icon of skin_ik_vse (0x4ad1e0: u 0.0234375 .. 0.21875,
 * v 0.7734375 .. 0.96875), a square centred in the cell: the cell's smaller side in pixels, at most 0.05 of the
 * screen's width */
static void camIconDraw(const float *cell, unsigned alpha)
{
    static const float uv[4] = {0.0234375f, 0.7734375f, 0.21875f, 0.96875f};
    static TEXTURE *icon;
    float w = (cell[2] - cell[0]) * (float)g_screenW, h = (cell[3] - cell[1]) * (float)g_screenH, half, cx, cy, r[4];
    if (!icon && !(icon = texFind("skin_ik_vse")))
        return;
    half = (w < h ? w : h) * 0.5f;
    if (half > 0.05f * (float)g_screenW)
        half = 0.05f * (float)g_screenW;
    cx = (cell[0] + cell[2]) * 0.5f;
    cy = (cell[1] + cell[3]) * 0.5f;
    r[0] = cx - half / (float)g_screenW;
    r[2] = cx + half / (float)g_screenW;
    r[1] = cy - half / (float)g_screenH;
    r[3] = cy + half / (float)g_screenH;
    r2dSprite(r, icon, alpha | 0xffffffu, 4, uv);
}

/* (modern) a network player's picture (netface.c) in the first column, square on the screen when it is Steam's, else in the
 * faces' shape, with the camera icon small over its lower right corner; the row's click is the same */
static void netFaceDraw(const TBLROW *row, const float *cell, unsigned alpha)
{
    static const float uv[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    float w = (cell[2] - cell[0]) * (float)g_screenW, h = (cell[3] - cell[1]) * (float)g_screenH * 0.9f;
    float a = row->netFace == 2 ? 1.0f : 0.5948276f * (float)g_screenW / (float)g_screenH, r[4], c[4], cx, cy;
    if (h * a < w)
        w = h * a;
    else
        h = w / a;
    w *= 0.5f / (float)g_screenW, h *= 0.5f / (float)g_screenH;
    cx = (cell[0] + cell[2]) * 0.5f, cy = (cell[1] + cell[3]) * 0.5f;
    r[0] = cx - w, r[1] = cy - h, r[2] = cx + w, r[3] = cy + h;
    r2dSprite(r, row->face, alpha | 0xffffffu, 4, uv);
    if (!s_netRows || !row->cam)
        return;
    c[0] = cx + w * 0.3f, c[2] = cx + w * 1.3f, c[1] = cy + h * 0.1f, c[3] = cy + h * 1.1f;
    camIconDraw(c, alpha);
}

/* the row under a point (the rows' heights as tableDraw lays them out), -1 none */
static int tableRowAt(GMPADDR *self, const float *p)
{
    float wr[4], acc = 0.0f, y0, y1;
    int row;
    gmpGetRect(self, wr);
    y0 = wr[1];
    for (row = -1; row < s_nRows; row++) {
        const TBLROW *r = row < 0 ? &s_head : &s_rows[row];
        acc = (float)(acc + r->height);
        if (acc > 1.0f)
            break;
        y1 = (wr[3] - wr[1]) * acc + wr[1];
        if (row >= 0 && p[1] >= y0 && p[1] < y1 && p[0] >= wr[0] && p[0] <= wr[2])
            return row;
        y0 = y1;
    }
    return -1;
}

/* @ 0x4bcd70  the rows from the header down while their heights (fractions of the table's inner rectangle,
 * 0x4bd290: the left 6 % are the arrow marks') add up to at most 1, each cell at the columns' summed widths; the
 * selected row and the header in the cells' colour, the others in 0xd0d0d0; a cell's rule under its text sits at
 * the text's foot; a cell without text asks the page to draw it (0x275: the face) */
static void tableDraw(GMPADDR *self)
{
    const unsigned mask = (self->flags & GMPA_FOCUSED) ? 0xffffffu : 0xd0d0d0u;    /* d0d0d0 + 2f2f2f focused */
    unsigned alpha = gmpGetColor(self) & 0xff000000u;   /* the widget's own colour (0x43ebe0 >> 24) */
    float in[4], wr[4], acc = 0.0f, y0, rule[4];
    int row;
    gmpGetRect(self, wr);
    memcpy(in, wr, sizeof(in));
    in[0] = (in[2] - in[0]) * 0.06f + in[0];
    y0 = in[1];
    for (row = -1; row < s_nRows; row++) {
        const TBLROW *r = row < 0 ? &s_head : &s_rows[row];
        float colAcc = 0.0f, x0 = in[0], y1;
        int c;
        acc = (float)(acc + r->height);
        if (acc > 1.0f)
            break;
        y1 = (in[3] - in[1]) * acc + in[1];
        for (c = 0; c < COLS; c++) {
            const TBLCELL *cl = &r->cell[c];
            float x1, cell[4], px[4];
            unsigned col;
            colAcc = (float)(colAcc + s_width[c]);
            x1 = (in[2] - in[0]) * colAcc + in[0];
            cell[0] = x0, cell[1] = y0, cell[2] = x1, cell[3] = y1;
            if (!cl->font) {                    /* no text: 0x275 to the page */
                if (row >= 0 && c == 0 && r->netFace)
                    netFaceDraw(r, cell, alpha);
                else if (row >= 0 && s_netRows && c == 0)
                    r->cam ? camIconDraw(cell, alpha) : (void)0;    /* (the network's page: 0x4cd5a0) */
                else if (row >= 0)
                    faceDraw(r->face, c, cell, alpha);
                x0 = x1;
                continue;
            }
            col = cl->color & (row == s_selected || row < 0 ? 0xffffffu : mask);
            if (row >= 0) {
                if (cl->flags & 0x400000) {
                    memcpy(rule, cell, sizeof(rule));
                    if (!(cl->fontFlags & 0x200000))
                        rule[3] = rule[3] - ((y1 - y0) - (float)fontLineHeight(cl->font) / (float)g_screenH) * 0.5f;
                    rule[3] = rule[3] - 0.0055f;
                    gmrRule(rule, alpha | col, 2, 0x400000);
                }
                if (cl->flags & 0x100000) {
                    memcpy(rule, cell, sizeof(rule));
                    rule[1] = rule[1] + 0.0055f;
                    gmrRule(rule, alpha | col, 2, 0x100000);
                }
            } else
                col = mask;
            if (cl->span & 1)
                cell[2] = in[2];
            r2dToScreen(cell, px);
            fontDrawTextF(cl->font, cl->text, px, cl->fontFlags, (col & 0xffffffu) | alpha);
            x0 = x1;
        }
        if (row < 0) {
            if (s_tblFlags & 0x100000) {        /* the rule under the header */
                rule[0] = in[0], rule[1] = y0, rule[2] = in[2], rule[3] = y1 - 0.0055f;
                gmrRule(rule, (mask & 0xffffffu) | alpha, 2, 0x400000);
            }
        } else if (s_tblFlags2 & 1)             /* 0x4ac710: the row's mark, red for the selected row */
            gmrArrowMark(alpha | 0xffffffu, (wr[0] + in[0]) * 0.5f, (y0 + y1) * 0.5f + 0.006f,
                         row == s_selected, 0, 0);
        y0 = y1;
    }
    in[3] = in[3] - 0.0055f;
    if (s_tblFlags & 0x400000)                  /* the rule under the table */
        gmrRule(in, (mask & 0xffffffu) | alpha, 2, 0x400000);
}

/* the results page's table widget (gmrtable.c hands its messages here) */
int resultsTableOwns(GMPADDR *a)
{
    return a && a == s_table;
}

/* @ 0x4bbd80  GMR_Table (`&TBL`), the parts used by the results page (see the file header): created over the
 * whole screen in white; 0x265 draws it (0x4bcd70); 0x267 / 0x26f fade it in, 0x268 / 0x270 out (0.5 s). The
 * class procedure is gmrtable.c's; it calls this one for the results page's widget after its creation. */
int resultsTableProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0;
    (void)user;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:                    /* 0x4bbddb (the original: its 0x30-byte record as the user data) */
        gmpSetRect(self, s_full);
        gmpSetColor(self, 0xffffffffu);
        return 1;
    case GMP_DESTROY:                   /* 0x4bbe29 */
        if (s_table == self) {
            s_table = NULL;
            s_on = 0;
        }
        return 1;
    case GMP_TIMER:
    case GMP_SET_USERDATA:
    case GMP_SET_FOCUS:
    case GMP_SET_COLOR:
    case GMP_TIMER_CLASS:
    case GMP_INIT_APP:                  /* 0x69 .. 0x6e, 0x70, 0x72: 1 (jump tables 0x4bc1e8 / 0x4bc1d4) */
    case GMP_TERM_APP:
    case GMP_INIT_MAP:
    case GMP_TERM_MAP:
    case GMP_INIT:
    case GMP_TERM:
    case 0x70:
    case 0x72:
        return 1;
    case 0x73:                          /* (the network page: 0x4cda00, a click on a row sends the camera there) */
        if (s_netRows && self == s_table && param) {
            int row = tableRowAt(self, (const float *)param);
            if (row >= 0 && row < s_nRows && s_rowObj[row]) {
                s_watched = s_rowObj[row];
                viewSetOwner(viewGet(0), s_watched, NULL);
                s_selected = row;
                gmrPlaySound(1, self->nmb);
                logLevel(5, "RACE: network results: the camera watches row %i (%s)\n", row,
                         s_rows[row].cell[1].text);
            }
            return 1;
        }
        return 0;
    case 0x71:                          /* 0x4bbedc / 0x4bbe71 (0x73): the focus by mouse, only when selectable */
    case 0x74:                          /* (selectable: not rebuilt - the results table is created with flags 6) */
        return 1;
    case 0x265:                         /* 0x4bbf4d */
        tableDraw(self);
        return 1;
    case 0x267:                         /* 0x4bc17f */
    case 0x26f:
        gmpAnimColor(self, 3, 0, 0xff, 0.5f, 0, 1);
        return 1;
    case 0x268:                         /* 0x4bc15b */
    case 0x270:
        gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0, 1);
        return 1;
    }
    return 0;
}

/* ---- the page ---- */

/* @ 0x4c5c50  the layout of Settings\dlgFINISH: the panel (rectFrame, in 800 x 600 units), the widgets of the
 * table 0x56ed08 (tableFinish, buttonAbort; the bonus parts: not made), the second button beside the first with
 * its width, the header's and the rows' heights, the columns' widths (tableWidth0 .. 5, the last column takes the
 * rest when that is in 0 .. 1), the face's shift. 0 when a value is missing (the rest stays as it was). */
static int resultsLayout(GMPGROUP *g)
{
    float r[4], w, f;
    int v, i;
    GMPADDR *a, *b;
    char key[0x20];
    if (!setGetInt("dlgFINISH", "rectFrameX0", &v))
        return 0;
    r[0] = (float)v * 0.00125f;
    if (!setGetInt("dlgFINISH", "rectFrameY0", &v))
        return 0;
    r[1] = (float)v * 0.0016666667f;
    if (!setGetInt("dlgFINISH", "rectFrameSX", &v))
        return 0;
    r[2] = (float)v * 0.00125f + r[0];
    if (!setGetInt("dlgFINISH", "rectFrameSY", &v))
        return 0;
    r[3] = (float)v * 0.0016666667f + r[1];
    memcpy(s_panel, r, sizeof(r));
    {   /* the widgets of the table 0x56ed08 in its order ("none": not placed; 0x1713 takes 0x1711's key) */
        static const struct {
            int id;
            unsigned cls;
            const char *key;
        } map[8] = {{0x170e, GMR_TBL, "tableFinish"}, {0x170c, GMR_MBB, "buttonAbort"}, {0x170d, GMR_MBB, "none"},
                    {0x1711, GMR_STT, "staticBonusGained"}, {0x1712, GMR_STT, "staticBonusGainedCash"},
                    {0x1713, GMR_STT, "staticBonusGained"}, {0x170f, GMR_TBL, "tableBonus"},
                    {0x1714, GMR_STT, "staticBonusCash"}};
        for (i = 0; i < 8; i++) {
            if (!strcmp(map[i].key, "none"))
                continue;
            if (!(a = gmpGroupFind(g, map[i].cls, map[i].id)) || !gmrDialogLayout(a, "dlgFINISH", map[i].key))
                return 0;                       /* 0x4debe0 */
        }
    }
    a = gmpGroupFind(g, GMR_MBB, 0x170c);
    b = gmpGroupFind(g, GMR_MBB, 0x170d);
    gmpGetRect(a, r);
    w = r[2] - r[0];
    r[0] = r[2] + 0.01875f;
    r[2] = w + r[0];
    if (b)
        gmpSetRect(b, r);
    if (!setGetFloat("dlgFINISH", "tableHeaderHeight", &f) || !(0.0f <= f))
        return 0;
    s_head.height = f;
    if (!setGetFloat("dlgFINISH", "tableItemHeight", &s_itemHeight))
        return 0;
    if (s_nRows > 0 && 0.0f <= s_itemHeight)    /* 0x4bc500: every row */
        for (i = 0; i < s_nRows; i++)
            s_rows[i].height = s_itemHeight;
    {
        float wd[COLS], rest = 1.0f;
        for (i = 0; i < 6; i++) {
            sprintf(key, "tableWidth%i", i);
            if (!setGetFloat("dlgFINISH", key, &wd[i]))
                return 0;
            rest = rest - wd[i];
        }
        wd[6] = rest;
        if (!(0.0f <= rest && rest < 1.0f))
            return 0;
        memcpy(s_width, wd, sizeof(wd));        /* 0x4bc470 */
        rest = 1.0f;                            /* the bonus table: tableBonusWidth0 .. 4, the sixth the rest */
        for (i = 0; i < 5; i++) {
            sprintf(key, "tableBonusWidth%i", i);
            if (!setGetFloat("dlgFINISH", key, &wd[i]))
                return 0;
            rest = rest - wd[i];
        }
        wd[5] = rest;
        if (!(0.0f <= rest && rest < 1.0f))
            return 0;
        gmrTableSetWidths(s_table2, wd);
    }
    if (!setGetFloat("dlgFINISH", "tableMordaShift", &s_mordaShift))
        return 0;
    return 1;
}

#define RN_CHAT 0x16ac
#define RN_EDIT 0x16ad
static char s_netChatTitle[0x40];   /* 0x14a4c10 the line's "name>" title */

/* the network page's chat (0x4cc770's widgets made by 0x4ccf30, placed by 0x4cd730 from Settings\dlgMULTI_FINISH):
 * the box 0x16ac `&CHA` "chat" (0x4ad950: the priority Player\AutoChatPrior, Smash20 0x100001, 3 messages, 3 lines,
 * mode 0x10000, framed - the message box's panel around it, chat.c 0x4ae2e0) and the line 0x16ad `&EDT` "edit"
 * (title "name>" with the share 0.1, at most 0x40 characters, left-aligned; typed: 0x4cd310 below). Interim: they
 * are put on this page (dlgFINISH's table and buttons stay) instead of the network page 0x4cc770 with its own table
 * 0x16ab and the buttons 0x16a8 / 0x16aa / 0x16a9 (2026-11-21, a player's report: no chat at the race's end). */
static void resultsNetChat(GMPGROUP *g)
{
    GMPADDR *a;
    int prior = 1;
    if (gsGetMode() != 7 && gsGetMode() != 8)
        return;
    a = gmpGroupCreateMember(g, GMP_FOURCC('&', 'C', 'H', 'A'), RN_CHAT, 6);
    if (a) {
        static const float r[4] = {0.13875f, 0.62f, 0.87375f, 0.76833333f};   /* 0x4ccf30's own (the ini's too) */
        gmpSetRect(a, r);
        gmrDialogLayout(a, "dlgMULTI_FINISH", "chat");                       /* 0x4debe0, 0x4ada70 */
        if (!cfgGetInt("Player", "AutoChatPrior", &prior))
            prior = 1;
        chatSetupWidget(a, prior, g_fontSmash20, 0x100001, 3, 3, 0x10000, 10.0f, 1);
    }
    a = gmpGroupCreateMember(g, GMR_EDT, RN_EDIT, 0x2006);
    if (a) {
        _snprintf(s_netChatTitle, sizeof(s_netChatTitle) - 1, "%s%s", gmRaceNetName(0),
                  (const char *)crsConvertPtr(0xa799));
        s_netChatTitle[sizeof(s_netChatTitle) - 1] = 0;
        gmrEditSetup(a, s_netChatTitle, NULL, 0.1f, 1, 0);
        gmrEditSetMax(a, 0x40);
        gmrEditSetAlign(a, 0);
        if (gmrDialogLayout(a, "dlgMULTI_FINISH", "edit"))
            gmrDialogEnumLayout(a, "dlgMULTI_FINISH", "edit");             /* 0x4ded60 */
    }
}

/* @ 0x4c5090  the widgets: the table (its rectangle from the panel, then from the layout; the header's texts),
 * the two buttons; then the layout (0x4c5c50) */
static int resultsInit(GMPGROUP *g)
{
    static const UINT_PTR head[COLS] = {0xa154, 0, 0xa155, 0xa156, 0xa157, 0xa158, 0xa159};
    static const float colInit[COLS] = {0.07f, 0.23f, 0.15f, 0.15f, 0.15f, 0.15f, 0.1f};   /* 0x4c50a9 .. */
    float r[4];
    GMPADDR *a;
    int c;
    gmsiSetMode(1);                             /* 0x4e5070(1): the menus' devices (interim: the mouse mode) */
    memset(&s_head, 0, sizeof(s_head));
    memset(s_rows, 0, sizeof(s_rows));
    s_nRows = 0;
    s_selected = -1;
    s_watched = NULL;
    s_netRows = 0;
    memset(s_rowObj, 0, sizeof(s_rowObj));
    memcpy(s_width, colInit, sizeof(s_width));
    s_itemHeight = 0.14f;
    r[0] = s_panel[0] + 0.1f;
    r[2] = s_panel[2] - 0.1f;
    r[1] = s_panel[1] + 0.1f;
    r[3] = s_panel[3] - 0.3f;
    s_table = gmpGroupCreateMember(g, GMR_TBL, 0x170e, 6);
    if (s_table)
        gmpSetRect(s_table, r);
    s_head.height = 0.12f;                      /* 0x4bc670(table, 0.12, 0) */
    for (c = 0; c < COLS; c++) {                /* 0x4bc7d0: Smash26, white; 0x200001 left, 0x210001 centred */
        char text[0x40];
        UINT_PTR h = head[c];
        if (c < 2 && (gsGetMode() == 9 || gsGetMode() == 10))
            h = head[1 - c];                    /* 0x4c51e0: the split screen's "Name" over the second column */
        text[0] = 0;
        if (h)
            lstrcpynA(text, crsConvertPtr(h), sizeof(text));
        cellSet(&s_head.cell[c], g_fontSmash26, c < 2 ? 0x200001 : 0x210001, 0xffffffu, 0, text);
    }
    s_on = s_table != NULL;
    if (modeFinished()) {                       /* (modern game modes: one wide text column for the mode's rows) */
        for (c = 4; c < COLS; c++)
            cellSet(&s_head.cell[c], g_fontSmash26, 0x210001, 0xffffffu, 0, "");
    }
    {   /* 0x4c52cc  the bonus table 0x170f: six columns with the first table's initial widths, no header, flags 0,
         * two rows 0.5 high of empty cells; hidden in the championship until 0x4c48e0 shows it */
        static const float r2[4] = {0.2f, 0.6f, 0.8f, 0.8f};
        int row;
        s_table2 = gmpGroupCreateMember(g, GMR_TBL, 0x170f, 6);
        gmpSetRect(s_table2, r2);
        gmrTableSetup(s_table2, NULL, 6, colInit, 0, 0);
        gmrTableAddRow(s_table2, 0.5f, NULL);
        gmrTableAddRow(s_table2, 0.5f, NULL);
        for (c = 0; c < 6; c++)
            for (row = 0; row < 2; row++)
                gmrTableSetCell(s_table2, row, c, g_fontSmash26, 0, 0xffffffu, 0, (UINT_PTR)"");
        if (gsGetMode() == 5)
            showRaw(s_table2, 0);
    }
    r[0] = 0.7f, r[1] = 0.81f, r[2] = 0.86875f, r[3] = 0.87f;
    a = gmpGroupCreateMember(g, GMR_MBB, 0x170c, 0x2006);
    if (a) {
        gmpSetRect(a, r);
        gmrMsgButtonSet(a, 0x2714, 0);
    }
    r[0] = r[2] + 0.01875f;
    r[2] = r[0] + 0.16875f;
    a = gmpGroupCreateMember(g, GMR_MBB, 0x170d, 0x2006);
    if (a) {
        gmpSetRect(a, r);
        gmrMsgButtonSet(a, 0x2753, 1);
        if (gsGetMode() == 5)                   /* the championship: no "race again" */
            gmpGroupSetSelectable(g, a, 0);
    }
    /* 0x4c545b  the championship's statics (empty outside it), at first in the second button's rectangle; their
     * places from the layout, the score line's again every frame (bonusFeed). Created with flags 0x2006 */
    s_sLabel = gmpGroupCreateMember(g, GMR_STT, 0x1711, 0x2006);
    gmrStaticSetStyle(s_sLabel, g_fontSmash26, 0x200001, 0xffffffffu, 0);
    gmpSetRect(s_sLabel, r);
    s_sScore = gmpGroupCreateMember(g, GMR_STT, 0x1712, 0x2006);
    gmrStaticSetStyle(s_sScore, g_fontCockpit, 0x210001, 0xffffffffu, 0);
    gmpSetRect(s_sScore, r);
    s_sCur = gmpGroupCreateMember(g, GMR_STT, 0x1713, 0x2006);
    gmrStaticSetStyle(s_sCur, g_fontSmash20, 0x220001, 0xffffffffu, 0);
    gmpSetRect(s_sCur, r);
    s_sCash = gmpGroupCreateMember(g, GMR_STT, 0x1714, 0x2006);
    gmrStaticSetStyle(s_sCash, g_fontSmash26, 0x110001, 0xffffffffu, 0);
    gmpSetRect(s_sCash, r);
    {
        static const unsigned rm[4] = {0, 0x3f3dddde, 0x3f800000, 0x3f4eeeef};     /* 0, 0.741667, 1, 0.808333 */
        float rr[4];
        for (c = 0; c < 4; c++)
            memcpy(&rr[c], &rm[c], 4);
        s_sMax = gmpGroupCreateMember(g, GMR_STT, 0x1710, 6);
        gmrStaticSetStyle(s_sMax, g_fontSmash26, 0x110001, 0xffffffffu, 0);
        gmpSetRect(s_sMax, rr);
    }
    if (!resultsLayout(g))
        logLevel(2, "RACE: results: Settings dlgFINISH incomplete, the defaults stay\n");    /* (rebuild only) */
    resultsNetChat(g);                          /* (the network page's chat box and line, interim here) */
    return 1;
}

/* (rebuild only) the test aid RCCARSRE_RESULTS_RELOAD: every texture unloaded and reloaded, as after a lost
 * device (texDriverOff's texUnloadAll, then the load state 2 of gmHardware(1): texLoadAll) */
static void reloadAid(float dt)
{
    if (s_reloadTime < 0.0f)
        return;
    s_reloadTime -= dt;
    if (s_reloadTime < 0.0f) {
        int n = texUnloadAll();
        gmHardware(1);
        logLevel(5, "RACE: results: test aid: %i texture(s) unloaded, reload requested (gmHardware(1))\n", n);
    }
}

/* @ 0x4c45f0  the results page's handler on 0x4de690 (gmrRaceDialogProc): it sees every message first, 0 stops
 * it there */
static int resultsHandler(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMPGROUP *g = (GMPGROUP *)user;
    switch (msg) {
    case GMP_INIT_DIALOG:               /* 0x4c4621: the widgets, 0x26f to them, the page white, fading in */
        if (!resultsInit(g))
            return 0;
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        gmpSetColor(self, 0xffffffffu);
        gmpAnimColor(self, 3, 0, 0xff, 0.5f, 0, 1);
        s_bonus = 0;                    /* 0x4c466c */
        s_reloadTime = getenv("RCCARSRE_RESULTS_RELOAD") ? 2.0f : -1.0f;    /* (rebuild only: test aid) */
        s_againAid = 0.0f;                                                  /* (rebuild only: test aid) */
        if (gsGetMode() == 8) {         /* (the network: only the host chooses; interim for 0x4cc770's buttons) */
            gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x170c), 0);
            gmpGroupSetSelectable(g, gmpGroupFind(g, 0, 0x170d), 0);
        }
        return 1;
    case GMP_TERM_DIALOG:               /* 0x4c467e -> 0x4c55d0: the widgets forgotten (0x14a43b0 stays) */
        s_on = 0;
        s_table = NULL;
        s_table2 = s_sCash = s_sLabel = s_sScore = s_sCur = NULL;
        s_reloadTime = -1.0f;
        if (s_screen == g)
            s_screen = NULL;
        return 1;
    case GMP_TIMER:                     /* (rebuild only: the test aid) */
        reloadAid(g_gmp.dt);
        {   /* (rebuild only, a test aid, default off) RCCARSRE_RESULTSTYPE=<s>:<text> - <s> seconds after the page came
             * up the network chat line 0x16ad takes the focus (as a click does), the text's characters come one a
             * frame as typed characters (platPostCharToGame: WM_CHAR through the message loop; \uXXXX a code point),
             * then Enter as WM_KEYDOWN / WM_KEYUP */
            static float t;
            static int step = -1, len;
            static unsigned text[0x40];
            const char *e = getenv("RCCARSRE_RESULTSTYPE");
            GMPADDR *a = gmpGroupFind(g, GMR_EDT, RN_EDIT);
            if (e && strchr(e, ':') && a) {
                t += g_gmp.dt;
                if (step < 0 && t > (float)atof(e)) {
                    const char *c = strchr(e, ':') + 1;
                    for (len = 0; *c && len < 0x3f; len++)
                        if (c[0] == '\\' && c[1] == 'u' && c[2] && c[3] && c[4] && c[5]) {
                            char hex[5] = {c[2], c[3], c[4], c[5], 0};
                            text[len] = (unsigned)strtoul(hex, NULL, 16);
                            c += 6;
                        } else
                            text[len] = (unsigned char)*c++;
                    gmpGroupSetFocus(g, a);
                    logLevel(5, "RACE: test aid RCCARSRE_RESULTSTYPE: %i character(s) into the line (focus: %s)\n", len,
                             (a->flags & GMPA_FOCUSED) ? "yes" : "no");
                    step = 0;
                } else if (step >= 0 && step < len)
                    platPostCharToGame(text[step++]);
                else if (step == len) {
                    platSendToGame(WM_KEYDOWN, VK_RETURN, 1 | (0x1c << 16));
                    step++;
                } else if (step == len + 2) {
                    platSendToGame(WM_KEYUP, VK_RETURN, 1 | (0x1c << 16) | 0xc0000000);
                    step = 1000;
                } else if (step >= 0 && step < 1000)
                    step++;
            }
        }
        if (menuNetAutoResults(g_gmp.dt, gsGetMode() == 7) == 2)   /* (test aid RCCARSRE_NETAUTO) */
            gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26e, 1);
        if (getenv("RCCARSRE_RACEAGAIN") && s_againAid >= 0.0f) {    /* (rebuild only, a test aid, default off:
                                                                     * RCCARSRE_RACEAGAIN=<s> presses "Race again"
                                                                     * <s> seconds after the page came up) */
            s_againAid += g_gmp.dt;
            if (s_againAid >= (float)atof(getenv("RCCARSRE_RACEAGAIN"))) {
                s_againAid = -1.0f;
                logLevel(5, "RACE: results: test aid RCCARSRE_RACEAGAIN: race again\n");
                gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26d, 1);
            }
        }
        return 1;
    case GMP_RENDER: {                  /* 0x4c4692; then 0x4de690 dims again and sends 0x265 once more */
        unsigned color = gmpGetColor(self);
        r2dRect(s_full, 0x7f000020u, 4);
        gmrPanelFrame(s_panel, 0, color, 4);
        gmpGroupBroadcast(g, 0x265, NULL, 0, g->addr);
        return 1;
    }
    case 0x85:                          /* the sliders changed: the layout again */
        resultsLayout(g);
        return 1;
    case 0x8c:                          /* the back action: the sender hidden, fade out, then 0x26b */
        if (inpFired((const INPUTMAP *)param, INP_ESC)) {       /* 0x4c4776: the input map's action 0xc */
            if (from && from->magic == GMP_MAGIC)
                from->flags &= ~GMPA_VISIBLE;
            gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26b, 1);
            return 1;
        }
        return 1;
    case GMP_NOTIFY:                    /* 0x4c46e3 -> 0x4c5600: a button (from) */
        if (from && from->nmb == RN_EDIT) {     /* 0x4cd310 0x16ad: a typed line "name>text" to everybody, the line
                                                 * emptied (rebuild: netChatSubmit, so a "/command" works as in the
                                                 * lobby) */
            if (param && ((const char *)param)[0])
                netChatSubmit((const char *)param);
            gmrEditSetText(from, "");
            return 1;
        }
        if (from && from->nmb == 0x170c && gsGetMode() == 7)    /* (the network's host: back to the lobby) */
            gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26e, 1);
        else if (from && from->nmb == 0x170c)
            gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26b, 1);
        else if (from && from->nmb == 0x170d)
            gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26d, 1);
        return 1;
    case 0x26b:                         /* the page goes; the level is unloaded */
        if (gsGetMode() == 7 || gsGetMode() == 8) {     /* 0x4cc770 0x26b: the network game is left */
            s_on = 0;
            s_screen = NULL;
            chatLine(0, 0x4ee9, gmRaceNetName(0));
            gmpPopScreen(g, 1, 1, 1);
            if (g_gameFlags & 0x20) {
                gmRaceNetLocalEnd(plrGetCurrent());
                if (gsGetMode() == 7)
                    gmRaceNetSaveSession();
                gmNetEnd();
                gmUnload(2);
            }
            return 0;
        }
        logLevel(5, "RACE: results screen closed\n");
        s_on = 0;
        s_screen = NULL;
        gmpPopScreen(g, 1, 1, 1);
        if (g_gameFlags & 0x20) {       /* 0x4c4755: the unload (deferred: the GUNL address), the profile */
            gmUnload(3);
            g_champion = 0;
            if (!modeActive())          /* (modern game modes: a mode's round is no race of the track: no record) */
                resultsRecordProfile();
            if (getenv("RCCARSRE_CHAMPWIN") && gsGetMode() == 5)    /* (rebuild only: test aid, racelogic.c) */
                g_champion = 1;
        }
        return 0;
    case 0x26d:                         /* 0x4c47cf: "race again": the page goes, the race reset */
    case 0x26e:                         /* 0x4cc770 (network): "race again" / "back": the page goes, the box
                                         * "Synchronization with server", the host's timed net id 0xf / 0x12 (2000 ms);
                                         * the race screen acts on it (racescr.c) */
        if (gsGetMode() == 7 || gsGetMode() == 8) {
            s_on = 0;
            s_screen = NULL;
            gmpPopScreen(g, 1, 1, 1);
            gmrMessageBox(gmRaceScreen(), 0xa47e, 0x274e, 0, 0x274e);
            if (gsGetMode() == 7)
                gmRaceNetTimed0(msg == 0x26d ? 0xf : 0x12, 2000);
            logLevel(5, "RACE: network results: %s\n", msg == 0x26d ? "race again" : "back to the lobby");
            return 1;
        }
        logLevel(5, "RACE: race again: broadcast 0x27e\n");
        s_on = 0;
        s_screen = NULL;
        gmpPopScreen(g, 1, 1, 1);
        gmpBroadcastMsg(0x27e, NULL, 0x20);
        return 1;
    case 0x275:                         /* 0x4c4808 -> 0x4c5af0: drawn by the table directly here (faceDraw) */
        return 1;
    }
    return 1;
}

/* rebuild only (the Discord presence): the results page is up */
int resultsShowing(void)
{
    return s_screen != NULL;
}

/* the script's ShowTable (0x4e1d90 case 30): 0x43fa50(0x4de690, 0x4c45f0, 0, -1) */
int resultsShow(void)
{
    if (s_screen)
        return 1;
    if (modeResultsHeld())              /* (modern game modes: rc.mode.finish's resultsDelay; it comes later) */
        return 1;
    s_screen = gmpPushScreen(gmrRaceDialogProc, (void *)resultsHandler, 0);
    logLevel(5, "RACE: results screen %s\n", s_screen ? "pushed" : "failed");
    return s_screen != NULL;
}
