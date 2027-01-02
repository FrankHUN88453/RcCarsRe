/* rhw: render hardware (0x46e330 - 0x46f9d0) and the 2D helpers (0x471210 - 0x471790).
 * The original enumerates the Direct3D 8 adapters (0x45e0f0 / 0x45f6c0) and the monitors (0x46ec40); each adapter
 * becomes a driver with its video modes and the command procedure 0x45fdd0. The rebuild has one driver, Direct3D 11
 * through d3d8emu, on the primary monitor, with one mode: the game resolution (see rhw.h). Its command procedure
 * keeps the original's command numbers and the order of the driver calls behind them. */
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "mem.h"
#include "d3d8emu.h"
#include "drv.h"
#include "rhw.h"
#include "modern.h"
#include "geom.h"
#include "rend.h"

int g_screenW = 640, g_screenH = 480;   /* 0x564840 */
static int s_physicalW = 640, s_physicalH = 480;
static int s_uiDepth, s_uiActive;
static int s_uiSuspendDepth, s_uiSuspendW, s_uiSuspendH, s_uiSuspendActive;
static int s_uiSavedW, s_uiSavedH;
static int s_uiPhysicalW, s_uiPhysicalH;
static int s_uiCanvasW, s_uiCanvasH, s_uiLeft, s_uiTop;
static const float s_fullUV[4] = {0.0f, 0.0f, 1.0f, 1.0f};     /* 0x564850 */

static RHWDRIVER s_d3d11;
static RHWDRIVER *s_drivers[1];     /* 0x1476538 */
static int s_nDrivers;              /* 0x1476510 */
static RHWDRIVER *s_driver;         /* 0x1476590 the selected driver */
static RHWMODE *s_mode;             /* 0x1476514 the mode set by rhwSetMode */
static HWND s_hwnd;                 /* 0x1476588 */
static int s_modeSet;               /* 0x1476580 */
static int s_inited;                /* 0x1476570 */
static int s_hwActive;              /* 0x1476598 */
static float s_gamma = 0.14f;       /* 0x147658c (0x3e0f5c29) */
static struct {                     /* 0x564568 the parameter of driver op 0x10 */
    int wbuf;                       /* +0 (never set: always the z buffer) */
    float zmin, zmax;               /* +4 / +8 */
} s_zRange = {0, 1.0f, 1500.0f};
#define RHW_MAXMODES 64
static RHWMODE s_modeList[RHW_MAXMODES];
static RHWMODE *s_modePtrs[RHW_MAXMODES];

/* ---- the Direct3D 11 driver (in place of 0x45fdd0 and the procedures 0x45fcd0 - 0x46b190) ---- */

static RHWMODE *s_drvMode;          /* the Direct3D 8 driver's mode, DAT_00e32668[0x33] */
static HWND s_drvWnd;

/* +0x12c (0x45fcd0): texture filters from the mode options */
static int d3d11Filters(int unused)
{
    unsigned o = s_drvMode ? s_drvMode->options : 0;
    (void)unused;
    drvSetFilters((o & RHWO_BILINEAR) != 0, (o & RHWO_MIPMAPS) != 0, (o & RHWO_MIPFILTER) != 0,
                  (o & RHWO_ANISOTROPY) != 0);
    return 1;
}

/* @ 0x45fdd0 */
static int d3d11Proc(int op, void *a, void *b)
{
    RHWCLEAR *c;
    switch (op) {
    case RHWOP_SELECT:              /* the adapter (0x460070), the texture driver (0x46aad0) */
        drvInstallTex();
        return 1;
    case RHWOP_SET_MODE:            /* 0x4600e0 */
        s_drvMode = (RHWMODE *)a;
        s_drvWnd = (HWND)b;
        return 1;
    case RHWOP_FILLMODE:            /* 0x461180 */
        drvInstallRend();
        return 1;
    case RHWOP_INIT:                /* 0x460130: device, default states (0x45dd70), clear (0x461120); 0x461310:
                                     * renderer callbacks, vertex buffers */
        if (!s_drvMode || !d8Init(s_drvWnd, s_drvMode->width, s_drvMode->height,
                                  (s_drvMode->options & RHWO_VSYNC) != 0))
            return 0;
        g_drv.modeFlags = &s_drvMode->options;
        drvDefaultStates();
        d8Clear(1, 1, 0, 1.0f);
        drvInstallRend();
        return 1;
    case RHWOP_TERM:                /* 0x507450 (flush), 0x461470 (vertex buffers), 0x460680 (device) */
        rendFlushSorted();
        d8Term();
        g_drv.modeFlags = NULL;
        return 1;
    case RHWOP_RELEASE:             /* 0x4607a0, 0x46ab40, 0x460020 */
        return 1;
    case RHWOP_SWAP:                /* 0x461000: VIDEO_Pending (b >> 16) waited for the back buffer; the swap
                                     * chain's interval comes from RHWO_VSYNC */
        d8Present();
        return 1;
    case RHWOP_CLEAR:               /* 0x460ee0 */
        c = (RHWCLEAR *)a;
        if (c->useRect)             /* (the rect, as Direct3D 8's Clear with one: d3d8emu draws it) */
            d8ClearRect(c->target != 0, 1, c->color, c->zMode == 1 ? 1.0f : 0.0f, c->rect[0], c->rect[1],
                        c->rect[2], c->rect[3]);
        else
            d8Clear(c->target != 0, 1, c->color, c->zMode == 1 ? 1.0f : 0.0f);
        return 1;
    case RHWOP_BEGIN:               /* 0x461850 (the whole viewport, no projection) + 0x4610b0 */
        drvSetProjection(1.0f, 0.0f);
        d8BeginScene();
        return 1;
    case RHWOP_END:                 /* 0x50ce70 + 0x4610d0 */
        d8EndScene();
        return 1;
    case RHWOP_GAMMA:               /* 0x45d6e0: the full screen gamma ramp; a window has none */
        return 1;
    case RHWOP_ZRANGE:              /* 0x45ff36: 0x460fa0 the range kept, 0x45dc90 the z buffer on */
        drvSetZRange(((const float *)a)[1], ((const float *)a)[2]);
        drvSetZEnable(*(const int *)a);
        return 1;
    }
    return 0;
}

/* modern (not in the original): a resolution the Options "Video options" list always offers, 32 bits, put among the
 * display's modes in their (width, height) order when the display does not report it (1280 x 800: the Steam Deck's
 * 16:10 screen). It is meant for a window or Display=borderless (the D3D 11 renderer draws at any size there);
 * modes[0] (the game resolution) stays first. Returns the new count. */
static int addFixedMode(int n, int w, int h, int deskBpp)
{
    int i, p;
    if (n >= RHW_MAXMODES || n < 1)
        return n;
    for (i = 0; i < n; i++)
        if (s_modeList[i].width == w && s_modeList[i].height == h && s_modeList[i].bpp == 32)
            return n;
    for (p = 1; p < n; p++)          /* the first 32-bit display mode larger than w x h (else the end) */
        if (s_modeList[p].bpp == 32 &&
            (s_modeList[p].width > w || (s_modeList[p].width == w && s_modeList[p].height > h)))
            break;
    for (i = n; i > p; i--)
        s_modeList[i] = s_modeList[i - 1];
    memset(&s_modeList[p], 0, sizeof(s_modeList[p]));
    s_modeList[p].width = w;
    s_modeList[p].height = h;
    s_modeList[p].bpp = 32;
    s_modeList[p].flags = 2 | (deskBpp == 32 ? 1u : 0u);
    s_modeList[p].refresh = 60;
    for (i = 0; i <= n; i++)
        s_modePtrs[i] = &s_modeList[i];
    logLevel(5, "rhwInit(): %ix%i added to the mode list as #%i (the display does not list it)\n", w, h, p);
    return n + 1;
}

/* the display's modes after the game mode (the original lists the Direct3D 8 adapter's modes, 0x45f6c0; flag 1
 * for the desktop's format). Rebuild: only the Options "Video options" page lists them (its resolution and colour
 * depth go into VideoRace); the rebuilt renderer keeps modes[0], the game resolution. */
static void addDisplayModes(void)
{
    int k, i, n = s_d3d11.nModes, w, h, bpp, hz, dw, dh, dbpp = 32, dhz;
    if (!platDisplayMode(-1, &dw, &dh, &dbpp, &dhz))    /* (EnumDisplaySettingsA, platsys_win32.c) */
        dbpp = 32;
    for (k = 0; n < RHW_MAXMODES; k++) {
        if (!platDisplayMode(k, &w, &h, &bpp, &hz))
            break;
        if (bpp != 16 && bpp != 32)
            continue;
        for (i = 0; i < n; i++)
            if (s_modeList[i].width == w && s_modeList[i].height == h && s_modeList[i].bpp == bpp)
                break;
        if (i < n)
            continue;
        memset(&s_modeList[n], 0, sizeof(s_modeList[n]));
        s_modeList[n].width = w;
        s_modeList[n].height = h;
        s_modeList[n].bpp = bpp;
        s_modeList[n].flags = 2 | (bpp == dbpp ? 1u : 0u);
        s_modeList[n].refresh = hz;
        s_modePtrs[n] = &s_modeList[n];
        n++;
    }
    n = addFixedMode(n, 1280, 800, dbpp);
    s_d3d11.nModes = n;
}

/* @ 0x46e330  the drivers and their modes */
int rhwInit(void)
{
    RHWMODE *m = &s_modeList[0];
    RECT r;
    logLevel(5, "rhwInit(): Entering with isInited = %i\n", s_inited);
    s_nDrivers = 0;
    logLevel(5, "rhwInit(): d3d8EnumDevices()\n");
    memset(&s_d3d11, 0, sizeof(s_d3d11));
    lstrcpyA(s_d3d11.name, "Direct3D 11");
    s_d3d11.caps = RHWC_HARDWARE | 2 | RHWC_WINDOWED | RHWC_FOG | RHWC_INDEXED | RHWC_GAMMA | RHWC_MULTISTAGE |
                   RHWC_MODESET | RHWC_LIGHT | RHWC_CUBEMAP;      /* no W buffer */
    s_d3d11.proc = d3d11Proc;
    memset(m, 0, sizeof(*m));
    if (modernBorderless()) {       /* modern: the game resolution (RcCarsRe.ini) on the primary monitor */
        m->width = g_modern.width;
        m->height = g_modern.height;
    } else if (!cfgGetInt("RHW", "XResolution", &m->width) || !cfgGetInt("RHW", "YResolution", &m->height) ||
               m->width < 320 || m->height < 200) {
        m->width = 640;
        m->height = 480;
    }
    m->flags = 3;                   /* 2 every mode (0x45f6c0), 1 the desktop's format (0x46e550) */
    m->bpp = 32;
    s_modePtrs[0] = m;
    s_d3d11.nModes = 1;
    s_d3d11.modes = s_modePtrs;
    addDisplayModes();
    modernMonitorRect(&r);
    s_d3d11.monitor = 0;
    s_d3d11.monitorLeft = r.left;
    s_d3d11.monitorTop = r.top;
    s_drivers[s_nDrivers++] = &s_d3d11;
    logLevel(5, "rhwInit(): d3d8EnumDevices(): complete, %i drivers\n", s_nDrivers);
    s_gamma = 0.14f;
    s_inited = 1;
    return 1;
}

/* @ 0x46e650 */
void rhwTerm(void)
{
    if (s_hwActive)
        rhwTermHW();
    if (s_driver)
        s_driver->proc(RHWOP_RELEASE, NULL, NULL);
    s_driver = NULL;
    s_modeSet = 0;
    s_inited = 0;
}

/* @ 0x46e710 */
int rhwGetDrivers(RHWDRIVER ***list)
{
    *list = s_drivers;
    return s_nDrivers;
}

/* @ 0x46e860  NULL: the last driver */
int rhwSelectDriver(const char *name)
{
    int i;
    if (!name && s_nDrivers > 0) {
        s_driver = s_drivers[s_nDrivers - 1];
        return s_driver->proc(RHWOP_SELECT, NULL, NULL);
    }
    for (i = 0; i < s_nDrivers; i++)
        if (!lstrcmpA(s_drivers[i]->name, name)) {
            s_driver = s_drivers[i];
            return s_driver->proc(RHWOP_SELECT, s_driver, NULL);
        }
    return 0;
}

/* @ 0x46eb70 */
RHWDRIVER *rhwGetDriver(void)
{
    return s_driver;
}

RHWMODE *rhwGetMode(void)
{
    return s_mode;
}

static void cfgFlag(const char *name, unsigned bit, unsigned *flags)
{
    int v;
    if (cfgGetInt("RHW", name, &v) && v)
        *flags |= bit;
    else
        *flags &= ~bit;
}

/* @ 0x46f6a0  the driver and the mode of the RHW section. The original takes the driver named by Driver and the
 * mode matching XResolution / YResolution / BPP; the rebuild's only driver and mode are taken whatever these say
 * (they name a Direct3D 8 adapter), and its display is always a window (borderless or framed). */
int rhwConfig(RHWDRIVER **drv, RHWMODE **mode, unsigned *flags)
{
    int mon;
    *drv = NULL;
    *mode = NULL;
    *flags = 0;
    cfgFlag("WindowMode", RHWF_WINDOW, flags);
    cfgFlag("WaitWSync", RHWF_WAIT_VSYNC, flags);
    cfgFlag("WaitPending", RHWF_WAIT_PENDING, flags);
    cfgFlag("DeactOff", RHWF_DEACT_OFF, flags);
    cfgFlag("ActOn", RHWF_ACT_ON, flags);
    cfgFlag("ShowShift", RHWF_SHOW_SHIFT, flags);
    *flags |= RHWF_WINDOW;          /* modern: no exclusive full screen yet */
    if (s_nDrivers < 1)
        return 0;
    *drv = s_drivers[0];
    *mode = (*drv)->modes[0];
    if (cfgGetInt("RHW", "Monitor", &mon))
        (*drv)->monitor = mon;
    return 1;
}

/* @ 0x46eb80  options: RHWO_WINDOW .. RHWO_VSYNC */
int rhwSetMode(RHWMODE *mode, HWND hwnd, unsigned options)
{
    if (!s_driver || options > 0x800 || s_hwActive)
        return 0;
    if (s_mode == mode && s_hwnd == hwnd && !((mode->options ^ options) & 0xf))
        return 1;
    if (s_modeSet && !(s_driver->caps & RHWC_MODESET))
        return 0;
    if ((options & RHWO_WINDOW) && (!(s_driver->caps & RHWC_WINDOWED) || !(mode->flags & 1)))
        options &= ~RHWO_WINDOW;
    if ((options & RHWO_TRIPLEBUF) && !(mode->flags & 2))
        options &= ~RHWO_TRIPLEBUF;
    mode->options = options;
    s_hwnd = hwnd;
    s_mode = mode;
    s_modeSet = 1;
    return 1;
}

/* @ 0x46ed90 */
int rhwInitHW(void)
{
    logLevel(5, "rhwInitHW(): >> Entering with (rhwActive = %i)\n", s_hwActive);
    if (s_hwActive) {
        logLevel(5, "rhwInitHW(): << already inited\n");
        return 1;
    }
    if (s_driver && s_mode && s_hwnd && s_driver->proc(RHWOP_SET_MODE, s_mode, s_hwnd) &&
        s_driver->proc(RHWOP_INIT, NULL, NULL) && texDriverOn()) {
        s_hwActive = 1;
        logLevel(5, "rhwInitHW(): <<\n");
        return 1;
    }
    logLevel(5, "rhwInitHW(): << faild\n");
    return 0;
}

/* @ 0x46ee50 */
void rhwTermHW(void)
{
    logLevel(5, "rhwTermHW(): >> Entering with (rhwActive = %i)\n", s_hwActive);
    if (s_hwActive) {
        texDriverOff();
        s_driver->proc(RHWOP_TERM, NULL, NULL);
        s_hwActive = 0;
        s_mode->options = 0;
    }
}

/* @ 0x46eeb0 */
int rhwIsActive(void)
{
    return s_hwActive;
}

static int changed(unsigned before, unsigned after, unsigned bit)
{
    return ((before ^ after) & bit) != 0;
}

/* @ 0x46eec0  switches mode options on or off; the driver follows the ones that changed */
int rhwSetOptions(unsigned o, int on)
{
    unsigned before, *opt;
    if (!s_hwActive || !s_driver || !s_mode)
        return 0;
    opt = &s_mode->options;
    before = *opt;
    if ((o & RHWO_WBUF) && !(s_driver->caps & RHWC_WBUF))
        o &= ~RHWO_WBUF;
    if ((o & RHWO_MULTISTAGE) && !(s_driver->caps & RHWC_MULTISTAGE))
        o &= ~RHWO_MULTISTAGE;
    if ((o & RHWO_FOG) && !(s_driver->caps & RHWC_FOG))
        o &= ~RHWO_FOG;
    if ((o & RHWO_LIGHT) && !(s_driver->caps & RHWC_LIGHT))
        o &= ~RHWO_LIGHT;
    if ((o & RHWO_ENVMAP) && !(s_driver->caps & RHWC_CUBEMAP))
        o &= ~RHWO_ENVMAP;
#define SETBIT(b) (*opt = on ? *opt | (b) : *opt & ~(unsigned)(b))
    if (o & RHWO_WBUF) {
        SETBIT(RHWO_WBUF);
        if (changed(before, *opt, RHWO_WBUF))
            drvSetZEnable(on);                  /* op 0x10: 0x460fa0 / 0x45dc90 */
    }
    if (o & RHWO_MULTISTAGE) {
        SETBIT(RHWO_MULTISTAGE);
        if (changed(before, *opt, RHWO_MULTISTAGE))
            drvSetMultiStage(on);               /* +0x138 0x45dd00 */
    }
    if (o & RHWO_BILINEAR)
        SETBIT(RHWO_BILINEAR);
    if (o & RHWO_MIPMAPS)
        SETBIT(RHWO_MIPMAPS);
    if (o & RHWO_ANISOTROPY)
        SETBIT(RHWO_ANISOTROPY);
    if (o & RHWO_MIPFILTER)
        SETBIT(RHWO_MIPFILTER);
    if (o & RHWO_VSYNC)
        SETBIT(RHWO_VSYNC);
    if (((o & RHWO_BILINEAR) && changed(before, *opt, RHWO_BILINEAR)) ||
        ((o & RHWO_MIPMAPS) && changed(before, *opt, RHWO_MIPMAPS)) ||
        ((o & RHWO_MIPFILTER) && changed(before, *opt, RHWO_MIPFILTER)) ||
        ((o & RHWO_ANISOTROPY) && changed(before, *opt, RHWO_ANISOTROPY)))
        d3d11Filters(1);                        /* +0x12c */
    if (o & 0x10000) {
        SETBIT(0x10000);
        if (changed(before, *opt, 0x10000))
            drvSetZFunc(on);                    /* +0x134 0x45dc00 */
    }
    if (o & RHWO_FOG) {
        SETBIT(RHWO_FOG);
        if (changed(before, *opt, RHWO_FOG))
            drvSetFog(on);                      /* +0x130 0x461970 */
    }
    if (o & RHWO_LIGHTMAPS)
        SETBIT(RHWO_LIGHTMAPS);
    if (o & RHWO_LIGHT)
        SETBIT(RHWO_LIGHT);
    if (o & RHWO_ENVMAP)
        SETBIT(RHWO_ENVMAP);
    if (o & RHWO_WIREFRAME) {
        SETBIT(RHWO_WIREFRAME);
        if (changed(before, *opt, RHWO_WIREFRAME))
            drvInstallRend();                   /* op 2: the fill mode */
    }
    if (o & 0x1000000) {
        SETBIT(0x1000000);
        if (changed(before, *opt, 0x1000000))
            drvSetZWrite(on);                   /* +0x13c 0x45dc60 */
    }
    /* RHWO_TEXCOMPRESS: +0x140 (0x46b190) picks the compressed texture formats; the rebuild uploads B8G8R8A8 */
#undef SETBIT
    return 1;
}

/* @ 0x46f390 */
unsigned rhwGetOptions(unsigned mask)
{
    return s_mode ? s_mode->options & mask : 0;
}

/* @ 0x46f3b0 */
void rhwBeginScene(void)
{
    s_driver->proc(RHWOP_BEGIN, NULL, NULL);
    texFrameBegin();
}

/* @ 0x46f3e0 */
void rhwEndScene(void)
{
    s_driver->proc(RHWOP_END, NULL, NULL);
    texFrameEnd();
}

/* @ 0x46f410 */
void rhwSwapBuffers(int vsync, int pending)
{
    s_driver->proc(RHWOP_SWAP, NULL, (void *)(UINT_PTR)((unsigned)pending << 16 | ((unsigned)vsync & 0xffff)));
}

/* @ 0x46f440 */
void rhwClearBackBuffer(int zMode, int target, unsigned color)
{
    RHWCLEAR c;
    memset(&c, 0, sizeof(c));
    c.zMode = zMode;
    c.target = target;
    c.color = color;
    s_driver->proc(RHWOP_CLEAR, &c, NULL);
}

/* @ 0x46f480  a rectangle of the buffers (zMode 1: depth 1.0; target: the colour too). The Direct3D 11 emulation
 * clears the whole depth buffer: within a frame of the menus nothing else reads the depth (the sprites are drawn
 * at depth 0, which passes everywhere). */
void rhwClearRect(int zMode, int target, unsigned color, int x0, int y0, int x1, int y1)
{
    RHWCLEAR c;
    memset(&c, 0, sizeof(c));
    c.useRect = 1;
    c.zMode = zMode;
    c.target = target;
    c.color = color;
    c.rect[0] = x0, c.rect[1] = y0, c.rect[2] = x1, c.rect[3] = y1;
    s_driver->proc(RHWOP_CLEAR, &c, NULL);
}

/* @ 0x46f510  the fog's colour, range and density (kept in 0x1476560 .. 0x147656c) to the driver as op 0xb
 * (0x4618e0) when it has the fog cap and the hardware runs; the rebuild calls the driver's function directly */
int rhwSetFog(unsigned color, float start, float end, float density)
{
    if (!s_driver || !(s_driver->caps & RHWC_FOG))
        return 0;
    if (!s_hwActive)
        return 0;
    drvSetFogParams(color, start, end, density);
    return 1;
}

/* @ 0x46f570  the depth range of driver op 0x10 (gmscene.c: Config.gm's REND_ZMin / REND_ZMax at a level's start,
 * REND_ZMinStd / REND_ZMaxStd at its end). The original calls the driver without checking that one runs. */
int rhwSetZRange(float zmin, float zmax)
{
    s_zRange.zmin = zmin;
    s_zRange.zmax = zmax;
    if (!s_driver)                  /* (rebuild only) */
        return 0;
    return s_driver->proc(RHWOP_ZRANGE, &s_zRange, NULL);
}

/* @ 0x46f5a0 */
int rhwSetGamma(float gamma)
{
    if (!s_driver || !(s_driver->caps & RHWC_GAMMA) || gamma < 1e-06f || gamma > 20.0f)
        return 0;
    s_gamma = gamma;
    if (s_hwActive)
        return s_driver->proc(RHWOP_GAMMA, &s_gamma, NULL);
    return 1;
}

/* ---- 2D ---- */

/* The original interface was laid out for 4:3. A wide render target therefore gets a centred 4:3 logical canvas;
 * its pixel coordinates are translated to the physical target when 2D polygons are submitted. Keeping the logical
 * dimensions during the render broadcast also means pixel-sized fonts, hit tests and normalized rectangles all use
 * the same coordinate system. The physical dimensions remain available outside the scoped UI pass. */
void r2dUiCanvas(int w, int h, int *canvasW, int *canvasH, int *offsetX, int *offsetY)
{
    int cw = w, ch = h, x = 0, y = 0;
    if (g_modern.uiAspectFix && !g_modern.vr && w > 0 && h > 0) {
        if ((long long)w * 3 > (long long)h * 4) {
            cw = (int)((long long)h * 4 / 3);
            x = (w - cw) / 2;
        } else {
            ch = (int)((long long)w * 3 / 4);
            y = (h - ch) / 2;
        }
        if (cw < 1)
            cw = 1;
        if (ch < 1)
            ch = 1;
    }
    if (canvasW)
        *canvasW = cw;
    if (canvasH)
        *canvasH = ch;
    if (offsetX)
        *offsetX = x;
    if (offsetY)
        *offsetY = y;
}

int r2dUiBegin(void)
{
    if (s_uiDepth++)
        return s_uiActive;
    s_uiSavedW = g_screenW;
    s_uiSavedH = g_screenH;
    s_uiPhysicalW = g_screenW;
    s_uiPhysicalH = g_screenH;
    r2dUiCanvas(s_uiPhysicalW, s_uiPhysicalH, &s_uiCanvasW, &s_uiCanvasH, &s_uiLeft, &s_uiTop);
    s_uiActive = (s_uiCanvasW != s_uiPhysicalW || s_uiCanvasH != s_uiPhysicalH || s_uiLeft || s_uiTop);
    if (s_uiActive) {
        g_screenW = s_uiCanvasW;
        g_screenH = s_uiCanvasH;
    }
    return s_uiActive;
}

void r2dUiEnd(void)
{
    if (!s_uiDepth)
        return;
    if (--s_uiDepth)
        return;
    if (s_uiActive) {
        g_screenW = s_uiSavedW;
        g_screenH = s_uiSavedH;
    }
    s_uiActive = 0;
    s_uiLeft = s_uiTop = 0;
}

/* Some passes inside the main GMP_RENDER broadcast must use physical-screen coordinates: the 3D scene and
 * full-width overlays such as the Lua mods' HUD. A suspend disables fitted-canvas mapping and restores the physical
 * target dimensions; nested scopes share one suspend, and the logical UI dimensions are restored afterwards. */
void r2dUiSuspendBegin(void)
{
    if (!s_uiDepth || s_uiSuspendDepth++)
        return;
    s_uiSuspendW = g_screenW;
    s_uiSuspendH = g_screenH;
    s_uiSuspendActive = s_uiActive;
    if (s_uiActive) {
        g_screenW = s_physicalW;
        g_screenH = s_physicalH;
        s_uiActive = 0;
    }
}

void r2dUiSuspendEnd(void)
{
    if (!s_uiSuspendDepth || --s_uiSuspendDepth)
        return;
    if (s_uiSuspendActive) {
        g_screenW = s_uiSuspendW;
        g_screenH = s_uiSuspendH;
        s_uiActive = 1;
    }
}

int r2dUiActive(void)
{
    return s_uiActive;
}

int r2dUiOffsetX(void)
{
    return s_uiActive ? s_uiLeft : 0;
}

int r2dUiOffsetY(void)
{
    return s_uiActive ? s_uiTop : 0;
}

/* Edge-anchored menu pieces, screenshot strips and race HUD widgets use a virtual display wider than the
 * fitted 4:3 canvas. UiEdgeAspect=auto uses the whole physical target; a fixed ratio caps that width (for example
 * 16:9 on a 32:9 monitor). Coordinates remain in logical-canvas units and are also used by hit tests. */
static void r2dUiEdgeMetrics(float *edge, float *scale)
{
    int w = s_physicalW > 0 ? s_physicalW : g_screenW;
    int h = s_physicalH > 0 ? s_physicalH : g_screenH;
    int cw, ch;
    float physicalAspect, targetAspect, targetW, sx = 1.0f, ex = 0.0f;
    r2dUiCanvas(w, h, &cw, &ch, NULL, NULL);
    if (w <= 0 || h <= 0 || cw <= 0 || ch <= 0 || cw >= w)
        goto done;
    physicalAspect = (float)w / (float)h;
    if (physicalAspect <= 4.0f / 3.0f)
        goto done;
    targetAspect = g_modern.uiEdgeAspect > 0.0f ? g_modern.uiEdgeAspect : physicalAspect;
    if (targetAspect < 4.0f / 3.0f)
        targetAspect = 4.0f / 3.0f;
    if (targetAspect > physicalAspect)
        targetAspect = physicalAspect;
    targetW = (float)ch * targetAspect;
    if (targetW > (float)w)
        targetW = (float)w;
    if (targetW < (float)cw)
        targetW = (float)cw;
    sx = targetW / (float)cw;
    ex = (sx - 1.0f) * 0.5f;
done:
    if (edge)
        *edge = ex;
    if (scale)
        *scale = sx;
}

/* Horizontal inset in logical-canvas units, limited by Display/UiEdgeAspect. */
float r2dUiEdgeFractionX(void)
{
    float edge;
    r2dUiEdgeMetrics(&edge, NULL);
    return edge;
}

/* Horizontal scale from a full-screen normalized layout into the capped virtual display. */
float r2dUiScaleX(void)
{
    float scale;
    r2dUiEdgeMetrics(NULL, &scale);
    return scale;
}

/* The HUD may extend beyond the fitted 4:3 canvas (for example, edge-anchored race widgets). Its clipping
 * viewport must therefore use the physical render target even while g_screenW/H describe the logical canvas. */
void r2dUiPhysicalSize(int *w, int *h)
{
    if (w)
        *w = s_physicalW;
    if (h)
        *h = s_physicalH;
}

/* The logical canvas is also needed outside the render scope: message-box members are created on a screen push,
 * and enum hit regions are evaluated from the physical mouse dispatcher between UI render passes. */
void r2dUiLogicalSize(int *w, int *h)
{
    int cw, ch;
    r2dUiCanvas(s_physicalW, s_physicalH, &cw, &ch, NULL, NULL);
    if (w)
        *w = cw;
    if (h)
        *h = ch;
}

/* Convert a physical mouse position into fractions of the logical canvas. Outside the viewport returns 0. */
int r2dUiMapPoint(int x, int y, float *out)
{
    int cw, ch, left, top;
    if (!out || s_physicalW <= 0 || s_physicalH <= 0)
        return 0;
    r2dUiCanvas(s_physicalW, s_physicalH, &cw, &ch, &left, &top);
    /* Horizontal menu controls are deliberately allowed to extend into the pillarbox bars. Map those mouse
     * positions to fractions outside [0, 1] so their expanded hit rectangles remain clickable; ordinary central
     * widgets still cannot match them. Vertical letterbox bars have no edge-anchored menu controls. */
    if (x < 0 || x >= s_physicalW || y < top || y >= top + ch) {
        out[0] = out[1] = -1.0f;
        return 0;
    }
    out[0] = (float)(x - left) / (float)cw;
    out[1] = (float)(y - top) / (float)ch;
    return 1;
}

/* @ 0x471310  the original also allocates a 0x234-byte block (0x405d00) that nothing reads */
int r2dInit(int w, int h)
{
    g_screenW = s_physicalW = w;
    g_screenH = s_physicalH = h;
    modernUiScaleUpdate(w, h);      /* modern: UiScale=auto follows the logical UI canvas when UiAspectFix is on */
    return 1;
}

/* @ 0x471340 */
void r2dTerm(void)
{
}

/* @ 0x471360 */
void r2dSetScreen(int w, int h)
{
    g_screenW = s_physicalW = w;
    g_screenH = s_physicalH = h;
}

/* @ 0x471380 */
void r2dToScreen(const float *in, float *out)
{
    if (in && out) {
        out[0] = (float)g_screenW * in[0];
        out[1] = (float)g_screenH * in[1];
        out[2] = (float)g_screenW * in[2];
        out[3] = (float)g_screenH * in[3];
    }
}

/* @ 0x4713c0 */
void r2dFromScreen(const float *in, float *out)
{
    if (in && out && g_screenW && g_screenH) {
        out[0] = in[0] / (float)g_screenW;
        out[1] = in[1] / (float)g_screenH;
        out[2] = in[2] / (float)g_screenW;
        out[3] = in[3] / (float)g_screenH;
    }
}

/* @ 0x4718f0  a line between two points in screen fractions (alpha blended unless opaque) */
void r2dLine(const float *a, const float *b, unsigned color)
{
    RENDVERTEX v[2];
    RENDMAT m;
    memset(v, 0, sizeof(v));
    memset(&m, 0, sizeof(m));
    m.flags = (color & 0xff000000u) != 0xff000000u ? RENDF_SCREEN | RENDF_BLEND | RENDF_BLEND_ALPHA : RENDF_SCREEN;
    m.tfactor = color;
    v[0].color = v[1].color = color;
    v[0].x = (float)g_screenW * a[0];
    v[0].y = (float)g_screenH * a[1];
    v[1].x = (float)g_screenW * b[0];
    v[1].y = (float)g_screenH * b[1];
    rendLine(&v[0], &v[1], &m);
}

/* @ 0x471420  1 when the point is inside the rectangle (edges count as inside) */
int r2dPointInRect(const float *rect, const float *p)
{
    POLY2 poly;
    if (!rect || !p)
        return 0;
    poly.count = 4;
    poly.pt[0][0] = rect[0], poly.pt[0][1] = rect[1];
    poly.pt[1][0] = rect[2], poly.pt[1][1] = rect[1];
    poly.pt[2][0] = rect[2], poly.pt[2][1] = rect[3];
    poly.pt[3][0] = rect[0], poly.pt[3][1] = rect[3];
    return pointInPoly2(&poly, p, 1e-6f);
}

static unsigned blendFlags(unsigned flags)
{
    unsigned f = RENDF_SCREEN;
    if (flags & 2)
        f = RENDF_SCREEN | RENDF_BLEND | RENDF_BLEND_ADD;
    if (flags & 4)
        f |= RENDF_BLEND | RENDF_BLEND_ALPHA;
    if (flags & 8)
        f |= RENDF_BLEND;
    return f;
}

/* the corners (x0, y0) (x0, y1) (x1, y1) (x1, y0) with the uv rectangle's matching corners */
static void quad(RENDVERTEX *v, float x0, float y0, float x1, float y1, unsigned color, const float *uv)
{
    memset(v, 0, 4 * sizeof(RENDVERTEX));
    v[0].x = x0, v[0].y = y0, v[0].u0 = uv[0], v[0].v0 = uv[1];
    v[1].x = x0, v[1].y = y1, v[1].u0 = uv[0], v[1].v0 = uv[3];
    v[2].x = x1, v[2].y = y1, v[2].u0 = uv[2], v[2].v0 = uv[3];
    v[3].x = x1, v[3].y = y0, v[3].u0 = uv[2], v[3].v0 = uv[1];
    v[0].color = v[1].color = v[2].color = v[3].color = color;
}

static int uiFullRect(const float *rect)
{
    return s_uiActive && rect && rect[0] == 0.0f && rect[1] == 0.0f && rect[2] == 1.0f && rect[3] == 1.0f;
}

/* @ 0x471490  a filled rectangle without texture, or its outline (flags & 1) */
void r2dRect(const float *rect, unsigned color, unsigned flags)
{
    static const float noUV[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    RENDVERTEX v[4];
    RENDMAT m;
    int full = uiFullRect(rect);
    quad(v, full ? 0.0f : (float)g_screenW * rect[0], full ? 0.0f : (float)g_screenH * rect[1],
         full ? (float)s_uiPhysicalW : (float)g_screenW * rect[2],
         full ? (float)s_uiPhysicalH : (float)g_screenH * rect[3], color, noUV);
    memset(&m, 0, sizeof(m));
    m.flags = blendFlags(flags);
    rendSetState(&m);
    if (full)
        rendUiAspectBypass(1);
    if (flags & 1) {
        rendLine(&v[0], &v[1], NULL);
        rendLine(&v[1], &v[2], NULL);
        rendLine(&v[2], &v[3], NULL);
        rendLine(&v[3], &v[0], NULL);
        if (full)
            rendUiAspectBypass(0);
        return;
    }
    rendPoly(4, v, NULL);
    if (full)
        rendUiAspectBypass(0);
}

static void sprite(float x0, float y0, float x1, float y1, TEXTURE *tex, unsigned color, unsigned flags,
                   const float *uv, int full)
{
    RENDVERTEX v[4];
    RENDMAT m;
    memset(&m, 0, sizeof(m));
    m.flags = blendFlags(flags);
    m.nLayers = 1;
    m.layer[0] = tex;
    m.slot[0] = 0;
    quad(v, x0, y0, x1, y1, color, uv ? uv : s_fullUV);
    rendSetState(&m);
    if (full)
        rendUiAspectBypass(1);
    rendPoly(4, v, NULL);
    if (full)
        rendUiAspectBypass(0);
}

/* @ 0x471610  a textured rectangle in screen fractions; uv NULL: the whole texture */
void r2dSprite(const float *rect, TEXTURE *tex, unsigned color, unsigned flags, const float *uv)
{
    int full = uiFullRect(rect);
    sprite(full ? 0.0f : (float)g_screenW * rect[0], full ? 0.0f : (float)g_screenH * rect[1],
           full ? (float)s_uiPhysicalW : (float)g_screenW * rect[2],
           full ? (float)s_uiPhysicalH : (float)g_screenH * rect[3], tex, color, flags, uv, full);
}

/* @ 0x471790  the same in pixels */
void r2dSpritePixels(const float *rect, TEXTURE *tex, unsigned color, unsigned flags, const float *uv)
{
    sprite(rect[0], rect[1], rect[2], rect[3], tex, color, flags, uv, 0);
}
