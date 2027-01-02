/* Renderer camera (r3d, 0x406xxx). Field names are descriptive; offsets are from the original code. */
#ifndef R3D_CAMERA_H
#define R3D_CAMERA_H

#include <stddef.h>
#include "rc_base.h"

typedef struct R3D_CAMERA {
    float world[16];        /* 0x000 camera-to-world, rows orthonormalised by camUpdate */
    float view[16];         /* 0x040 world-to-camera (orthonormal inverse of world) */
    float proj[16];         /* 0x080 the projection of the last driver camera begin (0x462a20) */
    float screen[16];       /* 0x0c0 projection space -> viewport pixels (0x462a20) */
    uint8_t _unk100[0x40];
    float fovY;             /* 0x140 radians */
    float fovX;             /* 0x144 radians */
    float sinHalfY;         /* 0x148 sin / cos of half the fields of view */
    float cosHalfY;         /* 0x14c */
    float sinHalfX;         /* 0x150 */
    float cosHalfX;         /* 0x154 */
    float nearZ;            /* 0x158 */
    float zn;               /* 0x15c the projection's near and far planes (1, 100000) */
    float zf;               /* 0x160 also the drawing distance of the instances */
    int32_t nCorners;       /* 0x164 4 */
    float corners[4][2];    /* 0x168 near-plane window corners: (x,y) (x+w,y) (x+w,y+h) (x,y+h) */
    uint8_t _unk188[0x80];
    float winX, winY;       /* 0x208 near-plane window origin */
    float winW, winH;       /* 0x210 near-plane window size */
    float vpX, vpY;         /* 0x218 viewport origin (pixels) */
    float vpW, vpH;         /* 0x220 viewport size (pixels) */
    float scaleX, scaleY;   /* 0x228 vpW / winW, vpH / winH */
    uint32_t flags;         /* 0x230 1 */
} R3D_CAMERA;

typedef char r3d_camera_layout_check[(offsetof(R3D_CAMERA, fovY) == 0x140 && offsetof(R3D_CAMERA, nearZ) == 0x158 &&
                                      offsetof(R3D_CAMERA, corners) == 0x168 && offsetof(R3D_CAMERA, winX) == 0x208 &&
                                      offsetof(R3D_CAMERA, scaleY) == 0x22c && sizeof(R3D_CAMERA) == 0x234) ? 1 : -1];

R3D_CAMERA *camCreate(void);                                            /* 0x405d00 */
void camFree(R3D_CAMERA *cam);                                          /* 0x405d30 */
void camInit(R3D_CAMERA *cam);                                          /* 0x405d40 */
void camSetWinX(R3D_CAMERA *cam, float x, float w);                     /* 0x405dc0 */
void camSetWinY(R3D_CAMERA *cam, float y, float h);                     /* 0x405e20 */
void camSetFovY(R3D_CAMERA *cam, float fovYDeg, float aspect);          /* 0x405e80 aspect = height / width */
void camSetFovX(R3D_CAMERA *cam, float fovXDeg, float aspect);          /* 0x405f70 */

void camSetViewport(R3D_CAMERA *cam, float x, float y, float w, float h);
/* A viewport whose rectangle was computed in the logical UI canvas (menu previews / HUD cameras). */
void camSetUiViewport(R3D_CAMERA *cam, float x, float y, float w, float h);
void camSetWindow(R3D_CAMERA *cam, float x, float y, float w, float h);
void camSetZn(R3D_CAMERA *cam, float zn);
void camSetZf(R3D_CAMERA *cam, float zf);
void camSetNear(R3D_CAMERA *cam, float nearZ);
void camSetPos(R3D_CAMERA *cam, float x, float y, float z);
void camMoveForward(R3D_CAMERA *cam, float d);
void camMoveRight(R3D_CAMERA *cam, float d);
void camMoveUp(R3D_CAMERA *cam, float d);
void camPitch(R3D_CAMERA *cam, float deg);
void camYaw(R3D_CAMERA *cam, float deg);
void camUpdate(R3D_CAMERA *cam);
void vecCopy(const float *src, float *dst);
void camGetDir(const R3D_CAMERA *cam, float *dir);
void camPointToView(const R3D_CAMERA *cam, const float *p, float *out);
void camDirToView(const R3D_CAMERA *cam, const float *d, float *out);
void camSetBasis(R3D_CAMERA *cam, const float *pos, const float *up, const float *right, const float *dir);
void camLookDir(R3D_CAMERA *cam, const float *dir);
void camLookAt(R3D_CAMERA *cam, const float *target);
void camLevel(R3D_CAMERA *cam);
void camSetWorld(R3D_CAMERA *cam, const float *m, int mode);            /* 0x406730 0 set, 1 m * world, 2 world * m */
void camGetBasis(const R3D_CAMERA *cam, float *pos, float *up, float *right, float *dir);  /* 0x4067a0 */
void camSetFrame(R3D_CAMERA *cam, const float *pos, const float *dir, const float *up);   /* 0x406870 */
void camInterpolate(const float *a, const float *b, float cur, float total, float *out);  /* 0x406c30 */
void mtxNormalizeRows3(float *m);
void mtxInvertOrtho(float *m);

#endif
