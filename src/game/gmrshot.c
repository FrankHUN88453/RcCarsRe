/* GMR_ShotList (`&SHS`, 0x4b90e0 - 0x4ba0c0): a list of pictures of which one, the current, is shown large in the
 * widget's rectangle, cross-fading from the one before; two strips beside it (left and right rectangles) show the
 * neighbours as thumbnails, sliding by one place when the current one changes. The main menu shows the tracks'
 * shots with it, the player cards the player's face. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "tex.h"
#include "rhw.h"
#include "gmrwidget.h"

#define SHOT_MAX 100

typedef struct SHOTITEM {           /* 0x78 bytes */
    unsigned flags;                 /* +0x00 1: the textures are the list's own (made from pictures) */
    char smallName[0x30];           /* +0x04 */
    TEXTURE *thumb;                  /* +0x34 the thumbnail (NULL: the large picture) */
    char largeName[0x30];           /* +0x38 */
    TEXTURE *large;                 /* +0x68 */
    int value;                      /* +0x6c */
    unsigned color;                 /* +0x70 0xffffff */
    float fade;                     /* +0x74 how much of the large picture shows, 0 .. 1 */
} SHOTITEM;

typedef struct GMRSHOTS {           /* 0x2f44 bytes in the original (+ the modern items / cap) */
    int count;                      /* +0x0000 */
    int cur;                        /* +0x0004 -1: none */
    SHOTITEM inl[SHOT_MAX];         /* +0x0008 the original's items (100) */
    int extTex;                     /* +0x2ee8 the textures are not the list's to unload */
    int noClip;                     /* +0x2eec thumbnails not cut at the strips' inner edges */
    int hideMain;                   /* +0x2ef0 the large picture hidden (something else is shown there) */
    float mainAlpha;                /* +0x2ef4 1 */
    float fadeLen;                  /* +0x2ef8 0.3 s cross-fade of the large pictures */
    float left[4];                  /* +0x2efc the strips */
    float right[4];                 /* +0x2f0c */
    float thumbW;                   /* +0x2f1c a thumbnail's width */
    float space;                    /* +0x2f20 between the thumbnails */
    float uv[4];                    /* +0x2f24 */
    int scrollDir;                  /* +0x2f34 1 forward, -1 back */
    float scroll;                   /* +0x2f38 0.17 s .. 0 */
    int fadeState;                  /* +0x2f3c 1 fading out, 2 fading in */
    float fadeTime;                 /* +0x2f40 0 .. 0.5 */
    SHOTITEM *items;                /* (modern) the items: inl, or a larger heap block past SHOT_MAX (a mod's
                                     * tracks on the Quick race page; the original stops at 100) */
    int cap;                        /* (modern) items' room */
} GMRSHOTS;

#define SCROLL_TIME 0.17f
#define SCROLL_RATE 5.882353f       /* 1 / 0.17 */

static int s_texCount;              /* 0x149ebd0 */

static GMRSHOTS *shots(GMPADDR *a)
{
    return a && a->id == GMR_SHS ? (GMRSHOTS *)a->user : NULL;
}

static unsigned alphaColor(float a, unsigned rgb)
{
    return ((unsigned)(int)a & 0xff) << 24 | rgb;
}

/* the thumbnails of a strip: the right one from its left edge rightwards, the left one from its right edge
 * leftwards; the first (sliding) picture has its own alpha */
static void drawRight(GMRSHOTS *s, int i, float x0, unsigned first, unsigned other)
{
    const float *R = s->right;
    float dst[4], uv[4];
    unsigned color = first;
    i += s->count * 4;
    for (;;) {
        float x1 = x0 + s->thumbW;
        SHOTITEM *it = &s->items[i % s->count];
        TEXTURE *t = it->thumb ? it->thumb : it->large;
        if (t && R[0] < x1) {
            dst[0] = x0, dst[1] = R[1], dst[2] = x1, dst[3] = R[3];
            memcpy(uv, s->uv, sizeof(uv));
            if (!s->noClip && x0 < R[0]) {
                dst[0] = R[0];
                uv[0] = (R[0] - x0) * (uv[2] - uv[0]) / s->thumbW + uv[0];
            }
            r2dSprite(dst, t, color, 4, uv);
        }
        x0 = x1 + s->space;
        if (R[2] <= x0)
            break;
        i++;
        color = other;
    }
}

static void drawLeft(GMRSHOTS *s, int i, float x1, unsigned first, unsigned other)
{
    const float *L = s->left;
    float dst[4], uv[4];
    unsigned color = first;
    i += s->count * 4;
    for (;;) {
        float x0 = x1 - s->thumbW;
        SHOTITEM *it = &s->items[i % s->count];
        TEXTURE *t = it->thumb ? it->thumb : it->large;
        if (t && x0 < L[2]) {
            dst[0] = x0, dst[1] = L[1], dst[2] = x1, dst[3] = L[3];
            memcpy(uv, s->uv, sizeof(uv));
            if (!s->noClip && L[2] < x1) {
                dst[2] = L[2];
                uv[2] = uv[2] - (x1 - L[2]) * (uv[2] - uv[0]) / s->thumbW;
            }
            r2dSprite(dst, t, color, 4, uv);
        }
        x1 = x0 - s->space;
        if (x1 <= L[0])
            break;
        i--;
        color = other;
    }
}

static void render(GMRSHOTS *s, GMPADDR *self)
{
    float a, r[4], k;
    unsigned other, first;
    int i;
    if (s->count < 1)
        return;
    /* the widget's fade: 0 .. 0.5 s to 0 .. 255 */
    if (s->fadeTime < 0.0f)
        a = 0.0f;
    else if (s->fadeTime > 0.5f)
        a = 255.0f;
    else
        a = s->fadeTime * 510.0f;
    other = alphaColor(a, 0xffffff);
    if (fabsf(s->thumbW) >= 1e-6f && s->cur != -1) {
        int sliding = s->scrollDir && s->scroll > 0.0f;
        float step = s->space + s->thumbW, t = s->scroll * SCROLL_RATE;
        /* right strip */
        if (!sliding) {
            i = s->cur + 1;
            drawRight(s, i, s->right[0], other, other);
        } else if (s->scrollDir == 1) {
            k = 1.0f - t;
            drawRight(s, s->cur, s->right[0] - step * k, alphaColor((1.0f - k) * a, 0xffffff), other);
        } else {
            drawRight(s, s->cur + 1, s->right[0] - step * t, alphaColor((1.0f - t) * a, 0xffffff), other);
        }
        /* left strip */
        if (!sliding) {
            drawLeft(s, s->cur - 1, s->left[2], other, other);
        } else if (s->scrollDir == 1) {
            drawLeft(s, s->cur - 1, s->left[2] + step * t, alphaColor((1.0f - t) * a, 0xffffff), other);
        } else {
            k = 1.0f - t;
            drawLeft(s, s->cur, s->left[2] + step * k, alphaColor((1.0f - k) * a, 0xffffff), other);
        }
    }
    /* the large picture, over the ones still fading out */
    gmpGetRect(self, r);
    if (s->cur == -1 || s->hideMain)
        return;
    if (fabsf(1.0f - s->items[s->cur].fade) < 1e-6f) {
        first = alphaColor(a * s->mainAlpha, s->items[s->cur].color);
    } else {
        for (i = 0; i < s->count; i++) {
            SHOTITEM *it = &s->items[i];
            if (i != s->cur && fabsf(it->fade) >= 1e-6f)
                r2dSprite(r, it->large, alphaColor(s->mainAlpha * it->fade * a, it->color), 4, s->uv);
        }
        first = alphaColor(s->mainAlpha * s->items[s->cur].fade * a, s->items[s->cur].color);
    }
    r2dSprite(r, s->items[s->cur].large, first, 4, s->uv);
}

static void timer(GMRSHOTS *s)
{
    SHOTITEM *cur;
    int i;
    if (s->fadeState == 1) {
        s->fadeTime -= g_gmp.dt;
        if (s->fadeTime < 0.0f) {
            s->fadeTime = 0.0f;
            s->fadeState = 0;
        }
        return;
    }
    if (s->fadeState == 2) {
        s->fadeTime += g_gmp.dt;
        if (s->fadeTime > 0.5f) {
            s->fadeTime = 0.5f;
            s->fadeState = 0;
        }
        return;
    }
    /* the current picture fades in over fadeLen, the others out (the original reads item -1 when there is no
     * current one) */
    cur = s->cur >= 0 ? &s->items[s->cur] : NULL;
    if (cur && fabsf(1.0f - cur->fade) >= 1e-6f) {
        float d = g_gmp.dt / s->fadeLen;
        if (s->fadeLen <= 1e-6f) {
            cur->fade = 1.0f;
        } else {
            cur->fade += d;
            if (cur->fade > 1.0f)
                cur->fade = 1.0f;
        }
        if (cur->fade < 0.999999f) {
            for (i = 0; i < s->count; i++)
                if (i != s->cur && s->items[i].fade >= 1e-6f && (s->items[i].fade -= d) < 1e-6f)
                    s->items[i].fade = 0.0f;
        } else {
            for (i = 0; i < s->count; i++)
                if (i != s->cur)
                    s->items[i].fade = 0.0f;
        }
    }
    if (s->scrollDir) {
        if (s->scroll > 0.0f)
            s->scroll -= g_gmp.dt;
        if (s->scroll <= 0.0f) {
            s->scroll = 0.0f;
            s->scrollDir = 0;
        }
    }
}

/* @ 0x4b90e0 */
int gmrShotListProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMRSHOTS *s = (GMRSHOTS *)user;
    int res = 0;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        s = (GMRSHOTS *)memCalloc(1, sizeof(GMRSHOTS));
        if (!s) {
            logLevel(0, "SHOTLIST: No memory\n");
            return 0;
        }
        gmpSetUserData(self, s);
        gmpSetRect(self, (const float[4]){0.0f, 0.0f, 1.0f, 1.0f});
        s->cur = 0;
        s->fadeState = 0;
        s->fadeTime = 0.5f;
        s->uv[0] = s->uv[1] = 0.0f;
        s->uv[2] = s->uv[3] = 1.0f;
        if (self && self->magic == GMP_MAGIC)
            self->flags |= GMPA_DISABLED;
        s->mainAlpha = 1.0f;
        s->extTex = 0;
        s->noClip = 1;
        s->hideMain = 0;
        s->fadeLen = 0.3f;
        s->items = s->inl;
        s->cap = SHOT_MAX;
        return 1;
    case GMP_DESTROY:
        gmrShotListClear(self);
        if (s && s->items != s->inl)
            memFree(s->items);
        memFree(s);
        gmpSetUserData(self, NULL);
        return 1;
    case GMP_TIMER:
        timer(s);
        return 1;
    case 4:
    case GMP_TIMER_CLASS:
    case 0x72:
    case 0x73:
    case 0x8c:
        return 1;
    case 0x71:                      /* a click on the focused list: the group's focus to it */
        if (self && self->magic == GMP_MAGIC && (self->flags & GMPA_FOCUSED))
            gmpGroupSetFocus(gmpGetGroup(self), self);
        return 1;
    case 0x265:
        render(s, self);
        return 1;
    case 0x267:
    case 0x26f:
        s->fadeState = 2;
        s->fadeTime = 0.0f;
        return 1;
    case 0x268:
    case 0x270:
        s->fadeState = 1;
        s->fadeTime = 0.5f;
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* @ 0x4b9ae0  the list emptied (its own textures freed) */
int gmrShotListClear(GMPADDR *a)
{
    GMRSHOTS *s = shots(a);
    int i;
    if (!s)
        return 0;
    for (i = 0; !s->extTex && i < s->count; i++) {
        SHOTITEM *it = &s->items[i];
        if (it->thumb) {
            texUnload(it->thumb);
            it->thumb->flags |= TEXF_MANUAL;
        }
        if (it->large) {
            texUnload(it->large);
            it->large->flags |= TEXF_MANUAL;
        }
        if (it->flags & 1) {
            if (it->thumb)
                texDestroy(it->thumb);
            if (it->large)
                texDestroy(it->large);
        }
    }
    s->count = 0;
    s->cur = -1;
    return 1;
}

/* @ 0x4b9b90  the thumbnail strips: left and right rectangles, a thumbnail's width and the space between.
 * The original 4:3 bounds are extended into the wide-screen side areas; the draw loops naturally add as many
 * full-size neighbours as fit, without shrinking the thumbnails or changing the large central picture. */
int gmrShotListSetStrips(GMPADDR *a, const float *left, const float *right, float width, float space)
{
    GMRSHOTS *s = shots(a);
    float edge = width > 1e-6f ? r2dUiEdgeFractionX() : 0.0f;
    if (!s)
        return 0;
    memcpy(s->left, left, sizeof(s->left));
    memcpy(s->right, right, sizeof(s->right));
    if (edge > 0.0f) {
        s->left[0] -= edge;
        s->right[2] += edge;
    }
    s->thumbW = width;
    s->space = space;
    return 1;
}

/* @ 0x4b9c10  the pictures' uv rectangle (NULL: all of them) */
int gmrShotListSetUV(GMPADDR *a, const float *uv)
{
    GMRSHOTS *s = shots(a);
    if (!s)
        return 0;
    if (!uv) {
        s->uv[0] = s->uv[1] = 0.0f;
        s->uv[2] = s->uv[3] = 1.0f;
    } else {
        memcpy(s->uv, uv, sizeof(s->uv));
    }
    return 1;
}

/* @ 0x4b9c80 */
int gmrShotListSetExtTex(GMPADDR *a, int on)
{
    GMRSHOTS *s = shots(a);
    if (!s)
        return 0;
    s->extTex = on;
    return 1;
}

/* @ 0x4b9cb0 */
int gmrShotListSetNoClip(GMPADDR *a, int on)
{
    GMRSHOTS *s = shots(a);
    if (!s)
        return 0;
    s->noClip = on;
    return 1;
}

/* @ 0x4b9ce0 */
int gmrShotListHideMain(GMPADDR *a, int on)
{
    GMRSHOTS *s = shots(a);
    if (!s)
        return 0;
    s->hideMain = on;
    return 1;
}

/* @ 0x4b9d10  the large picture's alpha factor (1: as the widget) */
int gmrShotListSetAlpha(GMPADDR *a, float alpha)
{
    GMRSHOTS *s = shots(a);
    if (!s)
        return 0;
    s->mainAlpha = alpha;
    return 1;
}

/* @ 0x4b9d40  1 while the large picture shows */
int gmrShotListMainShown(GMPADDR *a)
{
    GMRSHOTS *s = shots(a);
    return s ? s->hideMain == 0 : 0;
}

/* (modern) room for one more item: past the original's 100 the items move to a heap block, doubled when full */
static int room(GMRSHOTS *s)
{
    SHOTITEM *n;
    if (s->count < s->cap)
        return 1;
    if (s->items == s->inl) {
        if (!(n = (SHOTITEM *)memCalloc((size_t)s->cap * 2, sizeof(SHOTITEM))))
            return 0;
        memcpy(n, s->inl, sizeof(s->inl));
    } else if (!(n = (SHOTITEM *)memRealloc(s->items, (size_t)s->cap * 2 * sizeof(SHOTITEM))))
        return 0;
    s->items = n;
    s->cap *= 2;
    return 1;
}

static SHOTITEM *newItem(GMRSHOTS *s, int own)
{
    SHOTITEM *it = &s->items[s->count];
    memset(it, 0, sizeof(*it));
    it->color = 0xffffff;
    it->flags = own ? it->flags | 1 : it->flags & ~1u;
    return it;
}

/* @ 0x4b9d70  a picture by texture names (thumb NULL: the large one is the thumbnail too) */
int gmrShotListAdd(GMPADDR *a, const char *thumb, const char *large, int value)
{
    GMRSHOTS *s = shots(a);
    SHOTITEM *it;
    if (!s || !room(s))                 /* (the original: at most 100) */
        return 0;
    it = newItem(s, 0);
    if (thumb) {
        lstrcpynA(it->smallName, thumb, sizeof(it->smallName));
        it->thumb = texFind(thumb);
        if (!it->thumb)
            return 0;
        it->thumb->flags &= ~TEXF_MANUAL;
        texLoad(it->thumb, NULL);
    }
    lstrcpynA(it->largeName, large, sizeof(it->largeName));
    it->large = texFind(large);
    if (!it->large)
        return 0;
    it->large->flags &= ~TEXF_MANUAL;
    texLoad(it->large, NULL);
    it->value = value;
    s->count++;
    return 1;
}

/* @ 0x4b9e90  a picture from csi pictures: textures "ShotList?<n>Sml" / "...Lrg" of the list's own */
int gmrShotListAddPictures(GMPADDR *a, const csiPICTURE *thumb, const csiPICTURE *large, int value)
{
    GMRSHOTS *s = shots(a);
    SHOTITEM *it;
    if (!s || !room(s))                 /* (the original: at most 100) */
        return 0;
    it = newItem(s, 1);
    if (thumb) {
        _snprintf(it->smallName, sizeof(it->smallName), "ShotList?%iSml", s_texCount++);
        it->thumb = texCreate(it->smallName, 3, 0);
        if (!it->thumb)
            return 0;
        texSetPicture(it->thumb, thumb, 1);
        texLoad(it->thumb, NULL);
    }
    _snprintf(it->largeName, sizeof(it->largeName), "ShotList?%iLrg", s_texCount++);
    it->large = texCreate(it->largeName, 3, 0);
    if (!it->large)
        return 0;
    texSetPicture(it->large, large, 1);
    texLoad(it->large, NULL);
    it->value = value;
    s->count++;
    return 1;
}

/* @ 0x4b9fa0  the current picture (-1: none); animated: the strips slide and the large pictures cross-fade */
int gmrShotListSelect(GMPADDR *a, int index, int animate)
{
    GMRSHOTS *s = shots(a);
    int i, last;
    if (!s || index < -1 || index >= s->count)
        return 0;
    if (!animate) {
        s->scrollDir = 0;
        s->scroll = 0.0f;
    } else {
        last = s->count - 1;
        if (s->cur == last && index == 0)
            s->scrollDir = 1;
        else if (s->cur == 0 && index == last)
            s->scrollDir = -1;
        else if (s->cur < index)
            s->scrollDir = 1;
        else if (index < s->cur)
            s->scrollDir = -1;
        else
            s->scrollDir = 0;
        if (s->scrollDir)
            s->scroll = SCROLL_TIME;
    }
    s->cur = index;
    if (!animate) {
        for (i = 0; i < s->count; i++)
            s->items[i].fade = 0.0f;
        if (index >= 0)     /* the original writes item -1's fade, over the current index */
            s->items[index].fade = 1.0f;
    }
    return 1;
}

/* @ 0x4ba0a0 */
int gmrShotListCount(GMPADDR *a)
{
    GMRSHOTS *s = shots(a);
    return s ? s->count : 0;
}
