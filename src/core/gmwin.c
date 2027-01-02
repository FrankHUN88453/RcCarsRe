/* Main window and main loop (0x48b9c0 - 0x48c4d0). */
#include "gm.h"
#include <mmsystem.h>
#include <stdlib.h>
#include "gmp.h"
#include "modern.h"
#include "rhw.h"
#include "rend.h"
#include "gminput.h"
#include "gmview.h"
#include "font.h"
#include "gamefont.h"
#include "d3d8emu.h"
#include "shd.h"
#include "vr.h"
#include "discord.h"
#include "devmode.h"
#include "padcam.h"
#ifdef RC_NATIVE_RENDER
#include "menu3d.h"
#include "hotreload.h"
#endif
#include "luamod.h"
#include "luafx.h"
#include "moddisable.h"
#include "gamepad.h"
#include "plat.h"
#include "race.h"
#include "gmload.h"
#ifdef RC_NATIVE_RENDER
#include "nperf.h"
#include "nload.h"
#endif

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

HWND g_hWnd;                        /* 0x58460c */
volatile unsigned g_fps;            /* 0x148fe10 */
volatile int g_quit;                /* 0x148fc70 */
int g_appIcon;                      /* 0x148fc60 */

static HANDLE s_frameEvent;         /* 0x148fc68 */
static HANDLE s_timerThread;        /* 0x148fc6c */
static int s_suspended;             /* 0x148fc50 */
static int s_inPump;                /* 0x148fc58 */
static int s_closing;               /* 0x148fc64 */
static int s_closeLater;            /* rebuild only: a close that came while a map was being unloaded */

#define MAINCLASS "CRS_GAMES_MAINHWND"

/* @ 0x48b9c0  0 = another instance runs (it is brought to the front) */
int gmCheckInstance(void)
{
#ifdef RCRE_PLAT_SDL
    /* (SDL3 build, interim) the SDL window has SDL's class, not MAINCLASS: no check for a second instance yet */
    logLevel(0, "_gmCheckInstance(): SDL build, no check for a previous instance (interim)\n");
    return 1;
#else
    HWND other;
    logLevel(0, "_gmCheckInstance(): Finding previous game instance...\n");
    other = FindWindowA(MAINCLASS, NULL);
    if (other) {
        logLevel(0, "_gmCheckInstance(): Find successs: 0x%08X. Current instance canceled\n", (unsigned)(UINT_PTR)other);
        ShowWindow(other, SW_SHOW);
        SetForegroundWindow(other);
        return 0;
    }
    logLevel(0, "_gmCheckInstance(): unsuccessfull, continue installation\n");
    return 1;
#endif
}

/* @ 0x401330 */
static void gmFatal(const char *fmt, DWORD code)
{
    char buf[256];
    _snprintf(buf, sizeof(buf), fmt, (int)code);
    buf[sizeof(buf) - 1] = 0;
    platErrorBox("CREAT Games", buf);
}

/* @ 0x48ba40 */
int gmCreateWnd(void)
{
#ifdef RCRE_PLAT_SDL
    /* (SDL3 build, plat_sdl.c) an SDL window instead of the class and CreateWindowEx: hidden until
     * _GM_INIT_SHOW_WND, borderless over the primary monitor or the original 640 x 480 (DPI scaled; SDL's size is
     * the client area's, CreateWindowEx's the frame's) */
    RECT r;
    int ok;
    if (modernBorderless()) {
        modernMonitorRect(&r);
        ok = platSdlCreateWindow("CREAT Games", r.left, r.top, r.right - r.left, r.bottom - r.top, 1, g_appIcon);
    } else
        ok = platSdlCreateWindow("CREAT Games", 0, 0, modernScale(NULL, 640), modernScale(NULL, 480), 0, g_appIcon);
    if (!ok) {
        gmFatal("CreateWindowEx() fail. Error code %i", 0);
        return 0;
    }
    g_hWnd = (HWND)platSdlNativeWindow();
    return 1;
#else
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = gmWndProc;
    wc.hInstance = g_hInstance;
    wc.hIcon = (HICON)LoadImageA(g_hInstance, MAKEINTRESOURCEA(g_appIcon & 0xffff), IMAGE_ICON, 32, 32, 0);
    /* (rebuild only) the title bar's / taskbar's small icon from the same multi-size icon */
    wc.hIconSm = (HICON)LoadImageA(g_hInstance, MAKEINTRESOURCEA(g_appIcon & 0xffff), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = MAINCLASS;
    if (!RegisterClassExA(&wc)) {
        WNDCLASSA old;              /* the original passes &wc.style, which only lines up in a 32-bit build */
        logErr("RegisterClassEx(): Failed with error code %i", (int)GetLastError());
        old.style = wc.style;
        old.lpfnWndProc = wc.lpfnWndProc;
        old.cbClsExtra = wc.cbClsExtra;
        old.cbWndExtra = wc.cbWndExtra;
        old.hInstance = wc.hInstance;
        old.hIcon = wc.hIcon;
        old.hCursor = wc.hCursor;
        old.hbrBackground = wc.hbrBackground;
        old.lpszMenuName = wc.lpszMenuName;
        old.lpszClassName = wc.lpszClassName;
        if (!RegisterClassA(&old)) {
            logErr("RegisterClass(): Failed with error code %i", (int)GetLastError());
            gmFatal("RegisterClass() fail. Error code %i", GetLastError());
            return 0;
        }
    }
    if (modernBorderless()) {       /* modern: a popup covering the primary monitor */
        RECT r;
        modernMonitorRect(&r);
        g_hWnd = CreateWindowExA(0, MAINCLASS, "CREAT Games", WS_POPUP | WS_CLIPCHILDREN, r.left, r.top,
                                 r.right - r.left, r.bottom - r.top, NULL, NULL, g_hInstance, NULL);
    } else {                        /* modern: DPI scaled, original 640 x 480 */
        g_hWnd = CreateWindowExA(0, MAINCLASS, "CREAT Games", 0x2cb0000, 0, 0, modernScale(NULL, 640),
                                 modernScale(NULL, 480), NULL, NULL, g_hInstance, NULL);
    }
    if (!g_hWnd) {
        logErr("CreateWindowEx(): Failed with error code %i", (int)GetLastError());
        gmFatal("CreateWindowEx() fail. Error code %i", GetLastError());
        return 0;
    }
    return 1;
#endif
}

#ifndef RCRE_PLAT_SDL
/* the thread's messages (the original: PeekMessageA, TranslateMessage, DispatchMessageA). Rebuild: taken as Unicode -
 * the game's window is an ANSI one, so PeekMessageA handed a typed letter over in the system's ANSI code page and a
 * Cyrillic letter came as '?' on a Windows without the Russian locale (user report 2026-11-21: Cyrillic could not be
 * typed in the chat). The game window's WM_CHAR goes on as a byte of the game language's code page (lang.c
 * langCharFromUnicode; a character without one is dropped), every other message as before (DispatchMessageW: Windows
 * converts what an ANSI window procedure needs). */
static void pumpMessages(void)
{
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        if (m.message == WM_CHAR && g_hWnd && m.hwnd == g_hWnd && !IsWindowUnicode(m.hwnd)) {
            int c = langCharFromUnicode((unsigned)m.wParam);
            if (c < 0)
                continue;
            m.wParam = (WPARAM)c;
            DispatchMessageA(&m);
        } else
            DispatchMessageW(&m);
    }
}
#endif

/* @ 0x48bb90 */
void gmTermWnd(void)
{
#ifdef RCRE_PLAT_SDL
    platSdlPump(0);                 /* (SDL3 build) the pending events, then the window */
    platSdlDestroyWindow();
    g_hWnd = NULL;
#else
    pumpMessages();
    DestroyWindow(g_hWnd);
    UnregisterClassA(MAINCLASS, g_hInstance);
#endif
}

/* PostMessage(g_hWnd, WM_CLOSE): the close arrives through the message loop (SDL3 build: as SDL's close request) */
static void postClose(void)
{
#ifdef RCRE_PLAT_SDL
    platSdlPostClose();
#else
    PostMessageA(g_hWnd, WM_CLOSE, 0, 0);
#endif
}

/* @ 0x48bda0 */
void gmQuit(void)
{
    g_quit = 1;
    postClose();
}

#ifdef _WIN32
/* @ 0x48c4d0  frame timer: signal, sleep 1000 / fps ms */
static DWORD WINAPI gmTimerThread(LPVOID param)
{
    volatile DWORD *interval = (volatile DWORD *)param;
    for (;;) {
        SetEvent(s_frameEvent);
        Sleep(*interval);
    }
}
#endif

static unsigned s_frameMs;          /* 0x148fc54 smoothed frame time */
static DWORD s_lastTime;            /* 0x148fc5c */

/* modern frame timing (RcCarsRe.ini FpsLimit other than "original"): the frame time in seconds from
 * QueryPerformanceCounter, smoothed like the original (51 % measured, 49 % the last dt) but kept as a float
 * instead of whole milliseconds of timeGetTime, which are 0 or 15/16 ms apart above 64 fps. */
static int64_t s_qpcFreq, s_qpcLast, s_qpcStart;    /* platCounter (QueryPerformanceCounter) */
static double s_frameSec = 0.1;
static unsigned s_frames0, s_framesMid;    /* frame count and game time at the loop's start and 4 s later */
static float s_time0, s_timeMid;           /* (for the exit log) */
static int64_t s_qpcMid;

static double qpcSeconds(int64_t a, int64_t b)
{
    return (double)(b - a) / (double)s_qpcFreq;
}

/* Rebuild only, a test aid (default off): RCCARSRE_HITCHLOG=1 writes a log line for every frame that took more than
 * 3 times the usual (and more than 3 ms): its parts (the game's objects, the present of the frame before, the
 * drawing) and what was made in it for the first time - textures uploaded (tex.c), pipeline / state objects and
 * shaders (the renderer backends). For the question whether a preload at the race's load would remove stutter. */
unsigned g_hitchCount[4];           /* textures, pipeline / state objects, shaders */
static int s_hitchOn = -1, s_hitchLines;
static int64_t s_hitchB, s_hitchC;
static unsigned s_hitchLast[4];
static double s_hitchAvg;

static void hitchFrame(int64_t a, int64_t d)
{
    double ms;
    if (s_hitchOn < 0) {
        const char *v = getenv("RCCARSRE_HITCHLOG");
        s_hitchOn = v && atoi(v) > 0;
    }
    if (!s_hitchOn)
        return;
    ms = qpcSeconds(a, d) * 1000.0;
    if (s_hitchAvg > 0.0 && ms > 3.0 && ms > s_hitchAvg * 3.0 && s_hitchLines < 400) {
        s_hitchLines++;
        logMsg("hitch: frame %u at %.2f s: %.2f ms (usual %.2f; game %.2f, present %.2f, drawing %.2f); made: "
               "%u textures, %u pipelines / states, %u shaders",
               g_gmp.frames, qpcSeconds(s_qpcStart, d), ms, s_hitchAvg, qpcSeconds(a, s_hitchB) * 1000.0,
               qpcSeconds(s_hitchB, s_hitchC) * 1000.0, qpcSeconds(s_hitchC, d) * 1000.0,
               g_hitchCount[0] - s_hitchLast[0], g_hitchCount[1] - s_hitchLast[1], g_hitchCount[2] - s_hitchLast[2]);
    } else {
        s_hitchAvg = s_hitchAvg > 0.0 ? s_hitchAvg * 0.95 + ms * 0.05 : ms;     /* (the usual frame: no spikes in it) */
    }
    memcpy(s_hitchLast, g_hitchCount, sizeof(s_hitchLast));
}

/* modern FpsLimit=n: wait until the next 1/n s slot; a high-resolution waitable timer sleeps to about 1 ms
 * before it, the rest is spun. A frame that is late by more than a slot restarts the schedule. */
/* (2026-12-13, the user: "A videók legyenek 30fps, menü 60fps, játék az meg korlátlan, de a játékos beállításától
 * függ": the intro video is paced at 30 fps and every screen but the race itself (menus, pause, results, loading)
 * at 60, so an uncapped GPU no longer burns thousands of frames a second on them; the race keeps FpsLimit as the
 * player set it. MenuFpsLimit (2027-01-02, GitHub issue 12) is that 60, off: as in the race. A lower FpsLimit is kept everywhere: the caps only lower the rate, never raise it.) */
static int modernPaceLimit(void)
{
    int cap, lim = g_modern.fpsLimit;           /* (0: none) */
    struct GMPGROUP *top = gmpGetTopScreen();
    if (g_introState >= 2 && g_introState <= 4)
        cap = 30;                               /* the intro video's parts playing (intro.c states 2 .. 4) */
#ifdef RC_NATIVE_RENDER
    else if (nloadBusy())
        return lim;                             /* (a level loads: its frames do the work, no wait) */
#endif
    else if (!top || top != gmRaceScreen())
        cap = g_modern.menuFps;                 /* a menu, the pause dialog, the results, loading */
    else
        return lim;                             /* the race: the player's FpsLimit */
    return lim > 0 && (lim < cap || cap <= 0) ? lim : cap;
}

static void modernPace(void)
{
#ifdef _WIN32
    static HANDLE timer;
#endif
    static int made;
    static int64_t next;
    int64_t now, period, rest;
    int limit = modernPaceLimit();
    if (limit <= 0)
        return;
    if (!made) {
        made = 1;
#ifdef _WIN32
        timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        logMsg("modernPace: %s waitable timer", timer ? "high-resolution" : "normal");
        if (!timer)
            timer = CreateWaitableTimerW(NULL, FALSE, NULL);
#else
        logMsg("modernPace: 1 ms sleeps (Linux: nanosleep)");
#endif
    }
    period = s_qpcFreq / limit;
    now = platCounter();
    if (!next || now - next > period) {
        if (next)
            logLevel(8, "modernPace: late by %.1f ms, restarting\n", qpcSeconds(next, now) * 1000.0);
        next = now;
    }
    next += period;
    for (;;) {
        now = platCounter();
        rest = next - now;
        if (rest <= 0)
            break;
        rest = rest * 1000000 / s_qpcFreq;              /* microseconds */
        if (rest > 1500) {
#ifdef _WIN32
            LARGE_INTEGER due;
            due.QuadPart = -(rest - 1000 > 4000 ? 4000 : rest - 1000) * 10;   /* 100 ns units, relative; long
                                                                 * waits overslept (30 fps gave 28.6), so 4 ms steps */
            if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE))
                WaitForSingleObject(timer, INFINITE);
            else
                Sleep(1);
#else
            platSleep(1);
#endif
        } else
            YieldProcessor();
    }
}

/* modern (RcCarsRe.ini ShowFps): the frames of the last half second, at the top right */
static void fpsDraw(void)
{
    static DWORD start;
    static int frames;
    static char text[32];
    const FONT *f = g_fontSmash20 && fontReady(g_fontSmash20) ? g_fontSmash20 : g_sysFont;
    DWORD now = platTicksMs();
    float r[4];
    frames++;
    if (!start)
        start = now;
    else if (now - start >= 500) {
        _snprintf(text, sizeof(text), "%.0f fps  %.1f ms", frames * 1000.0 / (double)(now - start),
                  (double)(now - start) / frames);
        text[sizeof(text) - 1] = 0;
        frames = 0;
        start = now;
    }
    if (!text[0] || !f || !fontReady(f))
        return;
    r[0] = 0.0f;
    r[1] = 6.0f;
    r[2] = (float)g_screenW - 12.0f;
    r[3] = 60.0f;
    fontDrawTextF(f, text, r, FONT_PROP | FONT_RIGHT, 0xffffff40u);
}

/* rebuild only, a test aid (default off): RCCARSRE_KEYTEST=<frame>:<item>[,<frame>:<item>...] sends the game's own
 * window key messages in main loop frame <frame> (counted from the loop's start), before that frame's message pump:
 * <item> = a virtual key in hex (WM_KEYDOWN, and WM_KEYUP two frames later; the scan code from MapVirtualKey),
 * c<hex> (one WM_CHAR) or q (the window's close). The messages go through the window's own procedure - on the SDL3 build SDL's, which turns
 * them into SDL events (plat_sdl.c) - so both builds' keyboard paths can be compared by frame dumps. Nothing reaches
 * other windows or the system; the keys count while the window is not in front (inpKeyTestFocus). */
static void keyTest(unsigned frame)
{
    static int inited, n;
    static struct {
        unsigned frame, code;
        int ch;
    } ev[32];
    int i;
    if (!inited) {
        const char *e = getenv("RCCARSRE_KEYTEST");
        inited = 1;
        while (e && *e && n < 32) {
            char *end;
            ev[n].frame = (unsigned)strtoul(e, &end, 10);
            if (*end != ':')
                break;
            e = end + 1;
            ev[n].ch = *e == 'c' || *e == 'C' ? 1 : *e == 'q' || *e == 'Q' ? 2 : 0;
            if (ev[n].ch)
                e++;
            ev[n].code = (unsigned)strtoul(e, &end, 16);
            n++;
            e = *end == ',' ? end + 1 : end;
        }
        if (n) {
            inpKeyTestFocus(1);
            logMsg("RCCARSRE_KEYTEST: %i key events", n);
        }
    }
    for (i = 0; i < n; i++) {
        unsigned vk = ev[i].code, sc = platVkToScan(vk);    /* (MapVirtualKeyA VK_TO_VSC_EX) */
        int ext = (sc & 0xff00) || (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE ||
                  vk == VK_DIVIDE || (vk >= VK_LWIN && vk <= VK_APPS);     /* (MapVirtualKey leaves the E0 out) */
        LPARAM lp = 1 | (LPARAM)(sc & 0xff) << 16 | (ext ? (LPARAM)1 << 24 : 0);
        if (ev[i].ch == 2) {
            if (frame == ev[i].frame) {     /* (q: the window closed, as the close button) */
                logMsg("RCCARSRE_KEYTEST: frame %u close", frame);
                platPostClose();
            }
        } else if (ev[i].ch) {
            if (frame == ev[i].frame) {
                logMsg("RCCARSRE_KEYTEST: frame %u WM_CHAR 0x%02x", frame, vk);
                platSendToGame(WM_CHAR, (WPARAM)vk, 1);
            }
        } else if (frame == ev[i].frame) {
            logMsg("RCCARSRE_KEYTEST: frame %u WM_KEYDOWN vk 0x%02x scan 0x%x", frame, vk, sc);
            platSendToGame(WM_KEYDOWN, (WPARAM)vk, lp);
        } else if (frame == ev[i].frame + 2)
            platSendToGame(WM_KEYUP, (WPARAM)vk, lp | (LPARAM)0xc0000000);
    }
}

/* @ 0x48bdc0  time, gmp frame, the per-frame broadcasts and the frame's picture: the last one is shown, then
 * GMP_RENDER draws the next ('GRND' alone while it loads) between rendBeginFrame and rendEndFrame; the frame's
 * light / shadow sources are dropped after it (shdDropAllSources 0x44c740, src\render\shd.c). */
void gmFrameTick(void)
{
    unsigned ms = s_frameMs, failId;
    /* REND_BkColor / REND_UseBkColor: a missing variable reads as the default 0x490210 registers (0 / 1), as the
     * original's store does; the rebuild's store has no registered defaults. (useBk was 0 here: under -dev, where the
     * race screen 0x4c8aa0 does not set REND_UseBkColor, the colour buffer was never cleared, so whatever no geometry
     * covers - out of the level with noclip - kept the last frames' pixels and went black under the pause menu's
     * shade.) */
    int fixed, failNmb, vsync = 0, pending = 0, bkColor = 0, useBk = 1;
    DWORD now;
    logLevel(8, "Entering to call frame\n");
    if (g_dev)                                      /* (modern developer mode: the typed commands, the log flush) */
        devFrameBegin();
    if (g_modern.vr)                                /* (modern VR: the runtime's events, recentre, focus loss) */
        vrPoll();
    if (g_devMode && cfgGetInt(NULL, "FixedTime", &fixed) && fixed)
        gmpSetElapsedTime((unsigned)fixed, 0.0001f, 0.2f);
    else if (g_modern.fpsLimit != FPS_ORIGINAL || (g_modern.vr && vrRunning())) {
        /* (VR: the float seconds of the runtime's display steps whatever FpsLimit says) */
        double dt = s_frameSec;                     /* modern: the float seconds, same clamp */
        g_gmp.dt = (float)(dt < 0.0001 ? 0.0001 : dt > 0.2 ? 0.2 : dt);
        ms = (unsigned)(dt * 1000.0);
    } else
        gmpSetElapsedTime(ms, 0.0001f, 0.2f);
    {   /* rebuild only, a test aid (default off): RCCARSRE_FIXEDDT=<fps> makes every frame's time 1 / fps s, so that
         * the frame dumps of two runs (the D3D11 and the Vulkan renderer) show the same game state at the same frame */
        static float fixedDt = -1.0f;
        if (fixedDt < 0.0f) {
            const char *v = getenv("RCCARSRE_FIXEDDT");
            fixedDt = v && atoi(v) > 0 ? 1.0f / (float)atoi(v) : 0.0f;
            if (fixedDt > 0.0f)
                logMsg("RCCARSRE_FIXEDDT: every frame %.6f s", (double)fixedDt);
        }
        if (fixedDt > 0.0f) {
            g_gmp.dt = fixedDt;
            ms = (unsigned)(fixedDt * 1000.0f);
        }
    }
    if (g_dev)                                      /* (modern developer mode: `timescale`) */
        g_gmp.dt *= devTimeScale();
    g_gmp.dt *= luaFxTimeScale();                   /* (modern Lua rc.timeScale, 1 without a script's) */
    logLevel(8, "gmpCallFrame with elapsed time %i\n", ms);
    PLAT_STAGE("frame: gmpCallFrame");
    gmpCallFrame(0xfffffffeu, 0.0f, 0.0f);
    modernClockTick();                              /* (modern) the modern effects' clock, standing while idle */
    discordTick();                                  /* (modern) the Discord presence: a compare, the I/O elsewhere */
    gmpBroadcast(GMP_TIMER_CLASS, NULL, GMPB_FLAGGED | GMPB_CLASSES | GMPB_SORTED, NULL, &failId, &failNmb);
    PLAT_STAGE("frame: GMP_TIMER broadcast (game objects, loading steps)");
    gmpBroadcastMsg(GMP_TIMER, NULL, GMPB_SORTED);
    gmpBroadcastMsg(0x80, NULL, GMPB_SORTED);
    /* (modern Lua) the mods' scripts: onFrame, onMenu, hot reload. After the frame's timers (2026-11-15, it was
     * before them): the race's values the scripts read are this frame's, the ones the HUD draws (the user saw the
     * laptime_hud example a frame behind the HUD's timer), and a script camera set in onFrame moves this frame's
     * view (0x66 below) */
#ifdef RC_NATIVE_RENDER
    hotReloadFrame();                               /* (native renderer: [Mods] HotReload, src\modern\hotreload.c) */
#endif
    luaModsFrame(g_gmp.dt);
    modsDisableFrame();                             /* (modern Lua) a mod that disabled itself: the reload, its notice */
#ifdef RC_NATIVE_RENDER
    menu3dFrame(g_gmp.dt);                          /* (native renderer: a mod's 3D menu scene, src\modern\menu3d.c) */
#endif
    {   /* (a test aid, off unless RCCARSRE_EXPORT is set: the loaded level as glTF, src\modern\lvlexport.c) */
        extern void lvlExportFrame(void);
        lvlExportFrame();
    }
    {   /* the views: 0x66 with the camera to the view's owner (the car moves its camera), then 0x67 to all */
        int v;
        for (v = 0; v < viewCount(); v++) {
            R3D_CAMERA *cam = viewGet(v);
            GMPADDR *owner;
            if (!cam)
                continue;
            owner = viewGetOwner(cam, NULL);
            if (owner)
                gmpSendMsg(owner, 0x66, cam, NULL);
#ifdef RC_NATIVE_RENDER
            gmSceneFixCam(cam, v);                  /* (a test aid, off unless RCCARSRE_FIXCAM is set) */
            nloadCamera(cam, v);                    /* (a level loads: the warm-up's place, src\native\nload.c) */
#endif
            luaFxCamPaused(cam, v);                 /* (modern Lua rc.camera while the race is paused) */
            if (g_dev)                              /* (modern developer mode: freecam, the model viewer) */
                devViewCamera(v, cam);
            gmpBroadcastMsg(0x67, cam, GMPB_SORTED);
        }
    }
    gmpBroadcastMsg(0x8a, NULL, GMPB_SORTED);
    mouseCamFrameEnd();                             /* (modern MouseCamera: the cursor's capture, padcam.c) */
    s_hitchB = s_hitchC = platCounter();            /* (RCCARSRE_HITCHLOG: the game's part ends) */
    if (rhwIsActive()) {
        cfgGetInt(NULL, "VIDEO_VSync", &vsync);
        cfgGetInt(NULL, "VIDEO_Pending", &pending);
        if (g_modern.vsync >= 0)                    /* modern: RcCarsRe.ini VSync */
            d8SetVSync(g_modern.vsync);
        logLevel(8, "rhwSwapBuffers(%i, %i)\n", vsync, pending);
        PLAT_STAGE("frame: rhwSwapBuffers (present)");
        rhwSwapBuffers(vsync, pending);
        s_hitchC = platCounter();
        logLevel(8, "Call rhwBeginScene\n");
        rhwBeginScene();
        logLevel(8, "Call rendBeginFrame\n");
        rendBeginFrame();
        logLevel(8, "Call rhwClearBackBuffer\n");
        cfgGetInt(NULL, "REND_BkColor", &bkColor);
        cfgGetInt(NULL, "REND_UseBkColor", &useBk);
        rhwClearBackBuffer(1, useBk, (unsigned)bkColor);
        if (!gmHwBusy()) {
            PLAT_STAGE("frame: GMP_RENDER broadcast");
#ifdef RC_NATIVE_RENDER
            menu3dDraw();                           /* (native renderer: the mod's 3D scene behind the menus, when one shows) */
#endif
            r2dUiBegin();                           /* modern: one logical 4:3 canvas for every built-in 2D UI pass */
            gmpBroadcastMsg(GMP_RENDER, NULL, GMPB_SORTED | GMPB_VISIBLE);
            /* Lua HUD coordinates are defined over the physical screen (800x600 virtual units), not the
             * fitted 4:3 canvas used by the built-in interface. Restore physical dimensions only for this draw. */
            r2dUiSuspendBegin();
            luaModsDraw();                          /* (modern Lua) the scripts' HUD texts, images, rectangles */
            r2dUiSuspendEnd();
            if (g_modern.showFps && !luaFxHudHidden())  /* (modern Lua rc.hud(false)) */
                fpsDraw();
            r2dUiEnd();                             /* restore the physical render size before non-UI developer tools */
            if (g_dev)
                devDraw();
        } else
            gmpSendMsgId(GMP_FOURCC('G', 'R', 'N', 'D'), 0, GMP_RENDER, NULL, NULL);
        logLevel(8, "Call shdDropAllSources\n");
        shdDropAllSources();                        /* 0x48c016 */
        logLevel(8, "Call rendEndFrame\n");
        PLAT_STAGE("frame: rendEndFrame");
        rendEndFrame();
        logLevel(8, "Call rhwEndScene\n");
        rhwEndScene();
    }
    /* 51 % of the measured time and 49 % of the last frame's, in ms */
    {
        int64_t q = platCounter();
        double measured = qpcSeconds(s_qpcLast, q);
        if (g_modern.vr && vrRunning() && vrFrameStep() > 0.0)
            measured = vrFrameStep();               /* (VR: the step of the predicted display times) */
        s_frameSec = measured * 0.51 + (double)g_gmp.dt * 0.49;    /* modern: used for the dt */
        hitchFrame(s_qpcLast, q);
#ifdef RC_NATIVE_RENDER
        nperfFrame(s_qpcLast, s_hitchB, s_hitchC, q);   /* (a test aid, off unless RCCARSRE_FRAMELOG is set) */
#endif
        s_qpcLast = q;
        if (!s_qpcMid && qpcSeconds(s_qpcStart, q) >= 4.0) {
            s_qpcMid = q;
            s_framesMid = g_gmp.frames;
            s_timeMid = g_gmp.time;
        }
    }
    now = platTicksMs();
    s_frameMs =(unsigned)(__int64)(((double)(now - s_lastTime) * (double)0.00051f + (double)g_gmp.dt * (double)0.49f) *
                                    (double)1000.0f);
    s_lastTime = now;
    PLAT_STAGE("frame: done");
    logLevel(8, "Call frame: success\n");
}

/* @ 0x48bc10 */
void gmMainLoop(void)
{
    static volatile DWORD interval;
    unsigned last = 0xffffffff;
#ifdef _WIN32
    DWORD id;
    s_frameEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    s_timerThread = CreateThread(NULL, 0, gmTimerThread, (LPVOID)&interval, CREATE_SUSPENDED, &id);
#endif
    logMsg("_gmMainLoop: starting %i", g_quit);
    s_qpcFreq = platCounterFreq();                  /* not original: frame timing measurement (and modern dt) */
    s_qpcLast = platCounter();
    s_qpcStart = s_qpcLast;
    s_frames0 = g_gmp.frames;
    s_time0 = g_gmp.time;
#ifdef RC_NATIVE_RENDER
    nperfInit();                                    /* (RCCARSRE_FRAMELOG) */
#endif
    if (g_modern.fpsLimit != FPS_ORIGINAL) {
        logMsg("_gmMainLoop: modern frame timing, FpsLimit %i (0: none), VSync %i", g_modern.fpsLimit,
               g_modern.vsync);
    }
    for (;;) {
        if (s_closeLater && !gmpFindAddress(GMP_FOURCC('G', 'U', 'N', 'L'), 0)) {
            s_closeLater = 0;
            postClose();
        }
        if (g_quit) {
            {                                           /* the game time against the wall clock */
                int64_t q = platCounter();
                logMsg("_gmMainLoop: %u frames in %.3f s = %.1f fps; gmp time %.3f s, last fps %.0f",
                       g_gmp.frames - s_frames0, qpcSeconds(s_qpcStart, q),
                       (g_gmp.frames - s_frames0) / qpcSeconds(s_qpcStart, q), (double)(g_gmp.time - s_time0),
                       (double)g_gmp.fps);
                if (s_qpcMid)
                    logMsg("_gmMainLoop: from 4 s on: %u frames in %.3f s = %.1f fps; gmp time %.3f s",
                           g_gmp.frames - s_framesMid, qpcSeconds(s_qpcMid, q),
                           (g_gmp.frames - s_framesMid) / qpcSeconds(s_qpcMid, q), (double)(g_gmp.time - s_timeMid));
            }
#ifdef _WIN32
            TerminateThread(s_timerThread, 0);
            CloseHandle(s_frameEvent);
#endif
            s_timerThread = NULL;
            s_frameEvent = NULL;
            return;
        }
        {                                               /* (test aid RCCARSRE_KEYTEST, default off) */
            static unsigned loopFrame;
            keyTest(loopFrame++);
        }
#ifndef _WIN32
        platWatchTick();            /* (Linux diagnostics) the stall watchdog's progress, src\plat\crash_posix.c */
        platWatchIdle(s_suspended); /* (a suspended window waits for its events on purpose) */
        PLAT_STAGE("main loop: events");
#endif
#ifdef RCRE_PLAT_SDL
        s_inPump = 1;              /* (SDL3 build) SDL's events as the window's messages (plat_sdl.c) */
        platSdlPump(s_suspended);
        s_inPump = 0;
#ifndef _WIN32
        platWatchIdle(0);
#endif
        platSdlCursor(!mouseCamCaptured());     /* WM_SETCURSOR's part: no cursor while MouseCamera has it */
#else
        if (s_suspended)
            WaitMessage();
        s_inPump = 1;
        pumpMessages();             /* (rebuild: as Unicode, the typed letters in the game's code page) */
        s_inPump = 0;
#endif
        if (!s_suspended)
            gmFrameTick();
        if (g_modern.vr && vrRunning())             /* modern VR: xrWaitFrame (d8BeginScene) paces the frames */
            continue;
        if (g_modern.fpsLimit != FPS_ORIGINAL) {    /* modern: no 1000 / fps ms timer thread */
            if (!s_suspended)
                modernPace();
            continue;
        }
#ifdef _WIN32
        if (last != g_fps) {
            last = g_fps;
            if (!g_fps) {
                SuspendThread(s_timerThread);
                interval = 0;
            } else {
                DWORD prev;
                interval = 1000 / g_fps;
                do {
                    prev = ResumeThread(s_timerThread);
                } while (prev != 0xffffffff && prev > 1);
                SetThreadPriority(s_timerThread, THREAD_PRIORITY_TIME_CRITICAL);
            }
        }
        if (g_fps)
            WaitForSingleObject(s_frameEvent, 1000);
#else
        /* (interim on Linux) the timer thread's 1000 / fps ms beat as a wait for the next slot of the clock; a
         * frame later than a slot starts the schedule again */
        (void)last;
        (void)interval;
        if (g_fps) {
            static unsigned nextMs;
            unsigned now = platTicksMs(), iv = 1000 / g_fps;
            if ((int)(nextMs - now) > (int)iv || (int)(now - nextMs) > (int)iv)
                nextMs = now;
            nextMs += iv;
            while ((int)(nextMs - platTicksMs()) > 0)
                platSleep(1);
        }
#endif
    }
}

/* @ 0x48c0c0 (the parts the startup reaches)  the window procedure: its game half below, then DefWindowProc */
#ifdef _WIN32
LRESULT CALLBACK gmWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    intptr_t res = 0;
    if (gmDispatchMsg(hwnd, msg, wp, lp, &res))
        return (LRESULT)res;
    return DefWindowProcA(hwnd, msg, wp, lp);
}
#endif

/* the window procedure's game half (0x48c0c0 without DefWindowProc; rebuild only as a function of its own, so that
 * the SDL3 build's events reach the same code, plat_sdl.c): 1 = taken, *pres the result */
int gmDispatchMsg(void *hwndp, unsigned msgu, uintptr_t wpu, intptr_t lpi, intptr_t *pres)
{
    HWND hwnd = (HWND)hwndp;
    UINT msg = msgu;
    WPARAM wp = (WPARAM)wpu;
    LPARAM lp = (LPARAM)lpi;
    LRESULT res = 0;
    int r = videoHook(hwnd, msg, wp, lp, &res);         /* 0x4a3000 */
    if (r == 2) {
        *pres = (intptr_t)res;
        return 1;
    }
    *pres = 0;
    if (r != 1) {
        if (g_dev && devWndMsg(hwnd, msg, wp, lp))     /* (modern developer mode: its keys and the viewer's mouse) */
            return 1;
        switch (msg) {
        case WM_INPUT:                                  /* (modern MouseCamera: the raw mouse motion, padcam.c) */
            mouseCamRawInput(lp);
            inpRawInput(lp);                            /* (modern SplitInput: which keyboard, gminput.c) */
            luaFxRawInput((__int64)lp);                 /* (modern Lua rc.input.mouse) */
            break;
        case WM_SETCURSOR:                              /* (modern MouseCamera: no cursor while it is captured) */
            if (mouseCamCaptured() && LOWORD(lp) == HTCLIENT) {
#ifdef _WIN32
                SetCursor(NULL);
#endif
                *pres = TRUE;
                return 1;
            }
            break;
        case WM_CLOSE:
            /* @ 0x48c12f  the first close starts the unload that ends with the quit ('GUNL' mode 4, unless an
             * unload is already running): the map's objects get GMP_TERM and are destroyed while the scene still
             * exists, and only then the main loop ends and the shutdown (0x489bd0) frees the scene. gmQuit's own
             * WM_CLOSE finds the flag set and does nothing. */
            if (!s_closing) {
#ifdef RC_NATIVE_RENDER
                nperfExit(NULL);                        /* (RCCARSRE_FRAMELOG) */
#endif
                videoTerm();                            /* (rebuild only: the intro's video) */
                if (!gmpFindAddress(GMP_FOURCC('G', 'U', 'N', 'L'), 0))
                    padResetAll("the window is closed");    /* (modern: the gamepads handed back, gamepad.c) */
                if (gmpFindAddress(GMP_FOURCC('G', 'U', 'N', 'L'), 0)) {
                    /* (rebuild only) the original sets the flag here too, so a close that arrives while a race is
                     * being left for the menu is lost and the window can never be closed again; here that close
                     * waits until the unload is over (2026-12-29; it was ignored) */
                    s_closeLater = 1;
                } else if (gmLoadAbort(), gmUnload(4)) {   /* (gmLoadAbort: rebuild only, a level that still loads) */
                    s_closing = 1;
#ifdef RC_NATIVE_RENDER
                    nloadClosing();                     /* (native renderer: no shader is waited for any more) */
#endif
                } else {
                    /* (rebuild only) the original leaves the window open when the unload can't be created (no gmp
                     * yet); here the game quits at once */
                    s_closing = 1;
                    gmQuit();
                }
            }
            return 1;
        case WM_SYSKEYDOWN:                             /* interim keyboard (DirectInput in the original) */
        case WM_KEYUP:
        case WM_SYSKEYUP:
            inpKeyMessage(msg, wp, lp);
            break;
        case WM_KEYDOWN:                                /* 0x48c16b: developer keys */
            inpKeyMessage(msg, wp, lp);
            if (wp == VK_F11 && g_devMode)
                postClose();
            break;
        case WM_CHAR:                                   /* @ 0x48c25c  a typed character (not a repeat) to the
                                                         * owner of focus slot 0, the top screen, as
                                                         * GMP_KEY_PRESSED (its dialog procedure 0x48eae0 hands it
                                                         * to the focused widget, e.g. an edit field). The console's
                                                         * share (0x47a6b0) comes with the console. */
            if (!(lp & 0x40000000)) {
                GMPADDR *f = gmpGetFocus(0);
                WPARAM c = wp;
                if (f)
                    gmpSendMsg(f, GMP_KEY_PRESSED, &c, NULL);
            }
            return 1;
        case WM_COMPACTING:
            logLevel(0, "WM_COMPACTING received with compacting ration 0x%08X\n", (unsigned)wp);
            break;
        case WM_DEVICECHANGE:                           /* (modern) a gamepad may have come or gone */
            inpDeviceChange();
            break;
        }
    }
    return 0;
}
