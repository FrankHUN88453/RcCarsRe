/* Game mode and lap count (RACE / menu code around 0x4a4cd0). */
#include "rc_base.h"

#define g_gameMode   ORIG(int, 0x149afb4)
#define g_customLaps ORIG(int, 0x149af54)   /* Quick Race / network: 1-99; other modes retain their original limits */

enum {
    GM_NONE, GM_QUICK_RACE, GM_GHOST_USUAL, GM_GHOST_MULTICAR, GM_TRAINING, GM_CHAMPIONSHIP, GM_DEMO,
    GM_NET_CREATE, GM_NET_JOIN, GM_SPLIT_LAPS, GM_SPLIT_LAG
};

/* @ 0x4a4cd0 */
int gmGetLapCount(void)
{
    switch (g_gameMode) {
    case GM_NONE:
    case GM_CHAMPIONSHIP:
        return 5;
    case GM_QUICK_RACE:
    case GM_NET_CREATE:
    case GM_NET_JOIN:
    case GM_SPLIT_LAPS:
        return g_customLaps;
    case GM_GHOST_USUAL:
    case GM_GHOST_MULTICAR:
        return 19;
    case GM_TRAINING:
        return 3;
    case GM_DEMO:
        return 2;
    case GM_SPLIT_LAG:
        return 0x7fffffff;
    default:
        return 1;
    }
}

/* @ 0x4a4da0 */
void gmSetGameMode(int mode)
{
    g_gameMode = mode;
}

/* @ 0x4a4db0 */
int gmGetGameMode(void)
{
    return g_gameMode;
}
