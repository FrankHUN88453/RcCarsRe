/* Interface widgets of the menus: the button `&BTN` (GMR_Button, 0x4aa3f0 - 0x4ac540) and the header `&HDR`
 * (GMR_Header, 0x4b64b0 - 0x4b6900). Both slide in on the dialogs' message 0x267 and out on 0x268 and draw on
 * GMP_RENDER_ITEM. A button sits on a pedestal (`ButtonPodl_right_<slot + 1>`), takes its look from the
 * `ButtonsTextures` atlas (or `RadioButtonsTextures`, `Button_back`, `Button_race`) and moves along the
 * `Button*Spline` curves when it gets / loses the focus or is pressed. The interface sounds are gmrPlaySound's
 * (0x4ddcf0, gmr.c). */
#include <math.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "rhw.h"
#include "font.h"
#include "gamefont.h"
#include "splfile.h"
#include "gmrwidget.h"
#include "gminput.h"
#include "gmr.h"

/* button animations (+0xa0) */
#define BA_FOCUS    1               /* getting the focus */
#define BA_UNFOCUS  2
#define BA_ENTER    4               /* pressed */
#define BA_BLINK    0x10

typedef struct GMRBUTTON {          /* 0xd4 bytes in the original */
    FONT *font;                     /* +0x00 */
    char text[0x80];                /* +0x04 */
    int kind;                       /* +0x84 2: a "back" button (keys 0xc) */
    int race;                       /* +0x88 the big race button look (Button_race) */
    int alt;                        /* +0x8c the second row of looks */
    int radio;                      /* +0x90 a radio button (RadioButtonsTextures) */
    unsigned flags;                 /* +0x94 1 shown, 2 disabled */
    float animTime;                 /* +0x98 */
    int animBack;                   /* +0x9c the animation runs back */
    unsigned anim;                  /* +0xa0 BA_* */
    int pressed;                    /* +0xa4 */
    float blinkTime;                /* +0xa8 */
    float focusTime;                /* +0xac */
    int mouseX, mouseY;             /* +0xb0 */
    int appear;                     /* +0xb8 1 / 3 sliding out, 2 / 4 sliding in */
    float appearTime;               /* +0xbc */
    int slot;                       /* +0xc0 position (pedestal, slide timing), 8: the back button */
    int index;                      /* +0xc4 */
    int light;                      /* +0xc8 race look: light stage (4, 0, 4, ...) */
    float lightTime;                /* +0xcc */
    int lightSide;                  /* +0xd0 */
} GMRBUTTON;

static TEXTURE *s_btnTex;           /* 0x149e428 ButtonsTextures */
static TEXTURE *s_radioTex;         /* 0x149e42c RadioButtonsTextures */
static TEXTURE *s_raceTex;          /* 0x149e3f0 Button_race */
static TEXTURE *s_backTex;          /* 0x149e3f8 Button_back */
static TEXTURE *s_flareTex;         /* 0x149e430 Flar_1 */
static TEXTURE *s_podl[9];          /* 0x149e404 ButtonPodl_right_1 .. 9 */
static SPLENTRY *s_splBeg;          /* 0x149e3ec ButtonBegSpline */
static SPLENTRY *s_splFoc;          /* 0x149e434 */
static SPLENTRY *s_splUnfoc;        /* 0x149e438 */
static SPLENTRY *s_splEnter;        /* 0x149e43c */
static SPLENTRY *s_splBlick;        /* 0x149e400 */
static SPLENTRY *s_splBlickAlpha;   /* 0x149e3f4 */
static float s_focusShift;          /* 0x149e464 -(0.1 x ButtonFocSpline(1)) */

/* uv rectangles (0x56cd80 ...) */
static const float s_uvNormal[] = {0.0f, 0.0f, 1.0f, 0.1254902f, 0.0f, 0.1254902f, 1.0f, 0.2509804f,
                                   0.0f, 0.7490196f, 1.0f, 0.8745098f, 0.0f, 0.3764706f, 1.0f, 0.5019608f,
                                   0.0f, 0.5019608f, 1.0f, 0.627451f, 0.0f, 0.8784314f, 1.0f, 1.0f};
static const float s_uvRadio[] = {0.0f, 0.0078125f, 1.0f, 0.2578125f, 0.0f, 0.2578125f, 1.0f, 0.5078125f,
                                  0.0f, 0.5078125f, 1.0f, 0.7578125f};
static const float s_uvRace[] = {0.1190476f, 0.00390625f, 0.8333333f, 0.125f, 0.1190476f, 0.12890625f,
                                 0.8333333f, 0.25f, 0.1190476f, 0.25390625f, 0.8333333f, 0.375f,
                                 0.1190476f, 0.37890625f, 0.8333333f, 0.5f, 0.1190476f, 0.50390625f,
                                 0.8333333f, 0.625f};
static const float s_uvBack[] = {0.0078125f, 0.0078125f, 0.54296875f, 0.2578125f, 0.0078125f, 0.2578125f,
                                 0.54296875f, 0.5078125f, 0.0078125f, 0.5078125f, 0.54296875f, 0.7578125f};
static const float s_podlRect[4] = {0.68f, 0.0f, 1.0f, 0.06333333f};   /* 0x56ceb0, y relative */
static const float s_podlUV[4] = {0.0f, 0.203125f, 1.0f, 0.796875f};    /* 0x56cec0 */
static const float s_blickRect[4] = {0.0f, 0.0f, 0.03f, 0.03f};         /* 0x56cea0 */
static const float s_fullUV[4] = {0.0f, 0.0f, 1.0f, 1.0f};              /* 0x56ce90 */
static const float s_lightTimes[2] = {0.5f, 0.5f};                      /* 0x56cef4 */

static float dt(void)
{
    return g_gmp.dt;
}

static GMRBUTTON *button(GMPADDR *a)
{
    if (!a || a->id != GMR_BTN)
        return NULL;
    return (GMRBUTTON *)a->user;
}

static int isAddr(const GMPADDR *a)
{
    return a && a->magic == GMP_MAGIC;
}

static float splAt(SPLENTRY *e, float t)
{
    return splEval(e ? e->spline : NULL, t, NULL);
}

/* @ 0x4aab00  GMP_CREATE: the user data and the shared textures and splines */
static int btnCreate(GMPADDR *self)
{
    GMRBUTTON *b;
    const char *missing = NULL, *what = NULL;
    char name[0x40];
    int i;
    b = (GMRBUTTON *)memCalloc(1, sizeof(GMRBUTTON));
    if (!b) {
        logLevel(0, "BUTTON: No memory\n");
        return 0;
    }
    gmpSetUserData(self, b);
    b->font = g_fontSmash26;
    b->anim = 0;
    b->light = 4;
    gmpSetRect(self, s_fullUV);            /* 0x564830 {0, 0, 1, 1} */
    gmpSetColor(self, 0xffffffffu);
#define TEX(var, nm) if (!var && !(var = texFind(nm))) { missing = nm; what = "texture"; goto fail; }
#define SPL(var, nm, must) if (!var && !(var = splFind(nm)) && must) { missing = nm; what = "spline"; goto fail; }
    TEX(s_btnTex, "ButtonsTextures");
    TEX(s_radioTex, "RadioButtonsTextures");
    TEX(s_raceTex, "Button_race");
    TEX(s_backTex, "Button_back");
    TEX(s_flareTex, "Flar_1");
    SPL(s_splBeg, "ButtonBegSpline", 1);
    SPL(s_splFoc, "ButtonFocSpline", 0);
    SPL(s_splUnfoc, "ButtonUnFocSpline", 0);
    SPL(s_splEnter, "ButtonEnterSpline", 0);
    SPL(s_splBlick, "ButtonBlickSpline", 1);
    SPL(s_splBlickAlpha, "ButtonBlickAlphaSpline", 1);
#undef TEX
#undef SPL
    for (i = 0; i < 9; i++) {
        _snprintf(name, sizeof(name), "ButtonPodl_right_%i", i + 1);
        name[sizeof(name) - 1] = 0;
        s_podl[i] = texFind(name);
        if (!s_podl[i]) {
            logLevel(0, "BUTTON: Texture %s is not found\n", name);
            return 0;
        }
    }
    b->focusTime = 0.0f;
    if (!s_splFoc || !s_splUnfoc || !s_splEnter) {
        logLevel(0, "BUTTON: Can't find spline\n");
        return 0;
    }
    s_focusShift = -(splAt(s_splFoc, 1.0f) * -0.1f);
    return 1;
fail:
    logLevel(0, "[BUTTON] can't find %s: %s\n", what, missing);
    return 0;
}

/* @ 0x4ac200  the button's uv rectangle in its texture */
static const float *btnUV(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    int i = 0;
    if (!b)
        return NULL;
    if (b->race) {
        if (!isAddr(a) || !(a->flags & GMPA_SELECTABLE))
            return &s_uvRace[0];
        i = 2;
        if (b->light < 4)
            i = 4;
        if ((a->flags & GMPA_FOCUSED) && b->focusTime > 0.0f)
            i = 10 - i;
        return &s_uvRace[i * 2];
    }
    if (b->slot == 8) {
        if (isAddr(a)) {
            if ((a->flags & GMPA_FOCUSED) && b->focusTime > 0.0f)
                return (b->anim & BA_ENTER) ? &s_uvBack[0] : &s_uvBack[4];
            if (a->flags & GMPA_SELECTABLE)
                return &s_uvBack[4];
        }
        return &s_uvBack[8];
    }
    if (b->radio) {
        if (!(b->flags & 2)) {
            if (!isAddr(a) || !(a->flags & GMPA_SELECTABLE))
                return &s_uvRadio[8];
            if (!(b->anim & BA_ENTER))
                return &s_uvRadio[0];
        }
        return &s_uvRadio[4];
    }
    if (isAddr(a) && (a->flags & GMPA_FOCUSED) && b->focusTime > 0.0f)
        i = (b->anim & BA_ENTER) ? 0 : 2;
    else if (isAddr(a) && (a->flags & GMPA_SELECTABLE))
        i = 0;
    else
        i = 4;
    if (b->alt)
        i += 6;
    return &s_uvNormal[i * 2];
}

/* @ 0x4ac4e0 */
static TEXTURE *btnTexture(GMPADDR *a)
{
    GMRBUTTON *b = a ? (GMRBUTTON *)a->user : NULL;
    if (!b)
        return NULL;
    if (b->race)
        return s_raceTex;
    if (b->radio)
        return s_radioTex;
    return b->slot != 8 ? s_btnTex : s_backTex;
}

/* @ 0x4ac3e0  a button shorter than the physical screen edge: its last texel column is stretched to it.
 * On a fitted 4:3 canvas the physical right edge is at x = 1 + the pillarbox inset, not x = 1. */
static void btnTail(GMPADDR *a, const float *r)
{
    GMRBUTTON *b = button(a);
    float rect[4], uv[4], edge = 1.0f + r2dUiEdgeFractionX();
    const float *src;
    if (!b || !r || !(r[2] < edge - 1e-6f))
        return;
    rect[0] = r[2];
    rect[2] = edge;
    if (b->slot == 8) {
        rect[1] = r[1] + 0.008333334f;
        rect[3] = r[3] - 0.005f;
    } else {
        rect[1] = r[1] + 0.006666667f;
        rect[3] = r[3] - 0.0033333334f;
    }
    src = btnUV(a);
    uv[0] = src[2];
    uv[1] = src[1];
    uv[2] = src[2];
    uv[3] = src[3];
    r2dSprite(rect, btnTexture(a), 0xffffffffu, 4, uv);
}

/* @ 0x4ac0b0  the text: the race look centred, the others at the right edge */
static void btnText(GMPADDR *a, const float *r, float transitionDx)
{
    GMRBUTTON *b = button(a);
    float rect[4], px[4];
    unsigned color;
    if (!b || !r)
        return;
    if (!(b->flags & 2)) {
        color = 0xd0d0d0;
        if (isAddr(a) && (a->flags & GMPA_SELECTABLE) && (a->flags & GMPA_FOCUSED))
            color = 0xffffff;
    } else
        color = 0xffffff;
    memcpy(rect, r, sizeof(rect));
    if (b->race) {
        rect[0] += transitionDx - 0.025f;
        rect[2] += transitionDx;
        r2dToScreen(rect, px);
        fontDrawTextF(b->font, b->text, px, FONT_PROP | FONT_HCENTER | FONT_VCENTER, 0xffffffffu);
        return;
    }
    /* All right-rail labels, including the RadioButtonsTextures tabs used by Options,
     * Garage and multiplayer pages, share Quit's physical right edge. Do not retain the
     * original 4:3 text coordinate for radio tabs: that places their labels inside the
     * pillarbox region on wide screens. Preserve a button's own horizontal slide while
     * it enters or leaves the screen. */
    if (b->slot >= 0 && b->slot < 8) {
        float edge = 1.0f + r2dUiEdgeFractionX();
        /* Keep the normal/focus text position stable. During a screen transition only, add
         * the slide component; the focus offset is deliberately excluded because the label
         * did not follow the hover/focus face offset before the transition began. */
        rect[2] = edge - 0.005f * r2dUiScaleX() + transitionDx;
    } else if (b->slot == 8) {
        rect[2] = r[2] - 0.005f * r2dUiScaleX() + transitionDx;
    } else {
        rect[2] = 0.995f + transitionDx;
    }
    r2dToScreen(rect, px);
    if (b->slot == 8)
        px[1] += 1.0f;
    fontDrawTextF(b->font, b->text, px, FONT_PROP | FONT_RIGHT | FONT_VCENTER, color | 0xff000000u);
}

/* the pedestal at the right edge, centred on the button */
static void btnPodl(GMRBUTTON *b, const float *r, float dx)
{
    float rect[4], mid = (r[3] + r[1]) * 0.5f - 0.029166667f;
    {
        float edge = r2dUiEdgeFractionX(), sx = r2dUiScaleX();
        /* The Quit/Back button (slot 8) uses the same stretched right-edge pedestal as the red
         * menu buttons. Its face keeps its own width; only the grey backing extends left to the
         * virtual edge selected by UiEdgeAspect. */
        rect[0] = s_podlRect[0] * sx + dx - edge;
        rect[2] = s_podlRect[2] * sx + dx - edge;
        rect[1] = s_podlRect[1] + mid;
        rect[3] = s_podlRect[3] + mid;
    }
    r2dSprite(rect, s_podl[b->slot >= 0 && b->slot < 9 ? b->slot : 0], 0xffffffffu, 4, s_podlUV);
}

/* the button face moved by dx; r becomes the moved rectangle */
static void btnFace(GMPADDR *a, GMRBUTTON *b, float *r, float dx)
{
    float face[4];
    face[0] = r[0] + dx;
    face[2] = r[2] + dx;
    if (b->slot == 8) {
        face[1] = r[1] + 0.008333334f;
        face[3] = r[3] - 0.005f;
    } else {
        face[1] = r[1] + 0.006666667f;
        face[3] = r[3] - 0.0033333334f;
    }
    r[0] = face[0];
    r[2] = face[2];
    r2dSprite(face, btnTexture(a), 0xffffffffu, 4, btnUV(a));
    btnTail(a, r);
}

/* @ 0x4abe60  at rest */
static void btnDrawNormal(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    float r[4], dx = 0.0f;
    if (!b || b->appear)
        return;
    gmpGetRect(a, r);
    if (b->race) {
        r2dSprite(r, btnTexture(a), 0xffffffffu, 4, btnUV(a));
    } else {
        btnPodl(b, r, 0.0f);
        if ((b->flags & 2) || (isAddr(a) && (a->flags & GMPA_FOCUSED) && b->focusTime > 0.0f))
            dx = splAt(s_splFoc, 1.0f) * -0.1f;
        btnFace(a, b, r, dx);
    }
    gmpGetRect(a, r);
    btnText(a, r, 0.0f);
}

/* the slide of 0x4ab4e0: 0.4 (1 + slot % 8 / 4) at the start, to 0 over the slot's time */
static float slide(GMRBUTTON *b, float t)
{
    int m = b->slot % 8;
    float s = (2.0f - (float)m * 0.125f) * t, w = ((float)m * 0.25f + 1.0f) * 0.4f;
    if (s < 0.0f)
        return w;
    if (s <= 0.5f)
        return -w * s + -w * s + w;
    return 0.0f;
}

/* @ 0x4ab4e0  sliding in or out */
static void btnDrawAppear(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    float r[4], podl, face, textDx;
    if (!b || !b->appear)
        return;
    gmpGetRect(a, r);
    podl = (b->appear != 4 && b->appear != 3) ? slide(b, 2.0f * b->appearTime) : 0.0f;
    if (b->appear == 1 || b->appear == 3) {
        b->appearTime -= dt();
        if (b->appearTime < 0.0f) {
            b->appear = 0;
            b->flags &= ~1u;
        }
    } else if (b->appear == 2 || b->appear == 4) {
        b->appearTime += dt();
        if (b->appearTime > 0.5f)
            b->appear = 0;
    } else
        return;
    face = 1.0f;
    textDx = face;
    if (podl < 1e-06f) {
        face = slide(b, b->appearTime);
        textDx = face;                 /* retain the slide motion, not the following focus correction */
        if (fabsf(face) < 1e-06f && (b->appear == 2 || b->appear == 4))
            b->appear = 0;
        if (((b->anim & BA_ENTER) && b->appear == 1) || (b->flags & 2) ||
            (isAddr(a) && (a->flags & GMPA_FOCUSED)))
            face -= s_focusShift;
    }
    if (!b->race) {
        btnPodl(b, r, podl);
        btnFace(a, b, r, face);
    } else {
        float f = face < 0.0f ? 0.0f : face;
        r[0] -= f;
        r[2] -= f;
        r2dSprite(r, btnTexture(a), 0xffffffffu, 4, btnUV(a));
        textDx = -f;                  /* centre the label on the same clamped shift as the green face */
    }
    gmpGetRect(a, r);                 /* btnFace may move the local rectangle; btnText uses the base rectangle */
    btnText(a, r, textDx);
}

/* @ 0x4aba00  getting / losing the focus, pressed */
static void btnDrawAnim(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    float r[4], t, dx = 0.0f, blick = 0.0f, alpha = 0.0f;
    if (!b || !(b->anim & 7))
        return;
    gmpGetRect(a, r);
    t = b->animTime * 1.6666666f;
    if (b->anim & BA_FOCUS) {
        float v;
        dx = splAt(s_splFoc, t) * -0.1f;
        blick = splAt(s_splBlick, t) * 0.2f;
        v = splAt(s_splBlickAlpha, t);
        if (v < 0.0f)
            alpha = 255.0f;
        else if (v > 1.0f)
            alpha = 0.0f;
        else
            alpha = 255.0f - v * 255.0f;
    } else if (b->anim & BA_UNFOCUS)
        dx = splAt(s_splUnfoc, t) * -0.1f;
    else if (isAddr(a) && (a->flags & GMPA_FOCUSED))
        dx = splAt(s_splFoc, t) * -0.1f;
    btnPodl(b, r, 0.0f);
    btnFace(a, b, r, dx);
    if (!b->animBack && (b->anim & BA_FOCUS)) {
        float f[4], y0;
        gmpGetRect(a, r);
        y0 = r[1];
        if (!b->race) {
            f[0] = s_blickRect[0] + r[0] + blick;
            f[2] = s_blickRect[2] + r[0] + blick;
        } else {
            float x = (r[2] - blick) - (s_blickRect[2] - s_blickRect[0]);
            f[0] = x + s_blickRect[0];
            f[2] = x + s_blickRect[2];
        }
        f[1] = s_blickRect[1] + y0;
        f[3] = s_blickRect[3] + y0;
        r2dSprite(f, s_flareTex, (unsigned)(int)alpha * 0x1000000u + 0xffffffu, 2, s_fullUV);
    }
    gmpGetRect(a, r);
    btnText(a, r, 0.0f);
}

/* @ 0x4ab470 */
static void btnDraw(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    if (!b || !(b->flags & 1))
        return;
    if (b->appear)
        btnDrawAppear(a);
    else if ((b->anim & 7) && !b->race)
        btnDrawAnim(a);
    else
        btnDrawNormal(a);
}

static void startAnim(GMRBUTTON *b, unsigned anim, float time)
{
    b->animBack = 0;
    b->animTime = time;
    b->anim = (b->anim & ~7u) | anim;
}

/* the animation ended: the pressed button tells its group (GMP_NOTIFY) */
static void notifyPressed(GMPADDR *a, GMRBUTTON *b)
{
    if (b->pressed) {
        GMPGROUP *g = gmpGetGroup(a);
        b->pressed = 0;
        gmpGroupUnbusy(g);
        gmpGroupSendMsg(g, GMP_NOTIFY, NULL, a);
    }
}

/* @ 0x4aafe0  forwards */
static void btnAnimForward(GMPADDR *a, GMRBUTTON *b)
{
    float t = b->animTime + dt();
    b->animTime = t;
    if (0.6f < t) {
        unsigned was = b->anim;
        b->animBack = 0;
        b->anim = was & ~7u;
        b->animTime = 0.0f;
        if (was & BA_FOCUS) {
            if (b->pressed)
                startAnim(b, BA_ENTER, 0.4f);
            else if (isAddr(a) && (a->flags & GMPA_FOCUSED))
                b->focusTime = 0.6f;
            else
                startAnim(b, BA_UNFOCUS, 0.0f);
        } else if (was & BA_UNFOCUS) {
            if (b->focusTime > 0.0f)
                startAnim(b, BA_FOCUS, 0.0f);
        } else
            notifyPressed(a, b);
    }
    /* 0.2 s into the focus animation: the focus sound (not the race look) */
    if (0.2f <= b->animTime && b->animTime - dt() < 0.2f && !(b->flags & 2) && (b->anim & BA_FOCUS) && !b->race)
        gmrPlaySound(0, a ? a->nmb : 0);
}

/* @ 0x4ab180  backwards */
static void btnAnimBack(GMPADDR *a, GMRBUTTON *b)
{
    float t = b->animTime - dt();
    unsigned was;
    b->animTime = t;
    if (!(t < 0.0f))
        return;
    was = b->anim;
    b->animBack = 0;
    b->anim = was & ~7u;
    b->animTime = 0.0f;
    notifyPressed(a, b);
    if (was & BA_FOCUS) {
        if (isAddr(a) && (a->flags & GMPA_FOCUSED))
            startAnim(b, BA_FOCUS, 0.0f);
    } else if (was & BA_UNFOCUS) {
        if (!isAddr(a) || !(a->flags & GMPA_FOCUSED))
            startAnim(b, BA_UNFOCUS, 0.0f);
        else
            b->focusTime = 0.6f;
    }
}

/* the press: the enter animation, the group busy until it ends (0x4aa941) */
static int btnPress(GMPADDR *a, GMRBUTTON *b)
{
    if (b->flags & 2)
        return 1;
    logLevel(6, "button 0x%x pressed\n", a ? a->nmb : 0);
    if (!b->race)                               /* the race button's own sound is its screen's */
        gmrPlaySound(3, a ? a->nmb : 0);
    b->pressed = 1;
    if (!(b->anim & 7))
        startAnim(b, BA_ENTER, 0.4f);
    gmpGroupBusy(gmpGetGroup(a));
    return 1;
}

/* @ 0x4aa3f0  GMR_Button */
int gmrButtonProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMRBUTTON *b = (GMRBUTTON *)user;
    int res = 0, *p = (int *)param;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    if (msg > 0x70 && msg < 0x78 && b) {        /* mouse messages: the position */
        b->mouseX = p[0];
        b->mouseY = p[1];
    }
    switch (msg) {
    case GMP_CREATE:
        return btnCreate(self);
    case GMP_DESTROY:
        memFree(b);
        gmpSetUserData(self, NULL);
        return 1;
    case GMP_TIMER: {
        float r[4];
        if (b->anim & 7) {
            if (!b->animBack)
                btnAnimForward(self, b);
            else
                btnAnimBack(self, b);
        }
        gmpGetRect(self, r);
        if (isAddr(self) && (self->flags & GMPA_FOCUSED) && !b->appear) {
            if (b->focusTime <= 0.0f && 0.0f < dt() + b->focusTime && !(b->anim & 7))
                startAnim(b, BA_FOCUS, 0.0f);
            b->focusTime = dt() + b->focusTime;
        }
        if (b->race && isAddr(self) && (self->flags & GMPA_SELECTABLE)) {
            float lt = dt() + b->lightTime;
            b->lightTime = lt;
            if (b->light == 4) {
                if (s_lightTimes[b->lightSide] < lt) {
                    b->light = 0;
                    b->lightTime = 0.0f;
                    b->lightSide = 1 - b->lightSide;
                }
            } else if (0.5f < lt) {
                b->light = b->light ? b->light - 1 : 4;
                b->lightTime = 0.0f;
            }
        }
        if (b->anim & BA_BLINK) {               /* 0.1 s under the mouse: the race button's sound */
            if (0.1f < b->blinkTime && b->blinkTime - dt() < 0.1f && b->race)
                gmrPlaySound(4, self ? self->nmb : 0);
            b->blinkTime = dt() + b->blinkTime;
        }
        return 1;
    }
    case 4:
    case 9:
    case 10:
    case 0xc:
        return 1;
    case GMP_GOT_GROUP_FOCUS:
        if (isAddr(self) && (self->flags & GMPA_SELECTABLE) && !(b->flags & 2)) {
            b->focusTime = 0.0f;
            if ((b->anim & BA_UNFOCUS) && b->animTime < 0.3f)
                b->animBack = 1;
        }
        return 1;
    case GMP_LOST_GROUP_FOCUS:
        if (isAddr(self) && (self->flags & GMPA_SELECTABLE) && !(b->flags & 2)) {
            if (0.0f < b->focusTime && !(b->anim & 7))
                startAnim(b, BA_UNFOCUS, 0.0f);
            if ((b->anim & BA_FOCUS) && b->animTime < 0.3f)
                b->animBack = 1;
            b->focusTime = 0.0f;
        }
        return 1;
    case GMP_RENDER_ITEM:
        if (b->flags & 1)
            btnDraw(self);
        return 1;
    case GMP_TIMER_CLASS:
    case GMP_INIT_APP:
    case GMP_TERM_APP:
    case GMP_INIT_MAP:
    case GMP_TERM_MAP:
    case GMP_INIT:
    case GMP_TERM:
        return 1;
    case 0x71:                                  /* mouse down: blink, focus */
        if (!isAddr(self) || !(self->flags & GMPA_SELECTABLE))
            return 1;
        b->blinkTime = 0.0f;
        b->anim |= BA_BLINK;
        if (!(self->flags & GMPA_FOCUSED))
            gmpGroupSetFocus(gmpGetGroup(self), self);
        return 1;
    case 0x72:                                  /* mouse up */
        if (!isAddr(self) || !(self->flags & GMPA_SELECTABLE))
            return 1;
        b->anim &= ~BA_BLINK;
        b->blinkTime = 0.0f;
        if (b->race)
            gmrPlaySound(-1, self->nmb);
        return 1;
    case 0x73:                                  /* click */
        if (!isAddr(self) || !(self->flags & GMPA_SELECTABLE))
            return 1;
        return btnPress(self, b);
    case 0x7b:                                  /* which key presses it: 0xb ok, 0xc back */
        if ((p[0] == 0xb && b->kind == 1) || (p[0] == 0xc && b->kind == 2))
            return 1;
        return 0;
    case 0x8c:                                  /* the frame's actions: Enter presses, Esc a back button */
        if (!inpFired((const INPUTMAP *)param, INP_ENTER) &&
            (!inpFired((const INPUTMAP *)param, INP_ESC) || b->kind != 2))
            return 0;
        return btnPress(self, b);
    case 0x267:                                 /* slide in (param: 1 = the race way) */
        if (!p || !p[0])
            b->appear = 2;
        else if (p[0] == 1)
            b->appear = 4;
        else
            return 0;
        b->appearTime = 0.0f;
        b->flags |= 1;
        b->animBack = 0;
        b->animTime = 0.0f;
        b->anim &= ~7u;
        return 1;
    case 0x268:                                 /* slide out */
        if (!p || !p[0])
            b->appear = 1;
        else if (p[0] == 1)
            b->appear = 3;
        else
            return 0;
        b->appearTime = 0.5f;
        b->animBack = 0;
        b->animTime = 0.0f;
        b->anim &= ~7u;
        return 1;
    }
    return 0;
}

/* @ 0x4ab2b0  font (NULL: Smash26), the race look, the second look row, radio, slot */
int gmrButtonSetStyle(GMPADDR *a, FONT *font, int race, int alt, int radio, int slot)
{
    GMRBUTTON *b = button(a);
    if (!b)
        return 0;
    b->font = font ? font : g_fontSmash26;
    b->slot = slot;
    b->race = race;
    b->radio = radio;
    b->alt = alt;
    return 1;
}

/* @ 0x4ab3d0 */
int gmrButtonSetText(GMPADDR *a, UINT_PTR text)
{
    GMRBUTTON *b = button(a);
    if (!b)
        return 0;
    strncpy(b->text, crsConvertPtr(text), 0x80);
    return 1;
}

/* @ 0x4ab410  index; back: answers the back key */
int gmrButtonSetIndex(GMPADDR *a, int index, int back)
{
    GMRBUTTON *b = button(a);
    if (!b)
        return 0;
    b->index = index;
    if (back)
        b->kind = 2;
    return 1;
}

/* rebuild only (HapticsMenu, src\modern\gamepad.c): the button answers the back key */
int gmrButtonIsBack(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    return b && b->kind == 2;
}

/* @ 0x4ab450 */
int gmrButtonGetIndex(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    return b ? b->index : 0;
}

/* @ 0x4ab310 */
int gmrButtonDisable(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    if (!b)
        return 0;
    b->flags |= 2;
    if (isAddr(a))
        a->flags &= ~GMPA_SELECTABLE;
    return 1;
}

/* @ 0x4ab350  a disabled radio button (the chosen tab) free again */
int gmrButtonEnable(GMPADDR *a)
{
    GMRBUTTON *b = button(a);
    if (!b)
        return 0;
    if (b->radio && (b->flags & 2)) {
        b->animBack = 0;
        b->anim = (b->anim & ~5u) | BA_UNFOCUS;
        b->animTime = 0.0f;
        b->flags &= ~2u;
        if (isAddr(a))
            a->flags |= GMPA_SELECTABLE;
        b->focusTime = 0.0f;
    }
    return 1;
}

/* ---- GMR_Header ---- */

typedef struct GMRHEADER {          /* 0x48 bytes */
    char text[0x40];                /* +0x00 */
    int appear;                     /* +0x40 1 sliding out, 2 sliding in */
    float time;                     /* +0x44 */
} GMRHEADER;

static TEXTURE *s_headerTex;        /* 0x149eb84 HeaderSkin */
static const float s_hdrUV[3][4] = {{0.0f, 0.0f, 1.0f, 0.25f},          /* 0x56de50 the text plate, moving */
                                    {0.0f, 0.25f, 1.0f, 0.5f},          /* 0x56de60 at rest */
                                    {0.0f, 0.5f, 1.0f, 0.75f}};         /* 0x56de70 the backing */

/* w (1 - 2 s) for s in [0, 0.5], w before, 0 after */
static float hdrSlide(float w, float s)
{
    if (s < 0.0f)
        return w;
    if (s > 0.5f)
        return 0.0f;
    return -w * s + -w * s + w;
}

/* @ 0x4b64b0  GMR_Header */
int gmrHeaderProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMRHEADER *h = (GMRHEADER *)user;
    float r[4], a[4], bk[4], px[4], w, s, back, plate;
    (void)from;
    (void)param;
    switch (msg) {
    case GMP_CREATE:
        h = (GMRHEADER *)memCalloc(1, sizeof(GMRHEADER));
        if (!h) {
            logLevel(0, "HEADER: No memory\n");
            return 0;
        }
        gmpSetUserData(self, h);
        s_headerTex = texFind("HeaderSkin");
        if (!s_headerTex) {
            logLevel(0, "[HEADER] Can't find texture HeaderSkin\n");
            return 0;
        }
        return 1;
    case GMP_DESTROY:
        memFree(h);
        return 1;
    case 4:
    case 9:
    case 0xc:
        return 1;
    case GMP_RENDER_ITEM:
        gmpGetRect(self, r);
        if (h->appear == 1) {
            h->time -= g_gmp.dt;
            if (h->time < 0.0f)
                return 1;
        } else if (h->appear == 2) {
            h->time += g_gmp.dt;
            if (0.5f < h->time)
                h->appear = 0;
        }
        w = r[2] - r[0];
        s = h->time * 3.0f + (h->appear == 1 ? -0.5f : 0.0f);
        back = hdrSlide(w, s);
        plate = 1.0f;
        if (h->appear == 1)
            plate = hdrSlide(w, h->time * 1.5f - 0.25f);
        else if (back < 1e-06f)
            plate = hdrSlide(w, h->time * 1.5f);
        a[0] = r[0] - back, a[1] = r[1], a[2] = r[2] - back, a[3] = r[3];
        r2dSprite(a, s_headerTex, 0xffffffffu, 4, s_hdrUV[2]);
        bk[0] = r[0] - plate, bk[1] = r[1], bk[2] = r[2] - plate, bk[3] = r[3];
        r2dSprite(bk, s_headerTex, 0xffffffffu, 4, fabsf(plate) >= 1e-06f ? s_hdrUV[0] : s_hdrUV[1]);
        bk[2] -= 0.06875f * r2dUiScaleX();
        r2dToScreen(bk, px);
        fontDrawTextF(g_fontSmash26, h->text, px, FONT_PROP | FONT_RIGHT | FONT_VCENTER, 0xffffffffu);
        return 1;
    case 0x267:
        h->appear = 2;
        h->time = 0.0f;
        return 1;
    case 0x268:
        h->appear = 1;
        h->time = 0.5f;
        return 1;
    case GMP_TIMER_CLASS:
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* @ 0x4b68c0 */
int gmrHeaderSetText(GMPADDR *a, UINT_PTR text)
{
    GMRHEADER *h;
    if (!a || a->id != GMR_HDR || !text)
        return 0;
    h = (GMRHEADER *)a->user;
    strncpy(h->text, crsConvertPtr(text), 0x3f);
    h->text[0x3f] = 0;
    return 1;
}
