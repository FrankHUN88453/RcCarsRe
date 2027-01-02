/* The mouse of the menus: the 'GMSI' address (0x4e4c40) and its dispatcher (0x4e5420). In a window (mouse mode 3,
 * 0x4e5750) the Windows cursor is used: the window procedure forwards the mouse messages (0x200 - 0x205) as
 * message 0x79, and every frame without a widget under the mouse the cursor position is checked. The widget under
 * the cursor (gmpGroupHitTest on the top screen) gets 0x71 when the mouse enters it and 0x72 when it leaves (it
 * holds focus slot 1 meanwhile), then 0x77 move, 0x73 left click, 0x7a double click, 0x74 right button down, 0x75
 * left up, 0x76 right up, all with the position in screen fractions. In full screen (mode 2) the original reads
 * the mouse through DirectInput and draws the `cursor` texture; the rebuild always runs in a window. */
#include <math.h>
#include "gm.h"
#include "plat.h"
#include "gmp.h"
#include "rhw.h"
#include "tex.h"
#include "gminput.h"
#include "modern.h"

static int s_mode = 1;              /* 0x57120c 1 none, 2 own cursor (DirectInput), 3 Windows cursor */
static int s_dblTime = -1;          /* 0x571210 ms since the last left click, -1 none */
static int s_x, s_y;                /* 0x14ab5e4, 0x14ab5e0 */
static float s_lastX, s_lastY;      /* 0x14ab5d8 */
static TEXTURE *s_cursor;           /* 0x14ab5d0 */
static int s_mapLoaded;             /* 0x14ab5e8 */

/* @ 0x4e5750  1: the menus, 2: a race; full screen uses the own cursor */
void gmsiSetMode(int mode)
{
    int window = 1;                 /* the RHW WindowMode: the rebuild always shows a window */
    if (!window || mode == 2)
        s_mode = 2 - (mode != 1);
    else
        s_mode = (mode != 1 ? -2 : 0) + 3;
    inpSetMode(mode);               /* the rest of 0x4e5070, the callers' function: the input devices and maps */
}

/* @ 0x4e5420  pos in pixels; event 100 move, 0x65 left down, 0x66 double click, 0x67 right down, 0x68 left up,
 * 0x69 right up */
static void dispatch(const int *pos, int event, GMPADDR *self)
{
    GMPGROUP *top;
    GMPADDR *hit, *old;
    float p[2];
    int dbl;
    if (s_dblTime != -1) {
        dbl = 300;
        cfgGetInt(NULL, "DblClick", &dbl);
        if (g_modern.fpsLimit == FPS_ORIGINAL)
            s_dblTime += (int)(g_gmp.dt * 1000.0f);
        else {                      /* modern: keep the ms fractions (whole ms are 0 above 1000 fps) */
            static float frac;
            frac += g_gmp.dt * 1000.0f;
            s_dblTime += (int)frac;
            frac -= (float)(int)frac;
        }
        if (dbl < s_dblTime)
            s_dblTime = -1;
    }
    if (!pos)
        return;                     /* mode 2: DirectInput */
    top = gmpGetTopScreen();
    if (gmpGroupIsBusy(top))
        return;
    if (!r2dUiMapPoint(pos[0], pos[1], p))
        p[0] = p[1] = -1.0f;        /* the cursor is outside the fitted UI canvas */
    hit = gmpGroupHitTest(top, p, 0);
    old = gmpGetFocus(1);
    if (hit != old) {
        if (old)
            gmpSendMsg(old, 0x72, p, self);
        gmpSetFocus(hit, 1, p);
        if (!hit)
            return;
        gmpSendMsg(hit, 0x71, p, self);
    }
    if (!hit)
        return;
    switch (event) {
    case 100:
        if (0.001 < sqrt((double)(p[0] - s_lastX) * (p[0] - s_lastX) + (double)(p[1] - s_lastY) * (p[1] - s_lastY))) {
            s_lastX = p[0];
            s_lastY = p[1];
            gmpSendMsg(hit, 0x77, p, self);
        }
        break;
    case 0x65:
        logLevel(6, "gmsi: click at %.3f %.3f on 0x%x\n", p[0], p[1], hit->nmb);
        gmpSendMsg(hit, 0x73, p, self);
        break;
    case 0x66:
        gmpSendMsg(hit, 0x7a, p, self);
        break;
    case 0x67:
        gmpSendMsg(hit, 0x74, p, self);
        break;
    case 0x68:
        gmpSendMsg(hit, 0x75, p, self);
        break;
    case 0x69:
        gmpSendMsg(hit, 0x76, p, self);
        break;
    }
}

/* rebuild only, a test aid (the developer console's `mclick`, menutest.c): a left click at p (screen fractions)
 * through the dispatcher above - the top screen's hit test, its busy state, 0x71 and 0x73 - as a real click */
int gmsiTestClick(const float *p)
{
    int pos[2];
    pos[0] = (int)(p[0] * (float)g_screenW);
    pos[1] = (int)(p[1] * (float)g_screenH);
    dispatch(pos, 0x65, NULL);
    return 1;
}

/* @ 0x4e4c40  'GMSI' */
static int gmsiProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0, pos[2], event;
    const MSG *m = (const MSG *)param;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
    case GMP_DESTROY:
    case GMP_SYSTEM_STOP:
    case GMP_SYSTEM_RESUME:
    case GMP_TIMER_CLASS:
    case GMP_TERM_APP:
    case GMP_INIT:
    case GMP_TERM:
        return 1;
    case GMP_TIMER:
        if (s_mode == 3 && !gmpGetFocus(1)) {
            platCursorPos(&pos[0], &pos[1]);    /* GetCursorPos + ScreenToClient (plat_win32.c) */
            dispatch(pos, 100, self);
        } else if (s_mode == 2)
            dispatch(NULL, 100, self);
        return 1;
    case GMP_RENDER:                /* mode 2: the cursor texture at the mouse (0x200003, 32 x 32 pixels) */
        return 1;
    case GMP_INIT_APP:
        s_cursor = texFind("cursor");
        return 1;
    case GMP_INIT_MAP:
        s_mapLoaded = 1;
        return 1;
    case GMP_TERM_MAP:
        s_mapLoaded = 0;
        return 1;
    case 0x79:                      /* a window message (mode 3) */
        if (s_mode != 3)
            return 1;
        switch (m->message) {
        case WM_MOUSEMOVE:
            event = 100;
            break;
        case WM_LBUTTONDOWN:
            event = 0x65;
            break;
        case WM_LBUTTONDBLCLK:
            event = 0x66;
            break;
        case WM_RBUTTONDOWN:
            event = 0x67;
            break;
        case WM_LBUTTONUP:
            event = 0x68;
            break;
        case WM_RBUTTONUP:
            event = 0x69;
            break;
        case WM_MOUSEWHEEL: {       /* (modern, not in the original) whole notches (WHEEL_DELTA 120) to the top
                                     * screen as GMP_WHEEL, + up: the Mods screen's settings page scrolls */
            static int s_wheel;
            GMPGROUP *top = gmpGetTopScreen();
            int n;
            s_wheel += (short)((unsigned)m->wParam >> 16);
            n = s_wheel / 120;
            s_wheel -= n * 120;
            if (n && top && top->addr && !gmpGroupIsBusy(top))
                gmpSendMsg(top->addr, GMP_WHEEL, &n, self);
            return 1;
        }
        default:
            return 1;
        }
        pos[0] = (int)(unsigned short)m->lParam;
        pos[1] = (int)((unsigned)m->lParam >> 16);
        dispatch(pos, event, self);
        return 1;
    case 0x84:                      /* the screen size: the mouse to the middle */
        s_x = ((const int *)param)[0] / 2;
        s_y = ((const int *)param)[1] / 2;
        return 1;
    }
    return 0;
}

int gmsiCreateAddress(void)
{
    return gmpCreateAddress(GMP_FOURCC('G', 'M', 'S', 'I'), 0, GMPA_CLASS_TICK | GMPA_VISIBLE, gmsiProc, NULL, 10) !=
           NULL;
}
