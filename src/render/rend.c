/* rend: renderer front end (0x456ad0 - 0x45c2c0): the current material, polygons, the transparent queue (polygons
 * with RENDF_BLEND | RENDF_SORTED, drawn far to near at the end of a camera pass), the driver callback table and the
 * 3D pass: a camera (0x457010 / 0x457060), the instances (0x459cd0) and their object trees (update 0x45a070, cull
 * and draw 0x459f60), the blended objects' queue (0x45c130), the projected light / shadow sources that reach an
 * object (0x45a090 - 0x45a170; the projection 0x45a220 itself is in shdmath.c). The decals come later. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "mem.h"
#include "crtsort.h"
#include "geom.h"
#include "frustum.h"
#include "r3d_camera.h"
#include "r3dobj.h"
#include "r3dscene.h"
#include "rend.h"
#include "drv.h"
#include "shd.h"
#include "lmtint.h"
#include "part.h"
#include "d3d8emu.h"
#include "modern.h"
#include "rhw.h"

#define SORT_MAX 0x4b0             /* 1200 */
#define SORT_VERTS 20

typedef struct SORTED {             /* 0x6f4 bytes */
    int n;
    RENDVERTEX v[SORT_VERTS];
    RENDMAT m;
} SORTED;

RENDDRIVER g_rendDrv;               /* 0x7dd160 - 0x7ddb28 callback slots */
RENDMAT g_rendMat;                  /* 0x7dcf08 */

static SORTED *s_sorted;            /* 0xc21570 */
static SORTED *s_world2;            /* 0x83d3e8 the second world list (two layers) */
static int s_nWorld2;               /* 0xa2f4a8 */
static int s_nSorted;               /* 0x83d3e0 */
static void *s_objects;             /* 0x7dcef8 */
static int s_inited;                /* 0x7dd1a0 */
static int s_inFrame;               /* 0x7dd1a4 */

/* @ 0x456b50  empty driver: every callback NULL */
void rendClearDriver(void)
{
    memset(&g_rendDrv, 0, sizeof(g_rendDrv));
}

/* @ 0x456ad0  count objects (0xc bytes each) */
int rendInit(int count)
{
    g_rendCullMode = 2;             /* 0x456fa0 */
    rendFlagSet(RENDS_CULL);
    s_objects = memCalloc(0xc, (size_t)count);
    if (!s_objects)
        return 0;
    s_sorted = (SORTED *)memCalloc(SORT_MAX, sizeof(SORTED));   /* static 0xc21570 in the original */
    if (!s_sorted)
        return 0;
    s_inited = 1;
    rendClearDriver();
    return 1;
}

/* @ 0x456b30 */
void rendTerm(void)
{
    memFree(s_objects);
    s_objects = NULL;
    memFree(s_sorted);
    s_sorted = NULL;
    memFree(s_world2);
    s_world2 = NULL;
    s_nWorld2 = 0;
    s_inited = 0;
    rendClearDriver();
}

/* @ 0x4570a0 */
void rendSetState(const RENDMAT *m)
{
    g_rendMat = *m;
    if (g_rendDrv.setState)
        g_rendDrv.setState(&g_rendMat);
}

/* Modern (RcCarsRe.ini [Display] HudScale, not in the original): while a scale other than 1 is set (modern.c
 * hudScaleBegin .. hudScaleEnd around a race HUD element's draw), every polygon and line given to rendPoly /
 * rendLine is taken as pre-transformed screen pixels and moved towards the element's anchor: x' = ax + (x - ax)
 * x s, y' = ay + (y - ay) x s. With the scale 1 nothing is touched. */
static int s_hudOn;
static float s_hudAx, s_hudAy, s_hudS = 1.0f;
static float s_hudDx, s_hudDy;
static int s_uiAspectBypassDepth;

void rendUiAspectBypass(int on)
{
    if (on)
        s_uiAspectBypassDepth++;
    else if (s_uiAspectBypassDepth > 0)
        s_uiAspectBypassDepth--;
}

void rendHudScale(float ax, float ay, float s)
{
    s_hudOn = s != 1.0f;
    s_hudAx = ax;
    s_hudAy = ay;
    s_hudS = s;
}

void rendHudAnchorOffset(float dx, float dy)
{
    s_hudDx = dx;
    s_hudDy = dy;
}

static void hudMove(RENDVERTEX *v)
{
    v->x = s_hudAx + (v->x - s_hudAx) * s_hudS;
    v->y = s_hudAy + (v->y - s_hudAy) * s_hudS;
}

/* @ 0x45bc50  m NULL: the current material. Blended and sorted polygons wait for rendFlushSorted. */
int rendPoly(int n, const RENDVERTEX *v, const RENDMAT *m)
{
    RENDVERTEX local[64], *copy = NULL;
    int current = m == NULL, copied = 0, i, result = 1;
    unsigned flags;
    if (n < 0 || !v)
        return 0;
    if (current)
        m = &g_rendMat;
    flags = m->flags;
    /* 2D vertices were built with g_screenW/H set to the fitted 4:3 canvas. Move them into that viewport only
     * after the optional HudScale transform, so the scale's anchors are in the same logical pixel space. */
    if (s_hudOn || s_hudDx != 0.0f || s_hudDy != 0.0f || ((flags & RENDF_SCREEN) && r2dUiActive() && !s_uiAspectBypassDepth)) {
        copy = n <= (int)(sizeof(local) / sizeof(local[0])) ? local :
               (RENDVERTEX *)malloc((size_t)n * sizeof(RENDVERTEX));
        if (copy) {
            memcpy(copy, v, (size_t)n * sizeof(RENDVERTEX));
            copied = 1;
            if (s_hudOn)
                for (i = 0; i < n; i++)
                    hudMove(&copy[i]);
            if (s_hudDx != 0.0f || s_hudDy != 0.0f)
                for (i = 0; i < n; i++) {
                    copy[i].x += s_hudDx;
                    copy[i].y += s_hudDy;
                }
            if ((flags & RENDF_SCREEN) && r2dUiActive() && !s_uiAspectBypassDepth) {
                float ox = (float)r2dUiOffsetX(), oy = (float)r2dUiOffsetY();
                for (i = 0; i < n; i++) {
                    copy[i].x += ox;
                    copy[i].y += oy;
                }
            }
            v = copy;
        }
        /* On allocation failure, keep the original polygon intact rather than truncating it. */
    }
    if ((flags & RENDF_BLEND) && (flags & RENDF_SORTED)) {
        SORTED *e;
        if (s_nSorted >= SORT_MAX) {
            logLevel(9, "rendRenderPolyCompat(): NTransp overflow\n");
            if (copied && copy != local)
                free(copy);
            return 0;
        }
        e = &s_sorted[s_nSorted++];
        e->n = n;
        memcpy(e->v, v, (size_t)(n < SORT_VERTS ? n : SORT_VERTS) * sizeof(RENDVERTEX));
        e->m = *m;
        if (copied && copy != local)
            free(copy);
        return 1;
    }
    if (!current && !(flags & 0x40000000))
        rendSetState(m);
    if (g_rendDrv.drawPoly)
        result = g_rendDrv.drawPoly(n, (RENDVERTEX *)v, current ? &g_rendMat : (RENDMAT *)m);
    if (copied && copy != local)
        free(copy);
    return result;
}

/* The second world list (0xa2f4a8 count, 0x83d3e8 entries of 0x6a4 bytes, at most 0x4b0): the two-layer world
 * polygons of a blended, sorted material wait here for the camera pass's end (0x45bf60, after the sorted screen
 * polygons, in the order they came: not sorted); the others are drawn at once. */

/* @ 0x45be10  (m: the material; interim: the vertices already on the screen) */
static int worldLayers2(int n, const RENDVERTEX *v, const RENDMAT *m)
{
    if ((m->flags & RENDF_BLEND) && (m->flags & RENDF_SORTED)) {
        SORTED *e;
        if (!s_world2 && !(s_world2 = (SORTED *)memCalloc(SORT_MAX, sizeof(SORTED))))
            return 0;
        if (s_nWorld2 >= SORT_MAX)
            return 0;
        e = &s_world2[s_nWorld2++];
        e->n = n < SORT_VERTS ? n : SORT_VERTS;
        memcpy(e->v, v, (size_t)e->n * sizeof(RENDVERTEX));
        e->m = *m;
        return 1;
    }
    if (!(m->flags & 0x40000000))
        rendSetState(m);
    return g_rendDrv.drawPolyLayers2(n, (RENDVERTEX *)v, (RENDMAT *)m);
}

/* @ 0x45bf60 (the two-layer list; the one-layer world list of the original goes through the sorted queue in the
 * rebuild, see rendPolyWorld) */
static void rendFlushWorld2(void)
{
    int i;
    if (g_rendDrv.drawPolyLayers2)
        for (i = 0; i < s_nWorld2; i++) {
            rendSetState(&s_world2[i].m);
            g_rendDrv.drawPolyLayers2(s_world2[i].n, s_world2[i].v, &s_world2[i].m);
        }
    s_nWorld2 = 0;
}

/* @ 0x45b300  a polygon given in world coordinates (x, y, z, colour, uv of each vertex) through the camera: the
 * points into camera space (0x406680), the facing test by the first triangle's normal (0x40d8b0; a polygon seen
 * from behind is dropped while the back faces are culled, unless the material has 0x400000; else RENDS_0100 is
 * set), the near plane (0x414290 at the camera's zn), the near-plane window coordinates (x, y times nearZ / z for a
 * perspective camera, times nearZ otherwise) to viewport pixels, z = the camera depth; then the transparent queue
 * (0x45bc50) for a blended, sorted material, else the driver.
 * The kind 0x20000000 (points already on the screen with their depth) is rebuilt (the sun, sunflare.c).
 * Interim: the material kind 0x10000000 (points already in camera space), the path of
 * 0x7dd17c (0x45bd40 / 0x45be10), the `noClip` parameter's other branch and the clip against the near-plane
 * window (0x414650, 0x407020 / 0x407100) are not rebuilt: the device clips to the viewport. The colour and uv of a
 * point made by the near plane are interpolated along its edge; the original takes them from the plane of the
 * first three vertices (0x410480), the same for the flat polygons drawn so far.
 * Two layers (0x45b358: with the driver's world polygon 0x7dd17c, the material not 0x30200000): the second world
 * list and the driver's 0x461ff0 (worldLayers2). Interim: the one-layer world polygons (0x45bd40 -> 0x461d10, the
 * original's first world list, drawn in order with z bias 8) still go through the sorted screen queue. */
int rendPolyWorld(R3D_CAMERA *cam, int n, const RENDVERTEX *v, int noClip, const RENDMAT *m)
{
    RENDVERTEX in[SORT_VERTS], out[SORT_VERTS + 1];
    float nrm[3], zn;
    int i, k, nOut = 0;
    (void)noClip;
    if (!g_rendDrv.drawPoly || !cam)
        return 1;
    if (!m)
        m = &g_rendMat;
    else if (!(m->flags & 0xc0000000u))
        rendSetState(m);
    if (n < 3 || n > SORT_VERTS)
        return 1;
    if (m->flags & 0x20000000u) {       /* 0x45b300 with material kind 0x20000000 (rebuilt 2026-11-17 for 'SUN$',
                                         * sunflare.c): the points are already on the screen (x, y pixels, z the
                                         * camera depth): the facing test by the normal's z times nearZ, the near
                                         * plane at zn, x / y kept, rhw = zn / z. Interim: the clip against the
                                         * viewport (0x414650 with the viewport's rectangle, 0x407100) is left to
                                         * the device, as for the other kinds. */
        triNormal(&v[0].x, &v[1].x, &v[2].x, nrm);
        if (nrm[2] * -1.0f * cam->nearZ <= -1e-06f) {
            g_rendFlags &= ~RENDS_0100;
        } else {
            if ((g_rendFlags & RENDS_CULL) && !(m->flags & 0x400000))
                return 1;
            g_rendFlags |= RENDS_0100;
        }
        zn = cam->zn;
        for (i = 0; i < n; i++) {
            const RENDVERTEX *a = &v[i], *b = &v[i == n - 1 ? 0 : i + 1];
            if (!(a->z < zn))
                out[nOut++] = *a;
            if ((a->z < zn) != (b->z < zn)) {
                float t = (zn - a->z) / (b->z - a->z);
                RENDVERTEX *o = &out[nOut++];
                *o = *a;
                o->x = (b->x - a->x) * t + a->x;
                o->y = (b->y - a->y) * t + a->y;
                o->z = zn;
                o->u0 = (b->u0 - a->u0) * t + a->u0;
                o->v0 = (b->v0 - a->v0) * t + a->v0;
            }
        }
        if (nOut < 3)
            return 1;
        for (i = 0; i < nOut; i++)
            out[i].rhw = cam->zn / out[i].z;
        return rendPoly(nOut, out, m);
    }
    for (i = 0; i < n; i++) {
        in[i] = v[i];
        camPointToView(cam, &v[i].x, &in[i].x);
    }
    triNormal(&in[0].x, &in[1].x, &in[2].x, nrm);
    nrm[0] = nrm[0] * -1.0f;
    nrm[1] = nrm[1] * -1.0f;
    nrm[2] = nrm[2] * -1.0f;
    if (in[0].x * nrm[0] + in[0].y * nrm[1] + in[0].z * nrm[2] <= -1e-06f) {
        g_rendFlags &= ~RENDS_0100;
    } else {
        if ((g_rendFlags & RENDS_CULL) && !(m->flags & 0x400000))
            return 1;
        g_rendFlags |= RENDS_0100;
    }
    zn = cam->zn;
    for (i = 0; i < n; i++) {           /* 0x414290: the part with z >= zn */
        const RENDVERTEX *a = &in[i], *b = &in[i == n - 1 ? 0 : i + 1];
        if (!(a->z < zn))
            out[nOut++] = *a;
        if ((a->z < zn) != (b->z < zn)) {
            float t = (zn - a->z) / (b->z - a->z);
            RENDVERTEX *o = &out[nOut++];
            unsigned c = 0;
            *o = *a;
            o->x = (b->x - a->x) * t + a->x;
            o->y = (b->y - a->y) * t + a->y;
            o->z = zn;
            o->u0 = (b->u0 - a->u0) * t + a->u0;
            o->v0 = (b->v0 - a->v0) * t + a->v0;
            o->u1 = (b->u1 - a->u1) * t + a->u1;       /* (the second layer's set: the two-layer quads of the */
            o->v1 = (b->v1 - a->v1) * t + a->v1;       /* car's wake / waterline) */
            for (k = 0; k < 32; k += 8) {
                int ca = (int)(a->color >> k & 0xff), cb = (int)(b->color >> k & 0xff);
                c |= (unsigned)((int)((float)(cb - ca) * t) + ca & 0xff) << k;
            }
            o->color = c;
        }
    }
    if (nOut < 3)
        return 1;
    for (i = 0; i < nOut; i++) {
        RENDVERTEX *o = &out[i];
        float wx, wy;
        if (cam->flags & 1) {
            float s = cam->nearZ / o->z;
            wx = o->x * s;
            wy = o->y * s;
        } else {
            wx = o->x * cam->nearZ;
            wy = o->y * cam->nearZ;
        }
        o->x = (wx - cam->winX) * cam->scaleX + cam->vpX;
        o->y = ((cam->winH - wy) + cam->winY) * cam->scaleY + cam->vpY;
        o->rhw = cam->zn / o->z;
    }
    if (m->nLayers == 2 && !(m->flags & 0x30200000u) && g_rendDrv.drawPolyLayers2)
        return worldLayers2(nOut, out, m);      /* 0x45b35c -> 0x45be10 */
    return rendPoly(nOut, out, m);
}

/* A world polygon to pre-transformed screen vertices, without drawing it and without the facing test: the steps of
 * rendPolyWorld (camera space 0x406680, the near plane at the camera's zn, the near-plane window to viewport
 * pixels; z = the camera depth, rhw = zn / z). Returns the number of vertices in out (room for n + 1), 0 when
 * nothing is left; *minDepth (optional) is lowered to the nearest depth of the result.
 * This is what the waterfall mist's 0x51ded0 does by itself for each triangle (0x406ed0, 0x414290, 0x414650,
 * 0x406fe0, with the texture coordinates from the triangle's plane 0x410480). Interim: no clip against the
 * near-plane window (the device clips to the viewport), as in rendPolyWorld. */
int rendPolyToScreen(R3D_CAMERA *cam, int n, const RENDVERTEX *v, RENDVERTEX *out, float *minDepth)
{
    RENDVERTEX in[SORT_VERTS];
    float zn;
    int i, k, nOut = 0;
    if (!cam || n < 3 || n >= SORT_VERTS)
        return 0;
    for (i = 0; i < n; i++) {
        in[i] = v[i];
        camPointToView(cam, &v[i].x, &in[i].x);
    }
    zn = cam->zn;
    for (i = 0; i < n; i++) {
        const RENDVERTEX *a = &in[i], *b = &in[i == n - 1 ? 0 : i + 1];
        if (!(a->z < zn))
            out[nOut++] = *a;
        if ((a->z < zn) != (b->z < zn)) {
            float t = (zn - a->z) / (b->z - a->z);
            RENDVERTEX *o = &out[nOut++];
            unsigned c = 0;
            *o = *a;
            o->x = (b->x - a->x) * t + a->x;
            o->y = (b->y - a->y) * t + a->y;
            o->z = zn;
            o->u0 = (b->u0 - a->u0) * t + a->u0;
            o->v0 = (b->v0 - a->v0) * t + a->v0;
            for (k = 0; k < 32; k += 8) {
                int ca = (int)(a->color >> k & 0xff), cb = (int)(b->color >> k & 0xff);
                c |= (unsigned)((int)((float)(cb - ca) * t) + ca & 0xff) << k;
            }
            o->color = c;
        }
    }
    if (nOut < 3)
        return 0;
    for (i = 0; i < nOut; i++) {
        RENDVERTEX *o = &out[i];
        float wx, wy;
        if (minDepth && !(o->z > *minDepth))
            *minDepth = o->z;
        if (cam->flags & 1) {
            float s = cam->nearZ / o->z;
            wx = o->x * s;
            wy = o->y * s;
        } else {
            wx = o->x * cam->nearZ;
            wy = o->y * cam->nearZ;
        }
        o->x = (wx - cam->winX) * cam->scaleX + cam->vpX;
        o->y = ((cam->winH - wy) + cam->winY) * cam->scaleY + cam->vpY;
        o->rhw = cam->zn / o->z;
    }
    return nOut;
}

/* @ 0x45c010  m NULL: the current material */
int rendLine(RENDVERTEX *a, RENDVERTEX *b, const RENDMAT *m)
{
    int aspect;
    if (!g_rendDrv.drawLine)
        return 1;
    if (!m)
        m = &g_rendMat;
    else if (!(m->flags & 0x40000000))
        rendSetState(m);
    aspect = (m->flags & RENDF_SCREEN) && r2dUiActive() && !s_uiAspectBypassDepth;
    if (s_hudOn || s_hudDx != 0.0f || s_hudDy != 0.0f || aspect) {        /* (not in the original: HudScale and the centred UI canvas) */
        RENDVERTEX ha = *a, hb = *b;
        if (s_hudOn) {
            hudMove(&ha);
            hudMove(&hb);
        }
        if (s_hudDx != 0.0f || s_hudDy != 0.0f) {
            ha.x += s_hudDx;
            hb.x += s_hudDx;
            ha.y += s_hudDy;
            hb.y += s_hudDy;
        }
        if (aspect) {
            ha.x += (float)r2dUiOffsetX();
            hb.x += (float)r2dUiOffsetX();
            ha.y += (float)r2dUiOffsetY();
            hb.y += (float)r2dUiOffsetY();
        }
        g_rendDrv.drawLine(&ha, &hb, (RENDMAT *)m);
        return 1;
    }
    g_rendDrv.drawLine(a, b, (RENDMAT *)m);
    return 1;
}

/* @ 0x45c060  far (larger z) first */
static int __cdecl sortCompare(const void *pa, const void *pb)
{
    float a = ((const SORTED *)pa)->v[0].z, b = ((const SORTED *)pb)->v[0].z;
    if (a > b)
        return -1;
    if (a < b)
        return 1;
    return 0;
}

static int s_cutIgnore;             /* (modern AlphaCutout) d8CutoutIgnore is on for this flush (rendCamEnd) */

/* @ 0x45bee0  (modern: a polygon with REND_MOD_CUTDEPTH - the checkpoint's arrow - is drawn with the cutout's depth,
 * so a tree's leaves in front of it hide it; the rest of the queue as before) */
void rendFlushSorted(void)
{
    int i;
    if (!g_rendDrv.drawPoly)
        return;
    qsort(s_sorted, (size_t)s_nSorted, sizeof(SORTED), sortCompare);
    for (i = 0; i < s_nSorted; i++) {
        int keep = s_cutIgnore && (s_sorted[i].m.modern & REND_MOD_CUTDEPTH);
        int unlit = (s_sorted[i].m.modern & REND_MOD_UNLIT) != 0;
        if (keep)
            d8CutoutIgnore(0);
        if (unlit)                  /* (modern Night) */
            d8NightUnlit(1);
        rendSetState(&s_sorted[i].m);
        g_rendDrv.drawPoly(s_sorted[i].n, s_sorted[i].v, &s_sorted[i].m);
        if (unlit)
            d8NightUnlit(0);
        if (keep)
            d8CutoutIgnore(1);
    }
    s_nSorted = 0;
}

static int lightsReset(void);

/* @ 0x456fe0  (ends in a jump to 0x45a090) */
void rendBeginFrame(void)
{
    s_hudOn = 0;
    s_hudS = 1.0f;
    s_hudDx = 0.0f;
    s_hudDy = 0.0f;
    s_inFrame = 1;
    lightsReset();
}

/* @ 0x456ff0  0x507450 (empty), no camera. Interim: what is left in the transparent queue outside a camera pass is
 * drawn here (in the original it waits for the next rendCamEnd). */
void rendEndFrame(void)
{
    rendFlushSorted();
    rendFlushWorld2();
    g_rendCam = NULL;
    s_inFrame = 0;
}

/* ---- the 3D pass: a camera, the instances' object trees, the blended objects ---- */

unsigned g_rendFlags;               /* 0x7dcf7c */
R3D_CAMERA *g_rendCam;              /* 0x7dd16c */
int g_rendCullMode;                 /* 0x7ddb18 */
static FRUSTUM s_frustum;           /* 0x7dcf80 */
static int s_inCam;                 /* 0x7dd1a8 */
static int s_layer = -1;            /* 0x7dd180 the pass's layer (a bit of R3DOBJ.id), -1 every layer */
static int s_minFaces;              /* 0x7ddb30 objects with fewer faces (and no children) are not culled */

#define BLEND_MAX 2048

typedef struct BLENDENT {           /* 0xc bytes: a blended object waiting for the end of the pass */
    R3DOBJ *obj;
    short first, count;
    float dist;
} BLENDENT;

static struct {                     /* 0xe2ad48 */
    BLENDENT e[BLEND_MAX];
    int n;                          /* +0x08 */
    int late;                       /* +0x0c there are entries for the first round (draw flag 0x10000) */
} s_blend;

/* @ 0x456fb0 */
void rendFlagSet(unsigned f)
{
    g_rendFlags |= f;
}

/* @ 0x456fc0 */
void rendFlagClear(unsigned f)
{
    g_rendFlags &= ~f;
}

/* @ 0x456fd0 */
int rendFlag(unsigned f)
{
    return (short)(g_rendFlags & f);
}

/* @ 0x457010  the camera's frustum and the driver's camera; the pass's particle list starts (0x459210: its camera
 * 0x836d30 and count 0x836d34, src\game\part.c) */
void rendCamBegin(R3D_CAMERA *cam)
{
    g_rendCam = cam;
    frustumFromCamera(cam, &s_frustum);
    if (g_rendDrv.camBegin)
        g_rendDrv.camBegin(cam);
    g_rendFlags &= ~RENDS_0100;
    partRendBegin(cam);
    s_inCam = 1;
}

/* @ 0x457060  the transparent polygons (0x45bee0), the decals (0x45bf60) and the particle list
 * (0x459230 -> 0x459260, src\game\part.c) */
void rendCamEnd(void)
{
    if (g_rendDrv.sceneEnd)
        g_rendDrv.sceneEnd();
    /* Modern AlphaCutout (not in the original): the blended objects' cutout round wrote depth that the original
     * never has; the sorted screen polygons (the waterfalls' mist, smoke ..), the decals and the particles drawn now
     * are not hidden by it (d3d8emu: those pixels are drawn without the depth test) */
    if (g_modern.alphaCutout)
        d8CutoutIgnore(1);
    s_cutIgnore = g_modern.alphaCutout != 0;
    rendFlushSorted();              /* 0x45706b: 0x45bee0 */
    s_cutIgnore = 0;
    rendFlushWorld2();              /* 0x457070: 0x45bf60 */
    partRendDraw();
    d8CutoutIgnore(0);
    if (g_rendDrv.camEnd2)
        g_rendDrv.camEnd2();
    if (g_rendDrv.camEnd)
        g_rendDrv.camEnd();
    s_inCam = 0;
}

/* @ 0x457190  the object's buffers to be updated */
int rendObjMark(R3DOBJ *o, unsigned what)
{
    o->flags |= R3DF_DIRTY;
    o->dirty |= what;
    return 1;
}

/* @ 0x4571b0  the driver's update of a marked object: the shaders (0x40000000: chosen again, 0x20 their colour), then
 * the buffers */
int rendObjUpdate(R3DOBJ *o)
{
    unsigned d = o->dirty;
    o->dirty = d & ~0x40000000u;
    if (g_rendDrv.shaderProc) {
        if ((o->flags & R3DF_DIRTY) && (d & 0x40000000u)) {
            g_rendDrv.shaderProc(1, o, -1);
            g_rendDrv.shaderProc(2, o, -1);
        }
        if (g_rendDrv.shaderProc && (o->flags & R3DF_DIRTY) && (o->dirty & 0x20)) {
            g_rendDrv.shaderProc(0, o, -1);
            o->dirty &= ~0x20u;
        }
    }
    if (g_rendDrv.objUpdate && (o->flags & R3DF_DIRTY) && o->dirty)
        g_rendDrv.objUpdate(o, o->dirty);
    o->dirty = 0;
    o->flags &= ~R3DF_DIRTY;
    return 1;
}

/* @ 0x45a070  the updates of a tree */
static int treeUpdate(R3DOBJ *o, void *param)
{
    rendObjUpdate(o);
    return objForAllChild(o, treeUpdate, param);
}

/* ---- the projected light / shadow sources of an object (shd.h) ---- */

typedef struct LIGHTSLOT {          /* 0x80 bytes: the sources that reach an object drawn this frame */
    int src[31];                    /* +0x00 indices into the source records; 30 are used */
    int count;                      /* +0x7c */
} LIGHTSLOT;

static LIGHTSLOT s_slots[100];      /* 0x836e50 */
static int s_nSlots;                /* 0x83d3c0 */
static int s_slotCur;               /* 0x83d358 the place in the slot of the face being projected (0x45a170) */

/* @ 0x45a090  the slots are free again (from rendBeginFrame) */
static int lightsReset(void)
{
    s_nSlots = 0;
    return 1;
}

/* @ 0x45a0a0  the sources that reach the object, at most 30: only for an object that is not an instance's and is
 * not blended; with at least one the object gets a slot (+0x328) and flag 0x8000, which makes the driver draw the
 * projected polygons after the object (0x466350). When the 100 slots are used the object is left as it is. */
static int s_reflPass;              /* the modern reflections' pass (not in the original): no projected sources */

static void objLights(R3DOBJ *o)
{
    int i;
    if (s_reflPass) {               /* (not in the original: the frame's 100 slots stay for the views) */
        o->light = -1;
        o->flags &= ~R3DF_LIT;
        return;
    }
    if (!shdMapReady())
        return;
    /* (modern, not in the original: a blended object of a converted PS2 level, objVertexLit, takes the sources too -
     * its faded patches lie on the ground drawn after it and covered the creatures' and the cars' blob shadows
     * there; drv3d.c shadowReceive makes the same exception for the realtime shadow) */
    if (!o->inst && (!(o->draw & 1) || ((o->draw & 7) == 3 && objVertexLit(o)))) {
        LIGHTSLOT *s;
        if (s_nSlots > 99)
            return;
        s = &s_slots[s_nSlots];
        s->count = 0;
        if (o->meshId >= 0 && o->meshId < shdMeshCount())   /* (the rebuild's guard: the mark arrays' size) */
            for (i = 0; i < g_shdCount; i++)
                if (g_shdSources[i].marks[o->meshId]) {
                    if (s->count > 0x1d)
                        break;
                    s->src[s->count++] = i;
                }
        if (s->count) {
            o->flags |= R3DF_LIT;
            o->light = s_nSlots++;
            return;
        }
    }
    o->light = -1;
    o->flags &= ~R3DF_LIT;
}

/* @ 0x45a170  the next source of the object's slot that projects onto the face (0x45a220); reset: the first call
 * for a face. out gets the projection and the source's index. (The face's index is passed and not used.) */
int rendObjLightNext(R3DOBJ *o, int face, const CPOLY *poly, const float *normal, SHDHIT *out, int reset)
{
    const LIGHTSLOT *s;
    (void)face;
    if (!shdMapReady())
        return 0;
    if (reset) {
        s_slotCur = -1;
        shdProjectNewFace();
    }
    if (o->light < 0 || o->light > 99)  /* (the rebuild's guard) */
        return 0;
    s = &s_slots[o->light];
    for (s_slotCur++; s_slotCur < s->count; s_slotCur++)
        if (shdProject(poly, normal, out, &g_shdSources[s->src[s_slotCur]], 0)) {
            out->src = s->src[s_slotCur];
            return 1;
        }
    return 0;
}

#ifdef RC_NATIVE_RENDER
float g_lmRgb[3];                       /* (lmtint.h) */
#endif

/* @ 0x4572c0  the light map's brightness under the point p of a face (the mean of the pixel's r, g, b), for the
 * tint of the dynamic objects (lmtint.h): the face's first three corners as they are stored (the environment's
 * meshes are in world coordinates) and their coordinates of the LM_1 layer give the pixel of the light map's
 * picture (texture + 0x6c). 0 when Video/VIDEO_LightMaps is off or the face has no LM_1 layer or texture.
 * Rebuild's guards (the original reads on): a light map without a picture in memory, a pixel outside it. */
int rendObjLightmapAt(const R3DOBJ *o, int face, const float *p, float *out)
{
    const R3DFACE *f;
    LAYERSETUP s;
    TEXTURE *lm;
    float v[3][3], uv[3][2];
    int on, layer, k, x, y;
    if (cfgGetInt("Video", "VIDEO_LightMaps", &on) && !on)
        return 0;
    if (!o || !o->faces || !o->verts || !o->uvs || face < 0 || face >= o->nFaces)   /* (the rebuild's guard) */
        return 0;
    f = &o->faces[face];
    if (f->n < 3)
        return 0;
    for (k = 0; k < 3; k++)
        memcpy(v[k], o->verts[f->idx[k]], 12);
    matSortLayers(f->nLayers, f->tex, (const unsigned *)f->slot, &s);
    layer = s.layer[8];                 /* [0x1d] LM_1's layer */
    if (layer < 0)
        return 0;
    for (k = 0; k < 3; k++) {
        int ui = f->uv[f->nAll * k + layer];
        if (ui >= o->nUVs)              /* (the rebuild's guard) */
            return 0;
        uv[k][0] = o->uvs[ui][0];
        uv[k][1] = o->uvs[ui][1];
    }
    lm = s.tex[4];                      /* [0x05] LM_1 */
    if (!lm)
        return 0;
    if (!lm->pic || !lm->pic->mip[0]) {
        static int warned;
        if (!warned) {
            warned = 1;
            logLevel(5, "rend: light map %s has no picture in memory: no tint from it\n", lm->name);
        }
        return 0;
    }
    lmTexel((const float (*)[3])v, (const float (*)[2])uv, p, lm->pic->h.width, lm->pic->h.height, &x, &y);
    if (x < 0 || y < 0 || x >= (int)lm->pic->h.width || y >= (int)lm->pic->h.height)
        return 0;
    *out = lmSample((const float (*)[3])v, (const float (*)[2])uv, p, lm->pic);
#ifdef RC_NATIVE_RENDER                 /* (native renderer DepthParticles, not in the original: the pixel's own colour too) */
    {
        imPIXEL px;
        csiGetImPixel(lm->pic, x, y, 0, &px);
        g_lmRgb[0] = px.r, g_lmRgb[1] = px.g, g_lmRgb[2] = px.b;
    }
#endif
    return 1;
}

/* @ 0x4126a0  the middle of a prism */
static void prismCenter(const R3DPRISM *p, float *out)
{
    out[0] = p->poly.pt[3][0] + p->poly.pt[2][0] + p->poly.pt[1][0] + p->poly.pt[0][0];
    out[2] = p->poly.pt[3][1] + p->poly.pt[2][1] + p->poly.pt[1][1] + p->poly.pt[0][1];
    out[0] = out[0] * 0.25f;
    out[2] = out[2] * 0.25f;
    out[1] = (p->y1 + p->y0) * 0.5f;
}

/* @ 0x409150  a sphere (world centre c, radius r) against the camera's field of view: 1 outside */
static int sphereCull(const R3D_CAMERA *cam, const float *c, float r)
{
    static const float ahead[3] = {0.0f, 0.0f, 1.0f};      /* 0x55e9b0 */
    float v[3];
    double a, half, d;
    camPointToView(cam, c, v);
    if (v[2] + r < cam->zn)
        return 1;
    a = fabs(vecYawAngle(v, ahead) * 0.017453292);
    half = (double)cam->fovX * 0.5;
    if (half <= a) {
        float over = (float)(a - half);
        d = sqrt((double)v[2] * v[2] + (double)v[0] * v[0]);
        if (over > 1.5707964f) {
            if (r < d)
                return 1;
        } else {
            if (r < sin((double)over) * d)
                return 1;
            a = fabs(vecPitchAngle(v, ahead) * 0.017453292);
            half = (double)cam->fovY * 0.5;
            if (half <= a) {
                over = (float)(a - half);
                d = sqrt((double)v[2] * v[2] + (double)v[1] * v[1]);
                if (over <= 1.5707964f) {
                    if (r < sin((double)over) * d)
                        return 1;
                } else if (r < d) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* @ 0x4577c0  an object against the frustum by the culling mode */
static int objFrustum(R3D_CAMERA *cam, FRUSTUM *f, R3DOBJ *o)
{
    if (!o->child && o->nFaces <= s_minFaces)
        return 0;
    switch (g_rendCullMode) {
    case 0:
        return 0;
    case 1:
        return frustumVsAABB(cam, f, o->bbox);
    case 2:
        if (!(o->flags & 0x10000000))
            return frustumVsAABB(cam, f, o->bbox);
        return frustumVsPrism(cam, f, (const PRISM *)&o->prism);
    case 3:
        return sphereCull(cam, o->sphere, o->sphere[3]);
    }
    return 1;                       /* (the original returns the frustum pointer: not 1, drawn) */
}

/* @ 0x457650  0 draw, 1 not this one (its children are tried), 2 not this tree, 3 stop */
static int objCullTest(R3D_CAMERA *cam, FRUSTUM *f, R3DOBJ *o, int *cull, int layer)
{
    float c[3];
    int r;
    if (!cam || !f)
        return 1;
    if (o->flags & 6)
        return 2;
    if (o->flags & 8)
        return 1;
    if (layer >= 0 && !((1u << (layer & 0x1f)) & (unsigned)o->id))
        return 2;
    if (g_rendDrv.cullCB && (r = g_rendDrv.cullCB(o, 0, o->nFaces)) != 0)
        return r;
    if (o->inst)
        return 0;
    mtxGetPos(cam->world, c);
    c[0] = (o->bbox[0] + o->bbox[3]) * 0.5f - c[0];
    c[1] = (o->bbox[4] + o->bbox[1]) * 0.5f - c[1];
    c[2] = (o->bbox[5] + o->bbox[2]) * 0.5f - c[2];
    if (c[0] * c[0] + c[1] * c[1] + c[2] * c[2] > cam->zf * cam->zf)
        return 1;
    if (*cull == -1)
        return 0;
    *cull = objFrustum(cam, f, o);
    return *cull != 1 ? 0 : 2;
}

/* @ 0x457600 */
static int objCull(R3DOBJ *o, int *cull)
{
    if (s_inited && s_inFrame && s_inCam && g_rendCam)
        return objCullTest(g_rendCam, &s_frustum, o, cull, s_layer);
    return 1;
}

/* the modern shadow map's casters' pass (not in the original; src\modern\rtshadow.c): while it is on, an instance
 * is drawn when it is within the sphere given here (the map's area) instead of the camera's frustum, and
 * blended objects are neither drawn nor queued */
static int s_caster;
static float s_casterSphere[4];

/* the modern reflections' passes (not in the original; src\modern\reflect.c): the objects take no projected light /
 * shadow sources (their slots are the views'); the rest as a view's pass */
void rendReflectPass(int on)
{
    s_reflPass = on;
}

void rendCasterPass(int on, const float *centre, float radius)
{
    s_caster = on;
    if (on) {
        memcpy(s_casterSphere, centre, 12);
        s_casterSphere[3] = radius;
    }
}

/* @ 0x45c100 / 0x45c170 */
static void blendAdd(R3DOBJ *o, int first, int count)
{
    BLENDENT *e;
    if (!(o->draw & 1))
        return;
    if (s_caster)                   /* (not in the original) */
        return;
    if (s_blend.n >= BLEND_MAX) {
        logLevel(9, "rend: too many blended objects\n");
        return;
    }
    e = &s_blend.e[s_blend.n++];
    e->obj = o;
    e->first = (short)first;
    e->count = (short)count;
    e->dist = 0.0f;
    if (o->draw & 0x10000)
        s_blend.late = 1;
}

/* @ 0x45c0e0 */
void rendQueueBlended(R3DOBJ *o)
{
    blendAdd(o, 0, o->nFaces);
}

/* @ 0x457880  a blended object waits for the blended pass; the scene lights, the buffers, then the driver */
int rendObjDraw(R3DOBJ *o, int cull, int first, int count)
{
    int r;
    if (s_caster && (o->draw & 1))  /* (not in the original: blended objects cast nothing) */
        return 1;
    if ((o->draw & 1) && !rendFlag(RENDS_BLENDED)) {
        rendQueueBlended(o);
        return 1;
    }
    objLights(o);
    if (!o->hw)
        rendObjMark(o, 0xffffffffu);
    rendObjUpdate(o);
    if (g_rendDrv.objPreDraw && (r = g_rendDrv.objPreDraw(o, first, count)) != 0)
        return r;
    if (g_rendDrv.objDraw && (r = g_rendDrv.objDraw(o, cull, first, count)) != 0)
        return r;
    if (g_rendDrv.objDrawGame && (r = g_rendDrv.objDrawGame(o, first, count)) != 0)
        return r;
    return 0;
}

/* @ 0x457600 for the callers outside this file (the coast strips 0x51c790) */
int rendObjCull(R3DOBJ *o, int *cull)
{
    return objCull(o, cull);
}

/* @ 0x457650 for the callers outside this file (the streams' 0x523830): the object against a camera's own frustum
 * (0x40dc90) and layer; 0 = seen */
int rendObjSeenBy(R3D_CAMERA *cam, R3DOBJ *o, int layer)
{
    FRUSTUM f;
    int cull = 0;
    if (!cam)
        return 1;
    frustumFromCamera(cam, &f);
    return objCullTest(cam, &f, o, &cull, layer);
}

/* @ 0x4575b0  one object by itself: the visibility test, its buffers when it has none yet, the draw */
void rendObjDrawCulled(R3DOBJ *o, int *cull)
{
    if (objCull(o, cull))
        return;
    if (!o->hw)
        rendObjMark(o, 0xffffffffu);
    if (o->nFaces)
        rendObjDraw(o, *cull, 0, o->nFaces);
}

/* @ 0x459f60  a tree: the object (its draw callback, its faces), then its children */
static int treeDraw(R3DOBJ *o, void *param)
{
    int cull = *(int *)param, r;
    r = objCull(o, &cull);
    o->cull = cull;
    if (r == 0) {
        if (o->drawCB)
            o->drawCB(o, o->drawData);
        if (!o->nFaces)
            return objForAllChild(o, treeDraw, &cull);
        if (o->draw & 1) {
            rendQueueBlended(o);
            return objForAllChild(o, treeDraw, &cull);
        }
        r = rendObjDraw(o, cull, 0, o->nFaces);
    }
    if (r == 3)
        return 0;
    if (r == 2)
        return 1;
    return objForAllChild(o, treeDraw, &cull);
}

static float dist3(const float *a, const float *b)
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

/* @ 0x459cd0  an instance: its range (by a 640 x 480 viewport), its bounds against the frustum (or the given
 * result), its draw callback, then the tree within the camera's far distance */
int rendInstDraw(R3DINST *inst, int *cullIn)
{
    R3D_CAMERA *cam = g_rendCam;
    float p[3], e[3], s, s2;
    int c = 0;
    if ((inst->flags & 3) || !inst->root || !cam)
        return 1;
    if (!(inst->flags & 0x4000)) {
        mtxGetPos(inst->matrix, p);
        mtxGetPos(cam->world, e);
        s = cam->vpW * 0.0015625f;
        s2 = cam->vpH * 0.0020833334f;
        if (s2 <= s)
            s = s2;
        if (inst->range * s < dist3(p, e))
            return 1;
    }
    if (!s_caster)                  /* (the casters' pass leaves the "drawn in this view" flag alone) */
        inst->flags |= 0x8000000;
    instUpdate(inst, 0x200);
    if (s_caster) {                 /* (not in the original) */
        mtxGetPos(inst->matrix, p);     /* (its place, with 3 for its size: the bounds may not be made yet) */
        c = dist3(p, s_casterSphere) > 3.0f + s_casterSphere[3];
    } else if (!cullIn) {
        switch (inst->boundType) {
        case 1:
            c = frustumVsAABB(cam, &s_frustum, (const float *)inst->bound);
            break;
        case 2:
            c = frustumVsPrism(cam, &s_frustum, (const PRISM *)inst->bound);
            break;
        case 4:
            c = sphereCull(cam, inst->sphere, inst->sphere[3]);
            break;
        case 6:
            c = frustumVsOBB(cam, &s_frustum, (const float *)inst->bound);
            break;
        }
    } else {
        c = *cullIn;
    }
    if (c == 1)
        return 1;
    if (inst->drawCB)
        inst->drawCB(inst, cam, inst->drawData);
    instUpdate(inst, 0x1c);
    mtxGetPos(cam->world, e);
    if (inst->root && dist3(inst->sphere, e) > cam->zf)
        return 1;
    if (g_rendDrv.instBracket)
        g_rendDrv.instBracket(0);
    if (!g_rendDrv.instFilter || g_rendDrv.instFilter(inst)) {
        inst->root->flags |= 0x200;
        treeUpdate(inst->root, NULL);
        treeDraw(inst->root, &c);
    }
    if (g_rendDrv.instBracket)
        g_rendDrv.instBracket(1);
    return 1;
}

/* @ 0x456e00  the pass's layer (the view's index) */
void rendSetLayer(int layer)
{
    s_layer = layer;
}

/* @ 0x45a070 */
int rendTreeUpdate(R3DOBJ *root)
{
    return treeUpdate(root, NULL);
}

/* @ 0x459f60 */
int rendTreeDraw(R3DOBJ *root, int *cull)
{
    return treeDraw(root, cull);
}

/* @ 0x45c390  far first: b's distance minus a's, stored as a float, then rounded to the nearest integer (fld b;
 * fsub a; fstp; fld; frndint; fistp), so objects less than about half a unit apart compare equal and their order
 * is whatever the original's qsort leaves */
static int __cdecl blendCompare(const void *pa, const void *pb)
{
    float d = ((const BLENDENT *)pb)->dist - ((const BLENDENT *)pa)->dist;
    return (int)lrintf(d);
}

/* @ 0x45c2c0  the distances of the blended objects' prisms from the eye (floats: fsqrt; fstp dword [entry + 8] at
 * 0x45c349), sorted far to near by the original's C runtime qsort 0x54645f (src\core\crtsort.c: not stable, so the
 * build's own qsort would give another order among equals) */
static int blendSort(void)
{
    float eye[3], c[3];
    int i;
    if (!s_blend.n || !g_rendCam)
        return 0;
    mtxGetPos(g_rendCam->world, eye);
    for (i = 0; i < s_blend.n; i++) {
        double dx, dy, dz;
        prismCenter(&s_blend.e[i].obj->prism, c);
        dx = (double)c[0] - eye[0];
        dy = (double)c[1] - eye[1];
        dz = (double)c[2] - eye[2];
        s_blend.e[i].dist = (float)sqrt(dz * dz + dy * dy + dx * dx);
    }
    crtQsort(s_blend.e, (size_t)s_blend.n, sizeof(BLENDENT), blendCompare);
    return 1;
}

/* @ 0x45c1f0 / 0x45c220  the queue (late: only the objects with draw flag 0x10000); what is left */
static int blendDraw(int late)
{
    int i, left = s_blend.n;
    if (!s_blend.n)
        return 0;
    if (late && !s_blend.late)
        return s_blend.n;
    s_blend.late = 0;
    for (i = 0; i < s_blend.n; i++) {
        BLENDENT *e = &s_blend.e[i];
        if (!e->obj) {
            left--;
        } else if (!late || (e->obj->draw & 0x10000)) {
            rendObjDraw(e->obj, e->obj->cull, e->first, e->count);
            left--;
            e->obj = NULL;
        }
    }
    if (!left)
        s_blend.n = 0;
    return left;
}

/* not in the original (modern GhostAlpha, src\game\racers.c): the blended objects queued since the last flush drawn
 * at once (a translucent ghost's own blended parts), without the SSAO step */
void rendFlushBlendedQueue(void)
{
    blendSort();
    if (blendDraw(1) > 0)
        blendDraw(0);
}

/* @ 0x45c130  (RENDS_BLENDED stays set: nothing in the original clears it) */
void rendFlushBlended(void)
{
    /* (SSAO, not in the original: the view's opaque scene is complete here; its occlusion before the blended
     * objects, the water, the particles and the HUD) */
    if (g_modern.ssao && !s_caster && !g_drvReflPass)
        d8SsaoApply(g_modern.ssaoRadius, g_modern.ssaoStrength);
#ifdef RC_NATIVE_RENDER
    if (!s_caster && !g_drvReflPass)    /* (native renderer: the ruts and the other agents' passes after the opaque scene) */
        d8DepthOpaqueDone();
#endif
    rendFlagSet(RENDS_BLENDED);
    blendSort();
    if (blendDraw(1) > 0)
        blendDraw(0);
}
