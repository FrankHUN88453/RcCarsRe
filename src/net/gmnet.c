/* The game's network layers over the engine's NET layer (include\gmnet.h):
 *
 * 'GNET' and the GM_NET message table (RCCARS.exe 0x491c40 .. 0x492b40). 'GNET' is made at
 * _GM_INIT_SYS_ADDR_NETWORK (0x48a2a0 step 56) and is on only with `Set "NET_Init" 1` (Config.gm:52, 0x492420):
 * it starts the NET layer, runs its pump every frame (message 100, 0x4924e0) and stops it when it goes. The table
 * (0x1490240, 100 entries {u8 net id, gmp message, kind, address}) maps a net id to a gmp message: a received
 * message `[0x10][net id][payload]` (0x4926d0 builds it, 0x492b40 / 0x492780 / 0x4927d0 parse it) is sent as that
 * message to every address registered for the id (kind 0, 0x491d60) or broadcast to the classes (kind 1,
 * 0x491ec0), with the 0x18-byte parameter {net id, data, size, sender, sender's latency, receive time}. A message
 * can only be sent when its id is registered on the sending side too (0x491ff0). Every game event goes, after the
 * table, to the callback of 0x4920c0 (gmRaceNet's 0x4a8470).
 *
 * gmRaceNet (0x4a76e0 .. 0x4a8b10): the session's settings (0x149e010 ..: track, laps, the car rules, max lag,
 * players, bps level, WAIT) and the players' records (6 x 0x38 bytes at 0x149e044, record 0 = the local player);
 * their TLVs (session 0x4a81d0 / 0x4a86b0, player 0x4a88c0 / 0x4a87f0); the game events as gmp broadcasts 1000,
 * 0x3e9 .. 0x3ee (0x4a8470); the timed messages {delay = max latency + base - latency_i, arg} to every player
 * (0x4a8350), so that every machine acts at about the same moment.
 *
 * GSRV (0x4a6240 .. 0x4a6920): the host's bundle of "server" parts, net id 4 once per frame (GSRV message 0x80):
 * [u8 object id][u8 len][data] repeated, at most 1000 bytes; the object ids are the registration order (host and
 * clients register in the same order); a part is queued only when its object's timer passed its period
 * (1 / sends per second), unless guaranteed. A client delivers each part as gmp 0x25b {len, data}.
 * The network clock of GSYS (0x4a0d90 / 0x4a0ec0 / 0x4a0e90): the host's race clock goes out through GSRV; a client's
 * clock follows it.
 *
 * Interim (the rebuild has no GSYS address and no RACE message 0x69):
 *  - gmRaceNetInit (RACE 0x69 in the original) and the defaults of the Network / Multiplayer variables (0x492280,
 *    the Multiplayer part of 0x4e27d0, which the rebuild's config store does not register) run at GNET's creation;
 *  - the network clock's GSRV object is the 'GNET' address (the original's is 'GSYS'); it registers just before
 *    'RACE' in RACE's 0x6d (H: the original's GSYS registers first, by the 0x6d broadcast's priority order - only the
 *    same order on both sides matters, and both sides run this exe);
 *  - the client's clock smoothing (0x4ec5b0 over its sample ring 0x1499a58) is a simpler follower: the newest
 *    sample plus its age and the sender's latency, approached by at most 10 % of dt, a jump beyond 60 s. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "gmp.h"
#include "net.h"
#include "weather.h"
#include "gmnet.h"
#include "players.h"
#include "netwire.h"
#include "netobj.h"
#include "netsync.h"
#include "modcars.h"
#include "modtracks.h"
#include "modfs.h"
#include "netface.h"

/* ================================ GNET / GM_NET ================================ */

typedef struct GMNETENT {           /* 0x1490240: 16 bytes */
    unsigned char id;               /* +0x00 */
    int msg;                        /* +0x04 */
    int kind;                       /* +0x08 0 an address, 1 a broadcast to the classes */
    GMPADDR *addr;                  /* +0x0c (kind 1: the class's FourCC, kept in cls here) */
    unsigned cls;                   /* (rebuild: the kind-1 entry's class, the original's +0x0c) */
} GMNETENT;

static GMNETENT s_tab[100];         /* 0x1490240 */
static unsigned s_nTab;             /* 0x1490880 */
static int s_on;                    /* 0x1490884 */
static NETEVENTCB s_cb;             /* 0x1490888 */
static GMPADDR *s_gnet;

int gmNetOn(void)
{
    return s_on;
}

/* @ 0x4920c0 */
int gmNetSetCallback(NETEVENTCB cb)
{
    s_cb = cb;
    return 1;
}

/* @ 0x491d60 */
int gmNetRegister(int netId, int msg, GMPADDR *a)
{
    if (!s_on || !a || s_nTab == 100)
        return 0;
    logLevel(5, "GM_NET: net message with id %d registered (%d)\n", netId, (int)s_nTab);
    s_tab[s_nTab].msg = msg;
    s_tab[s_nTab].id = (unsigned char)netId;
    s_tab[s_nTab].kind = 0;
    s_tab[s_nTab].addr = a;
    s_nTab++;
    return 1;
}

/* @ 0x491ec0 */
int gmNetRegisterClass(int netId, int msg, int cls)
{
    if (!s_on || s_nTab == 100)
        return 0;
    logLevel(5, "GM_NET: net message with id %d registered (%d)\n", netId, (int)s_nTab);
    s_tab[s_nTab].msg = msg;
    s_tab[s_nTab].id = (unsigned char)netId;
    s_tab[s_nTab].kind = 1;
    s_tab[s_nTab].addr = NULL;
    s_tab[s_nTab].cls = (unsigned)cls;
    s_nTab++;
    return 1;
}

/* @ 0x491f50  every kind-1 entry of the class goes (the last entry moves into its place) */
int gmNetUnregisterClass(int cls)
{
    unsigned i;
    if (!s_on)
        return 0;
    for (i = 0; i < s_nTab; i++)
        if (s_tab[i].kind == 1 && s_tab[i].cls == (unsigned)cls) {
            if (i < s_nTab - 1)
                s_tab[i] = s_tab[s_nTab - 1];
            s_nTab--;
            i--;
        }
    return 1;
}

/* @ 0x491e00  every kind-0 entry of the address goes (the last entry moves into its place) */
int gmNetUnregister(GMPADDR *a)
{
    unsigned i;
    if (!s_on)
        return 0;
    if (!a)
        return 0;
    for (i = 0; i < s_nTab; i++)
        if (s_tab[i].kind == 0 && s_tab[i].addr == a) {
            logLevel(5, "GM_NET: net message %d was unregistered (%d)\n", s_tab[i].id, (int)i);
            if (i < s_nTab - 1)
                s_tab[i] = s_tab[s_nTab - 1];
            s_nTab--;
            i--;
        }
    return 1;
}

/* @ 0x491ff0  a table message to a player (NET_TO_ALL: everybody); only an id registered here can be sent */
int gmNetSend(NETPLAYER *to, int netId, const void *data, int size, unsigned flags, unsigned timeoutMs)
{
    unsigned char buf[NET_MAX_PAYLOAD + 2];
    unsigned i;
    int n;
    if (!s_on)
        return 0;
    for (i = 0; i < s_nTab && s_tab[i].id != (unsigned char)netId; i++)
        ;
    if (i >= s_nTab)
        return 0;
    n = netMsgBuild(buf, sizeof(buf), (unsigned char)netId, data, size);       /* 0x4926d0 */
    if (n <= 0)
        return 0;
    netPlayerSend(to, buf, n, flags, timeoutMs);
    return 1;
}

/* @ 0x492090 */
int gmNetSend0(NETPLAYER *to, int netId, const void *data, int size, unsigned flags)
{
    return gmNetSend(to, netId, data, size, flags, 0);
}

/* @ 0x4920e0 */
void gmNetEnd(void)
{
    NETSESSION *s;
    if (s_on && (s = netSessionGetActive()) != NULL) {
        netChatLog("session \"%s\" ended", netSessionGetName(s));
        netSessionEnd(s);
    }
    netUpnpStop(0);                     /* (modern NetUPnP: our router mapping goes) */
}

/* @ 0x492100  host: Network\portNum, maxPlayersNum and sessionName, the session TLV */
int gmNetHost(const void *data, int size)
{
    int port = 0, maxp = 6;
    char name[0x80];
    if (!s_on)
        return 0;
    cfgGetInt("Network", "portNum", &port);
    if (!netSetAddress(NULL, port))
        return 0;
    cfgGetInt("Network", "maxPlayersNum", &maxp);
    name[0] = 0;
    cfgGetStr("Network", "sessionName", name, 0x7f);
    if (g_netCfg.sessionName[0])        /* (modern: [Network] NetSessionName over the configuration's) */
        lstrcpynA(name, g_netCfg.sessionName, sizeof(name));
    logMsg("Network: hosting the session \"%s\" as \"%s\"", name, g_netRec[0].name);
    netAdminSessionStart();             /* (modern server features: bans.txt read) */
    if (!netSessionStart(maxp, name, data, size))
        return 0;
    netChatLog("session \"%s\" started by %s (#0, %08x): track %d, %d laps, max %d players", name, g_netRec[0].name,
               g_netCfg.clientId, g_netSet.track + 1, g_netSet.laps, maxp);
    netUpnpStart(netGamePort());        /* (modern NetUPnP: the router mapping on a worker thread) */
    return 1;
}

/* @ 0x4921b0  the search: Network\serverName (empty: all available) and portNum */
int gmNetSearch(void)
{
    char name[0x80];
    int port = 0;
    if (!s_on)
        return 0;
    name[0] = 0;
    cfgGetStr("Network", "serverName", name, 0x80);
    cfgGetInt("Network", "portNum", &port);
    if (!netSetAddress(name, port))
        return 0;
    return netEnumSessionsBegin(0);
}

/* @ 0x492230 */
void gmNetSearchCancel(void)
{
    if (s_on)
        netEnumSessionsCancel();
}

/* @ 0x492240 */
int gmNetConnect(NETSESSION *s)
{
    return s_on && netSessionConnectBegin(s);
}

/* @ 0x492260 */
void gmNetConnectCancel(void)
{
    NETSESSION *s = netSessionGetActive();
    if (!s)
        s = NULL;
    if (s_on)
        netSessionConnectCancel(s ? s : (NETSESSION *)0);
}

static void defInt(const char *sect, const char *key, int v)
{
    int cur;
    if (!cfgGetInt(sect, key, &cur))
        cfgSetInt(sect, key, v);
}

static void defStr(const char *sect, const char *key, const char *v)
{
    char cur[0x80];
    if (!cfgGetStr(sect, key, cur, sizeof(cur)))
        cfgSetStr(sect, key, v);
}

/* @ 0x492280 (Network) and the Multiplayer part of 0x4e27d0: the variables with their defaults, where missing
 * (interim: the rebuild's store has no registration of defaults, so only missing ones are set) */
int gmNetDefaults(void)
{
    defInt(NULL, "NET_Init", 1);
    defInt("Network", "curProviderId", 0);
    defStr("Network", "serverName", "");
    defInt("Network", "maxPlayersNum", 6);
    defStr("Network", "sessionName", "SmashCars Race");
    defInt("Network", "portNum", 0);
    defInt("Multiplayer", "enableCar1", 1);
    defInt("Multiplayer", "enableCar2", 1);
    defInt("Multiplayer", "enableCar3", 1);
    defInt("Multiplayer", "maxUpgrCar1", 3);
    defInt("Multiplayer", "maxUpgrCar2", 3);
    defInt("Multiplayer", "maxUpgrCar3", 3);
    defInt("Multiplayer", "car", 0);
    defInt("Multiplayer", "boost", 0);
    defInt("Multiplayer", "reson", 0);
    defInt("Multiplayer", "tires", 0);
    defInt("Multiplayer", "skin", 0);
    defInt("Multiplayer", "nLaps", 5);
    defInt("Multiplayer", "mapCode", 0);
    defInt("Multiplayer", "bpsLevel", 4);
    defInt("Multiplayer", "maxLag", 100);
    return 1;
}

/* @ 0x492600  a received table message to the registered addresses */
static void dispatch(NETSESSION *s, NETPLAYER *sender, unsigned time)
{
    GMNETMSG m;
    unsigned i;
    int size = 0;
    const unsigned char *raw = (const unsigned char *)netSessionGetRecieveDataPointer(s);
    int rawSize = netSessionGetRecieveDataSize(s);
    void *data;
    memset(&m, 0, sizeof(m));
    m.netId = netMsgId(raw, rawSize);                   /* 0x492780 */
    data = (void *)netMsgPayload(raw, rawSize, &size);  /* 0x4927d0 */
    m.data = data;
    m.size = (unsigned)size;
    m.sender = sender;
    m.latency = netPlayerGetLatency(sender);
    m.time = time;
    if (m.netId > 0x12 && m.netId != 0x20 && m.netId != 0x21 && m.netId != NETFACE_ID)    /* (rebuild only: an id the game never uses; 0x20: netmode.c, 0x21: netsync.c) */
        return;
    for (i = 0; i < s_nTab; i++)
        if (s_tab[i].id == (unsigned char)m.netId) {
            if (s_tab[i].kind == 0)
                gmpSendMsg(s_tab[i].addr, s_tab[i].msg, &m, NULL);
            else if (s_tab[i].kind == 1)
                gmpBroadcast(s_tab[i].msg, &m, 10, NULL, NULL, NULL);
        }
}

/* @ 0x4924e0  the pump: the transport's frame, then every queued event: a receive goes through the table, every
 * event then to the callback */
void gmNetPump(void)
{
    int type;
    NETSESSION *s;
    intptr_t a, b;
    if (!s_on)
        return;
    netPoolUpdate();
    while (netPoolPopMsg(&type, &s, &a, &b)) {
        if (type == NETEV_RECEIVE) {
            const unsigned char *raw = (const unsigned char *)netSessionGetRecieveDataPointer(s);
            int kind = netMsgKind(raw, netSessionGetRecieveDataSize(s));     /* 0x492750 */
            if (raw && kind == 0)
                dispatch(s, (NETPLAYER *)a, (unsigned)b);
            /* (kind 1, a remote gmp call parsed by 0x492840, is never sent by the game) */
        }
        if (s_cb)
            s_cb(type, s, a, b);
    }
}

static void netClockPart(const GSRVPART *p, unsigned latency);

/* @ 0x491c40  'GNET'. Interim: also the network clock's GSRV object (gmp 0x25b) */
static int gnetProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE: {              /* 0x492420 */
        int v = 1;
        s_nTab = 0;
        gmNetDefaults();
        if (cfgGetInt(NULL, "NET_Init", &v) && v == 0) {
            s_on = 0;
            logMsg("GNET: NET_Init 0: no network");
            return 1;
        }
        s_on = 1;
        if (!netSystemInit()) {
            netSystemTerm();
            s_on = 0;
            return 0;
        }
        s_cb = NULL;
        gmRaceNetInit();            /* (interim place of RACE 0x69) */
        netSetAdmit(netAdminAdmit); /* modern (server features): the bans */
        return 1;
    }
    case GMP_DESTROY:               /* 0x4924a0 */
        s_nTab = 0;
        netUpnpStop(1);             /* (modern NetUPnP: at the exit waited for at most 2 s) */
        if (s_on) {
            gmNetEnd();
            gmRaceNetTerm();
            netSystemTerm();
        }
        s_on = 0;
        return 1;
    case GMP_TIMER_CLASS:           /* 100 */
        gmNetPump();
        netAdminFrame(g_gmp.dt);    /* modern (server features) */
        netFaceFrame(g_gmp.dt);     /* modern (the players' pictures) */
        netUpnpFrame();             /* modern (Internet play, netupnp.c) */
        netJoinFrame();
        netObjFrameLog();           /* (test aid RCCARSRE_NETOBJLOG, netobj.c) */
        return 1;
    case 0x404:                     /* modern (server features): net id 0xa, a client's request */
        netAdminRequest((const GMNETMSG *)param);
        return 1;
    case 0x405:                     /* modern (server features): net id 0xb, the host's notice */
        netAdminNotice((const GMNETMSG *)param);
        return 1;
    case 0x406:                     /* modern (game modes in the network, src\modern\netmode.c): net id 0x20 */
        netModeMsg((const GMNETMSG *)param);
        return 1;
    case 0x407:                     /* modern (the added sync, src\modern\netsync.c): net id 0x21 */
        netSyncMsg((const GMNETMSG *)param);
        return 1;
    case 0x408:                     /* modern (the players' pictures): net id 0x22 */
        netFaceMsg((const GMNETMSG *)param);
        return 1;
    case 0x25b:                     /* (interim: GSYS's network clock part, 0x4a0d90's object) */
        if (param)
            netClockPart((const GSRVPART *)param, 0);
        return 1;
    case 3:
    case 5:
    case 6:
    case 0x68:
    case 0x69:
    case 0x6a:
    case 0x6b:
    case 0x6c:
    case 0x6d:
    case 0x6e:
    case 0x7e:
    case 0x7f:
        return 1;
    }
    return 0;
}

/* _GM_INIT_SYS_ADDR_NETWORK (0x48a2a0 step 56): 'GNET' (it gets every frame's message 100) and 'GSRV' */
int gmNetCreateAddress(void)
{
    s_gnet = gmpCreateAddress(GMP_FOURCC('G', 'N', 'E', 'T'), 0, GMPA_CLASS_TICK, gnetProc, NULL, 1);
    if (!s_gnet)
        return 0;
    gmNetRegister(0xa, 0x404, s_gnet);  /* modern (server features): free net ids 0xa / 0xb */
    gmNetRegister(0xb, 0x405, s_gnet);
    gmNetRegister(0x20, 0x406, s_gnet); /* modern (game modes in the network): a free net id */
    gmNetRegister(0x21, 0x407, s_gnet); /* modern (the added sync, netsync.c) */
    gmNetRegister(NETFACE_ID, 0x408, s_gnet);   /* modern (the players' pictures, netface.c) */
    return gsrvCreateAddress();
}

/* ================================ gmRaceNet ================================ */

NETSETTINGS g_netSet;               /* 0x149e010 */
NETREC g_netRec[6];                 /* 0x149e044 */
static char s_netMode[32];          /* modern (game modes in the network): the session's mode id, "" the race */
int g_netRecCount;                  /* 0x149e194 */
static NETREC s_tmp;                /* 0x149e198 */
static int s_nameOverride;          /* (modern) the record's name is PlayerName's, not the profile's */
static NETTLV *s_sessTlv;           /* 0x149e1d0 */
static NETTLV *s_plrTlv;            /* 0x149e1d4 */

#define TAG(a, b, c, d) GMP_FOURCC(a, b, c, d)

/* @ 0x4a76e0  gmRaceNetInit: the two TLV buffers (0x200 each), the callback, the settings and records cleared */
int gmRaceNetInit(void)
{
    s_sessTlv = netTlvCreate(NET_MAX_DATA);
    s_plrTlv = netTlvCreate(NET_MAX_DATA);
    if (!s_sessTlv || !s_plrTlv) {
        netTlvFree(s_sessTlv);
        netTlvFree(s_plrTlv);
        s_sessTlv = s_plrTlv = NULL;
        return 0;
    }
    if (!gmNetSetCallback(gmRaceNetEvent))
        return 0;
    memset(&g_netSet, 0, sizeof(g_netSet));
    memset(g_netRec, 0, sizeof(g_netRec));
    g_netRecCount = 0;
    memset(&s_tmp, 0, sizeof(s_tmp));
    memset(s_netMode, 0, sizeof(s_netMode));
    return 1;
}

/* @ 0x4a77a0 */
void gmRaceNetTerm(void)
{
    gmNetSetCallback(NULL);
    netTlvFree(s_sessTlv);
    netTlvFree(s_plrTlv);
    s_sessTlv = s_plrTlv = NULL;
    memset(&g_netSet, 0, sizeof(g_netSet));
    memset(g_netRec, 0, sizeof(g_netRec));
    g_netRecCount = 0;
}

/* @ 0x4a7750  the start flags cleared: a client its ready and loaded flags; the host WAIT, the start and loaded */
int gmRaceNetResetFlags(void)
{
    if (gsGetMode() == 8) {
        gmRaceNetSetReady(0);
        gmRaceNetSetLoaded(0);
        return 1;
    }
    gmRaceNetSetWait(0);
    gmRaceNetSetStart(0);
    gmRaceNetSetLoaded(0);
    return 1;
}

/* @ 0x4a7800  the host's settings from the configuration */
int gmRaceNetLoadSession(void)
{
    cfgGetInt("Network", "maxPlayersNum", &g_netSet.maxPlayers);
    cfgGetInt("Multiplayer", "enableCar1", &g_netSet.carOn[0][0]);
    cfgGetInt("Multiplayer", "enableCar2", &g_netSet.carOn[1][0]);
    cfgGetInt("Multiplayer", "enableCar3", &g_netSet.carOn[2][0]);
    cfgGetInt("Multiplayer", "maxUpgrCar1", &g_netSet.carOn[0][1]);
    cfgGetInt("Multiplayer", "maxUpgrCar2", &g_netSet.carOn[1][1]);
    cfgGetInt("Multiplayer", "maxUpgrCar3", &g_netSet.carOn[2][1]);
    cfgGetInt("Multiplayer", "maxLag", &g_netSet.maxLag);
    cfgGetInt("Multiplayer", "nLaps", &g_netSet.laps);
    if (g_netSet.laps < 1 || g_netSet.laps > 99)
        g_netSet.laps = 5;
    cfgGetInt("Multiplayer", "mapCode", &g_netSet.track);
    g_netSet.wait = 0;
    g_netSet.start = 0;
    cfgGetInt("Multiplayer", "bpsLevel", &g_netSet.bps);
    return 1;
}

/* @ 0x4a7920 */
int gmRaceNetSaveSession(void)
{
    cfgSetInt("Network", "maxPlayersNum", g_netSet.maxPlayers);
    cfgSetInt("Multiplayer", "enableCar1", g_netSet.carOn[0][0]);
    cfgSetInt("Multiplayer", "enableCar2", g_netSet.carOn[1][0]);
    cfgSetInt("Multiplayer", "enableCar3", g_netSet.carOn[2][0]);
    cfgSetInt("Multiplayer", "maxUpgrCar1", g_netSet.carOn[0][1]);
    cfgSetInt("Multiplayer", "maxUpgrCar2", g_netSet.carOn[1][1]);
    cfgSetInt("Multiplayer", "maxUpgrCar3", g_netSet.carOn[2][1]);
    cfgSetInt("Multiplayer", "nLaps", g_netSet.laps);
    cfgSetInt("Multiplayer", "mapCode", g_netSet.track);
    return 1;
}

/* @ 0x4a7a20  the local player's record (record 0, the only one): the car and parts from the configuration, the
 * chat colour and the name from the profile (+ 0x27e4 / + 0x27e8); the host is ready at once; every slot -1 */
int gmRaceNetLocal(PLAYER *p)
{
    int i;
    if (!p)
        return 0;
    g_netRecCount = 1;
    g_netRec[0].type = 1;
    cfgGetInt("Multiplayer", "car", &g_netRec[0].car);
    cfgGetInt("Multiplayer", "boost", &g_netRec[0].boost);
    cfgGetInt("Multiplayer", "reson", &g_netRec[0].reson);
    cfgGetInt("Multiplayer", "tires", &g_netRec[0].tires);
    cfgGetInt("Multiplayer", "skin", &g_netRec[0].skin);
    {   /* rebuild only, a test aid (default off): RCCARSRE_NETCAR=<0 .. 2> the network game's car */
        const char *v = getenv("RCCARSRE_NETCAR");
        if (v && v[0] >= '0' && v[0] <= '2' && !v[1])
            g_netRec[0].car = v[0] - '0';
    }
    if (g_netRec[0].car < 0 || g_netRec[0].car > 2)     /* (rebuild only: a broken value of the config) */
        g_netRec[0].car = 0;
    {   /* modern (the added cars in the network): the last look, kept in the configuration; test aid (default
         * off) RCCARSRE_NETLOOK=<id> */
        const char *v = getenv("RCCARSRE_NETLOOK");
        memset(g_netRec[0].look, 0, sizeof(g_netRec[0].look));
        memset(g_netRec[0].mskin, 0, sizeof(g_netRec[0].mskin));    /* (the Car setup page starts on paint 0) */
        if (v && v[0])
            lstrcpynA(g_netRec[0].look, v, sizeof(g_netRec[0].look));
        else
            cfgGetStr("Multiplayer", "look", g_netRec[0].look, sizeof(g_netRec[0].look));
        if (g_netRec[0].look[0] && modCarForNet(g_netRec[0].look, g_netRec[0].car) < 0) {
            int look = modLookFind(g_netRec[0].look);   /* (the look's own base car; a look gone: the game's car) */
            if (look > 2 && modLookBase(look) >= 0)
                g_netRec[0].car = modLookBase(look);
            else
                g_netRec[0].look[0] = 0;
        }
        if (g_netRec[0].look[0])
            logMsg("Network: the player's added car: %s (car %i)", g_netRec[0].look, g_netRec[0].car);
    }
    g_netRec[0].colour = p->value27e4;
    lstrcpynA(g_netRec[0].name, p->name2[0] ? p->name2 : p->name, sizeof(g_netRec[0].name));
    s_nameOverride = netDisplayName(g_netRec[0].name, g_netRec[0].name, sizeof(g_netRec[0].name));
    {   /* modern (2026-12-29): the Steam name, when there is one and PlayerName is not set */
        char *u = g_netRec[0].steam;
        memset(u, 0, sizeof(g_netRec[0].steam));
        if (netFaceName(u, sizeof(g_netRec[0].steam) - 4)) {
            if (g_netCfg.instance >= 2) {       /* (two instances on one PC) */
                size_t k = strlen(u);
                for (k = k > 12 ? 12 : k; k && ((unsigned char)u[k] & 0xc0) == 0x80; k--)
                    ;
                _snprintf(u + k, 4, " %i", g_netCfg.instance);
            }
            if (netFaceShown(u, g_netRec[0].name, sizeof(g_netRec[0].name)))
                s_nameOverride = 1;
            else {
                u[0] = 0;
                lstrcpynA(g_netRec[0].name, p->name2[0] ? p->name2 : p->name, sizeof(g_netRec[0].name));
            }
        }
        netFaceBegin(p);
    }
    logMsg("Network: the player's name in the session: \"%s\"%s", g_netRec[0].name,
           s_nameOverride ? g_netRec[0].steam[0] ? " (modern: the Steam profile's, not written to the profile)" :
                            " (modern: [General] PlayerName / the instance's default, not written to the profile)" : "");
    gmRaceNetSetReady(gsGetMode() == 7);
    for (i = 0; i < 6; i++)
        g_netRec[i].slot = -1;
    return 1;
}

/* @ 0x4a7b20  leaving the network game: the car choice back to the configuration, the colour / name back to the
 * profile (not saved here), no records */
int gmRaceNetLocalEnd(PLAYER *p)
{
    if (!p)
        return 0;
    gmRaceNetSaveLocal(p);
    p->value27e4 = g_netRec[0].colour;
    if (!s_nameOverride)            /* (modern: a display name of PlayerName never goes into the profile) */
        lstrcpynA(p->name2, g_netRec[0].name, sizeof(p->name2));
    g_netRecCount = 0;
    return 1;
}

/* @ 0x4a7b80 */
int gmRaceNetSaveLocal(PLAYER *p)
{
    if (!p)
        return 0;
    if (g_netRecCount > 0 && g_netRec[0].type == 1) {
        cfgSetInt("Multiplayer", "car", g_netRec[0].car);
        cfgSetInt("Multiplayer", "boost", g_netRec[0].boost);
        cfgSetInt("Multiplayer", "reson", g_netRec[0].reson);
        cfgSetInt("Multiplayer", "tires", g_netRec[0].tires);
        cfgSetInt("Multiplayer", "skin", g_netRec[0].skin);
        cfgSetStr("Multiplayer", "look", g_netRec[0].look);     /* (modern: the added car) */
    }
    return 1;
}

/* @ 0x4a7c30 */
void gmRaceNetKeepLocal(void)
{
    g_netRecCount = 1;
}

/* @ 0x4a8ad0  the record's car is allowed with its parts within the car's max upgrade */
static int carOk(const NETREC *r)
{
    int det;
    if (r->car < 0 || r->car > 2 || !g_netSet.carOn[r->car][0])
        return 0;
    det = g_netSet.carOn[r->car][1];
    return !(det < r->boost) && !(det < r->reson) && r->tires <= det;
}

/* @ 0x4a7c40  2 .. 6 players and the local car within the rules (all: every player ready and within them) */
int gmRaceNetCarsOk(int all)
{
    int i, ok = 1;
    if (g_netRecCount < 2 || g_netRecCount > 6)
        return 0;
    if (!all)
        return carOk(&g_netRec[0]);
    for (i = 0; i < g_netRecCount && ok; i++) {
        if (!gmRaceNetIsReady(i))
            return 0;
        ok = carOk(&g_netRec[i]);
    }
    return ok;
}

/* @ 0x4a7cb0  the local car, published */
void gmRaceNetSetCar(int car)
{
    g_netRec[0].car = car;
    gmRaceNetSendPlayer();
}

int gmRaceNetGetCar(int i)                  /* @ 0x4a7cc0 */
{
    return g_netRec[i].car;
}

void gmRaceNetSetLook(const char *id)
{
    char v[32];
    memset(v, 0, sizeof(v));
    lstrcpynA(v, id ? id : "", sizeof(v));
    if (!memcmp(v, g_netRec[0].look, sizeof(v)))
        return;
    memcpy(g_netRec[0].look, v, sizeof(v));
    gmRaceNetSendPlayer();
}

const char *gmRaceNetGetLook(int i)
{
    return i >= 0 && i < g_netRecCount ? g_netRec[i].look : "";
}

void gmRaceNetSetSkinId(const char *id)
{
    memset(g_netRec[0].mskin, 0, sizeof(g_netRec[0].mskin));
    if (id)
        memcpy(g_netRec[0].mskin, id, sizeof(g_netRec[0].mskin));
    g_netRec[0].mskin[39] = g_netRec[0].mskin[79] = 0;
}

const char *gmRaceNetGetSkinId(int i)
{
    static const char none[80];
    return i >= 0 && i < g_netRecCount ? g_netRec[i].mskin : none;
}

/* @ 0x4a7df0  a local part (k: 0 boost, 1 reson, 2 tires, 3 skin), published */
void gmRaceNetSetPart(int k, int v)
{
    int *p = k == 0 ? &g_netRec[0].boost : k == 1 ? &g_netRec[0].reson : k == 2 ? &g_netRec[0].tires :
             k == 3 ? &g_netRec[0].skin : NULL;
    if (p)
        *p = v;
    gmRaceNetSendPlayer();
}

/* @ 0x4a7e40  the four local parts {boost, reson, tires, skin}, published */
void gmRaceNetSetParts(const int *v)
{
    g_netRec[0].boost = v[0];
    g_netRec[0].reson = v[1];
    g_netRec[0].tires = v[2];
    g_netRec[0].skin = v[3];
    gmRaceNetSendPlayer();
}

/* @ 0x4a8140  car n's rule (allowed, its max upgrade), published with the session (the host's) */
void gmRaceNetSetCarRule(int n, int on, int det)
{
    g_netSet.carOn[n][0] = on;
    g_netSet.carOn[n][1] = det;
    gmRaceNetSendSession(netSessionGetActive());
}

/* @ 0x4a8170  the three cars' rules */
void gmRaceNetSetCarRules(const int *on, const int *det)
{
    int n;
    for (n = 0; n < 3; n++) {
        g_netSet.carOn[n][0] = on[n];
        g_netSet.carOn[n][1] = det[n];
    }
    gmRaceNetSendSession(netSessionGetActive());
}

int gmRaceNetCarAllowed(int n)              /* @ 0x4a81b0 */
{
    return g_netSet.carOn[n][0];
}

int gmRaceNetCarMaxUpgrade(int n)           /* @ 0x4a81c0 */
{
    return g_netSet.carOn[n][1];
}

void gmRaceNetSetSlot(int i, int slot)      /* @ 0x4a7ce0 */
{
    g_netRec[i].slot = slot;
}

int gmRaceNetGetSlot(int i)                 /* @ 0x4a7d00 */
{
    return g_netRec[i].slot;
}

int gmRaceNetGetColour(int i)               /* @ 0x4a7d50 */
{
    return g_netRec[i].colour;
}

const char *gmRaceNetName(int i)            /* @ 0x4a7dd0 */
{
    return g_netRec[i].name;
}

/* modern (server features): the name as players see it - the host's with "[HOST] " (display only: the NAME TLV, the
 * saves, bans.txt and the chat log's name field keep the plain name) */
const char *gmRaceNetShownName(int i)
{
    static char buf[4][0x20];
    static int k;
    char *b = buf[k++ & 3];
    if (i < 0 || i >= g_netRecCount)
        return "";
    if (netPlayerId(g_netRec[i].player) != 1)
        return g_netRec[i].name;
    _snprintf(b, 0x1f, "[HOST] %s", g_netRec[i].name);
    b[0x1f] = 0;
    return b;
}

/* @ 0x4a7ea0 */
int gmRaceNetGetPart(int i, int k)
{
    switch (k) {
    case 0:
        return g_netRec[i].boost;
    case 1:
        return g_netRec[i].reson;
    case 2:
        return g_netRec[i].tires;
    case 3:
        return g_netRec[i].skin;
    }
    return -1;
}

/* @ 0x4a7f30 */
void gmRaceNetSetReady(int on)
{
    if (on)
        g_netRec[0].flags |= 1;
    else
        g_netRec[0].flags &= ~1u;
    gmRaceNetSendPlayer();
}

int gmRaceNetIsReady(int i)                 /* @ 0x4a7f50 */
{
    return (int)(g_netRec[i].flags & 1);
}

/* @ 0x4a7f70 */
void gmRaceNetSetLoaded(int on)
{
    if (on)
        g_netRec[0].flags |= 2;
    else
        g_netRec[0].flags &= ~2u;
    gmRaceNetSendPlayer();
}

int gmRaceNetIsLoaded(int i)                /* @ 0x4a7f90 (H: the & 2 test; not in the decompiles) */
{
    return (int)(g_netRec[i].flags & 2);
}

/* @ 0x4a7fb0 */
int gmRaceNetSetLaps(int laps)
{
    if (laps < 1 || laps > 99)
        return 0;
    g_netSet.laps = laps;
    gmRaceNetSendSession(netSessionGetActive());
    return 1;
}

int gmRaceNetGetLaps(void)                  /* @ 0x4a7fe0 */
{
    return g_netSet.laps;
}

/* modern (2026-12-04, the user: every animation and hit synced): the session TLV's 'SYNC' = 1 says the host sends
 * the added sync (src\modern\netsync.c); an original or older host sends none */
static int s_netSync;

int gmRaceNetGetSync(void)
{
    return gsGetMode() == 7 ? 1 : gsGetMode() == 8 ? s_netSync : 0;
}

/* modern (2026-12-03, the user: the host sets the weather, every player races in it): the session TLV's 'WTHR' */
static int s_netWeather = -1;       /* -1: not chosen yet (the host's lobby starts with the Quick race's choice) */

int gmRaceNetSetWeather(int w)
{
    if (w < WEATHER_CLEAR || w >= weatherCount())
        return 0;
    s_netWeather = w;
    gmRaceNetSendSession(netSessionGetActive());
    return 1;
}

int gmRaceNetGetWeather(void)
{
    const char *env = getenv("RCCARSRE_WEATHER");  /* (a test aid: a host's weather without the lobby's row; a
                                                     * value or an id) */
    if (s_netWeather < 0 && env && *env && gsGetMode() == 7) {
        int e = *env >= '0' && *env <= '9' ? atoi(env) : weatherFind(env);
        if (e >= 0 && e < weatherCount())
            return e;
    }
    return s_netWeather < 0 ? weatherChoice() : s_netWeather;  /* (not chosen: the Quick race's, Default at the
                                                                 * start) */
}

int gmRaceNetGetBps(void)                   /* @ 0x4a7ff0 */
{
    return g_netSet.bps;
}

int gmRaceNetCount(void)                    /* @ 0x4a8000 */
{
    return g_netRecCount;
}

int gmRaceNetSetStart(int on)               /* @ 0x4a8010 */
{
    g_netSet.start = on;
    return 1;
}

int gmRaceNetGetStart(void)                 /* @ 0x4a8020 */
{
    return g_netSet.start;
}

/* @ 0x4a8030 */
void gmRaceNetSetWait(int on)
{
    g_netSet.wait = on;
    gmRaceNetSendSession(netSessionGetActive());
}

/* @ 0x4a8050  a copy of record i (zeroed when there is none) */
static int getRec(int i, NETREC *out)
{
    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (i < 0 || i >= g_netRecCount)
        return 0;
    *out = g_netRec[i];
    return 1;
}

NETPLAYER *gmRaceNetPlayer(int i)           /* @ 0x4a80a0 */
{
    return i >= 0 && i < g_netRecCount ? g_netRec[i].player : NULL;
}

NETREC *gmRaceNetRec(int i)                 /* @ 0x4a80d0 */
{
    return i >= 0 && i < g_netRecCount ? &g_netRec[i] : NULL;
}

/* @ 0x4a8100 */
int gmRaceNetSetTrack(int track)
{
    if (track < 0 || (track >= 10 && !modTrackValid(track)))  /* (modern: an added track too, its id in 'MTRK') */
        return 0;
    g_netSet.track = track;
    gmRaceNetSendSession(netSessionGetActive());
    return 1;
}

int gmRaceNetGetTrack(void)                 /* @ 0x4a8130 */
{
    return g_netSet.track;
}

/* modern (game modes in the network; not in the original): the session's game mode, the id a mod registered with
 * rc.registerMode ("" the original's race). The host sets it (the lobby's /mode), it travels in the session TLV as
 * 'MODE' (32 bytes), so a player who joins later has it too. */
int gmRaceNetSetMode(const char *id)
{
    char v[32];
    memset(v, 0, sizeof(v));
    lstrcpynA(v, id ? id : "", sizeof(v));
    if (!memcmp(v, s_netMode, sizeof(v)))
        return 1;
    memcpy(s_netMode, v, sizeof(v));
    gmRaceNetSendSession(netSessionGetActive());
    return 1;
}

const char *gmRaceNetGetMode(void)
{
    return s_netMode;
}

/* @ 0x4a81d0  the session TLV: NLAP, TRID, CAR1 / DET1 .. CAR3 / DET3, WAIT, BPSL, MLAG */
static void *sessionTlv(int *size)
{
    netTlvClear(s_sessTlv);
    netTlvAdd(s_sessTlv, TAG('N', 'L', 'A', 'P'), &g_netSet.laps, 4);
    {   /* (modern, 2026-12-04: an added track goes as its id 'MTRK'; TRID then 0, what an original peer races) */
        static int trid;
        static char mtrk[32];
        trid = g_netSet.track < 10 ? g_netSet.track : 0;
        netTlvAdd(s_sessTlv, TAG('T', 'R', 'I', 'D'), &trid, 4);
        if (g_netSet.track >= 10) {
            memset(mtrk, 0, sizeof(mtrk));
            lstrcpynA(mtrk, modTrackId(g_netSet.track), sizeof(mtrk));
            netTlvAdd(s_sessTlv, TAG('M', 'T', 'R', 'K'), mtrk, sizeof(mtrk));
        }
    }
    netTlvAdd(s_sessTlv, TAG('C', 'A', 'R', '1'), &g_netSet.carOn[0][0], 4);
    netTlvAdd(s_sessTlv, TAG('D', 'E', 'T', '1'), &g_netSet.carOn[0][1], 4);
    netTlvAdd(s_sessTlv, TAG('C', 'A', 'R', '2'), &g_netSet.carOn[1][0], 4);
    netTlvAdd(s_sessTlv, TAG('D', 'E', 'T', '2'), &g_netSet.carOn[1][1], 4);
    netTlvAdd(s_sessTlv, TAG('C', 'A', 'R', '3'), &g_netSet.carOn[2][0], 4);
    netTlvAdd(s_sessTlv, TAG('D', 'E', 'T', '3'), &g_netSet.carOn[2][1], 4);
    netTlvAdd(s_sessTlv, TAG('W', 'A', 'I', 'T'), &g_netSet.wait, 4);
    netTlvAdd(s_sessTlv, TAG('B', 'P', 'S', 'L'), &g_netSet.bps, 4);
    netTlvAdd(s_sessTlv, TAG('M', 'L', 'A', 'G'), &g_netSet.maxLag, 4);
    if (s_netMode[0])                   /* modern (game modes in the network) */
        netTlvAdd(s_sessTlv, TAG('M', 'O', 'D', 'E'), s_netMode, sizeof(s_netMode));
    {                                   /* modern (the host's weather; clear is no tag: as an original host's) */
        static int w;
        static char id[32];
        w = gmRaceNetGetWeather();
        if (w > WEATHER_CLEAR && weatherId(w)) {   /* (the value, and its id: the clients find it by the id in
                                                     * their own mods' list, which may be in another order) */
            netTlvAdd(s_sessTlv, TAG('W', 'T', 'H', 'R'), &w, 4);
            memset(id, 0, sizeof(id));
            lstrcpynA(id, weatherId(w), sizeof(id));
            netTlvAdd(s_sessTlv, TAG('W', 'T', 'I', 'D'), id, sizeof(id));
        }
    }
    {                                   /* modern (the added sync, netsync.c): this host sends it */
        static int one = 1;
        netTlvAdd(s_sessTlv, TAG('S', 'Y', 'N', 'C'), &one, 4);
    }
    {   /* modern (2026-12-10, the user: a client whose mod version differs from the host's can't get ready): the
         * host's loaded mods that have a version, "name=version\n" each (modfs.c modsVersionList); last, so that a
         * full buffer drops only this */
        static char list[MVER_MAX];
        if (modsVersionList(list, sizeof(list)) > 0)
            netTlvAdd(s_sessTlv, TAG('M', 'V', 'E', 'R'), list, (unsigned)strlen(list) + 1);
    }
    return netTlvGetBuffer(s_sessTlv, size);
}

/* the session TLV's buffer for netSessionStart (0x4ce670) */
void *gmRaceNetSessionData(int *size)
{
    return sessionTlv(size);
}

/* @ 0x4a88c0  the local player's TLV: _CAR, COLR, _BST, _RES, TYRE, SKIN, _RDY, NAME (16 bytes) */
static void *playerTlv(int *size)
{
    netTlvClear(s_plrTlv);
    netTlvAdd(s_plrTlv, TAG('_', 'C', 'A', 'R'), &g_netRec[0].car, 4);
    netTlvAdd(s_plrTlv, TAG('C', 'O', 'L', 'R'), &g_netRec[0].colour, 4);
    netTlvAdd(s_plrTlv, TAG('_', 'B', 'S', 'T'), &g_netRec[0].boost, 4);
    netTlvAdd(s_plrTlv, TAG('_', 'R', 'E', 'S'), &g_netRec[0].reson, 4);
    netTlvAdd(s_plrTlv, TAG('T', 'Y', 'R', 'E'), &g_netRec[0].tires, 4);
    netTlvAdd(s_plrTlv, TAG('S', 'K', 'I', 'N'), &g_netRec[0].skin, 4);
    netTlvAdd(s_plrTlv, TAG('_', 'R', 'D', 'Y'), &g_netRec[0].flags, 4);
    netTlvAdd(s_plrTlv, TAG('N', 'A', 'M', 'E'), g_netRec[0].name, 0x10);
    if (g_netRec[0].steam[0])           /* modern (2026-12-29: the Steam name, UTF-8) */
        netTlvAdd(s_plrTlv, TAG('S', 'T', 'N', 'M'), g_netRec[0].steam, sizeof(g_netRec[0].steam));
    g_netRec[0].cp = (int)langCodePage();   /* modern (2027-01-02, GitHub issue 9: the others' games may have other letters) */
    netTlvAdd(s_plrTlv, TAG('C', 'P', 'A', 'G'), &g_netRec[0].cp, 4);
    if (g_netRec[0].look[0])            /* modern (the added cars; a game car: no tag, as an original peer) */
        netTlvAdd(s_plrTlv, TAG('L', 'O', 'O', 'K'), g_netRec[0].look, sizeof(g_netRec[0].look));
    if (g_netRec[0].mskin[0])           /* modern (2026-12-10: a mod's registered skin; none: SKIN's paint) */
        netTlvAdd(s_plrTlv, TAG('M', 'S', 'K', 'N'), g_netRec[0].mskin, sizeof(g_netRec[0].mskin));
    return netTlvGetBuffer(s_plrTlv, size);
}

/* @ 0x4a8300  the local player's TLV as its peer info */
void gmRaceNetSendPlayer(void)
{
    int size = 0;
    void *buf;
    if (!s_plrTlv)
        return;
    buf = playerTlv(&size);
    netPlayerSetData(NULL, buf, size, 0, 1);
}

/* @ 0x4a87c0  the session TLV as the session's data (the host's SetApplicationDesc) */
void gmRaceNetSendSession(NETSESSION *s)
{
    int size = 0;
    void *buf;
    if (!s_sessTlv)
        return;
    buf = sessionTlv(&size);
    netSessionSetData(s, buf, size);
}

/* modern (2026-12-10, the user: "if someone's differs in multiplayer, warn that the host has another version and
 * they can't be Ready until they update"): the host's 'MVER' list against this machine's loaded mods; a mod of the
 * host's list that is here with another version, without one, or not loaded is a mismatch (a mod the host lacks or
 * that has no version there is not compared). The lobby (menunet.c) refuses Ready while there is one. */
static MODVERDIFF s_verDiff[MVER_DIFFS];
static int s_nVerDiff;

static void modVersionCompare(const char *list)
{
    MODVERDIFF d[MVER_DIFFS];
    const char *p = list, *nl;
    int n = 0, k, same;
    memset(d, 0, sizeof(d));
    for (; *p && n < MVER_DIFFS; p = nl ? nl + 1 : p + strlen(p)) {
        const char *eq, *here;
        char name[64], ver[MODS_VERSION_MAX];
        nl = strchr(p, '\n');
        eq = strchr(p, '=');
        if (!eq || (nl && eq > nl) || eq == p)
            continue;
        lstrcpynA(name, p, (int)(eq - p) + 1 < (int)sizeof(name) ? (int)(eq - p) + 1 : (int)sizeof(name));
        lstrcpynA(ver, eq + 1, (nl ? (int)(nl - eq) : (int)strlen(eq + 1) + 1) < (int)sizeof(ver) ?
                  (nl ? (int)(nl - eq) : (int)strlen(eq + 1) + 1) : (int)sizeof(ver));
        here = modsVersion(name);
        if (here && !strcmp(here, ver))
            continue;
        lstrcpynA(d[n].name, name, sizeof(d[n].name));
        lstrcpynA(d[n].host, ver, sizeof(d[n].host));
        lstrcpynA(d[n].here, here ? here : "", sizeof(d[n].here));
        d[n].missing = !here;
        n++;
    }
    same = n == s_nVerDiff && !memcmp(d, s_verDiff, sizeof(d));
    memcpy(s_verDiff, d, sizeof(d));
    s_nVerDiff = n;
    if (same)
        return;
    if (!n)
        logMsg("Network: the mods' versions match the host's");
    for (k = 0; k < n; k++)
        logWarn("Network: the host's mod %s is version %s, here %s: Ready is refused until it is updated",
                d[k].name, d[k].host, d[k].missing ? "not loaded" : d[k].here[0] ? d[k].here : "without a version");
}

int gmRaceNetModDiffs(const MODVERDIFF **out)
{
    if (gsGetMode() != 8)
        return 0;
    if (out)
        *out = s_verDiff;
    return s_nVerDiff;
}

/* @ 0x4a86b0  the session TLV read into the settings */
static void readSession(NETSESSION *s)
{
    unsigned char tmp[NET_MAX_DATA];
    int size = netSessionGetDataSize(s);
    const void *p = netSessionGetDataPointer(s, size);
    NETTLV *t;
    if (!p || size > NET_MAX_DATA)
        return;
    memcpy(tmp, p, (size_t)size);
    t = netTlvAttach(tmp, size);
    netTlvGet(t, TAG('N', 'L', 'A', 'P'), &g_netSet.laps, 4, NULL);
    netTlvGet(t, TAG('T', 'R', 'I', 'D'), &g_netSet.track, 4, NULL);
    {   /* (modern: the host's added track by its id; this machine without it races TRID and says so) */
        char v[32];
        static char missing[32];
        memset(v, 0, sizeof(v));
        if (netTlvGet(t, TAG('M', 'T', 'R', 'K'), v, sizeof(v), NULL) && v[0]) {
            int k = modTrackFind(v);
            v[sizeof(v) - 1] = 0;
            if (k >= 0) {
                g_netSet.track = k;
                missing[0] = 0;
            } else if (strcmp(missing, v)) {
                lstrcpynA(missing, v, sizeof(missing));
                logWarn("Network: the host's track %s (a mod's) is not here: the race would be on track %i", v,
                        g_netSet.track);
            }
        }
    }
    netTlvGet(t, TAG('C', 'A', 'R', '1'), &g_netSet.carOn[0][0], 4, NULL);
    netTlvGet(t, TAG('D', 'E', 'T', '1'), &g_netSet.carOn[0][1], 4, NULL);
    netTlvGet(t, TAG('C', 'A', 'R', '2'), &g_netSet.carOn[1][0], 4, NULL);
    netTlvGet(t, TAG('D', 'E', 'T', '2'), &g_netSet.carOn[1][1], 4, NULL);
    netTlvGet(t, TAG('C', 'A', 'R', '3'), &g_netSet.carOn[2][0], 4, NULL);
    netTlvGet(t, TAG('D', 'E', 'T', '3'), &g_netSet.carOn[2][1], 4, NULL);
    netTlvGet(t, TAG('W', 'A', 'I', 'T'), &g_netSet.wait, 4, NULL);
    netTlvGet(t, TAG('B', 'P', 'S', 'L'), &g_netSet.bps, 4, NULL);
    netTlvGet(t, TAG('M', 'L', 'A', 'G'), &g_netSet.maxLag, 4, NULL);
    {                                   /* modern (game modes in the network): no 'MODE' = the original's race */
        char v[32];
        memset(v, 0, sizeof(v));
        netTlvGet(t, TAG('M', 'O', 'D', 'E'), v, sizeof(v), NULL);
        v[sizeof(v) - 1] = 0;
        if (strcmp(v, s_netMode))
            logMsg("Network: the session's game mode: %s", v[0] ? v : "(the race)");
        memcpy(s_netMode, v, sizeof(v));
    }
    {                                   /* modern (the added sync): no 'SYNC' = each machine runs its own */
        int v = 0;
        netTlvGet(t, TAG('S', 'Y', 'N', 'C'), &v, 4, NULL);
        if ((v == 1) != s_netSync)
            logMsg("Network: the session's added sync (seagulls, spiders, periscopes, UFOs, lightning): %s",
                   v == 1 ? "the host sends it" : "none");
        s_netSync = v == 1;
    }
    {                                   /* modern (the host's weather): no 'WTHR' = clear */
        int w = WEATHER_CLEAR;
        char id[32];
        unsigned got = 0;
        memset(id, 0, sizeof(id));
        netTlvGet(t, TAG('W', 'T', 'H', 'R'), &w, 4, NULL);
        if (w != WEATHER_CLEAR && netTlvGet(t, TAG('W', 'T', 'I', 'D'), id, sizeof(id), &got) && got) {
            int k;
            id[sizeof(id) - 1] = 0;
            if ((k = weatherFind(id)) < 0) {
                if (w != gmRaceNetGetWeather())
                    logWarn("Network: the session's weather \"%s\" is not in this game's mods: Default", id);
                k = WEATHER_CLEAR;
            }
            w = k;
        }
        if (w < WEATHER_CLEAR || w >= weatherCount())
            w = WEATHER_CLEAR;
        if (w != gmRaceNetGetWeather())
            logMsg("Network: the session's weather: %i (%s)", w, weatherId(w) ? weatherId(w) : "?");
        s_netWeather = w;
    }
    if (gsGetMode() == 8) {             /* modern (the mods' versions): no 'MVER' = nothing to compare */
        char list[MVER_MAX];
        unsigned got = 0;
        memset(list, 0, sizeof(list));
        netTlvGet(t, TAG('M', 'V', 'E', 'R'), list, sizeof(list) - 1, &got);
        modVersionCompare(list);
    }
    if (g_netSet.track < 0 || (g_netSet.track > 9 && !modTrackValid(g_netSet.track)))  /* (rebuild only: values
                                                                                        * from the network checked) */
        g_netSet.track = 0;
    if (g_netSet.bps < 0 || g_netSet.bps > 4)
        g_netSet.bps = 4;
    if (g_netSet.laps < 1 || g_netSet.laps > 99)
        g_netSet.laps = 5;
}

/* @ 0x4a87f0  a remote record from its player's TLV */
static void readPlayer(NETREC *r)
{
    unsigned char tmp[NET_MAX_DATA];
    int size = netPlayerGetDataSize(r->player);
    const void *p = netPlayerGetDataPointer(r->player, size);
    NETTLV *t;
    if (!p || size > NET_MAX_DATA)
        return;
    memcpy(tmp, p, (size_t)size);
    t = netTlvAttach(tmp, size);
    netTlvGet(t, TAG('_', 'C', 'A', 'R'), &r->car, 4, NULL);
    netTlvGet(t, TAG('C', 'O', 'L', 'R'), &r->colour, 4, NULL);
    netTlvGet(t, TAG('_', 'B', 'S', 'T'), &r->boost, 4, NULL);
    netTlvGet(t, TAG('_', 'R', 'E', 'S'), &r->reson, 4, NULL);
    netTlvGet(t, TAG('T', 'Y', 'R', 'E'), &r->tires, 4, NULL);
    netTlvGet(t, TAG('S', 'K', 'I', 'N'), &r->skin, 4, NULL);
    netTlvGet(t, TAG('_', 'R', 'D', 'Y'), &r->flags, 4, NULL);
    netTlvGet(t, TAG('N', 'A', 'M', 'E'), r->name, 0x10, NULL);
    r->name[0xf] = 0;
    memset(r->steam, 0, sizeof(r->steam));  /* modern (2026-12-29): the Steam name in this game's letters; none: NAME */
    netTlvGet(t, TAG('S', 'T', 'N', 'M'), r->steam, sizeof(r->steam), NULL);
    r->steam[sizeof(r->steam) - 1] = 0;
    r->cp = 0;
    netTlvGet(t, TAG('C', 'P', 'A', 'G'), &r->cp, 4, NULL);
    if (r->cp < 1250 || r->cp > 1258)
        r->cp = 0;
    {
        char shown[0x10];
        memset(shown, 0, sizeof(shown));
        if (r->steam[0] ? netFaceShown(r->steam, shown, sizeof(shown)) :
                          r->cp && r->cp != (int)langCodePage() && netFaceShownCp((unsigned)r->cp, r->name, shown, sizeof(shown)))
            memcpy(r->name, shown, sizeof(shown));
    }
    memset(r->look, 0, sizeof(r->look));    /* modern (the added cars): no 'LOOK' = the game's car */
    netTlvGet(t, TAG('L', 'O', 'O', 'K'), r->look, sizeof(r->look), NULL);
    r->look[sizeof(r->look) - 1] = 0;
    memset(r->mskin, 0, sizeof(r->mskin));  /* modern (2026-12-10): no 'MSKN' = SKIN's paint */
    netTlvGet(t, TAG('M', 'S', 'K', 'N'), r->mskin, sizeof(r->mskin), NULL);
    r->mskin[39] = r->mskin[79] = 0;
    if (r->car < 0 || r->car > 2)                       /* (rebuild only) */
        r->car = 0;
    r->boost &= 3, r->reson &= 3, r->tires &= 3;
}

/* @ 0x4a8350  the timed message: to every player i (record 0 = this machine) {max latency + base - latency_i,
 * arg}, guaranteed and non-sequential; the receivers act after the delay */
int gmRaceNetTimed(int netId, int baseMs, int arg)
{
    int n = g_netRecCount, i;
    unsigned maxLat = 0;
    if ((unsigned)netId > 0x12)
        return 0;
    for (i = 0; i < n; i++) {
        unsigned l = netPlayerGetLatency(gmRaceNetPlayer(i));
        if (maxLat < l)
            maxLat = l;
    }
    for (i = 0; i < n; i++) {
        NETPLAYER *p = gmRaceNetPlayer(i);
        int v[2];
        v[0] = (int)(maxLat + (unsigned)baseMs - netPlayerGetLatency(p));
        v[1] = arg;
        if (!gmNetSend0(p, netId, v, 8, NETSEND_GUARANTEED | NETSEND_NONSEQ))
            return 0;
    }
    return 1;
}

/* @ 0x4a8330 */
void gmRaceNetTimed0(int netId, int baseMs)
{
    gmRaceNetTimed(netId, baseMs, 0);
}

/* @ 0x4a8400  the start hand-shake's flag (4) set and published (the host also republishes the session) */
void gmRaceNetHandshakeOn(void)
{
    g_netRec[0].flags |= 4;
    if (gsGetMode() == 7)
        gmRaceNetSendSession(netSessionGetActive());
    gmRaceNetSendPlayer();
}

/* @ 0x4a8430 */
void gmRaceNetHandshakeOff(void)
{
    g_netRec[0].flags &= ~4u;
    gmRaceNetSendPlayer();
}

int gmRaceNetInHandshake(int i)             /* @ 0x4a8450 */
{
    return (int)(g_netRec[i].flags & 4);
}

/* @ 0x4a89d0  the record of the player (the count when there is none) */
static int indexOf(NETPLAYER *p)
{
    int i;
    for (i = 0; i < g_netRecCount; i++)
        if (g_netRec[i].player == p)
            return i;
    return i;
}

/* @ 0x4a89b0 */
int gmRaceNetIndexOf(NETPLAYER *p)
{
    int i = indexOf(p);
    return i == g_netRecCount ? -1 : i;
}

/* @ 0x4a8a00  a new record at the end (full: the session's maximum; modern: at most 6) */
static int addRec(const NETREC *r)
{
    if (g_netRecCount == g_netSet.maxPlayers || g_netRecCount >= 6)
        return 0;
    g_netRec[g_netRecCount] = *r;
    g_netRec[g_netRecCount].slot = -1;
    g_netRecCount++;
    return 1;
}

/* @ 0x4a8a60 */
static void removeRec(int i)
{
    int n = g_netRecCount - i - 1;
    if (n > 0)
        memmove(&g_netRec[i], &g_netRec[i + 1], (size_t)n * sizeof(NETREC));
    g_netRecCount--;
    g_netRec[g_netRecCount].slot = -1;
}

void gmRaceNetDescribe(char *out, int size)
{
    int i, n = 0;
    out[0] = 0;
    for (i = 0; i < g_netRecCount && n < size - 48; i++)
        n += _snprintf(out + n, (size_t)(size - n), "%s%s(car %i, flags %x, slot %i)", i ? ", " : "",
                       g_netRec[i].name, g_netRec[i].car, g_netRec[i].flags, g_netRec[i].slot);
}

/* @ 0x4a8470  the game events as gmp broadcasts (1000 an enumerated session; 0x3e9 the session's settings changed,
 * on a client; 0x3ea the connect is done; 0x3eb the session is lost; 0x3ec a player joined; 0x3ed one left; 0x3ee
 * one's data changed) */
void gmRaceNetEvent(int type, NETSESSION *s, intptr_t a, intptr_t b)
{
    NETPLAYER *p = (NETPLAYER *)a;
    int i, reason = (int)b;
    switch (type) {
    case NETEV_SESSION:
        if (s != netSessionGetActive()) {
            gmpBroadcast(1000, s, 0, NULL, NULL, NULL);
            return;
        }
        readSession(s);
        if (gsGetMode() == 8)
            gmpBroadcast(0x3e9, s, 0, NULL, NULL, NULL);
        break;
    case NETEV_CONNECT:
        gmpBroadcast(0x3ea, s, 0, NULL, NULL, NULL);
        readSession(s);
        gmpBroadcast(0x3e9, s, 0, NULL, NULL, NULL);
        break;
    case NETEV_TERMINATE:
        if (reason != 1)
            gmpBroadcast(0x3eb, &reason, 0, NULL, NULL, NULL);
        if (g_netRecCount > 0)
            gmRaceNetKeepLocal();
        break;
    case NETEV_PLAYER_CREATE:
        s_tmp.slot = -1;
        if (p != netSessionGetPlayerLocal(s)) {
            memset(&s_tmp, 0, sizeof(s_tmp));
            s_tmp.slot = -1;
            s_tmp.player = p;
            s_tmp.type = 2;
            netFaceNew(netPlayerId(p));
            readPlayer(&s_tmp);
            addRec(&s_tmp);
            gmpBroadcast(0x3ec, &s_tmp, 0, NULL, NULL, NULL);
            return;
        }
        g_netRec[0].player = p;
        break;
    case NETEV_PLAYER_DESTROY:
        if (p == netSessionGetPlayerLocal(s)) {
            g_netRec[0].player = NULL;
            return;
        }
        i = indexOf(p);
        if (i != g_netRecCount) {
            getRec(i, &s_tmp);
            removeRec(i);
            gmpBroadcast(0x3ed, &s_tmp, 0, NULL, NULL, NULL);
        }
        break;
    case NETEV_PLAYER_INFO:
        i = indexOf(p);
        if ((i != g_netRecCount || g_netRec[0].type != 1) && i < 6) {
            if (p != netSessionGetPlayerLocal(s))
                readPlayer(&g_netRec[i]);
            gmpBroadcast(0x3ee, &g_netRec[i], 0, NULL, NULL, NULL);
        }
        break;
    }
}

/* ================================ GSRV ================================ */

typedef struct GSRVOBJ {            /* 0x149b3c8: 16 bytes */
    GMPADDR *addr;                  /* +0x00 */
    unsigned char id;               /* +0x04 the registration order */
    float timer;                    /* +0x08 */
    float period;                   /* +0x0c 1 / sends per second; <= 0: every queued part goes */
} GSRVOBJ;

static GSRVOBJ s_srv[254];          /* 0x149b3c8 */
static int s_nSrv;                  /* 0x149afd8 */
static unsigned char s_bundle[1000];    /* 0x149afdc */
static int s_bundleSize;            /* 0x149c3ac */
static int s_bundleG;               /* 0x149c3a8 a guaranteed part is in it */
static GMPADDR *s_srvAddr;          /* 0x149c3b0 */
static int s_srvStarted;            /* 0x149c3b4 */

/* @ 0x4a6240 */
void gsrvRegister(GMPADDR *a, int sendsPerSecond)
{
    char name[16];
    if (s_nSrv > 0xfd) {
        logErr("too many handlers is registered");
        return;
    }
    memset(&s_srv[s_nSrv], 0, sizeof(s_srv[0]));
    s_srv[s_nSrv].addr = a;
    s_srv[s_nSrv].id = (unsigned char)s_nSrv;
    s_srv[s_nSrv].period = sendsPerSecond > 0 ? (float)(1.0 / (double)sendsPerSecond) : -1.0f;  /* 0x4a68c0 */
    name[0] = 0;
    if (a)
        gmpID2Str(a->id, name);
    logLevel(5, "gm server registration: %s %d -> %d\n", name, a ? a->nmb : 0, s_nSrv);
    s_nSrv++;
}

static GSRVOBJ *byAddr(GMPADDR *a)      /* 0x4a68e0 */
{
    int i;
    for (i = 0; a && i < s_nSrv; i++)
        if (s_srv[i].addr == a)
            return &s_srv[i];
    return NULL;
}

/* @ 0x4a62f0  a registered object's sends per second (a change restarts its timer) */
void gsrvSetRate(GMPADDR *a, int sendsPerSecond)
{
    GSRVOBJ *o = byAddr(a);
    char name[16];
    float p;
    name[0] = 0;
    if (a)
        gmpID2Str(a->id, name);
    if (!o) {
        logErr("gmServerSetNSends(): call before registration addrID=%s, addrNmb=%d", name, a ? a->nmb : 0);
        return;
    }
    p = sendsPerSecond > 0 ? (float)(1.0 / (double)sendsPerSecond) : -1.0f;  /* 0x4a68c0 */
    if (1e-06 <= fabs((double)o->period - (double)p)) {
        o->period = p;
        o->timer = 0.0f;
        logLevel(5, "server change frequency (for:%s-%d) (%f)\n", name, a->nmb, (double)p);
    }
}

static GSRVOBJ *byId(unsigned char id)  /* 0x4a6920 */
{
    int i;
    for (i = 0; i < s_nSrv; i++)
        if (s_srv[i].id == id)
            return &s_srv[i];
    return NULL;
}

/* @ 0x4a63a0  a part for this frame's bundle (host only); an object with a period sends only when its timer passed
 * it (unless guaranteed) */
void gsrvQueue(GMPADDR *a, int len, const void *data, int guaranteed)
{
    GSRVOBJ *o;
    if (gsGetMode() != 7)
        return;
    len &= 0xff;
    if (999 < s_bundleSize + 2 + len) {
        logErr("too many packets for sending");
        return;
    }
    if (!(o = byAddr(a))) {
        logErr("try to send message before registration");
        return;
    }
    if (!guaranteed && o->period > 0.0f) {
        float t;
        if (o->timer < o->period)
            return;
        t = o->timer;
        do
            t -= o->period;
        while (o->period <= t);
        o->timer = t;
    }
    s_bundle[s_bundleSize] = o->id;
    s_bundle[s_bundleSize + 1] = (unsigned char)len;
    if (len)
        memcpy(s_bundle + s_bundleSize + 2, data, (size_t)len);
    if (guaranteed)
        s_bundleG = 1;
    s_bundleSize += 2 + len;
}

/* @ 0x4a6690 (GSRV 0x6d)  the bundle empty, the table empty (the objects register after this), net id 4 */
void gsrvBegin(void)
{
    int mode = gsGetMode();
    s_bundleSize = 0;
    s_srvStarted = 0;
    s_bundleG = 0;
    s_nSrv = 0;
    if (mode == 7 || mode == 8)
        gmNetRegister(4, 0x3f8, s_srvAddr);
}

/* @ 0x4a66e0 (GSRV 0x6e) */
void gsrvEnd(void)
{
    int mode = gsGetMode();
    if (mode == 7 || mode == 8)
        gmNetUnregister(s_srvAddr);
    s_bundleSize = 0;
    s_nSrv = 0;
    s_srvStarted = 0;
}

/* @ 0x4a6730 (GSRV 0x3f7) */
void gsrvStarted(void)
{
    s_srvStarted = 1;
}

/* GSRV 0x80: @ 0x4a6740 the bundle out (non-sequential, no loop-back, 2000 ms; guaranteed when a part is), then
 * @ 0x4a68a0 every object's timer + dt */
void gsrvFrame(float dt)
{
    int i;
    if (gsGetMode() == 7 && s_bundleSize) {
        if (!s_bundleG)
            gmNetSend(NET_TO_ALL, 4, s_bundle, s_bundleSize, NETSEND_NONSEQ | NETSEND_NOLOOPBACK, 2000);
        else
            gmNetSend0(NET_TO_ALL, 4, s_bundle, s_bundleSize, NETSEND_GUARANTEED | NETSEND_NOLOOPBACK);
        s_bundleG = 0;
        s_bundleSize = 0;
    }
    for (i = 0; i < s_nSrv; i++)
        s_srv[i].timer = dt + s_srv[i].timer;
}

/* @ 0x4a67b0 (GSRV 0x3f8)  a client: every part to its object as gmp 0x25b */
static void gsrvReceive(const GMNETMSG *m)
{
    const unsigned char *p = (const unsigned char *)m->data;
    int size = (int)m->size, at = 0;
    if (gsGetMode() != 8 || !p)
        return;
    while (at + 2 <= size) {
        GSRVOBJ *o = byId(p[at]);
        GSRVPART part;
        if (!o) {
            logLevel(5, "received packet is corrupted: unknown object %d\n", p[at]);
            return;
        }
        if (at + 2 + p[at + 1] > size)
            return;
        memset(&part, 0, sizeof(part));
        part.len = p[at + 1];
        part.data = p + at + 2;
        at += 2 + p[at + 1];
        if (o->addr == s_gnet)                      /* (the clock: the sender's latency goes with it) */
            netClockPart(&part, m->latency);
        else
            gmpSendMsg(o->addr, 0x25b, &part, NULL);
    }
}

/* @ 0x4a6500  'GSRV' */
static int gsrvProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
    case GMP_DESTROY:
        return 1;
    case GMP_INIT:                      /* 0x6d (before 'RACE' registers: GSRV's priority 1 is sent first) */
        if (gsGetMode() == 7 || gsGetMode() == 8)
            gsrvBegin();
        return 1;
    case GMP_TERM:
        if (gsGetMode() == 7 || gsGetMode() == 8)
            gsrvEnd();
        return 1;
    case 0x80:                          /* (the frame's flush; the rebuild calls gsrvFrame from RACE's frame) */
        return 1;
    case 0x3f7:                         /* the race's sync done (GLEX's broadcast) */
        if (gsGetMode() == 7 || gsGetMode() == 8)
            gsrvStarted();
        return 1;
    case 0x3f8:
        if (param)
            gsrvReceive((const GMNETMSG *)param);
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

int gsrvCreateAddress(void)
{
    s_srvAddr = gmpCreateAddress(GMP_FOURCC('G', 'S', 'R', 'V'), 0, 0, gsrvProc, NULL, 1);
    return s_srvAddr != NULL;
}

/* ---- the network clock (GSYS 0x4a0d90 / 0x4a0ec0 / 0x4a0e90; 0x4ec5b0 interim) ---- */

static const int s_clockRate[5] = {1, 2, 4, 10, 10};    /* 0x56b82c by bpsLevel */
static float s_netClock;            /* 0x1499a5c */
static float s_sample;              /* the newest host clock */
static DWORD s_sampleAt;            /* when it came */
static unsigned s_sampleLat;
static int s_haveSample;

/* @ 0x4a0d90 (GSYS 0x6d)  the clock's GSRV object (interim: the 'GNET' address, see the top) */
void netClockBegin(void)
{
    int bps = gmRaceNetGetBps();
    gsrvRegister(s_gnet, s_clockRate[bps >= 0 && bps < 5 ? bps : 4]);
    s_haveSample = 0;
}

float netClockGet(void)
{
    return s_netClock;
}

void netClockReset(void)
{
    s_netClock = 0.0f;
}

static void netClockPart(const GSRVPART *p, unsigned latency)
{
    if (p->len < 4 || !p->data)
        return;
    memcpy(&s_sample, p->data, 4);
    s_sampleAt = platTicksMs();
    s_sampleLat = latency;
    s_haveSample = 1;
}

/* @ 0x4a0ec0 (network parts): the host's clock into the bundle; a client's clock follows the newest sample (its
 * age and the sender's latency added) by at most 10 % of dt, jumping when it is more than 60 s off (0x4ec5b0's
 * limit); the client waits while it is ahead by more */
void netClockFrame(float dt, float hostClock)
{
    int mode = gsGetMode();
    if (mode == 7) {
        gsrvQueue(s_gnet, 4, &hostClock, 0);
        return;
    }
    if (mode != 8)
        return;
    if (s_haveSample) {
        float target = s_sample + (float)(platTicksMs() - s_sampleAt) * 0.001f + (float)s_sampleLat * 0.001f;
        float err = target - (dt + s_netClock), a = err < 0.0f ? -err : err, step;
        if (a > 60.0f) {
            if (err < 0.0f)
                dt = 0.0f;
            else
                s_netClock = target - dt;
        } else {
            step = dt * 0.1f;
            if (a < step)
                step = a;
            dt = (err < 0.0f ? -step : step) + dt;
        }
    }
    s_netClock = dt + s_netClock;
}
