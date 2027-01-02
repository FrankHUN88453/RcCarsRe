/* The static text widget `&STT` (GMR_Static, 0x4bb420 - 0x4bbd80, the parts the message box uses) and the menus'
 * message box (0x4cb930 - 0x4cc6f0: the screen procedure 0x4cb9c0, its widgets 0x4cc1a0 and the button class
 * `&MBB` GMR_MsgBoxButton 0x4cbe20). The box dims the screen, draws the `messagebox` frame (378 x 146 pixels, its
 * end pieces a fixed share of the screen width), a centred text and one or two buttons, and tells the screen that
 * opened it the answer with message 0x266 (the given id when the first button was chosen). */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "rhw.h"
#include "font.h"
#include "gamefont.h"
#include "gminput.h"
#include "gmrwidget.h"
#include "gmrdlg.h"
#include "gmr.h"
#include "modern.h"
#include "gamepad.h"
#include "racelogic.h"

/* ---- GMR_Static ---- */

typedef struct GMRSTATIC {          /* 0xa40 bytes in the original */
    FONT *font;                     /* +0x000 */
    unsigned textFlags;             /* +0x004 FONT_* */
    char text[0x100];               /* +0x008 */
    unsigned style;                 /* +0x51c 1 / 2 cross-fade, 4 arrow, 0x10 frame */
    char oldText[0x100];            /* +0x520 the text before the last change */
    int lines;                      /* +0xa24 the text is a list of lines */
    int fading;                     /* +0xa2c cross-fading to the new text */
    float fadeTime;                 /* +0xa30 */
    int blink;                      /* +0xa34 1 hidden, 2 shown */
    float blinkTime;                /* +0xa38 */
    float blinkPeriod;              /* +0xa28 */
    GMPADDR *link;                  /* +0xa3c the widget whose focus lights the text */
    int lineLeft;                   /* +0x50c rules beside the text (0x4bb9f0): left (0x10000), */
    int lineRight;                  /* +0x510 right (0x40000), */
    int lineTop;                    /* +0x514 above (0x100000) */
    int lineBottom;                 /* +0x518 and below (0x400000) */
} GMRSTATIC;

/* @ 0x4ac7f0  a rule of `width` pixel lines along the top (0x100000) or the bottom (0x400000) of a rectangle in
 * screen fractions, with a black shadow one pixel to the right and below. The left and right ones (0x10000,
 * 0x40000) take uninitialised coordinates in the original and are not drawn here. */
int gmrRule(const float *r, unsigned color, int width, unsigned side)
{
    float a[2], b[2];
    int n = width - 1;
    if (!r && width > 0)
        return 0;
    if (!((fabsf(r[2]) + 1.0f) * 1e-6f <= fabsf(r[0] - r[2]) && (fabsf(r[3]) + 1.0f) * 1e-6f <= fabsf(r[1] - r[3])))
        return 1;
    if (side == 0x100000) {
        a[0] = r[0], a[1] = r[1], b[0] = r[2], b[1] = r[1];
    } else if (side == 0x400000) {
        a[0] = r[0], a[1] = r[3], b[0] = r[2], b[1] = r[3];
    } else {
        return 0;
    }
    for (; width > 0; width--) {
        r2dLine(a, b, color);
        a[1] += 1.0f / (float)g_screenH;
        b[1] += 1.0f / (float)g_screenH;
    }
    a[0] += 1.0f / (float)g_screenW;
    b[0] += 1.0f / (float)g_screenW;
    r2dLine(a, b, color & 0xff000000u);
    b[0] -= 1.0f / (float)g_screenW;
    a[1] = b[1] - (float)n / (float)g_screenH;
    a[0] = b[0];
    r2dLine(a, b, color & 0xff000000u);
    return 1;
}

static GMRSTATIC *stat(GMPADDR *a)
{
    return a && a->id == GMR_STT ? (GMRSTATIC *)a->user : NULL;
}

/* @ 0x4bb420  GMR_Static (the icons and the multi-line lists are not rebuilt) */
int gmrStaticProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMRSTATIC *s = (GMRSTATIC *)user;
    float r[4], px[4];
    unsigned color;
    int res = 0;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        s = (GMRSTATIC *)memCalloc(1, sizeof(GMRSTATIC));
        if (!s) {
            logLevel(0, "STATIC: No memory\n");
            return 0;
        }
        s->font = g_fontSmash26;
        gmpSetUserData(self, s);
        gmpSetRect(self, (const float[4]){0.0f, 0.0f, 1.0f, 1.0f});
        gmpSetColor(self, 0xffffff);
        self->flags |= GMPA_DISABLED;
        s->textFlags = 1;
        s->lines = 0;
        s->link = NULL;
        return 1;
    case GMP_DESTROY:
        memFree(s);
        gmpSetUserData(self, NULL);
        return 1;
    case GMP_TIMER:
        if (s->fading && (s->fadeTime -= g_gmp.dt) < 0.0f) {
            s->fading = 0;
            s->fadeTime = 0.0f;
        }
        if (gmpGetGroup(self) == gmpGetTopScreen()) {
            if (s->blink && (s->blinkTime -= g_gmp.dt) < 0.0f) {
                if (s->blink == 1)
                    s->blink = 2;
                else if (s->blink == 2)
                    s->blink = 1;
                else
                    return 0;
                s->blinkTime = s->blinkPeriod;
            }
            if (s->link) {
                unsigned focused = s->link->magic == GMP_MAGIC ? s->link->flags & GMPA_FOCUSED : 0;
                gmpSetColor(self, (gmpGetColor(self) & 0xff000000u) | (focused ? 0xffffffu : 0xd0d0d0u));
                return 1;
            }
        }
        return 1;
    case 4:
    case 0xc:
    case GMP_TIMER_CLASS:
        return 1;
    case 0x265:                     /* drawn with the dialog's 0x265 */
        if (s->style & 0x10) {      /* a panel frame (`messagebox`) instead of the text */
            gmpGetRect(self, r);
            gmrPanelFrame(r, 0, gmpGetColor(self), 4);
            return 1;
        }
        if (s->blink == 1)
            return 1;
        gmpGetRect(self, r);
        color = gmpGetColor(self);
        r2dToScreen(r, px);
        fontDrawTextF(s->font, s->text, px, s->textFlags, color);
        r[1] -= 0.00333333f;        /* two pixels of 600 above the text */
        if (s->lineTop)
            gmrRule(r, color, 2, 0x100000);
        if (s->lineLeft)
            gmrRule(r, color, 2, 0x10000);
        if (s->lineRight)
            gmrRule(r, color, 2, 0x40000);
        if (s->lineBottom)
            gmrRule(r, color, 2, 0x400000);
        return 1;
    case 0x267:
    case 0x26f:
        if (gmpGetColor(self))
            gmpAnimColor(self, 3, 0, 0xff, 0.5f, 0, 1);
        return 1;
    case 0x268:
    case 0x270:
        if (gmpGetColor(self))
            gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0, 1);
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* @ 0x4ad0e0  a screen's name at the top left, underlined */
void gmrDrawTitle(UINT_PTR text)
{
    static const float r[4] = {0.025f, 0.03333334f, 0.375f, 0.075f};
    float px[4];
    r2dToScreen(r, px);
    fontDrawTextF(g_fontSmash26, crsConvertPtr(text), px, 1, 0xffffffffu);
    gmrRule(r, 0xffffffffu, 2, 0x400000);
}

/* @ 0x4bb9f0  a rule beside the text on or off */
int gmrStaticSetLine(GMPADDR *a, unsigned side, int on)
{
    GMRSTATIC *s = stat(a);
    if (!s)
        return 0;
    switch (side) {
    case 0x10000:
        s->lineLeft = on;
        return 1;
    case 0x40000:
        s->lineRight = on;
        return 1;
    case 0x100000:
        s->lineTop = on;
        return 1;
    case 0x400000:
        s->lineBottom = on;
        return 1;
    }
    return 0;
}

/* @ 0x4bba70  the text blinks: shown and hidden for `period` seconds each (period <= 0: steady) */
int gmrStaticSetBlink(GMPADDR *a, float period)
{
    GMRSTATIC *s = stat(a);
    if (!s)
        return 0;
    if (period <= 0.0f) {
        s->blink = 0;
        s->blinkPeriod = 0.0f;
        s->blinkTime = 0.0f;
        return 1;
    }
    s->blink = 2;
    s->blinkPeriod = period;
    s->blinkTime = period;
    return 1;
}

/* @ 0x4bb980  font (NULL: the system font), text flags, colour (the alpha stays), style */
int gmrStaticSetStyle(GMPADDR *a, FONT *font, unsigned textFlags, unsigned color, unsigned style)
{
    GMRSTATIC *s = stat(a);
    if (!s)
        return 0;
    s->font = font ? font : g_sysFont;
    s->textFlags = textFlags;
    s->style = style;
    gmpSetColor(a, (gmpGetColor(a) & 0xff000000u) | (color & 0xffffff));
    return 1;
}

/* @ 0x4bb8c0  the text: a game string id or a format, with its arguments; a visible text cross-fades */
int gmrStaticSetText(GMPADDR *a, UINT_PTR text, ...)
{
    GMRSTATIC *s = stat(a);
    va_list ap;
    if (!s)
        return 0;
    memcpy(s->oldText, s->text, sizeof(s->oldText));
    va_start(ap, text);
    _vsnprintf(s->text, sizeof(s->text), crsConvertPtr(text), ap);
    va_end(ap);
    s->text[sizeof(s->text) - 1] = 0;
    s->lines = 0;
    if ((gmpGetColor(a) & 0xff000000u) == 0xff000000u) {
        s->fading = 1;
        s->fadeTime = 0.4f;
    }
    return 1;
}

/* ---- the message box ---- */

typedef struct MSGBOX {             /* 0x20 bytes */
    UINT_PTR text, yes, no;         /* +0x00 game strings */
    int yesId;                      /* +0x0c sent back with 0x266 when the first button was chosen */
    GMPGROUP *owner;                /* +0x10 the screen that asked */
    int state;                      /* +0x14 1 opening, 2 closing, 0 open */
    float time;                     /* +0x18 */
    int yesChosen;                  /* +0x1c */
    int hidden;                     /* (modern: not drawn, gmrMessageBoxHidden) */
    int *result;                    /* optional deferred answer for a script */
} MSGBOX;

typedef struct MSGBUTTON {          /* 0x28 bytes */
    char text[0x20];
    int yes;                        /* +0x20 the answer it gives */
    int hover;                      /* +0x24 */
} MSGBUTTON;

static TEXTURE *s_boxTex;           /* 0x14a4c0c messagebox */
static GMPGROUP *s_openBox;         /* (modern: the box last opened, while open; gmrMessageBoxTopIs) */
static int s_hideNext;              /* (modern: the next box is not drawn, gmrMessageBoxHidden) */

/* uv rectangles of the messagebox texture: the frame (left end, right end mirrored, middle), the buttons (yes,
 * yes focused, no, no focused) */
static const float s_boxUV[3][4] = {{0.0f, 0.0f, 0.49f, 1.0f}, {0.49f, 0.0f, 0.0f, 1.0f}, {0.48f, 0.0f, 0.49f, 1.0f}};
static const float s_btnUV[4][4] = {{0.51f, 0.0f, 0.99f, 0.25f}, {0.51f, 0.25f, 0.99f, 0.5f},
                                    {0.51f, 0.5f, 0.99f, 0.75f}, {0.51f, 0.75f, 0.99f, 1.0f}};
static const float s_full[4] = {0.0f, 0.0f, 1.0f, 1.0f};

/* @ 0x4cc160 */
static int boxButtonSet(GMPADDR *a, UINT_PTR text, int yes)
{
    MSGBUTTON *b;
    if (!a || a->id != GMR_MBB)
        return 0;
    b = (MSGBUTTON *)a->user;
    strncpy(b->text, crsConvertPtr(text), 0x1d);
    b->yes = yes;
    return 1;
}

/* @ 0x4cc160  (for the other screens that use the message box's buttons: the race results 0x4c5090) */
int gmrMsgButtonSet(GMPADDR *a, UINT_PTR text, int yes)
{
    return boxButtonSet(a, text, yes);
}

/* @ 0x4cc3d0  the button, stretched from its two halves (or three parts when wider than the picture) */
static void boxButtonDraw(GMPADDR *a)
{
    MSGBUTTON *b = (MSGBUTTON *)a->user;
    const float *uv;
    float r[4], px[4], parts[3][4], uvs[3][4], w, pw;
    unsigned textColor = 0xffafafaf, alpha, color;
    int look = b->yes ? 0 : 2, i, n, tw;
    gmpGetRect(a, r);
    if (a->flags & GMPA_FOCUSED) {
        look++;
        textColor = 0xffffffff;
    } else if (!(a->flags & GMPA_SELECTABLE))
        textColor = 0xff9f9f9f;
    alpha = gmpGetColor(a) & 0xff000000u;
    tw = fontTextWidth(g_fontSmash20, b->text, 0x110001);
    r2dToScreen(r, px);
    uv = s_btnUV[look];
    w = r[2] - r[0];
    pw = (r[3] - r[1]) * 3.030303f;
    color = alpha | ((a->flags & GMPA_SELECTABLE) ? 0xffffffu : 0x9f9f9fu);
    for (i = 0; i < 3; i++)
        memcpy(uvs[i], uv, sizeof(uvs[i]));
    if (w <= pw) {
        float half = w * 0.5f;
        parts[0][0] = r[0], parts[0][1] = r[1], parts[0][2] = half + r[0], parts[0][3] = r[3];
        parts[1][0] = r[2] - half, parts[1][1] = r[1], parts[1][2] = r[2], parts[1][3] = r[3];
        uvs[0][2] = fabsf(pw) >= 1e-06f ? half * (uv[2] - uv[0]) / pw + uv[0] : 0.0f;
        uvs[1][0] = fabsf(pw) >= 1e-06f ? half * (uv[0] - uv[2]) / pw + uv[2] : 0.0f;
        n = 2;
    } else {
        float mid = (uv[2] + uv[0]) * 0.5f;
        parts[0][0] = r[0], parts[0][1] = r[1], parts[0][2] = pw * 0.5f + r[0], parts[0][3] = r[3];
        parts[1][0] = parts[0][2], parts[1][1] = r[1], parts[1][2] = r[2] - pw * 0.5f, parts[1][3] = r[3];
        parts[2][0] = parts[1][2], parts[2][1] = r[1], parts[2][2] = r[2], parts[2][3] = r[3];
        uvs[0][2] = uvs[1][0] = uvs[1][2] = uvs[2][0] = mid;
        n = 3;
    }
    for (i = 0; i < n; i++)
        r2dSprite(parts[i], s_boxTex, color, 4, uvs[i]);
    if (px[2] - px[0] < (float)tw + (float)tw)
        r[0] = (parts[0][2] - parts[0][0]) * 0.33333334f + r[0];
    r[1] += 0.0033333334f;
    r2dToScreen(r, px);
    fontDrawTextF(g_fontSmash20, b->text, px, 0x110001, (textColor & 0xffffff) | alpha);
}

/* @ 0x4cbe20  GMR_MsgBoxButton */
int gmrMsgButtonProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    MSGBUTTON *b = (MSGBUTTON *)user;
    switch (msg) {
    case GMP_CREATE:
        b = (MSGBUTTON *)memCalloc(1, sizeof(MSGBUTTON));
        gmpSetUserData(self, b);
        gmpSetColor(self, 0xffffffffu);
        if (!s_boxTex)
            s_boxTex = texFind("messagebox");
        return 1;
    case GMP_DESTROY:
        memFree(b);
        return 1;
    case 4:
    case 0xc:
        return 1;
    case GMP_SET_FOCUS:
        if (self->flags & GMPA_SELECTABLE)
            gmrPlaySound(0, self->nmb);
        return 1;
    case GMP_RENDER_ITEM:
        boxButtonDraw(self);
        return 1;
    case 0x71:
        if (self->flags & GMPA_SELECTABLE) {
            b->hover = 1;
            gmpGroupSetFocus(gmpGetGroup(self), self);
        }
        return 1;
    case 0x72:
        if (self->flags & GMPA_SELECTABLE)
            b->hover = 0;
        return 1;
    case 0x73:
        if (self->flags & GMPA_SELECTABLE) {
            gmpGroupSetFocus(gmpGetGroup(self), self);
            gmpGroupSendMsg(gmpGetGroup(self), GMP_NOTIFY, &b->yes, self);
            gmrPlaySound(3, self->nmb);
            gmpAnimColor(from, 3, 0xff, 0, 0.5f, 0, 1);
        }
        return 1;
    case 0x8c:
        if (inpFired((const INPUTMAP *)param, INP_ENTER)) {
            gmrPlaySound(3, self->nmb);
            gmpGroupSendMsg(gmpGetGroup(self), GMP_NOTIFY, &b->yes, self);
            return 1;
        }
        return 0;
    case 0x267:
    case 0x26f:
        gmpAnimColor(self, 3, 0, 0xff, 0.5f, 0, 1);
        return 1;
    case 0x268:
    case 0x270:
        gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0, 1);
        return 1;
    case GMP_TIMER_CLASS:
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* modern: the box's pixel sizes times UiScale (1 = the original) */
static float uiPx(float v)
{
    return v * g_modern.uiScale;
}

/* the frame's end pieces: 0.16 of the screen width in the original (designed for 640, they overlap above about
 * 2360 pixels); modern (UiScale auto or other than 1): 0.16 of 640, scaled */
static float endWidth(void)
{
    return modernUiOriginal() ? (float)g_screenW * 0.16f : uiPx(102.4f);
}

/* Convert pixel rectangles from the fitted UI canvas to its normalized widget coordinates. The box is created
 * outside GMP_RENDER, when g_screenW/H still describe the physical target rather than the fitted canvas. */
static void boxRectToUi(const float *r, float *f, int w, int h)
{
    f[0] = r[0] / (float)w;
    f[1] = r[1] / (float)h;
    f[2] = r[2] / (float)w;
    f[3] = r[3] / (float)h;
}

/* @ 0x4cc1a0  the text and the buttons in the middle of the screen (in pixels: 378 x 146) */
static int boxInit(GMPGROUP *g, const MSGBOX *init)
{
    float cy, cx, r[4], f[4];
    int uiW, uiH;
    GMPADDR *a;
    MSGBOX *m;
    r2dUiLogicalSize(&uiW, &uiH);
    if (uiW <= 0 || uiH <= 0)
        return 0;
    cy = ((float)uiH - uiPx(146.0f)) * 0.5f + uiPx(146.0f);
    cx = ((float)uiW - uiPx(378.0f)) * 0.5f;
    a = gmpGroupCreateMember(g, GMR_STT, 0x8fc, 6);
    if (!a)
        return 0;
    r[0] = cx, r[1] = cy - uiPx(146.0f), r[2] = cx + uiPx(378.0f), r[3] = cy - uiPx(64.0f);
    boxRectToUi(r, f, uiW, uiH);
    gmpSetRect(a, f);
    gmrStaticSetStyle(a, g_fontSmash20, 0x110001, 0xffffffffu, 0);
    if (init->result)
        gmrStaticSetText(a, (UINT_PTR)"%s", (const char *)init->text);
    else
        gmrStaticSetText(a, init->text);
    r[3] = cy - uiPx(28.0f);
    r[1] = r[3] - uiPx(36.0f);
    a = gmpGroupCreateMember(g, GMR_MBB, 0x8fd, 0x2006);
    if (!a)
        return 0;
    r[0] = init->no ? cx + uiPx(42.0f) : ((float)uiW - uiPx(135.0f)) * 0.5f;
    r[2] = r[0] + uiPx(135.0f);
    boxRectToUi(r, f, uiW, uiH);
    gmpSetRect(a, f);
    boxButtonSet(a, init->yes, 1);
    if (init->no) {
        a = gmpGroupCreateMember(g, GMR_MBB, 0x8fe, 0x2006);
        if (!a)
            return 0;
        r[2] = (cx + uiPx(378.0f)) - uiPx(42.0f);
        r[0] = r[2] - uiPx(135.0f);
        boxRectToUi(r, f, uiW, uiH);
        gmpSetRect(a, f);
        boxButtonSet(a, init->no, 0);
    }
    m = (MSGBOX *)memCalloc(1, sizeof(MSGBOX));
    if (!m)
        return 0;
    *m = *init;
    m->state = 1;
    m->time = 0.0f;
    g->user = m;
    s_openBox = g;
    return 1;
}

static void boxClose(MSGBOX *m, int yes)
{
    padMenuAct(yes ? 1 : 2);        /* (modern HapticsMenu) */
    if (yes)
        m->yesChosen = 1;
    m->state = 2;
    m->time = 0.2f;
}

/* @ 0x4cb9c0  the box's screen procedure; the rest goes to the engine dialog procedure */
static int boxProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMPGROUP *g = (GMPGROUP *)user;
    MSGBOX *m = g ? (MSGBOX *)g->user : NULL;
    float r[4], a;
    if (!m && msg != GMP_INIT_DIALOG)
        return gmrEngineDialogProc(msg, from, param, g, self);
    switch (msg) {
    case 0x8c:
        if (m && m->hidden && inpFired((const INPUTMAP *)param, INP_ESC))
            return 1;               /* (modern, 2026-12-10, the user: no Esc while the network start waits) */
        if (inpFired((const INPUTMAP *)param, INP_ESC)) {     /* Esc: the second answer (the first if alone) */
            boxClose(m, !m->no);
            return 1;
        }
        break;
    case GMP_INIT_DIALOG:
        if (!boxInit(g, (const MSGBOX *)param))
            return 0;
        if (!((const MSGBOX *)param)->hidden)
            gmsiSetMode(1);
        gmpGroupBroadcast(g, 0x26f, NULL, 0, self);
        return 1;
    case GMP_TERM_DIALOG:
        if (g && m) {
            if (m->result && !*m->result)
                *m->result = -2;
            memFree(m);
            g->user = NULL;
        }
        if (s_openBox == g)
            s_openBox = NULL;
        break;
    case GMP_RENDER:
        if (m->state == 1) {
            m->time += g_gmp.dt;
            if (0.2f <= m->time)
                m->state = 0;
        } else if (m->state == 2 && (m->time -= g_gmp.dt) < 0.0f) {
            int id = m->yesId, yes = m->yesChosen;
            GMPGROUP *owner = m->owner;
            if (m->result)
                *m->result = yes ? 1 : -1;
            gmpPopScreen(g, 1, 1, 1);
            if (owner)
                gmpGroupSendMsg(owner, 0x266, yes ? &id : NULL, NULL);
            return 1;
        }
        if (m->hidden)              /* (modern: nothing drawn, its members neither) */
            return 1;
        a = 0.2f < m->time ? 127.0f : m->time * 635.0f;
        r2dRect(s_full, (unsigned)(int)a << 24 | 0x20, 4);
        if (m->state)
            return 1;
        r[0] = ((float)g_screenW - uiPx(378.0f)) * 0.5f;
        r[2] = endWidth() + r[0];
        r[1] = ((float)g_screenH - uiPx(146.0f)) * 0.5f;
        r[3] = r[1] + uiPx(146.0f);
        r2dSpritePixels(r, s_boxTex, 0xffffffffu, 4, s_boxUV[0]);
        r[2] = r[0] + uiPx(378.0f);
        r[0] = r[2] - endWidth();
        r2dSpritePixels(r, s_boxTex, 0xffffffffu, 4, s_boxUV[1]);
        r[2] = r[0];
        r[0] = endWidth() + ((float)g_screenW - uiPx(378.0f)) * 0.5f;
        r2dSpritePixels(r, s_boxTex, 0xffffffffu, 4, s_boxUV[2]);
        gmpGroupBroadcast(g, 0x265, NULL, 0, g->addr);
        break;
    case GMP_NOTIFY:                /* a button: param the answer */
        if (m->hidden)              /* (modern: its unseen button gives no answer either, Enter / a click) */
            return 1;
        boxClose(m, param && *(const int *)param);
        gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0x26b, 1);
        return 1;
    case 0x267:
    case 0x26f:
        gmpAnimColor(self, 3, 0, 0xff, 0.5f, 0, 1);
        break;
    case 0x26b:
        gmpPopScreen(g, 1, 1, 1);
        break;
    }
    return gmrEngineDialogProc(msg, from, param, g, self);
}

void gmrMessageBoxHidden(void)
{
    s_hideNext = 1;
}

int gmrMessageBoxTopIs(UINT_PTR text)
{
    const MSGBOX *m = s_openBox ? (const MSGBOX *)s_openBox->user : NULL;
    return m && m->text == text && s_openBox == gmpGetTopScreen();
}

static GMPGROUP *showBox(GMPGROUP *g, UINT_PTR text, UINT_PTR yes, UINT_PTR no, int yesId, int *result)
{
    MSGBOX init;
    memset(&init, 0, sizeof(init));
    init.text = text;
    init.yes = yes;
    init.no = no;
    init.yesId = yesId;
    init.owner = g;
    init.result = result;
    init.hidden = s_hideNext;
    s_hideNext = 0;
    s_boxTex = texFind("messagebox");
    if (!init.hidden) {
        gmsiSetMode(1);
        gmrPlaySound(no ? 6 : 7, 0x8fc);        /* a question, or an error with one button */
    }
    return gmpPushScreen(boxProc, &init, GMPS_IDLE);
}

/* @ 0x4cb930  a message box over the screen g: text, first button (answer id), second button (none: 0) */
int gmrMessageBox(GMPGROUP *g, UINT_PTR text, UINT_PTR yes, UINT_PTR no, int yesId)
{
    return showBox(g, text, yes, no, yesId, NULL) != NULL;
}

GMPGROUP *gmrMessageBoxResult(const char *text, const char *yes, const char *no, int *result)
{
    *result = 0;
    return showBox(NULL, (UINT_PTR)text, yes ? (UINT_PTR)yes : 0x2710, (UINT_PTR)no, 0, result);
}
