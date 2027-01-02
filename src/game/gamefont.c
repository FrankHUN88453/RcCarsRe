/* The game's fonts (0x4a17e0, part of game event 0x10 / _GM_INIT_REND_USER): the cockpit digits (cock_num, a
 * texture of the database) and the two Smash fonts of the language folder, whose pages are
 * Language\<language>\Smash20*.csi / Smash26*.csi with the characters of each page in <page>.dat. */
#include <string.h>
#include "gm.h"
#include "mem.h"
#include "tio.h"
#include "font.h"
#include "gamefont.h"
#include "rhw.h"
#include "modfs.h"

FONT *g_fontCockpit;                /* 0x149a690 */
FONT *g_fontSmash20;                /* 0x149a694 */
FONT *g_fontSmash26;                /* 0x149a698 */

/* the pages of a Smash font: every file of the mask, a texture each (kept picture, preloaded) and its .dat */
static int loadPages(FONT *f, const char *mask)
{
    char path[MAX_PATH], name[0x100], dat[MAX_PATH], *dot;
    TEXTURE *t;
    char *chars;
    int i = 0;
    _snprintf(path, sizeof(path), "%s\\%s\\%s", g_langDir, g_langName, mask);
    path[sizeof(path) - 1] = 0;
    if (!tioFindFile(path, 0, name))
        return 0;
    for (;;) {
        dot = strrchr(name, '.');   /* tfsAddExt(name, NULL) */
        if (dot)
            *dot = 0;
        t = texCreate(name, 3, TEXF_FROM_END | TEXF_LOAD | TEXF_KEEP | TEXF_PRELOAD);
        if (!t)
            return 0;
        _snprintf(dat, sizeof(dat), "%s\\%s\\%s.dat", g_langDir, g_langName, name);
        dat[sizeof(dat) - 1] = 0;
        chars = (char *)tioLoadFile(dat, NULL);
        if (chars) {
            if (!fontLoad(f, name, chars, 1))
                return 0;
            memFree(chars);
        }
        if (!tioFindFile(path, ++i, name))
            return 1;
    }
}

/* rebuild only (the mods' live reload, src\modern\modreload.c): a Smash font's pages read again in place (the
 * widgets keep the FONT pointer): the glyphs and the pages emptied, every page of the mask (the same files
 * loadPages lists, a mod's now or the game's own again) read into its texture again (a page new to the list gets a
 * texture as loadPages makes it), its .dat scanned again; then the HdFont pages again */
static int reloadPages(FONT *f, const char *mask)
{
    char path[MAX_PATH], name[0x100], dat[MAX_PATH], *dot, *chars;
    TEXTURE *t;
    int i, p;
    if (!f)
        return 0;
    fontFreeHd(f);
    for (i = 0; i < 256; i++) {
        f->glyph[i].page = -1;
        f->glyph[i].x0 = f->glyph[i].w = f->glyph[i].cellX = f->glyph[i].cellY = 0;
    }
    for (p = 0; p < 4; p++) {       /* (loadPages' pages are the textures' own pictures: shared) */
        f->pic[p] = NULL;
        f->tex[p] = NULL;
        f->shared[p] = 0;
    }
    _snprintf(path, sizeof(path), "%s\\%s\\%s", g_langDir, g_langName, mask);
    path[sizeof(path) - 1] = 0;
    for (i = 0; tioFindFile(path, i, name); i++) {
        dot = strrchr(name, '.');
        if (dot)
            *dot = 0;
        if ((t = texFind(name)) != NULL) {
            const char *file = texFindFile(name, NULL);
            csiPICTURE *pic = file ? csiLoadPicture(file) : NULL;
            if (!pic && file && modsOn() && (file = texFindFile(name, NULL)) != NULL)
                pic = csiLoadPicture(file);         /* (a mod's page that fails: the game's own) */
            if (pic) {
                int up = (t->state & TEXS_UPLOADED) != 0;
                texSetPicture(t, pic, 1);
                csiDestroyImage(pic);
                if (up)
                    texLoad(t, NULL);
            }
        } else if (!(t = texCreate(name, 3, TEXF_FROM_END | TEXF_LOAD | TEXF_KEEP | TEXF_PRELOAD)))
            continue;
        else if (rhwIsActive())
            texLoad(t, NULL);
        _snprintf(dat, sizeof(dat), "%s\\%s\\%s.dat", g_langDir, g_langName, name);
        dat[sizeof(dat) - 1] = 0;
        chars = (char *)tioLoadFile(dat, NULL);
        if (chars) {
            fontLoad(f, name, chars, 1);
            memFree(chars);
        }
    }
    fontMakeHd(f);
    return i;
}

int gameFontsReload(void)
{
    int n = reloadPages(g_fontSmash20, "Smash20*.csi") + reloadPages(g_fontSmash26, "Smash26*.csi");
    logLevel(5, "fonts: live reload: %i Smash page(s) read again\n", n);
    return n;
}

/* @ 0x4a17e0 */
int gameFontsInit(void)
{
    g_fontCockpit = fontCreate(0, "English", -4, -15, 0, 10, 32, 64, 16, 16, 16, 16, 0x37, 0x37);
    if (!g_fontCockpit)
        return 0;
    if (!fontLoad(g_fontCockpit, "cock_num", "0123456789:'/.,", 1)) {
        fontFree(g_fontCockpit);
        g_fontCockpit = NULL;
        return 0;
    }
    fontSetDefaultChar(g_fontCockpit, '.');
    g_fontSmash20 = fontCreate(0, "English", 1, -16, -5, 6, 25, 28, 0, 0, 0, 0, 0x14, 0x1b);
    if (!g_fontSmash20)
        return 0;
    g_fontSmash26 = fontCreate(0, "English", 0, -8, 0, 6, 25, 28, 5, 5, 0, 5, 0x19, 0x19);
    if (!g_fontSmash26)
        return 0;
    if (loadPages(g_fontSmash20, "Smash20*.csi") && loadPages(g_fontSmash26, "Smash26*.csi")) {
        fontMakeHd(g_fontSmash20);  /* modern: HdFont, the original's regular/body face */
        fontMakeHd(g_fontSmash26);  /* modern: HdFontBold, the original's bold/display face */
        return 1;
    }
    fontFree(g_fontSmash20);
    g_fontSmash20 = NULL;
    fontFree(g_fontSmash26);
    g_fontSmash26 = NULL;
    return 0;
}
