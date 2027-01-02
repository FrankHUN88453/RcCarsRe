/* Modern (not in the original): high-resolution pages for the bitmap fonts (RcCarsRe.ini [Display] HdFont and
 * HdFontBold). Smash20 is the original's regular/body face; Smash26 is its bold/display face.
 *
 * The Smash20 / Smash26 pages are white letters without anti-aliasing with a black shadow one pixel to the right
 * and down. For every glyph of a page this draws the same character of a TrueType font (GDI, anti-aliased on Windows;
 * stb_truetype on other platforms) into a page K times larger: the letter stretched onto the original fill's box,
 * the shadow the same shape moved by the original's offset. Game-font bytes are decoded with langCodePage() before
 * looking up the Unicode glyph. The layout (cells, widths, texel coordinates) stays the original's, so the menus do
 * not move by a pixel; only the texture the glyph quads sample changes (font.c drawGlyph), drawn with bilinear filtering. */
#include <math.h>
#include <string.h>
#include "gm.h"
#include "mem.h"
#include "rhw.h"
#include "font.h"
#include "gamefont.h"
#include "modern.h"

unsigned langCodePage(void);        /* lang.c */

#ifndef _WIN32
/* (Linux) the characters through stb_truetype (third_party\stb_headers, public domain / MIT) instead of GDI: the
 * regular/bold font file from fontconfig (`fc-match`), else <exe folder>\fonts\<name>[ Bold].ttf; the game's bytes
 * as the language's code page (langCodePage), just as on Windows. */
#include <stdio.h>
#include <stdlib.h>
#include "plat.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

typedef struct TTCTX {              /* what HDC stands for in this build */
    stbtt_fontinfo info;
    unsigned char *ttf;
    float scale;
    int ascent;
    unsigned cp;
} TTCTX;
#endif

#define REF 256                     /* the height the characters are drawn at before they are fitted */

typedef struct GLYPHBMP {           /* one character drawn by GDI: coverage 0..255 and its summed-area table */
    int w, h;
    unsigned char *cov;
    double *sat;                    /* (w + 1) x (h + 1) */
    int x0, y0, x1, y1;             /* the ink box (inclusive); x1 < x0 when empty */
} GLYPHBMP;

static int bright(const imPIXEL *p)
{
    return p->a > 0.5f && (p->r + p->g + p->b) > 1.5f;
}

static int darkInk(const imPIXEL *p)
{
    return p->a > 0.5f && (p->r + p->g + p->b) <= 1.5f;
}

/* the character drawn white on black at REF pixels high */
static int drawChar(HDC dc, unsigned char *bits, int bw, int bh, unsigned char c, GLYPHBMP *g)
{
    int x, y;
#ifndef _WIN32
    char s[2];
    TTCTX *t = (TTCTX *)dc;
    char u[8];
    unsigned cpt = c, k;
    int x0, y0, x1, y1, ox, oy;
    s[0] = (char)c;
    s[1] = 0;
    memset(bits, 0, (size_t)bw * bh * 4);
    if (c >= 0x80 && platCpToUtf8(t->cp, s, u, sizeof(u)) > 0) {   /* the code page byte as a code point */
        const unsigned char *q = (const unsigned char *)u;
        cpt = q[0] < 0xe0 ? (q[0] & 0x1fu) << 6 | (q[1] & 0x3fu)
                          : (q[0] & 0x0fu) << 12 | (q[1] & 0x3fu) << 6 | (q[2] & 0x3fu);
    }
    stbtt_GetCodepointBitmapBox(&t->info, (int)cpt, t->scale, t->scale, &x0, &y0, &x1, &y1);
    ox = REF / 4 + x0;              /* (GDI's TextOut at REF / 4: the cell's top-left; the baseline one ascent lower) */
    oy = REF / 4 + t->ascent + y0;
    if (x1 > x0 && y1 > y0 && ox >= 0 && oy >= 0 && ox + (x1 - x0) <= bw && oy + (y1 - y0) <= bh) {
        unsigned char *cov = (unsigned char *)malloc((size_t)(x1 - x0) * (y1 - y0));
        if (cov) {
            stbtt_MakeCodepointBitmap(&t->info, cov, x1 - x0, y1 - y0, x1 - x0, t->scale, t->scale, (int)cpt);
            for (y = 0; y < y1 - y0; y++)
                for (x = 0; x < x1 - x0; x++) {
                    k = (unsigned)(((oy + y) * bw + ox + x) * 4);
                    bits[k] = bits[k + 1] = bits[k + 2] = cov[y * (x1 - x0) + x];
                }
            free(cov);
        }
    }
#else
    RECT r;
    WCHAR wc = (WCHAR)c;
    if (c >= 0x80) {
        char byte = (char)c;
        /* The game stores glyph indexes in its language code page (e.g. CP1251), not the system ACP.
         * TextOutA would reinterpret the byte using the Windows machine's ANSI code page. */
        if (MultiByteToWideChar(langCodePage(), 0, &byte, 1, &wc, 1) != 1)
            return 0;
    }
    SetRect(&r, 0, 0, bw, bh);
    FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
    TextOutW(dc, REF / 4, REF / 4, &wc, 1);
    GdiFlush();
#endif
    g->w = bw;
    g->h = bh;
    g->x0 = bw;
    g->y0 = bh;
    g->x1 = g->y1 = -1;
    for (y = 0; y < bh; y++)
        for (x = 0; x < bw; x++) {
            unsigned char v = bits[(y * bw + x) * 4 + 1];      /* green of B, G, R, A */
            g->cov[y * bw + x] = v;
            if (v > 8) {
                if (x < g->x0) g->x0 = x;
                if (x > g->x1) g->x1 = x;
                if (y < g->y0) g->y0 = y;
                if (y > g->y1) g->y1 = y;
            }
        }
    for (y = 0; y <= bh; y++)
        for (x = 0; x <= bw; x++)
            g->sat[y * (bw + 1) + x] = (x && y) ? g->cov[(y - 1) * bw + (x - 1)] + g->sat[(y - 1) * (bw + 1) + x] +
                                                  g->sat[y * (bw + 1) + x - 1] - g->sat[(y - 1) * (bw + 1) + x - 1]
                                                : 0.0;
    return g->x1 >= g->x0;
}

/* the mean coverage of the source rectangle [sx0, sx1) x [sy0, sy1) (pixel units, clamped) */
static float area(const GLYPHBMP *g, double sx0, double sy0, double sx1, double sy1)
{
    int a, b, c, d;
    double s;
    a = (int)floor(sx0), b = (int)ceil(sx1), c = (int)floor(sy0), d = (int)ceil(sy1);
    a = a < 0 ? 0 : a > g->w ? g->w : a;
    b = b < a + 1 ? a + 1 : b > g->w ? g->w : b;
    c = c < 0 ? 0 : c > g->h ? g->h : c;
    d = d < c + 1 ? c + 1 : d > g->h ? g->h : d;
    if (b <= a || d <= c)
        return 0.0f;
    s = g->sat[d * (g->w + 1) + b] - g->sat[c * (g->w + 1) + b] - g->sat[d * (g->w + 1) + a] +
        g->sat[c * (g->w + 1) + a];
    return (float)(s / ((double)(b - a) * (d - c) * 255.0));
}

/* the fitted letter's coverage at HD pixel (x, y) of the fill box (bx0, by0) .. (bx1, by1) (exclusive) */
static float fitted(const GLYPHBMP *g, int x, int y, int bx0, int by0, int bx1, int by1)
{
    double fx, fy, sw, sh;
    if (x < bx0 || y < by0 || x >= bx1 || y >= by1)
        return 0.0f;
    sw = (double)(g->x1 - g->x0 + 1) / (bx1 - bx0);
    sh = (double)(g->y1 - g->y0 + 1) / (by1 - by0);
    fx = g->x0 + (x - bx0) * sw;
    fy = g->y0 + (y - by0) * sh;
    return area(g, fx, fy, fx + sw, fy + sh);
}

static void hdFree(FONT *f, int p)
{
    if (f->hd[p]) {
        texDestroy(f->hd[p]);
        f->hd[p] = NULL;
    }
}

/* the HD page of page p */
static int buildPage(FONT *f, int p, HDC dc, unsigned char *bits, int bw, int bh, GLYPHBMP *gb, int K)
{
    const csiPICTURE *src = f->pic[p];
    csiHEADER h;
    csiPICTURE *pic;
    unsigned *px;
    char name[0x40];
    int W = (int)src->h.width, H = (int)src->h.height, c, done = 0;
    TEXTURE *t;
    memset(&h, 0, sizeof(h));
    h.width = (unsigned)(W * K);
    h.height = (unsigned)(H * K);
    h.mips = 1;
    csiHeaderApplyFormat(&h, CSI_ARGB8888);
    pic = csiCreateImage(&h);
    if (!pic)
        return 0;
    px = (unsigned *)pic->mip[0];
    memset(px, 0, (size_t)W * K * H * K * 4);
    for (c = 1; c < 256; c++) {
        const FONTGLYPH *gl = &f->glyph[c];
        int cx = gl->cellX, cy = gl->cellY - f->top, x, y, fx0 = 1 << 30, fy0 = 1 << 30, fx1 = -1, fy1 = -1;
        int sx1 = -1, sy1 = -1, dx = 0, dy = 0, bx0, by0, bx1, by1;
        imPIXEL q;
        if (gl->page != p || cx < 0 || cy < 0 || cx + f->cellW > W || cy + f->cellH > H)
            continue;
        for (y = 0; y < f->cellH; y++)                  /* the original's fill and shadow boxes */
            for (x = 0; x < f->cellW; x++) {
                csiGetImPixel(src, cx + x, cy + y, 0, &q);
                if (bright(&q)) {
                    if (x < fx0) fx0 = x;
                    if (x > fx1) fx1 = x;
                    if (y < fy0) fy0 = y;
                    if (y > fy1) fy1 = y;
                } else if (darkInk(&q)) {
                    if (x > sx1) sx1 = x;
                    if (y > sy1) sy1 = y;
                }
            }
        if (fx1 < fx0 || !drawChar(dc, bits, bw, bh, (unsigned char)c, gb))
            continue;
        if (sx1 > fx1) dx = sx1 - fx1 > 3 ? 3 : sx1 - fx1;
        if (sy1 > fy1) dy = sy1 - fy1 > 3 ? 3 : sy1 - fy1;
        bx0 = (cx + fx0) * K, by0 = (cy + fy0) * K, bx1 = (cx + fx1 + 1) * K, by1 = (cy + fy1 + 1) * K;
        for (y = by0; y < by1 + dy * K && y < H * K; y++)
            for (x = bx0; x < bx1 + dx * K && x < W * K; x++) {
                float a = fitted(gb, x, y, bx0, by0, bx1, by1);
                float s = (dx || dy) ? fitted(gb, x - dx * K, y - dy * K, bx0, by0, bx1, by1) : 0.0f;
                float al = a + s * (1.0f - a), v = al > 1e-4f ? a / al : 0.0f;
                unsigned ia = (unsigned)(al * 255.0f + 0.5f), iv = (unsigned)(v * 255.0f + 0.5f);
                px[y * W * K + x] = ia << 24 | iv << 16 | iv << 8 | iv;
            }
        done++;
    }
    hdFree(f, p);
    _snprintf(name, sizeof(name), "%s?hd", f->tex[p] ? f->tex[p]->name : f->name);
    name[sizeof(name) - 1] = 0;
    t = texCreate(name, 3, 0);
    if (!t || !texSetPicture(t, pic, 1)) {
        csiDestroyImage(pic);
        return 0;
    }
    csiDestroyImage(pic);
    if (rhwIsActive())
        texLoad(t, NULL);
    f->hd[p] = t;
    logMsg("HdFont: %s page %i: %i glyphs, %ix%i", f->name, p, done, W * K, H * K);
    return 1;
}

/* the pages' resolution for the current UiScale factor: twice the letters' screen size, at least 2, at most 8. Only the
 * texture's sharpness depends on it; the letters' screen size is the layout's (font.c fscale), whatever K is. */
static int hdK(void)
{
    int K = (int)ceilf(g_modern.uiScale * 2.0f);
    return K < 2 ? 2 : K > 8 ? 8 : K;
}

/* The original keeps two independent Smash page sets: Smash20 is used for ordinary/body text, Smash26 for
 * headings and emphasized text. Preserve that selection by choosing the family from the FONT object itself. */
static const char *hdFamily(const FONT *f, int *bold)
{
    static const char off[] = "off";
    *bold = f == g_fontSmash26;
    if (*bold) {
        if (!_stricmp(g_modern.hdFontBold, off))
            return "";
        return g_modern.hdFontBold[0] ? g_modern.hdFontBold : g_modern.hdFont;
    }
    return g_modern.hdFont;
}

/* the font's HD pages from the matching regular/bold TrueType family; 0 when off or failed (original pages stay) */
#ifndef _WIN32
/* the font file of a family name: fontconfig's regular/bold match, else <exe folder>\fonts\<name>[ Bold].ttf */
static unsigned char *ttfLoad(const char *family, int bold, char *file, int size)
{
    char cmd[300], exe[MAX_PATH], *slash;
    FILE *f = NULL;
    unsigned char *d = NULL;
    long n;
    file[0] = 0;
    if (!strpbrk(family, "\"'`$;|&<>")) {
        snprintf(cmd, sizeof(cmd), "fc-match -f '%%{file}' '%s%s' 2>/dev/null", family,
                 bold ? ":style=Bold" : "");
        if ((f = popen(cmd, "r")) != NULL) {
            if (!fgets(file, size, f))
                file[0] = 0;
            pclose(f);
        }
    }
    if (!file[0] || !(f = fopen(file, "rb"))) {
        platExePath(exe, sizeof(exe));
        if ((slash = strrchr(exe, '\\')) != NULL)
            slash[1] = 0;
        if (bold) {
            snprintf(file, size, "%sfonts\\%s Bold.ttf", exe, family);
            f = platFopen(file, "rb");
        }
        if (!f) {
            snprintf(file, size, "%sfonts\\%s.ttf", exe, family);
            f = platFopen(file, "rb");
        }
    }
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 0 && (d = (unsigned char *)malloc((size_t)n)) != NULL && fread(d, 1, (size_t)n, f) != (size_t)n) {
        free(d);
        d = NULL;
    }
    fclose(f);
    return d;
}

int fontMakeHd(FONT *f)
{
    TTCTX t;
    unsigned char *bits;
    GLYPHBMP gb;
    char file[MAX_PATH];
    const char *family;
    int bold, p, ok = 0, bw = REF * 2, bh = REF * 2, K, asc, desc, gap;
    if (!f)
        return 0;
    family = hdFamily(f, &bold);
    if (!family[0])
        return 0;
    K = hdK();
    memset(&t, 0, sizeof(t));
    t.ttf = ttfLoad(family, bold, file, sizeof(file));
    if (!t.ttf || !stbtt_InitFont(&t.info, t.ttf, stbtt_GetFontOffsetForIndex(t.ttf, 0))) {
        logMsg("HdFont: no %s font file for %s (fc-match / fonts folder): the original pages stay",
               bold ? "bold" : "regular", family);
        free(t.ttf);
        f->hdK = 0;
        return 0;
    }
    logMsg("HdFont: %s face %s from %s", bold ? "bold" : "regular", family, file);
    t.scale = stbtt_ScaleForMappingEmToPixels(&t.info, (float)REF);     /* (CreateFont's -REF: the em height) */
    stbtt_GetFontVMetrics(&t.info, &asc, &desc, &gap);
    t.ascent = (int)(asc * t.scale + 0.5f);
    t.cp = langCodePage();          /* use the same mapping as the game's text and Smash font pages */
    bits = (unsigned char *)memCalloc((size_t)bw * bh, 4);
    gb.cov = (unsigned char *)memCalloc((size_t)bw * bh, 1);
    gb.sat = (double *)memCalloc((size_t)(bw + 1) * (bh + 1), sizeof(double));
    if (bits && gb.cov && gb.sat)
        for (p = 0; p < 4; p++)
            if (f->pic[p] && buildPage(f, p, (HDC)&t, bits, bw, bh, &gb, K))
                ok = 1;
    memFree(bits);
    memFree(gb.cov);
    memFree(gb.sat);
    free(t.ttf);
    f->hdK = ok ? K : 0;
    return ok;
}
#else
int fontMakeHd(FONT *f)
{
    BITMAPINFO bi;
    HDC dc;
    HBITMAP bmp, oldBmp;
    HFONT font, oldFont;
    unsigned char *bits = NULL;
    GLYPHBMP gb;
    const char *family;
    int bold, p, ok = 0, bw = REF * 2, bh = REF * 2, K;
    if (!f)
        return 0;
    family = hdFamily(f, &bold);
    if (!family[0])
        return 0;
    K = hdK();                      /* (the factor when the font is made; a later change: fontHdRefresh) */
    dc = CreateCompatibleDC(NULL);
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = bw;
    bi.bmiHeader.biHeight = -bh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    /* Unicode TextOutW below can address glyphs outside the machine's ANSI code page. DEFAULT_CHARSET lets GDI
     * choose the requested TrueType family without pinning it to that system code page; the face role selects
     * normal or bold weight while HdFont / HdFontBold select the family. */
    font = CreateFontA(-REF, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, family);
    gb.cov = (unsigned char *)memCalloc((size_t)bw * bh, 1);
    gb.sat = (double *)memCalloc((size_t)(bw + 1) * (bh + 1), sizeof(double));
    if (dc && bmp && font && bits && gb.cov && gb.sat) {
        char face[LF_FACESIZE];
        oldBmp = (HBITMAP)SelectObject(dc, bmp);
        oldFont = (HFONT)SelectObject(dc, font);
        GetTextFaceA(dc, sizeof(face), face);
        if (_stricmp(face, family))
            logMsg("HdFont: %s face %s is not installed, Windows gives %s", bold ? "bold" : "regular", family, face);
        logMsg("HdFont: %s face %s", bold ? "bold" : "regular", face);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        for (p = 0; p < 4; p++)
            if (f->pic[p] && buildPage(f, p, dc, bits, bw, bh, &gb, K))
                ok = 1;
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBmp);
    }
    memFree(gb.cov);
    memFree(gb.sat);
    if (font)
        DeleteObject(font);
    if (bmp)
        DeleteObject(bmp);
    if (dc)
        DeleteDC(dc);
    f->hdK = ok ? K : 0;
    return ok;
}
#endif

void fontFreeHd(FONT *f)
{
    int p;
    for (p = 0; p < 4; p++)
        hdFree(f, p);
    f->hdK = 0;
}

/* the UiScale factor changed (modern.c modernUiScaleUpdate: a new render size): a font with HD pages made for another
 * K gets them again, so a smaller window does not sample oversized pages and a larger one is not blurred. 1: made
 * again. */
int fontHdRefresh(FONT *f)
{
    if (!f || !f->hdK || f->hdK == hdK())
        return 0;
    logMsg("HdFont: %s: UiScale %g asks for K %i (made at %i), the pages again", f->name, (double)g_modern.uiScale,
           hdK(), f->hdK);
    return fontMakeHd(f);
}
