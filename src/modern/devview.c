/* The developer mode's model viewer (modern, not in the original; -test model <name> or the console's `model`,
 * src\modern\devmode.c). A prototype of the game's scene (one already made, or one converted from a MODL of the
 * database RCCars.sb by gmLoadProto 0x48e710, as the startup models are) is instanced and drawn alone: in the menus
 * the screens close and the model stands on a neutral grey background, seen by the viewer's own camera; in a race
 * it stands 4 m in front of the player's car and view 0's camera orbits it (the level around it as usual). It is
 * drawn as the menus' car preview draws (gmrapv.c: rendCamBegin, rendInstDraw, rendFlushBlended), so it is lit the
 * same way. Interim: no light of the level falls on it (no light map tint), the car models get the menus' carSetup
 * (upgrades 0, paint 0), and the size is the instance's tree bounds (the meshes' boxes through their world
 * matrices).
 * Keys: mouse drag / arrow keys / the pad's right stick turn the camera, the wheel / + - / LB RB zoom (close-up
 * allowed), Space / N the next sequence (animation), B the previous, PgUp / PgDn the previous / next model of the
 * list (the scene's prototypes, then the database's MODLs), Home: the view reset, Esc: closed (the main menu comes
 * back in the menus). */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "gmp.h"
#include "mod.h"
#include "modern.h"
#include "devmode.h"
#include "font.h"
#include "gamefont.h"
#include "rhw.h"
#include "rend.h"
#include "gmview.h"
#include "gmrdlg.h"
#include "r3d_camera.h"
#include "r3dobj.h"
#include "r3dscene.h"
#include "racers.h"
#include "carphys.h"
#include "carsetup.h"
#include "gamepad.h"
#include "roadcar.h"

#define VW_NAMES 512

static R3DINST *s_inst;
static R3D_CAMERA *s_cam;
static int s_inLevel;               /* opened in a race: the level's view 0 is used */
static float s_yaw = 30.0f, s_pitch = 15.0f, s_zoom = 1.0f;
static float s_centre[3], s_radius = 1.0f, s_size[3];
static int s_seq = -1, s_nVerts, s_nFaces, s_nObjs, s_nTex;
static char s_name[0x40];
static char s_names[VW_NAMES][0x40];
static int s_nNames, s_index = -1;
static int s_dragging, s_lastX, s_lastY;

int devViewerActive(void)
{
    return s_inst != NULL;
}

/* ---- the list of models ---- */

static void addName(const char *n)
{
    int i;
    if (!n || !n[0] || s_nNames >= VW_NAMES)
        return;
    for (i = 0; i < s_nNames; i++)
        if (!_stricmp(s_names[i], n))
            return;
    lstrcpynA(s_names[s_nNames++], n, sizeof(s_names[0]));
}

static int collectModl(MODOBJ *o, int msg, void *param)
{
    (void)msg;
    if ((o->cls & 0xff7fffffu) == MOD_MODL)
        addName(o->name);
    return modForAllChild(o, collectModl, param);
}

static void buildList(void)
{
    int i;
    s_nNames = 0;
    if (g_scene && g_scene->protos)
        for (i = 0; i < R3D_PROTOS; i++)
            if (g_scene->protos[i].magic && g_scene->protos[i].name[0])
                addName(g_scene->protos[i].name);
    if (modGetDBRoot())
        modForAllChild(modGetDBRoot(), collectModl, NULL);
}

void devViewerList(const char *filter)
{
    int i, n = 0;
    buildList();
    for (i = 0; i < s_nNames; i++) {
        char lo[0x40], f[0x40];
        int k;
        if (filter) {
            for (k = 0; s_names[i][k] && k < 0x3f; k++)
                lo[k] = (char)tolower((unsigned char)s_names[i][k]);
            lo[k] = 0;
            for (k = 0; filter[k] && k < 0x3f; k++)
                f[k] = (char)tolower((unsigned char)filter[k]);
            f[k] = 0;
            if (!strstr(lo, f))
                continue;
        }
        devConsolePrint("  %s", s_names[i]);
        n++;
    }
    devConsolePrint("%i model(s)%s", n, filter ? " matching" : "");
}

/* ---- the instance ---- */

/* the tree's sizes (the siblings form a ring: objForAll, r3dobj.c 0x44f7f0) */
typedef struct VWCOUNT {
    float mn[3], mx[3];
    TEXTURE *tex[256];
    int nTex, nObjs;
} VWCOUNT;

static int countObj(R3DOBJ *o, void *param)
{
    VWCOUNT *v = (VWCOUNT *)param;
    int f, l, k, c;
    if (!o || v->nObjs > 4096)
        return 1;
    v->nObjs++;
    s_nVerts += o->nVerts;
    s_nFaces += o->nFaces;
    if (o->nVerts > 0 && o->verts && !(o->flags & 0x47))   /* (the vertices through the world matrix; skinned
                                                             * meshes after objSkin; hidden helpers left out) */
        for (c = 0; c < o->nVerts; c++) {
            const float *w = o->world, *p = o->verts[c];
            float q[3];
            for (k = 0; k < 3; k++) {
                q[k] = p[0] * w[k] + p[1] * w[4 + k] + p[2] * w[8 + k] + w[12 + k];
                v->mn[k] = q[k] < v->mn[k] ? q[k] : v->mn[k];
                v->mx[k] = q[k] > v->mx[k] ? q[k] : v->mx[k];
            }
        }
    for (f = 0; f < o->nFaces && o->faces; f++)
        for (l = 0; l < o->faces[f].nLayers && o->faces[f].tex; l++) {
            TEXTURE *t = o->faces[f].tex[l];
            if (!t)
                continue;
            for (k = 0; k < v->nTex && v->tex[k] != t; k++)
                ;
            if (k == v->nTex && v->nTex < 256)
                v->tex[v->nTex++] = t;
        }
    objForAll(o, countObj, param);
    return 1;
}

static void measure(void)
{
    static VWCOUNT v;
    float *mn = v.mn, *mx = v.mx;
    TEXTURE **tex = v.tex;
    int k, nTex;
    memset(&v, 0, sizeof(v));
    for (k = 0; k < 3; k++)
        mn[k] = 1e30f, mx[k] = -1e30f;
    s_nVerts = s_nFaces = 0;
    if (s_inst->root) {                 /* (the root and its siblings' ring, if it has one) */
        R3DOBJ *o = s_inst->root;
        do {
            countObj(o, &v);
            o = o->next;
        } while (o && o != s_inst->root && v.nObjs <= 4096);
    }
    s_nObjs = v.nObjs;
    s_nTex = nTex = v.nTex;
    if (mx[0] < mn[0]) {
        for (k = 0; k < 3; k++)
            mn[k] = s_inst->matrix[12 + k] - 0.5f, mx[k] = s_inst->matrix[12 + k] + 0.5f;
    }
    for (k = 0; k < 3; k++) {
        s_centre[k] = (mn[k] + mx[k]) * 0.5f;
        s_size[k] = mx[k] - mn[k];
    }
    s_radius = 0.5f * sqrtf(s_size[0] * s_size[0] + s_size[1] * s_size[1] + s_size[2] * s_size[2]);
    if (s_radius < 0.05f)
        s_radius = 0.05f;
    logMsg("model viewer: %s: %i object(s), %i vertices, %i faces, %i texture(s), size %.3f x %.3f x %.3f, %i "
           "sequence(s)", s_name, s_nObjs, s_nVerts, s_nFaces, s_nTex, s_size[0], s_size[1], s_size[2],
           s_inst->nSeq);
    for (k = 0; k < nTex && k < 24; k++)
        logLevel(5, "model viewer:   texture %s\n", tex[k]->name);
    for (k = 0; k < nTex; k++)          /* (a level's model in the menus: its textures are not loaded yet; texLoad
                                         * 0x46dcd0 as the loading screen's pictures are; they stay loaded) */
        if (!(tex[k]->state & TEXS_UPLOADED)) {
            logLevel(5, "model viewer:   texture %s loaded\n", tex[k]->name);
            texLoad(tex[k], NULL);
        }
}

/* the matrices, the sequence's pose and the skinned vertices (instUpdate 0x448d50, instBounds 0x44bbb0) */
static void poseUpdate(void)
{
    instMark(s_inst, 8);
    instUpdate(s_inst, s_inst->update | 5);
    instBounds(s_inst);
}

static void destroyInst(void)
{
    if (s_inst && g_scene)
        instDestroy(g_scene, s_inst);
    s_inst = NULL;
}

static int makeInst(const char *name)
{
    R3DPROTO *p;
    int car = -1;
    if (!g_scene)
        return 0;
    p = sceneFindProto(g_scene, name);
    if (!p && modGetDBRoot())
        p = gmLoadProto(modGetDBRoot(), g_scene, name);
    if (!p) {
        logErr("model viewer: no model %s (`models` lists them)", name);
        return 0;
    }
    destroyInst();
    s_inst = instCreate(g_scene, p, NULL);
    if (!s_inst) {
        logErr("model viewer: %s could not be instanced", name);
        return 0;
    }
    lstrcpynA(s_name, p->name, sizeof(s_name));
    objAllocVertNormals(s_inst->root, NULL);
    if (s_inLevel) {                /* 4 m in front of the player's car, turned towards it */
        CARPHYS *c = racersPlayerPhys(0);
        float m[16];
        if (c) {
            carPhysMatrix(c, m);
            instTranslate(s_inst, m[12] + m[8] * 4.0f, m[13], m[14] + m[10] * 4.0f, MTX_POST);
        }
    }
    instUpdate(s_inst, 5);
    objCalcVertNormals(s_inst->root, NULL);
    objSetDirty(s_inst->root, 0xffffffffu);
    if (!_strnicmp(s_name, "Car", 3) && s_name[3] >= '1' && s_name[3] <= '3' && !s_name[4])
        car = s_name[3] - '1';
    if (car >= 0)                   /* (the menus' look: carSetup as the main menu's preview, gmrapv.c) */
        carSetup(1, -1, s_inst, s_inst, car, 0, 0, 0, 0);
    roadcarHideHelpers(s_inst);     /* (the traffic's collision boxes hidden, as the race hides them) */
    s_seq = -1;
    if (s_inst->nSeq > 0) {         /* (a skinned model needs a pose: its first sequence, as the classes do) */
        s_seq = 0;
        instSetSeq(s_inst, 0, 0.0f);
        instEvalSeq(s_inst);
    }
    poseUpdate();
    measure();
    return 1;
}

int devViewerOpen(const char *name)
{
    int i;
    if (!name || !name[0])
        return 0;
    s_inLevel = (g_gameFlags & 0x20) && racersPlayerPhys(0) != NULL;
    if (!makeInst(name))
        return 0;
    if (!s_cam) {
        s_cam = camCreate();
        camSetZn(s_cam, 0.01f);
    }
    if (!s_inLevel && gmpGetTopScreen())
        gmpCloseScreens(0);         /* (the menus go; Esc brings the main menu back) */
    buildList();
    s_index = -1;
    for (i = 0; i < s_nNames; i++)
        if (!_stricmp(s_names[i], s_name))
            s_index = i;
    s_yaw = 30.0f, s_pitch = 15.0f, s_zoom = 1.0f;
    devConsolePrint("model viewer: %s. Drag / arrows / right stick turn, wheel / + - / LB RB zoom, Space / N next "
                    "sequence, B previous, PgUp / PgDn other models, Home resets, Esc closes", s_name);
    return 1;
}

void devViewerClose(void)
{
    int menus = s_inst && !s_inLevel;
    destroyInst();
    if (s_cam) {
        camFree(s_cam);
        s_cam = NULL;
    }
    if (menus && !gmpGetTopScreen() && !(g_gameFlags & 0x30))
        gmpPushScreen(gmrDialogProc, (void *)menuMainProc, 6);
}

static void cycleSeq(int d)
{
    if (!s_inst || s_inst->nSeq <= 0) {
        devConsolePrint("model viewer: %s has no sequences", s_name);
        return;
    }
    s_seq += d;
    if (s_seq >= s_inst->nSeq)
        s_seq = -1;
    if (s_seq < -1)
        s_seq = s_inst->nSeq - 1;
    if (s_seq >= 0) {
        instSetSeq(s_inst, s_seq, 0.0f);
        devConsolePrint("model viewer: sequence %i of %i: %s (%.2f s)", s_seq + 1, s_inst->nSeq,
                        s_inst->seq[s_seq].name, s_inst->seq[s_seq].length);
    } else
        devConsolePrint("model viewer: no sequence (the rest pose of the last one)");
}

static void otherModel(int d)
{
    int tries;
    buildList();
    if (s_nNames <= 0)
        return;
    for (tries = 0; tries < s_nNames; tries++) {
        s_index = (s_index + d + s_nNames) % s_nNames;
        if (makeInst(s_names[s_index]))
            return;
    }
}

void devViewerFrame(float dt)
{
    float x = 0.0f, y = 0.0f;
    unsigned b;
    int fg = platIsForeground();      /* (GetForegroundWindow() == g_hWnd) */
    if (!s_inst)
        return;
    if (s_inLevel && !((g_gameFlags & 0x20) && racersPlayerPhys(0))) {
        s_inst = NULL;              /* (the level went, and its scene's instances with it) */
        devViewerClose();
        return;
    }
    if (padRightStick(0, &x, &y)) {
        s_yaw += x * 120.0f * dt;
        s_pitch -= y * 90.0f * dt;
    }
    b = padButtonsHeld(0);
    if (b & PADB_RB)
        s_zoom *= expf(-1.5f * dt);
    if (b & PADB_LB)
        s_zoom *= expf(1.5f * dt);
    if (fg) {
        if (platKeyDown(VK_LEFT))
            s_yaw -= 90.0f * dt;
        if (platKeyDown(VK_RIGHT))
            s_yaw += 90.0f * dt;
        if (platKeyDown(VK_UP))
            s_pitch += 60.0f * dt;
        if (platKeyDown(VK_DOWN))
            s_pitch -= 60.0f * dt;
        if (platKeyDown(VK_ADD) || platKeyDown(VK_OEM_PLUS))
            s_zoom *= expf(-1.5f * dt);
        if (platKeyDown(VK_SUBTRACT) || platKeyDown(VK_OEM_MINUS))
            s_zoom *= expf(1.5f * dt);
    }
    s_pitch = s_pitch < -89.0f ? -89.0f : s_pitch > 89.0f ? 89.0f : s_pitch;
    s_zoom = s_zoom < 0.02f ? 0.02f : s_zoom > 20.0f ? 20.0f : s_zoom;
    if (s_seq >= 0 && s_inst->nSeq > 0)
        instAdvance(s_inst, dt, 0, NULL);
}

void devViewerCamera(R3D_CAMERA *cam)
{
    float pos[3], dist, yr, pr;
    if (!s_inst || !cam)
        return;
    dist = s_radius * 2.6f * s_zoom + 0.02f;
    yr = s_yaw * 0.017453292f, pr = s_pitch * 0.017453292f;
    pos[0] = s_centre[0] + sinf(yr) * cosf(pr) * dist;
    pos[1] = s_centre[1] + sinf(pr) * dist;
    pos[2] = s_centre[2] + cosf(yr) * cosf(pr) * dist;
    camSetPos(cam, pos[0], pos[1], pos[2]);
    camLookAt(cam, s_centre);
    if (cam == s_cam)
        camSetZn(cam, dist * 0.01f > 0.005f ? dist * 0.01f : 0.005f);
}

void devViewerDraw(void)
{
    const FONT *f = g_fontSmash20 && fontReady(g_fontSmash20) ? g_fontSmash20 : g_sysFont;
    char text[256];
    float r[4];
    if (!s_inst)
        return;
    poseUpdate();
    if (!s_inLevel) {
        camSetFovY(s_cam, 50.0f, (float)g_screenH / (float)(g_screenW > 0 ? g_screenW : 1));
        camSetViewport(s_cam, 0.0f, 0.0f, (float)g_screenW, (float)g_screenH);
        devViewerCamera(s_cam);
        rhwClearRect(1, 1, 0xff5a5f66u, (int)s_cam->vpX, (int)s_cam->vpY,
                     (int)(s_cam->vpX + s_cam->vpW), (int)(s_cam->vpY + s_cam->vpH));
        rendCamBegin(s_cam);
    } else {
        R3D_CAMERA *v = viewCount() > 0 ? viewGet(0) : NULL;
        if (!v)
            return;
        rendCamBegin(v);
    }
    rendInstDraw(s_inst, NULL);
    rendFlushBlended();
    rendCamEnd();
    if (!f || !fontReady(f))
        return;
    _snprintf(text, sizeof(text) - 1, "%s   %i vertices, %i faces, %i objects, %i textures   size %.2f x %.2f x %.2f"
              "   sequence %s%s", s_name, s_nVerts, s_nFaces, s_nObjs, s_nTex, s_size[0], s_size[1], s_size[2],
              s_seq >= 0 ? s_inst->seq[s_seq].name : "-", s_inst->nSeq > 0 ? "" : " (none)");
    text[sizeof(text) - 1] = 0;
    {   /* two lines anchored at the bottom with a margin, the line height of the font at the UI scale, on a dark
         * translucent strip */
        float lh = (float)fontLineHeight(f) * 1.1f;   /* (already at the UI scale, font.c fscale) */
        float margin = lh * 0.5f, top, strip[4];
        if (lh < 14.0f)
            lh = 14.0f;
        top = (float)g_screenH - margin - 2.0f * lh;
        strip[0] = 0.0f, strip[1] = (top - margin * 0.5f) / (float)g_screenH, strip[2] = 1.0f, strip[3] = 1.0f;
        r2dRect(strip, 0x90000000u, 4);
        r[0] = 10.0f, r[1] = top, r[2] = (float)g_screenW - 10.0f, r[3] = top + lh;
        fontDrawTextF(f, text, r, FONT_PROP | FONT_ELLIPSIS, 0xffffffffu);
        r[1] += lh, r[3] += lh;
        fontDrawTextF(f, "drag / arrows turn   wheel / + - zoom   Space next sequence   PgUp / PgDn model   Esc close",
                      r, FONT_PROP | FONT_ELLIPSIS, 0xffc0c0c0u);
    }
}

int devViewerKey(UINT msg, WPARAM wp, LPARAM lp)
{
    if (!s_inst)
        return 0;
    switch (msg) {
    case WM_KEYDOWN:
        switch (wp) {
        case VK_ESCAPE:
            devViewerClose();
            return 1;
        case VK_SPACE:
        case 'N':
            cycleSeq(1);
            return 1;
        case 'B':
            cycleSeq(-1);
            return 1;
        case VK_PRIOR:
            otherModel(-1);
            return 1;
        case VK_NEXT:
            otherModel(1);
            return 1;
        case VK_HOME:
            s_yaw = 30.0f, s_pitch = 15.0f, s_zoom = 1.0f;
            return 1;
        }
        return !s_inLevel;          /* (in the menus nothing else takes the keys) */
    case WM_LBUTTONDOWN:
        if (s_inLevel)
            return 0;
        s_dragging = 1;
        s_lastX = (short)LOWORD(lp), s_lastY = (short)HIWORD(lp);
        platCaptureMouse(1);
        return 1;
    case WM_LBUTTONUP:
        if (s_dragging) {
            s_dragging = 0;
            platCaptureMouse(0);
            return 1;
        }
        return 0;
    case WM_MOUSEMOVE:
        if (s_dragging) {
            int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            s_yaw += (float)(x - s_lastX) * 0.4f;
            s_pitch += (float)(y - s_lastY) * 0.3f;
            s_lastX = x, s_lastY = y;
            return 1;
        }
        return !s_inLevel;
    case WM_MOUSEWHEEL:
        s_zoom *= (short)HIWORD(wp) > 0 ? 0.85f : 1.0f / 0.85f;
        return 1;
    }
    return 0;
}
