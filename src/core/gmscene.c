/* The scene on the screen: the views (0x487190 - 0x4873c0) and GMR_StatScene ('&SCN' 0x2713, class procedure
 * 0x4804a0, registered at _GM_INIT_INTERFACE_SCN, its address made by _GM_INIT_REND_SYS 0x48f350). The race screen
 * puts the address into its group and shows it, so every frame the dialog passes GMP_RENDER to it as
 * GMP_RENDER_ITEM, and it draws each view (0x480830): the camera pass, the level's static environment with the fog
 * of VIDEO_UseFog / VIDEO_Fog (0x45a000), the game objects (broadcast 0x68 with the camera), the blended objects
 * and the address's fade.
 * The projected light / shadow sources (src\render\shd.c): shdInit / shdTerm with the class's 0x69 / 0x6a,
 * shdInitMap / the map's end with 0x6b / 0x6c, the frame's mark before the views and the drop after them.
 * Not in the original: with RcCarsRe.ini Shadows=realtime each view first draws its shadow map (rtShadowView after
 * the camera pass has begun, src\modern\rtshadow.c); with Reflections=realtime the realtime cube's faces and the
 * water's mirror before the view's camera pass (src\modern\reflect.c); with PointLights=1 (experimental) the
 * view's lamps after its shadow map (src\modern\ptlight.c). With VR (src\modern\vr.c) the race screen's single view
 * is drawn once per eye (drawViewVr): the view's camera moved to the eye (the race camera's pose as the rig, the
 * head's pose relative to the recentred one on top) with the eye's asymmetric field of view, into the eye's target
 * (d3d8emu.c); the
 * second eye takes the first eye's shadow map and reflection cubes, its water mirror is its own.
 * With Video / VIDEO_Detailer the environment's detail pass follows it without fog (0x480e50, drawDetail; the
 * settings of Settings\Detail at the level's start, 0x480a70).
 * At a level's start Config.gm's REND_ZMin / REND_ZMax go to the driver (0x46f570), at its end REND_ZMinStd /
 * REND_ZMaxStd; the driver keeps them unread and only switches the z buffer on (rhw.c, drv.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "rhw.h"
#include "rend.h"
#include "r3d_camera.h"
#include "r3dobj.h"
#include "r3dscene.h"
#include "gmview.h"
#include "lvlobj.h"
#include "gmload.h"
#include "volume.h"
#include "shd.h"
#include "modern.h"
#include "rtshadow.h"
#include "texdepth.h"
#include "reflect.h"
#include "ptlight.h"
#include "race.h"
#include "vr.h"
#include "racers.h"
#include "wspl.h"
#include "weather.h"
#include "ufo.h"
#include "night.h"
#include "drv.h"
#include "tex.h"
#include "settings.h"
#include "geom.h"
#ifdef RC_NATIVE_RENDER
#include "menu3d.h"
#ifdef RC_NATIVE_RENDER
#include "nveg.h"
#include "nload.h"
#include "nwin.h"
#include "nrain.h"
#endif
#endif

#define MAX_VIEWS 10

GMPADDR *g_sceneAddr;               /* 0x147ff3c */
static int s_nViews;                /* 0x1486818 */
static GMVIEW *s_views[MAX_VIEWS];  /* 0x148681c */

static const float s_fullRect[4] = {0.0f, 0.0f, 1.0f, 1.0f};   /* 0x564830 */
static int s_vrEye = -1;            /* VR: the eye being drawn (-1: none; 1: the first eye's maps are taken) */

/* @ 0x487190  view index (0 .. 9; the ones before it must exist) over the rectangle; an existing one is returned */
R3D_CAMERA *viewCreate(const float *rect, int index)
{
    R3D_CAMERA *tmp;
    GMVIEW *v;
    if (index < 0 || index >= MAX_VIEWS)
        return NULL;
    if (s_views[index])
        return &s_views[index]->cam;
    if (index >= 1 && !s_views[index - 1])
        return NULL;
    if (!(tmp = camCreate()))
        return NULL;
    camSetViewport(tmp, rect[0], rect[1], rect[2] - rect[0], rect[3] - rect[1]);
    v = (GMVIEW *)memCalloc(1, sizeof(GMVIEW));
    if (!v) {
        camFree(tmp);
        return NULL;
    }
    memcpy(&v->cam, tmp, sizeof(R3D_CAMERA));
    camFree(tmp);
    v->owner = NULL;
    v->ownerParam = NULL;
    v->index = index;
    s_views[index] = v;
    s_nViews = index + 1;
    return &v->cam;
}

/* @ 0x487280  only the last view can go */
int viewDestroy(R3D_CAMERA *view)
{
    int i;
    if (!view)
        return 0;
    for (i = 0; i < s_nViews; i++)
        if (s_views[i] && &s_views[i]->cam == view) {
            if (i < s_nViews - 1 && s_views[i + 1])
                return 0;
            memFree(s_views[i]);
            s_views[i] = NULL;
            s_nViews--;
            return 1;
        }
    return 0;
}

/* @ 0x4872f0 */
int viewCount(void)
{
    return s_nViews;
}

/* @ 0x487300 */
R3D_CAMERA *viewGet(int index)
{
    if (index >= 0 && index < s_nViews && s_views[index])
        return &s_views[index]->cam;
    return NULL;
}

/* the view record of its camera (the camera is the record's first field) */
static GMVIEW *viewOf(R3D_CAMERA *view)
{
    return (GMVIEW *)view;
}

/* @ 0x487320  the address that moves the view: it takes focus slot 12 + the view's index (GMP_SET_FOCUS to it) */
int viewSetOwner(R3D_CAMERA *view, GMPADDR *addr, void *param)
{
    GMVIEW *v = viewOf(view);
    if (!v || !gmpSetFocus(addr, v->index + 0xc, param))
        return 0;
    v->ownerParam = param;
    v->owner = addr;
    return 1;
}

/* @ 0x487370  the view's owner: the holder of focus slot 12 + index now */
GMPADDR *viewGetOwner(R3D_CAMERA *view, void **param)
{
    GMVIEW *v = viewOf(view);
    GMPADDR *a;
    if (!v)
        return NULL;
    a = gmpGetFocus(v->index + 0xc);
    if (a != v->owner) {
        v->owner = a;
        v->ownerParam = NULL;
    }
    if (param)
        *param = v->ownerParam;
    return a;
}

/* @ 0x4873c0  the view an address owns (the original takes the game object and compares its address, +0xf4) */
R3D_CAMERA *viewFindByOwner(GMPADDR *addr)
{
    int i;
    if (!addr)
        return NULL;
    for (i = 0; i < s_nViews; i++)
        if (s_views[i] && s_views[i]->owner == addr)
            return &s_views[i]->cam;
    return NULL;
}

/* @ 0x45a000  the static environment's tree through the camera pass */
static int drawEnv(R3DSCENE *s)
{
    int cull = 0;
    if (!s || !s->env)
        return 0;
    s->env->flags |= 0x200;
    rendTreeUpdate(s->env);
    return rendTreeDraw(s->env, &cull);
}

static int fogOn(void)
{
    int v;
    return cfgGetInt(NULL, "VIDEO_UseFog", &v) && v && cfgGetInt("Video", "VIDEO_Fog", &v) && v;
}

/* 0x4805b8 / 0x480661: the two integer variables, when both exist, to the driver's depth range (0x46f570) */
static void zRangeFromConfig(const char *minKey, const char *maxKey)
{
    int zmin, zmax;
    if (cfgGetInt(NULL, minKey, &zmin) && cfgGetInt(NULL, maxKey, &zmax))
        rhwSetZRange((float)zmin, (float)zmax);
}

/* ---- the environment's detail pass (VIDEO_Detailer) ---- */

static TEXTURE *s_detTex[6];        /* 0x147ff48 `detailer`, `detailer2` .. `detailer6` */
static float s_detLodBias[6];       /* 0x147ff60 */
static float s_detScale[6];         /* 0x147ff78 */
static unsigned s_detTF[6];         /* 0x147ff90 TEXTUREFACTOR */
static float s_detDist;             /* 0x147ffa8 DistObj */
static float s_detEye[3];           /* 0x147ffac the view's eye */
static int s_detLogged;            /* (the rebuild's log) */
static int s_detMask;               /* 0x566a94 the view's index (the objects' +0x0c bit) */

float prismDist(const R3DPRISM *p, const float *e);     /* 0x412970 (distance part; game/water.c) */

/* a slider of Settings\Detail (0x404770(3, "Detail", key)) clamped to [lo, hi] and scaled: below lo gives
 * below, above hi gives above, else v x mul + add (the original's fcomp chains; its fabs(hi) < 1e-6 test of the
 * range's constant never holds) */
static int detSlider(const char *key, float lo, float hi, float below, float above, float mul, float add, float *out)
{
    int v;
    float f;
    if (!setGetInt("Detail", key, &v))
        return 0;
    f = (float)v;
    *out = f < lo ? below : f > hi ? above : f * mul + add;
    return 1;
}

/* @ 0x480a70  the detail settings at the level's start (GMP_INIT_MAP after the environment's buffers, 0x480640):
 * per detail i = 0 .. 5 (keys "LODBias", "Density", "Scale" for 0, "LODBias<i+1>" .. for the others) the texture
 * (looked up once), the LOD bias (0 .. 100 -> -2 .. 2), the density d (0 .. 256 -> 0 .. 1) as the TEXTUREFACTOR
 * (alpha d x 255, colour (1 - d) x 128: so d = 0 leaves the frame as it is and d = 1 doubles the detail texture's
 * colour over it), the scale (0 .. 100 -> 0 .. 10); then DistObj (0 .. 1000 -> 0 .. 100). A missing key logs and stops (0). Interim: the textures are looked up again at every level (the
 * original keeps the first non-NULL ones). */
static int detailLoad(void)
{
    char key[32];
    int i;
    float d;
    for (i = 0; i < 6; i++) {
        if (i == 0)
            strcpy(key, "detailer");
        else
            sprintf(key, "detailer%d", i + 1);
        s_detTex[i] = texFind(key);
        if (i == 0)
            strcpy(key, "LODBias");
        else
            sprintf(key, "LODBias%d", i + 1);
        if (!detSlider(key, 0.0f, 100.0f, -2.0f, 2.0f, 0.04f, -2.0f, &s_detLodBias[i])) {
            logErr("rendRenderEnvirDetail: can't find 'LODBias' key in settings file: Detail.crs");
            return 0;
        }
        if (i == 0)
            strcpy(key, "Density");
        else
            sprintf(key, "Density%d", i + 1);
        if (!detSlider(key, 0.0f, 256.0f, 0.0f, 1.0f, 0.00390625f, 0.0f, &d)) {
            logErr("rendRenderEnvirDetail: can't find 'Density' key in settings file: Detail.crs");
            return 0;
        } else {
            unsigned c = (unsigned)(int)((1.0f - d) * 128.0f) & 0xff, a = (unsigned)(int)(d * 255.0f);
            s_detTF[i] = ((a << 8 | c) << 8 | c) << 8 | c;
        }
        if (i == 0)
            strcpy(key, "Scale");
        else
            sprintf(key, "Scale%d", i + 1);
        if (!detSlider(key, 0.0f, 100.0f, 0.0f, 10.0f, 0.1f, 0.0f, &s_detScale[i])) {
            logErr("rendRenderEnvirDetail: can't find 'Scale' key in settings file: Detail.crs");
            return 0;
        }
    }
    if (!detSlider("DistObj", 0.0f, 1000.0f, 0.0f, 100.0f, 0.1f, 0.0f, &s_detDist)) {
        logErr("rendRenderEnvirDetail: can't find 'DistObj' key in settings file: Detail.crs");
        return 0;
    }
    logLevel(5, "DETAIL: textures %s %s %s %s %s %s, LOD bias %g, scale %g, TEXTUREFACTOR 0x%08x, DistObj %g\n",
             s_detTex[0] ? "y" : "-", s_detTex[1] ? "y" : "-", s_detTex[2] ? "y" : "-", s_detTex[3] ? "y" : "-",
             s_detTex[4] ? "y" : "-", s_detTex[5] ? "y" : "-", (double)s_detLodBias[0], (double)s_detScale[0],
             s_detTF[0], (double)s_detDist);    /* (the rebuild's log) */
    return 1;
}

/* @ 0x480ef0  the object draw of the detail pass: not for an object outside the view (cull 1), nor for one
 * without the view's bit in +0x0c, nor for one whose prism is DistObj or more from the eye (0x412970) */
static int detailObjDraw(R3DOBJ *o, int cull, int first, int count)
{
    (void)first, (void)count;
    if (cull == 1)
        return 0;
    if (s_detMask >= 0 && !((unsigned)o->id & 1u << s_detMask))
        return 0;
    if (s_detDist - 1e-6f < prismDist(&o->prism, s_detEye))
        return 0;
    if (s_detLogged < 8) {          /* (the rebuild's log) */
        s_detLogged++;
        logLevel(5, "DETAIL: pass over %s\n", o->name);
    }
    return drvObjDrawDetail(o, s_detTex, s_detLodBias, s_detScale, s_detTF);
}

/* @ 0x480e50  the detail pass over the environment with Video / VIDEO_Detailer on: the eye, the view's bit, the
 * renderer's driver table saved (0x456be0) and its object draw replaced (0x456e50), the driver's states (0x466ae0),
 * the environment's tree again (0x459f60), the states and the table back. As in the original the tree's walk also
 * queues the environment's blended objects (0x45c0e0) a second time, so with the detailer on they are drawn twice
 * in the blended pass. */
static void drawDetail(R3DSCENE *s, R3D_CAMERA *cam, int index)
{
    RENDDRIVER saved;
    unsigned bias;
    int v, cull = 0;
    if (!cfgGetInt("Video", "VIDEO_Detailer", &v) || !v || !s || !s->env)
        return;
    mtxGetPos(cam->world, s_detEye);
    s_detMask = index;
    saved = g_rendDrv;
    g_rendDrv.objDraw = detailObjDraw;
    if (drvDetailBegin(&bias)) {
        rendTreeDraw(s->env, &cull);
        drvDetailEnd(bias);
    }
    g_rendDrv = saved;
}

#ifdef RC_NATIVE_RENDER
/* a test aid (native renderer, rebuild only): RCCARSRE_FIXCAM=<eye x y z> <target x y z> <fov y> puts the first view's camera
 * at a fixed pose, so a race frame can be compared with the 3D menu's frame of the same level from the same spot;
 * gmwin.c sets it after the owner's 0x66, so the frame's 0x67 tests (the water's levels of detail) see it too */
int gmSceneFixCam(R3D_CAMERA *cam, int index)
{
    static int have = -1;
    static float v[7];
    if (have < 0) {
        const char *e = getenv("RCCARSRE_FIXCAM");
        char *end;
        int n = 0;
        while (e && n < 7) {            /* (the numbers apart by commas, spaces or semicolons) */
            while (*e == ',' || *e == ' ' || *e == ';')
                e++;
            v[n] = (float)strtod(e, &end);
            if (end == e)
                break;
            e = end, n++;
        }
        have = n == 7;
    }
    if (!have || index != 0 || !cam)
        return 0;
    camSetFovY(cam, v[6], cam->vpW > 0.0f ? cam->vpH / cam->vpW : 0.75f);
    camSetPos(cam, v[0], v[1], v[2]);
    camLookAt(cam, v + 3);
    camUpdate(cam);
    return 1;
}

#endif
/* @ 0x480830  one view: the camera pass with the environment, the game objects (0x68), the blended objects and
 * the scene's fade; the views after the first clear their rectangle first */
static void drawView(R3D_CAMERA *cam, int index)
{
    int fog, i, moved = 0;
    unsigned c;
    R3D_CAMERA saved;
    /* GMP_RENDER is a shared broadcast for the scene and the 2D HUD. Suspend the fitted UI canvas for the entire
     * world-camera pass: realtime reflection cameras, the sun/lens flare and projected screen-space effects all
     * need the physical target coordinates, not the UI's 4:3 offset. */
    r2dUiSuspendBegin();
#ifdef RC_NATIVE_RENDER
    if (nloadBusy()) {              /* (the warm-up's hidden views have places of their own: no test aid moves them) */
        saved = *cam;
        moved = 1;
    }
#endif
    if (!moved && g_modern.pointLights)     /* (a test aid of the point lights, off unless RCCARSRE_PTLCAM is set) */
        moved = ptLightCamAid(cam, index, &saved);
    if (!moved)                     /* (a test aid of the night, off unless RCCARSRE_NIGHTCAM is set) */
        moved = nightCamAid(cam, index, &saved);
    if (!moved)                     /* (a test aid of the shadows, off unless RCCARSRE_PEOPCAM is set) */
        moved = rtShadowCamAid(cam, index, &saved);
    if (index > 0) {
        int x0 = (int)cam->vpX, y0 = (int)cam->vpY;
        rhwClearRect(1, 1, 0x4f4f4f7fu, x0, y0, (int)((float)x0 + cam->vpW), (int)((float)y0 + cam->vpH));
    }
    if (g_modern.reflections == REFL_REALTIME) {    /* not in the original: the realtime cube, the water's mirror */
        rhwSetOptions(0x20000, fogOn());    /* (fogged as the view: the scene's fog by its own distance) */
        reflViewEye(cam, index, s_vrEye != 1);
    }
    rendCamBegin(cam);
    {   /* (a test aid: the level export keeps the view's camera, src/modern/lvlexport.c) */
        extern void lvlExportCamera(const struct R3D_CAMERA *c);
        lvlExportCamera(cam);
    }
    rendSetLayer(index);
    if (g_modern.shadows == SHADOWS_REALTIME) { /* not in the original: the view's shadow map (rtshadow.c) */
        if (s_vrEye == 1)
            rtShadowViewAgain();    /* (VR's second eye: the first eye's map) */
        else
            rtShadowView(cam);
    }
    if (ptLightWanted())            /* not in the original: the view's lamps (ptlight.c), the night's (night.c) */
        ptLightView(cam);
#ifdef RC_NATIVE_RENDER
    menu3dViewLights();             /* (native renderer: the 3D menu's view: its scene's lights) */
#endif
    fog = fogOn();
    rhwSetOptions(0x20000, fog);
#ifdef RC_NATIVE_RENDER
    nrainGroundBegin(index);        /* (native renderer, [Weather] Rain3D: the drops' rings in the puddles, nrain.c) */
#endif
    drawEnv(g_scene);
    if (fog)                        /* 0x480929: the detail pass draws without fog */
        rhwSetOptions(0x20000, 0);
    drawDetail(g_scene, cam, index);    /* 0x48094a: the view's index (+0x23c) */
    if (fog)
        rhwSetOptions(0x20000, 1);
    if (g_scene)
        for (i = 0; i < R3D_INSTANCES; i++)
            if (g_scene->instances[i].magic)
                g_scene->instances[i].flags &= ~0x8000000u;
#ifdef RC_NATIVE_RENDER
    nrainViewBegin(cam, index);     /* (native renderer: the test aid RCCARSRE_CARTILT, nrain.c) */
#endif
    gmpBroadcastMsg(0x68, cam, 0x20);
#ifdef RC_NATIVE_RENDER
    menu3dViewObjects();            /* (native renderer: the 3D menu's view: its models, props, cars) */
#endif
    rhwSetOptions(0x1000000, 0);
#ifdef RC_NATIVE_RENDER
    nvegView(cam, index);           /* (native renderer, [Nature] Grass: the view's 3D grass, nveg.c) */
    nwinView(cam, 0);               /* (native renderer, [Lighting] LampLights: the houses' lit windows, nwin.c) */
#endif
    rendFlushBlended();
#ifdef RC_NATIVE_RENDER
    nwinView(cam, 1);               /* (... the painted towns', their pictures are in the blended queue) */
#endif
    racersDrawGhosts(cam);          /* not in the original: [Cars] GhostAlpha's see-through ghost cars */
    ufoViewDraw(cam, index, s_vrEye != 1);  /* not in the original: the extension mod's PS2 UFOs (ufo.c) */
    weatherViewRain(cam, index, s_vrEye != 1);  /* not in the original: the Quick race's rain (weather.c) */
    if (ptLightWanted())
        ptLightViewEnd();
#ifdef RC_NATIVE_RENDER
    menu3dViewLightsEnd();
#endif
    nightViewGlow(cam);             /* not in the original: the night's moon and the cars' lamps (night.c) */
    if (g_modern.shadows == SHADOWS_REALTIME)
        rtShadowViewEnd();
    c = gmpGetColor(g_sceneAddr);
    if (c & 0xff000000u)
        r2dRect(s_fullRect, c & 0xff000000u, 4);
    rhwSetOptions(0x1000000, 1);
    rhwSetOptions(0x1000000, 0);
    rhwSetOptions(0x20000, 0);
    rendCamEnd();
    if (nightOn())                  /* (not in the original: the night's light off for what is drawn over the view) */
        d8NightLight(NULL);
    weatherViewVeil(cam);           /* (not in the original: the rain's darker light, the storm's lightning) */
    d8PostFx();                     /* (not in the original: tone mapping and bloom over the finished view, before the HUD) */
    rhwSetOptions(0x1000000, 1);
    if (g_modern.reflections == REFL_REALTIME)
        reflViewEnd(index);
    if (moved)
        *cam = saved;
    r2dUiSuspendEnd();
}

#ifdef RC_NATIVE_RENDER
/* native renderer (rebuild only): the race's views drawn while the level loads, under the loading screen (nload.c): what the
 * scene's GMP_RENDER_ITEM does */
void gmSceneWarmDraw(void)
{
    int i;
    shdMark(g_scene);
    if (g_modern.pointLights)
        ptLightFrame();
    for (i = 0; i < viewCount(); i++)
        if (viewGet(i))
            drawView(viewGet(i), i);
    shdDropAllSources();
}

/* native renderer (rebuild only): the 3D menu's view (menu3d.c, a view the menu made) drawn by the race's view draw */
void gmSceneDrawMenuView(R3D_CAMERA *view)
{
    if (view)
        drawView(view, 0);
}

#endif
/* VR (not in the original): the race screen with one view is drawn in stereo */
int sceneVrWanted(void)
{
    int i;
    if (viewCount() != 1 || !viewGet(0))
        return 0;
    for (i = g_gmp.nScreens - 1; i >= 0; i--) {     /* the race screen, nothing over it that hides it */
        GMPGROUP *g = g_gmp.screens[i];
        if (!g || !g->addr)
            continue;
        if (g->addr->proc == raceScreenProc)
            return 1;
        if (g->flags & GMPS_HIDE_BELOW)
            return 0;
    }
    return 0;
}

/* VR: a screen over the race screen (the pause menu, the results, a message box): the menu quad */
int sceneVrMenu(void)
{
    GMPGROUP *g = gmpGetTopScreen();
    return g && g->addr && g->addr->proc != raceScreenProc;
}

/* VR: view 0 once per eye into the eyes' targets; the view's camera is the eye's while it is drawn (the game's
 * objects read the view through it), the 2D screen size the eye's (the scene's fade) */
static float s_vrHead[16];          /* VR: the head (the eyes' mean place, the first eye's axes), for the sound */
static int s_vrHeadOk;

/* VR: the head's camera-to-world matrix of the last frame drawn (the sound's listener, src\sound\sound.c), NULL
 * when VR did not draw */
const float *sceneVrHead(void)
{
    return s_vrHeadOk ? s_vrHead : NULL;
}

static void drawViewVr(R3D_CAMERA *cam)
{
    R3D_CAMERA saved = *cam;
    int e, w, h, sw = g_screenW, sh = g_screenH, k;
    s_vrHeadOk = 0;
    for (e = 0; e < 2; e++) {
        if (!vrEyeSetup(e, cam, &saved, &w, &h) || !d8VrEyeBegin(e, w, h)) {
            *cam = saved;
            break;
        }
        if (e == 0)
            memcpy(s_vrHead, cam->world, sizeof(s_vrHead));
        else {
            for (k = 12; k < 15; k++)
                s_vrHead[k] = (s_vrHead[k] + cam->world[k]) * 0.5f;
            s_vrHeadOk = 1;
        }
        r2dSetScreen(w, h);
        s_vrEye = e;
        drawView(cam, 0);
        s_vrEye = -1;
        r2dSetScreen(sw, sh);
        d8VrEyeEnd(e);
        *cam = saved;
    }
}

/* @ 0x480a20  the tree's buffers made again */
static int remakeBuffers(R3DOBJ *o, void *param)
{
    rendObjMark(o, 0xffffffffu);
    rendObjUpdate(o);
    return objForAllChild(o, remakeBuffers, param);
}

/* @ 0x457930  the tree's driver data released */
static int releaseBuffers(R3DOBJ *o, void *param)
{
    if (g_rendDrv.objRelease)
        g_rendDrv.objRelease(o);
    if (g_rendDrv.shaderProc)
        g_rendDrv.shaderProc(3, o, -1);
    return objForAllChild(o, releaseBuffers, param);
}

/* @ 0x4804a0  GMR_StatScene */
int gmrStatSceneProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    int res = 0, i;
    (void)from;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        gmpSetRect(self, s_fullRect);
        return 1;
    case GMP_RENDER_ITEM:
        shdMark(g_scene);           /* 0x4806e6: the frame's sources reach their meshes */
        if (g_modern.pointLights)   /* not in the original */
            ptLightFrame();
        rtShadowFrame();            /* (a test aid, off unless RCCARSRE_SSAOTOGGLE / RCCARSRE_CASTTOGGLE is set) */
        texDepthFrame();            /* (a test aid, off unless RCCARSRE_TDTOGGLE is set) */
        for (i = 0; i < viewCount(); i++) {
            R3D_CAMERA *cam = viewGet(i);
            if (cam && i == 0 && d8VrWorld())
                drawViewVr(cam);    /* (VR: the race in stereo) */
            else if (cam) {
                if (i == 0)
                    s_vrHeadOk = 0;
                drawView(cam, i);
            }
        }
        shdDropAllSources();        /* 0x48071a */
        return 1;
    case GMP_INIT_APP:              /* 0x48057d: the class's message (no address) */
        if (!self && !shdInit())
            return 0;
        return 1;
    case GMP_TERM_APP:              /* 0x48059c */
        if (!self)
            shdTerm();
        return 1;
    case GMP_INIT_MAP:              /* the level's environment gets its buffers and its detail settings */
        if (self)                   /* 0x4805b8 */
            zRangeFromConfig("REND_ZMin", "REND_ZMax");
        if (self && g_scene && !shdInitMap(g_scene))    /* 0x48061e: the sources' mark arrays */
            return 0;
        if (self && g_scene && g_scene->env) {
            envTraceInit();         /* interim place of 'GSYS' 0x6b (0x4a4135 -> 0x52b610): the tyre marks */
            envTreesInit();         /* 0x52c520 */
            envHatchSmokeInit();    /* 0x52b8c0 */
            envRadarInit();         /* 0x52b950 */
            envSubmarineInit();     /* 0x52c280 */
            remakeBuffers(g_scene->env, NULL);
            detailLoad();           /* 0x480640 */
        }
        if (self && g_scene)        /* not in the original: Shadows=realtime's light and darkness for the level */
            rtShadowLevel();
        if (self && g_scene)        /* not in the original: texture depth's light for the level */
            texDepthLevel();
#ifdef RC_NATIVE_RENDER             /* (native renderer preview: the mods' lights, rc.addLight, whatever PointLights says) */
        if (self && g_scene)        /* not in the original: the level's lamps (PointLights=1), the mods' lights */
            ptLightLevel();
#else
        if (self && g_scene && g_modern.pointLights)    /* not in the original: the level's lamps */
            ptLightLevel();
#endif
        if (self && gmGetMap())     /* interim place of the address 0x481970's 0x6b: the level's volumes */
            volRegLoad(gmGetMap()->model ? gmGetMap()->model : gmGetMap()->root);
        return 1;
    case GMP_TERM_MAP:
        if (self)
            rtShadowLevelEnd();     /* not in the original */
#ifdef RC_NATIVE_RENDER
        if (self)
            nloadLevelGone(0);      /* (native renderer, src\native\nload.c) */
        if (self)
            ptLightLevelEnd();
#else
        if (self && g_modern.pointLights)
            ptLightLevelEnd();
#endif
        if (self)
            shdTermMap();           /* 0x48065c */
        if (self)                   /* 0x480661 */
            zRangeFromConfig("REND_ZMinStd", "REND_ZMaxStd");
        if (self)
            volRegFree();           /* interim place of 0x481970's 0x6c */
        if (self)
            envAnimTerm();          /* interim place of 'GSYS' 0x6c (0x4a4167 / 0x4a416c: 0x52b9b0, 0x52c2e0) */
        if (self && g_scene && g_scene->env)
            releaseBuffers(g_scene->env, NULL);
        return 1;
    case 2:
    case 4:
    case GMP_TIMER_CLASS:
    case GMP_INIT:
    case GMP_TERM:
    case 0x7d:
    case 0x85:
        return 1;
    }
    return 0;
}

/* the part of _GM_INIT_REND_SYS 0x48f350: the address (flags 0x2002, the class procedure) */
int gmSceneCreateAddress(void)
{
    g_sceneAddr = gmpCreateAddress(GMP_FOURCC('&', 'S', 'C', 'N'), 0x2713, 0x2002, NULL, NULL, 0);
    return g_sceneAddr != NULL;
}
