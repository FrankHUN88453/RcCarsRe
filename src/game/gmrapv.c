/* GMR_AnimPreview (`&APV`, 0x4a9f80 - 0x4aa3f0): a 3D object turning (60 degrees a second, one angle for all)
 * in the widget's rectangle, seen by its own camera; the main menu shows the three cars with it.
 *
 * The cars are the original's scene instances (0x4dd750): the prototypes Car1 .. Car3 loaded at
 * _GM_INIT_LOAD_MOD, copied by instCreate, their vertex normals computed (0x4507e0 / 0x450b80). They are drawn
 * through the engine like in the original: the camera pass (0x457010 / 0x457060), the instance (0x459cd0) and the
 * blended objects (0x45c130), by the driver's vertex buffers with the hardware transform. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "mem.h"
#include "tex.h"
#include "rhw.h"
#include "rend.h"
#include "drv.h"
#include "mod.h"
#include "gmrwidget.h"
#include "gmrapv.h"
#include "r3d_camera.h"
#include "r3dobj.h"
#include "r3dscene.h"
#include "placeholder.h"
#include "modcars.h"
#ifdef RC_NATIVE_RENDER
#include "menu3d.h"
#endif

typedef struct APVDATA {            /* 0xc bytes */
    R3DINST *obj;                   /* +0x00 */
    R3D_CAMERA *cam;                /* +0x04 */
    int enabled;                    /* +0x08 */
} APVDATA;

R3DINST *g_menuCar[3];              /* 0x14ab01c */
R3DINST *g_menuCar2[3];             /* 0x14aa60c */
R3D_CAMERA *g_menuCam[3];           /* 0x14aaefc */
R3D_CAMERA *g_menuCam2[3];          /* 0x14aa600 */
static float s_angle;               /* 0x149e3e8 degrees */

static const float s_ident[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

/* the instance through the camera into its viewport (0x4a9f80, message 0x265) */
static void drawInst(R3DINST *inst, R3D_CAMERA *cam)
{
    if (!inst || !cam)
        return;
    rendCamBegin(cam);
    rendInstDraw(inst, NULL);
    rendFlushBlended();
    rendCamEnd();
}

/* ---- the widget ---- */

static APVDATA *apv(GMPADDR *a)
{
    return a && a->id == GMR_APV ? (APVDATA *)a->user : NULL;
}

/* @ 0x4aa390  the object turned to the common angle about its own position */
static void turn(R3DINST *o)
{
    float p[3];
    if (!o)
        return;
    p[0] = o->matrix[12], p[1] = o->matrix[13], p[2] = o->matrix[14];     /* 0x4071e0 */
    memcpy(o->matrix, s_ident, sizeof(s_ident));
    instTranslate(o, p[0], p[1], p[2], MTX_POST);
    instRotY(o, s_angle, MTX_PRE);
}

/* @ 0x4a9f80 */
int gmrAnimPreviewProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    APVDATA *d = (APVDATA *)user;
    float r[4], px[4];
    int res = 0;
    if (gmpIsSystemMessage(msg, from, param, user, self, &res))
        return res;
    switch (msg) {
    case GMP_CREATE:
        d = (APVDATA *)memCalloc(1, sizeof(APVDATA));
        if (!d) {
            logLevel(0, "BANIMPREV: No memory\n");
            return 0;
        }
        d->enabled = 1;
        gmpSetUserData(self, d);
        gmpSetRect(self, (const float[4]){0.0f, 0.0f, 1.0f, 1.0f});
        return 1;
    case GMP_DESTROY:
        memFree(d);
        gmpSetUserData(self, NULL);
        return 1;
    case GMP_TIMER:
        if (d && d->obj)
            turn(d->obj);
        return 1;
    case GMP_TIMER_CLASS:           /* one angle for every preview */
        s_angle += g_gmp.dt * 60.0f;
        while (s_angle > 180.0f)
            s_angle -= 360.0f;
        return 1;
    case 4:
    case 0xc:
        return 1;
    case GMP_SET_RECT:              /* the camera's viewport follows the rectangle */
        if (param && d && d->cam) {
            r2dToScreen((const float *)param, px);
            camSetUiViewport(d->cam, px[0], px[1], px[2] - px[0], px[3] - px[1]);
        }
        return 1;
    case 0x265:
        if (!d || !d->obj || !d->cam || !d->enabled)
            return 1;
#ifdef RC_NATIVE_RENDER
        if (menu3dHidesPreview())   /* (native renderer: a mod's 3D menu scene shows the car instead, menu3d.c) */
            return 1;
#endif
        gmpGetColor(self);
        gmpGetRect(self, r);
        r2dToScreen(r, px);
        camSetUiViewport(d->cam, px[0], px[1], px[2] - px[0], px[3] - px[1]);
        rhwClearRect(1, 0, 0, (int)d->cam->vpX, (int)d->cam->vpY,
                     (int)(d->cam->vpX + d->cam->vpW), (int)(d->cam->vpY + d->cam->vpH));
        drawInst(d->obj, d->cam);
        return 1;
    case 0x267:
    case 0x26f:
        gmpAnimColor(self, 3, 0, 0xff, 0.5f, 0, 1);
        return 1;
    case 0x268:
    case 0x270:
        gmpAnimColor(self, 3, 0xff, 0, 0.5f, 0, 1);
        return 1;
    }
    return msg >= GMP_INIT_APP && msg <= GMP_TERM ? 1 : 0;
}

/* @ 0x4aa2c0  the object and its camera (the camera's viewport to the rectangle, its near plane 0.01) */
int gmrApvSet(GMPADDR *a, R3DINST *obj, R3D_CAMERA *cam)
{
    APVDATA *d = apv(a);
    float r[4], px[4];
    if (!d)
        return 0;
    d->obj = obj;
    d->cam = cam;
#ifdef RC_NATIVE_RENDER
    menu3dApvSet(a, obj);           /* (native renderer: the mod's 3D menu scene's turntable follows the choice) */
#endif
    if (cam) {
        gmpGetRect(a, r);
        r2dToScreen(r, px);
        camSetUiViewport(cam, px[0], px[1], px[2] - px[0], px[3] - px[1]);
        camSetZn(cam, 0.01f);
    }
    turn(obj);
    return 1;
}

/* @ 0x4aa360 */
int gmrApvHide(GMPADDR *a, int hide)
{
    APVDATA *d = apv(a);
    if (!d)
        return 0;
    d->enabled = hide == 0;
    return 1;
}

/* the car of a slot (the part of 0x4dd750): an instance of the prototype Car<n>, its vertex normals, its matrices
 * and face normals, the driver's buffers marked; the second car 0.03 forward */
static R3DINST *carInstance(int i)
{
    char name[0x10];
    R3DINST *inst;
    R3DPROTO *p;
    sprintf(name, "Car%i", i + 1);
    p = sceneFindProto(g_scene, name);
    if (!p && g_scene && phOn())    /* (rebuild only: a car model that exists nowhere gets the placeholder, as wide
                                     * as its LOD1 or another car; src\modern\placeholder.c) */
        p = gmLoadProtoPh(NULL, g_scene, name, phCarRef(i));
    inst = instCreate(g_scene, p, NULL);
    if (inst) {
        objAllocVertNormals(inst->root, NULL);
        instUpdate(inst, 5);
        objCalcVertNormals(inst->root, NULL);
        objSetDirty(inst->root, 0xffffffffu);
    } else {
        logLevel(2, "menu car: no prototype %s\n", name);
    }
    if (i == 1 && inst)
        instTranslate(inst, 0.0f, 0.0f, 0.03f, MTX_POST);
    return inst;
}

/* a preview camera: the database's CarPreview<n> (position 0x7080, direction 0x7081) with a 60 degree, 4:3 view */
static R3D_CAMERA *carCamera(int i)
{
    char name[0x20];
    R3D_CAMERA *cam = camCreate();
    MODOBJ *db = modGetDBRoot();
    MODCAMR *c;
    sprintf(name, "CarPreview%i", i + 1);
    c = db ? (MODCAMR *)modFindName(db, name, MOD_CAMR, 0) : NULL;
    if (c && cam) {
        camSetFovY(cam, 60.0f, 0.75f);
        camSetPos(cam, c->pos[0], c->pos[1], c->pos[2]);
        camLookDir(cam, c->dir);
    }
    return cam;
}

/* the cars and their cameras (the part of 0x4dd750): two sets, the menu's and the second screen's */
int menuCarsLoad(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (!g_menuCar[i])
            g_menuCar[i] = carInstance(i);
        if (!g_menuCar2[i])
            g_menuCar2[i] = carInstance(i);
        if (!g_menuCam[i])
            g_menuCam[i] = carCamera(i);
        if (!g_menuCam2[i])
            g_menuCam2[i] = carCamera(i);
    }
    return 1;
}

void menuCarsUnload(void)
{
    int i;
    modCarPreviewFree();                /* (modern added cars: their previews are the scene's too) */
#ifdef RC_NATIVE_RENDER
    menu3dCarsGone();
#endif
    for (i = 0; i < 3; i++) {
        if (g_scene) {
            instDestroy(g_scene, g_menuCar[i]);
            instDestroy(g_scene, g_menuCar2[i]);
        }
        g_menuCar[i] = g_menuCar2[i] = NULL;
        camFree(g_menuCam[i]);
        camFree(g_menuCam2[i]);
        g_menuCam[i] = g_menuCam2[i] = NULL;
    }
}
