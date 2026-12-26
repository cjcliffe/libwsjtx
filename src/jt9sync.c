/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/jt9sync.h>
#include <wsjtx/window.h>

/* Sync search ported from WSJT-X lib/symspec.f90, sync9.f90,
 * nuttal_window.f90, and jt9sync.f90 (wsjtx 967c85a).
 * Display-only outputs (waterfall, averages, levels) stay
 * out; the decode path needs spectra and metrics only. */

struct wsjtx_jt9sync {
    wsjtx_fft_t *plan;
    float *win;
    float *x;
    float *mag;
};

wsjtx_jt9sync_t *wsjtx_jt9sync_alloc(void)
{
    wsjtx_jt9sync_t *s =
        (wsjtx_jt9sync_t *)malloc(sizeof(*s));

    if (s == NULL)
        return NULL;
    s->plan = NULL;
    s->win = NULL;
    s->x = NULL;
    s->mag = NULL;
    s->plan = wsjtx_fft_alloc(WSJTX_JT9SYNC_NFFT);
    s->win = (float *)malloc(
        (size_t)WSJTX_JT9SYNC_NFFT * sizeof(float));
    s->x = (float *)malloc(
        (size_t)WSJTX_JT9SYNC_NFFT * sizeof(float));
    s->mag = (float *)malloc(
        ((size_t)WSJTX_JT9SYNC_NFFT / 2 + 1) * sizeof(float));
    if (s->plan == NULL || s->win == NULL || s->x == NULL ||
        s->mag == NULL) {
        wsjtx_jt9sync_free(s);
        return NULL;
    }
    wsjtx_window_nuttal(s->win, WSJTX_JT9SYNC_NFFT);
    return s;
}

void wsjtx_jt9sync_free(wsjtx_jt9sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->plan);
    free(s->win);
    free(s->x);
    free(s->mag);
    free(s);
}

int wsjtx_jt9sync_spectra(wsjtx_jt9sync_t *s, const int16_t *id2,
    int npts, int nsps, int lowside, float *ss)
{
    float df = 12000.0f / WSJTX_JT9SYNC_NFFT;
    float fac = (1.0f / WSJTX_JT9SYNC_NFFT) *
        (1.0f / WSJTX_JT9SYNC_NFFT);
    int jstep, iz, nhsym = 0, ng0 = -999, iblk, ih;

    if (nsps < 2)
        return 0;
    jstep = nsps / 2;
    iz = (int)(5000.0f / df + 0.5f);
    if (iz > WSJTX_JT9SYNC_NSMAX)
        iz = WSJTX_JT9SYNC_NSMAX;
    for (iblk = 1; iblk <= npts / jstep; iblk++) {
        int ng = (iblk * jstep - 2048) / jstep;

        if (ng >= 1 && ng != ng0) {
            nhsym++;
            ng0 = ng;
            if (ng >= WSJTX_JT9SYNC_NHSYM1)
                break;
        }
    }
    for (ih = 1; ih <= nhsym; ih++) {
        int ja = ih * jstep;
        int i;

        for (i = 0; i < WSJTX_JT9SYNC_NFFT; i++) {
            int j = ja + i - (WSJTX_JT9SYNC_NFFT - 1);

            s->x[i] = 0.0f;
            if (j >= 1 && j <= npts)
                s->x[i] = 0.1f * id2[j - 1];
        }
        if (lowside)
            wsjtx_window_apply(s->win, s->x,
                WSJTX_JT9SYNC_NFFT);
        wsjtx_fft_forward_mag2(s->plan, s->x, s->mag);
        for (i = 0; i < iz; i++)
            ss[(size_t)(ih - 1) * WSJTX_JT9SYNC_NSMAX + i] =
                fac * s->mag[i];
    }
    return nhsym;
}

/* Sync half-symbol locs, zero-based. */
static const int jt9_ii2[WSJTX_JT9SYNC_NSYNC] = {
    0, 2, 8, 18, 30, 44, 64, 68,
    100, 102, 108, 118, 130, 144, 164, 168
};

void wsjtx_jt9sync_search(const float *ss, int nzhsym,
    int lag1, int lag2, int ia, int ib, float *ccfred,
    float *red2, int *ipkbest)
{
    float ss1[WSJTX_JT9SYNC_NHSYM];
    float savg[WSJTX_JT9SYNC_NSMAX];
    float savg2[WSJTX_JT9SYNC_NSMAX];
    float sq[WSJTX_JT9SYNC_NSMAX];
    float smo[31];
    float sbest = 0.0f;
    int i, j, ipk = 0;

    *ipkbest = 0;
    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++) {
        ccfred[i] = 0.0f;
        savg[i] = 0.0f;
    }
    for (i = ia; i <= ib; i++) {
        float xmed, sbase, sq0, smax = 0.0f;
        int lag;

        for (j = 0; j < nzhsym; j++)
            ss1[j] = ss[(size_t)j * WSJTX_JT9SYNC_NSMAX +
                (i - 1)];
        xmed = wsjtx_jt65sync_pctile(ss1, nzhsym, 40);
        for (j = 0; j < nzhsym; j++) {
            ss1[j] = ss1[j] / xmed - 1.0f;
            if (ss1[j] > 3.0f)
                ss1[j] = 3.0f;
        }
        sbase = wsjtx_jt65sync_pctile(ss1, nzhsym, 45);
        sq0 = 0.0f;
        for (j = 0; j < nzhsym; j++) {
            ss1[j] -= sbase;
            sq0 += ss1[j] * ss1[j];
        }
        for (lag = lag1; lag <= lag2; lag++) {
            float sum1 = 0.0f, sq2 = sq0;
            int nsum = nzhsym, k;

            for (j = 0; j < WSJTX_JT9SYNC_NSYNC; j++) {
                k = jt9_ii2[j] + lag;
                if (k >= 0 && k < nzhsym) {
                    sum1 += ss1[k];
                    sq2 -= ss1[k] * ss1[k];
                    nsum--;
                }
            }
            if (sum1 > smax) {
                smax = sum1;
                ipk = i;
            }
        }
        ccfred[i - 1] = smax;
        if (smax > sbest) {
            sbest = smax;
            *ipkbest = ipk;
        }
    }
    {
        float xmed = wsjtx_jt65sync_pctile(ccfred + ia - 1,
            ib - ia + 1, 50);

        if (xmed <= 0.0f)
            xmed = 1.0f;
        for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
            ccfred[i] = 2.0f * ccfred[i] / xmed;
    }
    for (j = 0; j < nzhsym; j++) {
        for (i = ia; i <= ib; i++)
            savg[i - 1] += ss[(size_t)j * WSJTX_JT9SYNC_NSMAX +
                (i - 1)];
    }
    for (i = ia; i <= ib; i++)
        savg[i - 1] /= nzhsym;
    for (j = 0; j <= 20; j++)
        smo[j + 5] = 1.0f / 21.0f;
    for (j = -5; j <= -1; j++)
        smo[j + 5] = -(1.0f / 21.0f) * (21.0f / 10.0f);
    for (j = 21; j <= 25; j++)
        smo[j + 5] = smo[0];
    for (i = ia; i <= ib; i++) {
        float sm = 0.0f;

        for (j = -5; j <= 25; j++) {
            if (i + j >= 1 && i + j < WSJTX_JT9SYNC_NSMAX)
                sm += smo[j + 5] * savg[i + j - 1];
        }
        savg2[i - 1] = sm;
        sq[i - 1] = sm * sm;
    }
    {
        float sq0, rms;

        sq0 = wsjtx_jt65sync_pctile(sq + ia - 1, ib - ia + 1, 20);
        rms = sqrtf(sq0);
        for (i = ia; i <= ib; i++)
            savg2[i - 1] /= 5.0f * rms;
    }
    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
        red2[i] = 0.0f;
    for (i = ia + 11; i <= ib - 10; i++) {
        float ref = savg2[i - 11] > savg2[i + 9] ?
            savg2[i - 11] : savg2[i + 9];

        red2[i - 1] = savg2[i - 1] - ref;
        if (red2[i - 1] < -99.0f)
            red2[i - 1] = -99.0f;
        if (red2[i - 1] > 99.0f)
            red2[i - 1] = 99.0f;
    }
}
