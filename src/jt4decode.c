/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4decode.h>
#include <wsjtx/jt4demod.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9decode.h>

/* Decoder ported from WSJT-X lib/decode4.f90 (the width
 * loop), extract4.f90, and deep4.f90. The file reads and
 * the diagnostic unit stay out; candidates arrive as
 * caller-provided lines. */

#define JT4_MAXRPT 63
#define JT4_MAXMSG (2 * WSJTX_JT4DECODE_MAXCALLS + 2 + JT4_MAXRPT)

struct wsjtx_jt4decode {
    int mettab[256][2];
    int ndelta;
    /* Deep-search cache. */
    char mycall0[13];
    char hiscall0[13];
    char hisgrid0[7];
    int neme0;
    uint64_t linehash;
    int nlines;
    int ntot;
    int cached;
    float *code;
    char *testmsg;
    float *pp;
};

static const int jt4_nch[7] = { 1, 2, 4, 9, 18, 36, 72 };

wsjtx_jt4decode_t *wsjtx_jt4decode_alloc(void)
{
    wsjtx_jt4decode_t *d =
        (wsjtx_jt4decode_t *)calloc(1, sizeof(*d));

    if (d == NULL)
        return NULL;
    wsjtx_jt4code_getmet(d->mettab, &d->ndelta);
    return d;
}

void wsjtx_jt4decode_free(wsjtx_jt4decode_t *d)
{
    if (d == NULL)
        return;
    free(d->pp);
    free(d->testmsg);
    free(d->code);
    free(d);
}

void wsjtx_jt4decode_extract(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const float *sym0, char *decoded,
    int *ncount, wsjtx_jt4decode_info_t *info)
{
    float sym[WSJTX_JT4DECODE_NSYM];
    float ave0 = 0.0f, sq = 0.0f, rms0;
    int8_t symbol[WSJTX_JT4DECODE_NSYM];
    int8_t unscr[2 * WSJTX_JT4DECODE_NBITS];
    int8_t data1[13];
    int bytes[9];
    int8_t bits[72];
    int words[12];
    int ncycles, metric;
    int i;

    for (i = 0; i < WSJTX_JT4DECODE_NSYM; i++)
        ave0 += sym0[i];
    ave0 /= (float)WSJTX_JT4DECODE_NSYM;
    for (i = 0; i < WSJTX_JT4DECODE_NSYM; i++) {
        sym[i] = sym0[i] - ave0;
        sq += sym[i] * sym[i];
    }
    rms0 = sqrtf(sq / 206.0f);
    for (i = 0; i < WSJTX_JT4DECODE_NSYM; i++) {
        int n;

        sym[i] /= rms0;
        n = (int)roundf(30.0f * sym[i]);
        if (n < -127)
            n = -127;
        if (n > 127)
            n = 127;
        symbol[i] = (int8_t)n;
    }
    memset(decoded, ' ', 22);
    decoded[22] = '\0';
    wsjtx_jt9code_interleave9(symbol + 1, -1, unscr);
    wsjtx_jt9decode_fano232_table(d->mettab, d->ndelta, unscr,
        WSJTX_JT4DECODE_NBITS, 10000, data1, &ncycles,
        &metric, ncount);
    if (info != NULL) {
        memcpy(info->symq, symbol, sizeof(symbol));
        memcpy(info->unscr, unscr, sizeof(unscr));
        memcpy(info->data1, data1, sizeof(data1));
        info->ncycles = ncycles;
        info->metric = metric;
    }
    if (*ncount < 0)
        return;
    for (i = 0; i < 9; i++)
        bytes[i] = data1[i] & 0xff;
    wsjtx_jt9code_unpackbits(bytes, 9, 8, bits);
    wsjtx_jt9code_packbits(bits, 12, 6, words);
    wsjtx_jt65code_unpack(code, words, decoded);
    if (memcmp(decoded, "000AAA", 6) == 0) {
        memset(decoded, ' ', 22);
        decoded[22] = '\0';
        *ncount = -1;
    }
}

/* Report table for the n=1 report sweep. */
static const char jt4_rpt[JT4_MAXRPT][5] = {
    "-01", "-02", "-03", "-04", "-05", "-06", "-07", "-08",
    "-09", "-10", "-11", "-12", "-13", "-14", "-15", "-16",
    "-17", "-18", "-19", "-20", "-21", "-22", "-23", "-24",
    "-25", "-26", "-27", "-28", "-29", "-30", "R-01", "R-02",
    "R-03", "R-04", "R-05", "R-06", "R-07", "R-08", "R-09",
    "R-10", "R-11", "R-12", "R-13", "R-14", "R-15", "R-16",
    "R-17", "R-18", "R-19", "R-20", "R-21", "R-22", "R-23",
    "R-24", "R-25", "R-26", "R-27", "R-28", "R-29", "R-30",
    "RO", "RRR", "73"
};

/* One-based character search over a blank-padded image. */
static int jt4_index(const char *s, int n, char c)
{
    int i;

    for (i = 0; i < n; i++) {
        if (s[i] == c)
            return i + 1;
    }
    return 0;
}

/* Blank-pad a NUL-terminated string into a fixed image. */
static void jt4_image(char *dst, int n, const char *src)
{
    int i;

    memset(dst, ' ', (size_t)n);
    for (i = 0; i < n && src[i] != '\0'; i++)
        dst[i] = src[i];
}

/* FNV-1a over the candidate lines, 80 chars each, for
 * cache validation. */
static uint64_t jt4_hash_lines(const char *const *call3, int ncall3)
{
    uint64_t h = 1469598103934665603ull;
    int i, k;

    h = (h ^ (uint64_t)(uint32_t)ncall3) * 1099511628211ull;
    for (i = 0; i < ncall3; i++) {
        for (k = 0; k < 80 && call3[i][k] != '\0'; k++)
            h = (h ^ (uint64_t)(uint8_t)call3[i][k]) *
                1099511628211ull;
        h = (h ^ 0xffull) * 1099511628211ull;
    }
    return h;
}

static void jt4_build_deep(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const char *mycall,
    const char *hiscall, const char *hisgrid, int neme,
    const char *const *call3, int ncall3)
{
    char line[180];
    char callsign[12], grid[4], ceme[3];
    char callgrid[15], message[22];
    int ncode[206];
    int n, m, k = 0, li = 0, i, p, q;

    /* ceme carries across lines when a line has no flag
     * field; blank replaces the uninitialized first
     * read, which only neme 1 consults. */
    memset(ceme, ' ', sizeof(ceme));

    if (d->code == NULL) {
        d->code = (float *)malloc(
            (size_t)JT4_MAXMSG * 206 * sizeof(float));
        d->testmsg = (char *)malloc((size_t)JT4_MAXMSG * 22);
        d->pp = (float *)malloc((size_t)JT4_MAXMSG *
            sizeof(float));
        if (d->code == NULL || d->testmsg == NULL ||
            d->pp == NULL) {
            free(d->pp);
            free(d->testmsg);
            free(d->code);
            d->pp = NULL;
            d->testmsg = NULL;
            d->code = NULL;
            d->ntot = 0;
            return;
        }
    }
    for (n = 1; n <= WSJTX_JT4DECODE_MAXCALLS; n++) {
        int j1, j2, j3, j4, mz, i1, i2, i3;

        if (n == 1) {
            memcpy(callsign, hiscall, 12);
            memcpy(grid, hisgrid, 4);
        } else {
            int gl, cl;

            if (li >= ncall3)
                break;
            memset(line, ' ', sizeof(line));
            for (i = 0; i < 80 && call3[li][i] != '\0'; i++)
                line[i] = call3[li][i];
            li++;
            if (memcmp(line, "ZZZZ", 4) == 0)
                break;
            if (memcmp(line, "//", 2) == 0)
                continue;
            i1 = jt4_index(line, 180, ',');
            if (i1 < 4)
                continue;
            i2 = jt4_index(line + i1, 180 - i1, ',');
            if (i2 < 5)
                continue;
            i2 += i1;
            i3 = jt4_index(line + i2, 180 - i2, ',');
            if (i3 < 1)
                i3 = jt4_index(line + i2, 180 - i2, ' ');
            i3 += i2;
            memset(callsign, ' ', sizeof(callsign));
            memcpy(callsign, line,
                (size_t)(i1 - 1 < 12 ? i1 - 1 : 12));
            memset(grid, ' ', sizeof(grid));
            gl = i2 - i1 - 1;
            memcpy(grid, line + i1, (size_t)(gl < 4 ? gl : 4));
            cl = i3 - i2 - 1;
            if (cl > 0) {
                memset(ceme, ' ', sizeof(ceme));
                memcpy(ceme, line + i2,
                    (size_t)(cl < 3 ? cl : 3));
            }
            if (neme == 1 && memcmp(ceme, "EME", 3) != 0)
                continue;
        }
        j1 = jt4_index(mycall, 12, ' ') - 1;
        if (j1 <= -1)
            j1 = 12;
        if (j1 < 3)
            j1 = 6;
        j2 = jt4_index(callsign, 12, ' ') - 1;
        if (j2 <= -1)
            j2 = 12;
        if (j2 < 3)
            j2 = 6;
        j3 = jt4_index(mycall, 12, '/');
        j4 = jt4_index(callsign, 12, '/');
        memset(callgrid, ' ', sizeof(callgrid));
        memcpy(callgrid, callsign, (size_t)j2);
        mz = 1;
        if (n == 1 && j3 < 1 && j4 < 1 &&
            memcmp(callsign, "      ", 6) != 0)
            mz = JT4_MAXRPT + 1;
        for (m = 1; m <= mz; m++) {
            if (m > 1) {
                size_t rl = strlen(jt4_rpt[m - 2]);

                memset(grid, ' ', sizeof(grid));
                memcpy(grid, jt4_rpt[m - 2],
                    rl < sizeof(grid) ? rl : sizeof(grid));
            }
            if (j3 < 1 && j4 < 1) {
                memset(callgrid, ' ', sizeof(callgrid));
                p = 0;
                for (q = 0; q < j2 && p < 15; q++)
                    callgrid[p++] = callsign[q];
                if (p < 15)
                    callgrid[p++] = ' ';
                for (q = 0; q < 4 && p < 15; q++)
                    callgrid[p++] = grid[q];
            }
            memset(message, ' ', sizeof(message));
            p = 0;
            for (q = 0; q < j1 && p < 22; q++)
                message[p++] = mycall[q];
            if (p < 22)
                message[p++] = ' ';
            for (q = 0; q < 15 && p < 22; q++)
                message[p++] = callgrid[q];
            if (k >= JT4_MAXMSG)
                goto done;
            k++;
            memcpy(d->testmsg + (size_t)(k - 1) * 22, message,
                22);
            wsjtx_jt4code_encode4(code, message, ncode);
            for (q = 0; q < 206; q++)
                d->code[q + (size_t)206 * (k - 1)] =
                    (float)(2 * ncode[q] - 1);
            if (n >= 2) {
                if (j4 < 1) {
                    memset(callgrid, ' ', sizeof(callgrid));
                    p = 0;
                    for (q = 0; q < j2 && p < 15; q++)
                        callgrid[p++] = callsign[q];
                    if (p < 15)
                        callgrid[p++] = ' ';
                    for (q = 0; q < 4 && p < 15; q++)
                        callgrid[p++] = grid[q];
                }
                memset(message, ' ', sizeof(message));
                message[0] = 'C';
                message[1] = 'Q';
                message[2] = ' ';
                memcpy(message + 3, callgrid, 15);
                if (k >= JT4_MAXMSG)
                    goto done;
                k++;
                memcpy(d->testmsg + (size_t)(k - 1) * 22,
                    message, 22);
                wsjtx_jt4code_encode4(code, message, ncode);
                for (q = 0; q < 206; q++)
                    d->code[q + (size_t)206 * (k - 1)] =
                        (float)(2 * ncode[q] - 1);
            }
        }
    }
done:
    d->ntot = k;
    memcpy(d->mycall0, mycall, 12);
    memcpy(d->hiscall0, hiscall, 12);
    memcpy(d->hisgrid0, hisgrid, 6);
    d->neme0 = neme;
    d->linehash = jt4_hash_lines(call3, ncall3);
    d->nlines = ncall3;
    d->cached = 1;
}

void wsjtx_jt4decode_deep(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const float *sym0, int neme,
    float flip, const char *mycall, const char *hiscall,
    const char *hisgrid, const char *const *call3, int ncall3,
    char *decoded, float *qual,
    wsjtx_jt4decode_deepinfo_t *info)
{
    char mycall12[12], hiscall12[12], hisgrid6[6];
    float sym[206];
    float sq = 0.0f, rms, p1 = -1.0e30f, p2 = -1.0e30f;
    int ip1 = 0, k, j, i;

    jt4_image(mycall12, 12, mycall);
    jt4_image(hiscall12, 12, hiscall);
    jt4_image(hisgrid6, 6, hisgrid);
    if (!d->cached || d->neme0 != neme || d->nlines != ncall3 ||
        d->linehash != jt4_hash_lines(call3, ncall3) ||
        memcmp(d->mycall0, mycall12, 12) != 0 ||
        memcmp(d->hiscall0, hiscall12, 12) != 0 ||
        memcmp(d->hisgrid0, hisgrid6, 6) != 0)
        jt4_build_deep(d, code, mycall12, hiscall12, hisgrid6,
            neme, call3, ncall3);
    memset(decoded, ' ', 22);
    decoded[22] = '\0';
    *qual = 0.0f;
    if (info != NULL) {
        info->p1 = -1.0e30f;
        info->p2 = -1.0e30f;
        info->rms = 0.0f;
        info->ntot = d->ntot;
        info->ip1 = 0;
    }
    if (d->code == NULL || d->ntot <= 0)
        return;
    for (j = 0; j < 206; j++) {
        sym[j] = sym0[j];
        sq += sym[j] * sym[j];
    }
    rms = sqrtf(sq / 206.0f);
    for (j = 0; j < 206; j++)
        sym[j] /= rms;
    for (k = 1; k <= d->ntot; k++) {
        d->pp[k - 1] = 0.0f;
        if (flip > 0.0f ||
            memcmp(d->testmsg + (size_t)(k - 1) * 22, "CQ ",
                3) != 0) {
            float p = 0.0f;

            for (j = 0; j < 206; j++)
                p += d->code[j + (size_t)206 * (k - 1)] *
                    sym[j];
            d->pp[k - 1] = p;
            if (p > p1) {
                p1 = p;
                ip1 = k;
            }
        }
    }
    /* An unset peak leaves p2 at its floor; upstream
     * reads out of bounds there. */
    if (ip1 >= 1) {
        for (i = 1; i <= d->ntot; i++) {
            if (d->pp[i - 1] > p2 &&
                memcmp(d->testmsg + (size_t)(i - 1) * 22,
                    d->testmsg + (size_t)(ip1 - 1) * 22,
                    22) != 0)
                p2 = d->pp[i - 1];
        }
    }
    *qual = p1 - (1.15f * p2 > 70.0f ? 1.15f * p2 : 70.0f);
    if (info != NULL) {
        info->p1 = p1;
        info->p2 = p2;
        info->rms = rms;
        info->ntot = d->ntot;
        info->ip1 = ip1;
    }
    if (*qual > 1.0f) {
        memcpy(decoded, d->testmsg + (size_t)(ip1 - 1) * 22,
            22);
    } else {
        *qual = 0.0f;
    }
    for (i = 0; i < 22; i++) {
        if (decoded[i] >= 'a' && decoded[i] <= 'z')
            decoded[i] = (char)(decoded[i] - 32);
    }
}

void wsjtx_jt4decode_decode(wsjtx_jt4decode_t *d,
    wsjtx_jt65code_t *code, const float *dat, int npts,
    float dtx, int nfqso, float flip, int mode4, int ndepth,
    int neme, int minw, const char *mycall,
    const char *hiscall, const char *hisgrid,
    const char *const *call3, int ncall3, char *decoded,
    int *nfano, char *deepbest, float *qual, int *ich,
    float *rsymbol)
{
    float sym[WSJTX_JT4DECODE_NSYM];
    char deepmsg[23];
    float qbest = 0.0f, ql;
    int ich1, ich2 = 0, i, j, ncount;

    memset(rsymbol, 0,
        (size_t)WSJTX_JT4DECODE_NSYM * 7 * sizeof(float));
    memset(decoded, ' ', 22);
    decoded[22] = '\0';
    memset(deepbest, ' ', 22);
    deepbest[22] = '\0';
    *nfano = 0;
    *ich = -1;
    ich1 = minw + 1;
    for (i = 1; i <= 7; i++) {
        if (jt4_nch[i - 1] <= mode4)
            ich2 = i;
    }
    for (i = ich1; i <= ich2; i++) {
        wsjtx_jt4demod_demod(dat, npts, dtx, nfqso, flip,
            mode4, i, sym);
        for (j = 0; j < WSJTX_JT4DECODE_NSYM; j++)
            rsymbol[j + WSJTX_JT4DECODE_NSYM * (i - 1)] =
                sym[j];
        wsjtx_jt4decode_extract(d, code, sym, decoded,
            &ncount, NULL);
        if (ncount >= 0) {
            *nfano = 1;
            *ich = i;
            break;
        }
        ql = 0.0f;
        if ((ndepth & 32) == 32) {
            wsjtx_jt4decode_deep(d, code, sym + 1, neme, flip,
                mycall, hiscall, hisgrid, call3, ncall3,
                deepmsg, &ql, NULL);
            if (ql > qbest) {
                qbest = ql;
                memcpy(deepbest, deepmsg, 23);
                *ich = i;
            }
        }
    }
    *qual = qbest;
}
