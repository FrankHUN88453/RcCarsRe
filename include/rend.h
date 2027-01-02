/* rend: the renderer front end (RCCARS.exe 0x456ad0 - 0x45c100). It keeps the current material state, takes
 * polygons (immediately to the driver, or into the transparent queue sorted at the end of the frame) and holds the
 * driver's callback table (installed by the driver, 0x461180). Rebuilt so far: what the 2D interface uses. */
#ifndef REND_H
#define REND_H

#include "tex.h"

/* RENDMAT.flags */
#define RENDF_BLEND         0x00000001  /* with 2 / 4 / 0x10 / 0x20: the blend mode (driver 0x45c3c0) */
#define RENDF_BLEND_ALPHA   0x00000002
#define RENDF_BLEND_ADD     0x00000004
#define RENDF_TFACTOR       0x00000100  /* stage argument TFACTOR, value in tfactor */
#define RENDF_TEX_ONLY      0x00000200
#define RENDF_NO_TEXTURE    0x00000400
#define RENDF_SCREEN        0x00200000  /* 2D: pre-transformed screen coordinates, rhw 0.99999 */
#define RENDF_SORTED        0x80000000  /* with RENDF_BLEND: goes to the transparent queue */

typedef struct RENDVERTEX {         /* 84 bytes */
    float x, y, z, rhw;
    unsigned color;                 /* 0xAARRGGBB */
    float u0, v0, u1, v1;
    float extra[12];
} RENDVERTEX;

typedef struct RENDMAT {            /* 0x60 bytes in the 32-bit original */
    unsigned flags;                 /* +0x00 RENDF_* */
    unsigned unk04, unk08;
    unsigned tfactor;               /* +0x0c */
    int nLayers;                    /* +0x10 */
    TEXTURE *layer[8];              /* +0x14 */
    unsigned slot[8];               /* +0x34 slot codes (layerToRenderSlot: 0 BAS1, 0x10 LM_1, 0x100 DET1, ...) */
    TEXTURE *detail;                /* +0x54 */
    unsigned modern;                /* +0x58 (unused in the original's material) the rebuild's own bits, REND_MOD_* */
    void *setup;                    /* +0x5c resolved layers (matSortLayers), cached while drawing */
} RENDMAT;

/* RENDMAT.modern (not in the original) */
#define REND_MOD_CUTDEPTH   0x0001  /* a sorted polygon the modern AlphaCutout's depth hides (leaves, fences in front of
                                     * it), where the mist and smoke of the same queue are drawn as the original */
#define REND_MOD_UNLIT      0x0002  /* (modern Night) a sorted polygon keeps its own colour: the moon, the lamps' glows */

struct R3DOBJ;
struct R3DINST;
struct R3D_CAMERA;

/* the driver callbacks used so far (installed by the driver, 0x461180; slots 0x7dd160 - 0x7ddb28) */
typedef struct RENDDRIVER {
    void (*setState)(RENDMAT *m);                                   /* 0x7dd188 = driver 0x45c410 */
    int (*drawPoly)(int n, RENDVERTEX *v, RENDMAT *m);              /* 0x7dd18c = driver 0x461c20 */
    int (*drawLine)(RENDVERTEX *a, RENDVERTEX *b, RENDMAT *m);      /* 0x7dcef4 = driver 0x462500 */
    int (*drawPolyLayers2)(int n, RENDVERTEX *v, RENDMAT *m);       /* 0x7ddb1c = driver 0x461ff0: a world
                                                                     * polygon of two layers (base x the second
                                                                     * layer's alpha); interim: the vertices
                                                                     * already on the screen (rend.c) */
    void (*blendFlags)(unsigned flags);                             /* 0x7dd194 = driver 0x45c3c0 */
    /* the 3D objects and the camera pass */
    int (*objUpdate)(struct R3DOBJ *o, unsigned what);              /* 0x7dcf6c = 0x467ac0 the object's buffers */
    int (*objRelease)(struct R3DOBJ *o);                            /* 0x7dd1ac = 0x4684a0 */
    int (*objShare)(struct R3DOBJ *src, struct R3DOBJ *dst, int share);    /* 0x7dcef0 = 0x467a60 */
    int (*objPreDraw)(struct R3DOBJ *o, int first, int count);      /* 0x7dd19c = 0x462ff0 */
    int (*objDraw)(struct R3DOBJ *o, int cull, int first, int count);   /* 0x7dd198 = 0x463020 */
    int (*objDrawGame)(struct R3DOBJ *o, int first, int count);     /* 0x7ddb20 = 0x41fcf0 (returns 0) */
    int (*shaderProc)(int op, struct R3DOBJ *o, int shader);        /* 0x7dcf74 = 0x468a60 */
    void (*camBegin)(struct R3D_CAMERA *cam);                       /* 0x7dcf78 = 0x462a20 */
    void (*sceneEnd)(void);                                         /* 0x7dcf00 = 0x507450 (empty) */
    void (*camEnd2)(void);                                          /* 0x7dcf70 = 0x462f80 */
    void (*camEnd)(void);                                           /* 0x7dd184 = 0x462f00 */
    void (*instBracket)(int end);                                   /* 0x7dcefc = 0x467a30 */
    int (*cullCB)(struct R3DOBJ *o, int first, int count);          /* 0x7dd174 (not set) */
    int (*instFilter)(struct R3DINST *inst);                        /* 0x7ddb24 (not set) */
} RENDDRIVER;

extern RENDDRIVER g_rendDrv;
extern RENDMAT g_rendMat;           /* 0x7dcf08 */

/* g_rendFlags (0x7dcf7c) */
#define RENDS_CULL          0x0001  /* back faces culled (set by rendInit) */
#define RENDS_INDEXED       0x0004  /* REND_Ind */
#define RENDS_BLENDED       0x0010  /* the blended objects' pass (rendFlushBlended) */
#define RENDS_0100          0x0100  /* cleared by rendCamBegin */

extern unsigned g_rendFlags;
extern struct R3D_CAMERA *g_rendCam;    /* 0x7dd16c the camera of the pass */
extern int g_rendCullMode;          /* 0x7ddb18 the objects' culling: 0 none, 1 boxes, 2 boxes / prisms, 3 spheres */
extern TEXTURE *g_texCubeRacer;     /* 0x7ddb2c the environment map's cube `cubemap_racer` (gmrender.c; drv3d.c) */

void rendFlagSet(unsigned f);                                       /* 0x456fb0 */
void rendFlagClear(unsigned f);                                     /* 0x456fc0 */
int rendFlag(unsigned f);                                           /* 0x456fd0 */
void rendCamBegin(struct R3D_CAMERA *cam);                          /* 0x457010 */
void rendCamEnd(void);                                              /* 0x457060 */
int rendInstDraw(struct R3DINST *inst, int *cull);                  /* 0x459cd0 */
void rendFlushBlended(void);                                        /* 0x45c130 */
void rendFlushBlendedQueue(void);           /* modern GhostAlpha: the queue drawn, no SSAO step */
int rendObjDraw(struct R3DOBJ *o, int cull, int first, int count);  /* 0x457880 */
int rendObjCull(struct R3DOBJ *o, int *cull);                       /* 0x457600 */
void rendObjDrawCulled(struct R3DOBJ *o, int *cull);                /* 0x4575b0 */
int rendObjSeenBy(struct R3D_CAMERA *cam, struct R3DOBJ *o, int layer);     /* 0x457650 (0: seen) */
int rendObjUpdate(struct R3DOBJ *o);                                /* 0x4571b0 */
int rendObjMark(struct R3DOBJ *o, unsigned what);                   /* 0x457190 */
void rendQueueBlended(struct R3DOBJ *o);                            /* 0x45c0e0 */
void rendSetLayer(int layer);                                       /* 0x456e00 */
int rendTreeUpdate(struct R3DOBJ *root);                            /* 0x45a070 */
int rendTreeDraw(struct R3DOBJ *root, int *cull);                   /* 0x459f60 */
struct CPOLY;
struct SHDHIT;
/* 0x45a170: the next source of the object's slot that projects onto the face (shd.h) */
int rendObjLightNext(struct R3DOBJ *o, int face, const struct CPOLY *poly, const float *normal, struct SHDHIT *out,
                     int reset);

/* not in the original: the modern shadow map's casters' pass (rend.c) */
void rendCasterPass(int on, const float *centre, float radius);
void rendReflectPass(int on);       /* not in the original: the modern reflections' passes (no projected sources) */
/* not in the original: [Display] HudScale; the polygons / lines of rendPoly / rendLine are moved towards the
 * anchor (pixels) by the scale; 1: off */
void rendHudScale(float ax, float ay, float s);
/* Move the current HUD component with its left / centre / right screen anchor into the physical viewport. */
void rendHudAnchorOffset(float dx, float dy);
/* A full-output 2D primitive (e.g. a pause dimmer) must cover the pillarbox bars too. */
void rendUiAspectBypass(int on);

int rendInit(int count);                                            /* 0x456ad0 */
void rendTerm(void);                                                /* 0x456b30 */
void rendClearDriver(void);                                         /* 0x456b50 */
void rendSetState(const RENDMAT *m);                                /* 0x4570a0 */
int rendPoly(int n, const RENDVERTEX *v, const RENDMAT *m);         /* 0x45bc50 */
int rendPolyWorld(struct R3D_CAMERA *cam, int n, const RENDVERTEX *v, int noClip, const RENDMAT *m); /* 0x45b300 */
/* the transform, near clip and projection of rendPolyWorld alone: screen vertices for rendPoly (rend.c) */
int rendPolyToScreen(struct R3D_CAMERA *cam, int n, const RENDVERTEX *v, RENDVERTEX *out, float *minDepth);
int rendLine(RENDVERTEX *a, RENDVERTEX *b, const RENDMAT *m);       /* 0x45c010 */
void rendFlushSorted(void);                                         /* 0x45bee0 */
void rendBeginFrame(void);                                          /* 0x456fe0 */
void rendEndFrame(void);                                            /* 0x456ff0 */

#endif
