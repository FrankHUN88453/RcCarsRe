/* The player profile file (.scp): the reader 0x4e78b0 and the writer 0x4e7fe0 with their parts (0x4e8870 car,
 * 0x4e89d0 track, 0x4e8df0 / 0x4e8cc0 race record, 0x4e8c40 / 0x4e8c70 clears). A profile is a tio chunk stream:
 * root 0x5020 (a float version 1.0), the name 0x4021, the face picture (0x1422 its 0xa0-byte csi header, 0x1423 its
 * pixels), the totals 0x5024 / 0x3025 / 0x3026 / 0x5027, three cars 0x3230 and ten tracks 0x3240 (each with its best
 * race 0x270, its 20 best races 0x3271 and its best lap 0x279, then 0x5044 / 0x3045 / 0x3046 / 0x5047), the last
 * choices 0x3050 .. 0x3053, the second name 0x4060 and 0x3061. Ids with bit 0x400 carry an element count, the kind
 * (id >> 12) is added by the typed chunk writers (0x418160 DWORD, 0x418190 STRING, 0x4181d0 FLOAT).
 *
 * This file only depends on tio, csi and the memory wrappers, so the bit-exact harness (harness\plrtest.c) links it
 * and compares both functions with the original's on the same profiles. The rebuild-only part is the save guard:
 * savesMayWrite (src\game\saves.c) must allow a path before the writer copies it to .bak, writes it, or the reader
 * deletes it; the game's own Players folders are never allowed (see saves.c). */
#include <ctype.h>
#include <string.h>
#include "gm.h"
#include "plat.h"
#include "mem.h"
#include "tio.h"
#include "csi.h"
#include "modconv.h"
#include "players.h"
#include "saves.h"

/* tfsAddExt (0x41a9c0): the path with its extension replaced (ext NULL: removed) */
static void addExt(const char *path, const char *ext, char *out, int size)
{
    char *dot, *slash;
    lstrcpynA(out, path, size);
    dot = strrchr(out, '.');
    slash = strrchr(out, '\\');
    if (!slash || strrchr(out, '/') > slash)
        slash = strrchr(out, '/');
    if (dot && (!slash || dot > slash))
        *dot = 0;
    if (ext && (int)(strlen(out) + strlen(ext) + 2) <= size) {
        lstrcatA(out, ".");
        lstrcatA(out, ext);
    }
}

/* tfsGetName (0x41abb0): the file's name after the last path delimiter */
static const char *fileName(const char *path)
{
    const char *a = strrchr(path, '\\'), *b = strrchr(path, '/');
    if (b > a)
        a = b;
    return a ? a + 1 : path;
}

/* an unknown chunk (0x4e7c5d and the same code in every part): skipped with a warning while the stream is still
 * inside it, else an error (which ends the reading) */
static void unknownChunk(TIOHANDLE *h, const TIOCHUNK *c)
{
    if ((unsigned)tiohbTell(h) < c->end) {
        tioWarning("Wrong chunk %08X", c->tag & 0xffff);
        tiohbSeek(h, (int)c->end, SEEK_SET);
    } else {
        tioError("Wrong chunk %08X with offset %i", c->tag & 0xffff, c->end);
    }
}

/* @ 0x4e8c40 */
void plrCarClear(PLAYERCAR *car, int owned)
{
    memset(car, 0, sizeof(*car));
    car->owned = owned;
}

/* @ 0x4e8c70  place 0x7fffffff (none), races and total 0; with times: every time 1e6 (0x49f42400) */
void plrTrackClear(PLAYERTRACK *t, int times)
{
    int i;
    t->place = 0x7fffffff;
    if (times) {
        for (i = 0; i < 20; i++)
            t->races[i].time = 1e6f;
        t->best.time = 1e6f;
        t->bestLap.time = 1e6f;
    }
    t->races_ = 0;
    t->total = 0.0f;
}

/* @ 0x4e8df0  a race record */
static void readRecord(TIOHANDLE *h, const TIOCHUNK *parent, RACEREC *rec)
{
    TIOCHUNK c;
    while (tiohbTell(h) < (int)parent->end) {
        if (tiohGetErrorState(h))
            return;
        tiohbReadChunk(h, &c);
        switch (c.tag & 0xffff) {
        case 0x5072: rec->time = tiohbReadFloat(h); break;
        case 0x3073: rec->value1 = (int)tiohbReadDWord(h); break;
        case 0x3074: rec->value3 = (int)tiohbReadDWord(h); break;
        case 0x3075: rec->value4 = (int)tiohbReadDWord(h); break;
        case 0x3076: rec->value5 = (int)tiohbReadDWord(h); break;
        case 0x2477:
        case 0x2478:
            if (c.extra == 4)
                tiohbRead(h, (c.tag & 0xffff) == 0x2477 ? rec->a : rec->b, 2, 4);
            else {
                tioWarning("Wrong chunk %08X length %i", c.tag & 0xffff, c.extra);
                tiohbSeek(h, (int)c.end, SEEK_SET);
            }
            break;
        default:
            unknownChunk(h, &c);
        }
    }
}

/* @ 0x4e8870  a car entry (0x3230 with its index) */
static void readCar(TIOHANDLE *h, const TIOCHUNK *parent, PLAYER *p, int index)
{
    PLAYERCAR *car;
    TIOCHUNK c;
    if (index < 0 || index > 2) {
        tioWarning("Wrong car entry %i", index);
        tiohbSeek(h, (int)parent->end, SEEK_SET);
        return;                         /* the original clears the out-of-range entry after this (writes past the
                                         * three cars); the rebuild stops here */
    }
    car = &p->cars[index];
    plrCarClear(car, 0);
    while (tiohbTell(h) < (int)parent->end) {
        if (tiohGetErrorState(h))
            return;
        tiohbReadChunk(h, &c);
        switch (c.tag & 0xffff) {
        case 0x31: car->owned = 1; break;
        case 0x3032: car->value[0] = (int)tiohbReadDWord(h); break;
        case 0x3033: car->value[1] = (int)tiohbReadDWord(h); break;
        case 0x3034: car->value[2] = (int)tiohbReadDWord(h); break;
        case 0x3035: car->value[3] = (int)tiohbReadDWord(h); break;
        default: unknownChunk(h, &c);
        }
    }
}

/* @ 0x4e89d0  a track entry (0x3240 with its index) */
static void readTrack(TIOHANDLE *h, const TIOCHUNK *parent, PLAYER *p, int index)
{
    PLAYERTRACK *t;
    TIOCHUNK c;
    float times[20];
    int k;
    unsigned n;
    if (index < 0 || index > 9) {
        tioWarning("Wrong map entry %i", index);
        tiohbSeek(h, (int)parent->end, SEEK_SET);
        return;                         /* as readCar */
    }
    t = &p->tracks[index];
    plrTrackClear(t, 0);
    while (tiohbTell(h) < (int)parent->end) {
        if (tiohGetErrorState(h))
            return;
        tiohbReadChunk(h, &c);
        switch (c.tag & 0xffff) {
        case 0x3271:
            k = (int)tiohbReadDWord(h);
            if (k < 0 || k > 20) {
                tioWarning("Best race list: wrong index %i", c.extra);
                tiohbSeek(h, (int)c.end, SEEK_SET);
            } else {
                readRecord(h, &c, &t->races[k]);   /* index 20 lands on the totals, as in the original */
            }
            break;
        case 0x270: readRecord(h, &c, &t->best); break;
        case 0x279: readRecord(h, &c, &t->bestLap); break;
        case 0x41: break;
        case 0x3045: t->races_ = (int)tiohbReadDWord(h); break;
        case 0x3046: t->place = (int)tiohbReadDWord(h); break;
        case 0x5047: t->value = tiohbReadFloat(h); break;
        case 0x5042: t->best.time = tiohbReadFloat(h); break;
        case 0x5044: t->total = tiohbReadFloat(h); break;
        case 0x5443:
            n = c.extra > 20 ? 20 : c.extra;
            tiohbRead(h, times, 4, (int)n);
            if (c.extra != 20) {
                tioWarning("Best race list: wrong length %i", c.extra);
                tiohbSeek(h, (int)c.end, SEEK_SET);
            }
            for (k = 0; k < 20; k++)    /* all twenty, also the ones a short list left unread (stack garbage in
                                         * the original; zero here) */
                t->races[k].time = k < (int)n ? times[k] : 0.0f;
            break;
        default:
            unknownChunk(h, &c);
        }
    }
}

#define PLR_FACE_MAX_SIDE 16384
#define PLR_FACE_MAX_PIXELS (8u * 1024u * 1024u)

/* The .scp format stores one pixel level only. Rebuild mip levels after reading a high-resolution ARGB portrait,
 * rather than keeping zero-filled mip pointers from the CSI header. */
static void playerFaceMakeMips(PLAYER *p)
{
    unsigned char *levels[1];
    unsigned size = 0;
    void *data;
    csiPICTURE *mipped;
    if (!p || !p->face || csiHeaderCheckFormat(&p->face->h) != CSI_ARGB8888 ||
        p->face->h.width > PLR_FACE_MAX_SIDE || p->face->h.height > PLR_FACE_MAX_SIDE ||
        (unsigned long long)p->face->h.width * p->face->h.height > PLR_FACE_MAX_PIXELS)
        return;
    levels[0] = p->face->mip[0];
    data = imgMakeCsi((int)p->face->h.width, (int)p->face->h.height, levels, 1, &size);
    if (!data)
        return;
    mipped = csiLoadPictureMem((const unsigned char *)data, size);
    memFree(data);
    if (mipped) {
        csiDestroyImage(p->face);
        p->face = mipped;
    }
}

/* @ 0x4e78b0  one profile; NULL when it cannot be read. A .scp that cannot be read is deleted and its .bak read in
 * its place (rebuild: only inside the Saves folder, savesMayWrite). */
PLAYER *plrLoadFile(const char *path)
{
    TIOHANDLE *prev = tioGetHandle(), *h;
    TIOCHUNK root, c;
    char base[0x104], bak[MAX_PATH];
    csiHEADER hd;
    PLAYER *p;
    int err;
    if (!(h = tioInitFile(path, 5)))
        return NULL;
    lstrcpynA(base, fileName(path), sizeof(base));
    if (!(p = (PLAYER *)memCalloc(1, sizeof(PLAYER)))) {
        tiohTermHandle(h);
        tioSetHandle(prev);
        return NULL;
    }
    lstrcpynA(p->path, path, sizeof(p->path));
    addExt(p->path, "scp", bak, sizeof(bak));
    lstrcpynA(p->path, bak, sizeof(p->path));
    addExt(base, NULL, bak, sizeof(bak));
    strncpy(p->name, bak, 0xf);
    p->name[0] = (char)toupper((unsigned char)p->name[0]);
    tiohbReadChunk(h, &root);
    if ((root.tag & 0xffff) == 0x5020) {
        tiohbReadFloat(h);
        while (tiohbTell(h) < (int)root.end) {
            if (tiohGetErrorState(h))
                break;
            tiohbReadChunk(h, &c);
            switch (c.tag & 0xffff) {
            case 0x3053: p->value27e0 = (int)tiohbReadDWord(h); break;
            case 0x3026: p->score = (int)tiohbReadDWord(h); break;
            case 0x1422:
                if (c.extra == 0xa0) {
                    tiohbRead(h, &hd, 1, 0xa0);
                    /* A profile's 0x1423 chunk stores only the base level (mip 0), even when its source
                     * portrait came from a PNG / DDS mod with a full mip chain. */
                    hd.mips = 1;
                    if (hd.width && hd.height && hd.width <= PLR_FACE_MAX_SIDE && hd.height <= PLR_FACE_MAX_SIDE &&
                        (unsigned long long)hd.width * hd.height <= PLR_FACE_MAX_PIXELS && hd.bpp >= 1 && hd.bpp <= 4)
                        p->face = csiCreateImage(&hd);
                    else
                        tioWarning("Player face size %u x %u is outside the supported range", hd.width, hd.height);
                } else {
                    tioWarning("Wrong face header chunk %08X len %i", 0x1422, c.extra);
                    tiohbSeek(h, (int)c.end, SEEK_SET);
                }
                break;
            case 0x1423:
                if (!p->face) {
                    tioWarning("Wrong face chunk %08X, expected header first", 0x1423);
                    tiohbSeek(h, (int)c.end, SEEK_SET);
                } else if (c.extra == p->face->h.bpp * (p->face->h.height * p->face->h.width)) {
                    tiohbRead(h, p->face->mip[0], (int)p->face->h.bpp, (int)(p->face->h.height * p->face->h.width));
                } else {
                    tioWarning("Wrong face chunk %08X length %i", 0x1423, c.extra);
                    tiohbSeek(h, (int)c.end, SEEK_SET);
                }
                break;
            case 0x3025: p->points = (int)tiohbReadDWord(h); break;
            case 0x3050: p->track = (int)tiohbReadDWord(h); break;
            case 0x3051: p->car = (int)tiohbReadDWord(h); break;
            case 0x3052: p->laps = (int)tiohbReadDWord(h); break;
            case 0x4021: tiohbReadString(h, p->name, 0x10); break;
            case 0x3061: p->value27e4 = (int)tiohbReadDWord(h); break;
            case 0x3230: readCar(h, &c, p, (int)tiohbReadDWord(h)); break;
            case 0x3240: readTrack(h, &c, p, (int)tiohbReadDWord(h)); break;
            case 0x4060: tiohbReadString(h, p->name2, 0x10); break;
            case 0x5024: p->time = tiohbReadFloat(h); break;
            case 0x5027: p->value124 = tiohbReadFloat(h); break;
            default: unknownChunk(h, &c);
            }
        }
    } else {
        tioError("Wrong sign %08X, %08X expected", root.tag & 0xffff, 0x5020);
    }
    err = tiohGetErrorState(h);
    tiohTermHandle(h);
    tioSetHandle(prev);
    if (!err) {
        if (!p->face)
            p->face = plrDefaultFace();     /* 0x4e5ae0(1): a copy of the default system face */
        else
            playerFaceMakeMips(p);
        return p;
    }
    if (p->face)
        csiDestroyImage(p->face);
    memFree(p);
    {
        const char *dot = strrchr(path, '.');
        if (dot && !_stricmp(dot + 1, "scp")) {
            if (!savesMayWrite(path)) {     /* rebuild: never outside the Saves folder */
                logLevel(2, "players: %s could not be read (left as it is: not in the Saves folder)\n", path);
                return NULL;
            }
            platDeleteFile(path);
            addExt(path, "bak", bak, sizeof(bak));
            return plrLoadFile(bak);
        }
    }
    return NULL;
}

/* @ 0x4e8cc0  a race record (0x270, 0x279, or 0x3271 with its index; other ids write nothing) */
static void writeRecord(TIOHANDLE *h, unsigned id, const RACEREC *rec, int index)
{
    TIOCHUNK c, s;
    unsigned v;
    switch (id & 0xffff) {
    case 0x270:
    case 0x279:
        tiohbWriteChunk(h, &c, id, 0xffffffffu);
        break;
    case 0x3271:
        tiohbWriteChunk(h, &c, id, 0xffffffffu);
        tiohbWriteDWord(h, (unsigned)index);
        break;
    default:
        return;
    }
    memcpy(&v, &rec->time, 4);
    tiohbChWriteFloat(h, 0x5072, v);
    tiohbChWriteDWord(h, 0x3073, (unsigned)rec->value1);
    tiohbChWriteDWord(h, 0x3074, (unsigned)rec->value3);
    tiohbChWriteDWord(h, 0x3075, (unsigned)rec->value4);
    tiohbChWriteDWord(h, 0x3076, (unsigned)rec->value5);
    tiohbWriteChunk(h, &s, 0x2477, 4);
    tiohbWrite(h, (void *)rec->a, 2, 4);
    tiohbUpdateChunk(h, &s);
    tiohbWriteChunk(h, &s, 0x2478, 4);
    tiohbWrite(h, (void *)rec->b, 2, 4);
    tiohbUpdateChunk(h, &s);
    tiohbUpdateChunk(h, &c);
}

static unsigned fbits(const float *f)
{
    unsigned v;
    memcpy(&v, f, 4);
    return v;
}

/* @ 0x4e7fe0  writes the profile to path (NULL: its own path); an existing file is copied to <name>.bak first. The
 * last choices (track, car, 0x149afb8) are taken from the game system into the profile before writing.
 * Rebuild only: refused (0) when savesMayWrite does not allow the path. */
int plrSaveFile(const char *path, PLAYER *p)
{
    TIOHANDLE *prev, *h;
    TIOCHUNK root, c;
    char bak[MAX_PATH];
    int i, k, err;
    if (!path)
        path = p->path;
    if (!savesMayWrite(path)) {
        logLevel(2, "players: %s not written (outside the Saves folder)\n", path);
        return 0;
    }
    if (platFileAttr(path) != PLAT_ATTR_NONE) {
        addExt(path, "bak", bak, sizeof(bak));
        platCopyFile(path, bak, 0);
    }
    prev = tioGetHandle();
    if (!(h = tioInitFile(path, 6)))
        return 0;
    tiohbWriteChunk(h, &root, 0x5020, 0xffffffffu);
    tiohbWriteFloat(h, 1.0f);
    p->track = gsGetTrack();    /* (a mod's added track, 10 .., is written as it is: the function is bit-exact with
                                 * the original; the main menu puts such a track back to 0, menumain.c) */
    p->car = gsGetCar();
    p->value27e0 = gsGetValue();
    tiohbChWriteString(tioGetHandle(), 0x4021, p->name);     /* the original passes the current handle here */
    if (p->face) {
        csiHEADER faceHeader = p->face->h;
        int n;
        /* The profile format writes only mip 0 in 0x1423; keep its embedded CSI header consistent. */
        faceHeader.mips = 1;
        tiohbWriteChunk(h, &c, 0x1422, 0xa0);
        tiohbWrite(h, &faceHeader, 1, 0xa0);
        tiohbUpdateChunk(h, &c);
        n = (int)(p->face->h.height * p->face->h.width);
        tiohbWriteChunk(h, &c, 0x1423, p->face->h.bpp * (unsigned)n);
        tiohbWrite(h, p->face->mip[0], (int)p->face->h.bpp, n);
        tiohbUpdateChunk(h, &c);
    }
    tiohbChWriteFloat(h, 0x5024, fbits(&p->time));
    tiohbChWriteDWord(h, 0x3025, (unsigned)p->points);
    tiohbChWriteDWord(h, 0x3026, (unsigned)p->score);
    tiohbChWriteFloat(h, 0x5027, fbits(&p->value124));
    for (i = 0; i < 3; i++) {
        tiohbWriteChunk(h, &c, 0x3230, 0xffffffffu);
        tiohbWriteDWord(h, (unsigned)i);
        if (p->cars[i].owned) {
            tiohbWriteChunk_S(h, 0x31, 0);
            tiohbChWriteDWord(h, 0x3032, (unsigned)p->cars[i].value[0]);
            tiohbChWriteDWord(h, 0x3033, (unsigned)p->cars[i].value[1]);
            tiohbChWriteDWord(h, 0x3034, (unsigned)p->cars[i].value[2]);
            tiohbChWriteDWord(h, 0x3035, (unsigned)p->cars[i].value[3]);
        }
        tiohbUpdateChunk(h, &c);
    }
    for (i = 0; i < 10; i++) {
        PLAYERTRACK *t = &p->tracks[i];
        tiohbWriteChunk(h, &c, 0x3240, 0xffffffffu);
        tiohbWriteDWord(h, (unsigned)i);
        writeRecord(h, 0x270, &t->best, -1);
        for (k = 0; k < 20; k++)
            writeRecord(h, 0x3271, &t->races[k], k);
        writeRecord(h, 0x279, &t->bestLap, -1);
        tiohbChWriteFloat(h, 0x5044, fbits(&t->total));
        tiohbChWriteDWord(h, 0x3045, (unsigned)t->races_);
        tiohbChWriteDWord(h, 0x3046, (unsigned)t->place);
        tiohbChWriteFloat(h, 0x5047, fbits(&t->value));
        tiohbUpdateChunk(h, &c);
    }
    tiohbChWriteDWord(h, 0x3050, (unsigned)p->track);
    tiohbChWriteDWord(h, 0x3051, (unsigned)p->car);
    tiohbChWriteDWord(h, 0x3052, (unsigned)p->laps);
    tiohbChWriteDWord(h, 0x3053, (unsigned)p->value27e0);
    tiohbChWriteString(h, 0x4060, p->name2);
    tiohbChWriteDWord(h, 0x3061, (unsigned)p->value27e4);
    tiohbUpdateChunk(h, &root);
    err = tiohGetErrorState(h);
    tiohTermHandle(h);
    tioSetHandle(prev);
    return err == 0;
}
