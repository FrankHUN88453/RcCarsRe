/* The network game's screens (modes 7 / 8), read from the decompiles of RCCARS.exe:
 *  - "Create game" 0x4ce4e0 (header 0x2794, Create 0xfa1, Back 0xfa2; tabs Network options 0xfa3 -> 0x4ce7b0,
 *    Player information 0xfa4 -> 0x4cf5e0) and its Create 0x4ce670: the page's choices saved, the session settings
 *    from the configuration (0x4a7800), the local record (0x4a7a20), its peer info (0x4a8300), the session TLV
 *    (0x4a81d0) and the host (0x492100); "Cannot create the GAME" (0xa5b2) or the lobby;
 *  - its Network options page 0x4ce7b0 (dlgNETCREATE_OPTS, widgets 0x4ce890 from the table 0x56f488, values
 *    0x4cead0, store 0x4cefe0, the bps level's max players 0x4ceee0 / 0x4cf1a0): session name, protocol, port, max
 *    lag, max players by bps level, bps level, the machine's IP addresses;
 *  - "Join game" 0x4cfa60 (header 0x2795, Connect 0x1005, Back 0x1006; tabs Network options 0x1007 -> 0x4cfe80,
 *    Player information 0x1008 -> 0x4cf5e0, Server info 0x1009 -> 0x4d1430), its Connect 0x4cfd00 (the max lag
 *    test 0x4d0460: box 0xa5d5; "Connecting... Please wait" 0xa5d3 with Cancel; 0x3ea: the lobby, or 0xa5d2);
 *  - its Network options page 0x4cfe80 (dlgNETJOIN_OPTS: server name - empty = all available -, protocol, port,
 *    the session table 0x11fd, Search 0x11ff, Sort 0x1200): the search runs when the page opens (0x4d0b10 ->
 *    0x4921b0); every answer (gmp 1000) is a row (0x4d02b0 / 0x4d10c0, 0x7c bytes); a row without an answer for 5 s
 *    goes (0x4d0540); the table shows the rows that are not racing (WAIT 0) and within their max lag (0x4d0ef0),
 *    sorted by name / players / laps / track / latency (0x4d12a0, the Sort button cycles them, 0x272);
 *  - the lobby "Wait players" 0x4d9bb0 (header 0x279d; the host's Race 0x2717 / a client's Ready 0x2752 as 0x13ed,
 *    Disconnect 0x13ee -> 0xa7b2; tabs Race summary 0x13ef -> 0x4dc410, Map and info 0x13f0 -> 0x4cab20, Car setup
 *    0x13f1 -> 0x4daf80, Chat 0x13f2 -> 0x4dbc40, Car restrictions 0x13f3 -> 0x4da770, Options 0x13f4) with the
 *    start hand-shake (0x4da480): Ready (the car within the rules, else 0xa8f5; ">%s ready" 0x4eee); the host's Race:
 *    net id 0x10 freezes every lobby (0x401) and sets flag 4; when every record has flag 4: alone -> 0xa8f4, not
 *    all ready / rules -> 0xa8f3, else net id 8 {1, i} to player i; then 0x11 unfreezes; each player getting
 *    {1, slot} sends {2, slot} to all, the receivers store the sender's slot; with every slot known the host sends
 *    7 ("JOIN"); a client starts when it has 7 and every slot (0x3f6); the start 0x4da6d0 (WAIT 1 on the host, the
 *    session's track / laps / the own car, the level with "NetEntry"); joins / leaves as chat lines (0x4ee8 ..
 *    0x4eea, net id 6); the session lost (0x3eb): box 0x4f09 / 0x4f0b / 0x4f0c / 0x4f0a;
 *  - its Race summary page 0x4dc410 (dlgWAITPLAYERS_RACESUM, 0x4dc700 from the table 0x570488): laps 1 .. 99 and the
 *    track (the host chooses, 0x4dcb30; the change is announced 2 s later, 0x400: 0x4ef6 / 0x4ef7), the players'
 *    table (0x4dd020: name in the chat colour, car, booster / engine / tyres, ready), the chat box and its line
 *    (0x1455: "%s>%s" in the player's colour, net id 6), the host's Kick 0x1456 (0x4982b0, not oneself: 0xa79b).
 *  - the lobby's Car setup page 0x4daf80 and Car restrictions page 0x4da770 (below, at their code).
 *  - the Player information page 0x4cf5e0 of both (dlgNETCREATE_PLRINFO: the name the others see, at most 10
 *    characters, and the chat colour, into the current profile's record; the player card beside them).
 * Interim (not rebuilt yet): the Server info page 0x4d1430 - its tab is there and shows an empty page; the Chat page's colour / name
 * widgets; the players' table draws no car skin (0x4dd370, message 0x275); the chat boxes' scroll bar (0x4adb40).
 * The chat boxes are framed as in the original (0x4ad950 framed 1: the message box's panel around them, chat.c
 * 0x4ae2e0; 2026-11-21, a player's report - before, they were drawn unframed).
 * Modern (not in the original): a server name typed as "address:port" sets the port too; the test aid
 * RCCARSRE_NETAUTO=host | join:<address>[:<port>] creates / joins, gets ready and starts by itself (no key or mouse
 * input); with RCCARSRE_RESULTS (racelogic.c) the host then presses "Back" on the results by itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "gmp.h"
#include "gamefont.h"
#include "gameinfo.h"
#include "gmrwidget.h"
#include "gmrdlg.h"
#include "gmr.h"
#include "gminput.h"
#include "players.h"
#include "settings.h"
#include "gmload.h"
#include "music.h"
#include "chat.h"
#include "net.h"
#include "weather.h"
#include "luamod.h"
#include "modern.h"
#include "gmnet.h"
#include "luamode.h"
#include "carsetup.h"
#include "discord.h"
#include "gmrapv.h"
#include "r3dscene.h"
#include "r3dobj.h"
#include "modcars.h"
#include "modtracks.h"
#include "modfs.h"

#define GMR_CHA GMP_FOURCC('&', 'C', 'H', 'A')

void *gmRaceNetSessionData(int *size);                          /* (gmnet.c: 0x4a81d0's buffer) */
int chatSetupWidget(GMPADDR *a, int prior, FONT *font, unsigned fontFlags, int messages, int lines,
                    unsigned flags, float life, int framed);    /* 0x4ad950 (chat.c) */
int chatSend(int prio, int split, int colour, const char *fmt, ...);    /* 0x4ad2e0 (chat.c) */

typedef struct LAYOUTKEY {          /* 0x10 bytes: id, class, key, title text */
    int id;
    unsigned cls;
    const char *key;
    unsigned text;
} LAYOUTKEY;

static const float s_r0[4] = {0.0f, 0.0f, 0.1f, 0.1f};         /* the widgets' rectangle before the layout */

static GMPADDR *member(GMPGROUP *g, unsigned cls, int id, unsigned flags)
{
    GMPADDR *a = gmpGroupCreateMember(g, cls, id, flags);
    gmpSetRect(a, s_r0);
    return a;
}

static GMPADDR *find(GMPGROUP *g, unsigned cls, int id)
{
    return gmpGroupFind(g, cls, id);
}

static int layoutAll(GMPGROUP *g, const LAYOUTKEY *keys, const char *section)
{
    const LAYOUTKEY *t;
    for (t = keys; t->key; t++) {
        GMPADDR *a = find(g, t->cls, t->id);
        if (!a || !gmrDialogLayout(a, section, t->key))
            return 0;
        if ((a->id == GMR_EDT || a->id == GMR_ENM) && !gmrDialogEnumLayout(a, section, t->key))
            return 0;
    }
    return 1;
}

static void destroyAll(GMPGROUP *g, const LAYOUTKEY *keys)
{
    const LAYOUTKEY *t;
    for (t = keys; t->key; t++)
        gmpDestroyAddressPtr(find(g, t->cls, t->id));
}

/* @ 0x4d0e60  a protocol's name (0 TCP/IP 0xa60d, 1 Serial 0xa60e). Modern (own UDP transport): only 0. */
static const char *protoName(int id)
{
    return (const char *)crsConvertPtr(id == 1 ? 0xa60e : 0xa60d);
}

/* the table's layout keys (tableHeaderHeight, tableItemHeight, tableWidth<i> of every column but the last, which
 * takes the rest of 1: 0x4d0c10 reads 4 of the 5, 0x4dcd50 6 of the 7) */
static int tableLayout(GMPADDR *t, const char *section, int cols, float *widths, float *itemHeight)
{
    float hh = 0.0f, rest = 1.0f;
    char key[0x20];
    int i;
    if (!setGetFloat(section, "tableHeaderHeight", &hh) || !gmrTableSetHeadHeight(t, hh))
        return 0;
    if (!setGetFloat(section, "tableItemHeight", itemHeight))
        return 0;
    if (gmrTableRowCount(t) > 0 && !gmrTableSetRowHeights(t, *itemHeight))
        return 0;
    for (i = 0; i < cols - 1; i++) {
        _snprintf(key, sizeof(key), "tableWidth%i", i);
        if (!setGetFloat(section, key, &widths[i]))
            return 0;
        rest -= widths[i];
    }
    widths[cols - 1] = rest;
    if (rest < 0.0f || rest > 1.0f)
        return 0;
    return gmrTableSetWidths(t, widths);
}

/* ---- test aid RCCARSRE_NETAUTO (rebuild only, default off) ---- */

static int autoHost(void)
{
    return !_stricmp(g_netCfg.autoMode, "host");
}

static const char *autoJoin(void)
{
    return !_strnicmp(g_netCfg.autoMode, "join:", 5) ? g_netCfg.autoMode + 5 : NULL;
}

static int autoStep(float *wait, float after)
{
    if (!g_netCfg.autoMode[0] || *wait < 0.0f || netSessionGetActive())
        return 0;
    if ((*wait += g_gmp.dt) < after)
        return 0;
    *wait = -1.0f;
    return 1;
}

/* the Multiplayer screen (menumulti.c): Create game / Join game */
void menuNetAutoMulti(GMPGROUP *g)
{
    static float wait;
    if (gmpGetTopScreen() != g || !autoStep(&wait, 1.5f))
        return;
    if (autoHost()) {
        logMsg("RCCARSRE_NETAUTO: Create game");
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuNetCreateProc);
    } else if (autoJoin()) {
        logMsg("RCCARSRE_NETAUTO: Join game (%s)", autoJoin());
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuNetJoinProc);
    }
}

/* ================================ Create game (0x4ce4e0) ================================ */

#define CR_TITLE 4000
#define CR_CREATE 0xfa1
#define CR_BACK 0xfa2
#define CR_OPTS 0xfa3
#define CR_PLR 0xfa4

static const LAYOUTKEY s_crKeys[] = {           /* 0x56f488 */
    {0x10cc, GMR_EDT, "editServerName", 0xa4d8}, {0x10ce, GMR_EDT, "editPort", 0xa4da},
    {0x10cd, GMR_EDT, "enumProtocol", 0xa4d9}, {0x10cf, GMR_ENM, "enumMaxLag", 0xa4db},
    {0x10d1, GMR_ENM, "enumMaxPlr", 0xa4dd}, {0x10d2, GMR_ENM, "enumMaxPlr", 0xa4dd},
    {0x10d3, GMR_ENM, "enumMaxPlr", 0xa4dd}, {0x10d4, GMR_ENM, "enumMaxPlr", 0xa4dd},
    {0x10d5, GMR_ENM, "enumMaxPlr", 0xa4dd}, {0x10d0, GMR_EDT, "editIPaddr", 0xa4dc},
    {0x10d6, GMR_ENM, "enumBPS", 0xa4de}, {0x10d8, GMR_STT, "staticIPaddr", 0},
    {0x10d7, GMR_STT, "staticBPS", 0}, {0, 0, NULL, 0}};
static const int s_maxPlr[5] = {2, 3, 6, 6, 6};               /* 0x56f568 by bps level */
static const char s_portChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+!\"$-.:\x88?()*"; /* 0x56f5f4 */
static int s_crPage;                /* 0x14a502c */
static char s_sessName[0x80];       /* 0x14a5130 */
static char s_ipText[0x100];        /* 0x57d8c0 */

/* @ 0x4ce890  the page's widgets from the table */
static int crCreate(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    for (t = s_crKeys; t->key; t++) {
        GMPADDR *a;
        if (t->cls == GMR_EDT) {
            int max, ro = 0;
            a = member(g, GMR_EDT, t->id, 0x2006);
            switch (t->id) {
            case 0x10cc:
                max = 10;
                break;
            case 0x10cd:
            case 0x10d0:
                max = 0x14;
                ro = 1;
                break;
            case 0x10ce:
                max = 5;
                break;
            default:
                return 0;
            }
            if (t->text)
                gmrEditSetup(a, (const char *)(UINT_PTR)(t->text & 0xffff), NULL, 0.5f, 1, (unsigned)ro);
            gmrEditSetMax(a, max);
            gmrEditSetAlign(a, 0x10000);
        } else if (t->cls == GMR_ENM) {
            a = member(g, GMR_ENM, t->id, 0x2006);
            if (t->text)
                gmrEnumSetup(a, t->text & 0xffff, NULL, 0.5f, 1);
        } else if (t->cls == GMR_STT) {
            a = member(g, GMR_STT, t->id, 6);
            if (t->id == 0x10d7)
                gmrStaticSetStyle(a, g_fontSmash20, 0x20001, 0xd0d0d0, 2);
            else if (t->id == 0x10d8)
                gmrStaticSetStyle(a, g_fontSmash20, 0x10001, 0xd0d0d0, 0);
        }
    }
    return layoutAll(g, s_crKeys, "dlgNETCREATE_OPTS");          /* 0x4cf560 */
}

/* @ 0x4ceee0  the max players choice of a bps level: 2 .. the level's maximum, hidden */
static void crMaxPlr(GMPGROUP *g, int id)
{
    GMPADDR *a = find(g, GMR_ENM, id);
    char text[16];
    int top = s_maxPlr[id - 0x10d1], cfg = 6, n;
    for (n = 2; n <= top; n++) {
        _snprintf(text, sizeof(text), "%d", n);
        gmrEnumAdd(a, (UINT_PTR)text, n);
    }
    cfgGetInt("Network", "maxPlayersNum", &cfg);
    if (top <= cfg)
        top = cfg;
    gmrEnumSelectValue(a, top, 0);
    gmpShowAddress(a, 0);
}

/* @ 0x4cead0  the values from the configuration */
static void crFill(GMPGROUP *g)
{
    GMPADDR *a;
    int port = 0, prov = 0, bps = 4, lag = 100, i, n;
    char text[0x20];
    static const unsigned bpsText[5] = {0xa4e8, 0xa4e9, 0xa4ea, 0xa4eb, 0xa4ec};
    a = find(g, GMR_EDT, 0x10cc);
    s_sessName[0] = 0;
    cfgGetStr("Network", "sessionName", s_sessName, 0x7f);
    gmrEditSetText(a, s_sessName);
    a = find(g, GMR_EDT, 0x10ce);
    gmrEditSetForbidden(a, s_portChars);
    cfgGetInt("Network", "portNum", &port);
    gmrEditSetEmpty(a, 0xa4df);
    _snprintf(text, sizeof(text), "%d", port);
    gmrEditSetText(a, port ? text : "");
    cfgGetInt("Network", "curProviderId", &prov);
    gmrEditSetText(find(g, GMR_EDT, 0x10cd), protoName(0));    /* (0x498d30: the providers; ours: TCP/IP) */
    a = find(g, GMR_ENM, 0x10d6);
    for (i = 0; i < 5; i++)
        gmrEnumAdd(a, 0xa4f2 + (UINT_PTR)i, i);
    cfgGetInt("Multiplayer", "bpsLevel", &bps);
    if (bps < 0 || bps > 4)
        bps = 4;
    gmrEnumSelectValue(a, bps, 0);
    for (i = 0x10d1; i <= 0x10d5; i++)
        crMaxPlr(g, i);
    gmrStaticSetText(find(g, GMR_STT, 0x10d7), bpsText[bps]);
    gmpShowAddress(find(g, GMR_ENM, 0x10d1 + bps), 1);
    a = find(g, GMR_ENM, 0x10cf);
    for (i = 0; i < 5; i++)                 /* 10 / 50 / 100 / 500 / 1000 ms, the value the text's number */
        gmrEnumAdd(a, 0xa4ed + (UINT_PTR)i, atoi((const char *)crsConvertPtr(0xa4ed + (unsigned)i)));
    cfgGetInt("Multiplayer", "maxLag", &lag);
    gmrEnumSelectValue(a, lag, 0);
    s_ipText[0] = 0;
    n = netLocalAddrCount() < 4 ? netLocalAddrCount() : 3;
    for (i = 0; i < n; i++) {
        strncat(s_ipText, netLocalAddr(i), sizeof(s_ipText) - strlen(s_ipText) - 2);
        strcat(s_ipText, "\n");
    }
    gmrStaticSetText(find(g, GMR_STT, 0x10d8), (UINT_PTR)s_ipText);
}

/* @ 0x4cefe0  the choices into the configuration */
static void crStore(GMPGROUP *g)
{
    GMPADDR *a;
    char text[0x80], port[0x20];
    int bps;
    gmrEditGetText(find(g, 0, 0x10cc), text, sizeof(text));
    if (!text[0])
        crsGetString(NULL, 0x19a, text, sizeof(text));
    cfgSetStr("Network", "sessionName", text);
    gmrEditGetText(find(g, GMR_EDT, 0x10ce), port, sizeof(port));
    cfgSetInt("Network", "portNum", atoi(port));
    a = find(g, GMR_ENM, 0x10cf);
    cfgSetInt("Multiplayer", "maxLag", gmrEnumGetValue(a, gmrEnumGetIndex(a)));
    a = find(g, GMR_ENM, 0x10d6);
    bps = gmrEnumGetValue(a, gmrEnumGetIndex(a));
    cfgSetInt("Multiplayer", "bpsLevel", bps);
    if (bps < 0 || bps > 4)
        return;
    a = find(g, 0, 0x10d1 + bps);
    cfgSetInt("Network", "maxPlayersNum", gmrEnumGetValue(a, gmrEnumGetIndex(a)));
}

/* @ 0x4cf1a0  another bps level: its max players choice shown (the old one's value kept within the new maximum) */
static void crBpsChanged(GMPGROUP *g, GMPADDR *from)
{
    static const unsigned bpsText[5] = {0xa4e8, 0xa4e9, 0xa4ea, 0xa4eb, 0xa4ec};
    int prev = gmrEnumGetValue(from, gmrEnumGetPrev(from)), cur, v = 2;
    GMPADDR *a;
    if (prev >= 0 && prev <= 4) {
        a = find(g, GMR_ENM, 0x10d1 + prev);
        gmpShowAddress(a, 0);
        v = gmrEnumGetValue(a, gmrEnumGetIndex(a));
    }
    cur = gmrEnumGetValue(from, gmrEnumGetIndex(from));
    if (cur < 0 || cur > 4)
        return;
    gmrStaticSetText(find(g, GMR_STT, 0x10d7), bpsText[cur]);
    a = find(g, GMR_ENM, 0x10d1 + cur);
    gmpShowAddress(a, 1);
    if (s_maxPlr[cur] <= v)
        v = s_maxPlr[cur];
    gmrEnumSelectValue(a, v, 0);
}

/* @ 0x4ce7b0  the Network options page */
static int crOptsProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    (void)param;
    switch (msg) {
    case GMP_TERM_DIALOG:
        crStore(g);
        destroyAll(g, s_crKeys);            /* 0x4cea90 */
        return 1;
    case GMP_TIMER:
        gmrDialogLinkColor(g, 0x10d6, 0x10d7);
        gmrDialogLinkColor(g, 0x10d0, 0x10d8);
        return 1;
    case GMP_INIT_DIALOG:
        if (!crCreate(g))
            return 0;
        crFill(g);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_NOTIFY:
        if (from && from->nmb == 0x10d6)
            crBpsChanged(g, from);
        return 1;
    case 0x273:
        crStore(g);
        return 1;
    }
    return 1;
}

/* ---- the Player information page 0x4cf5e0 (Create and Join game): the name the others see and the chat colour, in
 * the current profile's record (+0x27e8 name2, 10 characters; +0x27e4 the colour 0 .. 9; gmnet.c sends them) ---- */

static unsigned chatColour(int i);

static const LAYOUTKEY s_piKeys[] = {               /* 0x56f660 (dlgNETCREATE_PLRINFO) */
    {0x1130, GMR_EDT, "editPlayerName", 0xa53c},
    {0x1131, GMR_ENM, "enumChatColor", 0xa53d},
    {0x1132, GMR_STT, "staticChatOpts", 0xa53f},
    {0, 0, NULL, 0}};

/* @ 0x4cf680  the widgets, the player card and the layout */
static int piCreate(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    GMPADDR *a;
    int i;
    for (t = s_piKeys; t->key; t++) {
        if (t->cls == GMR_STT) {
            a = member(g, GMR_STT, t->id, 6);
            gmrStaticSetStyle(a, g_fontSmash26, 0x200001, 0xffffff, 0);
            if (t->text)
                gmrStaticSetText(a, t->text);
            gmrStaticSetLine(a, 0x400000, 0xffffff);
        } else if (t->cls == GMR_ENM) {
            a = member(g, GMR_ENM, t->id, 0x2006);
            gmrEnumSetup(a, t->text ? (UINT_PTR)t->text : (UINT_PTR)"", NULL, t->text ? 0.5f : 0.0f, 1);
            for (i = 0; i < 10; i++)                /* the ten chat colours, each in its own colour */
                gmrEnumSetColor(a, gmrEnumAdd(a, 0xa85e + (UINT_PTR)i, i), chatColour(i));
        } else if (t->cls == GMR_EDT) {
            a = member(g, GMR_EDT, t->id, 0x2006);
            gmrEditSetup(a, t->text ? (const char *)(UINT_PTR)t->text : "", NULL, t->text ? 0.5f : 0.0f, 1, 0);
            if (t->id != 0x1130)
                return 0;
            gmrEditSetMax(a, 10);
            gmrEditSetAlign(a, 0x10000);
        }
    }
    gmrPlayerCardCreate(g);                         /* 0x4a7050 */
    gmrPlayerCardShow(g, plrGetCurrent(), 0, 0);    /* 0x4a7280 */
    return layoutAll(g, s_piKeys, "dlgNETCREATE_PLRINFO");     /* 0x4cf9e0 */
}

/* @ 0x4cf8c0  the profile's values: its colour, its network name (empty: the profile's name) */
static int piFill(GMPGROUP *g)
{
    PLAYER *p = plrGetCurrent();
    GMPADDR *a;
    if (!p)
        return 0;
    gmrEnumSelectValue(find(g, GMR_ENM, 0x1131), p->value27e4, 0);
    if (!(a = find(g, GMR_EDT, 0x1130)))
        return 0;
    gmrEditSetText(a, p->name2[0] ? p->name2 : p->name);
    return 1;
}

/* @ 0x4cf950  the choices into the profile's record */
static int piStore(GMPGROUP *g)
{
    static char text[0x400];                        /* 0x57d8c0 */
    PLAYER *p = plrGetCurrent();
    GMPADDR *a = find(g, GMR_EDT, 0x1130);
    if (!p || !a)
        return 0;
    strncpy(p->name2, gmrEditGetText(a, text, sizeof(text)), 10);   /* (0x546630 strcpy, then the 11th byte 0) */
    p->name2[10] = 0;
    a = find(g, GMR_ENM, 0x1131);
    p->value27e4 = gmrEnumGetValue(a, gmrEnumGetIndex(a));
    return 1;
}

/* @ 0x4cf5e0  Player information */
static int plrInfoProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    switch (msg) {
    case GMP_INIT_DIALOG:
        if (!piCreate(g))
            return 0;
        piFill(g);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_TERM_DIALOG:
        piStore(g);
        destroyAll(g, s_piKeys);                    /* 0x4cf880 */
        gmrPlayerCardDestroy(g);                    /* 0x4a7590 */
        return 1;
    case 0x7c:                                      /* (0x5098d0: the shared "return 1") */
        (void)from, (void)param;
        return 1;
    case 0x273:
        piStore(g);
        return 1;
    }
    return 1;
}

static int crPage(int page, int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    if (page == CR_OPTS)
        return crOptsProc(msg, from, param, g, self);
    if (page == CR_PLR)
        return plrInfoProc(msg, from, param, g, self);
    return 1;
}

/* @ 0x4ce670 */
static int crNotify(GMPGROUP *g, GMPADDR *from, GMPADDR *self)
{
    int id = from ? from->nmb : 0, size = 0;
    void *data;
    switch (id) {
    case CR_CREATE:
        crPage(s_crPage, 0x273, NULL, NULL, g, self);
        gmRaceNetLoadSession();
        {   /* rebuild only, test aids: RCCARSRE_TRACK (the track), RCCARSRE_NETLAPS (the laps) of the session */
            const char *v = getenv("RCCARSRE_TRACK");
            if (v && v[0] >= '0' && v[0] <= '9' && !v[1])
                g_netSet.track = v[0] - '0';
            if ((v = getenv("RCCARSRE_NETLAPS")) != NULL && atoi(v) >= 1 && atoi(v) <= 99)
                g_netSet.laps = atoi(v);
        }
        gmRaceNetLocal(plrGetCurrent());
        gmRaceNetSendPlayer();
        data = gmRaceNetSessionData(&size);
        if (!gmNetHost(data, size)) {
            gmrMessageBox(g, 0xa5b2, 10000, 0, 0);
            return 1;
        }
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuNetLobbyProc);
        return 1;
    case CR_BACK:
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26b, NULL);
        return 1;
    case CR_OPTS:
    case CR_PLR:
        if (id > 0 && id != s_crPage && s_crPage > 0xfa2 && s_crPage < 0xfa5)
            gmrDialogTimer(g, 0.5f, 0x270, NULL, 0x271, (void *)(INT_PTR)id);
        return 1;
    }
    return 1;
}

/* @ 0x4ce4e0 */
int menuNetCreateProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    static float autoWait;
    GMPGROUP *g = (GMPGROUP *)user;
    switch (msg) {
    case 0x26a:
        if (param)
            gmpPushScreen(gmrDialogProc, param, 6);
        break;
    case GMP_INIT_DIALOG:
        gmrDialogHeader(g, 0x2794, CR_TITLE, 0x274f, CR_CREATE, 0x2713, CR_BACK);
        gmrDialogButton(g, 0, 0x2797, CR_OPTS, 1, 0, 1);
        gmrDialogButton(g, 1, 0x2798, CR_PLR, 1, 0, 1);
        if (plrGetCurrent())
            gsSetMode(7);
        s_crPage = CR_OPTS;
        gmrDialogSelectTab(g, 0);
        autoWait = 0.0f;
        break;
    case GMP_NOTIFY:
        if (!crNotify(g, from, self))
            return 0;
        break;
    case GMP_TIMER:
        if (autoHost() && gmpGetTopScreen() == g && autoStep(&autoWait, 2.0f)) {     /* (test aid) */
            logMsg("RCCARSRE_NETAUTO: Create");
            crNotify(g, gmpGroupFind(g, 0, CR_CREATE), self);
        }
        break;
    case 0x26b:
        gmpPopScreen(g, 1, 1, 1);
        return 0;
    case 0x271:
        crPage(s_crPage, GMP_TERM_DIALOG, NULL, NULL, g, self);
        s_crPage = (int)(INT_PTR)param;
        crPage(s_crPage, GMP_INIT_DIALOG, NULL, NULL, g, self);
        gmrDialogSelectTab(g, s_crPage - CR_OPTS);
        break;
    }
    if (s_crPage > 0xfa2 && s_crPage < 0xfa5)
        crPage(s_crPage, msg, from, param, g, self);
    return 1;
}

/* ================================ Join game (0x4cfa60) ================================ */

#define JN_TITLE 0x1004
#define JN_CONNECT 0x1005
#define JN_BACK 0x1006
#define JN_OPTS 0x1007
#define JN_PLR 0x1008
#define JN_SERV 0x1009
#define JN_TABLE 0x11fd
#define JN_SEARCH 0x11ff
#define JN_SORT 0x1200

typedef struct NETROW {             /* 0x7c bytes, 16 at 0x14a5440 */
    NETSESSION *s;                  /* +0x00 */
    int players;                    /* +0x04 */
    int maxPlayers;                 /* +0x08 */
    int track;                      /* +0x0c TRID */
    int laps;                       /* +0x10 NLAP */
    int wait;                       /* +0x14 WAIT */
    char name[0x40];                /* +0x18 */
    float age;                      /* +0x58 seconds without an answer */
    unsigned latency;               /* +0x5c */
    int maxLag;                     /* +0x60 MLAG */
    int car[3][2];                  /* +0x64 CAR1 / DET1 .. */
} NETROW;

static const LAYOUTKEY s_jnKeys[] = {           /* 0x56f6f8 */
    {0x11f9, GMR_EDT, "editServerName", 0xa604}, {0x11fa, GMR_EDT, "enumProtocol", 0xa605},
    {0x11fc, GMR_EDT, "editPort", 0xa606}, {JN_TABLE, GMR_TBL, "table", 0}, {0, 0, NULL, 0}};
static float s_jnWidths[5] = {0.2f, 0.2f, 0.2f, 0.2f, 0.2f};   /* 0x56f74c */
static float s_jnItemH = 0.15f;                                 /* 0x56f748 */
static NETROW s_rows[16];           /* 0x14a5440 */
static unsigned s_nRows;            /* 0x14a5c00 */
static unsigned s_sel = (unsigned)-1;   /* 0x14a5c04 */
static int s_jnPage;                /* 0x14a51b0 */
static unsigned s_sort = 1;         /* 0x14a5338 bits 0-4 the key, 0x20 reversed */
static char s_trackText[16][0x20];  /* 0x14a52b8 (one per row here: the cells keep pointers) */

/* @ 0x4d1270  the row of a session (the count when there is none) */
static unsigned rowOf(const NETSESSION *s)
{
    unsigned i;
    for (i = 0; i < s_nRows; i++)
        if (s_rows[i].s == s)
            return i;
    return i;
}

/* @ 0x4d10c0  a row from its session's answer: latency, the TLV (NLAP, TRID, WAIT, MLAG, CAR / DET 1 .. 3 all
 * needed), the players, the name */
static int rowRead(NETROW *r)
{
    unsigned char tmp[NET_MAX_DATA];
    int size = netSessionGetDataSize(r->s);
    const void *p = netSessionGetDataPointer(r->s, size);
    NETTLV *t;
    int k;
    static const unsigned tags[6] = {GMP_FOURCC('C', 'A', 'R', '1'), GMP_FOURCC('D', 'E', 'T', '1'),
                                     GMP_FOURCC('C', 'A', 'R', '2'), GMP_FOURCC('D', 'E', 'T', '2'),
                                     GMP_FOURCC('C', 'A', 'R', '3'), GMP_FOURCC('D', 'E', 'T', '3')};
    r->latency = netSessionGetLatencyMS(r->s);
    if (!p || size > NET_MAX_DATA)
        return 0;
    memcpy(tmp, p, (size_t)size);
    if (!(t = netTlvAttach(tmp, size)) ||
        !netTlvGet(t, GMP_FOURCC('N', 'L', 'A', 'P'), &r->laps, 4, NULL) ||
        !netTlvGet(t, GMP_FOURCC('T', 'R', 'I', 'D'), &r->track, 4, NULL) ||
        !netTlvGet(t, GMP_FOURCC('W', 'A', 'I', 'T'), &r->wait, 4, NULL) ||
        !netTlvGet(t, GMP_FOURCC('M', 'L', 'A', 'G'), &r->maxLag, 4, NULL))
        return 0;
    for (k = 0; k < 6; k++)
        if (!netTlvGet(t, tags[k], &r->car[k / 2][k & 1], 4, NULL))
            return 0;
    r->players = netSessionGetNCurPlayers(r->s);
    r->maxPlayers = netSessionGetNMaxPlayers(r->s);
    lstrcpynA(r->name, netSessionGetName(r->s), sizeof(r->name));
    if (!netSessionVersionOk(r->s)) {       /* (modern, 0.2.2: a server of another version cannot be joined) */
        char v[0x40];
        const char *sv = netSessionGetVersion(r->s);
        _snprintf(v, sizeof(v) - 1, " [v%s]", sv[0] ? sv : "0.2.1-");
        v[sizeof(v) - 1] = 0;
        if (strlen(r->name) + strlen(v) < sizeof(r->name))
            strcat(r->name, v);
    }
    if (r->track < 0 || r->track > 9)       /* (rebuild only) */
        r->track = 0;
    return 1;
}

/* @ 0x4d02b0  an answer: its row (a new one at the end), its age 0 */
static void rowUpdate(NETSESSION *s)
{
    unsigned i = rowOf(s);
    if (i == s_nRows) {
        if (s_nRows >= 16)              /* (rebuild only) */
            return;
        memset(&s_rows[i], 0, sizeof(NETROW));
        s_rows[i].s = s;
        s_nRows++;
    }
    s_rows[i].age = 0.0f;
    rowRead(&s_rows[i]);
}

/* @ 0x4d0460  the session's latency within its max lag */
static int lagOk(const NETSESSION *s)
{
    unsigned i = rowOf(s);
    if (i == s_nRows)
        return 0;
    return s_rows[i].latency <= (unsigned)s_rows[i].maxLag;
}

/* @ 0x4d04a0 */
static void rowsClear(void)
{
    s_nRows = 0;
    s_sel = (unsigned)-1;
}

/* @ 0x4d0540  the rows aged; one without an answer for 5 s goes; *changed: a shown one went */
static void rowsExpire(int *changed)
{
    unsigned i;
    int ch = 0;
    for (i = 0; i < s_nRows; i++) {
        s_rows[i].age = g_gmp.dt + s_rows[i].age;
        if (5.0f < s_rows[i].age) {
            ch = s_rows[i].wait == 0;
            if (ch) {
                if (i == s_sel)
                    s_sel = (unsigned)-1;
                else if (i < s_sel && s_sel != (unsigned)-1)
                    s_sel--;
            }
            if (i < s_nRows - 1)
                memmove(&s_rows[i], &s_rows[i + 1], (s_nRows - 1 - i) * sizeof(NETROW));
            s_nRows--;
            i--;
        }
    }
    if (changed)
        *changed = ch;
}

/* @ 0x4d12a0  the sort: 1 name, 2 players, 4 laps, 8 track, 0x10 latency; 0x20 the other way */
static int rowCompare(void *a, void *b, int flags)
{
    unsigned ia = rowOf((NETSESSION *)a), ib = rowOf((NETSESSION *)b);
    int r = 0;
    const NETROW *x, *y;
    if (!a || !b || ia == s_nRows || ib == s_nRows)
        return 0;
    x = &s_rows[ia];
    y = &s_rows[ib];
    switch (flags & 0x1f) {
    case 1:
        r = strcmp(x->name, y->name);
        break;
    case 2:
        r = x->players < y->players ? -1 : x->players > y->players;
        break;
    case 4:
        r = x->laps < y->laps ? -1 : x->laps > y->laps;
        break;
    case 8:
        r = x->track < y->track ? -1 : x->track > y->track;
        break;
    case 0x10:
        r = y->latency > x->latency ? -1 : y->latency < x->latency;
        break;
    }
    return (flags & 0x20) ? -r : r;
}

/* @ 0x4d0ef0  the table from the rows (not racing, within the max lag), the selection kept, sorted */
static void jnRefresh(GMPGROUP *g)
{
    GMPADDR *t = find(g, GMR_TBL, JN_TABLE);
    NETSESSION *selS = NULL;
    unsigned i;
    int row = 0;
    if (!t)
        return;
    if (s_nRows && s_sel < s_nRows)
        selS = s_rows[s_sel].s;
    gmrTableClear(t);
    for (i = 0; i < s_nRows; i++) {
        NETROW *r = &s_rows[i];
        if (r->wait != 0 || !lagOk(r->s))
            continue;
        gmrTableAddRow(t, s_jnItemH, r->s);
        gmrTableSetCell(t, row, 0, g_fontSmash20, 0x200001, 0xffffffffu, 0x400000, (UINT_PTR)"%s", r->name);
        trackInfo(r->track, s_trackText[i], NULL, NULL, NULL, NULL);
        gmrTableSetCell(t, row, 1, g_fontSmash20, 0x210001, 0xffffffffu, 0, (UINT_PTR)"%s", s_trackText[i]);
        gmrTableSetCell(t, row, 2, g_fontSmash20, 0x210001, 0xffffffffu, 0, (UINT_PTR)"%d/%d", r->players,
                        r->maxPlayers);
        gmrTableSetCell(t, row, 3, g_fontSmash20, 0x210001, 0xffffffffu, 0, (UINT_PTR)"%d", r->laps);
        gmrTableSetCell(t, row, 4, g_fontSmash20, 0x210001, 0xffffffffu, 0, (UINT_PTR)"%d", (int)r->latency);
        if (selS == r->s)
            gmrTableSelect(t, row);
        row++;
    }
    s_sel = rowOf((NETSESSION *)gmrTableGetSelectedData(t));
    if (s_sel == s_nRows)
        s_sel = (unsigned)-1;
    gmrTableSort(t, rowCompare, (int)s_sort);
}

/* @ 0x4d0650  the page's widgets, the Sort and Search buttons */
static int jnCreate(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    for (t = s_jnKeys; t->key; t++) {
        GMPADDR *a;
        if (t->cls == GMR_EDT) {
            int max, ro = 0;
            a = member(g, GMR_EDT, t->id, 0x2006);
            if (t->id == 0x11f9)
                max = 0x14;
            else if (t->id == 0x11fa)
                max = 0x14, ro = 1;
            else if (t->id == 0x11fc)
                max = 5;
            else
                return 0;
            if (t->text)
                gmrEditSetup(a, (const char *)(UINT_PTR)(t->text & 0xffff), NULL, 0.5f, 1, (unsigned)ro);
            gmrEditSetMax(a, max);
            gmrEditSetAlign(a, 0x10000);
        } else if (t->cls == GMR_TBL) {
            a = member(g, GMR_TBL, t->id, 0x2006);
            gmrTableSetup(a, NULL, 5, s_jnWidths, 0x500000, 1);
            gmrTableSetHeader(a, s_jnItemH, 0);
            gmrTableSetHeadCell(a, 0, g_fontSmash26, 0x100001, 0xffffffffu, 0, 0xa607);
            gmrTableSetHeadCell(a, 1, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa608);
            gmrTableSetHeadCell(a, 2, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa609);
            gmrTableSetHeadCell(a, 3, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa60a);
            gmrTableSetHeadCell(a, 4, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa60b);
        }
    }
    gmrDialogButton(g, 4, 0xa611, JN_SORT, 1, 1, 0);
    gmrDialogButton(g, 5, 0xa60c, JN_SEARCH, 1, 1, 0);
    {   /* @ 0x4d0c10  the places from dlgNETJOIN_OPTS */
        for (t = s_jnKeys; t->key; t++) {
            GMPADDR *a = find(g, t->cls, t->id);
            if (!a || !gmrDialogLayout(a, "dlgNETJOIN_OPTS", t->key))
                return 0;
            if (a->id == GMR_EDT && !gmrDialogEnumLayout(a, "dlgNETJOIN_OPTS", t->key))
                return 0;
            if (a->id == GMR_TBL && !tableLayout(a, "dlgNETJOIN_OPTS", 5, s_jnWidths, &s_jnItemH))
                return 0;
        }
    }
    return 1;
}

/* @ 0x4d09b0  the values: protocol, server name (empty: "all available"), port */
static void jnFill(GMPGROUP *g)
{
    char name[0x80], text[0x20];
    int port = 0;
    GMPADDR *a;
    gmrEditSetText(find(g, GMR_EDT, 0x11fa), protoName(0));
    a = find(g, GMR_EDT, 0x11f9);
    name[0] = 0;
    cfgGetStr("Network", "serverName", name, 0x7f);
    gmrEditSetEmpty(a, 0xa4e0);
    gmrEditSetText(a, name);
    a = find(g, GMR_EDT, 0x11fc);
    gmrEditSetForbidden(a, s_portChars);
    cfgGetInt("Network", "portNum", &port);
    gmrEditSetEmpty(a, 0xa4df);
    _snprintf(text, sizeof(text), "%d", port);
    gmrEditSetText(a, port ? text : "");
    jnRefresh(g);
}

/* @ 0x4d0dd0  server name and port into the configuration. Modern: "address:port" typed as the name sets both. */
static void jnStore(GMPGROUP *g)
{
    char name[0x80], port[0x20], *colon;
    gmrEditGetText(find(g, 0, 0x11f9), name, sizeof(name));
    gmrEditGetText(find(g, GMR_EDT, 0x11fc), port, sizeof(port));
    if ((colon = strrchr(name, ':')) != NULL && atoi(colon + 1) > 0) {
        _snprintf(port, sizeof(port), "%d", atoi(colon + 1));
        *colon = 0;
    }
    cfgSetStr("Network", "serverName", name);
    cfgSetInt("Network", "portNum", atoi(port));
}

/* @ 0x4d0b10  the page's widgets: a row chosen, Search (the rows and the table emptied, 0x4921b0), Sort */
static void jnNotify(GMPGROUP *g, GMPADDR *from, void *param)
{
    int id = from ? from->nmb : 0, one = 1;
    if (id == JN_TABLE) {
        if (param)
            s_sel = rowOf((NETSESSION *)gmrTableGetSelectedData(from));
    } else if (id == JN_SEARCH) {
        jnStore(g);
        rowsClear();
        gmrTableClear(find(g, GMR_TBL, JN_TABLE));
        gmNetSearch();
    } else if (id == JN_SORT) {
        gmpSendMsg(from, 0x268, &one, NULL);
        gmrDialogTimer(g, 0.5f, 0, NULL, 0x272, NULL);
    }
}

/* @ 0x4cfe80  the Network options page */
static int jnOptsProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    GMPADDR *a;
    int changed = 0;
    unsigned k;
    switch (msg) {
    case GMP_NOTIFY:
        jnNotify(g, from, param);
        return 1;
    case GMP_TIMER:
        rowsExpire(&changed);
        if (changed)
            jnRefresh(g);
        a = gmrDialogHeaderButton(g);
        gmpGroupSetSelectable(g, a, s_nRows != 0);
        a = gmrDialogSlotButton(g, 2);
        gmpGroupSetSelectable(g, a, s_nRows != 0 && gmrTableGetSelectedData(find(g, GMR_TBL, JN_TABLE)) != NULL);
        return 1;
    case GMP_INIT_DIALOG:
        if (!jnCreate(g))
            return 0;
        s_sort = 1;
        jnFill(g);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        jnNotify(g, find(g, GMR_BTN, JN_SEARCH), NULL);     /* the search at once */
        return 1;
    case GMP_TERM_DIALOG:
        jnStore(g);
        destroyAll(g, s_jnKeys);                            /* 0x4d0940 */
        gmpDestroyAddressPtr(find(g, GMR_BTN, JN_SEARCH));
        gmpDestroyAddressPtr(find(g, GMR_BTN, JN_SORT));
        return 1;
    case GMP_SCREEN_TOP:                /* 0x14: back on top (a box closed): searched again when rows are there */
        if (s_nRows)
            jnNotify(g, find(g, GMR_BTN, JN_SEARCH), NULL);
        jnRefresh(g);
        return 1;
    case 0x7a:                          /* the table's double click / Enter: Connect */
        if (from && from == find(g, GMR_TBL, JN_TABLE))
            gmpGroupSendMsg(g, GMP_NOTIFY, NULL, gmrDialogHeaderButton(g));
        return 1;
    case 0x273:
        jnStore(g);
        return 1;
    case 1000:
        rowUpdate((NETSESSION *)param);
        jnRefresh(g);
        return 1;
    case 0x26f:
        gmpSendMsg(find(g, GMR_BTN, JN_SEARCH), 0x267, NULL, NULL);
        gmpSendMsg(find(g, GMR_BTN, JN_SORT), 0x267, NULL, NULL);
        return 1;
    case 0x270:
        gmpSendMsg(find(g, GMR_BTN, JN_SEARCH), 0x268, NULL, NULL);
        gmpSendMsg(find(g, GMR_BTN, JN_SORT), 0x268, NULL, NULL);
        return 1;
    case 0x272: {                       /* the next sort key */
        static const unsigned text[0x11] = {0, 0xa611, 0xa612, 0, 0xa610, 0, 0, 0, 0xa613, 0, 0, 0, 0, 0, 0, 0,
                                            0xa60f};
        int on = 1;
        k = (s_sort & 0x1f) << 1;
        if (!(k & 0x1f))
            k = 1;
        s_sort = (s_sort & ~0x1fu) | k;
        jnRefresh(g);
        a = find(g, GMR_BTN, JN_SORT);
        if ((s_sort & 0x1f) <= 0x10 && text[s_sort & 0x1f])
            gmrButtonSetText(a, text[s_sort & 0x1f]);
        gmpSendMsg(a, 0x267, &on, NULL);
        return 1;
    }
    }
    return 1;
}

/* @ 0x4d1430  Server info (interim: not rebuilt) */
static int servInfoProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    (void)from, (void)param, (void)g, (void)self;
    if (msg == GMP_INIT_DIALOG)
        logLevel(2, "Network: the Server info page (0x4d1430) is not rebuilt\n");
    return 1;
}

static int jnPage(int page, int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    if (page == JN_OPTS)
        return jnOptsProc(msg, from, param, g, self);
    if (page == JN_PLR)
        return plrInfoProc(msg, from, param, g, self);
    if (page == JN_SERV)
        return servInfoProc(msg, from, param, g, self);
    return 1;
}

/* @ 0x4cfd00 */
static void jnConnect(GMPGROUP *g, GMPADDR *self)
{
    NETSESSION *s;
    jnPage(s_jnPage, 0x273, NULL, NULL, g, self);
    s = s_sel < s_nRows ? s_rows[s_sel].s : NULL;      /* 0x4d0310 */
    if (!s)
        return;
    if (!lagOk(s)) {
        gmrMessageBox(g, 0xa5d5, 10000, 0, 0);
        return;
    }
    gmRaceNetLocal(plrGetCurrent());
    gmRaceNetSendPlayer();
    if (!gmNetConnect(s)) {
        gmrMessageBox(g, 0xa5d4, 10000, 0, 0);
        gmRaceNetLocalEnd(plrGetCurrent());
        return;
    }
    gmrMessageBox(g, 0xa5d3, 0x274e, 0, 0x274e);
}

static int jnNotifyScreen(GMPGROUP *g, GMPADDR *from, GMPADDR *self)
{
    int id = from ? from->nmb : 0;
    switch (id) {
    case JN_CONNECT:
        jnConnect(g, self);
        return 1;
    case JN_BACK:
        gmNetSearchCancel();
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26b, NULL);
        return 1;
    case JN_OPTS:
    case JN_PLR:
    case JN_SERV:
        if (id > 0 && id != s_jnPage && s_jnPage > 0x1006 && s_jnPage < 0x100a)
            gmrDialogTimer(g, 0.5f, 0x270, NULL, 0x271, (void *)(INT_PTR)id);
        return 1;
    }
    return 1;
}

/* @ 0x4cfa60 */
int menuNetJoinProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    static float autoWait;
    GMPGROUP *g = (GMPGROUP *)user;
    int st;
    switch (msg) {
    case 0x26a:
        if (param)
            gmpPushScreen(gmrDialogProc, param, 6);
        break;
    case GMP_TIMER:
        if (s_jnPage != JN_OPTS)
            rowsExpire(NULL);
        if (autoJoin() && s_nRows > 0 && gmpGetTopScreen() == g && autoStep(&autoWait, 1.5f)) {     /* (test aid) */
            GMPADDR *t = find(g, GMR_TBL, JN_TABLE);
            if (t && gmrTableRowCount(t) > 0) {
                gmrTableSelect(t, 0);
                s_sel = rowOf((NETSESSION *)gmrTableGetSelectedData(t));
                logMsg("RCCARSRE_NETAUTO: Connect to \"%s\"", s_sel < s_nRows ? s_rows[s_sel].name : "?");
                jnConnect(g, self);
            } else
                autoWait = 0.0f;
        }
        break;
    case GMP_NOTIFY:
        if (!jnNotifyScreen(g, from, self))
            return 0;
        break;
    case GMP_INIT_DIALOG:
        gmrDialogHeader(g, 0x2795, JN_TITLE, 0x2750, JN_CONNECT, 0x2713, JN_BACK);
        gmrDialogButton(g, 0, 0x279a, JN_OPTS, 1, 0, 1);
        gmrDialogButton(g, 1, 0x279b, JN_PLR, 1, 0, 1);
        gmrDialogButton(g, 2, 0x279c, JN_SERV, 1, 0, 1);
        if (plrGetCurrent())
            gsSetMode(8);
        rowsClear();
        s_jnPage = JN_OPTS;
        autoWait = 0.0f;
        if (autoJoin()) {               /* (test aid: the address typed in) */
            char host[0x80], *colon;
            lstrcpynA(host, autoJoin(), sizeof(host));
            if ((colon = strrchr(host, ':')) != NULL) {
                cfgSetInt("Network", "portNum", atoi(colon + 1));
                *colon = 0;
            }
            cfgSetStr("Network", "serverName", host);
        }
        gmrDialogSelectTab(g, 0);
        break;
    case GMP_SCREEN_TOP:                /* (test aid: back on top - e.g. after a kick - the join runs again) */
        if (autoJoin() && autoWait < 0.0f && !netSessionGetActive() && !netRefuseText()[0])
            autoWait = 0.0f;
        break;
    case 0x266:                         /* the "Connecting..." box's Cancel */
        if (param && *(const int *)param == 0x274e)
            gmNetConnectCancel();
        break;
    case 1000:
        rowUpdate((NETSESSION *)param);
        break;
    case 0x26b:
        gmpPopScreen(g, 1, 1, 1);
        return 0;
    case 0x271:
        jnPage(s_jnPage, GMP_TERM_DIALOG, NULL, NULL, g, self);
        s_jnPage = (int)(INT_PTR)param;
        jnPage(s_jnPage, GMP_INIT_DIALOG, NULL, NULL, g, self);
        gmrDialogSelectTab(g, s_jnPage - JN_OPTS);
        break;
    case 0x3ea:                         /* the connect is done */
        st = netSessionGetConnectSt((NETSESSION *)param);
        if (st == NETCONN_ESTABLISHED || st == NETCONN_REFUSED || st == NETCONN_ERROR)
            netJoinDone();              /* (modern: a join from Discord ends its join mode, netupnp.c) */
        if (st == NETCONN_ESTABLISHED) {
            gmpPopScreen(gmpGetTopScreen(), 1, 1, 1);
            gmpPushScreen(gmrDialogProc, (void *)menuNetLobbyProc, 6);
        } else if (st == NETCONN_REFUSED || st == NETCONN_ERROR) {
            gmpPopScreen(gmpGetTopScreen(), 1, 1, 1);
            if (st == NETCONN_REFUSED && netRefuseText()[0]) {      /* (modern: the host's reason, e.g. a ban) */
                static char why[0x100];
                _snprintf(why, sizeof(why) - 1, "%s\n%s", (const char *)crsConvertPtr(0xa5d2), netRefuseText());
                gmrMessageBox(g, (UINT_PTR)why, 10000, 0, 0);
            } else
                gmrMessageBox(g, 0xa5d2, 10000, 0, 0);
            autoWait = g_netCfg.autoMode[0] && strstr(g_netCfg.autoMode, ":retry") ? 0.0f : -1.0f;
        }
        break;
    }
    if (s_jnPage > 0x1006 && s_jnPage < 0x100a && msg != 1000)
        jnPage(s_jnPage, msg, from, param, g, self);
    else if (msg == 1000 && s_jnPage == JN_OPTS)
        jnPage(s_jnPage, msg, from, param, g, self);
    return 1;
}

/* ================================ the lobby (0x4d9bb0) ================================ */

#define LB_TITLE 0x13ec
#define LB_RACE 0x13ed
#define LB_DISC 0x13ee
#define LB_SUM 0x13ef
#define LB_MAP 0x13f0
#define LB_CAR 0x13f1
#define LB_CHAT 0x13f2
#define LB_RESTR 0x13f3
#define LB_OPTIONS 0x13f4
#define RS_LAPS 0x1450
#define RS_TRACK 0x1451
#define RS_TABLE 0x1452
#define RS_CHAT 0x1454
#define RS_EDIT 0x1455
#define RS_KICK 0x1456
#define RS_WEATHER 0x1457                /* (modern: the host's weather row, 2026-12-03) */
#define RS_MODE 0x1458                   /* (modern: the host's game mode row, 2026-12-07) */

typedef struct NETCHATMSG {         /* net id 6, 0x4c bytes (0x4adcf0's arguments) */
    char text[0x3c];                /* +0x00 */
    int split;                      /* +0x3c */
    int colour1;                    /* +0x40 */
    int colour2;                    /* +0x44 */
    int prio;                       /* +0x48 */
} NETCHATMSG;

static int s_lbPage;                /* 0x14aa1ac */
static int s_lbJoin;                /* 0x14aa1b0 the host's "JOIN" came */
static int s_lbWaitStart;           /* 0x14aa1b4 the host pressed Race: waiting for every flag 4 */
static NETCHATMSG s_lbLine;         /* 0x14aa160 */
static int s_lbLost;                /* (test aid) the session-lost box is up */
static float s_lbLostWait;

static const LAYOUTKEY s_rsKeys[] = {           /* 0x570488 */
    {RS_LAPS, GMR_ENM, "enumNLaps", 0xa798}, {RS_TRACK, GMR_ENM, "enumTrack", 0xa79a},
    {RS_TABLE, GMR_TBL, "table", 0}, {RS_CHAT, GMR_CHA, "chat", 0}, {RS_EDIT, GMR_EDT, "editChat", 0},
    {0, 0, NULL, 0}};
static float s_rsWidths[7] = {0.2f, 0.2f, 0.2f, 0.1f, 0.1f, 0.1f, 0.1f};      /* 0x5704fc */
static float s_rsItemH = 0.15f;                                                /* 0x5704f8 */
static int s_rsTrack, s_rsLaps;     /* 0x14aa4ec / 0x14aa4c0 */
static int s_rsWeather = -1;        /* (modern: the weather row's shown value) */
static int s_rsMode = -1;           /* (modern: the game mode row's shown value: 0 race, i + 1 mode i) */
static char s_rsModeNames[MODE_MAX][64];
static int s_rsModeTrack = -1;      /* (modern, API 1.24: the track the Mode row's entries were made for) */
static void *s_rsSel;               /* 0x14aa4e8 the selected row's record */
static unsigned s_rsChanged;        /* 0x14aa5f0: 1 laps, 2 track (the announcement pending) */
static char s_rsChatTitle[0x40];    /* 0x14aa4f0 */
static char s_rsTrackText[0x20];    /* 0x14aa4c4 */

/* @ 0x4e8850  a chat colour (10), else white */
static unsigned chatColour(int i)
{
    static const unsigned c[10] = {0xf54545, 0xf5b515, 0x1cff1c, 0xffff, 0xb5b33b, 0x8368b3, 0xb5a1, 0x4343ff,
                                   0xff48ff, 0xffff23};     /* 0x571a68 */
    return (unsigned)i < 10 ? c[i] : 0xffffff;
}

/* @ 0x4dd230 */
static const char *carName(int car)
{
    if (car == 0)
        return (const char *)crsConvertPtr(0xa7ff);
    if (car == 1)
        return (const char *)crsConvertPtr(0xa800);
    if (car == 2)
        return (const char *)crsConvertPtr(0xa801);
    return "";
}

/* @ 0x4dd020  the players' table */
static void rsTable(GMPGROUP *g)
{
    GMPADDR *t = find(g, GMR_TBL, RS_TABLE);
    int n, i, k;
    if (!t)
        return;
    gmrTableClear(t);
    n = gmRaceNetCount();
    for (i = 0; i < n; i++) {
        unsigned col = chatColour(gmRaceNetGetColour(i));
        gmrTableAddRow(t, s_rsItemH, gmRaceNetRec(i));
        gmrTableSetCell(t, i, 1, g_fontSmash20, 0x200001, col, 0x400000, (UINT_PTR)"%s", gmRaceNetShownName(i));
        {   /* (modern: an added car / body by its name when this machine has it) */
            static char lookName[6][64];
            int look = modCarForNet(gmRaceNetGetLook(i), gmRaceNetGetCar(i));
            lookName[i % 6][0] = 0;
            if (look > 2)
                modLookName(look, lookName[i % 6], sizeof(lookName[0]));
            gmrTableSetCell(t, i, 2, g_fontSmash20, 0x210001, 0xffffff, 0, (UINT_PTR)"%s",
                            lookName[i % 6][0] ? lookName[i % 6] : carName(gmRaceNetGetCar(i)));
        }
        for (k = 0; k < 3; k++)
            gmrTableSetCell(t, i, 3 + k, g_fontSmash20, 0x210001, 0xffffff, 0, (UINT_PTR)"%i", gmRaceNetGetPart(i, k));
        gmrTableSetCell(t, i, 6, g_fontSmash20, 0x210001, 0xffffff, 0, (UINT_PTR)"%s",
                        (const char *)crsConvertPtr(gmRaceNetIsReady(i) ? 0xa7a3 : 0xa7a4));
    }
    k = gmrTableFindData(t, s_rsSel);
    if (k < 0)
        s_rsSel = gmrTableGetSelectedData(t);
    else if (s_rsSel)
        gmrTableSelect(t, k);
}

/* @ 0x4dd2f0  the host's Kick: selectable for another player's row */
static void rsKickState(GMPGROUP *g)
{
    GMPADDR *b;
    NETREC *r;
    if (gsGetMode() != 7 || !(b = gmrDialogSlotButton(g, 7)))
        return;
    r = (NETREC *)gmrTableGetSelectedData(find(g, GMR_TBL, RS_TABLE));
    gmpGroupSetSelectable(g, b, r && r->type != 1);
}

/* modern (game modes in the network, 2026-12-07; not in the original): the Mode row's value of the session's mode
 * ('MODE', gmnet.c): 0 the race, i + 1 the registered mode i; a mode this machine does not have (or a hidden one,
 * started by its mod only) shows as the race */
static int rsModeValue(void)
{
    int i = modeFindId(gmRaceNetGetMode());
    return gmRaceNetGetMode()[0] && i >= 0 && !modeDef(i)->hidden ? i + 1 : 0;
}

/* modern (API 1.24, registerMode's tracks; 2026-12-11): the Mode row offers Race and the modes offered on the
 * session's track; remade when the track changes (the host's row, a /map, a client following the session) */
static void rsModeFill(GMPGROUP *g)
{
    static const char *const race[4] = {"Race", "Verseny", "\xc3\xee\xed\xea\xe0", "Wy\x9c" "cig"};
    GMPADDR *a = find(g, GMR_ENM, RS_MODE);
    int l = luaLangIndex(), i, n = modeCount(), track = gmRaceNetGetTrack();
    if (!a || track == s_rsModeTrack)
        return;
    if (l < 0 || l > 3)
        l = 0;
    s_rsModeTrack = track;
    if (gsGetMode() == 7)
        netAdminModeTrackCheck();       /* (the host: a mode not offered here goes back to the race) */
    gmrEnumClear(a);
    gmrEnumAdd(a, (UINT_PTR)race[l], 0);
    for (i = 0; i < n && i < MODE_MAX; i++) {
        if (modeDef(i)->hidden || !modeOnTrack(modeDef(i), track))
            continue;
        modeNameForGame(modeDef(i), s_rsModeNames[i], sizeof(s_rsModeNames[i]));
        gmrEnumAdd(a, (UINT_PTR)s_rsModeNames[i], i + 1);
    }
    s_rsMode = rsModeValue();
    gmrEnumSelectValue(a, s_rsMode, 0);
}

/* @ 0x4dd270  a client's choices follow the session's */
static void rsFollow(GMPGROUP *g)
{
    rsModeFill(g);                      /* (modern, API 1.24) */
    if (gmRaceNetGetTrack() != s_rsTrack) {
        s_rsTrack = gmRaceNetGetTrack();
        gmrEnumSelect(find(g, GMR_ENM, RS_TRACK), s_rsTrack, 1);
    }
    if (gmRaceNetGetLaps() != s_rsLaps) {
        s_rsLaps = gmRaceNetGetLaps();
        gmrEnumSelectValue(find(g, GMR_ENM, RS_LAPS), s_rsLaps, 1);
    }
    if (find(g, GMR_ENM, RS_WEATHER) && gmRaceNetGetWeather() != s_rsWeather) {    /* (modern) */
        s_rsWeather = gmRaceNetGetWeather();
        gmrEnumSelectValue(find(g, GMR_ENM, RS_WEATHER), s_rsWeather, 1);
    }
    if (find(g, GMR_ENM, RS_MODE) && rsModeValue() != s_rsMode) {             /* (modern: a /mode too) */
        s_rsMode = rsModeValue();
        gmrEnumSelectValue(find(g, GMR_ENM, RS_MODE), s_rsMode, 1);
    }
}

/* modern: an added row (Weather, Mode) "steps" row steps (the track's to the laps') under the laps; the table's top
 * moves down as much as the row overlaps it */
static void rsPlaceRow(GMPGROUP *g, GMPADDR *a, int steps)
{
    GMPADDR *ref = find(g, GMR_ENM, RS_LAPS), *trk = find(g, GMR_ENM, RS_TRACK), *tbl = find(g, GMR_TBL, RS_TABLE);
    float r[4], q[4], h;
    if (!ref)
        return;
    gmpGetRect(ref, r);
    h = r[3] - r[1];
    if (trk) {
        gmpGetRect(trk, q);
        if (r[1] - q[1] > h * 0.5f)
            h = r[1] - q[1];
    }
    r[1] += h * steps;
    r[3] += h * steps;
    gmpSetRect(a, r);
    if (tbl) {
        gmpGetRect(tbl, q);
        if (q[1] < r[3] + h * 0.3f && q[3] > r[3] + h * 2.0f) {
            q[1] = r[3] + h * 0.3f;
            gmpSetRect(tbl, q);
        }
    }
}

/* @ 0x4dc700  the page's widgets (the host's choices selectable, a client's not) */
static int rsCreate(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    unsigned flags = gsGetMode() == 7 ? 0x2006 : 6;
    char text[0x100];                   /* (0x20 in the original; an added track's name is longer) */
    int i, rows;
    for (t = s_rsKeys; t->key; t++) {
        GMPADDR *a;
        if (t->cls == GMR_ENM) {
            a = member(g, GMR_ENM, t->id, flags);
            if (t->text)
                gmrEnumSetup(a, t->text & 0xffff, NULL, 0.5f, 1);
            else
                gmrEnumSetup(a, (UINT_PTR)"", NULL, 0.0f, 1);
            if (t->id == RS_LAPS) {         /* 0x4dcf90; the network session accepts 1 .. 99 laps */
                char lapsText[4];
                for (i = 1; i <= 99; i++) {
                    _snprintf(lapsText, sizeof(lapsText), "%d", i);
                    gmrEnumAdd(a, (UINT_PTR)lapsText, i);
                }
            } else
                /* (modern, 2026-12-04: the added tracks after the game's ten, track 10 + n = the item's index;
                 * gmnet.c sends their id as 'MTRK') */
                for (i = 0; i < 10 + modTrackCount(); i++) {
                    text[0] = 0;
                    trackInfo(i, text, NULL, NULL, NULL, NULL);
                    gmrEnumAdd(a, (UINT_PTR)text, i);
                }
        } else if (t->cls == GMR_CHA) {
            a = member(g, GMR_CHA, RS_CHAT, 6);
        } else if (t->cls == GMR_EDT) {
            a = member(g, GMR_EDT, t->id, 0x2006);
            _snprintf(s_rsChatTitle, sizeof(s_rsChatTitle), "%s%s", gmRaceNetName(0),
                      (const char *)crsConvertPtr(0xa799));
            gmrEditSetup(a, s_rsChatTitle, NULL, 0.6f, 1, 0);
            gmrEditSetMax(a, 0x3c);
            gmrEditSetEmpty(a, 0x1c);
        } else if (t->cls == GMR_TBL) {
            a = member(g, GMR_TBL, t->id, 0x2006);
            gmrTableSetup(a, NULL, 7, s_rsWidths, 0x500000, 0);
            gmrTableSetHeader(a, s_rsItemH, 0);
            gmrTableSetHeadCell(a, 1, g_fontSmash26, 0x100001, 0xffffffffu, 0, 0xa79c);
            gmrTableSetHeadCell(a, 2, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa79d);
            gmrTableSetHeadCell(a, 3, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa79f);
            gmrTableSetHeadCell(a, 4, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa7a0);
            gmrTableSetHeadCell(a, 5, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa7a1);
            gmrTableSetHeadCell(a, 6, g_fontSmash26, 0x110001, 0xffffffffu, 0, 0xa7a2);
            rsTable(g);
        }
    }
    {   /* @ 0x4dcd50  the places (dlgWAITPLAYERS_RACESUM; the table's heights and widths) */
        for (t = s_rsKeys; t->key; t++) {
            GMPADDR *a = find(g, t->cls, t->id);
            if (!a || !gmrDialogLayout(a, "dlgWAITPLAYERS_RACESUM", t->key))
                return 0;
            if ((a->id == GMR_EDT || a->id == GMR_ENM) && !gmrDialogEnumLayout(a, "dlgWAITPLAYERS_RACESUM", t->key))
                return 0;
        }
        tableLayout(find(g, GMR_TBL, RS_TABLE), "dlgWAITPLAYERS_RACESUM", 7, s_rsWidths, &s_rsItemH);
    }
    rows = 0;
    if (weatherRowShown()) {        /* (modern, 2026-12-03: the host's Weather row under the laps; a client's follows
                                     * the session's 'WTHR' / 'WTID', gmnet.c; the values as the Quick race's: Default
                                     * and the mods' weathers, menuracesum.c) */
        static const char *const label[4] = {"Weather", "Id\xf5j\xe1r\xe1s", "\xcf\xee\xe3\xee\xe4\xe0", "Pogoda"};
        int l = luaLangIndex();
        GMPADDR *a = member(g, GMR_ENM, RS_WEATHER, flags);
        if (l < 0 || l > 3)
            l = 0;
        gmrEnumSetup(a, (UINT_PTR)label[l], NULL, 0.5f, 1);
        for (i = 0; i < weatherCount(); i++)
            gmrEnumAdd(a, (UINT_PTR)weatherRowName(i), i);
        rsPlaceRow(g, a, ++rows);
        s_rsWeather = -1;
    }
    {   /* (modern, 2026-12-07: the host's Mode row (Aeralise's wish: "a gamemode switch in the multiplayer lobby"; /mode
         * was the only way) when a mod registered a mode: Race, then the modes as the Quick race's row,
         * menuracesum.c; a client's follows the session's 'MODE') */
        static const char *const label[4] = {"Mode", "M\xf3" "d", "\xd0\xe5\xe6\xe8\xec", "Tryb"};
        static const char *const race[4] = {"Race", "Verseny", "\xc3\xee\xed\xea\xe0", "Wy\x9c" "cig"};
        int l = luaLangIndex(), n = modeCount(), shown = 0;
        for (i = 0; i < n && i < MODE_MAX; i++)
            if (!modeDef(i)->hidden)
                shown++;
        if (shown > 0) {
            GMPADDR *a = member(g, GMR_ENM, RS_MODE, flags);
            if (l < 0 || l > 3)
                l = 0;
            gmrEnumSetup(a, (UINT_PTR)label[l], NULL, 0.5f, 1);
            gmrEnumAdd(a, (UINT_PTR)race[l], 0);
            s_rsModeTrack = -1;         /* (the entries: rsModeFill, the session's track's modes, API 1.24) */
            rsModeFill(g);
            rsPlaceRow(g, a, ++rows);
            s_rsMode = -1;
        }
    }
    /* 0x4dc9bd: the untimed box, framed (drawn by the dialog's 0x265 in the message box's panel, chat.c) */
    chatSetupWidget(find(g, GMR_CHA, RS_CHAT), 1, g_fontSmash20, 0x100001, 3, 3, 0x10000, 10.0f, 1);
    return 1;
}

/* @ 0x4dca60  the choices show the session's track and laps */
static void rsShow(GMPGROUP *g)
{
    s_rsTrack = gmRaceNetGetTrack();
    gmrEnumSelect(find(g, GMR_ENM, RS_TRACK), s_rsTrack, 0);
    s_rsLaps = gmRaceNetGetLaps();
    gmrEnumSelectValue(find(g, GMR_ENM, RS_LAPS), s_rsLaps, 0);
    if (find(g, GMR_ENM, RS_WEATHER)) {     /* (modern) */
        s_rsWeather = gmRaceNetGetWeather();
        gmrEnumSelectValue(find(g, GMR_ENM, RS_WEATHER), s_rsWeather, 0);
    }
    if (find(g, GMR_ENM, RS_MODE)) {        /* (modern) */
        s_rsModeTrack = -1;
        rsModeFill(g);
        s_rsMode = rsModeValue();
        gmrEnumSelectValue(find(g, GMR_ENM, RS_MODE), s_rsMode, 0);
    }
}

/* @ 0x4dcad0  the host's choices into the session */
static void rsStore(GMPGROUP *g)
{
    GMPADDR *a = find(g, GMR_ENM, RS_TRACK);
    gmRaceNetSetTrack(gmrEnumGetIndex(a));
    a = find(g, GMR_ENM, RS_LAPS);
    gmRaceNetSetLaps(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
    if ((a = find(g, GMR_ENM, RS_WEATHER)) != NULL)  /* (modern) */
        gmRaceNetSetWeather(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
    s_rsChanged = 0;
}

/* @ 0x4dcb30 */
static void rsNotify(GMPGROUP *g, GMPADDR *from, void *param)
{
    GMPADDR *a;
    NETREC *r;
    switch (from ? from->nmb : 0) {
    case RS_LAPS:
        s_rsChanged |= 1;
        gmpSetTimer(g->addr, 0x400, 2.0f, NULL, 0, g->addr, 1);
        a = find(g, GMR_ENM, RS_LAPS);
        gmRaceNetSetLaps(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
        break;
    case RS_TRACK:
        s_rsChanged |= 2;
        gmpSetTimer(g->addr, 0x400, 2.0f, NULL, 0, g->addr, 1);
        gmRaceNetSetTrack(gmrEnumGetIndex(find(g, GMR_ENM, RS_TRACK)));
        rsModeFill(g);                  /* (modern, API 1.24) */
        break;
    case RS_WEATHER:                    /* (modern: the host's weather, to every player through the session) */
        a = find(g, GMR_ENM, RS_WEATHER);
        gmRaceNetSetWeather(gmrEnumGetValue(a, gmrEnumGetIndex(a)));
        s_rsWeather = gmRaceNetGetWeather();
        logMsg("Network: the host chose the weather %i", s_rsWeather);
        break;
    case RS_MODE: {                     /* (modern: the host's game mode, as /mode: to every player through the session) */
        int v;
        char name[64], line[0x80];
        a = find(g, GMR_ENM, RS_MODE);
        v = gmrEnumGetValue(a, gmrEnumGetIndex(a));
        if (v == s_rsMode)
            break;
        s_rsMode = v;
        if (v > 0 && v <= modeCount()) {
            gmRaceNetSetMode(modeDef(v - 1)->id);
            modeNameForGame(modeDef(v - 1), name, sizeof(name));
        } else {
            gmRaceNetSetMode("");
            lstrcpynA(name, "race", sizeof(name));
        }
        _snprintf(line, sizeof(line) - 1, "game mode: %s", name);
        line[sizeof(line) - 1] = 0;
        netAdminSay(line);
        logMsg("Network: the host chose the game mode %s", gmRaceNetGetMode()[0] ? gmRaceNetGetMode() : "(race)");
        break;
    }
    case RS_TABLE:
        s_rsSel = gmrTableGetSelectedData(from);
        if (gsGetMode() == 7)
            rsKickState(g);
        break;
    case RS_EDIT: {                     /* a chat line: "name>text" in the player's colour, to everybody */
        const char *text = (const char *)param;
        if (!text || !text[0])
            break;
        netChatSubmit(text);            /* (modern: a "/command" goes to the server features, netadmin.c) */
        gmrEditSetEmpty(from, 0x1c);
        gmrEditSetText(from, "");
        break;
    }
    case RS_KICK:
        r = (NETREC *)gmrTableGetSelectedData(find(g, GMR_TBL, RS_TABLE));
        if (r) {
            if (r->type == 1) {
                gmrMessageBox(g, 0xa79b, 10000, 0, 0);
                break;
            }
            netPlayerKill(r->player);
            r->flags |= 0x10000;
        }
        break;
    }
}

/* @ 0x4dc410  the Race summary page */
static int rsProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    int mode = gsGetMode();
    switch (msg) {
    case GMP_TERM_DIALOG:
        if (mode == 7) {
            gmpSendMsg(g->addr, 0x400, NULL, g->addr);
            gmpDestroyAddressPtr(gmrDialogSlotButton(g, 7));
            rsStore(g);
        } else
            rsFollow(g);
        destroyAll(g, s_rsKeys);            /* 0x4dca20 */
        /* (modern, fix 2026-12-10, Aeralise's report: the added Weather / Mode rows are not in s_rsKeys, so they
         * stayed in the dialog and were drawn over the Map and info / Car setup / Chat / Car restrictions pages) */
        if (find(g, GMR_ENM, RS_WEATHER))
            gmpDestroyAddressPtr(find(g, GMR_ENM, RS_WEATHER));
        if (find(g, GMR_ENM, RS_MODE))
            gmpDestroyAddressPtr(find(g, GMR_ENM, RS_MODE));
        return 1;
    case GMP_TIMER:
        rsFollow(g);                    /* (mode 7 too, rebuild: a /map or a passed votemap changed the session) */
        return 1;
    case GMP_INIT_DIALOG:
        if (mode == 7)
            gmrDialogButton(g, 7, 0xa797, RS_KICK, 1, 1, 0);
        if (!rsCreate(g))
            return 0;
        rsShow(g);
        if (mode == 7) {
            gmpSendMsg(gmrDialogSlotButton(g, 7), 0x267, NULL, NULL);
            rsKickState(g);
        } else
            rsFollow(g);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_NOTIFY:
        rsNotify(g, from, param);
        return 1;
    case 0x270:
        if (mode == 7)
            gmpSendMsg(gmrDialogSlotButton(g, 7), 0x268, NULL, NULL);
        return 1;
    case 0x3e9:
        if (mode == 8)
            rsFollow(g);
        return 1;
    case 0x3ec:
    case 0x3ed:
    case 0x3ee:
        rsTable(g);
        return 1;
    case 0x400:                         /* the host's changes announced */
        if (s_rsChanged & 2) {
            trackInfo(gmRaceNetGetTrack(), s_rsTrackText, NULL, NULL, NULL, NULL);
            chatLine(0, 0x4ef6, s_rsTrackText);
        }
        if (s_rsChanged & 1)
            chatLine(0, 0x4ef7, gmRaceNetGetLaps());
        s_rsChanged = 0;
        return 1;
    case 0x401:
        if (mode == 7)
            rsStore(g);
        return 1;
    }
    return 1;
}

/* @ 0x4dbc40  the lobby's Chat page (dlgWAITPLAYERS_CHAT): the chat box and its line (0x1518 -> 0x4dc100: the line
 * to everybody, net id 6); the page's 0x27f (the line's text as it changes) and 0x401 (0x4dc070) store; 0x400
 * (0x570438 once): the line 0x4eeb (">%s changed chat color"). Interim: the chat colour choice (enumColor) and the name entry
 * (editName) of the page are not rebuilt (the name is the session's, PlayerName / the profile's); the ids of the
 * box (0x1516) and the colour / name widgets are not read from the binary (H: the box's). */
#define CH_CHAT 0x1516
#define CH_EDIT 0x1518
static int chProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    static const LAYOUTKEY keys[] = {{CH_CHAT, GMR_CHA, "chat", 0}, {CH_EDIT, GMR_EDT, "editChat", 0}, {0, 0, NULL, 0}};
    static int announced;               /* 0x570438 */
    GMPADDR *a;
    switch (msg) {
    case GMP_INIT_DIALOG:
        member(g, GMR_CHA, CH_CHAT, 6);
        a = member(g, GMR_EDT, CH_EDIT, 0x2006);
        gmrEditSetup(a, s_rsChatTitle[0] ? s_rsChatTitle : gmRaceNetName(0), NULL, 0.25f, 1, 0);
        gmrEditSetMax(a, 0x3c);
        gmrEditSetEmpty(a, 0x1c);
        layoutAll(g, keys, "dlgWAITPLAYERS_CHAT");
        /* 0x4dbd70: 50 messages, 14 lines, framed (its scroll bar 0x4adb40(.., 0x151c, 0.04): not rebuilt) */
        chatSetupWidget(find(g, GMR_CHA, CH_CHAT), 1, g_fontSmash20, 0x100001, 0x32, 0xe, 0x10000, 10.0f, 1);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        if (!announced) {
            chatLine(0, 0x4eeb, gmRaceNetName(0));
            announced = 1;
        }
        return 1;
    case GMP_TERM_DIALOG:
        destroyAll(g, keys);
        return 1;
    case GMP_NOTIFY:
        if (from && from->nmb == CH_EDIT && param && ((const char *)param)[0]) {
            netChatSubmit((const char *)param);
            gmrEditSetText(from, "");
        }
        return 1;
    }
    return 1;
}

/* the "name>" title of a page's chat line (0x56cd04 "%s%s": the name and 0xa799 ">") */
static void chatTitle(char *out, int size)
{
    _snprintf(out, (size_t)size, "%s%s", gmRaceNetName(0), (const char *)crsConvertPtr(0xa799));
    out[size - 1] = 0;
}

/* a page's chat line typed: "name>text" in the player's colour to everybody (0x4db710 / 0x4dac40: chatSend; the
 * rebuild's modern "/command" path as on the Race summary page) */
static void pageChat(GMPADDR *edit, const char *text)
{
    if (!text || !text[0])
        return;
    netChatSubmit(text);
    gmrEditSetText(edit, "");
}

/* ================= Car setup 0x4daf80 (dlgWAITPLAYERS_CARSETUP) =================
 * The player's car, booster, engine and tires (enums 0x14b4 .. 0x14b7), the chat box and line, and the Skin enum
 * (0x14ba) below the three upgrade rows; the car preview of the garage's block (0x49ee70 with the split screen's
 * place 0x14b4, 0x49efd0 with the chosen parts). The original resets the car to the first (0x4a7cb0(0)) whenever
 * the page opens and makes the four original enums unselectable (0x43f5a0(.., 0)); modern [Network] NetCarChoice=1
 * (the default): the car stays, the enums can be used, and a choice outside the host's Car restrictions is taken
 * back to the nearest allowed one. The Skin enum replaces the original one-way "Next skin" button and lives only
 * for this page (created and destroyed with its widgets). */
#define CS_BOOST 0x14b4
#define CS_RESON 0x14b5
#define CS_TIRES 0x14b6
#define CS_CAR 0x14b7
#define CS_CHAT 0x14b8
#define CS_EDIT 0x14b9
#define CS_SKIN 0x14ba
static const LAYOUTKEY s_csKeys[] = {                                   /* 0x570320 */
    {CS_BOOST, GMR_ENM, "enumBoost", 0xa7f8}, {CS_RESON, GMR_ENM, "enumReson", 0xa7f9},
    {CS_TIRES, GMR_ENM, "enumTires", 0xa7fa}, {CS_CAR, GMR_ENM, "enumCar", 0}, {CS_CHAT, GMR_CHA, "chat", 0},
    {CS_EDIT, GMR_EDT, "editChat", 0}, {CS_SKIN, GMR_ENM, "enumSkin", 0}, {0, 0, NULL, 0}};
static const int s_csParts[3] = {CS_BOOST, CS_RESON, CS_TIRES};         /* 0x5703a0 */
static int s_csSkin;                /* 0x14aa2b8 the skin shown (the page's own, from 0) */
static int s_csLook = -1;           /* (modern: the added car / body chosen, modcars.c look; -1 / 0 .. 2 none) */
static unsigned s_csChanged;        /* 0x14aa3bc 1 the car, 2 a part changed (announced by 0x400) */
static char s_csTitle[0x20];        /* 0x14aa2bc */
static char s_csSkinNames[MODSKIN_LOOK_MAX][64];

static int csSkinCount(int look, int car)
{
    return look > 2 ? modSkinCount(look) : carPaintCount(car, 0) ? modSkinCount(car) : 0;
}

/* @ 0x4dbb20  an enum's items: the parts' default / level 1 .. 3 (value = the text id), the cars in the order
 * Road Rage, Warhammer, Tornado Buggy (value = the car) */
static int csEnumItems(GMPADDR *a)
{
    char name[0x100];
    if (!a || a->nmb < CS_BOOST)
        return 0;
    if (a->nmb < CS_CAR) {
        gmrEnumAdd(a, 0xa7fb, 0xa7fb);
        gmrEnumAdd(a, 0xa7fc, 0xa7fc);
        gmrEnumAdd(a, 0xa7fd, 0xa7fd);
        gmrEnumAdd(a, 0xa7fe, 0xa7fe);
        return 1;
    }
    if (a->nmb != CS_CAR)
        return 0;
    if (modCarCount()) {    /* (modern, 2026-12-04: the added cars and bodies after their game car, as the Quick
                             * race's chooser; a look sold in the garage only when this profile bought it) */
        int looks[80], n = modLookList(looks, 80), i;
        for (i = 0; i < n; i++) {
            name[0] = 0;
            if (looks[i] <= 2)
                carInfo(looks[i], name, NULL, NULL, NULL, NULL);
            else if (modLookNetOk(looks[i]))
                modLookName(looks[i], name, sizeof(name));
            else
                continue;
            gmrEnumAdd(a, (UINT_PTR)name, looks[i]);
        }
        return 1;
    }
    name[0] = 0;
    carInfo(0, name, NULL, NULL, NULL, NULL);
    gmrEnumAdd(a, (UINT_PTR)name, 0);
    name[0] = 0;
    carInfo(2, name, NULL, NULL, NULL, NULL);
    gmrEnumAdd(a, (UINT_PTR)name, 2);
    name[0] = 0;
    carInfo(1, name, NULL, NULL, NULL, NULL);
    gmrEnumAdd(a, (UINT_PTR)name, 1);
    return 1;
}

/* @ 0x4dba90  the places of the page widgets */
static int csLayout(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    for (t = s_csKeys; t->key; t++) {
        GMPADDR *a;
        /* Skin is a page-local fourth row placed relative to the game's Tires row; the original Settings file
         * has no enumSkin entry. All other widgets retain their original dialog layout. */
        if (t->id == CS_SKIN)
            continue;
        if (!(a = find(g, t->cls, t->id)) || !gmrDialogLayout(a, "dlgWAITPLAYERS_CARSETUP", t->key))
            return 0;
        if ((a->id == GMR_EDT || a->id == GMR_ENM) && !gmrDialogEnumLayout(a, "dlgWAITPLAYERS_CARSETUP", t->key))
            return 0;
    }
    return 1;
}

/* @ 0x4db1d0  the page's widgets */
static int csCreate(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    GMPADDR *a;
    for (t = s_csKeys; t->key; t++) {
        switch (t->cls) {
        case GMR_EDT:
            a = member(g, GMR_EDT, t->id, 0x2006);
            if (t->text)
                gmrEditSetup(a, (const char *)(UINT_PTR)(t->text & 0xffff), NULL, 0.1f, 1, 0);
            else if (t->id == CS_EDIT) {
                chatTitle(s_csTitle, sizeof(s_csTitle));
                gmrEditSetup(a, s_csTitle, NULL, 0.1f, 1, 0);
            } else
                gmrEditSetup(a, "", NULL, 0.0f, 1, 0);
            gmrEditSetEmpty(a, 0x1c);
            gmrEditSetMax(a, 0x3c);
            break;
        case GMR_CHA:
            member(g, GMR_CHA, CS_CHAT, 6);
            break;
        case GMR_ENM:
            a = member(g, GMR_ENM, t->id, 0x2006);
            if (t->id == CS_SKIN) {
                static const char *const label[4] = {"Skin", "Fest\xe9s", "\xd1\xea\xe8\xed", "Malowanie"};
                int lang = luaLangIndex();
                if (lang < 0 || lang > 3)
                    lang = 0;
                gmrEnumSetup(a, (UINT_PTR)label[lang], NULL, 0.5f, 1);
            } else {
                if (t->text)
                    gmrEnumSetup(a, t->text & 0xffff, NULL, 0.5f, 0);
                csEnumItems(a);
            }
            break;
        }
    }
    csLayout(g);
    {
        /* Continue the three upgrade rows' vertical rhythm. Deriving the Skin row from Tires keeps it aligned even
         * when the game's dialog layout or UI scale changes, without adding a global Settings entry. */
        GMPADDR *tires = find(g, GMR_ENM, CS_TIRES), *reson = find(g, GMR_ENM, CS_RESON);
        GMPADDR *skin = find(g, GMR_ENM, CS_SKIN);
        float r[4], q[4], h, gap;
        if (!tires || !skin)
            return 0;
        gmpGetRect(tires, r);
        h = r[3] - r[1];
        gap = h * 0.18f;
        if (reson) {
            gmpGetRect(reson, q);
            if (r[1] > q[3])
                gap = r[1] - q[3];
        }
        r[1] = r[3] + gap;
        r[3] = r[1] + h;
        gmpSetRect(skin, r);
    }
    chatSetupWidget(find(g, GMR_CHA, CS_CHAT), 1, g_fontSmash20, 0x100001, 7, 7, 0x10000, 10.0f, 1);     /* framed */
    if (!g_netCfg.carChoice) {          /* (the original; modern NetCarChoice keeps them selectable) */
        gmpGroupSetSelectable(g, find(g, GMR_ENM, CS_BOOST), 0);
        gmpGroupSetSelectable(g, find(g, GMR_ENM, CS_RESON), 0);
        gmpGroupSetSelectable(g, find(g, GMR_ENM, CS_TIRES), 0);
        gmpGroupSetSelectable(g, find(g, GMR_ENM, CS_CAR), 0);
    }
    return 1;
}

/* @ 0x4db460 */
static void csDestroy(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    for (t = s_csKeys; t->key; t++)
        gmpDestroyAddressPtr(find(g, t->cls, t->id));
}

/* (modern) the preview of an added car / body: its menu instance with the parts and its own paint `skin` */
/* (2026-12-10, the user: a skin pack the others have too is synced) "Next skin" goes through the look's own paints,
 * then the skins mods registered for it (modcars.c); a game car's paint for the game's code: a registered skin
 * leaves paint 0 under it */
static int csGamePaint(void)
{
    return s_csSkin >= 0 && s_csSkin < 4 ? s_csSkin : 0;
}

/* the skin into the record: a registered one as its id ('MSKN', sent with the next publish) over the paint 0, else
 * the paint (no id); the paint returned */
static int csSkinOut(int car)
{
    char id[MODSKIN_NETID];
    int reg = modSkinNetId(s_csLook > 2 ? s_csLook : car, s_csSkin, id);
    gmRaceNetSetSkinId(reg ? id : NULL);
    return reg ? 0 : s_csSkin;
}

/* The network Car setup's Skin enum mirrors the Quick race's list, but starts at paint 1 rather than its
 * profile-paint placeholder. The widget is owned by this page and is rebuilt when the selected look changes. */
static void csSkinFill(GMPGROUP *g, int look)
{
    GMPADDR *a = find(g, GMR_ENM, CS_SKIN);
    int i, n = csSkinCount(look, look > 2 ? modLookBase(look) : look);
    if (!a)
        return;
    gmrEnumClear(a);
    if (n > MODSKIN_LOOK_MAX)
        n = MODSKIN_LOOK_MAX;
    for (i = 0; i < n; i++) {
        modSkinName(look, i, s_csSkinNames[i], sizeof(s_csSkinNames[i]));
        gmrEnumAdd(a, (UINT_PTR)s_csSkinNames[i], i);
    }
    if (n <= 0) {
        s_csSkin = 0;
        gmrEnumAdd(a, (UINT_PTR)"-", 0);
    } else {
        if (s_csSkin < 0 || s_csSkin >= n)
            s_csSkin = 0;
        gmrEnumSelectValue(a, s_csSkin, 0);
    }
}

static void csPreview(GMPGROUP *g, int look, int car, const int *v, int skin)
{
    R3DINST *view = look > 2 ? modCarPreview(look) : NULL;
    if (look <= 2) {                    /* (a game car with registered skins: the skin over the paint carSetup put
                                         * there, which does not know a registered skin's texture) */
        if (car >= 0 && car <= 2 && g_menuCar[car] && modSkinCount(car) > 4) {
            modCarPaintSkin(car, g_menuCar[car], skin);
            objSetDirty(g_menuCar[car]->root, 0xffffffffu);
        }
        return;
    }
    if (!view)
        return;
    carSetup(0, -1, view, view, car, (unsigned)v[1] & 3, (unsigned)v[0] & 3, (unsigned)v[2] & 3, 0);
    modCarPaintSkin(look, view, skin);  /* (its own paints, then the registered skins) */
    objSetDirty(view->root, 0xffffffffu);
    gmrApvSet(gmpGroupFind(g, GMR_APV, 0xbb9), view, g_menuCam[car]);
}

/* @ 0x4db4a0  the record's car and parts on the page (the skin: the page's own) */
static int csShow(GMPGROUP *g)
{
    int car = gmRaceNetGetCar(0), v[3], i;
    GMPADDR *a;
    v[0] = gmRaceNetGetPart(0, 0);
    v[1] = gmRaceNetGetPart(0, 1);
    v[2] = gmRaceNetGetPart(0, 2);
    if (car < 0 || car >= 3 || v[0] < 0 || v[0] >= 4 || v[1] < 0 || v[1] >= 4 || v[2] < 0 || v[2] >= 4)
        return 0;
    s_csLook = modCarForNet(gmRaceNetGetLook(0), car);
    if (s_csLook > 2 && !modLookNetOk(s_csLook))
        s_csLook = -1;
    s_csSkin = gmRaceNetGetPart(0, 3);
    if (gmRaceNetGetSkinId(0)[0]) {
        int skin = modSkinNetFind(s_csLook > 2 ? s_csLook : car, gmRaceNetGetSkinId(0));
        if (skin >= 0)
            s_csSkin = skin;
    }
    if (s_csSkin < 0 || s_csSkin >= csSkinCount(s_csLook, car))
        s_csSkin = 0;
    csSkinFill(g, s_csLook > 2 ? s_csLook : car);
    csSkinOut(car);                     /* (the record's skin id as the page shows it) */
    gmrCarsCommParts(g, car, v[1], v[0], v[2], s_csLook > 2 ? 0 : csGamePaint(), 1);
    csPreview(g, s_csLook, car, v, s_csSkin);
    if (!(a = find(g, GMR_ENM, CS_CAR)))
        return 0;
    gmrEnumSelectValue(a, s_csLook > 2 ? s_csLook : car, 0);
    for (i = 0; i < 3; i++) {
        if (!(a = find(g, GMR_ENM, s_csParts[i])))
            return 0;
        gmrEnumSelectValue(a, 0xa7fb + v[i], 0);
    }
    return 1;
}

/* the page's car and parts: 0 when one is not valid */
static int csRead(GMPGROUP *g, int *car, int *v)
{
    GMPADDR *a = find(g, GMR_ENM, CS_CAR);
    int i;
    if (!a)
        return 0;
    *car = gmrEnumGetValue(a, gmrEnumGetIndex(a));
    s_csLook = *car > 2 ? *car : -1;    /* (modern: an added car / body drives as its game car) */
    if (*car > 2)
        *car = modLookBase(*car);
    for (i = 0; i < 3; i++) {
        if (!(a = find(g, GMR_ENM, s_csParts[i])))
            return 0;
        v[i] = gmrEnumGetValue(a, gmrEnumGetIndex(a)) - 0xa7fb;
        if (v[i] < 0 || v[i] > 3)
            return 0;
    }
    return *car >= 0 && *car < 3;
}

/* @ 0x4db5e0  the page's choices into the record (published) */
static int csStore(GMPGROUP *g)
{
    int car, v[4];
    if (!csRead(g, &car, v))
        return 0;
    v[3] = csSkinOut(car);
    gmRaceNetSetCar(car);
    gmRaceNetSetLook(modLookId(s_csLook));
    gmRaceNetSetParts(v);
    s_csChanged = 0;
    return 1;
}

/* modern (NetCarChoice): a choice outside the host's Car restrictions taken back - a car that is not allowed to the
 * first allowed one (in the enum's order), a part above the car's max upgrade to that level; 1 when one changed */
static int csRules(GMPGROUP *g)
{
    static const int order[3] = {0, 2, 1};
    int car, v[3], i, det, changed = 0;
    if (!g_netCfg.carChoice || !csRead(g, &car, v))
        return 0;
    if (!gmRaceNetCarAllowed(car))
        for (i = 0; i < 3; i++)
            if (gmRaceNetCarAllowed(order[i])) {
                car = order[i];
                changed = 1;
                break;
            }
    det = gmRaceNetCarMaxUpgrade(car);
    for (i = 0; i < 3; i++)
        if (v[i] > det && det >= 0) {
            v[i] = det;
            changed = 1;
        }
    if (!changed)
        return 0;
    if (s_csLook > 2 && modLookBase(s_csLook) != car) {    /* (modern: the look's car not allowed: the game's car) */
        s_csLook = -1;
        s_csSkin = 0;
        gmRaceNetSetLook("");
    }
    gmrEnumSelectValue(find(g, GMR_ENM, CS_CAR), s_csLook > 2 ? s_csLook : car, 1);
    csSkinFill(g, s_csLook > 2 ? s_csLook : car);
    for (i = 0; i < 3; i++)
        gmrEnumSelectValue(find(g, GMR_ENM, s_csParts[i]), 0xa7fb + v[i], 1);
    gmrCarsCommParts(g, car, v[1], v[0], v[2], s_csLook > 2 ? 0 : csGamePaint(), 1);
    csPreview(g, s_csLook, car, v, s_csSkin);
    logMsg("Network: the Car setup's choice taken back into the host's Car restrictions (car %i, parts %i %i %i)",
           car, v[0], v[1], v[2]);
    {
        int p[4] = {v[0], v[1], v[2], csSkinOut(car)};
        gmRaceNetSetCar(car);
        gmRaceNetSetParts(p);
    }
    return 1;
}

/* @ 0x4db710  a choice changed: the car's look, the record, the change announced 2 s later (0x400) */
static int csNotify(GMPGROUP *g, GMPADDR *from, const char *text)
{
    int car, v[3], n, id = from ? from->nmb : 0;
    if (id == CS_EDIT) {
        if (!text || !text[0])
            return 0;
        pageChat(from, text);
        return 1;
    }
    {
        int was = s_csLook;
        if (!csRead(g, &car, v))
            return 0;
        if (id == CS_CAR && s_csLook != was)
            s_csSkin = 0;               /* another look starts on its first paint */
    }
    /* The Skin enum value is the actual skin index. Other choices retain the previous skin unless the look changed. */
    if (id == CS_SKIN)
        s_csSkin = gmrEnumGetValue(from, gmrEnumGetIndex(from));
    n = csSkinCount(s_csLook, car);
    if (n > MODSKIN_LOOK_MAX)
        n = MODSKIN_LOOK_MAX;
    s_csSkin = n ? (s_csSkin >= 0 && s_csSkin < n ? s_csSkin : 0) : 0;
    if (id == CS_CAR)
        csSkinFill(g, s_csLook > 2 ? s_csLook : car);
    if (id != CS_CAR && s_csLook > 2)
        csPreview(g, s_csLook, car, v, s_csSkin);
    else if (id != CS_CAR) {
        carSetup(1, -1, g_menuCar[car], g_menuCar[car], car, (unsigned)v[1], (unsigned)v[0], (unsigned)v[2],
                 (unsigned)csGamePaint());
        csPreview(g, -1, car, v, s_csSkin);
        if (g_menuCar[car])             /* (rebuild: the model's transforms again, as 0x4acba0 does) */
            objSetDirty(g_menuCar[car]->root, 0xffffffffu);
    }
    switch (id) {
    case CS_BOOST:
    case CS_RESON:
    case CS_TIRES:
        s_csChanged |= 2;
        gmpSetTimer(g->addr, 0x400, 2.0f, NULL, 0, g->addr, 1);
        gmRaceNetSetPart(id - CS_BOOST, v[id - CS_BOOST]);
        break;
    case CS_CAR:
        gmrCarsCommParts(g, car, v[1], v[0], v[2], s_csLook > 2 ? 0 : csGamePaint(), 1);
        csPreview(g, s_csLook, car, v, s_csSkin);
        s_csChanged |= 1;
        gmpSetTimer(g->addr, 0x400, 2.0f, NULL, 0, g->addr, 1);
        gmRaceNetSetCar(car);
        gmRaceNetSetLook(modLookId(s_csLook));
        gmRaceNetSetPart(3, csSkinOut(car));
        break;
    case CS_SKIN:
        s_csChanged |= 2;
        gmpSetTimer(g->addr, 0x400, 2.0f, NULL, 0, g->addr, 1);
        gmRaceNetSetPart(3, csSkinOut(car));
        break;
    default:
        return 1;
    }
    logMsg("Network: Car setup: car %i%s%s, booster %i, engine %i, tires %i, skin %i (published)", car,
           s_csLook > 2 ? " look " : "", modLookId(s_csLook), v[0], v[1], v[2], s_csSkin);
    csRules(g);
    return 1;
}

/* @ 0x4daf80  the Car setup page */
static int csProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    switch (msg) {
    case GMP_INIT_DIALOG:
        if (!g_netCfg.carChoice)
            gmRaceNetSetCar(0);         /* (the original: the first car whenever the page opens) */
        if (!csCreate(g))
            return 0;
        gmrCarsCommWidgets(g, 0x14b4);
        if (!csShow(g))
            logMsg("Network: Car setup: the record's car / parts are not valid (car %i)", gmRaceNetGetCar(0));
        csRules(g);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_TERM_DIALOG:
        if (gsGetMode() == 7)
            gmpSendMsg(g->addr, 0x400, NULL, g->addr);
        csStore(g);
        csDestroy(g);
        gmrCarsCommDestroy(g);
        return 1;
    case GMP_COMMAND:
        csStore(g);
        return 1;
    case GMP_NOTIFY:
        return csNotify(g, from, (const char *)param);
    case 0x267:
    case 0x26f:
        gmrCarsCommShow(g, 1);
        return 1;
    case 0x268:
        gmrCarsCommShow(g, 0);
        return 1;
    case 0x270:
        gmrCarsCommShow(g, 0);
        return 1;
    case 0x3e9:                         /* (modern NetCarChoice: the host's rules changed) */
        csRules(g);
        return 1;
    case 0x400:
        if (s_csChanged & 1)
            chatLine(0, 0x4eec, gmRaceNetName(0));
        if (s_csChanged & 2)
            chatLine(0, 0x4eed, gmRaceNetName(0));
        s_csChanged = 0;
        return 1;
    }
    return 1;
}

/* ================= Car restrictions 0x4da770 (dlgWAITPLAYERS_CARRESTR) =================
 * The three cars' rules (CAR1 .. CAR3 / DET1 .. DET3 of the session): Disable, or allowed with the max upgrade
 * Default / Level 1 .. 3; the host chooses (the enums selectable), a client only sees them and follows the session
 * (0x3e9); the chat box and line. */
#define RR_CAR1 0x157c
#define RR_CHAT 0x1581
#define RR_EDIT 0x1582
static const LAYOUTKEY s_rrKeys[] = {                                   /* 0x570260 */
    {RR_CAR1, GMR_ENM, "enumCar1", 0x9ca4}, {RR_CAR1 + 1, GMR_ENM, "enumCar2", 0x9ca8},
    {RR_CAR1 + 2, GMR_ENM, "enumCar3", 0x9cac}, {0x157f, GMR_STT, "staticHeader1", 0xa8cb},
    {0x1580, GMR_STT, "staticHeader2", 0xa8cc}, {RR_CHAT, GMR_CHA, "chat", 0}, {RR_EDIT, GMR_EDT, "editChat", 0},
    {0, 0, NULL, 0}};
static int s_rrAnnounced;           /* 0x5702e0 the change was announced */
static char s_rrTitle[0x20];        /* 0x14aa1b8 */

/* @ 0x4dae40  a car's choices (value = the text id): Disable, Default, Level 1 .. 3 */
static int rrEnumItems(GMPADDR *a)
{
    unsigned id;
    if (!a || a->nmb < RR_CAR1 || a->nmb > RR_CAR1 + 2)
        return 0;
    for (id = 0xa8c6; id <= 0xa8ca; id++)
        gmrEnumAdd(a, id, (int)id);
    return 1;
}

/* @ 0x4daec0  the headers' style */
static void rrHeaderStyle(GMPADDR *a)
{
    int id = a ? a->nmb : 0;
    if (id == 0x157f) {
        gmrStaticSetStyle(a, g_fontSmash26, 0x200001, 0xffffff, 0);
        gmrStaticSetLine(a, 0x400000, 0xffffff);
    } else if (id == 0x1580)
        gmrStaticSetStyle(a, g_fontSmash26, 0x210001, 0xffffff, 0);
}

/* @ 0x4da890  the page's widgets (the network modes only) */
static int rrCreate(GMPGROUP *g)
{
    const LAYOUTKEY *t;
    GMPADDR *a;
    int mode = gsGetMode();
    if (mode != 8 && mode != 7)
        return 0;
    for (t = s_rrKeys; t->key; t++) {
        switch (t->cls) {
        case GMR_ENM:
            a = member(g, GMR_ENM, t->id, mode != 7 ? 6 : 0x2006);
            if (t->text)
                gmrEnumSetup(a, t->text & 0xffff, NULL, 0.5f, 1);
            else
                gmrEnumSetup(a, (UINT_PTR)"", NULL, 0.0f, 1);
            rrEnumItems(a);
            break;
        case GMR_CHA:
            member(g, GMR_CHA, RR_CHAT, 6);
            break;
        case GMR_EDT:
            a = member(g, GMR_EDT, t->id, 0x2006);
            if (t->text)
                gmrEditSetup(a, (const char *)(UINT_PTR)(t->text & 0xffff), NULL, 0.1f, 1, 0);
            else if (t->id == RR_EDIT) {
                chatTitle(s_rrTitle, sizeof(s_rrTitle));
                gmrEditSetup(a, s_rrTitle, NULL, 0.1f, 1, 0);
            } else
                gmrEditSetup(a, "", NULL, 0.0f, 1, 0);
            gmrEditSetEmpty(a, 0x1c);
            gmrEditSetMax(a, 0x3c);
            break;
        case GMR_STT:
            a = member(g, GMR_STT, t->id, 6);
            rrHeaderStyle(a);
            if (t->text)
                gmrStaticSetText(a, t->text & 0xffff);
            break;
        }
    }
    layoutAll(g, s_rrKeys, "dlgWAITPLAYERS_CARRESTR");     /* 0x4dadc0 */
    chatSetupWidget(find(g, GMR_CHA, RR_CHAT), 1, g_fontSmash20, 0x100001, 7, 7, 0x10000, 10.0f, 1);     /* framed */
    return 1;
}

/* @ 0x4dab30  the session's rules on the page */
static void rrShow(GMPGROUP *g)
{
    int n;
    for (n = 0; n < 3; n++) {
        GMPADDR *a = find(g, GMR_ENM, RR_CAR1 + n);
        if (!gmRaceNetCarAllowed(n))
            gmrEnumSelectValue(a, 0xa8c6, 0);
        else
            gmrEnumSelect(a, gmRaceNetCarMaxUpgrade(n) + 1, 0);
    }
    s_rrAnnounced = 1;
}

/* @ 0x4daf30  a client follows the session's rules */
static void rrFollow(GMPGROUP *g)
{
    int n;
    for (n = 0; n < 3; n++)
        gmrEnumSelect(find(g, GMR_ENM, RR_CAR1 + n), gmRaceNetCarAllowed(n) ? gmRaceNetCarMaxUpgrade(n) + 1 : 0, 1);
}

/* @ 0x4daba0  the host's choices into the session */
static void rrStore(GMPGROUP *g)
{
    int on[3], det[3], n;
    if (gsGetMode() != 7)
        return;
    for (n = 0; n < 3; n++) {
        GMPADDR *a = find(g, GMR_ENM, RR_CAR1 + n);
        int i = gmrEnumGetIndex(a);
        on[n] = gmrEnumGetValue(a, i) != 0xa8c6;
        det[n] = on[n] ? i - 1 : 0;
    }
    gmRaceNetSetCarRules(on, det);
    s_rrAnnounced = 1;
}

/* @ 0x4dac40  a rule changed (published at once, announced 2 s later) or a chat line typed */
static int rrNotify(GMPGROUP *g, GMPADDR *from, const char *text)
{
    int id = from ? from->nmb : 0, n, i, on;
    GMPADDR *a;
    if (id == RR_EDIT) {
        pageChat(from, text);
        return 1;
    }
    if (id < RR_CAR1 || id > RR_CAR1 + 2)
        return 1;
    n = id - RR_CAR1;
    a = find(g, GMR_ENM, id);
    i = gmrEnumGetIndex(a);
    on = gmrEnumGetValue(a, i) != 0xa8c6;
    gmpSetTimer(g->addr, 0x400, 2.0f, NULL, 0, g->addr, 1);
    gmRaceNetSetCarRule(n, on, on ? i - 1 : 0);
    logMsg("Network: Car restrictions: car %i %s, max upgrade %i", n, on ? "allowed" : "disabled", on ? i - 1 : 0);
    s_rrAnnounced = 0;
    return 1;
}

/* @ 0x4da770  the Car restrictions page */
static int rrProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    int mode = gsGetMode();
    switch (msg) {
    case GMP_NOTIFY:
        return rrNotify(g, from, (const char *)param);
    case GMP_INIT_DIALOG:
        if (!rrCreate(g))
            return 0;
        rrShow(g);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_TERM_DIALOG:
        if (mode == 7) {
            gmpSendMsg(g->addr, 0x400, NULL, g->addr);
            rrStore(g);
        }
        destroyAll(g, s_rrKeys);        /* 0x4daaf0 */
        return 1;
    case GMP_COMMAND:
        if (mode == 7)
            rrStore(g);
        return 1;
    case 0x3e9:
        if (mode == 8)
            rrFollow(g);
        return 1;
    case 0x400:
        if (!s_rrAnnounced)
            chatLine(0, 0x4ef5);
        s_rrAnnounced = 1;
        return 1;
    }
    return 1;
}

/* the lobby's pages: the table 0x56ff84 (Race summary 0x4dc410, Map and info 0x4cab20 - the menus', menumapinfo.c -,
 * Car setup 0x4daf80, Chat 0x4dbc40, Car restrictions 0x4da770); the page's INIT_DIALOG result is logged */
static int lbPage(int page, int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    int r = 1;
    switch (page) {
    case LB_SUM:
        r = rsProc(msg, from, param, g, self);
        break;
    case LB_MAP:
        r = menuMapInfoProc(msg, from, param, g, self);
        break;
    case LB_CAR:
        r = csProc(msg, from, param, g, self);
        break;
    case LB_CHAT:
        r = chProc(msg, from, param, g, self);
        break;
    case LB_RESTR:
        r = rrProc(msg, from, param, g, self);
        break;
    }
    if (msg == GMP_INIT_DIALOG)
        logMsg("Network: the lobby page 0x%x (%s) opened%s", page,
               page == LB_SUM ? "Race summary 0x4dc410" : page == LB_MAP ? "Map and info 0x4cab20" :
               page == LB_CAR ? "Car setup 0x4daf80" : page == LB_CHAT ? "Chat 0x4dbc40" : "Car restrictions 0x4da770",
               r ? "" : ": its widgets failed");
    return r;
}

/* @ 0x4da6d0  the race: the host's WAIT, the session's track and laps, the own car, the level with "NetEntry" */
static void lbStart(GMPGROUP *g)
{
    char level[0x20];
    int track = gmRaceNetGetTrack();
    GMPADDR *b = gmrDialogHeaderButton(g);
    gmrPlaySound(5, b ? b->nmb : 0);
    gmsiSetMode(2);
    musicStop();
    if (gsGetMode() == 7)
        gmRaceNetSetWait(1);
    gsSetTrack(track);
    gsSetLaps(gmRaceNetGetLaps());
    gsSetCar(gmRaceNetGetCar(0));
    level[0] = 0;
    trackInfo(track, NULL, level, NULL, NULL, NULL);
    {
        char desc[0x200];
        gmRaceNetDescribe(desc, sizeof(desc));
        logMsg("Network: the race starts: track %i (%s), %i laps, players %s", track, level, gsGetLaps(), desc);
    }
    modeRaceBegin();                    /* (modern game modes in the network: the session's mode, netmode.c) */
    gmpCloseScreens(0);
    gmLoadMap(level, "NetEntry");
}

/* modern (2026-12-10, the user: "warn that the host has another version and they can't be Ready until they update"):
 * a client's mods whose version differs from the host's (gmnet.c gmRaceNetModDiffs, the session's 'MVER'). The
 * text (a heading, then a line a mod) into out when out is given; the number of such mods */
static const char *const s_mvHead[4] = {
    "The host has another version of a mod.\nUpdate it: until then you can't be Ready.",
    "A Hostn\xe1l egy mod m\xe1sik verzi\xf3ja van.\nFriss\xedtsd: addig nem lehetsz Ready.",
    "\xd3 \xf5\xee\xf1\xf2\xe0 \xe4\xf0\xf3\xe3\xe0\xff \xe2\xe5\xf0\xf1\xe8\xff \xec\xee\xe4\xe0.\n\xce\xe1\xed\xee\xe2"
    "\xe8\xf2\xe5 \xe5\xe3\xee: \xe4\xee \xfd\xf2\xee\xe3\xee \xed\xe5\xeb\xfc\xe7\xff \xed\xe0\xe6\xe0\xf2\xfc Ready.",
    "Host ma inn\xb9 wersj\xea moda.\nZaktualizuj go: do tego czasu nie mo\xbf" "esz by\xe6 Ready."};
static const char *const s_mvItem[4] = {"%s: host %s, yours %s", "%s: Host %s, n\xe1lad %s",
                                        "%s: \xf3 \xf5\xee\xf1\xf2\xe0 %s, \xf3 \xe2\xe0\xf1 %s",
                                        "%s: host %s, twoja %s"};
static const char *const s_mvMissing[4] = {"not installed", "nincs meg", "\xed\xe5\xf2", "brak"};
static const char *const s_mvNone[4] = {"no version", "nincs verzi\xf3", "\xe1\xe5\xe7 \xe2\xe5\xf0\xf1\xe8\xe8",
                                        "bez wersji"};

static int modVersionText(char *out, int size)
{
    const MODVERDIFF *d = NULL;
    int n = gmRaceNetModDiffs(&d), l = luaLangIndex(), k;
    if (!out || !n)
        return n;
    if (l < 0 || l > 3)
        l = 0;
    lstrcpynA(out, s_mvHead[l], size);
    for (k = 0; k < n; k++) {
        char line[0x100], name[0x80];
        modsShowText(d[k].name, name, sizeof(name), g_fontSmash20);   /* (the mod.ini Name is UTF-8) */
        _snprintf(line, sizeof(line), s_mvItem[l], name, d[k].host,
                  d[k].missing ? s_mvMissing[l] : d[k].here[0] ? d[k].here : s_mvNone[l]);
        line[sizeof(line) - 1] = 0;
        strncat(out, "\n", (size_t)size - strlen(out) - 1);
        strncat(out, line, (size_t)size - strlen(out) - 1);
    }
    return n;
}

/* the warning in the chat box, once for each new set of differences */
static void modVersionWarn(void)
{
    static char last[0x300];
    char now[0x300];
    now[0] = 0;
    modVersionText(now, sizeof(now));
    if (!strcmp(now, last))
        return;
    lstrcpynA(last, now, sizeof(last));
    if (now[0]) {                   /* (a line each: the heading's two sentences, then a line a mod) */
        char *line = now, *nl;
        for (; line && *line; line = nl) {
            if ((nl = strchr(line, '\n')) != NULL)
                *nl++ = 0;
            chatLocal(line, 0xffd23c);
        }
    }
}

static int allSlotsKnown(void)
{
    int i, n = gmRaceNetCount();
    for (i = 0; i < n; i++)
        if (gmRaceNetGetSlot(i) == -1)
            return 0;
    return 1;
}

/* @ 0x4da480 */
static void lbNotify(GMPGROUP *g, GMPADDR *from, INT_PTR stage)
{
    int id = from ? from->nmb : 0, mode = gsGetMode(), n, i;
    switch (id) {
    case LB_RACE:
        if (mode != 8) {                /* the host's Race */
            if (stage == 0) {
                gmNetSend0(NET_TO_ALL, 0x10, NULL, 0, NETSEND_GUARANTEED | NETSEND_NONSEQ);
                s_lbWaitStart = 1;
                return;
            }
            n = gmRaceNetCount();
            if (n == 1)
                gmrMessageBox(g, 0xa8f4, 10000, 0, 0);
            else if (gmRaceNetCarsOk(1)) {
                netModeHostBegin();     /* (modern game modes in the network: the mode and its option values) */
                for (i = 0; i < n; i++) {
                    int v[2] = {1, i};
                    logLevel(7, "SETA: send %d player ADDR_INFO_ST_SELF (%d)\n", i, i);
                    gmNetSend0(gmRaceNetPlayer(i), 8, v, 8, NETSEND_GUARANTEED);
                }
                gmpGroupSetSelectable(g, gmrDialogHeaderButton(g), 0);
            } else
                gmrMessageBox(g, 0xa8f3, 10000, 0, 0);
            s_lbWaitStart = 0;
            gmNetSend0(NET_TO_ALL, 0x11, NULL, 0, NETSEND_GUARANTEED | NETSEND_NONSEQ);
            return;
        }
        if (!gmRaceNetCarsOk(0)) {      /* a client's Ready */
            gmrMessageBox(g, 0xa8f5, 10000, 0, 0);
            return;
        }
        if (modVersionText(NULL, 0)) {  /* (modern: a mod's version differs from the host's) */
            static char msg[0x300];
            modVersionText(msg, sizeof(msg));
            gmrMessageBox(g, (UINT_PTR)msg, 10000, 0, 0);
            return;
        }
        if (!gmRaceNetIsReady(0))
            chatLine(0, 0x4eee, gmRaceNetName(0));
        gmRaceNetSetReady(1);
        id = LB_SUM;
        break;
    case LB_DISC:
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26b, NULL);
        return;
    case LB_SUM:
    case LB_MAP:
    case LB_CAR:
    case LB_CHAT:
    case LB_RESTR:
        break;
    case LB_OPTIONS:
        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26a, (void *)menuOptionsProc);
        return;
    default:
        return;
    }
    if (id > 0 && id != s_lbPage && s_lbPage > 0x13ee && s_lbPage < 0x13f4)
        gmrDialogTimer(g, 0.5f, 0x270, NULL, 0x271, (void *)(INT_PTR)id);
}

static void lbLine(unsigned id, const char *name)
{
    memset(&s_lbLine, 0, sizeof(s_lbLine));
    s_lbLine.split = 0;
    s_lbLine.colour1 = -1;
    s_lbLine.colour2 = -1;
    _snprintf(s_lbLine.text, sizeof(s_lbLine.text) - 1, (const char *)crsConvertPtr(id), name);
    gmNetSend0(NET_TO_ALL, 6, &s_lbLine, sizeof(s_lbLine), 0);
}

/* rebuild only, test aids (default off), no key or mouse input to the system:
 *  RCCARSRE_NETSETUP=<car>:<boost>:<reson>:<tires>[:<skin steps>]  3 s after the Car setup page opened its enums are
 *    set (as a step of the enum does: the value chosen, GMP_NOTIFY to the group) and Skin stepped n times;
 *  RCCARSRE_NETRULE=<car 0..2>:<index 0 Disable, 1 Default .. 4 Level 3>  the same on the Car restrictions page;
 *  RCCARSRE_LOBBYPAGE=<page id hex>  3 s after the lobby opened, its page changes once as a tab button does;
 *  RCCARSRE_LOBBYTYPE=<seconds>:<text>  that long after the lobby opened, the page's chat line takes the focus (as a
 *    click does) and the text goes through the window procedure as WM_CHAR, then Enter as WM_KEYDOWN / WM_KEYUP. */
static void lbPageAid(GMPGROUP *g, float dt)
{
    static float t;
    static int page = -1, done, typing = -1;
    static char text[0x40];
    const char *e;
    GMPADDR *a;
    if (s_lbPage != page) {
        page = s_lbPage;
        t = 0.0f;
        done = 0;
    }
    t += dt;
    if (!done && t > 3.0f) {
        static int switched;
        done = 1;
        if (!switched && (e = getenv("RCCARSRE_LOBBYPAGE")) != NULL) {
            /* (RCCARSRE_LOBBYPAGE=<page id hex, e.g. 13f2 Chat>: 3 s after the lobby opened its page changes once, as
             * a tab button does (0x271) - the page before it is closed, unlike RCCARSRE_PAGE's first page) */
            int to = (int)strtol(e, NULL, 16);
            switched = 1;
            if (to >= LB_SUM && to <= LB_RESTR && to != page) {
                logMsg("RCCARSRE_LOBBYPAGE: page 0x%x -> 0x%x", page, to);
                gmpSendMsg(g->addr, 0x271, (void *)(INT_PTR)to, g->addr);
                return;
            }
        }
        if (page == LB_CAR && (e = getenv("RCCARSRE_NETSETUP")) != NULL) {
            int v[5] = {0, 0, 0, 0, 0}, i;
            sscanf(e, "%d:%d:%d:%d:%d", &v[0], &v[1], &v[2], &v[3], &v[4]);
            logMsg("RCCARSRE_NETSETUP: car %d, booster %d, engine %d, tires %d, %d x Skin step", v[0], v[1], v[2], v[3],
                   v[4]);
            if ((a = find(g, GMR_ENM, CS_CAR)) != NULL) {
                gmrEnumSelectValue(a, v[0], 1);
                gmpGroupSendMsg(g, GMP_NOTIFY, NULL, a);
            }
            for (i = 0; i < 3; i++)
                if ((a = find(g, GMR_ENM, s_csParts[i])) != NULL) {
                    gmrEnumSelectValue(a, 0xa7fb + v[1 + i], 1);
                    gmpGroupSendMsg(g, GMP_NOTIFY, NULL, a);
                }
            a = find(g, GMR_ENM, CS_SKIN);
            for (i = 0; a && i < v[4] && i < 8; i++) {
                int count = csSkinCount(s_csLook, gmRaceNetGetCar(0));
                if (count < 1)
                    break;
                s_csSkin = (s_csSkin + 1) % count;
                gmrEnumSelectValue(a, s_csSkin, 1);
                gmpGroupSendMsg(g, GMP_NOTIFY, NULL, a);
            }
        }
        if (page == LB_RESTR && (e = getenv("RCCARSRE_NETRULE")) != NULL) {
            int n = 0, idx = 0;
            sscanf(e, "%d:%d", &n, &idx);
            logMsg("RCCARSRE_NETRULE: car %d, choice %d", n, idx);
            if (n >= 0 && n < 3 && (a = find(g, GMR_ENM, RR_CAR1 + n)) != NULL) {
                gmrEnumSelect(a, idx, 1);
                gmpGroupSendMsg(g, GMP_NOTIFY, NULL, a);
            }
        }
    }
    if (typing < 0 && (e = getenv("RCCARSRE_LOBBYTYPE")) != NULL && t > (float)atof(e) && strchr(e, ':')) {
        static const int edits[] = {RS_EDIT, 0, CS_EDIT, CH_EDIT, RR_EDIT};
        if (page >= LB_SUM && page <= LB_RESTR && edits[page - LB_SUM] &&
            (a = find(g, GMR_EDT, edits[page - LB_SUM])) != NULL) {
            lstrcpynA(text, strchr(e, ':') + 1, sizeof(text));
            gmpGroupSetFocus(g, a);
            typing = 0;
            logMsg("RCCARSRE_LOBBYTYPE: \"%s\" into the chat line of page 0x%x (focus: %s)", text, page,
                   (a->flags & GMPA_FOCUSED) ? "yes" : "no");
        }
    } else if (typing >= 0 && g_hWnd) {
        int n = (int)strlen(text);
        if (typing < n)
            platSendToGame(WM_CHAR, (WPARAM)(unsigned char)text[typing], 1);
        else if (typing == n)
            platSendToGame(WM_KEYDOWN, VK_RETURN, 1 | (0x1c << 16));
        else if (typing == n + 2) {
            platSendToGame(WM_KEYUP, VK_RETURN, 1 | (0x1c << 16) | 0xc0000000);
            typing = 1000;
        }
        if (typing < 1000)
            typing++;
    }
}

/* the test aid's lobby: a client gets ready after 2 s; the host presses Race 2 s after every other player is */
static float s_lbAutoWait;           /* (RCCARSRE_NETRACES=<n>: the host's Race again in every lobby, n races) */
static int s_lbAutoRaces;

static void lbAuto(GMPGROUP *g)
{
#define wait s_lbAutoWait
    int i, n = gmRaceNetCount(), ready = n > 1;
    if (!g_netCfg.autoMode[0] || gmpGroupIsBusy(g))
        return;
    if (gsGetMode() == 8) {             /* (RCCARSRE_NETNOREADY: a client stays in the lobby, not ready) */
        if (!gmRaceNetIsReady(0) && !getenv("RCCARSRE_NETNOREADY") && (wait += g_gmp.dt) > 2.0f) {
            wait = 0.0f;
            logMsg("RCCARSRE_NETAUTO: Ready");
            lbNotify(g, gmrDialogHeaderButton(g), 0);
        }
        return;
    }
    for (i = 1; i < n; i++)
        if (!gmRaceNetIsReady(i))
            ready = 0;
    if (!ready || s_lbWaitStart) {
        wait = 0.0f;
        return;
    }
    if ((wait += g_gmp.dt) > (getenv("RCCARSRE_NETRACEWAIT") ? (float)atof(getenv("RCCARSRE_NETRACEWAIT")) : 2.0f)) {
        wait = -1000.0f;                /* (RCCARSRE_NETRACEWAIT: the host's seconds before Race, default 2) */
        logMsg("RCCARSRE_NETAUTO: Race");
        s_lbAutoRaces++;
        lbNotify(g, gmrDialogHeaderButton(g), 0);
    }
#undef wait
}

/* @ 0x4d9bb0 */
int menuNetLobbyProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMPGROUP *g = (GMPGROUP *)user;
    int mode = gsGetMode(), i, n;
    const GMNETMSG *m;
    switch (msg) {
    case 0x26d:
        lbStart(g);
        break;
    case 0x266:                         /* Disconnect (0x26b) / the lost session's box (0x274e) */
        if (discordJoinAnswer(param))   /* (modern NetDiscordJoin: the "Ask to join" box, discord.c) */
            return 1;
        if (param && (*(const int *)param == 0x26b || *(const int *)param == 0x274e)) {
            gmNetEnd();
            gmpPopScreen(g, 1, 1, 1);
            gmRaceNetLocalEnd(plrGetCurrent());
            if (mode == 7)
                gmRaceNetSaveSession();
            return 1;
        }
        break;
    case GMP_TIMER:
        if (s_lbWaitStart) {            /* the host waits until every record is in the hand-shake */
            n = gmRaceNetCount();
            for (i = 0; i < n && gmRaceNetInHandshake(i); i++)
                ;
            if (i == gmRaceNetCount()) {
                lbNotify(g, gmrDialogHeaderButton(g), 1);
                s_lbWaitStart = 0;
            }
        }
        lbAuto(g);
        lbPageAid(g, g_gmp.dt);
        if (s_lbLost && g_netCfg.autoMode[0] && (s_lbLostWait += g_gmp.dt) > 3.0f) {
            /* (test aid RCCARSRE_NETAUTO: the session-lost box answered by itself after 3 s) */
            int id = 0x274e;
            GMPGROUP *top = gmpGetTopScreen();
            s_lbLost = 0;
            logMsg("RCCARSRE_NETAUTO: the session-lost box closed");
            if (top && top != g)
                gmpPopScreen(top, 1, 1, 1);
            menuNetLobbyProc(0x266, NULL, &id, g, self);
            return 1;
        }
        break;
    case GMP_INIT_DIALOG:
        if (getenv("RCCARSRE_NETRACES") && s_lbAutoRaces < atoi(getenv("RCCARSRE_NETRACES")))
            s_lbAutoWait = 0.0f;        /* (rebuild only, a test aid, default off: the auto lobby races again) */
        gmrDialogHeader(g, 0x279d, LB_TITLE, mode != 7 ? 0x2752 : 0x2717, LB_RACE, 0x2754, LB_DISC);
        gmrDialogButton(g, 0, 0x271f, LB_SUM, 1, 0, 1);
        gmrDialogButton(g, 1, 0x2720, LB_MAP, 1, 0, 1);
        gmrDialogButton(g, 2, 0xa794, LB_CAR, 1, 0, 1);
        gmrDialogButton(g, 3, 0xa795, LB_CHAT, 1, 0, 1);
        gmrDialogButton(g, 4, 0xa796, LB_RESTR, 1, 0, 1);
        gmrDialogButton(g, 5, 0x273c, LB_OPTIONS, 1, 0, 0);
        s_lbPage = menuTestPage(LB_SUM, LB_RESTR);     /* (test aid RCCARSRE_PAGE, e.g. 13f2 the Chat page) */
        gmrDialogSelectTab(g, s_lbPage - LB_SUM);
        gmNetRegister(7, 0x3f6, self);
        gmNetRegister(8, 0x3f6, self);
        gmNetRegister(0x10, 0x3f6, self);
        gmNetRegister(0x11, 0x3f6, self);
        logLevel(7, "JOIN_SETA: registreted\n");
        gmRaceNetResetFlags();
        netAdminLobby();                /* (modern: a passed votemap / a /map of the race) */
        s_lbJoin = 0;
        s_lbWaitStart = 0;
        s_lbLost = 0;
        chatClearStore();               /* 0x4addf0 */
        break;
    case GMP_TERM_DIALOG:
        gmNetUnregister(self);
        s_lbJoin = 0;
        gmRaceNetSaveLocal(plrGetCurrent());
        if (mode == 7)
            gmRaceNetSaveSession();
        break;
    case GMP_NOTIFY:
        lbNotify(g, from, (INT_PTR)param);
        break;
    case 0x268:
        gmpSendMsg(self, 0x270, NULL, self);
        break;
    case 0x26a:
        if (param)
            gmpPushScreen(gmrDialogProc, param, 6);
        break;
    case 0x26b:
        gmrMessageBox(g, 0xa7b2, 0x2718, 0x2719, 0x26b);
        return 0;
    case 0x271:
        lbPage(s_lbPage, GMP_TERM_DIALOG, NULL, NULL, g, self);
        s_lbPage = (int)(INT_PTR)param;
        lbPage(s_lbPage, GMP_INIT_DIALOG, NULL, NULL, g, self);
        gmrDialogSelectTab(g, s_lbPage - LB_SUM);
        break;
    case 0x3e9:                         /* a client: the settings changed; a car outside the new rules: not ready */
        modVersionWarn();               /* (modern: the host's mods' versions, the session's 'MVER') */
        if (mode == 8 && (!gmRaceNetCarsOk(0) || modVersionText(NULL, 0)) && gmRaceNetIsReady(0)) {
            gmRaceNetSetReady(0);
            gmpSendMsg(g->addr, GMP_NOTIFY, NULL, gmpGroupFind(g, GMR_BTN, LB_SUM));
            s_lbWaitStart = 0;
        }
        break;
    case 0x3eb: {                       /* the session is lost */
        const int *reason = (const int *)param;
        unsigned text = !reason ? 0x4f0a : *reason == 2 ? 0x4f0b : *reason == 3 ? 0x4f09 : *reason == 4 ? 0x4f0c :
                        0x4f0a;
        GMPGROUP *top;
        while ((top = gmpGetTopScreen()) != NULL && top != g)
            gmpPopScreen(top, 1, 1, 0);
        gmrMessageBox(g, netAdminLostText(text), 0x274e, 0, 0x274e);
        s_lbLost = 1;
        s_lbLostWait = 0.0f;
        break;
    }
    case 0x3ec:                         /* the host announces joins and leaves */
    case 0x3ed:
        if (mode == 7) {
            const NETREC *r = (const NETREC *)param;
            lbLine(msg == 0x3ec ? 0x4ee8 : (r->flags & 0x10000) ? 0x4eea : 0x4ee9, r->name);
            netChatLog("%s %s (%08x)", r->name, msg == 0x3ec ? "joined" : (r->flags & 0x10000) ? "was removed" : "left",
                       netPlayerClientId(r->player));
        }
        break;
    case 0x3f6:
        if (!(m = (const GMNETMSG *)param))
            break;
        switch (m->netId) {
        case 7:                         /* "JOIN" */
            logLevel(7, "JOIN: msg recieved\n");
            s_lbJoin = 1;
            if (allSlotsKnown()) {
                logLevel(7, "JOIN: START RACE\n");
                s_lbJoin = 0;
                gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26d, NULL);
                return 1;
            }
            break;
        case 8:
            if (!m->data || m->size < 8)
                break;
            {
                int v[2];
                memcpy(v, m->data, 8);
                logLevel(7, "SETA: msg recieved, sender %i\n", netPlayerId(m->sender));
                if (v[0] == 1) {        /* my slot: everybody learns it */
                    int w[2] = {2, v[1]};
                    gmNetSend0(NET_TO_ALL, 8, w, 8, NETSEND_GUARANTEED);
                    break;
                }
                i = gmRaceNetIndexOf(m->sender);
                if (i == -1)
                    logLevel(7, "SETA: ERROR: idxPlayer = gmRaceNetGetIdxByNetPlayer() failed\n");
                else if (v[1] >= 0 && v[1] < 6)
                    gmRaceNetSetSlot(i, v[1]);
                if (allSlotsKnown()) {
                    if (mode == 7) {
                        logLevel(7, "SETA: we server - send JOIN\n");
                        gmNetSend0(NET_TO_ALL, 7, NULL, 0, NETSEND_GUARANTEED);
                    } else if (s_lbJoin) {
                        logLevel(7, "SETA: we MUST START THE RACE\n");
                        s_lbJoin = 0;
                        gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26d, NULL);
                        return 1;
                    }
                }
            }
            break;
        case 0x10:
            gmpBroadcastMsg(0x401, NULL, 0);
            break;
        case 0x11:
            gmpBroadcastMsg(0x402, NULL, 0);
            break;
        }
        break;
    case 0x401:                         /* the lobby frozen, the hand-shake flag */
        gmpGroupBusy(g);
        gmRaceNetHandshakeOn();
        break;
    case 0x402:
        gmRaceNetHandshakeOff();
        gmpGroupUnbusy(g);
        break;
    }
    if (s_lbPage > 0x13ee && s_lbPage < 0x13f4)
        lbPage(s_lbPage, msg, from, param, g, self);
    return 1;
}

/* the test aid on the results page (raceresults.c): the host presses "Back" (2) a few seconds after it opened */
int menuNetAutoResults(float dt, int host)
{
    static float wait;
    if (!g_netCfg.autoMode[0] || !host) {
        wait = 0.0f;
        return 0;
    }
    if ((wait += dt) < (getenv("RCCARSRE_NETRESULTSWAIT") ? (float)atof(getenv("RCCARSRE_NETRESULTSWAIT")) : 8.0f))
        return 0;                       /* (RCCARSRE_NETRESULTSWAIT=<s>: longer, to look at the page) */
    wait = 0.0f;
    logMsg("RCCARSRE_NETAUTO: results: Back to the lobby");
    return 2;
}
