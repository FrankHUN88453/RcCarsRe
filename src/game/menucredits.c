/* The credits screen (handler 0x4c3f50 under the dialog procedure 0x4de310, from the main menu's 0x648): the header
 * "Credits" (0xab18, 0xe10) with the back button "Main menu" (0x2716, 0xe11), `logoRC_Main` at the top right
 * (0x56ecd8), and the credits' pages: the game strings 50001 (0xc351) .. (up to 200 lines of 100 characters, until
 * the first missing one), pages separated by lines starting with '$'. A page shows 6 s, then fades into the next
 * over 0.5 s; after the last page the screen slides out and goes back to the main menu (as Esc / the back button).
 * A line starting with a space is centred, the others are left aligned with a rule under them; the lines in
 * Smash26 from (112, 92) to x 500 pixels, each line's height + 1, then 5 pixels.
 * Modern ([Display] UiScale, 1 = the original): the page's pixel places times UiScale, as the message box's. */
#include <string.h>
#include "gm.h"
#include "gmp.h"
#include "rhw.h"
#include "tex.h"
#include "font.h"
#include "gamefont.h"
#include "gminput.h"
#include "gmrdlg.h"
#include "modern.h"

#define LINES 200

static char s_lines[LINES][100];    /* 0x149f584 */
static int s_nLines;                /* 0x14a43a4 */
static float s_time;                /* 0x149f57c the page's time */
static int s_page = -1;             /* 0x149f580 the page shown (its first line), -1 none */
static int s_next;                  /* 0x149f578 the next page, -1 none */
static TEXTURE *s_logo;             /* 0x149f570 */
static int s_logoState;             /* 0x149f574 -2 hidden, 1 fading in, 0 shown, -1 fading out */
static float s_logoTime;            /* 0x14a43a8 */
static const float s_logoRect[4] = {0.84f, 0.0f, 1.0f, 0.21333334f};   /* 0x56ecd8 */

static float uiPx(float v)
{
    return v * g_modern.uiScale;
}

/* @ 0x4c4270  the header and the lines */
static int init(GMPGROUP *g)
{
    int i;
    gmrDialogHeader(g, 0xab18, 0xe10, 0, 0xe12, 0x2716, 0xe11);
    memset(s_lines, 0, sizeof(s_lines));
    for (i = 0; i < LINES; i++)
        if (crsGetString(NULL, 0xc351 + (unsigned)i, s_lines[i], 100) < 1)
            break;
    s_time = 6.0f;
    s_page = -1;
    s_next = 0;
    s_nLines = i;
    s_logo = texFind("logoRC_Main");
    return 1;
}

/* @ 0x4c45c0  the page after the one starting at line i (-1: none) */
static int nextPage(int i)
{
    for (; i < s_nLines; i++)
        if (s_lines[i][0] == '$')
            return i + 1;
    return -1;
}

/* @ 0x4c44d0  the page from line i in that colour */
static void drawPage(int i, unsigned color)
{
    float r[4], f[4];
    if (i == -1)
        return;
    r[0] = uiPx(112.0f), r[1] = uiPx(92.0f), r[2] = uiPx(500.0f);
    for (; i < s_nLines && s_lines[i][0] != '$'; i++) {
        r[3] = (float)(fontLineHeight(g_fontSmash26) + 1) + r[1];
        if (s_lines[i][0]) {
            if (s_lines[i][0] == ' ') {
                fontDrawTextF(g_fontSmash26, s_lines[i], r, 0x20001, color);
            } else {
                fontDrawTextF(g_fontSmash26, s_lines[i], r, 1, color);
                r2dFromScreen(r, f);            /* 0x4ac990: the rule in pixels = 0x4ac7f0's in fractions */
                gmrRule(f, color, 2, 0x400000);
            }
        }
        r[1] = r[3] + uiPx(5.0f);
    }
}

/* the fade's alpha: 0 .. 0.5 s -> 0 .. 255 */
static int fadeAlpha(float t)
{
    if (t < 0.0f)
        return 0;
    if (!(t <= 0.5f))
        return 255;
    return (int)(t * 510.0f);
}

/* @ 0x4c4320  the pages' timing; 0 after the last page */
static int pages(void)
{
    s_time = g_gmp.dt + s_time;
    if (6.0f < s_time) {
        float f = s_time - 6.0f;
        int out = f < 0.0f ? 255 : !(f <= 0.5f) ? 0 : (int)(255.0f - f * 510.0f);
        int in = fadeAlpha(f);
        out &= 0xff;
        if (s_time <= 6.5f) {
            drawPage(s_page, (unsigned)out << 24 | 0xffffff);
            drawPage(s_next, (unsigned)(in & 0xff) << 24 | 0xffffff);
            return 1;
        }
        s_time = s_time - 6.5f;
        if (s_next == -1) {
            s_time = 0.0f;
            return 0;
        }
        s_page = s_next;
        s_next = nextPage(s_next);
    }
    drawPage(s_page, 0xffffffffu);
    return 1;
}

/* @ 0x4c3f50 */
int menuCreditsProc(int msg, GMPADDR *from, void *param, void *user, GMPADDR *self)
{
    GMPGROUP *g = (GMPGROUP *)user;
    unsigned c;
    (void)self;
    switch (msg) {
    case 0x8c:                                  /* Esc: back at once */
        if (inpFired((const INPUTMAP *)param, INP_ESC)) {
            gmpPopScreen(g, 1, 1, 1);
            return 0;
        }
        return 1;
    case GMP_TIMER:
        if (s_logoState == -1) {
            s_logoTime = s_logoTime - g_gmp.dt;
            if (s_logoTime < 0.0f)
                s_logoState = -2;
        } else if (s_logoState == 1) {
            s_logoTime = g_gmp.dt + s_logoTime;
            if (0.5f < s_logoTime)
                s_logoState = 0;
        }
        return 1;
    case GMP_INIT_DIALOG:
        return init(g);
    case GMP_TERM_DIALOG:
        return 1;
    case GMP_RENDER_ITEM:
        if (s_logoState != -2) {
            if (s_logoState == 0)
                c = 0xffffffffu;
            else {
                c = (unsigned)fadeAlpha(s_logoTime) & 0xff;
                c = c << 24 | c << 16 | c << 8 | c;
            }
            {
                float r[4];
                memcpy(r, s_logoRect, sizeof(r));
                r[0] += r2dUiEdgeFractionX();
                r[2] += r2dUiEdgeFractionX();
                r2dSprite(r, s_logo, c, 4, NULL);
            }
        }
        return 1;
    case GMP_NOTIFY:                            /* the back button */
        if (from && from->nmb == 0xe11) {
            gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26b, NULL);
            return 1;
        }
        return 1;
    case 0x265:                                 /* the page; after the last one: back */
        if (s_logoState == 0 && !pages())
            gmrDialogTimer(g, 0.5f, 0x268, NULL, 0x26b, NULL);
        return 1;
    case 0x267:
        s_logoTime = 0.0f;
        s_logoState = 1;
        return 1;
    case 0x268:
        s_logoTime = 0.5f;
        s_logoState = -1;
        return 1;
    case 0x26b:
        gmpPopScreen(g, 1, 1, 1);
        return 0;
    }
    return 1;
}
