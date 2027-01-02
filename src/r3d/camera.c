/* Renderer camera (0x405d00 - 0x406ecc). */
#include <math.h>
#include <string.h>
#include "r3d_camera.h"
#include "rhw.h"

void mtxMul(const float *a, const float *b, float *out);
void mtxTranslate(float *m, float x, float y, float z, int mode);
void mtxRotX(float *m, float deg, int mode);
void mtxRotY(float *m, float deg, int mode);
double x87_tan(double x);
double x87_sin(double x);
double x87_cos(double x);
double x87_atan2(double y, double x);
void *memCalloc(size_t n, size_t size);
void memFree(void *p);

#define DEG2RAD 0.017453292f                   /* 0x5543a4 */

static const float s_ident[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};    /* 0x55e940 */

/* @ 0x405d00 */
R3D_CAMERA *camCreate(void)
{
    R3D_CAMERA *cam = (R3D_CAMERA *)memCalloc(1, sizeof(R3D_CAMERA));
    if (!cam)
        return NULL;
    camInit(cam);
    return cam;
}

/* @ 0x405d30 */
void camFree(R3D_CAMERA *cam)
{
    memFree(cam);
}

/* @ 0x405d40  at the origin looking down -Z; near 1, far 100000, 80 degrees wide at 4:3, 640 x 480 */
void camInit(R3D_CAMERA *cam)
{
    memcpy(cam->world, s_ident, sizeof(s_ident));
    cam->world[10] = -1.0f;
    camUpdate(cam);
    cam->zn = 1.0f;
    cam->zf = 100000.0f;
    cam->nearZ = 1.0f;
    cam->nCorners = 4;
    camSetFovX(cam, 80.0f, 0.75f);
    camSetViewport(cam, 0, 0, 640.0f, 480.0f);
    cam->flags |= 1;
}

/* @ 0x405dc0  the near-plane window's horizontal extent */
void camSetWinX(R3D_CAMERA *cam, float x, float w)
{
    cam->corners[0][0] = x;
    cam->corners[3][0] = x;
    cam->corners[1][0] = x + w;
    cam->corners[2][0] = x + w;
    cam->nCorners = 4;
    cam->winX = x;
    cam->winW = w;
    cam->scaleX = cam->vpW / w;
}

/* @ 0x405e20 */
void camSetWinY(R3D_CAMERA *cam, float y, float h)
{
    cam->corners[0][1] = y;
    cam->corners[1][1] = y;
    cam->corners[2][1] = y + h;
    cam->corners[3][1] = y + h;
    cam->nCorners = 4;
    cam->winY = y;
    cam->winH = h;
    cam->scaleY = cam->vpH / h;
}

/* @ 0x405e80  the vertical field of view in degrees; the horizontal one from aspect = height / width */
void camSetFovY(R3D_CAMERA *cam, float fovYDeg, float aspect)
{
    double fx = x87_atan2(x87_tan((double)fovYDeg * 0.5 * (double)DEG2RAD) / aspect, 1.0), half;
    float fy, w, h;
    fx = fx + fx;
    cam->fovX = (float)fx;
    fy = (float)((double)fovYDeg * (double)DEG2RAD);
    cam->fovY = fy;
    half = (double)fy * 0.5;
    cam->sinHalfY = (float)x87_sin(half);
    cam->cosHalfY = (float)x87_cos(half);
    half = fx * 0.5;
    cam->sinHalfX = (float)x87_sin(half);
    cam->cosHalfX = (float)x87_cos(half);
    {
        double t = x87_tan(fx * 0.5) * cam->nearZ;
        w = (float)(t + t);
    }
    {
        double t = x87_tan((double)fy * 0.5) * cam->nearZ;
        h = (float)(t + t);
    }
    camSetWinX(cam, w * -0.5f, w);
    camSetWinY(cam, h * -0.5f, h);
}

/* @ 0x405f70  the horizontal field of view in degrees; the vertical one from aspect = height / width */
void camSetFovX(R3D_CAMERA *cam, float fovXDeg, float aspect)
{
    double fy = x87_atan2(x87_tan((double)fovXDeg * 0.5 * (double)DEG2RAD) * aspect, 1.0), fx, half;
    float w, h;
    fy = fy + fy;
    cam->fovY = (float)fy;
    fx = (double)fovXDeg * (double)DEG2RAD;
    cam->fovX = (float)fx;
    half = fy * 0.5;
    cam->sinHalfY = (float)x87_sin(half);
    cam->cosHalfY = (float)x87_cos(half);
    half = fx * 0.5;
    cam->sinHalfX = (float)x87_sin(half);
    cam->cosHalfX = (float)x87_cos(half);
    {
        double t = x87_tan(fx * 0.5) * cam->nearZ;
        w = (float)(t + t);
    }
    {
        double t = x87_tan(fy * 0.5) * cam->nearZ;
        h = (float)(t + t);
    }
    camSetWinX(cam, w * -0.5f, w);
    camSetWinY(cam, h * -0.5f, h);
}
void mtxGetPos(const float *m, float *out);

/* @ 0x406050 */
void camSetViewport(R3D_CAMERA *cam, float x, float y, float w, float h)
{
    cam->vpX = x;
    cam->vpY = y;
    cam->vpW = w;
    cam->vpH = h;
    cam->scaleX = w / cam->winW;
    cam->scaleY = h / cam->winH;
}

/* Only a viewport measured from the virtual UI canvas receives the pillarbox offset. Ordinary world cameras,
 * reflection cubes, shadow cameras and other render targets always use their own physical viewport. */
void camSetUiViewport(R3D_CAMERA *cam, float x, float y, float w, float h)
{
    if (r2dUiActive()) {
        x += (float)r2dUiOffsetX();
        y += (float)r2dUiOffsetY();
    }
    camSetViewport(cam, x, y, w, h);
}

/* @ 0x4060a0 */
void camSetWindow(R3D_CAMERA *cam, float x, float y, float w, float h)
{
    cam->corners[0][0] = x;
    cam->corners[0][1] = y;
    cam->corners[1][0] = x + w;
    cam->corners[2][0] = x + w;
    cam->corners[1][1] = y;
    cam->corners[3][0] = x;
    cam->corners[2][1] = y + h;
    cam->corners[3][1] = y + h;
    cam->winX = x;
    cam->winY = y;
    cam->winW = w;
    cam->winH = h;
    cam->scaleX = cam->vpW / w;
    cam->scaleY = cam->vpH / h;
}

/* @ 0x406140 */
void camSetZn(R3D_CAMERA *cam, float zn)
{
    cam->zn = zn;
}

/* @ 0x406150 */
void camSetZf(R3D_CAMERA *cam, float zf)
{
    cam->zf = zf;
}

/* @ 0x406160  near-plane window = 2 * near * tan(fov / 2), centred */
void camSetNear(R3D_CAMERA *cam, float nearZ)
{
    float w, h;
    cam->nearZ = nearZ;
    {
        double t = x87_tan(cam->fovX * 0.5f) * nearZ;
        w = (float)(t + t);
    }
    {
        double t = x87_tan(cam->fovY * 0.5f) * nearZ;
        h = (float)(t + t);
    }
    camSetWindow(cam, w * -0.5f, h * -0.5f, w, h);
}

/* @ 0x406b30  normalise the three axis rows of a matrix (each element divided by the row length) */
void mtxNormalizeRows3(float *m)
{
    int r, c;
    for (r = 0; r < 3; r++) {
        double sum = 0.0f, len;
        for (c = 0; c < 3; c++)
            sum = (double)m[r * 4 + c] * m[r * 4 + c] + sum;
        len = sqrt(sum);
        for (c = 0; c < 3; c++)
            m[r * 4 + c] = (float)(m[r * 4 + c] / len);
    }
}

/* @ 0x406b80  inverse of an orthonormal affine matrix: transpose the rotation, rotate the negated position */
void mtxInvertOrtho(float *m)
{
    float rt[16], t[16];
    int r, c;
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++)
            rt[r * 4 + c] = m[c * 4 + r];
        rt[r * 4 + 3] = 0.0f;
    }
    rt[12] = rt[13] = rt[14] = 0.0f;
    rt[15] = 1.0f;
    memset(t, 0, sizeof(t));
    t[0] = t[5] = t[10] = t[15] = 1.0f;
    mtxTranslate(t, -m[12], -m[13], -m[14], MTX_SET);
    mtxMul(t, rt, m);
}

/* @ 0x406b00  orthonormalise world, view = inverse(world) */
void camUpdate(R3D_CAMERA *cam)
{
    mtxNormalizeRows3(cam->world);
    memcpy(cam->view, cam->world, sizeof(cam->view));
    mtxInvertOrtho(cam->view);
}

static const float g_worldUp[3] = {0.0f, 1.0f, 0.0f};     /* 0x55e9a0 */
static const float g_upFallback[3] = {1.0f, 0.0f, 0.0f};  /* 0x55e990 */

/* @ 0x406640 */
void vecCopy(const float *src, float *dst)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

/* @ 0x406660  view direction = world row 2 */
void camGetDir(const R3D_CAMERA *cam, float *dir)
{
    dir[0] = cam->world[8];
    dir[1] = cam->world[9];
    dir[2] = cam->world[10];
}

/* @ 0x406680  world point -> camera space; every partial sum is stored as float like the original */
void camPointToView(const R3D_CAMERA *cam, const float *p, float *out)
{
    int i;
    for (i = 0; i < 3; i++) {
        out[i] = cam->view[i] * p[0];
        out[i] = (float)((double)cam->view[4 + i] * p[1] + out[i]);
        out[i] = (float)((double)cam->view[8 + i] * p[2] + out[i]);
        out[i] = (float)((double)cam->view[12 + i] + out[i]);
    }
}

/* @ 0x4066e0  world direction -> camera space (no translation) */
void camDirToView(const R3D_CAMERA *cam, const float *d, float *out)
{
    int i;
    for (i = 0; i < 3; i++) {
        out[i] = cam->view[i] * d[0];
        out[i] = (float)((double)cam->view[4 + i] * d[1] + out[i]);
        out[i] = (float)((double)cam->view[8 + i] * d[2] + out[i]);
    }
}

/* @ 0x4067f0  world = rows (right, up, dir, pos), then camUpdate */
void camSetBasis(R3D_CAMERA *cam, const float *pos, const float *up, const float *right, const float *dir)
{
    static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    memcpy(cam->world, identity, sizeof(identity));
    cam->world[0] = right[0];
    cam->world[4] = up[0];
    cam->world[8] = dir[0];
    cam->world[1] = right[1];
    cam->world[5] = up[1];
    cam->world[9] = dir[1];
    cam->world[2] = right[2];
    cam->world[6] = up[2];
    cam->world[10] = dir[2];
    cam->world[12] = pos[0];
    cam->world[13] = pos[1];
    cam->world[14] = pos[2];
    camUpdate(cam);
}

/* @ 0x406430  aim the camera along dir, keeping it upright (up = world Y minus its component along dir) */
void camLookDir(R3D_CAMERA *cam, const float *dirIn)
{
    float d[3], u[3], r[3], pos[3], lenf, t0, t1;
    double len, inv, dot, t2;
    d[0] = dirIn[0];
    d[1] = dirIn[1];
    d[2] = dirIn[2];
    mtxGetPos(cam->world, pos);
    len = sqrt(((double)d[2] * d[2] + (double)d[1] * d[1]) + (double)d[0] * d[0]);
    lenf = (float)len;
    if (len >= 1e-06f && fabs((double)lenf - 1.0f) >= 1e-06f) {
        inv = 1.0f / (double)lenf;
        d[0] = (float)(d[0] * inv);
        d[1] = (float)(d[1] * inv);
        d[2] = (float)(d[2] * inv);
    }
    u[0] = g_worldUp[0];
    u[1] = g_worldUp[1];
    u[2] = g_worldUp[2];
    dot = ((double)u[2] * d[2] + (double)u[1] * d[1]) + (double)u[0] * d[0];
    t0 = (float)(dot * d[0]);
    t1 = (float)((double)d[1] * dot);
    t2 = dot * d[2];
    u[0] = (float)((double)u[0] - t0);
    u[1] = (float)((double)u[1] - t1);
    u[2] = (float)((double)u[2] - t2);
    len = sqrt(((double)u[2] * u[2] + (double)u[1] * u[1]) + (double)u[0] * u[0]);
    lenf = (float)len;
    if (len < 1e-06f) {
        u[0] = g_upFallback[0];
        u[1] = g_upFallback[1];
        u[2] = g_upFallback[2];
    } else if (fabs((double)lenf - 1.0f) >= 1e-06f) {
        inv = 1.0f / (double)lenf;
        u[0] = (float)(inv * u[0]);
        u[1] = (float)(u[1] * inv);
        u[2] = (float)(u[2] * inv);
    }
    r[0] = (float)((double)u[2] * d[1] - (double)u[1] * d[2]);
    r[1] = (float)((double)d[2] * u[0] - (double)u[2] * d[0]);
    r[2] = (float)((double)u[1] * d[0] - (double)d[1] * u[0]);
    camSetBasis(cam, pos, u, r, d);
}

/* @ 0x4063e0 */
void camLookAt(R3D_CAMERA *cam, const float *target)
{
    float pos[3], d[3];
    mtxGetPos(cam->world, pos);
    d[0] = target[0] - pos[0];
    d[1] = target[1] - pos[1];
    d[2] = target[2] - pos[2];
    camLookDir(cam, d);
}

/* @ 0x406320  keep the heading, remove pitch and roll */
void camLevel(R3D_CAMERA *cam)
{
    float d[3], lenf;
    double len, inv;
    camGetDir(cam, d);
    len = sqrt((double)d[2] * d[2] + (double)d[0] * d[0]);
    d[1] = 0.0f;
    if (fabs(len) < 1e-06f) {
        d[0] = 0.0f;
        d[2] = 1.0f;
    } else {
        lenf = (float)len;
        if (len >= 1e-06f && fabs((double)lenf - 1.0f) >= 1e-06f) {
            inv = 1.0f / (double)lenf;
            d[0] = (float)(inv * d[0]);
            d[2] = (float)(inv * d[2]);
        }
    }
    camLookDir(cam, d);
}

/* @ 0x4061e0 */
void camSetPos(R3D_CAMERA *cam, float x, float y, float z)
{
    cam->world[12] = x;
    cam->world[13] = y;
    cam->world[14] = z;
    camUpdate(cam);
}

/* @ 0x406210  forward is -Z */
void camMoveForward(R3D_CAMERA *cam, float d)
{
    mtxTranslate(cam->world, 0.0f, 0.0f, -d, MTX_PRE);
    camUpdate(cam);
}

/* @ 0x406240 */
void camMoveRight(R3D_CAMERA *cam, float d)
{
    mtxTranslate(cam->world, d, 0.0f, 0.0f, MTX_PRE);
    camUpdate(cam);
}

/* @ 0x406270 */
void camMoveUp(R3D_CAMERA *cam, float d)
{
    mtxTranslate(cam->world, 0.0f, d, 0.0f, MTX_PRE);
    camUpdate(cam);
}

/* @ 0x4062a0  rotate about the camera's own X axis */
void camPitch(R3D_CAMERA *cam, float deg)
{
    mtxRotX(cam->world, deg, MTX_PRE);
    camUpdate(cam);
}

/* @ 0x4062c0  rotate about the world Y axis through the camera position */
void camYaw(R3D_CAMERA *cam, float deg)
{
    float x = cam->world[12], y = cam->world[13], z = cam->world[14];
    cam->world[12] = cam->world[13] = cam->world[14] = 0.0f;
    mtxRotY(cam->world, deg, MTX_POST);
    cam->world[12] = x;
    cam->world[13] = y;
    cam->world[14] = z;
    camUpdate(cam);
}

/* @ 0x406730  the world matrix: mode 0 = m, 1 = m * world, 2 = world * m (0x40c7f0), then camUpdate. Rebuild
 * difference: another mode copies the original's unset local buffer; here the world is left as it is. */
void camSetWorld(R3D_CAMERA *cam, const float *m, int mode)
{
    float t[16];
    switch (mode) {
    case 0:
        memcpy(t, m, sizeof(t));
        break;
    case 1:
        mtxMul(m, cam->world, t);
        break;
    case 2:
        mtxMul(cam->world, m, t);
        break;
    default:
        memcpy(t, cam->world, sizeof(t));
        break;
    }
    memcpy(cam->world, t, sizeof(t));
    camUpdate(cam);
}

/* @ 0x4067a0  the world's position (0x40cbb0), Y axis (0x40cbd0), X axis (0x406640) and Z axis (0x40cbf0); each
 * output may be NULL */
void camGetBasis(const R3D_CAMERA *cam, float *pos, float *up, float *right, float *dir)
{
    if (pos)
        pos[0] = cam->world[12], pos[1] = cam->world[13], pos[2] = cam->world[14];
    if (up)
        up[0] = cam->world[4], up[1] = cam->world[5], up[2] = cam->world[6];
    if (right)
        vecCopy(cam->world, right);
    if (dir)
        dir[0] = cam->world[8], dir[1] = cam->world[9], dir[2] = cam->world[10];
}

/* @ 0x406870  the camera at pos looking along dir with up made perpendicular to dir: up normalised, then
 * up' = up / sqrt(1 - d^2) - dir * d / sqrt(1 - d^2) (d = up . dir), right = up' x dir; camSetPos first (its
 * update is overwritten by camSetBasis) */
void camSetFrame(R3D_CAMERA *cam, const float *pos, const float *dir, const float *upIn)
{
    float u[3], nu[3], r[3], lenf, invf, a0, a1, b1, b2;
    double len, inv, dot, k, kd2, b0;
    u[0] = upIn[0];
    u[1] = upIn[1];
    u[2] = upIn[2];
    len = sqrt(((double)u[2] * u[2] + (double)u[1] * u[1]) + (double)u[0] * u[0]);
    lenf = (float)len;
    if (len >= 1e-06f && fabs((double)lenf - 1.0f) >= 1e-06f) {
        inv = 1.0f / (double)lenf;
        u[0] = (float)(u[0] * inv);
        u[1] = (float)(u[1] * inv);
        u[2] = (float)(u[2] * inv);
    }
    camSetPos(cam, pos[0], pos[1], pos[2]);
    dot = ((double)u[2] * dir[2] + (double)u[1] * dir[1]) + (double)u[0] * dir[0];
    inv = 1.0f / sqrt(1.0f - dot * dot);
    invf = (float)inv;                  /* (fst: the float copy; the double one goes on) */
    k = -(dot * inv);
    a0 = (float)(k * dir[0]);
    a1 = (float)(k * dir[1]);
    kd2 = k * dir[2];
    b0 = (double)u[0] * invf;
    b1 = (float)((double)u[1] * invf);
    b2 = (float)((double)u[2] * invf);
    nu[0] = (float)(b0 + a0);
    nu[1] = (float)((double)b1 + a1);
    nu[2] = (float)((double)b2 + kd2);
    r[0] = (float)((double)nu[2] * dir[1] - (double)nu[1] * dir[2]);
    r[1] = (float)((double)nu[0] * dir[2] - (double)nu[2] * dir[0]);
    r[2] = (float)((double)nu[1] * dir[0] - (double)nu[0] * dir[1]);
    camSetBasis(cam, pos, nu, r, dir);
}

/* the normalisation of 0x406c30 (inline there): left alone below 1e-6 or when already of length 1 */
static void interpNorm(float *v)
{
    double len = sqrt(((double)v[2] * v[2] + (double)v[1] * v[1]) + (double)v[0] * v[0]), inv;
    float lenf = (float)len;
    if (len >= 1e-06f && fabs((double)lenf - 1.0f) >= 1e-06f) {
        inv = 1.0f / (double)lenf;
        v[0] = (float)(v[0] * inv);
        v[1] = (float)(v[1] * inv);
        v[2] = (float)(v[2] * inv);
    }
}

/* @ 0x406c30  the camera matrix between a and b at cur / total (kept in 0 .. 1): both through a scratch camera
 * (0x406730, which orthonormalises them), the positions, Z and Y axes linear (each axis normalised again), then
 * 0x406870 builds the matrix */
void camInterpolate(const float *a, const float *b, float cur, float total, float *out)
{
    R3D_CAMERA tmp;
    float t, pa[3], ya[3], za[3], pb[3], yb[3], zb[3], p[3], y[3], z[3];
    double q = (double)cur / total, s;
    int i;
    t = (float)q;
    if (!(q >= 0.0f))
        t = 0.0f;
    else if (!(t <= 1.0f))
        t = 1.0f;
    memset(&tmp, 0, sizeof(tmp));
    camSetWorld(&tmp, a, 0);
    camGetBasis(&tmp, pa, ya, NULL, za);
    camSetWorld(&tmp, b, 0);
    camGetBasis(&tmp, pb, yb, NULL, zb);
    s = 1.0f - (double)t;
    for (i = 0; i < 3; i++)
        p[i] = (float)(pa[i] * s + (double)pb[i] * t);
    for (i = 0; i < 3; i++)
        z[i] = (float)(za[i] * s + (double)zb[i] * t);
    for (i = 0; i < 3; i++)
        y[i] = (float)((double)yb[i] * t + ya[i] * s);
    interpNorm(z);
    interpNorm(y);
    camSetFrame(&tmp, p, z, y);
    memcpy(out, tmp.world, sizeof(tmp.world));
}
