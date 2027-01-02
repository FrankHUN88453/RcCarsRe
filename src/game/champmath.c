/* The profile's records after a race and after a lap (the arithmetic of 0x4c57c0 and 0x4c5660, without the game
 * system's queries, the chat line and the save; those are in src\game\raceresults.c). Compared with the original by
 * harness\champtest.c. */
#include <math.h>
#include "champ.h"

/* a record's car, its parts (the profile's car record, 5 dwords: 0x4c589f / 0x4c571b rep movsd) and the local date
 * (+0x1c day, month, year, +0x24 hour, minute, second, millisecond; +0x22 stays) */
static void stamp(RACEREC *r, const PLAYER *p, int car, int partsOf, const SYSTEMTIME *st)
{
    r->value1 = car;
    if (partsOf >= 0 && partsOf < 3) {          /* (the original copies without a check) */
        r->unk08 = p->cars[partsOf].owned;
        r->value3 = p->cars[partsOf].value[0];
        r->value4 = p->cars[partsOf].value[1];
        r->value5 = p->cars[partsOf].value[2];
        r->unk18 = p->cars[partsOf].value[3];
    }
    r->a[0] = st->wDay;
    r->a[1] = st->wMonth;
    r->a[2] = st->wYear;
    r->b[0] = st->wHour;
    r->b[1] = st->wMinute;
    r->b[2] = st->wSecond;
    r->b[3] = st->wMilliseconds;
}

/* @ 0x4c56e7  the part of 0x4c5660 after its checks: the race's best lap against the track's (PLAYERTRACK + 0);
 * 1 when it is a new record */
int champLapRecord(PLAYER *p, int track, int car, float bestLap, const SYSTEMTIME *st)
{
    RACEREC *b = &p->tracks[track].best;
    if (!(bestLap < b->time))
        return 0;
    b->time = bestLap;
    stamp(b, p, car, car, st);
    return 1;
}

/* @ 0x4c5841  the part of 0x4c57c0 after its checks (in its order): the best race of this lap count when the
 * profile has a slot (PLAYERTRACK + 0x58 + laps * 0x2c, 0 .. 19; its parts from the car of the track's best lap,
 * + 0x168: the original's quirk), the totals, and in mode 5 the prize (prizes[place] + bonus, places 0 .. 2) onto
 * the cash and the score, the best place, the best prize (PLAYERTRACK + 0x2c, a float; 2e6 none) and the champion
 * (a win on track 9). The play time grows by the race time as well (0x4c5938). For 20 .. 99 laps the fixed profile
 * format has no per-lap-count slot, but still records the totals and all other applicable statistics. Returns bit 0
 * a new best race, bit 1 the champion; *prizeOut the prize. */
int champRaceRecord(PLAYER *p, int track, int laps, int mode, int car, float raceTime, int place, float odometer,
                    int bonus, const int *prizes, const SYSTEMTIME *st, int *prizeOut)
{
    PLAYERTRACK *t = &p->tracks[track];
    int res = 0, prize = 0;
    if (laps >= 0 && laps < 20 && raceTime < t->races[laps].time) {
        RACEREC *b = &t->races[laps];
        b->time = raceTime;
        stamp(b, p, car, t->best.value1, st);
        res |= 1;
    }
    t->total = raceTime + t->total;
    p->time = raceTime + p->time;               /* (0x4c5938: the push before it moves the stack by 4) */
    t->races_++;
    t->value = (float)((double)odometer + (double)t->value);       /* 0x50ba80 (fld) + fadd */
    p->value124 = (float)((double)odometer + (double)p->value124);
    if (mode == 5) {
        if (place >= 0 && place < 3) {
            prize = prizes[place] + bonus;
            p->points += prize;
            p->score += prize;
        }
        t->place = t->place < place ? t->place : place;
        if ((int)t->bestLap.time < prize ||     /* __ftol (the C runtime's truncation) */
            fabs((double)t->bestLap.time - (double)2e6f) < (fabs(2e6) + (double)1.0f) * (double)1e-6f) {
            t->bestLap.time = (float)prize;
            stamp(&t->bestLap, p, car, t->best.value1, st);     /* (+0x168 again, 0x4c5a4d) */
        }
        if (place == 0 && track == 9)
            res |= 2;
    }
    if (prizeOut)
        *prizeOut = prize;
    return res;
}

/* the original's __ftol 0x547e2c: truncation through a 64-bit fistp, the low dword returned (an out-of-range value
 * gives the integer indefinite 0x8000000000000000, low dword 0) */
static int ftol(double v)
{
    if (!(v > -9.2e18 && v < 9.2e18))
        return 0;
    return (int)(unsigned)(unsigned long long)(long long)v;
}

/* @ 0x4c4c45  the championship's bonus on the results page (0x4c48e0's mode-5 branch; the player 1st .. 3rd with a
 * racer behind): the gap to the next racer in whole seconds (__ftol(next - mine + 0.5), x87) and the player's hits
 * (0x4f38d0 returns them as a float, __ftol) - 5 points each -, at most maxBonus (championship.ini Place3, the
 * third prize); the race score shown is the place's prize + that (0x4c4dda). The bonus goes to 0x14a48e4. */
void champBonus(float mine, float next, float hits, int prize, int maxBonus, CHAMPBONUS *out)
{
    unsigned sum;
    out->gap = ftol((double)next - (double)mine + (double)0.5f);
    out->hits = ftol((double)hits);
    out->gapPts = (int)((unsigned)out->gap * 5u);              /* lea [esi + esi * 4] */
    out->hitPts = (int)((unsigned)out->hits * 5u);
    sum = (unsigned)out->gapPts + (unsigned)out->hitPts;
    out->bonus = (int)sum < maxBonus ? (int)sum : maxBonus;     /* cmp ebx, eax; jge */
    out->score = (int)((unsigned)prize + (unsigned)out->bonus);
}

/* @ 0x4c4e7c  the race score's line (0x4c48e0's mode-5 branch, every frame): "Race score:" (0x1711, Smash26, left),
 * the score (0x1712, the cockpit font, centred) and the currency (0x1713, Smash20, right) around the screen's middle:
 * each static's rectangle x0 / x1 = 0.5 -+ its width / 640 - the label's and the currency's widths are their texts'
 * pixels + half the score's (signed / 2) + 10 -, and one lower than its font's line (pixels / 480) is made that high
 * about its middle. widths: the texts' pixel widths (label, score, currency); lineH: the fonts' line heights; rect:
 * the statics' rectangles (in: their current ones). */
void champBonusRects(const int *widths, const int *lineH, float rect[3][4])
{
    int half = widths[1] / 2, w[3], i;
    float h[3];
    w[0] = widths[0] + half + 10;
    w[1] = widths[1];
    w[2] = widths[2] + half + 10;
    for (i = 0; i < 3; i++)
        h[i] = (float)((double)lineH[i] / 480.0);              /* fild; fidiv dword 480 (0x564844); fstp */
    for (i = 0; i < 3; i++) {
        double x = (double)w[i] / 640.0;                        /* fild; fidiv dword 640 (0x564840) */
        float *r = rect[i];
        r[0] = (float)((double)0.5f - x);
        r[2] = (float)(x + (double)0.5f);
        if ((double)r[3] - (double)r[1] < (double)h[i]) {
            double c = ((double)r[1] + (double)r[3]) * (double)0.5f, hh = (double)h[i] * (double)0.5f;
            r[1] = (float)(c - hh);
            r[3] = (float)(hh + c);
        }
    }
}
