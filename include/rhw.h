/* rhw: the render hardware layer (RCCARS.exe 0x46e330 - 0x46f9d0) and the 2D drawing helpers (0x471210 -
 * 0x471a70). rhw keeps a list of drivers, each with its video modes and a command procedure; the game selects a
 * driver and a mode from the RHW section of RCCars.crs, starts it (rhwInitHW) and calls begin scene / clear /
 * end scene / swap every frame.
 * The original lists the Direct3D 8 adapters; the rebuild has one driver, Direct3D 11 (d3d8emu.h), whose mode 0
 * is the game resolution (RcCarsRe.ini [Display] Width x Height in borderless / full screen display, the RHW
 * XResolution x YResolution in a window); the display's modes follow it for the Video options page only. */
#ifndef RHW_H
#define RHW_H

#include <windows.h>
#include "tex.h"

/* RHWMODE.options (+0x14): the first four come from the configuration (0x48f130), the rest are switched by
 * rhwSetOptions from the VIDEO_* settings (GRND state 4) */
#define RHWO_WINDOW         0x00000001  /* RHW WindowMode */
#define RHWO_FRONTBUF       0x00000002  /* VIDEO_FrontBuf (-dev only) */
#define RHWO_TRIPLEBUF      0x00000004  /* VIDEO_TripleBuf */
#define RHWO_VSYNC          0x00000008  /* VIDEO_VSync */
#define RHWO_WBUF           0x00001000  /* VIDEO_WBuf (needs RHWC_WBUF) */
#define RHWO_MULTISTAGE     0x00002000  /* VIDEO_MultiStage (needs RHWC_MULTISTAGE) */
#define RHWO_BILINEAR       0x00004000  /* always on */
#define RHWO_MIPMAPS        0x00008000  /* VIDEO_MipMaps */
#define RHWO_FOG            0x00020000  /* VIDEO_UseFog and VIDEO_Fog (needs RHWC_FOG) */
#define RHWO_LIGHTMAPS      0x00080000  /* VIDEO_LightMaps */
#define RHWO_WIREFRAME      0x00100000
#define RHWO_MIPFILTER      0x00200000  /* VIDEO_MipMapFilter */
#define RHWO_ANISOTROPY     0x00400000  /* VIDEO_Anisotropy */
#define RHWO_TEXCOMPRESS    0x00800000  /* Tex_Compress */
#define RHWO_LIGHT          0x02000000  /* VIDEO_Light (needs RHWC_LIGHT) */
#define RHWO_ENVMAP         0x04000000  /* VIDEO_EnvMap (needs RHWC_CUBEMAP) */

/* RHWDRIVER.caps (+0x100), from the Direct3D 8 caps in the original (0x45f6c0) */
#define RHWC_HARDWARE       0x00000001  /* hardware transform and lighting */
#define RHWC_WINDOWED       0x00000004  /* can render in a window */
#define RHWC_FOG            0x00000010
#define RHWC_INDEXED        0x00000020  /* REND_Ind */
#define RHWC_GAMMA          0x00000040  /* full screen gamma ramp */
#define RHWC_WBUF           0x00000080
#define RHWC_MULTISTAGE     0x00000100  /* more than one texture stage */
#define RHWC_MODESET        0x00000200  /* the mode can change while the hardware runs */
#define RHWC_LIGHT          0x00000800  /* hardware vertex processing */
#define RHWC_CUBEMAP        0x00001000

/* commands of the driver procedure (0x45fdd0 for Direct3D 8) */
enum {
    RHWOP_SELECT, RHWOP_SET_MODE, RHWOP_FILLMODE, RHWOP_INIT, RHWOP_TERM, RHWOP_5, RHWOP_RELEASE, RHWOP_SWAP,
    RHWOP_CLEAR, RHWOP_BEGIN, RHWOP_END, RHWOP_VIEWPORT, RHWOP_VIEWPORT_FULL, RHWOP_D, RHWOP_ZRANGE = 0x10,
    RHWOP_GAMMA = 0x11
};

typedef struct RHWMODE {            /* 0x30 bytes in the original (D3DDISPLAYMODE behind it) */
    int width, height;              /* +0x00 */
    unsigned flags;                 /* +0x08 1: the desktop's format (usable in a window) */
    int bpp;                        /* +0x0c */
    int refresh;                    /* +0x10 VIDEO_ForceRefreshRate overrides it */
    unsigned options;               /* +0x14 RHWO_* */
} RHWMODE;

typedef struct RHWCLEAR {           /* the parameter of RHWOP_CLEAR */
    int useRect;                    /* +0x00 */
    int zMode;                      /* +0x04 1: z = 1.0, else 0.0 */
    int rect[4];                    /* +0x08 */
    int target;                     /* +0x18 clear the colour buffer too */
    unsigned color;                 /* +0x1c */
} RHWCLEAR;

typedef struct RHWDRIVER RHWDRIVER;
typedef int (*RHWPROC)(int op, void *a, void *b);

struct RHWDRIVER {
    char name[0x100];               /* +0x000 */
    unsigned caps;                  /* +0x100 RHWC_* */
    int nModes;                     /* +0x104 */
    RHWMODE **modes;                /* +0x108 */
    int monitor;                    /* +0x110 index into the monitor list */
    int monitorLeft, monitorTop;    /* +0x114 the monitor's desktop position */
    RHWPROC proc;                   /* +0x128 */
};

/* the RHW section of RCCars.crs as 0x46f6a0 reads it (flags: 0x400 WindowMode, 0x100 WaitWSync, 0x200
 * WaitPending, 0x40 DeactOff, 0x80 ActOn, 0x800 ShowShift) */
#define RHWF_DEACT_OFF      0x040
#define RHWF_ACT_ON         0x080
#define RHWF_WAIT_VSYNC     0x100
#define RHWF_WAIT_PENDING   0x200
#define RHWF_WINDOW         0x400
#define RHWF_SHOW_SHIFT     0x800

int rhwInit(void);                                          /* 0x46e330 */
void rhwTerm(void);                                         /* 0x46e650 */
int rhwGetDrivers(RHWDRIVER ***list);                       /* 0x46e710 */
int rhwSelectDriver(const char *name);                      /* 0x46e860 */
RHWDRIVER *rhwGetDriver(void);                              /* 0x46eb70 */
int rhwConfig(RHWDRIVER **drv, RHWMODE **mode, unsigned *flags);   /* 0x46f6a0 */
int rhwSetMode(RHWMODE *mode, HWND hwnd, unsigned options); /* 0x46eb80 */
RHWMODE *rhwGetMode(void);                                  /* 0x1476514 */
int rhwInitHW(void);                                        /* 0x46ed90 */
void rhwTermHW(void);                                       /* 0x46ee50 */
int rhwIsActive(void);                                      /* 0x46eeb0 */
int rhwSetOptions(unsigned options, int on);                /* 0x46eec0 */
unsigned rhwGetOptions(unsigned mask);                      /* 0x46f390 */
void rhwBeginScene(void);                                   /* 0x46f3b0 */
void rhwEndScene(void);                                     /* 0x46f3e0 */
void rhwSwapBuffers(int vsync, int pending);                /* 0x46f410 */
void rhwClearBackBuffer(int zMode, int target, unsigned color);    /* 0x46f440 */
void rhwClearRect(int zMode, int target, unsigned color, int x0, int y0, int x1, int y1);   /* 0x46f480 */
int rhwSetGamma(float gamma);                               /* 0x46f5a0 */
int rhwSetZRange(float zmin, float zmax);                   /* 0x46f570 (driver op 0x10) */
int rhwSetFog(unsigned color, float start, float end, float density);    /* 0x46f510 (driver op 0xb) */

/* 2D: rectangles in screen fractions (0..1) times the current logical UI size. Outside r2dUiBegin/End this is the
 * physical render size; within that scope it is the fitted 4:3 canvas when Display/UiAspectFix is enabled. */
extern int g_screenW, g_screenH;                            /* 0x564840, 0x564844 */
int r2dInit(int w, int h);                                  /* 0x471310 */
void r2dTerm(void);                                         /* 0x471340 */
void r2dSetScreen(int w, int h);                            /* 0x471360 */
/* Modern UI aspect fit: a centred 4:3 logical canvas for 2D UI, with the physical render size restored afterwards. */
void r2dUiCanvas(int w, int h, int *canvasW, int *canvasH, int *offsetX, int *offsetY);
int r2dUiBegin(void);
void r2dUiEnd(void);
/* Temporarily restore physical target dimensions for a draw pass that must span the full screen. */
void r2dUiSuspendBegin(void);
void r2dUiSuspendEnd(void);
/* Physical render-target dimensions, including while a fitted logical UI canvas is active. */
void r2dUiPhysicalSize(int *w, int *h);
/* Fitted logical UI canvas dimensions, available even outside r2dUiBegin/End (for widget creation / hit tests). */
void r2dUiLogicalSize(int *w, int *h);
int r2dUiActive(void);
int r2dUiOffsetX(void);
int r2dUiOffsetY(void);
/* Horizontal virtual edge inset as a fraction of the fitted UI canvas, limited by Display/UiEdgeAspect; also used
 * to anchor race HUD widgets. */
float r2dUiEdgeFractionX(void);
float r2dUiScaleX(void);
int r2dUiMapPoint(int x, int y, float *out);
void r2dToScreen(const float *in, float *out);              /* 0x471380 */
void r2dFromScreen(const float *in, float *out);            /* 0x4713c0 */
int r2dPointInRect(const float *rect, const float *p);      /* 0x471420 */
void r2dLine(const float *a, const float *b, unsigned color);   /* 0x4718f0 */
/* flags: 1 outline only (r2dRect), 2 additive, 4 alpha blended, 8 blend flag alone */
void r2dRect(const float *rect, unsigned color, unsigned flags);                       /* 0x471490 */
void r2dSprite(const float *rect, TEXTURE *tex, unsigned color, unsigned flags, const float *uv);   /* 0x471610 */
void r2dSpritePixels(const float *rect, TEXTURE *tex, unsigned color, unsigned flags, const float *uv); /* 0x471790 */

#endif
