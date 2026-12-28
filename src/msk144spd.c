/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144spd.h>

/* Short-ping decoder ported from WSJT-X lib/msk40spd.f90,
 * lib/msk40sync.f90, lib/msk40_freq_search.f90,
 * lib/msk40decodeframe.f90, lib/bpdecode40.f90,
 * lib/encode_msk40.f90, lib/indexx.f90, lib/tweak1.f90,
 * lib/update_msk40_hasharray.f90, lib/fmtmsg.f90, and
 * lib/hash.f90 with lib/wsprd/nhash.c. The hash array
 * starts at the updated-empty value rather than
 * unassigned. */

static const int8_t msk40_colorder[32] = {
    4, 1, 2, 3, 0, 8, 6, 10, 13, 28, 20, 23, 17, 15, 27, 25, 16, 12, 18, 19, 7, 21, 22, 11, 24, 5, 26, 14, 9, 29, 30, 31,
};
static const int8_t msk40_mn[32][3] = {
    { 0, 5, 12 },
    { 1, 2, 13 },
    { 3, 7, 14 },
    { 4, 10, 11 },
    { 6, 9, 15 },
    { 5, 8, 14 },
    { 0, 10, 15 },
    { 1, 3, 4 },
    { 2, 6, 8 },
    { 7, 9, 11 },
    { 7, 12, 13 },
    { 0, 3, 11 },
    { 1, 5, 9 },
    { 2, 10, 14 },
    { 4, 8, 13 },
    { 6, 12, 14 },
    { 11, 13, 15 },
    { 0, 1, 7 },
    { 2, 4, 5 },
    { 3, 8, 10 },
    { 0, 6, 13 },
    { 4, 9, 12 },
    { 2, 3, 15 },
    { 1, 14, 15 },
    { 5, 6, 11 },
    { 6, 7, 10 },
    { 0, 8, 9 },
    { 1, 10, 12 },
    { 2, 11, 12 },
    { 3, 5, 13 },
    { 0, 4, 14 },
    { 7, 8, 15 },
};
static const int8_t msk40_nm[16][7] = {
    { 0, 6, 11, 17, 20, 26, 30 },
    { 1, 7, 12, 17, 23, 27, -1 },
    { 1, 8, 13, 18, 22, 28, -1 },
    { 2, 7, 11, 19, 22, 29, -1 },
    { 3, 7, 14, 18, 21, 30, -1 },
    { 0, 5, 12, 18, 24, 29, -1 },
    { 4, 8, 15, 20, 24, 25, -1 },
    { 2, 9, 10, 17, 25, 31, -1 },
    { 5, 8, 14, 19, 26, 31, -1 },
    { 4, 9, 12, 21, 26, -1, -1 },
    { 3, 6, 13, 19, 25, 27, -1 },
    { 3, 9, 11, 16, 24, 28, -1 },
    { 0, 10, 15, 21, 27, 28, -1 },
    { 1, 10, 14, 16, 20, 29, -1 },
    { 2, 5, 13, 15, 23, 30, -1 },
    { 4, 6, 16, 22, 23, 31, -1 },
};
static const int8_t msk40_nrw[16] = {
    7, 6, 6, 6, 6, 6, 6, 6, 6, 5, 6, 6, 6, 6, 6, 6,
};

static const char msk_rpt[16][5] = {
    "-03 ", "+00 ", "+03 ", "+06 ", "+10 ", "+13 ",
    "+16 ", "R-03", "R+00", "R+03", "R+06", "R+10",
    "R+13", "R+16", "RRR ", "73  ",
};

static const uint16_t msk_g40[16] = {
    0x4428, 0x5a6b, 0x1b04, 0x2c12, 0x60c4, 0x1071,
    0xbe6a, 0x36dd, 0xc580, 0xad9a, 0xeca2, 0x7843,
    0x332e, 0xa685, 0x5906, 0x1efe,
};

static const int msk_navpat[6][3] = {
    { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 },
    { 1, 1, 0 }, { 0, 1, 1 }, { 1, 1, 1 },
};

struct wsjtx_msk144spd {
    wsjtx_fft_cc_t *plan240;
    wsjtx_complex_f *ctmp;
    wsjtx_complex_f *cspec;
    float *tonespec;
    float *detmet;
    float *detmet2;
    float *detfer;
    int *indices;
    float rcw[12];
    wsjtx_complex_f *cdat2;
    wsjtx_complex_f *c;
    wsjtx_complex_f *ct2;
    wsjtx_complex_f *cc;
    float *xcc;
    float *xcco;
    wsjtx_complex_f cbsync[42];
    float pp[12];
    wsjtx_complex_f cb[42];
    float tov[32][3];
    float toc[16][7];
    float tanhtoc[16][7];
    float zn[32];
    char mycall0[12];
    char hiscall0[12];
    int ihash;
};

static void msk_build_cb(const float *pp, const int *s8,
    wsjtx_complex_f *cb)
{
    int i;

    for (i = 0; i < 6; i++)
        cb[i].im = pp[i + 6] * (float)s8[0];
    for (i = 0; i < 12; i++)
        cb[6 + i].im = pp[i] * (float)s8[2];
    for (i = 0; i < 12; i++)
        cb[18 + i].im = pp[i] * (float)s8[4];
    for (i = 0; i < 12; i++)
        cb[30 + i].im = pp[i] * (float)s8[6];
    for (i = 0; i < 12; i++)
        cb[i].re = pp[i] * (float)s8[1];
    for (i = 0; i < 12; i++)
        cb[12 + i].re = pp[i] * (float)s8[3];
    for (i = 0; i < 12; i++)
        cb[24 + i].re = pp[i] * (float)s8[5];
    for (i = 0; i < 6; i++)
        cb[36 + i].re = pp[i] * (float)s8[7];
}

wsjtx_msk144spd_t *wsjtx_msk144spd_alloc(void)
{
    wsjtx_msk144spd_t *s =
        (wsjtx_msk144spd_t *)calloc(1, sizeof(*s));
    double pid = 4.0 * atan(1.0);
    float pi, pp12[12];
    int s8r[8] = { 1, 0, 1, 1, 0, 0, 0, 1 };
    int i;

    if (s == NULL)
        return NULL;
    s->plan240 = wsjtx_fft_cc_alloc(240);
    s->ctmp = (wsjtx_complex_f *)malloc(
        240 * sizeof(wsjtx_complex_f));
    s->cspec = (wsjtx_complex_f *)malloc(
        240 * sizeof(wsjtx_complex_f));
    s->tonespec = (float *)malloc(240 * sizeof(float));
    s->detmet = (float *)malloc(156 * sizeof(float));
    s->detmet2 = (float *)malloc(156 * sizeof(float));
    s->detfer = (float *)malloc(150 * sizeof(float));
    s->indices = (int *)malloc(150 * sizeof(int));
    s->cdat2 = (wsjtx_complex_f *)malloc(
        (size_t)(3 * WSJTX_MSK144SPD_NSPM) *
        sizeof(wsjtx_complex_f));
    s->c = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_MSK144SPD_NSPM *
        sizeof(wsjtx_complex_f));
    s->ct2 = (wsjtx_complex_f *)malloc(
        (size_t)(2 * WSJTX_MSK144SPD_NSPM) *
        sizeof(wsjtx_complex_f));
    s->cc = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_MSK144SPD_NSPM *
        sizeof(wsjtx_complex_f));
    s->xcc = (float *)malloc(
        (size_t)WSJTX_MSK144SPD_NSPM * sizeof(float));
    s->xcco = (float *)malloc(
        (size_t)WSJTX_MSK144SPD_NSPM * sizeof(float));
    if (s->plan240 == NULL || s->ctmp == NULL ||
        s->cspec == NULL || s->tonespec == NULL ||
        s->detmet == NULL ||
        s->detmet2 == NULL || s->detfer == NULL ||
        s->indices == NULL || s->cdat2 == NULL ||
        s->c == NULL || s->ct2 == NULL || s->cc == NULL ||
        s->xcc == NULL || s->xcco == NULL) {
        wsjtx_msk144spd_free(s);
        return NULL;
    }
    for (i = 0; i < 12; i++) {
        float angle = (float)((double)i * pid / 12.0);

        s->rcw[i] = (1.0f - cosf(angle)) / 2.0f;
        s->pp[i] = sinf(angle);
    }
    pi = 4.0f * atanf(1.0f);
    for (i = 0; i < 12; i++)
        pp12[i] = sinf((float)i * pi / 12.0f);
    for (i = 0; i < 8; i++)
        s8r[i] = 2 * s8r[i] - 1;
    msk_build_cb(pp12, s8r, s->cbsync);
    msk_build_cb(s->pp, s8r, s->cb);
    memcpy(s->mycall0, "dummy       ", 12);
    memcpy(s->hiscall0, "dummy       ", 12);
    return s;
}

void wsjtx_msk144spd_free(wsjtx_msk144spd_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_cc_free(s->plan240);
    free(s->ctmp);
    free(s->cspec);
    free(s->tonespec);
    free(s->detmet);
    free(s->detmet2);
    free(s->detfer);
    free(s->indices);
    free(s->cdat2);
    free(s->c);
    free(s->ct2);
    free(s->cc);
    free(s->xcc);
    free(s->xcco);
    free(s);
}

static void msk_fmtmsg(char *msg)
{
    int iz = 37, i, iter;

    for (i = 0; i < 37; i++) {
        if (msg[i] >= 'a' && msg[i] <= 'z')
            msg[i] = (char)(msg[i] - 'a' + 'A');
    }
    while (iz > 0 && msg[iz - 1] == ' ')
        iz--;
    for (iter = 0; iter < 37; iter++) {
        int ib2 = -1;

        for (i = 0; i + 1 < iz; i++) {
            if (msg[i] == ' ' && msg[i + 1] == ' ') {
                ib2 = i;
                break;
            }
        }
        if (ib2 < 0)
            return;
        memmove(msg + ib2, msg + ib2 + 1,
            (size_t)(37 - ib2 - 1));
        msg[36] = ' ';
        iz--;
    }
}

static uint32_t msk_rot(uint32_t x, int k)
{
    return (x << k) | (x >> (32 - k));
}

static void msk_mix(uint32_t *a, uint32_t *b, uint32_t *c)
{
    *a -= *c;
    *a ^= msk_rot(*c, 4);
    *c += *b;
    *b -= *a;
    *b ^= msk_rot(*a, 6);
    *a += *c;
    *c -= *b;
    *c ^= msk_rot(*b, 8);
    *b += *a;
    *a -= *c;
    *a ^= msk_rot(*c, 16);
    *c += *b;
    *b -= *a;
    *b ^= msk_rot(*a, 19);
    *a += *c;
    *c -= *b;
    *c ^= msk_rot(*b, 4);
    *b += *a;
}

static void msk_final(uint32_t *a, uint32_t *b, uint32_t *c)
{
    *c ^= *b;
    *c -= msk_rot(*b, 14);
    *a ^= *c;
    *a -= msk_rot(*c, 11);
    *b ^= *a;
    *b -= msk_rot(*a, 25);
    *c ^= *b;
    *c -= msk_rot(*b, 16);
    *a ^= *c;
    *a -= msk_rot(*c, 4);
    *b ^= *a;
    *b -= msk_rot(*a, 14);
    *c ^= *b;
    *c -= msk_rot(*b, 24);
}

static uint32_t msk_nhash(const uint8_t *key, size_t length,
    uint32_t initval)
{
    uint32_t a, b, c;

    a = b = c = 0xdeadbeefu + (uint32_t)length + initval;
    while (length > 12) {
        a += key[0];
        a += (uint32_t)key[1] << 8;
        a += (uint32_t)key[2] << 16;
        a += (uint32_t)key[3] << 24;
        b += key[4];
        b += (uint32_t)key[5] << 8;
        b += (uint32_t)key[6] << 16;
        b += (uint32_t)key[7] << 24;
        c += key[8];
        c += (uint32_t)key[9] << 8;
        c += (uint32_t)key[10] << 16;
        c += (uint32_t)key[11] << 24;
        msk_mix(&a, &b, &c);
        length -= 12;
        key += 12;
    }
    switch (length) {
    case 12:
        c += (uint32_t)key[11] << 24;
        /* fall through */
    case 11:
        c += (uint32_t)key[10] << 16;
        /* fall through */
    case 10:
        c += (uint32_t)key[9] << 8;
        /* fall through */
    case 9:
        c += key[8];
        /* fall through */
    case 8:
        b += (uint32_t)key[7] << 24;
        /* fall through */
    case 7:
        b += (uint32_t)key[6] << 16;
        /* fall through */
    case 6:
        b += (uint32_t)key[5] << 8;
        /* fall through */
    case 5:
        b += key[4];
        /* fall through */
    case 4:
        a += (uint32_t)key[3] << 24;
        /* fall through */
    case 3:
        a += (uint32_t)key[2] << 16;
        /* fall through */
    case 2:
        a += (uint32_t)key[1] << 8;
        /* fall through */
    case 1:
        a += key[0];
        break;
    case 0:
        return c & 32767u;
    }
    msk_final(&a, &b, &c);
    return c & 32767u;
}

static void msk_encode40(const int8_t *message,
    int8_t *codeword)
{
    int8_t itmp[32];
    int i, j;

    for (i = 0; i < 16; i++) {
        int nsum = 0;

        for (j = 0; j < 16; j++) {
            nsum += message[j] *
                (int)((msk_g40[i] >> (15 - j)) & 1);
        }
        itmp[i] = (int8_t)(nsum % 2);
    }
    for (i = 0; i < 16; i++)
        itmp[16 + i] = message[i];
    for (i = 0; i < 32; i++)
        codeword[msk40_colorder[i]] = itmp[i];
}

static float msk_platanh(float x)
{
    int isign = 1;
    float z = x;

    if (x < 0.0f) {
        isign = -1;
        z = -x;
    }
    if (z <= 0.664f)
        return x / 0.83f;
    if (z <= 0.9217f)
        return (float)isign * (z - 0.4064f) / 0.322f;
    if (z <= 0.9951f)
        return (float)isign * (z - 0.8378f) / 0.0524f;
    if (z <= 0.9998f)
        return (float)isign * (z - 0.9914f) / 0.0012f;
    return (float)isign * 7.0f;
}

static void msk_indexx(const float *arr, int n, int *indx)
{
    int istack[50];
    int i, indxt, ir, itemp, j, jstack, k, l;
    float a;

    for (j = 0; j < n; j++)
        indx[j] = j;
    jstack = 0;
    l = 0;
    ir = n - 1;
l1:
    if (ir - l < 7) {
        for (j = l + 1; j <= ir; j++) {
            indxt = indx[j];
            a = arr[indxt];
            for (i = j - 1; i >= 0; i--) {
                if (arr[indx[i]] <= a)
                    goto l2;
                indx[i + 1] = indx[i];
            }
            i = -1;
l2:
            indx[i + 1] = indxt;
        }
        if (jstack == 0)
            return;
        ir = istack[jstack - 1];
        l = istack[jstack - 2];
        jstack -= 2;
    } else {
        k = (l + ir) / 2;
        itemp = indx[k];
        indx[k] = indx[l + 1];
        indx[l + 1] = itemp;
        if (arr[indx[l + 1]] > arr[indx[ir]]) {
            itemp = indx[l + 1];
            indx[l + 1] = indx[ir];
            indx[ir] = itemp;
        }
        if (arr[indx[l]] > arr[indx[ir]]) {
            itemp = indx[l];
            indx[l] = indx[ir];
            indx[ir] = itemp;
        }
        if (arr[indx[l + 1]] > arr[indx[l]]) {
            itemp = indx[l + 1];
            indx[l + 1] = indx[l];
            indx[l] = itemp;
        }
        i = l + 1;
        j = ir;
        indxt = indx[l];
        a = arr[indxt];
l3:
        i++;
        if (arr[indx[i]] < a)
            goto l3;
l4:
        j--;
        if (arr[indx[j]] > a)
            goto l4;
        if (j < i)
            goto l5;
        itemp = indx[i];
        indx[i] = indx[j];
        indx[j] = itemp;
        goto l3;
l5:
        indx[l] = indx[j];
        indx[j] = indxt;
        jstack += 2;
        if (ir - i + 1 >= j - l) {
            istack[jstack - 1] = ir;
            istack[jstack - 2] = i;
            ir = j - 1;
        } else {
            istack[jstack - 1] = j - 1;
            istack[jstack - 2] = l;
            l = i;
        }
    }
    goto l1;
}

static void msk_tweak1(const wsjtx_complex_f *ca, int n,
    float f0, wsjtx_complex_f *cb)
{
    double twopi = 8.0 * atan(1.0);
    float dphi = (float)(twopi * (double)f0 / 12000.0);
    float stepc = cosf(dphi);
    float steps = sinf(dphi);
    double wr = 1.0, wi = 0.0;
    int i;

    for (i = 0; i < n; i++) {
        double tr = wr * (double)stepc - wi * (double)steps;
        float w4re, w4im;

        wi = wr * (double)steps + wi * (double)stepc;
        wr = tr;
        w4re = (float)wr;
        w4im = (float)wi;
        cb[i].re = w4re * ca[i].re - w4im * ca[i].im;
        cb[i].im = w4re * ca[i].im + w4im * ca[i].re;
    }
}

static void msk_bpdecode40(wsjtx_msk144spd_t *s,
    const float *llr, int8_t *decoded, int *niterations)
{
    int8_t codeword[32], cw[32];
    int iter, i, j, ncheck;

    for (i = 0; i < 32; i++) {
        s->tov[i][0] = 0.0f;
        s->tov[i][1] = 0.0f;
        s->tov[i][2] = 0.0f;
    }
    for (j = 0; j < 16; j++) {
        for (i = 0; i < 7; i++) {
            s->toc[j][i] = 0.0f;
            s->tanhtoc[j][i] = 0.0f;
        }
        for (i = 0; i < msk40_nrw[j]; i++)
            s->toc[j][i] = llr[msk40_nm[j][i]];
    }
    for (iter = 0; iter <= 5; iter++) {
        for (i = 0; i < 32; i++) {
            s->zn[i] = llr[i] + s->tov[i][0] + s->tov[i][1] +
                s->tov[i][2];
        }
        for (i = 0; i < 32; i++)
            cw[i] = (s->zn[i] > 0.0f) ? 1 : 0;
        ncheck = 0;
        for (j = 0; j < 16; j++) {
            int synd = 0;

            for (i = 0; i < msk40_nrw[j]; i++)
                synd += cw[msk40_nm[j][i]];
            if (synd % 2 != 0)
                ncheck++;
        }
        if (ncheck == 0) {
            *niterations = iter;
            for (i = 0; i < 32; i++)
                codeword[i] = cw[msk40_colorder[i]];
            for (i = 0; i < 16; i++)
                decoded[i] = codeword[16 + i];
            return;
        }
        for (j = 0; j < 16; j++) {
            for (i = 0; i < msk40_nrw[j]; i++) {
                int ibj = msk40_nm[j][i];
                int kk;

                s->toc[j][i] = s->zn[ibj];
                for (kk = 0; kk < 3; kk++) {
                    if (msk40_mn[ibj][kk] == j)
                        s->toc[j][i] -= s->tov[ibj][kk];
                }
            }
        }
        for (j = 0; j < 16; j++) {
            for (i = 0; i < 7; i++)
                s->tanhtoc[j][i] = tanhf(-s->toc[j][i] / 2.0f);
        }
        for (j = 0; j < 32; j++) {
            for (i = 0; i < 3; i++) {
                int ichk = msk40_mn[j][i];
                float tmn = 1.0f;
                int k;

                for (k = 0; k < msk40_nrw[ichk]; k++) {
                    if (msk40_nm[ichk][k] != j)
                        tmn *= s->tanhtoc[ichk][k];
                }
                s->tov[j][i] = 2.0f * msk_platanh(-tmn);
            }
        }
    }
    *niterations = -1;
}

static void msk_freq_search(wsjtx_msk144spd_t *s,
    const wsjtx_complex_f *cdat, float fc, int if1, int if2,
    float delf, int nframes, const int *navmask, float *xmax,
    float *bestf, wsjtx_complex_f *cs, float *xccs)
{
    int navg = 0;
    int n = nframes * WSJTX_MSK144SPD_NSPM;
    float fac;
    int ifr, i, j, ish;

    for (i = 0; i < nframes; i++)
        navg += navmask[i];
    fac = 1.0f / (24.0f * sqrtf((float)navg));
    for (ifr = if1; ifr <= if2; ifr++) {
        float ferr = (float)ifr * delf;
        float xb = 0.0f;

        msk_tweak1(cdat, n, -(fc + ferr), s->cdat2);
        for (j = 0; j < WSJTX_MSK144SPD_NSPM; j++) {
            s->c[j].re = 0.0f;
            s->c[j].im = 0.0f;
        }
        for (i = 0; i < nframes; i++) {
            if (navmask[i] != 1)
                continue;
            for (j = 0; j < WSJTX_MSK144SPD_NSPM; j++) {
                s->c[j].re +=
                    s->cdat2[i * WSJTX_MSK144SPD_NSPM + j].re;
                s->c[j].im +=
                    s->cdat2[i * WSJTX_MSK144SPD_NSPM + j].im;
            }
        }
        memcpy(s->ct2, s->c, (size_t)WSJTX_MSK144SPD_NSPM *
            sizeof(wsjtx_complex_f));
        memcpy(s->ct2 + WSJTX_MSK144SPD_NSPM, s->c,
            (size_t)WSJTX_MSK144SPD_NSPM *
            sizeof(wsjtx_complex_f));
        for (ish = 0; ish < WSJTX_MSK144SPD_NSPM; ish++) {
            float sumre = 0.0f, sumim = 0.0f;

            for (j = 0; j < 42; j++) {
                float are = s->ct2[ish + j].re;
                float aim = s->ct2[ish + j].im;

                sumre += are * s->cbsync[j].re +
                    aim * s->cbsync[j].im;
                sumim += are * s->cbsync[j].im -
                    aim * s->cbsync[j].re;
            }
            s->cc[ish].re = sumre;
            s->cc[ish].im = sumim;
            s->xcc[ish] = wsjtx_cabs(s->cc[ish]);
            if (s->xcc[ish] > xb)
                xb = s->xcc[ish];
        }
        xb *= fac;
        if (xb > *xmax) {
            *xmax = xb;
            *bestf = ferr;
            memcpy(cs, s->c,
                (size_t)WSJTX_MSK144SPD_NSPM *
                sizeof(wsjtx_complex_f));
            xccs[0] = 0.0f;
            memcpy(xccs + 1, s->xcc,
                (size_t)(WSJTX_MSK144SPD_NSPM - 1) *
                sizeof(float));
        }
    }
}

static void msk_sync(wsjtx_msk144spd_t *s,
    const wsjtx_complex_f *cdat, int nframes, int ntol,
    float delf, const int *navmask, int npeaks, float fc,
    float *fest, int *npklocs, int *nsuccess,
    wsjtx_complex_f *c)
{
    int nrange = (int)roundf((float)ntol / delf);
    float xm = 0.0f, bf = 0.0f;
    float *xcc = s->xcco;
    int ipk, i;

    for (i = 0; i < WSJTX_MSK144SPD_NSPM; i++) {
        xcc[i] = 0.0f;
        c[i].re = 0.0f;
        c[i].im = 0.0f;
    }
    msk_freq_search(s, cdat, fc, -nrange, nrange, delf,
        nframes, navmask, &xm, &bf, c, xcc);
    *fest = fc + bf;
    for (ipk = 0; ipk < npeaks; ipk++) {
        int ic = 0;

        for (i = 1; i < WSJTX_MSK144SPD_NSPM; i++) {
            if (xcc[i] > xcc[ic])
                ic = i;
        }
        npklocs[ipk] = ic + 1;
        for (i = ic + 1 - 7; i <= ic + 1 + 7; i++) {
            if (i >= 0 && i < WSJTX_MSK144SPD_NSPM)
                xcc[i] = 0.0f;
        }
    }
    *nsuccess = (xm >= 1.3f) ? 1 : 0;
}

static int msk_trim_len(const char *s, int n)
{
    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

static uint32_t msk_pair_hash(const char *a, int na,
    const char *b, int nb)
{
    char hashmsg[37];
    int la, lb;

    memset(hashmsg, ' ', sizeof(hashmsg));
    la = msk_trim_len(a, na);
    lb = msk_trim_len(b, nb);
    memcpy(hashmsg, a, (size_t)la);
    hashmsg[la] = ' ';
    memcpy(hashmsg + la + 1, b, (size_t)lb);
    msk_fmtmsg(hashmsg);
    return msk_nhash((const uint8_t *)hashmsg, 37, 146) & 4095u;
}

static void msk_write_msg(char *msgreceived, const char *a,
    int na, const char *b, int nb, const char *rpt)
{
    int la = msk_trim_len(a, na);
    int lb = msk_trim_len(b, nb);
    int p = 0;

    memset(msgreceived, ' ', 37);
    msgreceived[p++] = '<';
    memcpy(msgreceived + p, a, (size_t)la);
    p += la;
    msgreceived[p++] = ' ';
    memcpy(msgreceived + p, b, (size_t)lb);
    p += lb;
    msgreceived[p++] = '>';
    msgreceived[p++] = ' ';
    memcpy(msgreceived + p, rpt, 4);
}

static void msk_decodeframe(wsjtx_msk144spd_t *s,
    wsjtx_jt77code_t *code, wsjtx_complex_f *c,
    const char *mycall, const char *hiscall, float xsnr,
    int bswl,
    const int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT],
    char *msgreceived, int *nsuccess)
{
    static const int s8sgn[8] = { 1, -1, 1, 1, -1, -1, -1, 1 };
    float softbits[40];
    float llr[32];
    int8_t decoded[16], cw[32];
    int hardbits[40];
    float ccare = 0.0f, ccaim = 0.0f;
    float phase0, sav, s2av, ssig, sigma;
    int nbadsync, niterations, nhammd, imsg, nrxrpt, nrxhash;
    float cord;
    int i, j;

    if (memcmp(mycall, s->mycall0, 12) != 0 ||
        memcmp(hiscall, s->hiscall0, 12) != 0) {
        char hashmsg[37];
        int la = msk_trim_len(mycall, 12);
        int lb = msk_trim_len(hiscall, 12);
        int blank = 1;

        memset(hashmsg, ' ', sizeof(hashmsg));
        memcpy(hashmsg, mycall, (size_t)la);
        hashmsg[la] = ' ';
        memcpy(hashmsg + la + 1, hiscall, (size_t)lb);
        for (i = 0; i < 37; i++) {
            if (hashmsg[i] != ' ')
                blank = 0;
        }
        if (!blank) {
            for (i = 0; i < 12; i++) {
                if (hiscall[i] != ' ')
                    break;
            }
            if (i < 12) {
                msk_fmtmsg(hashmsg);
                s->ihash = (int)(msk_nhash(
                    (const uint8_t *)hashmsg, 37, 146) &
                    4095u);
            } else {
                s->ihash = 9999;
            }
        } else {
            s->ihash = 9999;
        }
        memcpy(s->mycall0, mycall, 12);
        memcpy(s->hiscall0, hiscall, 12);
    }
    *nsuccess = 0;
    memset(msgreceived, ' ', 37);
    for (i = 0; i < 42; i++) {
        ccare += c[i].re * s->cb[i].re + c[i].im * s->cb[i].im;
        ccaim += c[i].im * s->cb[i].re - c[i].re * s->cb[i].im;
    }
    phase0 = atan2f(ccaim, ccare);
    {
        float cfacre = cosf(phase0);
        float cfacim = sinf(phase0);

        for (i = 0; i < WSJTX_MSK144SPD_NSPM; i++) {
            float re = c[i].re * cfacre + c[i].im * cfacim;
            float im = c[i].im * cfacre - c[i].re * cfacim;

            c[i].re = re;
            c[i].im = im;
        }
    }
    softbits[0] = 0.0f;
    for (i = 0; i < 6; i++)
        softbits[0] += c[i].im * s->pp[6 + i];
    for (i = 0; i < 6; i++)
        softbits[0] += c[234 + i].im * s->pp[i];
    softbits[1] = 0.0f;
    for (i = 0; i < 12; i++)
        softbits[1] += c[i].re * s->pp[i];
    for (i = 1; i <= 19; i++) {
        float odd = 0.0f, even = 0.0f;

        for (j = 0; j < 12; j++) {
            odd += c[i * 12 - 6 + j].im * s->pp[j];
            even += c[i * 12 + j].re * s->pp[j];
        }
        softbits[2 * i] = odd;
        softbits[2 * i + 1] = even;
    }
    for (i = 0; i < 40; i++)
        hardbits[i] = (softbits[i] >= 0.0f) ? 1 : 0;
    {
        int sum1 = 0;

        for (i = 0; i < 8; i++)
            sum1 += (2 * hardbits[i] - 1) * s8sgn[i];
        nbadsync = (8 - sum1) / 2;
    }
    if (nbadsync > 3)
        return;
    sav = 0.0f;
    s2av = 0.0f;
    for (i = 0; i < 40; i++) {
        sav += softbits[i];
        s2av += softbits[i] * softbits[i];
    }
    sav /= 40.0f;
    s2av /= 40.0f;
    ssig = sqrtf(s2av - sav * sav);
    for (i = 0; i < 40; i++)
        softbits[i] /= ssig;
    sigma = 0.75f;
    if (xsnr < 0.0f)
        sigma = 0.75f - 0.11f * xsnr;
    for (i = 0; i < 32; i++)
        llr[i] = softbits[8 + i];
    {
        float denom = sigma * sigma;

        for (i = 0; i < 32; i++)
            llr[i] = 2.0f * llr[i] / denom;
    }
    msk_bpdecode40(s, llr, decoded, &niterations);
    if (niterations < 0)
        return;
    msk_encode40(decoded, cw);
    nhammd = 0;
    cord = 0.0f;
    for (i = 0; i < 32; i++) {
        if (cw[i] != hardbits[8 + i]) {
            nhammd++;
            cord += fabsf(softbits[8 + i]);
        }
    }
    imsg = 0;
    for (i = 0; i < 16; i++)
        imsg = (imsg << 1) + (decoded[15 - i] & 1);
    nrxrpt = imsg & 15;
    nrxhash = (imsg - nrxrpt) / 16;
    if (nhammd > 4 || cord >= 0.65f || nrxrpt < 7)
        return;
    if (nrxhash == s->ihash) {
        *nsuccess = 1;
        msk_write_msg(msgreceived, mycall, 12, hiscall, 12,
            msk_rpt[nrxrpt]);
        return;
    }
    if (bswl) {
        char rci[13], rcj[13];

        for (i = 0; i < WSJTX_JT77_MAXRECENT; i++) {
            for (j = i + 1; j < WSJTX_JT77_MAXRECENT; j++) {
                if (nrxhash == nhasharray[i][j]) {
                    *nsuccess = 2;
                    wsjtx_jt77code_recent_call(code, i, rci);
                    wsjtx_jt77code_recent_call(code, j, rcj);
                    msk_write_msg(msgreceived, rci, 13, rcj,
                        13, msk_rpt[nrxrpt]);
                } else if (nrxhash == nhasharray[j][i]) {
                    *nsuccess = 2;
                    wsjtx_jt77code_recent_call(code, j, rcj);
                    wsjtx_jt77code_recent_call(code, i, rci);
                    msk_write_msg(msgreceived, rcj, 13, rci,
                        13, msk_rpt[nrxrpt]);
                }
            }
        }
        if (*nsuccess == 0) {
            char hbuf[12];
            int hlen;

            *nsuccess = 3;
            memset(msgreceived, ' ', 37);
            hlen = snprintf(hbuf, sizeof(hbuf), "%04d",
                nrxhash);
            (void)hlen;
            msgreceived[0] = '<';
            memcpy(msgreceived + 1, hbuf, 4);
            msgreceived[5] = '>';
            msgreceived[6] = ' ';
            memcpy(msgreceived + 7, msk_rpt[nrxrpt], 4);
        }
    }
}

void wsjtx_msk144spd_update_hashes(wsjtx_msk144spd_t *s,
    wsjtx_jt77code_t *code,
    int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT])
{
    char rci[13], rcj[13];
    int i, j;

    (void)s;
    for (i = 0; i < WSJTX_JT77_MAXRECENT; i++) {
        for (j = 0; j < WSJTX_JT77_MAXRECENT; j++)
            nhasharray[i][j] = -1;
    }
    for (i = 0; i < WSJTX_JT77_MAXRECENT; i++) {
        for (j = i + 1; j < WSJTX_JT77_MAXRECENT; j++) {
            wsjtx_jt77code_recent_call(code, i, rci);
            wsjtx_jt77code_recent_call(code, j, rcj);
            if (rci[0] != ' ' && rcj[0] != ' ') {
                nhasharray[i][j] =
                    (int)msk_pair_hash(rci, 13, rcj, 13);
                nhasharray[j][i] =
                    (int)msk_pair_hash(rcj, 13, rci, 13);
            }
        }
    }
}

static float msk_parabola(const wsjtx_complex_f *ctmp, int ipk)
{
    wsjtx_complex_f hm1 = ctmp[ipk - 1];
    wsjtx_complex_f h0 = ctmp[ipk];
    wsjtx_complex_f hp1 = ctmp[ipk + 1];
    wsjtx_complex_f num, den;
    float inv;

    num.re = hm1.re - hp1.re;
    num.im = hm1.im - hp1.im;
    den.re = 2.0f * h0.re - hm1.re - hp1.re;
    den.im = 2.0f * h0.im - hm1.im - hp1.im;
    inv = 1.0f / (den.re * den.re + den.im * den.im);
    return -((num.re * den.re + num.im * den.im) * inv);
}

void wsjtx_msk144spd_decode(wsjtx_msk144spd_t *s,
    wsjtx_jt77code_t *code, const wsjtx_complex_f *cbig,
    int n, int ntol, const char *mycall, const char *hiscall,
    int bswl,
    const int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT],
    int *nsuccess, char *msgreceived, float fc, float *fret,
    float *tret, int *navg)
{
    char mc[12], hc[12];
    wsjtx_complex_f cdat[3 * WSJTX_MSK144SPD_NSPM];
    wsjtx_complex_f cav[WSJTX_MSK144SPD_NSPM];
    wsjtx_complex_f ct[WSJTX_MSK144SPD_NSPM];
    int nstart[5], npkloc[2];
    float ferrs[5], snrs[5];
    float fest;
    int nstep, ndet, nsyncsuccess, ndecsuccess, ic0;
    int nfhi, nflo, ihlo, ihhi, illo, ilhi, i2000, i4000;
    int istp, ip, icand, iav, ipk, is, i;
    size_t mclen, hclen;

    memset(mc, ' ', sizeof(mc));
    memset(hc, ' ', sizeof(hc));
    mclen = strlen(mycall);
    hclen = strlen(hiscall);
    if (mclen > 12)
        mclen = 12;
    if (hclen > 12)
        hclen = 12;
    memcpy(mc, mycall, mclen);
    memcpy(hc, hiscall, hclen);
    *nsuccess = 0;
    memset(msgreceived, ' ', 37);
    msgreceived[37] = '\0';
    *fret = 0.0f;
    *tret = 0.0f;
    *navg = 0;
    nstep = (n - WSJTX_MSK144SPD_NSPM) / 60;
    for (i = 0; i < 156; i++) {
        s->detmet[i] = 0.0f;
        s->detmet2[i] = 0.0f;
    }
    for (i = 0; i < 150; i++)
        s->detfer[i] = -999.99f;
    nfhi = (int)(2.0f * (fc + 500.0f));
    nflo = (int)(2.0f * (fc - 500.0f));
    ihlo = (int)round((double)(nfhi - 2 * ntol) / 50.0) + 1;
    ihhi = (int)round((double)(nfhi + 2 * ntol) / 50.0) + 1;
    illo = (int)round((double)(nflo - 2 * ntol) / 50.0) + 1;
    ilhi = (int)round((double)(nflo + 2 * ntol) / 50.0) + 1;
    i2000 = (int)round((double)nflo / 50.0) + 1;
    i4000 = (int)round((double)nfhi / 50.0) + 1;
    for (istp = 0; istp < nstep; istp++) {
        int ns = 60 * istp;
        int ihpk, ilpk;
        float deltah, deltal, ah, al, ahavp, alavp;
        float trath, tratl, ferrh, ferrl, ferr;
        float sumh, suml;

        if (ns + WSJTX_MSK144SPD_NSPM > n)
            break;
        for (i = 0; i < 240; i++) {
            s->ctmp[i].re = 0.0f;
            s->ctmp[i].im = 0.0f;
        }
        for (i = 0; i < WSJTX_MSK144SPD_NSPM; i++)
            s->ctmp[i] = cbig[ns + i];
        for (i = 0; i < 240; i++)
            s->ctmp[i] = wsjtx_cmul(s->ctmp[i], s->ctmp[i]);
        for (i = 0; i < 12; i++) {
            s->ctmp[i] = wsjtx_cscale(s->ctmp[i], s->rcw[i]);
            s->ctmp[228 + i] =
                wsjtx_cscale(s->ctmp[228 + i], s->rcw[11 - i]);
        }
        wsjtx_fft_cc_forward(s->plan240, s->ctmp, s->cspec);
        for (i = 0; i < 240; i++)
            s->tonespec[i] = wsjtx_cabs2(s->cspec[i]);
        ihpk = ihlo - 1;
        for (i = ihlo; i <= ihhi; i++) {
            if (s->tonespec[i - 1] > s->tonespec[ihpk])
                ihpk = i - 1;
        }
        deltah = msk_parabola(s->cspec, ihpk);
        ah = s->tonespec[ihpk];
        sumh = 0.0f;
        for (i = ihlo; i <= ihhi; i++)
            sumh += s->tonespec[i - 1];
        ahavp = (sumh - ah) / (float)(ihhi - ihlo + 1);
        trath = ah / (ahavp + 0.01f);
        ilpk = illo - 1;
        for (i = illo; i <= ilhi; i++) {
            if (s->tonespec[i - 1] > s->tonespec[ilpk])
                ilpk = i - 1;
        }
        deltal = msk_parabola(s->cspec, ilpk);
        al = s->tonespec[ilpk];
        suml = 0.0f;
        for (i = illo; i <= ilhi; i++)
            suml += s->tonespec[i - 1];
        alavp = (suml - al) / (float)(ilhi - illo + 1);
        tratl = al / (alavp + 0.01f);
        ferrh = ((float)(ihpk + 1) + deltah - (float)i4000) *
            50.0f / 2.0f;
        ferrl = ((float)(ilpk + 1) + deltal - (float)i2000) *
            50.0f / 2.0f;
        ferr = (ah >= al) ? ferrh : ferrl;
        s->detmet[istp + 2] = (ah >= al) ? ah : al;
        s->detmet2[istp + 2] = (trath >= tratl) ? trath : tratl;
        s->detfer[istp] = ferr;
    }
    msk_indexx(s->detmet + 2, nstep, s->indices);
    {
        float xmed = s->detmet[s->indices[nstep / 4 - 1] + 2];

        for (i = 0; i < 156; i++)
            s->detmet[i] /= xmed;
    }
    ndet = 0;
    for (ip = 0; ip < 5; ip++) {
        int il = 0;

        for (i = 1; i < nstep; i++) {
            if (s->detmet[i + 2] > s->detmet[il + 2])
                il = i;
        }
        if (s->detmet[il + 2] < 3.5f)
            break;
        if (fabsf(s->detfer[il]) <= (float)ntol) {
            nstart[ndet] = il * 60 + 2;
            ferrs[ndet] = s->detfer[il];
            snrs[ndet] =
                12.0f * log10f(s->detmet[il + 2]) / 2.0f - 9.0f;
            ndet++;
        }
        s->detmet[il + 2] = 0.0f;
    }
    if (ndet < 3) {
        int ncand2 = 5 - ndet;

        for (ip = 0; ip < ncand2; ip++) {
            int il = 0;

            for (i = 1; i < nstep; i++) {
                if (s->detmet2[i + 2] > s->detmet2[il + 2])
                    il = i;
            }
            if (s->detmet2[il + 2] < 12.0f)
                break;
            if (fabsf(s->detfer[il]) <= (float)ntol) {
                nstart[ndet] = il * 60 + 2;
                ferrs[ndet] = s->detfer[il];
                snrs[ndet] = 12.0f * log10f(s->detmet2[il + 2]) /
                    2.0f - 9.0f;
                ndet++;
            }
            s->detmet2[il + 2] = 0.0f;
        }
    }
    for (icand = 0; icand < ndet; icand++) {
        int ib = nstart[icand] - WSJTX_MSK144SPD_NSPM;
        int ie = ib + 3 * WSJTX_MSK144SPD_NSPM - 1;
        float fo, xsnr;

        if (ib < 1)
            ib = 1;
        if (ie > n) {
            ie = n;
            ib = ie - 3 * WSJTX_MSK144SPD_NSPM + 1;
        }
        for (i = 0; i < 3 * WSJTX_MSK144SPD_NSPM; i++)
            cdat[i] = cbig[ib - 1 + i];
        fo = fc + ferrs[icand];
        xsnr = snrs[icand];
        for (iav = 0; iav < 6; iav++) {
            msk_sync(s, cdat, 3, 29, 7.2f, msk_navpat[iav], 2,
                fo, &fest, npkloc, &nsyncsuccess, cav);
            if (nsyncsuccess == 0)
                continue;
            for (ipk = 0; ipk < 2; ipk++) {
                for (is = 1; is <= 3; is++) {
                    ic0 = npkloc[ipk];
                    if (is == 2)
                        ic0 = (ic0 - 1 > 1) ? ic0 - 1 : 1;
                    if (is == 3)
                        ic0 = (ic0 + 1 < 240) ? ic0 + 1 : 240;
                    for (i = 0; i < 240; i++)
                        ct[i] = cav[(i + ic0 - 1) % 240];
                    msk_decodeframe(s, code, ct, mc, hc, xsnr,
                        bswl, nhasharray, msgreceived,
                        &ndecsuccess);
                    if (ndecsuccess > 0) {
                        *tret = (float)((double)(nstart[icand] +
                            WSJTX_MSK144SPD_NSPM / 2) /
                            12000.0);
                        *fret = fest;
                        *navg = msk_navpat[iav][0] +
                            msk_navpat[iav][1] +
                            msk_navpat[iav][2];
                        *nsuccess = ndecsuccess;
                        return;
                    }
                }
            }
        }
    }
}
