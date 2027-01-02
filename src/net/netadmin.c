/* Modern (server features), not in the original (the user's request, 2026-11-15): the host's admin commands, the
 * votes, the bans, and the in-race chat input of the network game.
 *
 * Messages (free net ids of the GM_NET table; the original never registers or sends 0xa .. 0xc):
 *   0xa  modern (server features): a client's request to the host {char text[0x80]} (a "/command" line), guaranteed;
 *   0xb  modern (server features): the host's notice {u8 kind, u8 pad[3], char text[0x7c]}, guaranteed:
 *        1 a server line (chat, "[SERVER] " prefix, gold), 2 a line for this player only, 3 a vote started (F1 / F2
 *        answer it), 4 the vote ended, 5 the reason of a coming kick / ban (shown in the session-lost box).
 * Only the host decides: every request is checked (the player exists, a slot / name exists, nobody kicks the host,
 * one vote at a time, a cooldown per player, a line at most every 0.25 s per player).
 *
 * Commands (typed into the chat with "/"; the host's own lines are run at once, a client's go to the host):
 *   host only: /kick <name|#n> [reason], /ban <name|#n> [reason], /unban <name|id>, /bans, /say <text>,
 *              /map <track>, /laps <n>, /cancelvote;
 *   everybody: /players, /help, /votekick <name|#n>, /votemap <track>, /voterestart, /yes, /no.
 * #n is the player's number in /players (the session's record index, the host 0). A track is its level name
 * (beach_1 ..), its menu name or its number 1 .. 10.
 * Votes: more than half of the connected players (the starter counts as yes) pass it; NetVoteTime (30 s) ends it;
 * NetVoteCooldown (60 s) between the votes a player starts; NetVotes / NetVoteKick / NetVoteMap switch them. A passed
 * votemap sets the next race's track at once in the lobby, else when the lobby comes back; voterestart runs the
 * original's "Race again" (the timed net id 0xf) in a race.
 * Bans: <exe>\bans.txt (bans_inst<N>.txt), one per line, tab separated: time, name, client id, hwid, macid,
 * address, reason. The HELLO always carries the random per-install client id (NetClientId.txt) and
 * two SHA-256 hardware fingerprints (hwid: the physical adapters' MACs + the system volume's serial + the machine GUID;
 * macid: the MACs alone; netinst.c) - never the raw values. A join is refused when any of them or the address
 * matches a ban (REFUSE with the reason, shown on the Join screen); a HELLO without valid ids is refused.
 * The in-race chat input (the original has none: its race chat only shows lines): ChatKey (Z) opens a line under the
 * race chat, Enter sends it, Esc cancels; while it is open the keyboard does not drive (the race goes on); Y shows the
 * last lines again; F1 / F2 answer a running vote. Test aid RCCARSRE_NETCMD="<s>:<line>;<s>:<line>.." types lines by
 * itself, <s> seconds after the network game began. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "gmp.h"
#include "net.h"
#include "netlist.h"
#include "gmnet.h"
#include "modtracks.h"
#include "players.h"
#include "chat.h"
#include "gameinfo.h"
#include "gminput.h"
#include "font.h"
#include "gamefont.h"
#include "rhw.h"
#include "netwire.h"
#include "luamode.h"

#define SERVER_COLOUR 0xffd23c

typedef struct NOTICE {
    unsigned char kind, pad[3];
    char text[0x7c];
} NOTICE;

static struct {
    int on, type;                   /* 1 kick, 2 map, 3 restart */
    int target;
    NETPLAYER *starter;
    unsigned yes, no;               /* by wire player id */
    float left;
    char what[0x40];
} s_vote;
static float s_cooldown[NET_MAX_PLAYERS + 1];
static float s_rate[NET_MAX_PLAYERS + 1];
static int s_pendingMap = -1;
static char s_voteReason[0x48];
static int s_voteSeen;              /* a client: a vote's notice came (F1 / F2) */
static char s_kickReason[0x60];
static char s_lostText[0x100];

/* ---- the host's chat log (modern: [Network] NetChatLog=1, <exe>\Logs\chat_<date>[_inst<N>].log) ---- */

/* a line "[YYYY-MM-DD hh:mm:ss] text" appended (UTF-8, the game's texts are ASCII), flushed at once; the host only.
 * It holds player names and client ids, never addresses (those are only in the bans file). */
void netChatLog(const char *fmt, ...)
{
    char path[MAX_PATH], *slash, line[0x200];
    SYSTEMTIME t;
    va_list ap;
    FILE *f;
    int n;
    if (!g_netCfg.chatLog || !netSessionIsHost())
        return;
    platLocalTime((PLATTIME *)&t);
    platExePath(path, MAX_PATH - 64);
    slash = strrchr(path, '\\');
    if (slash)
        slash[1] = 0;
    lstrcatA(path, "Logs");
    platMkdir(path);
    n = (int)strlen(path);
    if (g_netCfg.instance)
        _snprintf(path + n, MAX_PATH - n - 1, "\\chat_%04d-%02d-%02d_inst%d.log", t.wYear, t.wMonth, t.wDay,
                  g_netCfg.instance);
    else
        _snprintf(path + n, MAX_PATH - n - 1, "\\chat_%04d-%02d-%02d.log", t.wYear, t.wMonth, t.wDay);
    n = _snprintf(line, sizeof(line) - 2, "[%04d-%02d-%02d %02d:%02d:%02d] ", t.wYear, t.wMonth, t.wDay, t.wHour,
                  t.wMinute, t.wSecond);
    va_start(ap, fmt);
    _vsnprintf(line + n, sizeof(line) - 2 - (size_t)n, fmt, ap);
    va_end(ap);
    line[sizeof(line) - 2] = 0;
    strcat(line, "\n");
    if ((f = fopen(path, "ab")) != NULL) {
        fputs(line, f);
        fflush(f);
        fclose(f);
    }
}

/* a received chat line (G_IF 0x3ef) on the host: "<name> (#n, id): text" [lobby] / [race] */
void netChatLogLine(NETPLAYER *from, const char *text)
{
    int i = gmRaceNetIndexOf(from);
    netChatLog("%s %s%s (#%d, %08x): %s", (g_gameFlags & 0x20) ? "[race]" : "[lobby]",
               i >= 0 ? gmRaceNetName(i) : "?", netPlayerId(from) == 1 ? " (host)" : "", i, netPlayerClientId(from), text);
}

/* ---- small helpers ---- */

static void localLine(const char *text, unsigned colour)
{
    chatLocal(text, colour);
}

static void notice(NETPLAYER *to, int kind, const char *text)
{
    NOTICE n;
    memset(&n, 0, sizeof(n));
    n.kind = (unsigned char)kind;
    lstrcpynA(n.text, text, sizeof(n.text));
    if (to == NET_TO_ALL && (kind == 1 || kind == 3 || kind == 4))     /* (the chat log: "[SERVER]" as the sender) */
        netChatLog("%s [SERVER]: %s", (g_gameFlags & 0x20) ? "[race]" : "[lobby]",
                   !strncmp(text, "[SERVER] ", 9) ? text + 9 : text);
    gmNetSend0(to, 0xb, &n, sizeof(n), NETSEND_GUARANTEED);
}

/* a line to one player (NULL: the host itself) */
static void reply(NETPLAYER *to, const char *fmt, ...)
{
    char text[0x100];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(text, sizeof(text) - 1, fmt, ap);
    va_end(ap);
    text[sizeof(text) - 1] = 0;
    netChatLog("  -> %s", text);
    if (!to || to == netSessionGetPlayerLocal(netSessionGetActive()))
        localLine(text, SERVER_COLOUR);
    else
        notice(to, 2, text);
}

void netAdminSay(const char *text)
{
    char line[0x100];
    if (!netSessionGetActive() || !netSessionIsHost())
        return;
    _snprintf(line, sizeof(line) - 1, "[SERVER] %s", text);
    line[sizeof(line) - 1] = 0;
    notice(NET_TO_ALL, 1, line);
}

int netAdminModeTrackCheck(void)
{
    char name[64], line[0x100];
    int i = modeFindId(gmRaceNetGetMode());
    if (!gmRaceNetGetMode()[0] || i < 0 || modeOnTrack(modeDef(i), gmRaceNetGetTrack()))
        return 0;
    modeNameForGame(modeDef(i), name, sizeof(name));
    gmRaceNetSetMode("");
    _snprintf(line, sizeof(line) - 1, "game mode: race (%s is not offered on this track)", name);
    line[sizeof(line) - 1] = 0;
    netAdminSay(line);
    logMsg("Network: the game mode %s is not offered on the track %i: the race", modeDef(i)->id, gmRaceNetGetTrack());
    return 1;
}

void netAdminLocal(const char *text)
{
    localLine(text, SERVER_COLOUR);
}

static int connected(void)
{
    return gmRaceNetCount();
}

/* a player by "#n" or by name (case-insensitive); -1 */
static int findPlayer(const char *arg)
{
    int i, n = gmRaceNetCount();
    if (!arg || !*arg)
        return -1;
    if (!_strnicmp(arg, "[HOST] ", 7))  /* (the shown prefix is not part of the name) */
        arg += 7;
    if (arg[0] == '#') {
        i = atoi(arg + 1);
        return i >= 0 && i < n ? i : -1;
    }
    for (i = 0; i < n; i++)
        if (!_stricmp(gmRaceNetName(i), arg))
            return i;
    return -1;
}

/* a track by level name, menu name or 1 .. 10; -1 */
static int findTrack(const char *arg)
{
    char name[0x100], level[0x40];
    int i;
    if (!arg || !*arg)
        return -1;
    if (atoi(arg) >= 1 && atoi(arg) <= 10 && strlen(arg) <= 2)
        return atoi(arg) - 1;
    if ((i = modTrackFind(arg)) >= 0)   /* (modern, 2026-12-04: an added track by its id, its name or its level) */
        return i;
    for (i = 0; i < 10 + modTrackCount(); i++) {
        name[0] = level[0] = 0;
        trackInfo(i, name, level, NULL, NULL, NULL);
        if (!_stricmp(arg, name) || !_stricmp(arg, level))
            return i;
    }
    return -1;
}

static void trackName(int t, char *out)
{
    out[0] = 0;
    trackInfo(t, out, NULL, NULL, NULL, NULL);
}

/* "<word> <rest>": the first word (a name may be quoted) and the rest */
static const char *word(const char *s, char *out, int size)
{
    int n = 0;
    while (*s == ' ')
        s++;
    if (*s == '"') {
        s++;
        while (*s && *s != '"' && n < size - 1)
            out[n++] = *s++;
        if (*s == '"')
            s++;
    } else
        while (*s && *s != ' ' && n < size - 1)
            out[n++] = *s++;
    out[n] = 0;
    while (*s == ' ')
        s++;
    return s;
}

/* ---- bans (<exe>\bans.txt, -instance N: bans_inst<N>.txt; tab separated, '#' comments, editable by hand) ---- */

typedef struct BAN {
    char time[24], name[0x20], cid[12], hwid[68], macid[68], addr[0x40], reason[0x60];
} BAN;
static BAN s_bans[256];
static int s_nBans, s_bansLoaded;

static void bansPath(char *path)
{
    char *slash;
    platExePath(path, MAX_PATH - 32);
    slash = strrchr(path, '\\');
    if (slash)
        slash[1] = 0;
    if (g_netCfg.instance)
        _snprintf(path + strlen(path), 32, "bans_inst%d.txt", g_netCfg.instance);
    else
        lstrcatA(path, "bans.txt");
}

static void field(char **p, char *out, int size)
{
    char *t = strchr(*p, '\t');
    int n = t ? (int)(t - *p) : (int)strlen(*p);
    while (n > 0 && ((*p)[n - 1] == '\r' || (*p)[n - 1] == '\n'))
        n--;
    if (n >= size)
        n = size - 1;
    memcpy(out, *p, (size_t)n);
    out[n] = 0;
    if (!strcmp(out, "-"))
        out[0] = 0;
    *p = t ? t + 1 : *p + strlen(*p);
}

/* read at the session's start (and before every test) */
static void bansLoad(void)
{
    char path[MAX_PATH], line[0x300];
    FILE *f;
    bansPath(path);
    s_nBans = 0;
    s_bansLoaded = 1;
    if (!(f = fopen(path, "rb")))
        return;
    while (fgets(line, sizeof(line), f) && s_nBans < 256) {
        char *p = line;
        BAN *b = &s_bans[s_nBans];
        if (line[0] == '#' || line[0] == '\r' || line[0] == '\n' || !line[0])
            continue;
        memset(b, 0, sizeof(*b));
        field(&p, b->time, sizeof(b->time));
        field(&p, b->name, sizeof(b->name));
        field(&p, b->cid, sizeof(b->cid));
        field(&p, b->hwid, sizeof(b->hwid));
        field(&p, b->macid, sizeof(b->macid));
        field(&p, b->addr, sizeof(b->addr));
        field(&p, b->reason, sizeof(b->reason));
        s_nBans++;
    }
    fclose(f);
}

static void bansSave(void)
{
    char path[MAX_PATH];
    FILE *f;
    int i;
    bansPath(path);
    if (!(f = fopen(path, "wb")))
        return;
    fputs("# RcCarsRe network bans (modern server features). One ban per line, the columns separated by a TAB:\r\n"
          "# time  name  client id  hwid  macid  address  reason\r\n"
          "# hwid / macid are SHA-256 hashes of the player's hardware (never raw MAC addresses or serials); '-' = none.\r\n"
          "# A join is refused when its client id, hwid, macid or address matches a line. Edit by hand while no game\r\n"
          "# is hosted (the file is read when a session starts).\r\n", f);
    for (i = 0; i < s_nBans; i++) {
        const BAN *b = &s_bans[i];
        fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\t%s\r\n", b->time, b->name[0] ? b->name : "-", b->cid[0] ? b->cid : "-",
                b->hwid[0] ? b->hwid : "-", b->macid[0] ? b->macid : "-", b->addr[0] ? b->addr : "-",
                b->reason[0] ? b->reason : "-");
    }
    fclose(f);
}

/* the transport's admission test: 0 = refused (why: the reason) */
static int admit(const char *address, unsigned clientId, const char *hwid, const char *macid, const char *name,
                 char *why, int size)
{
    char id[12];
    int i;
    if (!s_bansLoaded)
        bansLoad();
    _snprintf(id, sizeof(id), "%08x", clientId);
    if (!clientId || !hwid || strlen(hwid) != 64 || !macid || strlen(macid) != 64) {
        lstrcpynA(why, "Refused: the join had no valid player ids (an older or modified game)", size);
        logMsg("NET (server): %s refused: no valid ids in the HELLO", name);
        return 0;
    }
    for (i = 0; i < s_nBans; i++) {
        const BAN *b = &s_bans[i];
        const char *what = (clientId && b->cid[0] && !_stricmp(b->cid, id)) ? "client id" :
                           (hwid && hwid[0] && b->hwid[0] && !_stricmp(b->hwid, hwid)) ? "hwid" :
                           (macid && macid[0] && b->macid[0] && !_stricmp(b->macid, macid)) ? "macid" :
                           (b->addr[0] && !_stricmp(b->addr, address)) ? "address" : NULL;
        if (what) {
            _snprintf(why, (size_t)size, "Banned: %s", b->reason[0] ? b->reason : "no reason given");
            why[size - 1] = 0;
            logMsg("NET (server): %s (id %08x) refused: banned (%s matches ban %d)", name, clientId, what, i + 1);
            netChatLog("%s (%08x) refused: banned (%s matches ban %d)", name, clientId, what, i + 1);
            return 0;
        }
    }
    return 1;
}

/* ---- the host's actions ---- */

/* a kick's / ban's reason: the rest of the line, trimmed, at most 64 printable characters (else '?'); empty:
 * "no reason given" */
static void cleanReason(const char *in, char *out)
{
    int n = 0;
    while (in && (*in == ' ' || *in == '	'))
        in++;
    for (; in && *in && n < 64; in++)
        out[n++] = (unsigned char)*in >= 0x20 && (unsigned char)*in < 0x7f ? *in : '?';
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = 0;
    if (!n)
        lstrcpyA(out, "no reason given");
}

static void kickPlayer(int i, const char *reasonIn, int ban)
{
    NETPLAYER *p = gmRaceNetPlayer(i);
    NETREC *r = gmRaceNetRec(i);
    char text[0x100], reason[0x48];
    if (!p || !r)
        return;
    cleanReason(reasonIn, reason);
    if (ban && s_nBans < 256) {
        BAN *b = &s_bans[s_nBans++];
        SYSTEMTIME t;
        platLocalTime((PLATTIME *)&t);
        memset(b, 0, sizeof(*b));
        _snprintf(b->time, sizeof(b->time) - 1, "%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour,
                  t.wMinute, t.wSecond);
        lstrcpynA(b->name, r->name, sizeof(b->name));
        _snprintf(b->cid, sizeof(b->cid) - 1, "%08x", netPlayerClientId(p));
        netPlayerHwid(p, b->hwid, b->macid);
        netPlayerAddress(p, b->addr, sizeof(b->addr));
        lstrcpynA(b->reason, reason, sizeof(b->reason));
        for (; strchr(b->reason, '\t'); *strchr(b->reason, '\t') = ' ')
            ;
        bansSave();
    }
    _snprintf(text, sizeof(text), "[SERVER] %s was %s (%s)", r->name, ban ? "banned" : "kicked", reason);
    text[sizeof(text) - 1] = 0;
    {
        char hw[68] = "", mac[68] = "";
        netPlayerHwid(p, hw, mac);
        netChatLog("%s (#%d, %08x, hw %.8s, mac %.8s) %s, reason: %s", r->name, i, netPlayerClientId(p), hw, mac,
                   ban ? "banned" : "kicked", reason);
    }
    notice(NET_TO_ALL, 1, text);
    notice(p, 5, reason);
    logMsg("NET (server): %s", text);
    netPlayerKill(p);                   /* the original's kick path (0x4982b0, "KILL") */
    r->flags |= 0x10000;
}

static void voteEnd(int passed, const char *why)
{
    char text[0x100];
    _snprintf(text, sizeof(text), "[SERVER] the vote \"%s\" %s%s", s_vote.what, passed ? "passed" : "failed",
              why ? why : "");
    text[sizeof(text) - 1] = 0;
    notice(NET_TO_ALL, 4, text);
    logMsg("NET (server): %s", text);
    netChatLog("vote \"%s\" %s%s", s_vote.what, passed ? "passed" : "failed", why ? why : "");
    s_vote.on = 0;
    if (!passed)
        return;
    switch (s_vote.type) {
    case 1:
        if (s_vote.target > 0 && s_vote.target < gmRaceNetCount())
            kickPlayer(s_vote.target, s_voteReason[0] ? s_voteReason : "vote", 0);
        break;
    case 2:
        if (g_netSet.wait)
            s_pendingMap = s_vote.target;
        else {
            gmRaceNetSetTrack(s_vote.target);
            netAdminModeTrackCheck();   /* (API 1.24) */
        }
        break;
    case 3:
        if (g_netSet.wait && (g_gameFlags & 0x20))
            gmRaceNetTimed0(0xf, 2000);     /* the original's "Race again" */
        break;
    }
}

/* the eligible voters: every connected player, a votekick's target not (it cannot vote) */
static void voteCount(void)
{
    int n = connected(), y = 0, no = 0, i, r;
    int tid = s_vote.type == 1 ? netPlayerId(gmRaceNetPlayer(s_vote.target)) : 0;
    for (i = 1; i <= NET_MAX_PLAYERS; i++) {
        if (i == tid)
            continue;
        y += (s_vote.yes >> i) & 1;
        no += (s_vote.no >> i) & 1;
    }
    r = netVoteResult(s_vote.type == 1 ? n - 1 : n, y, no);
    if (r > 0)
        voteEnd(1, NULL);
    else if (r < 0)
        voteEnd(0, NULL);
}

static void voteStart(NETPLAYER *from, int type, int target, const char *what)
{
    int id = netPlayerId(from);
    char text[0x100];
    if (!g_netCfg.votes || (type == 1 && !g_netCfg.voteKick) || (type == 2 && !g_netCfg.voteMap)) {
        reply(from, "[SERVER] this vote is switched off");
        return;
    }
    if (s_vote.on) {
        reply(from, "[SERVER] a vote is already running");
        return;
    }
    if (id > 0 && id <= NET_MAX_PLAYERS && s_cooldown[id] > 0.0f) {
        reply(from, "[SERVER] wait %.0f s before your next vote", (double)s_cooldown[id]);
        return;
    }
    memset(&s_vote, 0, sizeof(s_vote));
    s_vote.on = 1;
    s_vote.type = type;
    s_vote.target = target;
    s_vote.starter = from;
    s_vote.left = (float)g_netCfg.voteTime;
    s_vote.yes = 1u << id;
    lstrcpynA(s_vote.what, what, sizeof(s_vote.what));
    if (id > 0 && id <= NET_MAX_PLAYERS)
        s_cooldown[id] = (float)g_netCfg.voteCooldown;
    _snprintf(text, sizeof(text), "Vote: %s - /yes or /no (F1 / F2), %i s", what, g_netCfg.voteTime);
    text[sizeof(text) - 1] = 0;
    notice(NET_TO_ALL, 3, text);
    logMsg("NET (server): vote started by player %i: %s", id, what);
    netChatLog("vote started by %s (#%d): %s", gmRaceNetName(gmRaceNetIndexOf(from) < 0 ? 0 : gmRaceNetIndexOf(from)),
               gmRaceNetIndexOf(from), what);
    voteCount();
}

static void cmdPlayers(NETPLAYER *to)
{
    int i, n = gmRaceNetCount();
    for (i = 0; i < n; i++) {
        NETPLAYER *p = gmRaceNetPlayer(i);
        char hw[68] = "", mac[68] = "";
        netPlayerHwid(p, hw, mac);
        reply(to, "#%i %s  ping %u ms  id %08x  hw %.8s  mac %.8s", i, gmRaceNetShownName(i), netPlayerGetLatency(p),
              netPlayerClientId(p), hw[0] ? hw : "-", mac[0] ? mac : "-");
    }
}

/* the host runs a command line (from: the player who typed it; the host's own: its local player) */
static void hostCommand(NETPLAYER *from, const char *line)
{
    char cmd[0x20], arg[0x40], tn[0x100];
    const char *rest = word(line + 1, cmd, sizeof(cmd));
    int host = from == netSessionGetPlayerLocal(netSessionGetActive()), i;
    logMsg("NET (server): player %i: %s", netPlayerId(from), line);
    {
        int k = gmRaceNetIndexOf(from);
        netChatLog("%s %s (#%d, %08x) command: %s", (g_gameFlags & 0x20) ? "[race]" : "[lobby]",
                   k >= 0 ? gmRaceNetName(k) : "?", k, netPlayerClientId(from), line);
    }
    if (!_stricmp(cmd, "help")) {
        reply(from, "Commands: /players /votekick <name|#n> /votemap <track> /voterestart /yes /no");
        if (host)
            reply(from, "Host: /kick /ban <name|#n> [reason] /unban <name|id> /bans /say <text> /map <track> /laps <n> "
                        "/mode [id|race] /list /cancelvote");
        return;
    }
    if (!_stricmp(cmd, "players")) {
        cmdPlayers(from);
        return;
    }
    if (!_stricmp(cmd, "yes") || !_stricmp(cmd, "no")) {
        int id = netPlayerId(from);
        if (!s_vote.on || id < 1 || id > NET_MAX_PLAYERS)
            return;
        if (s_vote.type == 1 && gmRaceNetIndexOf(from) == s_vote.target) {
            reply(from, "[SERVER] you cannot vote on your own kick");
            return;
        }
        s_vote.yes &= ~(1u << id);
        s_vote.no &= ~(1u << id);
        if (!_stricmp(cmd, "yes"))
            s_vote.yes |= 1u << id;
        else
            s_vote.no |= 1u << id;
        voteCount();
        return;
    }
    if (!_stricmp(cmd, "votekick")) {
        char why[0x48];
        rest = word(rest, arg, sizeof(arg));
        if (connected() < g_netCfg.voteKickMin) {      /* (NetVoteKickMin, the host included) */
            reply(from, "Votekick needs at least %d players", g_netCfg.voteKickMin);
            return;
        }
        i = findPlayer(arg);
        if (i <= 0) {
            reply(from, i == 0 ? "[SERVER] the host cannot be voted out" : "[SERVER] no such player: %s", arg);
            return;
        }
        cleanReason(rest, why);
        lstrcpynA(s_voteReason, why, sizeof(s_voteReason));
        _snprintf(tn, sizeof(tn), "kick %s (%.24s)", gmRaceNetName(i), why);
        voteStart(from, 1, i, tn);
        return;
    }
    if (!_stricmp(cmd, "votemap")) {
        char name[0x100];
        i = findTrack(rest);
        if (i < 0) {
            reply(from, "[SERVER] no such track: %s", rest);
            return;
        }
        trackName(i, name);
        _snprintf(tn, sizeof(tn), "map %s", name);
        voteStart(from, 2, i, tn);
        return;
    }
    if (!_stricmp(cmd, "voterestart")) {
        voteStart(from, 3, 0, "restart the race");
        return;
    }
    if (!host) {
        reply(from, "[SERVER] unknown or host-only command: /%s", cmd);
        return;
    }
    if (!_stricmp(cmd, "kick") || !_stricmp(cmd, "ban")) {
        rest = word(rest, arg, sizeof(arg));
        i = findPlayer(arg);
        if (i <= 0) {
            reply(from, i == 0 ? "[SERVER] the host cannot be kicked" : "[SERVER] no such player: %s", arg);
            return;
        }
        kickPlayer(i, rest, !_stricmp(cmd, "ban"));
    } else if (!_stricmp(cmd, "bans")) {
        if (!s_bansLoaded)
            bansLoad();
        for (i = 0; i < s_nBans; i++)
            reply(from, "%d: %s %s id %s hw %.8s mac %.8s - %s", i + 1, s_bans[i].time, s_bans[i].name, s_bans[i].cid,
                  s_bans[i].hwid, s_bans[i].macid, s_bans[i].reason);
        if (!s_nBans)
            reply(from, "[SERVER] no bans");
    } else if (!_stricmp(cmd, "unban")) {      /* a name, a line of /bans, or an id prefix (8+ hex digits) */
        int k, m = 0, all, hex;
        int hits[256];
        rest = word(rest, arg, sizeof(arg));
        all = !_stricmp(rest, "all");
        hex = (int)strlen(arg) >= 8 && strspn(arg, "0123456789abcdefABCDEF") == strlen(arg);
        if (!s_bansLoaded)
            bansLoad();
        for (k = 0; k < s_nBans; k++)
            if (!_stricmp(s_bans[k].name, arg) || (atoi(arg) == k + 1 && strspn(arg, "0123456789") == strlen(arg)) ||
                (hex && (!_strnicmp(s_bans[k].cid, arg, strlen(arg)) || !_strnicmp(s_bans[k].hwid, arg, strlen(arg)) ||
                         !_strnicmp(s_bans[k].macid, arg, strlen(arg)))))
                hits[m++] = k;
        if (!m)
            reply(from, "[SERVER] no ban matches %s", arg);
        else if (m > 1 && !all) {
            reply(from, "[SERVER] %d bans match %s (\"/unban %s all\" removes them all):", m, arg, arg);
            for (k = 0; k < m; k++)
                reply(from, "%d: %s id %s hw %.8s mac %.8s", hits[k] + 1, s_bans[hits[k]].name, s_bans[hits[k]].cid,
                      s_bans[hits[k]].hwid, s_bans[hits[k]].macid);
        } else {
            for (k = m - 1; k >= 0; k--) {
                int j = hits[k];
                reply(from, "[SERVER] unbanned %s (line %d)", s_bans[j].name, j + 1);
                netChatLog("ban %d (%s, id %s) removed", j + 1, s_bans[j].name, s_bans[j].cid);
                memmove(&s_bans[j], &s_bans[j + 1], (size_t)(s_nBans - j - 1) * sizeof(BAN));
                s_nBans--;
            }
            bansSave();
        }
    } else if (!_stricmp(cmd, "say")) {
        char text[0x100];
        _snprintf(text, sizeof(text), "[SERVER] %s", rest);
        text[sizeof(text) - 1] = 0;
        notice(NET_TO_ALL, 1, text);
    } else if (!_stricmp(cmd, "map")) {
        i = findTrack(rest);
        if (i < 0)
            reply(from, "[SERVER] no such track: %s", rest);
        else if (g_netSet.wait)
            s_pendingMap = i, reply(from, "[SERVER] the next race's track is set");
        else
            gmRaceNetSetTrack(i), trackName(i, tn), reply(from, "[SERVER] track %s", tn), netAdminModeTrackCheck();
    } else if (!_stricmp(cmd, "laps")) {
        i = atoi(rest);
        if (!gmRaceNetSetLaps(i))
            reply(from, "[SERVER] laps 1 .. 99");
        else
            reply(from, "[SERVER] %i laps", i);
    } else if (!_stricmp(cmd, "mode")) {        /* modern (game modes in the network): the mods' modes by their id */
        char name[64], list[0x100];
        word(rest, arg, sizeof(arg));
        if (!arg[0]) {
            list[0] = 0;
            for (i = 0; i < modeCount(); i++)
                if (!modeDef(i)->hidden)
                    _snprintf(list + strlen(list), sizeof(list) - strlen(list) - 1, " %s", modeDef(i)->id);
            list[sizeof(list) - 1] = 0;
            reply(from, "[SERVER] mode: %s. /mode race%s", gmRaceNetGetMode()[0] ? gmRaceNetGetMode() : "race", list);
        } else if (g_netSet.wait)
            reply(from, "[SERVER] the mode can be changed in the lobby only");
        else if (!_stricmp(arg, "race") || !_stricmp(arg, "none")) {
            gmRaceNetSetMode("");
            notice(NET_TO_ALL, 1, "[SERVER] game mode: race");
        } else if ((i = modeFindId(arg)) < 0)
            reply(from, "[SERVER] no such game mode: %s (a mod registers it; /mode lists them)", arg);
        else if (!modeOnTrack(modeDef(i), gmRaceNetGetTrack()))     /* (API 1.24) */
            reply(from, "[SERVER] the game mode %s is not offered on this track", arg);
        else {
            gmRaceNetSetMode(modeDef(i)->id);
            modeNameForGame(modeDef(i), name, sizeof(name));
            _snprintf(list, sizeof(list) - 1, "[SERVER] game mode: %s", name);
            list[sizeof(list) - 1] = 0;
            notice(NET_TO_ALL, 1, list);
        }
    } else if (!_stricmp(cmd, "list")) {        /* modern (2027-01-02): this game on the internet list (netlist.c) */
        char addr[64] = "", text[0x80];
        netUpnpAddress(addr, sizeof(addr));
        netListShare(addr, netGamePort(), text, sizeof(text));
        reply(from, "%s", text);
    } else if (!_stricmp(cmd, "cancelvote")) {
        if (s_vote.on)
            voteEnd(0, " (cancelled by the host)");
    } else
        reply(from, "[SERVER] unknown command: /%s (/help)", cmd);
}

/* ---- the entry points ---- */

/* a typed line (the lobby's chat lines, the race's input, the test aid): "/..." a command, else a chat line */
void netChatSubmit(const char *text)
{
    NETSESSION *s = netSessionGetActive();
    char buf[0x80];
    if (!text || !*text)
        return;
    if (text[0] != '/') {
        const char *name = gmRaceNetShownName(0);     /* (modern: "[HOST] " on the host's lines) */
        unsigned col = chatColourOf(gmRaceNetGetColour(0));    /* 0x4e8850 */
        if (name && *name)
            chatSend(0, (int)strlen(name) + 1, (int)col, "%s>%s", name, text);
        else
            chatSend(0, 0, -1, "%s", text);
        return;
    }
    if (!s)
        return;
    if (netSessionIsHost()) {
        hostCommand(netSessionGetPlayerLocal(s), text);
        return;
    }
    memset(buf, 0, sizeof(buf));
    lstrcpynA(buf, text, sizeof(buf));
    {
        int i, n = gmRaceNetCount();
        for (i = 0; i < n; i++)         /* to the host: the record whose player has the wire id 1 */
            if (netPlayerId(gmRaceNetPlayer(i)) == 1)
                gmNetSend0(gmRaceNetPlayer(i), 0xa, buf, sizeof(buf), NETSEND_GUARANTEED);
    }
}

/* the host's -dev console: a command without the "/" (e.g. "unban 3"); 0 when no network game is hosted */
int netAdminConsole(const char *line)
{
    char buf[0x80];
    NETSESSION *s = netSessionGetActive();
    static const char *const cmds[] = {"kick", "ban", "unban", "bans", "say", "map", "laps", "mode", "players", "cancelvote",
                                       "votekick", "votemap", "voterestart", NULL};
    char w[0x20];
    int i;
    if (!s || !netSessionIsHost() || !line || !*line)
        return 0;
    word(line[0] == '/' ? line + 1 : line, w, sizeof(w));
    for (i = 0; cmds[i] && _stricmp(cmds[i], w); i++)
        ;
    if (!cmds[i])
        return 0;
    _snprintf(buf, sizeof(buf) - 1, "/%s", line[0] == '/' ? line + 1 : line);
    buf[sizeof(buf) - 1] = 0;
    hostCommand(netSessionGetPlayerLocal(s), buf);
    return 1;
}

/* GNET 0x404 (net id 0xa): a client's request on the host */
void netAdminRequest(const GMNETMSG *m)
{
    char line[0x80];
    int id;
    if (!m || !m->data || m->size < 1 || !netSessionIsHost())
        return;
    id = netPlayerId(m->sender);
    if (id < 1 || id > NET_MAX_PLAYERS || gmRaceNetIndexOf(m->sender) < 0)
        return;
    if (s_rate[id] > 0.0f)              /* (one line every 0.25 s per player) */
        return;
    s_rate[id] = 0.25f;
    memset(line, 0, sizeof(line));
    memcpy(line, m->data, m->size < sizeof(line) - 1 ? m->size : sizeof(line) - 1);
    if (line[0] != '/')
        return;
    hostCommand(m->sender, line);
}

/* GNET 0x405 (net id 0xb): the host's notice */
void netAdminNotice(const GMNETMSG *m)
{
    NOTICE n;
    if (!m || !m->data || m->size < sizeof(n))
        return;
    memcpy(&n, m->data, sizeof(n));
    n.text[sizeof(n.text) - 1] = 0;
    switch (n.kind) {
    case 1:
    case 2:
    case 3:
    case 4:
        localLine(n.text, SERVER_COLOUR);
        logMsg("NET (notice %i): %s", n.kind, n.text);
        if (n.kind == 3)
            s_voteSeen = 1;
        if (n.kind == 4)
            s_voteSeen = 0;
        break;
    case 5:
        lstrcpynA(s_kickReason, n.text, sizeof(s_kickReason));
        logMsg("NET (notice): the host removes this player: %s", n.text);
        break;
    }
}

/* the session-lost box's text (0x4f09 .. 0x4f0c) with a kick's reason */
UINT_PTR netAdminLostText(unsigned id)
{
    if (!s_kickReason[0])
        return id;
    _snprintf(s_lostText, sizeof(s_lostText), "%s (%s)", (const char *)crsConvertPtr(id), s_kickReason);
    s_lostText[sizeof(s_lostText) - 1] = 0;
    s_kickReason[0] = 0;
    return (UINT_PTR)s_lostText;
}

/* the lobby is back: a passed votemap / a /map during the race takes effect */
void netAdminLobby(void)
{
    if (s_pendingMap >= 0 && netSessionIsHost()) {
        gmRaceNetSetTrack(s_pendingMap);
        logMsg("NET (server): the next race's track is %i", s_pendingMap);
        netAdminModeTrackCheck();       /* (API 1.24) */
    }
    s_pendingMap = -1;
}

/* ---- the in-race chat input ---- */

static int s_typing;
static char s_skipChar;
static char s_line[0x40];
static GMPADDR *s_inputAddr;
static int s_keys[8];

static int s_skipFrames;

/* a DIK code's key went down in this frame (rebuild: the keys are DIK codes; inpKeyHeld takes the engine's key
 * codes - reading the DIK code 0x2c there was the engine key 0x2c, the backslash, so Z never opened the line) */
static int edge(int k, int dik)
{
    int held = inpKeyHeldDik((unsigned)dik), was = s_keys[k];
    s_keys[k] = held;
    return held && !was;
}

int netChatTyping(void)
{
    return s_typing;
}

static void stopTyping(void)
{
    s_typing = 0;
    s_line[0] = 0;
    /* (2026-12-07, players: "in-race chat (Z) is breaking Esc": the frame's keys, 0x6f, go to focus slot 0's owner
     * (gminput.c 0x491bf0), which was cleared here, so the race screen never saw Esc again: the top screen gets
     * the focus back, as gmpPopScreen gives it) */
    if (s_inputAddr && gmpGetFocus(0) == s_inputAddr) {
        GMPGROUP *top = gmpGetTopScreen();
        gmpSetFocus(top && top->addr != s_inputAddr ? top->addr : NULL, 0, NULL);
    }
}

static int inputProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0;
    (void)from, (void)user;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
    case GMP_DESTROY:
    case GMP_SET_FOCUS:             /* (taking the focus: refusing it - the 0 below - kept the typed letters away) */
    case GMP_KILL_FOCUS:
        return 1;
    case GMP_KEY_PRESSED:           /* the window's WM_CHAR to the focus owner */
        if (s_typing && param) {
            int c = *(const int *)param, n = (int)strlen(s_line);
            if (s_skipChar && n == 0 && (c == s_skipChar || c == toupper(s_skipChar))) {
                s_skipChar = 0;
                return 1;
            }
            s_skipChar = 0;
            if (c == '\r') {
                char text[0x40];
                lstrcpynA(text, s_line, sizeof(text));
                stopTyping();
                netChatSubmit(text);
            } else if (c == 27)
                stopTyping();
            else if (c == 8) {
                if (n)
                    s_line[n - 1] = 0;
            } else if (((c >= 0x20 && c < 0x7f) || (c >= 0x80 && c < 0x100)) && n < 0x3c)
                s_line[n] = (char)c, s_line[n + 1] = 0;     /* (also the code page's letters above 0x7f: before
                                                             * 2026-11-21 only ASCII, so Cyrillic / accented letters
                                                             * could not be typed in the race; the lobby's edit field
                                                             * 0x4b3650 always took them) */
        }
        return 1;
    case GMP_RENDER_ITEM:
        if (gmpGetGroup(self) != gmpGetTopScreen())
            return 1;                       /* (as the race's chat lines: not under the pause menu / results page,
                                             * which has its own chat line in the network) */
        if (!s_typing && g_chatRace) {     /* the hint where the chat lines appear: "Press Z to chat..." in the
                                             * game's language (its table's code page: the game font's letters) */
            static const struct {
                const char *lang;
                UINT cp;
                const wchar_t *fmt;
            } hints[] = {{"Hungarian", 1250, L"Nyomd meg a %S-t a cseveg\u00e9shez..."},
                         {"Russian", 1251, L"\u041d\u0430\u0436\u043c\u0438\u0442\u0435 %S, \u0447\u0442\u043e\u0431\u044b "
                                           L"\u043d\u0430\u043f\u0438\u0441\u0430\u0442\u044c \u0432 \u0447\u0430\u0442..."},
                         {"Polish", 1250, L"Naci\u015bnij %S, aby czatowa\u0107..."},
                         {NULL, 1252, L"Press %S to chat..."}};
            wchar_t w[0x80];
            char text[0x100];
            float r[4], px[4];
            int k = 0;
            while (hints[k].lang && _strnicmp(g_langName, hints[k].lang, 3))
                k++;
#ifdef _WIN32
            _snwprintf(w, 0x7f, hints[k].fmt, g_netCfg.chatKeyName[0] ? g_netCfg.chatKeyName : "Z");
            w[0x7f] = 0;
            if (!WideCharToMultiByte(hints[k].cp, 0, w, -1, text, sizeof(text), NULL, NULL))
                lstrcpyA(text, "Press Z to chat...");
#else
            /* (interim on Linux: MSVC's %S and the wide conversion; the English hint) */
            (void)w;
            snprintf(text, sizeof(text), "Press %s to chat...", g_netCfg.chatKeyName[0] ? g_netCfg.chatKeyName : "Z");
#endif
            gmpGetRect(g_chatRace, r);     /* (the chat area's last line: above the gauges, below the newest lines) */
            r[1] = r[3] - 0.04f;
            r2dToScreen(r, px);
            fontDrawTextF(g_fontSmash20, text, px, 0x200001, 0xa0ffffffu);
        }
        if (s_typing && g_chatRace) {
            float r[4], px[4];
            char text[0x50];
            gmpGetRect(g_chatRace, r);
            r[1] = r[3];
            r[3] = r[1] + 0.04f;
            r2dToScreen(r, px);
            r2dRect(px, 0x7f000020u, 4);
            _snprintf(text, sizeof(text), "Say: %s_", s_line);
            text[sizeof(text) - 1] = 0;
            fontDrawTextF(g_fontSmash20, text, px, 0x200001, 0xffffffffu);
        }
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* rebuild only, a test aid (default off): RCCARSRE_CHATKEYTEST=<frame>[:<text>] - in the race's frame <frame> the
 * chat key's window messages go through the window procedure (WM_KEYDOWN with its scan code, WM_CHAR, WM_KEYUP,
 * the same entry the real key takes; the keys then count while the window is not in front), from the next frames
 * on the text's characters one every 20 frames as typed characters (platPostCharToGame: WM_CHAR posted as Unicode
 * through the message loop, as TranslateMessage posts a key's; \uXXXX in the text is that code point, e.g. Cyrillic),
 * then Enter. Nothing reaches other windows or the system. */
static void chatKeyTest(int frame)
{
    static int at = -1, len, inited;
    static unsigned text[0x40];
    int dik = g_netCfg.chatKey ? g_netCfg.chatKey : 0x2c;
    UINT vk = platScanToVk((UINT)dik);     /* (MapVirtualKeyA VSC_TO_VK) */
    LPARAM lp = 1 | ((LPARAM)dik << 16);
    if (!inited) {
        const char *e = getenv("RCCARSRE_CHATKEYTEST"), *c;
        inited = 1;
        if (e && *e) {
            at = atoi(e);
            if ((c = strchr(e, ':')) != NULL)
                for (c++; *c && len < 0x3f; len++) {
                    if (c[0] == '\\' && c[1] == 'u' && isxdigit((unsigned char)c[2]) && isxdigit((unsigned char)c[3]) &&
                        isxdigit((unsigned char)c[4]) && isxdigit((unsigned char)c[5])) {
                        char hex[5] = {c[2], c[3], c[4], c[5], 0};
                        text[len] = (unsigned)strtoul(hex, NULL, 16);
                        c += 6;
                    } else
                        text[len] = (unsigned char)*c++;
                }
            inpKeyTestFocus(1);
            logMsg("RCCARSRE_CHATKEYTEST: the chat key (DIK 0x%02x) in race frame %i, then %i character(s) \"%s\"", dik,
                   at, len, c ? strchr(e, ':') + 1 : "");
        }
    }
    if (at < 0 || !g_hWnd)
        return;
    if (frame == at) {
        logMsg("RCCARSRE_CHATKEYTEST: WM_KEYDOWN / WM_CHAR of the chat key");
        platSendToGame(WM_KEYDOWN, vk, lp);
        if (g_netCfg.chatKeyChar)
            platSendToGame(WM_CHAR, (WPARAM)(unsigned char)g_netCfg.chatKeyChar, lp);
    } else if (frame == at + 2) {
        platSendToGame(WM_KEYUP, vk, lp | 0xc0000000);
    } else if (frame > at + 2 && (frame - at - 3) % 20 == 0 && (frame - at - 3) / 20 < len) {
        platPostCharToGame(text[(frame - at - 3) / 20]);    /* (a letter every 20 frames) */
    } else if (len && frame == at + 3 + len * 20) {
        int i;
        char hex[0x100];
        for (i = 0; s_line[i] && i < 0x40; i++)             /* (the line's bytes: the code page's letters) */
            _snprintf(hex + i * 3, 4, "%02x ", (unsigned char)s_line[i]);
        hex[i ? i * 3 - 1 : 0] = 0;
        logMsg("RCCARSRE_CHATKEYTEST: Enter (the line was \"%s\", bytes %s; code page %u)", s_line, hex,
               langCodePage());
        platSendToGame(WM_CHAR, '\r', 1);
    } else if (frame == at + 5 + len * 20)
        inpKeyTestFocus(0);
}

/* the race screen's frame (modes 7 / 8): the chat key (Z) opens the line, Y the history, F1 / F2 the vote */
void netChatFrame(GMPGROUP *raceScreen)
{
    static int frame;
    int t, y, f1, f2;
    chatKeyTest(frame++);
    t = edge(0, g_netCfg.chatKey ? g_netCfg.chatKey : 0x2c), y = edge(2, 0x15), f1 = edge(3, 0x3b), f2 = edge(4, 0x3c);
    if (t) {                            /* (every press of the chat key with the decision, the user's report) */
        GMPGROUP *top = gmpGetTopScreen();
        logMsg("NET chat: the chat key (%s) pressed: %s", g_netCfg.chatKeyName[0] ? g_netCfg.chatKeyName : "Z",
               !netSessionGetActive() ? "ignored (no session)" :
               top != raceScreen ? "ignored (another screen is on top: the pause menu or a box)" :
               s_typing ? "typed (the line is open)" : "the input line opens");
    }
    if (!netSessionGetActive() || gmpGetTopScreen() != raceScreen) {
        if (s_typing)                   /* (another screen came on top: the line closes, the keys are that screen's) */
            stopTyping();
        return;
    }
    if (!s_inputAddr) {
        s_inputAddr = gmpCreateAddress(GMP_FOURCC('&', 'N', 'C', 'I'), 0, GMPA_VISIBLE, inputProc, NULL, 0x60);
        if (s_inputAddr)
            gmpGroupAdd(raceScreen, s_inputAddr);
    }
    if (!s_typing && t) {
        s_typing = 1;
        s_line[0] = 0;
        /* (the opening key's own character is not typed: its WM_CHAR usually came before this frame and went to the
         * old focus; when it comes later it is dropped, for one frame only) */
        s_skipChar = g_netCfg.chatKeyChar;
        s_skipFrames = 2;
        gmpSetFocus(s_inputAddr, 0, NULL);
        return;
    }
    if (s_typing) {
        if (s_skipFrames && !--s_skipFrames)
            s_skipChar = 0;
        if (gmpGetFocus(0) != s_inputAddr)
            gmpSetFocus(s_inputAddr, 0, NULL);
        return;
    }
    if (y)
        chatShowHistory();
    if (s_voteSeen && (f1 || f2)) {
        netChatSubmit(f1 ? "/yes" : "/no");
        s_voteSeen = 0;
    }
}

/* the race screen goes */
void netChatEnd(void)
{
    stopTyping();
    if (s_inputAddr)
        gmpDestroyAddressPtr(s_inputAddr);
    s_inputAddr = NULL;
}

/* every frame (GNET's pump): the vote's time, the cooldowns, the test aid */
void netAdminFrame(float dt)
{
    static float since;
    static char script[0x400];
    static int pos, inited;
    int i;
    for (i = 0; i <= NET_MAX_PLAYERS; i++) {
        if (s_cooldown[i] > 0.0f)
            s_cooldown[i] -= dt;
        if (s_rate[i] > 0.0f)
            s_rate[i] -= dt;
    }
    if (s_vote.on && netSessionIsHost()) {
        s_vote.left -= dt;
        if (s_vote.left <= 0.0f)
            voteEnd(0, " (time)");
        else if (s_vote.type == 1 && (connected() < g_netCfg.voteKickMin || s_vote.target >= connected()))
            voteEnd(0, " (cancelled: fewer than the votekick's players)");
    }
    if (!netSessionGetActive()) {
        since = 0.0f;
        return;
    }
    if (!inited) {                      /* rebuild only, a test aid (default off): RCCARSRE_NETCMD */
        const char *e = getenv("RCCARSRE_NETCMD");
        inited = 1;
        if (e)
            lstrcpynA(script, e, sizeof(script));
    }
    since += dt;
    while (script[pos]) {
        char line[0x80];
        float at = (float)atof(script + pos);
        const char *colon = strchr(script + pos, ':'), *end;
        int n;
        if (!colon || since < at)
            break;
        end = strchr(colon + 1, ';');
        n = end ? (int)(end - colon - 1) : (int)strlen(colon + 1);
        if (n >= (int)sizeof(line))
            n = (int)sizeof(line) - 1;
        memcpy(line, colon + 1, (size_t)n);
        line[n] = 0;
        logMsg("RCCARSRE_NETCMD: %s", line);
        netChatSubmit(line);
        pos = end ? (int)(end - script) + 1 : (int)strlen(script);
    }
}

int netAdminAdmit(const char *address, unsigned clientId, const char *hwid, const char *macid, const char *name,
                  char *why, int size)
{
    return admit(address, clientId, hwid, macid, name, why, size);
}

/* a session starts: the bans file read again */
void netAdminSessionStart(void)
{
    bansLoad();
}
