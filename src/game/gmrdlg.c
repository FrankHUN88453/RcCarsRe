/* The menus' dialog screens (0x4de310 - 0x4def00): every menu screen is a gmp screen group whose procedure is
 * 0x4de310 with the screen's own handler; the handler sees every message first. The procedure draws the
 * background (the four `Podl_*` pictures, once under and once over the widgets), slides the widgets in when the
 * screen comes to the top (message 0x267 to the group, then 0x269 after 0.5 s) and passes the rest to the
 * engine's dialog procedure (0x48eae0: keyboard focus, then gmpGroupDefProc). Header (0x4de840) and button
 * (0x4de9b0) helpers build the usual screen parts; light beams wander over the background (0x4deee0). Every screen
 * starts the menus' music (src\sound\music.c); the interface sounds are gmrPlaySound's (gmr.c). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "rhw.h"
#include "gamefont.h"
#include "gmrwidget.h"
#include "gmrdlg.h"
#include "gminput.h"
#include "music.h"
#include "gmr.h"
#include "rend.h"
#include "modern.h"
#include "settings.h"
#include "version.h"
#include "font.h"
#ifdef RC_NATIVE_RENDER
#include "menu3d.h"
#endif

typedef struct DLGSCREEN {          /* 0x14 bytes */
    GMPPROC handler;                /* +0x00 */
    float timer;                    /* +0x04 */
    int msg;                        /* +0x08 broadcast to the group when the timer runs out, then not busy */
    void *param;                    /* +0x0c */
    int shown;                      /* +0x10 the widgets slid in */
} DLGSCREEN;

typedef struct DLGPIC {             /* 0x570720, 40 bytes each */
    const char *name;
    TEXTURE *tex;
    float uv[4];
    float rect[4];
} DLGPIC;

static DLGPIC s_back[4] = {
    {"Podl_LeftTop", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.64f, 0.853f}},
    {"Podl_RightTop", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.64f, 0.0f, 1.0f, 0.853f}},
    {"Podl_LeftBottom", NULL, {0.0f, 0.0f, 1.0f, 0.34f}, {0.0f, 0.853f, 0.64f, 1.0f}},
    {"Podl_RightBottom", NULL, {0.0f, 0.0f, 1.0f, 0.34f}, {0.64f, 0.853f, 1.0f, 1.0f}},
};

/* 0x5707c0: the rectangles of the menu buttons by slot (x1 = x0 + 0.3 from GMP_INIT_DIALOG on) */
static float s_btnRect[10][4] = {
    {0.725f, 0.215f, 1.0f, 0.2783333f}, {0.7525f, 0.29f, 1.0f, 0.3533333f}, {0.77f, 0.365f, 1.0f, 0.4283333f},
    {0.78375f, 0.44f, 1.0f, 0.5033333f}, {0.79125f, 0.515f, 1.0f, 0.5783333f}, {0.795f, 0.59f, 1.0f, 0.6533333f},
    {0.79f, 0.6983333f, 1.0f, 0.7616667f}, {0.78f, 0.7733333f, 1.0f, 0.8366667f}, {0.0f, 0.0f, 0.0f, 0.0f},
    {1.0f, 1.0f, 0.0f, 0.0f}};

/* ---- the light beams (0x4deee0 "gmrMenuApplyProjilki") ----
 * Five soft spots wander over the screen: each draws the full-screen picture of the beams (`projilki` for beam 0,
 * `line_Alpha` for 1 .. 4, mapped by screen position) modulated by its own flare picture (`projilki_flare`,
 * `line_flare`), additively. Beam 0 is a big spot crossing in any direction, 1 / 3 a narrow vertical strip
 * sweeping sideways, 2 / 4 a wide horizontal one sweeping up or down. A beam that has left its area starts again
 * at a random edge at the next chance (a window of the second, by the screen's clock). G_IF moves them every
 * frame (gmrBeamsMove). */

static DLGPIC s_beamPic[5] = {      /* 0x570840 */
    {"projilki", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_Alpha", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_Alpha", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_Alpha", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_Alpha", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
};
static DLGPIC s_flarePic[5] = {     /* 0x570908: uv = the flare's corners */
    {"projilki_flare", NULL, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_flare", NULL, {1.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_flare", NULL, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_flare", NULL, {1.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
    {"line_flare", NULL, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},
};
static const float s_beamArea[5][4] = {     /* 0x5709d0: a beam outside its area starts again */
    {-0.375f, -0.5f, 1.375f, 1.5f}, {-0.5f, -0.5f, 1.5f, 1.5f}, {-0.5f, -0.5f, 1.5f, 1.5f},
    {-0.65f, -0.65f, 1.65f, 1.65f}, {-0.65f, -0.65f, 1.65f, 1.65f}};
static const float s_beamSpawn[5][4] = {    /* 0x570a20: where it starts across its way */
    {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f},
    {0.0f, 0.0f, 1.0f, 1.0f}};
static float s_beamPos[5][2] = {{-1.0f, -1.0f}, {-1.0f, -1.0f}, {-1.0f, -1.0f}, {2.0f, 2.0f}, {2.0f, 2.0f}}; /* 0x570a70 */
static float s_beamVel[5][2];       /* 0x14ab378 screen fractions per second */
static float s_beamSize[5][2];      /* 0x14ab250 half the size in pixels */
static float s_beamScr[5][2];       /* 0x14ab3a0 the position in pixels */
static float s_beamScrVel[5][2];    /* 0x14ab128 pixels per second */

/* a number between a and b by a random percentage */
static float randBetween(float a, float b)
{
    float t = (float)(rand() % 100), v = a;
    if (t >= 0.0f) {
        v = b;
        if (t <= 99.0f)
            v = (b - a) * t * 0.01010101f + a;
    }
    return v;
}

/* @ 0x4df470  a new way for the beam: position (screen fractions), velocity (percent per second), size (pixels) */
static int beamStart(int i, float *pos, float *vel, float *size)
{
    float dx = 10.0f, dy = 10.0f, a, b, k, w, len;
    float *across, *turn;
    pos[0] = pos[1] = vel[0] = vel[1] = size[0] = size[1] = 0.0f;
    switch (i) {
    case 0:                         /* from a random edge, slanted by up to 6 against the way across */
        pos[0] = s_beamArea[0][0];
        pos[1] = s_beamArea[0][1];
        across = &pos[1];
        turn = &vel[1];
        switch (rand() % 4) {
        case 2:
            dx = -10.0f;
            pos[0] = s_beamArea[0][2];
            /* fall through */
        case 0:
            a = s_beamSpawn[0][1];
            b = s_beamSpawn[0][3];
            dy = 0.0f;
            break;
        case 3:
            dy = -10.0f;
            pos[1] = s_beamArea[0][3];
            /* fall through */
        case 1:
            a = s_beamSpawn[0][0];
            b = s_beamSpawn[0][2];
            dx = 0.0f;
            turn = &vel[0];
            across = &pos[0];
            break;
        default:
            return 0;
        }
        *across = randBetween(a, b);
        w = fabsf(b - a) >= 1e-6f ? ((*across - a) * -6.0f) / (b - a) : 0.0f;
        *turn = randBetween(w, w + 6.0f);
        dx += vel[0];
        dy += vel[1];
        vel[0] = dx;
        vel[1] = dy;
        len = dx * dx + dy * dy;
        if (fabsf(len - 1.0f) >= 1e-6f && fabsf(len = sqrtf(len)) >= 1e-6f) {
            vel[0] = dx * (1.0f / len);
            vel[1] = dy * (1.0f / len);
        }
        vel[0] *= 10.0f;
        vel[1] *= 10.0f;
        size[0] = (float)rand() * 3.051851e-05f * 100.0f + 200.0f;
        size[1] = (float)rand() * 3.051851e-05f * 100.0f + 200.0f;
        return 1;
    case 1:
    case 3:                         /* a vertical strip from the left or the right edge */
        if (rand() % 2 == 0) {
            pos[0] = s_beamSpawn[i][0];
            vel[0] = 1.0f;
        } else {
            pos[0] = s_beamSpawn[i][2];
            vel[0] = -1.0f;
        }
        vel[1] = 0.0f;
        pos[1] = (s_beamSpawn[i][3] + s_beamSpawn[i][1]) * 0.5f;
        size[0] = 25.0f;
        size[1] = 600.0f;
        k = (float)rand() * 3.051851e-05f * 6.0f + 3.0f;
        break;
    case 2:
    case 4:                         /* a horizontal strip from beyond the top or the bottom */
        if (rand() % 2 == 0) {
            pos[1] = s_beamArea[i][1];
            vel[1] = 1.0f;
        } else {
            pos[1] = s_beamArea[i][3];
            vel[1] = -1.0f;
        }
        vel[0] = 0.0f;
        pos[0] = (s_beamSpawn[i][2] + s_beamSpawn[i][0]) * 0.5f;
        size[0] = 800.0f;
        size[1] = 25.0f;
        k = (float)rand() * 3.051851e-05f * 10.0f + 5.0f;
        break;
    default:
        return 0;
    }
    vel[0] *= k;
    vel[1] *= k;
    return 1;
}

static float clampTo(float v, float max)
{
    return v < 0.0f ? 0.0f : (v < max ? v : max);
}

/* @ 0x4deee0  beam i: drawn while inside its area; outside, it starts again when the screen clock's
 * milliseconds (mod 1000) minus start lie in [0, len) */
static int beamDraw(int i, int start, int len)
{
    RENDVERTEX v[4];
    RENDMAT m;
    const float *f;
    float w, h;
    int k;
    if (!s_beamPic[i].tex || !s_flarePic[i].tex) {
        logErr(!s_beamPic[i].tex ? "gmrMenuApplyProjilki: ERROR: Texture 'Projilki' not found"
                                 : "gmrMenuApplyProjilki: ERROR: Texture 'Flare' not found");
        return 0;
    }
    if (i >= 5)
        return 0;
    memset(&m, 0, sizeof(m));
    m.flags = 0x1000000 | RENDF_SCREEN | RENDF_BLEND_ADD | RENDF_BLEND;    /* the flare modulates on stage 1 */
    m.tfactor = 0xffffffffu;
    m.nLayers = 2;
    m.layer[0] = s_beamPic[i].tex;
    m.layer[1] = s_flarePic[i].tex;
    m.slot[0] = 0;
    m.slot[1] = 1;
    if (!r2dPointInRect(s_beamArea[i], s_beamPos[i])) {
        int ms = (int)((double)g_gmp.time * 1000.0) % 1000 - start;
        if (ms < 0 || ms >= len)
            return 1;
        beamStart(i, s_beamPos[i], s_beamVel[i], s_beamSize[i]);
        /* modern: the sizes are pixels (designed for 800 x 600); times UiScale (1 = the original) */
        s_beamSize[i][0] *= 0.5f * g_modern.uiScale;
        s_beamSize[i][1] *= 0.5f * g_modern.uiScale;
        s_beamScr[i][0] = (float)g_screenW * s_beamPos[i][0];
        s_beamScr[i][1] = (float)g_screenH * s_beamPos[i][1];
        s_beamVel[i][0] *= 0.01f;
        s_beamVel[i][1] *= 0.01f;
        s_beamScrVel[i][0] = (float)g_screenW * s_beamVel[i][0];
        s_beamScrVel[i][1] = (float)g_screenH * s_beamVel[i][1];
    }
    w = (float)g_screenW;
    h = (float)g_screenH;
    memset(v, 0, sizeof(v));
    v[0].x = v[3].x = clampTo(s_beamScr[i][0] - s_beamSize[i][0], w);
    v[0].y = v[1].y = clampTo(s_beamScr[i][1] - s_beamSize[i][1], h);
    v[1].x = v[2].x = clampTo(s_beamSize[i][0] + s_beamScr[i][0], w);
    v[2].y = v[3].y = clampTo(s_beamScr[i][1] + s_beamSize[i][1], h);
    f = s_flarePic[i].uv;
    for (k = 0; k < 4; k++) {
        v[k].u0 = v[k].x / w;
        v[k].v0 = v[k].y / h;
        v[k].color = i == 0 ? 0xffffffffu : 0x60ffffffu;
    }
    if (i == 2 || i == 4) {         /* the horizontal strips: the flare turned by 90 degrees */
        v[0].u1 = f[0], v[0].v1 = f[1];
        v[1].u1 = f[0], v[1].v1 = f[3];
        v[2].u1 = f[2], v[2].v1 = f[3];
        v[3].u1 = f[2], v[3].v1 = f[1];
    } else {
        v[0].u1 = f[0], v[0].v1 = f[3];
        v[1].u1 = f[2], v[1].v1 = f[3];
        v[2].u1 = f[2], v[2].v1 = f[1];
        v[3].u1 = f[0], v[3].v1 = f[1];
    }
    rendPoly(4, v, &m);
    return 1;
}

/* @ 0x4dd59b (G_IF GMP_TIMER)  the beams move on */
void gmrBeamsMove(float dt)
{
    int i;
    for (i = 0; i < 5; i++) {
        s_beamPos[i][0] += s_beamVel[i][0] * dt;
        s_beamPos[i][1] += s_beamVel[i][1] * dt;
        s_beamScr[i][0] += s_beamScrVel[i][0] * dt;
        s_beamScr[i][1] += s_beamScrVel[i][1] * dt;
    }
}

/* @ 0x4dee50  the background textures, the handler struct, the handler's GMP_INIT_DIALOG */
static int dlgInit(GMPGROUP *g, GMPPROC handler, GMPADDR *self)
{
    DLGSCREEN *d;
    int i;
    for (i = 0; i < 4; i++)
        s_back[i].tex = texFind(s_back[i].name);
    for (i = 0; i < 5; i++) {
        s_beamPic[i].tex = texFind(s_beamPic[i].name);
        s_flarePic[i].tex = texFind(s_flarePic[i].name);
    }
    d = (DLGSCREEN *)memCalloc(1, sizeof(DLGSCREEN));
    if (!d)
        return 0;
    d->handler = handler;
    g->user = d;
    return handler(GMP_INIT_DIALOG, NULL, NULL, g, self) != 0;
}

/* @ 0x4deb70  broadcast msg to the group now and endMsg after time seconds, busy until then */
int gmrDialogTimer(GMPGROUP *g, float time, int msg, void *param, int endMsg, void *endParam)
{
    DLGSCREEN *d;
    if (!g || !(d = (DLGSCREEN *)g->user) || d->msg)
        return 0;
    d->timer = time;
    d->msg = endMsg;
    d->param = endParam;
    if (msg)
        gmpGroupBroadcast(g, msg, param, 0, g->addr);
    if (d->msg)
        gmpGroupBusy(g);
    return 1;
}

/* @ 0x48eeb0  the first widget (from the group's first selectable one) that a key (0xb enter, 0xc back) presses */
static GMPADDR *widgetForKey(GMPGROUP *g, int key)
{
    GMPADDR *first = gmpGroupNext(g, NULL), *a = first;
    while (a) {
        if (gmpSendMsg(a, 0x7b, &key, g->addr))
            return a;
        a = gmpGroupNext(g, a);
        if (a == first)
            return NULL;
    }
    return NULL;
}

/* @ 0x48eae0  the engine's dialog procedure: the actions of the frame (0x6f) to the focused widget, else to the
 * dialog as 0x8c: Tab / Down / Right the next selectable widget, Shift+Tab / Up / Left the previous one, Enter and
 * Esc the widget answering 0x7b, Alt+Enter to 'GRND'; RenderControlRect outlines; then the group's default */
int gmrEngineDialogProc(int msg, GMPADDR *from, void *param, GMPGROUP *g, GMPADDR *self)
{
    int v, i;
    float r[4];
    GMPADDR *a;
    const INPUTMAP *m = (const INPUTMAP *)param;
    switch (msg) {
    case 0x6f:
        a = gmpGroupGetFocus(g, NULL, NULL);
        if (!gmpGroupIsBusy(g)) {
            if (a && gmpSendMsg(a, 0x8c, g_inpMap, self))
                return 1;
            gmpSendMsg(self, 0x8c, g_inpMap, self);
        }
        break;
    case 0x70:                                  /* a typed key to the focused widget */
        a = gmpGroupGetFocus(g, NULL, NULL);
        if (a)
            gmpSendMsg(a, 0x70, param, self);
        break;
    case 0x8c:
        a = gmpGroupGetFocus(g, NULL, NULL);
        if (inpFired(m, INP_TAB) || inpFired(m, INP_DOWN) || inpFired(m, INP_RIGHT)) {
            gmpGroupSetFocus(g, gmpGroupNext(g, a));
            return 1;
        }
        if (inpFired(m, INP_SHIFT_TAB) || inpFired(m, INP_UP) || inpFired(m, INP_LEFT)) {
            gmpGroupSetFocus(g, gmpGroupPrev(g, a));
            return 1;
        }
        if (inpFired(m, INP_ENTER) || inpFired(m, INP_ESC)) {
            a = widgetForKey(g, inpFired(m, INP_ENTER) ? 0xb : 0xc);
            if (!a)
                return 1;
            gmpGroupSetFocus(g, a);
            gmpSendMsg(a, 0x8c, param, self);
            return 1;
        }
        if (inpFired(m, INP_ALT_ENTER))
            gmpSendMsgId(GMP_FOURCC('G', 'R', 'N', 'D'), 0, 0x88, NULL, NULL);
        return 0;
    case GMP_SCREEN_TOP:
        gmpSendMsg(self, 0x8b, NULL, self);
        gmpSetFocus(NULL, 1, NULL);
        break;
    case GMP_RENDER:
        if (gmpIsVisible(self))
            rhwSetOptions(RHWO_FOG, 0);
        if (cfgGetInt(NULL, "RenderControlRect", &v) && v)
            for (i = 0; i < g->count; i++)
                if (g->items[i] && gmpGetRect(g->items[i], r))
                    r2dRect(r, 0xffffffffu, 1);
        break;
    case GMP_INIT_APP:
    case GMP_TERM_APP:
    case GMP_INIT_MAP:
    case GMP_TERM_MAP:
    case GMP_INIT:
    case GMP_TERM:
        return 1;
    }
    return gmpGroupDefProc(msg, from, param, g, self);
}

/* @ 0x4de310 */
int gmrDialogProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMPGROUP *g = (GMPGROUP *)user;
    DLGSCREEN *d = g ? (DLGSCREEN *)g->user : NULL;
    int i;
    if (d && d->handler && !d->handler(msg, from, param, user, self))
        return 0;
    switch (msg) {
    case 0x8b:                                  /* 0x4e5070(1): the menus' mouse (and the devices) */
        gmsiSetMode(1);
        return 0;
    case 0x8c:                                  /* keys the engine left: Backspace / Esc the back button (-101),
                                                 * Enter the title button (-100), as if pressed */
        if (gmrEngineDialogProc(msg, from, param, g, self))
            return 1;
        {
            const INPUTMAP *m = (const INPUTMAP *)param;
            GMPADDR *b = NULL;
            int want;
            if (inpFired(m, INP_BACKSPACE) || inpFired(m, INP_ESC))
                want = -101;
            else if (inpFired(m, INP_ENTER))
                want = -100;
            else
                return 0;
            for (i = 0; i < g->count && !b; i++)
                if (g->items[i] && g->items[i]->id == GMR_BTN && gmrButtonGetIndex(g->items[i]) == want)
                    b = g->items[i];
            if (b && (b->flags & GMPA_SELECTABLE))
                gmpPostMsg(self, GMP_NOTIFY, NULL, 0, b);
        }
        return 1;
    case GMP_TIMER:
        if (d && d->msg) {
            d->timer -= g_gmp.dt;
            if (d->timer < 0.0f) {
                int m = d->msg;
                d->msg = 0;
                gmpGroupUnbusy(g);
                gmpGroupBroadcast(g, m, d->param, 0, g->addr);
            }
        }
        return 1;
    case GMP_INIT_DIALOG:
        for (i = 0; i < 8; i++)
            s_btnRect[i][2] = s_btnRect[i][0] + 0.3f;
        musicPlay(2, 1, soundStyle());          /* the menus' music */
        if (!dlgInit(g, (GMPPROC)param, self))
            return 0;
        break;
    case GMP_TERM_DIALOG:
        if (g && g->user)
            memFree(g->user);
        if (g)
            g->user = NULL;
        break;
    case GMP_SCREEN_TOP:
        if (d && !d->shown)
            gmrDialogTimer(g, 0.5f, 0x267, NULL, 0x269, NULL);
        break;
    case GMP_RENDER:
#ifdef RC_NATIVE_RENDER
        if (menu3dShowing()) {          /* native 3D menu: full-width background, fitted-canvas widgets */
            unsigned back = (unsigned)(menu3dUi(0) * 255.0f + 0.5f), over = (unsigned)(menu3dUi(1) * 255.0f + 0.5f);
            r2dUiSuspendBegin();        /* Podl_* and beams are full-bleed decorative layers, not 4:3 UI */
            if (back)
                for (i = 0; i < 4; i++)
                    r2dSprite(s_back[i].rect, s_back[i].tex, back << 24 | 0xffffffu, back >= 255 ? 0 : 4, s_back[i].uv);
            if (menu3dUi(2) > 0.0f) {
                beamDraw(2, 0, 500);
                beamDraw(1, 0, 500);
                beamDraw(0, 0, 1000);
                beamDraw(3, 500, 500);
                beamDraw(4, 500, 500);
            }
            r2dUiSuspendEnd();
            gmpGroupBroadcast(g, 0x265, NULL, 1, g->addr);
            if (over) {
                r2dUiSuspendBegin();
                for (i = 0; i < 4; i++)
                    r2dSprite(s_back[i].rect, s_back[i].tex, over << 24 | 0xffffffu, 4, s_back[i].uv);
                r2dUiSuspendEnd();
            }
        } else {
#endif
        r2dUiSuspendBegin();          /* full-screen menu background must fill the physical target */
        for (i = 0; i < 4; i++)
            r2dSprite(s_back[i].rect, s_back[i].tex, 0xffffffffu, 0, s_back[i].uv);
        beamDraw(2, 0, 500);
        beamDraw(1, 0, 500);
        beamDraw(0, 0, 1000);
        beamDraw(3, 500, 500);
        beamDraw(4, 500, 500);
        r2dUiSuspendEnd();
        gmpGroupBroadcast(g, 0x265, NULL, 1, g->addr);
        r2dUiSuspendBegin();
        for (i = 0; i < 4; i++)
            r2dSprite(s_back[i].rect, s_back[i].tex, 0xffffffffu, 4, s_back[i].uv);
        r2dUiSuspendEnd();
#ifdef RC_NATIVE_RENDER
        }
#endif
        if (g_modern.showVersion && g_fontSmash20) {    /* modern ([General] ShowVersion): RcCarsRe's version faint
                                                         * at the bottom left, under the screen's buttons (the
                                                         * rect's bottom past the screen's: the font keeps a
                                                         * margin under the letters, so they end just above the
                                                         * edge, clear of the main menu's Race button; 2026-12-04,
                                                         * the user: it was half under that button) */
            static const float base[4] = {0.008f, 0.95f, 0.5f, 1.004f};
            float r[4], px[4], edge = r2dUiEdgeFractionX();
            memcpy(r, base, sizeof(r));
            r[0] -= edge;
            r[2] -= edge;
            r2dToScreen(r, px);
            fontDrawTextF(g_fontSmash20, "RcCarsRe v" RCRE_VERSION, px, 0x200001, 0x60ffffffu);
        }
        break;
    case 0x267:
        if (d)
            d->shown = 1;
        break;
    case 0x268:                                 /* slide out: the change-screen sound */
        if (d)
            d->shown = 0;
        gmrPlaySound(8, 0);
        break;
    case 0x270:                                 /* a page fades out */
        gmrPlaySound(9, 0);
        break;
    }
    return gmrEngineDialogProc(msg, from, param, g, self);
}

/* @ 0x4de690  the dialog procedure of the screens over a running race (the pause menu 0x4c73d0): the handler sees
 * every message first (0 stops it); the menus' music and mouse at GMP_INIT_DIALOG, then 0x4dee50 (the handler
 * struct, the handler's GMP_INIT_DIALOG); the dialog timer (GMP_TIMER answers 0); the widgets slide in when the
 * screen comes to the top; GMP_RENDER dims the screen (0x5f000000) and draws the widgets (0x265) - after the
 * handler, which may do the same (0x4c73d0 does: dimmed twice, the widgets drawn twice, as in the original); no
 * background pictures; the rest to the engine's dialog procedure 0x48eae0. */
int gmrRaceDialogProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    static const float full[4] = {0.0f, 0.0f, 1.0f, 1.0f};     /* 0x564830 */
    GMPGROUP *g = (GMPGROUP *)user;
    DLGSCREEN *d = g ? (DLGSCREEN *)g->user : NULL;
    if (d && d->handler && !d->handler(msg, from, param, user, self))
        return 0;
    switch (msg) {
    case GMP_TIMER:
        if (d && d->msg) {
            d->timer -= g_gmp.dt;
            if (d->timer < 0.0f) {
                int m = d->msg;
                d->msg = 0;
                gmpGroupUnbusy(g);
                gmpGroupBroadcast(g, m, d->param, 0, g->addr);
            }
        }
        return 0;
    case GMP_INIT_DIALOG:
        musicPlay(2, 1, soundStyle());          /* 0x486230(2, 1, Sound/Snd_Style): the menus' music */
        gmsiSetMode(1);                         /* 0x4e5070(1) */
        if (!dlgInit(g, (GMPPROC)param, self))
            return 0;
        break;
    case GMP_TERM_DIALOG:
        if (g && g->user)
            memFree(g->user);
        if (g)
            g->user = NULL;
        break;
    case GMP_SCREEN_TOP:
        if (d && !d->shown)
            gmrDialogTimer(g, 0.5f, 0x267, NULL, 0x269, NULL);
        break;
    case GMP_RENDER:
        r2dUiSuspendBegin();
        r2dRect(full, 0x5f000000u, 4);   /* pause dim is full-bleed; its widgets stay on the fitted 4:3 canvas */
        r2dUiSuspendEnd();
        gmpGroupBroadcast(g, 0x265, NULL, 0, g->addr);
        break;
    case 0x267:
        if (d)
            d->shown = 1;
        break;
    case 0x268:
        if (d)
            d->shown = 0;
        break;
    }
    return gmrEngineDialogProc(msg, from, param, g, self);
}

/* @ 0x4dec10 (0x4debe0)  a widget's rectangle from a dialog's Settings file: <key>X0, Y0, SX, SY in 800 x 600
 * units */
int gmrDialogLayout(GMPADDR *a, const char *section, const char *key)
{
    char name[0x80];
    float r[4];
    int v;
    _snprintf(name, sizeof(name), "%sX0", key);
    if (!setGetInt(section, name, &v))
        return 0;
    r[0] = (float)v / 800.0f;
    _snprintf(name, sizeof(name), "%sY0", key);
    if (!setGetInt(section, name, &v))
        return 0;
    r[1] = (float)v / 600.0f;
    _snprintf(name, sizeof(name), "%sSX", key);
    if (!setGetInt(section, name, &v))
        return 0;
    r[2] = (float)v / 800.0f + r[0];
    _snprintf(name, sizeof(name), "%sSY", key);
    if (!setGetInt(section, name, &v))
        return 0;
    r[3] = (float)v / 600.0f + r[1];
    gmpSetRect(a, r);
    return 1;
}

/* @ 0x4ded60  an enum's or an edit's title share from the Settings file: <key>SE */
int gmrDialogEnumLayout(GMPADDR *a, const char *section, const char *key)
{
    char name[0x80];
    float v;
    _snprintf(name, sizeof(name), "%sSE", key);
    name[sizeof(name) - 1] = 0;
    if (!setGetFloat(section, name, &v) || !a)
        return 0;
    if (a->id == GMR_EDT)
        return gmrEditSetSplit(a, v);
    if (a->id == GMR_ENM)
        return gmrEnumSetSplit(a, v);
    return 0;
}

/* @ 0x4dede0  the widget `id` white while widget `focus` has the focus, else grey (its alpha kept) */
void gmrDialogLinkColor(GMPGROUP *g, int focus, int id)
{
    GMPADDR *f = gmpGroupFind(g, 0, focus), *a;
    unsigned on;
    if (!f)
        return;
    on = f->magic == GMP_MAGIC ? f->flags & GMPA_FOCUSED : 0;
    a = gmpGroupFind(g, 0, id);
    gmpSetColor(a, (gmpGetColor(a) & 0xff000000u) | (on ? 0xffffffu : 0xd0d0d0u));
}

/* @ 0x4de840  the screen title: the header plate (text title, id titleId), the big title button (text button,
 * default 0x2717, id buttonId; selectable when given) and an optional small back button at the bottom right */
void gmrDialogHeader(GMPGROUP *g, UINT_PTR title, int titleId, UINT_PTR btn, int btnId, UINT_PTR back, int backId)
{
    static const float hdrBase[4] = {0.0f, 0.03f, 0.315f, 0.13666667f};
    static const float btnBase[4] = {0.0f, 0.87333333f, 0.225f, 0.98f};
    static const float backBase[4] = {0.83f, 0.90333333f, 1.0f, 0.97f};
    float hdrRect[4], btnRect[4], backRect[4], edge = r2dUiEdgeFractionX(), sx = r2dUiScaleX();
    GMPADDR *a;
    memcpy(hdrRect, hdrBase, sizeof(hdrRect));
    memcpy(btnRect, btnBase, sizeof(btnRect));
    memcpy(backRect, backBase, sizeof(backRect));
    /* The header plate is stretched as a full-screen edge panel. The green action and back/quit controls only move. */
    hdrRect[0] = hdrBase[0] * sx - edge;
    hdrRect[2] = hdrBase[2] * sx - edge;
    btnRect[0] -= edge;
    btnRect[2] -= edge;
    backRect[0] += edge;
    backRect[2] += edge;
    if (title) {
        a = gmpGroupCreateMember(g, GMR_HDR, titleId, 6);
        gmpSetRect(a, hdrRect);
        gmrHeaderSetText(a, title);
    }
    a = gmpGroupCreateMember(g, GMR_BTN, btnId, btn ? 0x2006 : 6);
    gmrButtonSetIndex(a, -100, 0);
    gmpSetRect(a, btnRect);
    gmrButtonSetText(a, btn ? btn : 0x2717);
    gmrButtonSetStyle(a, g_fontSmash26, 1, 0, 0, 0);
    if (back) {
        a = gmpGroupCreateMember(g, GMR_BTN, backId, 0x2006);
        gmpSetRect(a, backRect);
        gmrButtonSetStyle(a, g_fontSmash20, 0, 1, 0, 8);
        gmrButtonSetText(a, back);
        gmrButtonSetIndex(a, -101, 1);
    }
}

/* @ 0x4dea80  the button of a slot (its index) */
GMPADDR *gmrDialogSlotButton(GMPGROUP *g, int slot)
{
    int i;
    for (i = 0; g && i < g->count; i++)
        if (g->items[i] && g->items[i]->id == GMR_BTN && gmrButtonGetIndex(g->items[i]) == slot)
            return g->items[i];
    return NULL;
}

/* @ 0x4dea40 (+ 0x4df8f0)  the radio button of the slot chosen, the others free */
int gmrDialogSelectTab(GMPGROUP *g, int slot)
{
    int i;
    if (!g || slot < 0 || slot >= 8)
        return 0;
    for (i = 0; i < 8; i++) {
        GMPADDR *b = gmrDialogSlotButton(g, i);
        if (b)
            gmrButtonEnable(b);
    }
    gmrButtonDisable(gmrDialogSlotButton(g, slot));
    return 1;
}

/* @ 0x4dead0  the header's big button (index -100) */
GMPADDR *gmrDialogHeaderButton(GMPGROUP *g)
{
    return gmrDialogSlotButton(g, -100);
}

/* @ 0x4deb20  the header's small back button (index -101) */
GMPADDR *gmrDialogBackButton(GMPGROUP *g)
{
    return gmrDialogSlotButton(g, -101);
}

/* @ 0x4de9b0  a menu button in slot i */
int gmrDialogButton(GMPGROUP *g, int slot, UINT_PTR text, int id, int selectable, int alt, int radio)
{
    GMPADDR *a = gmpGroupCreateMember(g, GMR_BTN, id, selectable ? 0x2006 : 6);
    if (!a)
        return 0;
    {
        float r[4], edge = r2dUiEdgeFractionX(), sx = r2dUiScaleX();
        memcpy(r, s_btnRect[slot], sizeof(r));
        if (slot >= 0 && slot < 8) {
            r[0] = r[0] * sx - edge;
            r[2] = r[2] * sx - edge;  /* interpret both edges in full-screen fractions, then fit into the 4:3 canvas */
        }
        gmpSetRect(a, r);
    }
    gmrButtonSetStyle(a, g_fontSmash20, 0, alt, radio, slot);
    gmrButtonSetText(a, text);
    gmrButtonSetIndex(a, slot, 0);
    return 1;
}

/* rebuild only (the main menu with the mods' entries, menumain.c): a menu button of index `slot` at its own rectangle */
int gmrDialogButtonAt(GMPGROUP *g, int slot, const float *rect, UINT_PTR text, int id)
{
    GMPADDR *a = gmpGroupCreateMember(g, GMR_BTN, id, 0x2006);
    float r[4];
    if (!a)
        return 0;
    memcpy(r, rect, sizeof(r));
    if (r[2] >= 0.999f) {
        float edge = r2dUiEdgeFractionX(), sx = r2dUiScaleX();
        r[0] = r[0] * sx - edge;
        r[2] = r[2] * sx - edge;       /* custom main-menu / Lua menu rail entries follow the full-screen layout */
    }
    gmpSetRect(a, r);
    gmrButtonSetStyle(a, g_fontSmash20, 0, 0, 0, slot > 7 ? 7 : slot);     /* (the look of the menu's own buttons) */
    gmrButtonSetText(a, text);
    gmrButtonSetIndex(a, slot, 0);
    return 1;
}

/* rebuild only (modern Lua, src\modern\luamod.c onMenu; not in the original): the handler of a screen on the menus'
 * dialog procedures 0x4de310 / 0x4de690 (DLGSCREEN +0x00), NULL for another screen */
GMPPROC gmrDialogHandler(GMPGROUP *g)
{
    if (!g || !g->addr || !g->user || (g->addr->proc != gmrDialogProc && g->addr->proc != gmrRaceDialogProc))
        return NULL;
    return ((DLGSCREEN *)g->user)->handler;
}
