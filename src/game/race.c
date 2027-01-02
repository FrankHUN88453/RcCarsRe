/* The race system (0x4a4840 'RACE', 0x4a9090, 0x4e0520, 0x4e8610 - 0x4e8736): the 'RACE' address loads the
 * championship and AI layout tables when it is created (game event 0xb) and runs the race (frame update
 * 0x4ea440, map setup 0x6b, results, finish); the tables answer which tracks a player may race. Rebuilt so far:
 * the address's creation and end with the tables, the start checks, and the messages of a race: the map's
 * checkpoints (0x6b), the racer table (0x6d), the frame (3), the start (0x259), a car over the line (0x25a) and
 * the network's race table (0x25b); the logic itself is src\game\racelogic.c. Not rebuilt: the debug draw (0x68). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "gmscript.h"
#include "gmp.h"
#include "players.h"
#include "race.h"
#include "rhw.h"
#include "mod.h"
#include "gmload.h"
#include "gmview.h"
#include "racers.h"
#include "modtracks.h"
#include "settings.h"
#include "carcam.h"
#include "racelogic.h"
#include "gmnet.h"
#include "netsync.h"
#include "netcar.h"
#include "wspl.h"
#include "modcars.h"
#include "modern.h"
#include "chat.h"
#include "luamod.h"

INIFILE *g_champIni;                /* 0x149afb0 */
INIFILE *g_aiLayoutsIni;            /* 0x149af58 */

static INIFILE *openScript(const char *name)     /* 0x4875a0: the script of the scripts' table (gmscript.c) */
{
    return gmcFindScript(name);
}

/* @ 0x4a5ea0  the split screen modes 9 / 10: every view's field of view from the Camera sliders splitScrAngle
 * (degrees, vertical) and splitScrAspect (x 0.01, height / width) */
static void raceSplitScreenFov(void)
{
    int mode = gsGetMode(), angle = 0, aspect = 0, i;
    if ((mode == 9 || mode == 10) && setGetInt("Camera", "splitScrAngle", &angle) &&
        setGetInt("Camera", "splitScrAspect", &aspect)) {
        float a = (float)angle, k = (float)((double)aspect * 0.01f);
        for (i = 0; i < viewCount(); i++)
            camSetFovY(viewGet(i), a, k);
    }
}

/* the part of 0x4a5430: the views, one over the screen (two halves for the split screen modes 9 / 10; the
 * original's sizes are those of its 640 x 480 screen, 0x564840 / 0x564844), then 0x4a5ea0. The cameras are moved by
 * the cars that own the views (racers.c, carcam.c). Modern: a single view's field of view by RcCarsRe.ini HorPlus
 * (carCamViewFov; the original leaves camInit's). */
static int raceSetupViews(void)
{
    float rect[4];
    int mode = gsGetMode(), i;
    rect[0] = 0.0f;
    rect[1] = 0.0f;
    rect[2] = (float)g_screenW;
    rect[3] = (float)g_screenH;
    if (mode == 9 || mode == 10) {
        rect[3] = (float)g_screenH * 0.5f - 5.0f;
        if (!viewCreate(rect, 0))
            return 0;
        rect[1] = (float)g_screenH * 0.5f + 5.0f;
        rect[3] = (float)g_screenH;
        if (!viewCreate(rect, 1))
            return 0;
    } else if (!viewCreate(rect, 0)) {
        return 0;
    }
    if (mode != 9 && mode != 10)
        for (i = 0; i < viewCount(); i++)
            carCamViewFov(viewGet(i));
    raceSplitScreenFov();
    logLevel(5, "RACE: %i view(s)\n", viewCount());
    return 1;
}

/* the part of the RACE handler's GMP_TERM_MAP (0x4a4ac4): the views, the last first */
static void raceDestroyViews(void)
{
    int i;
    for (i = viewCount() - 1; i >= 0; i--)
        viewDestroy(viewGet(i));
}

/* modern (2026-12-10, the user: the race must not start until the players are in, and say "Waiting for players..."
 * in the chat) the start already waits for every player's level (the host's sync starts when all have flag 2, see
 * GMP_TIMER); while the host's level is loaded and another's is not, the host's chat line to everybody says how
 * many are in and whom it waits for, once each time that changes (looked at every half second); the sync box is not
 * drawn then (gmrmsg.c, glex.c ShowSync: its wait and Esc stay). [Network] WaitingForPlayers=0: the original's box,
 * no line. */
static void waitingForPlayers(void)
{
    static const char *const label[4] = {"Waiting for players...", "V\xe1rakoz\xe1s a j\xe1t\xe9kosokra...",
                                         "\xce\xe6\xe8\xe4\xe0\xed\xe8\xe5 \xe8\xe3\xf0\xee\xea\xee\xe2...",
                                         "Oczekiwanie na graczy..."};
    static char text[0x100], shown[0x100];
    static float t;
    int i, n = gmRaceNetCount(), in = 0, len;
    if (!g_modern.waitingForPlayers || (t -= g_gmp.dt) > 0.0f)
        return;
    t = 0.5f;
    if (gsGetMode() != 7 || n < 1 || !gmRaceNetIsLoaded(0))     /* (the host only, once its level is in) */
        return;
    for (i = 0; i < n; i++)
        in += gmRaceNetIsLoaded(i) != 0;
    if (in == n) {
        shown[0] = 0;                       /* (the next start says it again) */
        return;
    }
    len = _snprintf(text, sizeof(text) - 1, "%s %i/%i", label[luaLangIndex() & 3], in, n);
    for (i = 0, in = 0; i < n && len > 0 && len < (int)sizeof(text) - 24; i++)
        if (!gmRaceNetIsLoaded(i))          /* (the names of those still loading) */
            len += _snprintf(text + len, sizeof(text) - 1 - (size_t)len, "%s%s", in++ ? ", " : ": ",
                             gmRaceNetName(i));
    text[sizeof(text) - 1] = 0;
    if (strcmp(text, shown)) {
        lstrcpynA(shown, text, sizeof(shown));
        chatSend(0, 0, 0xffd23c, "%s", text);  /* (the host's line to everybody, itself too) */
        logMsg("Network: chat: %s", text);
    }
}
/* @ 0x4a4840  'RACE' (create / destroy so far) */
static int raceProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        g_champIni = openScript("championship.ini");
        g_aiLayoutsIni = openScript("AIlayouts.ini");
        if (!g_champIni || !g_aiLayoutsIni)
            return 0;
        gsSetMode(0);
        gsSetLaps(5);
        return 1;
    case GMP_DESTROY:
        g_champIni = NULL;              /* the scripts stay in the scripts' table: only the pointers go */
        g_aiLayoutsIni = NULL;
        return 1;
    case GMP_TIMER_CLASS:               /* interim: the cars' frame ($CAR message 100, 0x4f6fa0). 0x4fc4e0 case 100
                                         * runs 0x4f6fa0 and 0x509ea0 only while the gmp is not idle, and its 0x80
                                         * (0x5335a0, the class-pair collisions) the same: so the pause menu / the
                                         * quick pause stop the cars' physics, controls, AI paths, sounds' choice and
                                         * collisions (racersFrame holds all of them) */
        if (!gmpIsGMPIdle())
            racersFrame(g_gmp.dt);
        return 1;
    case GMP_TIMER:                     /* the race's frame 0x4ea440, unless the gmp is idle. Interim: the race
                                         * clock (GSYS 0x4a3c90 -> 0x4a0ec0) and the entry script's timeline (GLEX
                                         * 0x4e0a80 message 3) run from here too */
        envAnimFrame();                 /* interim place of GSYS's GMP_TIMER (0x4a3d1a / 0x4a3d26: the radars and
                                         * submarines, src\game\envfx.c; not while the gmp is idle) */
        if (!gmpIsGMPIdle() && (g_gameFlags & 0x20)) {
            raceClockAdvance(g_gmp.dt);
            raceScriptFrame(g_gmp.dt);
            raceFrameUpdate(g_gmp.dt);
        }
        if (gsGetMode() == 7 && gmRaceNetGetStart()) {  /* 0x4a4840 msg 3: the host starts the race's sync when
                                                         * every player's level is loaded (flag 2, ShowSync):
                                                         * the timed net id 9 (1000 ms) */
            int i, n = gmRaceNetCount();
            for (i = 0; i < n && gmRaceNetIsLoaded(i); i++)
                ;
            if (i == n && n > 0) {      /* (n > 0: not after the session has ended, Esc on the sync box) */
                logMsg("Network: every player is loaded: the start's sync (net id 9)");
                gmRaceNetTimed0(9, 1000);
                gmRaceNetSetStart(0);
            }
        }
        if (gsGetMode() == 7 || gsGetMode() == 8)
            waitingForPlayers();
        if ((gsGetMode() == 7 || gsGetMode() == 8) && (g_gameFlags & 0x20))
            gsrvFrame(g_gmp.dt);        /* (interim place of GSRV's 0x80: the frame's bundle) */
        netSyncFrame();                 /* (modern: the added sync's parts, src\modern\netsync.c) */
        return 1;
    case 5:
    case 6:
        return 1;
    case GMP_INIT_MAP: {                /* 0x4a4840 case 0x6b: Quick Race / network laps 1 .. 99, local split-screen 1 .. 20
                                         * (else 5); the level's checkpoints, the arrows' reset 0x4e8fc0, the `car_reset` volumes
                                         * 0x5096e0. Not rebuilt as such: the list of the level's '$CAR' INSTs
                                         * 0x4a5340 (at most 6, the "Player" one's place and direction kept), which
                                         * only mode 0 (no menu reaches it) turns into racers (0x4a5430 case 0); the
                                         * ten levels have one Car1 INST each, "Player", which racers.c reads */
        GMMAP *map = (GMMAP *)param;
        int mode = gsGetMode(), ok;
        if (!self || !map)
            return 1;
        if ((mode == 1 || mode == 7 || mode == 8) && (gsGetLaps() < 1 || gsGetLaps() > 99))
            gsSetLaps(5);
        else if (mode == 9 && (gsGetLaps() < 1 || gsGetLaps() > 20))
            gsSetLaps(5);
        ok = raceLoadCheckpoints(map->model ? map->model : map->root);
        raceArrowReset(0);
        raceArrowReset(1);
        resetZonesLoad();
        raceScriptMsg(GMP_INIT_MAP);    /* interim place of GLEX's 0x6b (glex.c) */
        if (mode == 7 || mode == 8)     /* (GLEX 0x6b: the start's sync, net id 9 -> 0x3f0; here to 'RACE') */
            gmNetRegister(9, 0x3f0, self);
        return ok;
    }
    case GMP_INIT:                      /* 0x6d: the racer table 0x4e9e50. Interim: the checkpoint sounds' channels
                                         * (A_CP 0x6d, 0x52ac60) and GLEX's 0x6d (the entry script's entries up to
                                         * `Block GMP_RENDER`, glex.c) come here */
        raceCpSoundsCreate();
        if (gsGetMode() == 7 || gsGetMode() == 8) {     /* 0x4a4840 0x6d: the GSRV objects, the network clock
                                                         * (GSYS 0x4a0d90) and the race table */
            netClockBegin();
            gsrvRegister(self, netRaceRateOf(gmRaceNetGetBps()));
        }
        raceClockReset();               /* interim place (the map's start; was inside raceRacersInit) */
        res = raceRacersInit();
        raceScriptMsg(GMP_INIT);
        return res;
    case GMP_TERM:                      /* (A_CP 0x6e, 0x52acb0) */
        raceCpSoundsFree();
        return 1;
    case 0x259:                         /* the start: the start time 0x4e9fc0 */
        raceSetStartTime();
        return 1;
    case 0x27e:                         /* the race reset ("Race again" of the results): 0x4e9e50, the racer records.
                                         * Interim: the GSYS part of the message (0x4a3c90: the script RaceAgain,
                                         * the particles) is done here too */
        raceRacersInit();
        raceScriptRaceAgain();
        return 1;
    case 0x25a:                         /* a car crossed the line: the finish script 0x4a5210 (the parameter: the
                                         * car; here its RACECAR) */
        raceOnFinish((RACECAR *)param);
        if (param && (RACECAR *)param == racersPlayerCar(0) && ((RACECAR *)param)->obj)
            netCarFinish(((RACECAR *)param)->obj->nmb, (RACECAR *)param);  /* ('$CAR' 0x25a -> 0x4f4b20) */
        return 1;
    case 0x25b:                         /* GSRV's part: the host's race table (0x4ea340) */
        netRaceTableGot((const GSRVPART *)param);
        return 1;
    case 0x3f0:                         /* net id 9 (GLEX 0x3f0, interim here): after the delay 0x3f7 */
        if (param && ((const GMNETMSG *)param)->data && ((const GMNETMSG *)param)->size >= 4) {
            unsigned ms;
            memcpy(&ms, ((const GMNETMSG *)param)->data, 4);
            logMsg("Network: the start's sync in %u ms", ms);
            gmpSetTimer(self, 0x3f7, (float)ms * 0.001f, NULL, 0, self, 1);
        }
        return 1;
    case 0x3f7:                         /* GLEX 0x3f7 (interim here): the sync box goes, `Syncronize` passes, GSRV
                                         * starts (the broadcast to everybody else) */
        if (from == self) {
            GMPGROUP *top = gmpGetTopScreen();
            if (top && top != gmRaceScreen())
                gmpPopScreen(top, 1, 1, 1);
            raceScriptSynced();
            gmpBroadcast(0x3f7, NULL, GMPB_NOT_SENDER, self, NULL, NULL);
            logMsg("Network: synchronised, the countdown runs");
        }
        return 1;
    case 0x260:                         /* the map's setup (gmMapEvent 5): the views and the racers, 0x4a5430 */
        return raceSetupViews() && racersSetup();
    case GMP_TERM_MAP:                  /* the racers (0x4e99a0 / 0x4a51c0) and the views; (interim place of GLEX's
                                         * 0x6c: the script stops) */
        raceScriptMsg(GMP_TERM_MAP);
        if (gsGetMode() == 7 || gsGetMode() == 8)       /* (GLEX 0x6c) */
            gmNetUnregister(self);
        raceClearCheckpoints();
        racersFree();
        raceDestroyViews();
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* game event 0xb: 'RACE' (priority 2) */
int raceCreateAddress(void)
{
    return gmpCreateAddress(GMP_FOURCC('R', 'A', 'C', 'E'), 0, GMPA_CLASS_TICK, raceProc, NULL, 2) != NULL;
}

/* @ 0x4a9090  a track's prices from the championship table (section Track<n>): access, entry tariff, prizes 1-3 */
int trackCosts(int track, int *access, int *tariff, int *prizes)
{
    int tmp[3];
    char sect[0x20];
    if (modTrackValid(track)) {     /* (modern: a mod's added track is free and has no prizes) */
        if (access)
            *access = 0;
        if (tariff)
            *tariff = 0;
        if (prizes)
            prizes[0] = prizes[1] = prizes[2] = 0;
        return 1;
    }
    if (track < 0 || track >= 10)
        return 0;
    if (!access)
        access = tmp;
    if (!tariff)
        tariff = tmp;
    if (!prizes)
        prizes = tmp;
    sprintf(sect, "Track%i", track + 1);
    iniGetInt(g_champIni, sect, "AccessCash", access);
    iniGetInt(g_champIni, sect, "RaceTariff", tariff);
    iniGetInt(g_champIni, sect, "Place1", &prizes[0]);
    iniGetInt(g_champIni, sect, "Place2", &prizes[1]);
    iniGetInt(g_champIni, sect, "Place3", &prizes[2]);
    return 1;
}

/* @ 0x4e86f0  1 when the player has no place on the tracks other than the tenth */
int plrTracksDone(PLAYER *p, int *done)
{
    int i, all = 1;
    if (!p || !done)
        return 0;
    for (i = 0; i < 10 && all; i++) {
        if (i != 9 && p->tracks[i].place != 0)
            all = 0;
    }
    *done = all;
    return 1;
}

/* @ 0x4e8610  may the player (NULL: the current one) race on the track: IsOpened in the table (not on the
 * Championship screen, flag 0x100), or the access scores within the player's score (the tenth track also needs
 * 0x4e86f0) */
int plrTrackOpen(PLAYER *p, int track)
{
    char sect[0x20];
    int opened = 0, ok = 1, access = 0;
    if (!p && !(p = plrGetCurrent()))
        return 0;
    if (modTrackValid(track))       /* (modern: a mod's added track is open) */
        return 1;
    if (track < 0 || track > 10 || !trackCosts(track, &access, NULL, NULL))
        return 0;
    if (!(g_gameFlags & 0x100)) {   /* 0x149a710 & 0x100: set while the Championship screen 0x4be260 runs */
        sprintf(sect, "Track%i", track + 1);
        iniGetInt(g_champIni, sect, "IsOpened", &opened);
        if (opened)
            return 1;
    }
    if (track == 9)
        plrTracksDone(p, &ok);
    return ok & (access <= p->score);
}

/* @ 0x4e0520  the race the menus chose can start: a player, a track 0 .. 9 open to them, 1 .. 99 laps in Quick Race /
 * network, 1 .. 20 otherwise (still subject to the mode's fixed count), a car 0 .. 2 they have (not needed for ghosts) */
int raceVerify(void)
{
    PLAYER *p = plrGetCurrent();
    int track, laps, mode, car;
    if (!p)
        return 0;
    track = gsGetTrack();
    laps = gsGetLaps();
    mode = gsGetMode();
    gsGetValue();
    if (track < 0 || (track >= 10 && !modTrackValid(track))) {
        logErr("Gm_file verify race: incorrect race id");
        return 0;
    }
    if (!plrTrackOpen(p, track)) {
        logErr("Gm_file verify race: track is closed");
        return 0;
    }
    if (laps < 1 || ((mode == 1 || mode == 7 || mode == 8) ? laps > 99 : laps > 20)) {
        logErr("Gm_file verify race: incorrect nLaps");
        return 0;
    }
    switch (mode) {
    case 1:
    case 2:
    case 3:
    case 7:
        break;
    case 4:
        if (laps != 3) {
            logErr("GM_RACE_TYPE_CHAMP NLaps error: %i", laps);
            return 0;
        }
        break;
    case 5:
        if (laps != 5) {
            logErr("GM_RACE_TYPE_CHAMP NLaps error: %i", laps);
            return 0;
        }
        break;
    default:
        logErr("Gm_file verify race: incorrect race type");
        return 0;
    }
    car = gsGetCar();
    if (car < 0 || car >= 3) {
        logErr("Wrong car code: %i", car);
        return 0;
    }
    if (mode != 2 && mode != 3 && !modGarageCarOwned(p, car)) {   /* (modern 1.15: p->cars[car].owned, or the
                                                                     * chosen look's own when it is sold) */
        logErr("Car is not enabled: %i", car);
        return 0;
    }
    return 1;
}
