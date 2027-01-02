/* GMR_Enum (`&ENM`, 0x4b4740 - 0x4b6460): a choice among up to 80 texts with a title, two arrows (`enumarrows`)
 * and the chosen text between them, which scrolls to the next one. The left / right arrows (mouse or the Left /
 * Right actions) step the choice (wrapping unless turned off) and notify the group (GMP_NOTIFY with the index,
 * at once or once the scroll ended); the focused widget is white, else grey; the arrows pulse under the mouse and
 * jump when pressed. On the dialogs' 0x267 / 0x26f the widget fades and slides in, on 0x268 / 0x270 out (the
 * slide direction alternates per widget, 0x4ac530; none after gmrEnumSetSlide(0)). The arrows' mouse areas are
 * widened by Settings\enum.ini (message 0x85). Modern: the pixel sizes (arrows, insets, marks) times UiScale. */
#include <math.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "tex.h"
#include "rhw.h"
#include "font.h"
#include "gamefont.h"
#include "gminput.h"
#include "settings.h"
#include "gmr.h"
#include "gmrdlg.h"
#include "gmrwidget.h"
#include "modern.h"

#define ENM_MAX 80
#define FTOL(x) ((int)(x))          /* the original's _ftol: truncation */
#define PX(v) ((v) * g_modern.uiScale)   /* modern: the pixel sizes times UiScale (1 = the original) */

typedef struct ENMITEM {            /* 0x48 bytes */
    char text[0x40];                /* +0x00 */
    unsigned color;                 /* +0x40 tints the text; -1 none */
    int value;                      /* +0x44 */
} ENMITEM;

typedef struct GMRENUM {            /* 0x1734 bytes in the original (+ the modern items / cap) */
    int count;                      /* +0x0000 */
    int cur;                        /* +0x0004 the choice, -1 none */
    int prev, prev2;                /* +0x0008, +0x000c the ones before */
    FONT *font;                     /* +0x0010 */
    ENMITEM inl[ENM_MAX];           /* +0x0014 the original's items (80) */
    char title[0x40];               /* +0x1694 */
    float split;                    /* +0x16d4 the title's share of the width */
    float valueWidth;               /* +0x16d8 the arrows' share of the rest, centred */
    int wrap;                       /* +0x16dc the arrows go round */
    int fit;                        /* +0x16e0 a text wider than its place is right aligned */
    int mark;                       /* +0x16e4 the title's arrow mark */
    int notifyAfter;                /* +0x16e8 notify once the scroll ended */
    int pending;                    /* +0x16ec an arrow scroll waits for its notification */
    float titleRaise;               /* +0x16f0 */
    float mouse[2];                 /* +0x16f4 */
    int hover;                      /* +0x16fc 1 the left arrow, 2 the right one, 3 elsewhere */
    float slideDir[2];              /* +0x1700 */
    float slideAngle;               /* +0x1708 */
    float slideStart;               /* +0x170c */
    int scrolling;                  /* +0x1710 */
    int scrolling1, scrolling2;     /* +0x1714, +0x1718 the last two frames' */
    float pos;                      /* +0x171c the shown position, 0 .. count */
    float pressL, pressR;           /* +0x1720, +0x1724 the arrows' jumps, 1 .. 0 */
    float hoverAnim;                /* +0x1728 0 .. 1 */
    int fade;                       /* +0x172c 1 out, 2 in */
    float alpha;                    /* +0x1730 0 .. 0.5 */
    ENMITEM *items;                 /* (modern) the items: inl, or a larger heap block past ENM_MAX (a mod's
                                     * tracks on the Quick race page; the original stops at 80) */
    int cap;                        /* (modern) items' room */
} GMRENUM;

static TEXTURE *s_arrows;           /* 0x149eb70 enumarrows */
static TEXTURE *s_markTex;          /* 0x149e468 the same, for the marks */
static float s_shiftL1, s_shiftL2;  /* 0x149eb74, 0x149eb78 Settings\enum.ini, 800 units */
static float s_shiftR1, s_shiftR2;  /* 0x149eb7c, 0x149eb80 */
static int s_slideCount;            /* 0x149e46c */

static const float s_uvShadowL[4] = {0.0f, 0.0f, 0.5f, 0.5f};   /* 0x56dd68 */
static const float s_uvLeft[4] = {0.5f, 0.0f, 1.0f, 0.5f};      /* 0x56dd78 */
static const float s_uvLeftOff[4] = {0.5f, 0.5f, 1.0f, 1.0f};   /* 0x56dd88 */
static const float s_uvShadowR[4] = {0.5f, 0.0f, 0.0f, 0.5f};   /* 0x56dd98 */
static const float s_uvRight[4] = {1.0f, 0.0f, 0.5f, 0.5f};     /* 0x56dda8 */
static const float s_uvRightOff[4] = {1.0f, 0.5f, 0.5f, 1.0f};  /* 0x56ddb8 */
static const float s_uvMark[4] = {0.5f, 0.0f, 1.0f, 0.5f};      /* 0x56d050 */
static const float s_uvMarkOff[4] = {0.5f, 0.5f, 1.0f, 1.0f};   /* 0x56d060 */
static const float s_uvMarkR[4] = {1.0f, 0.0f, 0.5f, 0.5f};     /* 0x56d070 */
static const float s_uvMarkROff[4] = {1.0f, 0.5f, 0.5f, 1.0f};  /* 0x56d080 */

static GMRENUM *enm(GMPADDR *a)
{
    return a && a->id == GMR_ENM ? (GMRENUM *)a->user : NULL;
}

static int isAddr(const GMPADDR *a)
{
    return a && a->magic == GMP_MAGIC;
}

/* selectable, with something to choose */
static int active(const GMPADDR *a, const GMRENUM *e)
{
    return isAddr(a) && (a->flags & GMPA_SELECTABLE) && e->count > 1;
}

/* @ 0x4ac530  a widget's slide direction: (1, 0) turned by 180 degrees for every second widget */
void gmrSlideInit(float *angle, float *dir, float *start)
{
    float a = (float)s_slideCount * 180.0f, len;
    double rad = (double)a * 0.017453292519943295;
    *angle = a;
    dir[0] = (float)cos(rad);
    dir[1] = (float)sin(rad);
    len = dir[0] * dir[0] + dir[1] * dir[1];
    if (1e-06f <= fabsf(len - 1.0f)) {
        len = sqrtf(len);
        if (1e-06f <= fabsf(len)) {
            dir[0] *= 1.0f / len;
            dir[1] *= 1.0f / len;
        } else {
            dir[0] = -1.0f;
            dir[1] = 0.0f;
        }
    }
    *start = 0.0f;
    s_slideCount++;
}

/* @ 0x4ac660  the rectangle moved along dir while it fades (alpha 0 .. 0.5 from start on: half a screen .. 0) */
void gmrSlideOffset(float *r, float alpha, const float *dir, float angle, float start)
{
    float t;
    (void)angle;
    if (alpha < start)
        t = 0.5f;
    else if (alpha <= 0.5f)
        t = 1e-06f <= fabsf(0.5f - start) ? 0.5f - (alpha - start) * 0.5f / (0.5f - start) : 0.0f;
    else
        t = 0.0f;
    r[0] += t * dir[0];
    r[2] += t * dir[0];
    r[1] += t * dir[1];
    r[3] += t * dir[1];
}

/* @ 0x4ac710  an arrow mark of 14.4 x 13.8 pixels (big: 32 x 32) centred on x, y; right: the mirrored one */
void gmrArrowMark(unsigned color, float x, float y, int enabled, int right, int big)
{
    float r[4], w, h;
    const float *uv;
    if (!s_markTex && !(s_markTex = texFind("enumarrows")))
        return;
    if (!right)
        uv = enabled ? s_uvMark : s_uvMarkOff;
    else
        uv = enabled ? s_uvMarkR : s_uvMarkROff;
    w = PX(big ? 32.0f : 14.4f);
    h = PX(big ? 32.0f : 13.8f) / (float)g_screenH;
    r[0] = x - w / (float)g_screenW * 0.5f;
    r[2] = r[0] + w / (float)g_screenW;
    r[1] = y - h * 0.5f;
    r[3] = r[1] + h;
    r2dSprite(r, s_markTex, color, 4, uv);
}

/* @ 0x4b61a0  the parts: the whole (slid), the title, the arrows (full: the whole height; wide: the mouse areas)
 * and the text between them */
static void enmRects(const GMRENUM *e, GMPADDR *self, float *whole, float *title, float *left, float *right,
                     float *value, int full, int wide)
{
    float r[4], inset, m, y0, y1;
    int uiW, uiH;
    r2dUiLogicalSize(&uiW, &uiH);
    if (uiW <= 0)
        uiW = g_screenW > 0 ? g_screenW : 1;
    if (uiH <= 0)
        uiH = g_screenH > 0 ? g_screenH : 1;
    gmpGetRect(self, r);
    gmrSlideOffset(r, e->alpha, e->slideDir, e->slideAngle, e->slideStart);
    if (whole)
        memcpy(whole, r, sizeof(r));
    if (title) {
        memcpy(title, r, sizeof(r));
        title[2] = (r[2] - r[0]) * e->split + r[0];
    }
    r[0] = (r[2] - r[0]) * e->split + r[0];
    inset = (r[2] - r[0]) * (1.0f - e->valueWidth) * 0.5f;
    r[0] += inset;
    r[2] -= inset;
    m = ((r[3] - r[1]) - PX(32.0f) / (float)uiH) * 0.5f;
    y0 = r[1] + m;
    y1 = r[3] - m;
    if (left) {
        left[0] = r[0];
        left[1] = full ? r[1] : y0;
        left[2] = PX(32.0f) / (float)uiW + r[0];
        left[3] = full ? r[3] : y1;
        if (wide) {
            left[0] -= s_shiftL1;
            left[2] += s_shiftL2;
        }
    }
    if (right) {
        right[0] = r[2] - PX(32.0f) / (float)uiW;
        right[1] = full ? r[1] : y0;
        right[2] = r[2];
        right[3] = full ? r[3] : y1;
        if (wide) {
            right[0] -= s_shiftR1;
            right[2] += s_shiftR2;
        }
    }
    if (value) {
        value[0] = PX(40.0f) / (float)uiW + r[0];
        value[1] = y0;
        value[2] = r[2] - PX(40.0f) / (float)uiW;
        value[3] = y1;
    }
}

/* @ 0x4b63e0  what the mouse is over (only while the widget has the focus) */
static void enmHover(GMRENUM *e, GMPADDR *self)
{
    float l[4], r[4];
    if (!active(self, e) || !(self->flags & GMPA_FOCUSED)) {
        e->hover = 0;
        return;
    }
    enmRects(e, self, NULL, NULL, l, r, NULL, 1, 1);
    if (r2dPointInRect(l, e->mouse))
        e->hover = 1;
    else if (r2dPointInRect(r, e->mouse))
        e->hover = 2;
    else
        e->hover = 3;
}

/* an arrow's step starts the scroll from the shown choice */
static void scrollStart(GMRENUM *e)
{
    if (!e->scrolling && e->cur != -1) {
        e->scrolling = 1;
        e->pos = (float)e->cur;
        if (e->notifyAfter)
            e->pending = 1;
    }
}

static void stepped(GMRENUM *e, GMPADDR *self)
{
    if (!e->notifyAfter)
        gmpGroupSendMsg(gmpGetGroup(self), GMP_NOTIFY, &e->cur, self);
    if (active(self, e))
        gmrPlaySound(2, self->nmb);
}

/* @ 0x4b5fd0 */
static void enmLeft(GMRENUM *e, GMPADDR *self)
{
    if ((!e->wrap && e->cur == 0) || e->count < 2)
        return;
    scrollStart(e);
    e->prev2 = e->prev;
    e->pressL = 1.0f;
    e->prev = e->cur;
    e->cur = e->cur < 1 ? e->count - 1 : e->cur - 1;
    stepped(e, self);
}

/* @ 0x4b60b0 */
static void enmRight(GMRENUM *e, GMPADDR *self)
{
    if ((!e->wrap && e->cur == e->count - 1) || e->count < 2)
        return;
    scrollStart(e);
    e->prev2 = e->prev;
    e->pressR = 1.0f;
    e->prev = e->cur;
    e->cur = e->cur < e->count - 1 ? e->cur + 1 : 0;
    stepped(e, self);
}

/* GMP_TIMER: the fade, the delayed notification, the scroll (the shorter way round), the arrows */
static void enmTimer(GMRENUM *e, GMPADDR *self)
{
    float target, speed, fwd, back, cnt, step;
    if (e->scrolling2 && !e->scrolling1 && !e->scrolling && e->notifyAfter && e->pending)
        gmpGroupSendMsg(gmpGetGroup(self), GMP_NOTIFY, &e->cur, self);
    e->scrolling2 = e->scrolling1;
    e->scrolling1 = e->scrolling;
    if (e->scrolling && e->cur != -1) {
        target = (float)e->cur;
        speed = g_gmp.dt * 5.0f;
        cnt = (float)e->count;
        if (e->pos < target) {
            fwd = target - e->pos;
            back = cnt - target + e->pos;
        } else {
            back = e->pos - target;
            fwd = cnt - e->pos + target;
        }
        if (fabsf(fwd - back) < 1e-06f) {           /* half way round: the way of the step */
            if (e->pos < target)
                back = 2000000.0f;
            else
                fwd = 2000000.0f;
        }
        if (fwd < back) {
            if (fwd < speed)
                e->scrolling = 0;
            else if ((e->pos += speed) >= cnt)
                e->pos -= cnt;
        } else if (back < speed)
            e->scrolling = 0;
        else if ((e->pos -= speed) < 0.0f)
            e->pos += cnt;
    }
    step = g_gmp.dt * 10.0f;
    if (1e-06f < e->pressL && (e->pressL -= step) < 0.0f)
        e->pressL = 0.0f;
    if (1e-06f < e->pressR && (e->pressR -= step) < 0.0f)
        e->pressR = 0.0f;
    step = g_gmp.dt * 20.0f;
    if (e->hover >= 1 && e->hover <= 3) {
        if (e->hoverAnim < 0.999999f && (e->hoverAnim += step) > 0.999999f)
            e->hoverAnim = 1.0f;
    } else if (1e-06f < e->hoverAnim && (e->hoverAnim -= step) < 1e-06f)
        e->hoverAnim = 0.0f;
    enmHover(e, self);
}

/* an item's tint over the widget's colour (alpha kept) */
static unsigned tint(const ENMITEM *it, unsigned color)
{
    unsigned c = it->color, r, g, b;
    if ((c & 0xffffff) == 0xffffff)
        return color;
    r = (unsigned)FTOL((float)((c >> 16) & 0xff) * (float)((color >> 16) & 0xff) * 0.0039215689f) & 0xff;
    g = (unsigned)FTOL((float)((c >> 8) & 0xff) * (float)((color >> 8) & 0xff) * 0.0039215689f) & 0xff;
    b = (unsigned)FTOL((float)(c & 0xff) * (float)(color & 0xff) * 0.0039215689f) & 0xff;
    return (color & 0xff000000u) | r << 16 | g << 8 | b;
}

/* the text flags: centred, or right aligned when it does not fit (and fitting is asked for) */
static unsigned textFlags(const GMRENUM *e, const ENMITEM *it, const float *px)
{
    if (e->fit && px[2] - px[0] <= (float)fontTextWidth(e->font, it->text, 0x100001))
        return 0x120001;
    return 0x110001;
}

/* 0x265: drawn with the dialog */
static void enmDraw(GMRENUM *e, GMPADDR *self)
{
    float whole[4], title[4], l[4], r[4], v[4], px[4], t[4], h, pl, pr, k3, off, frac, w;
    unsigned base, a, color, white, c;
    int i;
    enmRects(e, self, whole, title, l, r, v, 0, 0);
    base = active(self, e) && (self->flags & GMPA_FOCUSED) ? 0xffffff : 0xd0d0d0;
    if (e->alpha < 0.0f)
        a = 0;
    else if (e->alpha > 0.5f)
        a = 255;
    else
        a = (unsigned)FTOL(e->alpha * 510.0f) & 0xff;
    color = base | a << 24;
    white = a << 24 | 0xffffff;
    if (e->title[0]) {
        t[0] = title[0];
        t[1] = title[1] - e->titleRaise;
        t[2] = title[2];
        t[3] = title[3] - e->titleRaise;
        r2dToScreen(t, px);
        fontDrawTextF(e->font, e->title, px, 0x200001, color);
        gmrRule(t, color, 2, 0x400000);
        if (e->mark)
            gmrArrowMark(white, title[0] - PX(16.0f) / (float)g_screenW, (title[3] + title[1]) * 0.5f, active(self, e),
                         0, 0);
    }
    h = sinf(e->hoverAnim * 1.5707964f);
    pl = sinf(e->pressL * 3.1415927f);
    pr = sinf(e->pressR * 3.1415927f);
    k3 = PX(3.0f) / (float)g_screenW;
    t[0] = l[0] - (h + 1.0f) * k3;                  /* the shadows move out, the arrows in and jump */
    t[1] = l[1];
    t[2] = l[2] - (h + 1.0f) * k3;
    t[3] = l[3];
    r2dSprite(t, s_arrows, white, 4, s_uvShadowL);
    off = k3 * h + (PX(4.0f) / (float)g_screenW - PX(8.0f) / (float)g_screenW * pl);
    t[0] = l[0] + off;
    t[2] = l[2] + off;
    r2dSprite(t, s_arrows, white, 4, active(self, e) && (e->wrap || e->cur != 0) ? s_uvLeft : s_uvLeftOff);
    t[0] = r[0] + (h + 1.0f) * k3;
    t[1] = r[1];
    t[2] = r[2] + (h + 1.0f) * k3;
    t[3] = r[3];
    r2dSprite(t, s_arrows, white, 4, s_uvShadowR);
    off = k3 * h + (PX(4.0f) / (float)g_screenW - PX(8.0f) / (float)g_screenW * pr);
    t[0] = r[0] - off;
    t[2] = r[2] - off;
    r2dSprite(t, s_arrows, white, 4,
              active(self, e) && (e->wrap || e->cur != e->count - 1) ? s_uvRight : s_uvRightOff);
    if (e->cur == -1)
        return;
    r2dToScreen(v, px);
    if (!e->scrolling) {
        fontDrawTextShiftF(e->font, e->items[e->cur].text, px, textFlags(e, &e->items[e->cur], px),
                           tint(&e->items[e->cur], color), 0.0f, 0.0f);
        return;
    }
    i = FTOL(e->pos);                               /* the two texts on the way, side by side */
    frac = e->pos - (float)i;
    w = v[2] - v[0];
    c = tint(&e->items[i % e->count], color) & 0xffffff;
    fontDrawTextShiftF(e->font, e->items[i % e->count].text, px, textFlags(e, &e->items[i % e->count], px),
                       c | ((unsigned)FTOL((1.0f - frac) * 255.0f) & 0xff) << 24,
                       -(w * frac * 1.5f * (float)g_screenW), 0.0f);
    i = FTOL(e->pos + 1.0f);
    c = tint(&e->items[i % e->count], color) & 0xffffff;
    fontDrawTextShiftF(e->font, e->items[i % e->count].text, px, textFlags(e, &e->items[i % e->count], px),
                       c | ((unsigned)FTOL(frac * 255.0f) & 0xff) << 24,
                       -((frac - 1.0f) * w * 1.5f * (float)g_screenW), 0.0f);
}

/* @ 0x4b4740  GMR_Enum */
int gmrEnumProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMRENUM *e = (GMRENUM *)user;
    const INPUTMAP *m = (const INPUTMAP *)param;
    int res = 0, v;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    if (msg > 0x70 && msg < 0x78 && e) {            /* mouse messages: the position */
        e->mouse[0] = ((const float *)param)[0];
        e->mouse[1] = ((const float *)param)[1];
        enmHover(e, self);
    }
    switch (msg) {
    case GMP_CREATE:
        if (!(e = (GMRENUM *)memCalloc(1, sizeof(GMRENUM)))) {
            logLevel(0, "ENUM: No memory\n");
            return 0;
        }
        gmpSetUserData(self, e);
        gmpSetRect(self, (const float[4]){0.0f, 0.0f, 1.0f, 1.0f});
        e->prev = e->prev2 = -1;
        e->font = g_fontSmash26;
        e->alpha = 0.5f;
        e->valueWidth = 1.0f;
        e->wrap = 1;
        e->mark = 1;
        e->titleRaise = 0.0066666668f;
        e->items = e->inl;
        e->cap = ENM_MAX;
        gmrSlideInit(&e->slideAngle, e->slideDir, &e->slideStart);
        if (!s_arrows && !(s_arrows = texFind("enumarrows")))
            logLevel(0, "ENUM: Can't find texture 'enumarrows'\n");
        return 1;
    case GMP_DESTROY:
        if (e && e->items != e->inl)
            memFree(e->items);
        memFree(e);
        gmpSetUserData(self, NULL);
        return 1;
    case GMP_TIMER:
        if (e->fade == 1) {
            if ((e->alpha -= g_gmp.dt) < 0.0f) {
                e->alpha = 0.0f;
                e->fade = 0;
            }
            return 1;
        }
        if (e->fade == 2) {
            if ((e->alpha += g_gmp.dt) > 0.5f) {
                e->alpha = 0.5f;
                e->fade = 0;
            }
            return 1;
        }
        enmTimer(e, self);
        return 1;
    case 4:
    case GMP_TIMER_CLASS:
    case GMP_INIT_APP:
    case GMP_TERM_APP:
    case GMP_INIT_MAP:
    case GMP_TERM_MAP:
    case GMP_INIT:
    case GMP_TERM:
    case 0x72:
        return 1;
    case GMP_SET_FOCUS:
        if (active(self, e))
            gmrPlaySound(1, self->nmb);
        return 1;
    case 0x71:                                      /* the mouse came: the focus */
        if (active(self, e))
            gmpGroupSetFocus(gmpGetGroup(self), self);
        return 1;
    case 0x73:                                      /* a click on an arrow */
        if (e->hover == 1)
            enmLeft(e, self);
        else if (e->hover == 2)
            enmRight(e, self);
        return 1;
    case 0x85:                                      /* the settings: the arrows' mouse areas */
        if (setGetInt("enum", "enumShiftX1_L", &v))
            s_shiftL1 = (float)v * 0.00125f;
        if (setGetInt("enum", "enumShiftX2_L", &v))
            s_shiftL2 = (float)v * 0.00125f;
        if (setGetInt("enum", "enumShiftX1_R", &v))
            s_shiftR1 = (float)v * 0.00125f;
        if (setGetInt("enum", "enumShiftX2_R", &v))
            s_shiftR2 = (float)v * 0.00125f;
        return 1;
    case 0x8c:                                      /* the frame's actions: Left, Right */
        if (inpFired(m, INP_LEFT)) {
            enmLeft(e, self);
            return 1;
        }
        if (inpFired(m, INP_RIGHT)) {
            enmRight(e, self);
            return 1;
        }
        return 0;
    case 0x265:
        enmDraw(e, self);
        return 1;
    case 0x267:                                     /* fade and slide in */
    case 0x26f:
        e->hover = 0;
        e->fade = 2;
        e->alpha = 0.0f;
        return 1;
    case 0x268:                                     /* out */
    case 0x270:
        e->hover = 0;
        e->fade = 1;
        e->alpha = 0.5f;
        return 1;
    }
    return 0;
}

/* @ 0x4b5a30  the title (a game string or text, 0: none), the font (NULL: Smash26), the title's share of the
 * width and its arrow mark */
int gmrEnumSetup(GMPADDR *a, UINT_PTR title, FONT *font, float split, int mark)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    if (title)
        strncpy(e->title, crsConvertPtr(title), 0x40);
    e->font = font ? font : g_fontSmash26;
    e->split = split;
    e->mark = mark;
    return 1;
}

/* @ 0x4b5aa0 */
int gmrEnumSetSplit(GMPADDR *a, float split)
{
    GMRENUM *e = enm(a);
    if (!e || split < 0.0f || split > 1.0f)
        return 0;
    e->split = split;
    return 1;
}

/* @ 0x4b59d0 */
int gmrEnumSetFit(GMPADDR *a, int on)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    e->fit = on;
    return 1;
}

/* @ 0x4b5a00 */
int gmrEnumSetWrap(GMPADDR *a, int on)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    e->wrap = on;
    return 1;
}

/* @ 0x4b5af0 */
int gmrEnumSetValueWidth(GMPADDR *a, float w)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    e->valueWidth = w;
    return 1;
}

/* @ 0x4b5fa0 */
int gmrEnumSetNotifyAfter(GMPADDR *a, int on)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    e->notifyAfter = on;
    return 1;
}

/* @ 0x4b5b20 */
int gmrEnumClear(GMPADDR *a)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    e->count = 0;
    e->prev2 = e->prev = -1;
    e->cur = 0;
    return 1;
}

/* (modern) room for one more item: past the original's 80 the items move to a heap block, doubled when full */
static int enmRoom(GMRENUM *e)
{
    ENMITEM *n;
    if (e->count < e->cap)
        return 1;
    if (e->items == e->inl) {
        if (!(n = (ENMITEM *)memCalloc((size_t)e->cap * 2, sizeof(ENMITEM))))
            return 0;
        memcpy(n, e->inl, sizeof(e->inl));
    } else if (!(n = (ENMITEM *)memRealloc(e->items, (size_t)e->cap * 2 * sizeof(ENMITEM))))
        return 0;
    e->items = n;
    e->cap *= 2;
    return 1;
}

/* @ 0x4b5b60  a choice (a game string or text) with its value; its index, -1 when full (modern: grows past 80) */
int gmrEnumAdd(GMPADDR *a, UINT_PTR text, int value)
{
    GMRENUM *e = enm(a);
    ENMITEM *it;
    if (!e || !enmRoom(e))
        return -1;
    it = &e->items[e->count];
    strncpy(it->text, crsConvertPtr(text), 0x3f);
    it->value = value;
    it->color = 0xffffffffu;
    return e->count++;
}

/* @ 0x4b5bd0 */
int gmrEnumSetColor(GMPADDR *a, int index, unsigned color)
{
    GMRENUM *e = enm(a);
    if (!e || index < 0 || index >= e->count)
        return 0;
    e->items[index].color = color;
    return 1;
}

/* @ 0x4b5c10  the index of a text, -1 */
int gmrEnumFind(GMPADDR *a, const char *text)
{
    GMRENUM *e = enm(a);
    int i;
    if (!e || !text)
        return -1;
    for (i = 0; i < e->count; i++)
        if (!_stricmp(e->items[i].text, text))
            return i;
    return -1;
}

static int twoChoices(GMPADDR *a, unsigned first, unsigned second)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    crsGetString(NULL, first, e->items[0].text, 0x40);
    crsGetString(NULL, second, e->items[1].text, 0x40);
    e->items[0].value = 0;
    e->items[1].value = 1;
    e->items[1].color = 0xffffffffu;
    e->items[0].color = 0xffffffffu;
    e->count = 2;
    return 1;
}

/* @ 0x4b5c70  the choices of game strings 0xd / 0xc (values 0, 1) */
int gmrEnumOffOn(GMPADDR *a)
{
    return twoChoices(a, 0xd, 0xc);
}

/* @ 0x4b5cd0  the choices of game strings 0x15 / 0x14 */
int gmrEnumNoYes(GMPADDR *a)
{
    return twoChoices(a, 0x15, 0x14);
}

/* the choice (animate: scroll to it) */
static void choose(GMRENUM *e, int index, int animate)
{
    if (animate && !e->scrolling && e->cur != -1) {
        e->scrolling = 1;
        e->pos = (float)e->cur;
        if (e->notifyAfter)
            e->pending = 0;
    }
    e->prev2 = e->prev;
    e->prev = e->cur;
    e->cur = index;
}

/* @ 0x4b5d30 */
int gmrEnumSelect(GMPADDR *a, int index, int animate)
{
    GMRENUM *e = enm(a);
    if (!e || index < 0 || index >= e->count)
        return 0;
    choose(e, index, animate);
    return 1;
}

/* @ 0x4b5db0  the (last) choice with that value, else the first */
int gmrEnumSelectValue(GMPADDR *a, int value, int animate)
{
    GMRENUM *e = enm(a);
    int i, found = 0;
    if (!e || e->count <= 0)
        return 0;
    for (i = 0; i < e->count; i++)
        if (e->items[i].value == value)
            found = i;
    choose(e, found, animate);
    return 1;
}

/* @ 0x4b5e50 */
int gmrEnumGetIndex(GMPADDR *a)
{
    GMRENUM *e = enm(a);
    return e ? e->cur : -1;
}

/* @ 0x4b5e70  the choice before (the one before that while a notified scroll runs) */
int gmrEnumGetPrev(GMPADDR *a)
{
    GMRENUM *e = enm(a);
    if (!e)
        return -1;
    return e->notifyAfter && e->scrolling ? e->prev2 : e->prev;
}

/* @ 0x4b5eb0 */
int gmrEnumGetValue(GMPADDR *a, int index)
{
    GMRENUM *e = enm(a);
    if (!e || index < 0 || index >= e->count)
        return 0;
    return e->items[index].value;
}

/* @ 0x4b5ee0 */
int gmrEnumCount(GMPADDR *a)
{
    GMRENUM *e = enm(a);
    return e ? e->count : 0;
}

/* @ 0x4b5f00  the slide: 0 none, else to the right (flag 0x10000: to the left, turned) */
int gmrEnumSetSlide(GMPADDR *a, unsigned flags)
{
    GMRENUM *e = enm(a);
    if (!e)
        return 0;
    if (!flags) {
        e->slideDir[0] = e->slideDir[1] = 0.0f;
        e->slideAngle = 0.0f;
    } else if (flags & 0x10000) {
        e->slideDir[0] = -1.0f;
        e->slideDir[1] = 0.0f;
        e->slideAngle = 180.0f;
    } else {
        e->slideDir[0] = 1.0f;
        e->slideDir[1] = 0.0f;
        e->slideAngle = 0.0f;
    }
    return 1;
}
