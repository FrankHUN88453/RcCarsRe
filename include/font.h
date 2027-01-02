/* Bitmap fonts (RCCARS.exe 0x46fcf0 - 0x471210): up to four pages per font, each a texture holding a grid of
 * fixed-size cells; the characters of a page are given as a string in cell order, and each glyph's ink columns are
 * found from the pixels (proportional fonts use them). Text is laid out in a rectangle (alignment, "..." for lines
 * that do not fit, per-character colours) and drawn as screen quads. */
#ifndef FONT_H
#define FONT_H

#include "tex.h"

/* text flags */
#define FONT_PROP       0x000001    /* proportional: glyph widths and the proportional spacing */
#define FONT_ELLIPSIS   0x000002    /* a line wider than the rectangle ends with "..." */
#define FONT_HCENTER    0x010000
#define FONT_RIGHT      0x020000
#define FONT_VCENTER    0x100000
#define FONT_BOTTOM     0x200000

typedef struct FONTGLYPH {          /* 0xc bytes */
    int page;                       /* +0x0 -1: no glyph */
    unsigned short x0, w;           /* +0x4 the ink columns in the cell */
    unsigned short cellX, cellY;    /* +0x8 the cell in the page (cellY includes the top offset) */
} FONTGLYPH;

typedef struct FONT {               /* 0xcf0 bytes in the original */
    unsigned flags;                 /* +0x000 bit 0: drawn with bilinear filtering */
    char name[0x50];                /* +0x004 */
    csiPICTURE *pic[4];             /* +0x054 */
    TEXTURE *tex[4];                /* +0x064 */
    int shared[4];                  /* +0x074 the picture belongs to the texture */
    float invW[4], invH[4];         /* +0x084 1 / page size */
    float halfInvW[4], halfInvH[4]; /* +0x0a4 */
    float scale;                    /* +0x0c4 1.0 */
    int spacingProp, spacingFixed;  /* +0x0c8 extra space between characters */
    int lineGap;                    /* +0x0d0 between lines */
    int spaceProp;                  /* +0x0d4 width of ' ' when proportional */
    unsigned short cellW, cellH;    /* +0x0d8 */
    unsigned short top, top2;       /* +0x0dc */
    unsigned short p9, p10;         /* +0x0e0 */
    unsigned short base, bottom;    /* +0x0e4 */
    FONTGLYPH glyph[256];           /* +0x0e8 */
    unsigned char defChar;          /* +0xce8 drawn for characters without a glyph (0: none) */
    unsigned short lineH, lineH2;   /* +0xcea bottom - top + 1, bottom - top2 + 1 */
    TEXTURE *hd[4];                 /* modern: this font object's regular/bold HdFont pages, K times larger */
    int hdK;                        /* modern: the K the HD pages were made at (0: none) */
} FONT;

typedef struct FONTQUAD {           /* 0x2c bytes: a laid out glyph */
    int page;
    csiPICTURE *pic;
    int x0, y0, x1, y1;             /* screen pixels, inclusive */
    int sx0, sy0, sx1, sy1;         /* page texels, inclusive */
    unsigned color;
} FONTQUAD;

FONT *fontCreate(unsigned flags, const char *name, int spacingProp, int spacingFixed, int lineGap, int spaceProp,
                 int cellW, int cellH, int p9, int p10, int top, int top2, int base, int bottom);   /* 0x46ffa0 */
void fontFree(FONT *f);                                                         /* 0x470150 */
int fontMakeHd(FONT *f);            /* modern: HdFont for Smash20, HdFontBold for Smash26 */
void fontFreeHd(FONT *f);
int fontHdRefresh(FONT *f);         /* modern: the HD pages again when the UiScale factor asks for another K */
int fontLoad(FONT *f, const char *texName, const char *chars, int fromTexture); /* 0x4701a0 */
int fontReady(const FONT *f);                                                   /* 0x470450 */
void fontSetDefaultChar(FONT *f, unsigned char c);                              /* 0x470660 */
int fontLineHeight(const FONT *f);                                              /* 0x46fd60 */
int fontSpacing(const FONT *f, unsigned flags);                                 /* 0x46fcf0 */
int fontCellWidth(const FONT *f);                                               /* 0x46fd80 */
int fontCharWidth(const FONT *f, unsigned char c, unsigned flags);              /* 0x46fda0 */
int fontTextWidth(const FONT *f, const char *s, unsigned flags);                /* 0x46fe80 */
int fontTextWidthN(const FONT *f, const char *s, int n, unsigned flags);        /* 0x46ff00 */
int fontLayout(const FONT *f, const char *text, const int *rect, unsigned flags, unsigned color, int nColors,
               const unsigned *colors, FONTQUAD *out, int max, int *count, int dx, int dy);  /* 0x4706a0 */
int fontDrawText(const FONT *f, const char *text, const int *rect, unsigned flags, unsigned color, int nColors,
                 const unsigned *colors, int dx, int dy);                       /* 0x470fa0 */
int fontDrawTextF(const FONT *f, const char *text, const float *rect, unsigned flags, unsigned color); /* 0x470e30 */
int fontDrawTextShiftF(const FONT *f, const char *text, const float *rect, unsigned flags, unsigned color, float dx,
                       float dy);                                                       /* 0x470ea0 */

#endif
