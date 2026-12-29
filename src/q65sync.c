/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65demod.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/q65sync.h>

struct wsjtx_q65sync {
    int ntrperiod;
    int mode_q65;
    int nsps;
    float df;
    int istep;
    int iz;
    int jz;
    float dtstep;
    int lag1;
    int lag2;
    int j0;
    int nsmo;
    int i0;
    float *s1;
    float *s1a;
    float *s1w;
    int navg[2];
    float *ccf2;
    float *ccf2_avg;
    float *s1avg;
    float *xdt2;
    int *indx;
    float *spec;
    float *mag2;
    wsjtx_fft_t *plan;
    wsjtx_q65sync_cand_t cands[WSJTX_Q65SYNC_MAXCAND];
    int ncand;
    int ipk;
    int jpk;
    float f0;
    float xdt;
    float drift;
};

/* Sync symbol positions, upstream one-based numbering. */
static const int isync[WSJTX_Q65SYNC_NSYNC] = {
    1, 9, 12, 13, 15, 22, 23, 26, 27, 33, 35,
    38, 46, 50, 55, 60, 62, 66, 69, 74, 76, 85
};

wsjtx_q65sync_t *wsjtx_q65sync_alloc(void)
{
    wsjtx_q65sync_t *s =
        (wsjtx_q65sync_t *)calloc(1, sizeof(*s));

    return s;
}

void wsjtx_q65sync_free(wsjtx_q65sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->plan);
    free(s->s1);
    free(s->s1a);
    free(s->s1w);
    free(s->ccf2);
    free(s->ccf2_avg);
    free(s->s1avg);
    free(s->xdt2);
    free(s->indx);
    free(s->spec);
    free(s->mag2);
    free(s);
}

int wsjtx_q65sync_setup(wsjtx_q65sync_t *s, int ntrperiod,
    int mode_q65, float emedelay)
{
    float txt;
    size_t n;

    s->ntrperiod = ntrperiod;
    s->mode_q65 = mode_q65;
    s->nsps = 1800;
    if (ntrperiod == 30)
        s->nsps = 3600;
    else if (ntrperiod == 60)
        s->nsps = 7200;
    else if (ntrperiod == 120)
        s->nsps = 16000;
    else if (ntrperiod == 300)
        s->nsps = 41472;
    s->df = 12000.0f / (float)s->nsps;
    s->istep = s->nsps / WSJTX_Q65SYNC_NSTEP;
    s->iz = (int)(5000.0f / s->df);
    txt = 85.0f * (float)s->nsps / 12000.0f;
    s->jz = (int)((txt + 1.0f) * 12000.0f / (float)s->istep);
    if (s->nsps >= 6912)
        s->jz = (int)((txt + 2.0f) * 12000.0f / (float)s->istep);
    s->dtstep = (float)s->nsps /
        (WSJTX_Q65SYNC_NSTEP * 12000.0f);
    s->lag1 = (int)(-1.0f / s->dtstep);
    s->lag2 = (int)(1.0f / s->dtstep + 0.9999f);
    if (s->nsps >= 3600 && emedelay > 0.0f)
        s->lag2 = (int)(5.5f / s->dtstep + 0.9999f);
    s->j0 = (int)(0.5f / s->dtstep);
    if (s->nsps >= 7200)
        s->j0 = (int)(1.0f / s->dtstep);
    s->nsmo = (int)(0.5f * (float)mode_q65 * (float)mode_q65);
    if (s->nsmo < 1)
        s->nsmo = 1;

    wsjtx_fft_free(s->plan);
    s->plan = NULL;
    free(s->s1);
    s->s1 = NULL;
    free(s->s1a);
    s->s1a = NULL;
    free(s->s1w);
    s->s1w = NULL;
    free(s->ccf2);
    s->ccf2 = NULL;
    free(s->ccf2_avg);
    s->ccf2_avg = NULL;
    free(s->s1avg);
    s->s1avg = NULL;
    free(s->xdt2);
    s->xdt2 = NULL;
    free(s->indx);
    s->indx = NULL;
    free(s->spec);
    s->spec = NULL;
    free(s->mag2);
    s->mag2 = NULL;
    s->navg[0] = 0;
    s->navg[1] = 0;
    s->ncand = 0;
    memset(s->cands, 0, sizeof(s->cands));

    n = (size_t)s->iz * (size_t)s->jz;
    s->plan = wsjtx_fft_alloc(s->nsps);
    s->s1 = (float *)calloc(n, sizeof(*s->s1));
    s->s1a = (float *)calloc(2 * n, sizeof(*s->s1a));
    s->s1w = (float *)calloc(n, sizeof(*s->s1w));
    s->ccf2 = (float *)calloc((size_t)s->iz, sizeof(*s->ccf2));
    s->ccf2_avg =
        (float *)calloc((size_t)s->iz, sizeof(*s->ccf2_avg));
    s->s1avg = (float *)calloc((size_t)s->iz, sizeof(*s->s1avg));
    s->xdt2 = (float *)calloc((size_t)s->iz, sizeof(*s->xdt2));
    s->indx = (int *)calloc((size_t)s->iz, sizeof(*s->indx));
    s->spec = (float *)calloc((size_t)s->nsps, sizeof(*s->spec));
    s->mag2 = (float *)calloc((size_t)(s->nsps / 2 + 1),
        sizeof(*s->mag2));
    if (s->plan == NULL || s->s1 == NULL || s->s1a == NULL ||
        s->s1w == NULL ||
        s->ccf2 == NULL || s->ccf2_avg == NULL ||
        s->s1avg == NULL || s->xdt2 == NULL || s->indx == NULL ||
        s->spec == NULL || s->mag2 == NULL)
        return -1;
    return 0;
}

void wsjtx_q65sync_symspec(wsjtx_q65sync_t *s, const int16_t *iwave,
    int iseq, int lnewdat)
{
    float fac = 1.0f / 32767.0f;
    int j, i, b;
    float *plane;

    /* Upstream folds this into the shared count on the first
     * column; later reads observe zero. */
    if (s->nsmo <= 1)
        s->nsmo = 0;
    for (j = 0; j < s->jz; j += 2) {
        int i1 = j * s->istep;

        for (i = 0; i < s->nsps; i++)
            s->spec[i] = fac * (float)iwave[i1 + i];
        wsjtx_fft_forward_mag2(s->plan, s->spec, s->mag2);
        for (b = 1; b <= s->iz; b++)
            s->s1[(size_t)j * (size_t)s->iz + (b - 1)] = s->mag2[b];
        for (i = 0; i < s->nsmo; i++)
            wsjtx_jt65demod_smo121(s->s1 + (size_t)j * (size_t)s->iz,
                s->iz);
        if (j >= 2) {
            for (b = 0; b < s->iz; b++)
                s->s1[(size_t)(j - 1) * (size_t)s->iz + b] = 0.5f *
                    (s->s1[(size_t)(j - 2) * (size_t)s->iz + b] +
                    s->s1[(size_t)j * (size_t)s->iz + b]);
        }
    }
    if (lnewdat) {
        float u;
        int ntc;

        s->navg[iseq]++;
        ntc = s->navg[iseq] < 4 ? s->navg[iseq] : 4;
        u = 1.0f / (float)ntc;
        plane = s->s1a +
            (size_t)iseq * (size_t)s->iz * (size_t)s->jz;
        for (b = 0; b < s->iz * s->jz; b++)
            plane[b] = u * s->s1[b] + (1.0f - u) * plane[b];
    }
}

void wsjtx_q65sync_clravg(wsjtx_q65sync_t *s, int iseq)
{
    memset(s->s1a + (size_t)iseq * (size_t)s->iz * (size_t)s->jz, 0,
        (size_t)s->iz * (size_t)s->jz * sizeof(*s->s1a));
    s->navg[iseq] = 0;
}

void wsjtx_q65sync_set_emedelay(wsjtx_q65sync_t *s,
    float emedelay)
{
    s->lag2 = (int)(1.0f / s->dtstep + 0.9999f);
    if (s->nsps >= 3600 && emedelay > 0.0f)
        s->lag2 = (int)(5.5f / s->dtstep + 0.9999f);
}

void wsjtx_q65sync_indexx(const float *arr, int n, int *indx)
{
    int i, indxt, ir, itemp, j, jstack, k, l;
    int istack[50];
    float a;

    for (j = 1; j <= n; j++)
        indx[j - 1] = j;
    jstack = 0;
    l = 1;
    ir = n;
    for (;;) {
        if (ir - l < 7) {
            for (j = l + 1; j <= ir; j++) {
                indxt = indx[j - 1];
                a = arr[indxt - 1];
                i = j - 1;
                /* Upstream exits on .le.; only the negated
                 * form matches its NaN ordering. */
                while (i >= 1 && !(arr[indx[i - 1] - 1] <= a)) {
                    indx[i] = indx[i - 1];
                    i--;
                }
                indx[i] = indxt;
            }
            if (jstack == 0)
                break;
            ir = istack[jstack - 1];
            l = istack[jstack - 2];
            jstack -= 2;
        } else {
            k = (l + ir) / 2;
            itemp = indx[k - 1];
            indx[k - 1] = indx[l];
            indx[l] = itemp;
            if (arr[indx[l] - 1] > arr[indx[ir - 1] - 1]) {
                itemp = indx[l];
                indx[l] = indx[ir - 1];
                indx[ir - 1] = itemp;
            }
            if (arr[indx[l - 1] - 1] > arr[indx[ir - 1] - 1]) {
                itemp = indx[l - 1];
                indx[l - 1] = indx[ir - 1];
                indx[ir - 1] = itemp;
            }
            if (arr[indx[l] - 1] > arr[indx[l - 1] - 1]) {
                itemp = indx[l];
                indx[l] = indx[l - 1];
                indx[l - 1] = itemp;
            }
            i = l + 1;
            j = ir;
            indxt = indx[l - 1];
            a = arr[indxt - 1];
            for (;;) {
                do {
                    i++;
                } while (arr[indx[i - 1] - 1] < a);
                do {
                    j--;
                } while (arr[indx[j - 1] - 1] > a);
                if (j < i)
                    break;
                itemp = indx[i - 1];
                indx[i - 1] = indx[j - 1];
                indx[j - 1] = itemp;
            }
            indx[l - 1] = indx[j - 1];
            indx[j - 1] = indxt;
            jstack += 2;
            if (jstack > 50)
                break;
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
    }
    for (i = 0; i < n; i++)
        indx[i]--;
}

void wsjtx_q65sync_search(wsjtx_q65sync_t *s, int nfqso, int ntol,
    int nfa, int nfb, int max_drift, int iavg, int iseq)
{
    const float *base;
    float *out;
    float ftol = (float)ntol;
    int ia, ib, i, j, k, lag, idrift, kk;
    int jzz, ibest, lagbest, lagpk, idrift_best, idrift_max;
    float ccfbest, ccfmax, ave, base_q, rms;
    wsjtx_q65sync_cand_t tmp[WSJTX_Q65SYNC_MAXCAND];

    s->i0 = (int)roundf((float)nfqso / s->df);
    base = s->s1;
    out = s->ccf2;
    if (iavg != 0) {
        base = s->s1a +
            (size_t)iseq * (size_t)s->iz * (size_t)s->jz;
        out = s->ccf2_avg;
    }

    ia = (int)((float)(nfa > 100 ? nfa : 100) / s->df);
    ib = (int)((float)(nfb < 4900 ? nfb : 4900) / s->df);
    if (max_drift != 0) {
        int lo = (int)roundf(100.0f / s->df);
        int hi = (int)roundf(4900.0f / s->df);
        int blo = (int)roundf((float)(nfqso - ntol) / s->df);
        int bhi = (int)roundf((float)(nfqso + ntol) / s->df);

        ia = lo > blo ? lo : blo;
        ib = hi < bhi ? hi : bhi;
    }
    if (ia >= ib)
        ia = (int)((float)ib - (float)ntol / s->df);

    for (i = ia; i <= ib; i++) {
        float sum = 0.0f;

        for (j = 0; j < s->jz; j++)
            sum += base[(size_t)j * (size_t)s->iz + (i - 1)];
        s->s1avg[i - 1] = sum;
    }

    ccfbest = 0.0f;
    ibest = 0;
    lagpk = 0;
    lagbest = 0;
    idrift_max = 0;
    idrift_best = 0;
    for (i = ia; i <= ib; i++) {
        ccfmax = 0.0f;
        for (lag = s->lag1; lag <= s->lag2; lag++) {
            for (idrift = -max_drift; idrift <= max_drift;
                idrift++) {
                float ccft = 0.0f;

                for (kk = 0; kk < WSJTX_Q65SYNC_NSYNC; kk++) {
                    int kk1 = isync[kk];
                    int ii = i + (int)roundf((float)(idrift *
                        (kk1 - 43)) / 85.0f);
                    int nn, jj;

                    if (ii < 1 || ii > s->iz)
                        continue;
                    nn = WSJTX_Q65SYNC_NSTEP * (kk1 - 1) + 1;
                    jj = nn + lag + s->j0;
                    if (jj < 1 || jj > s->jz)
                        continue;
                    ccft += base[(size_t)(jj - 1) * (size_t)s->iz +
                        (ii - 1)];
                }
                ccft -= (22.0f / (float)s->jz) * s->s1avg[i - 1];
                if (ccft > ccfmax) {
                    ccfmax = ccft;
                    lagpk = lag;
                    idrift_max = idrift;
                }
            }
        }
        out[i - 1] = ccfmax;
        s->xdt2[i - 1] = (float)lagpk * s->dtstep;
        if (ccfmax > ccfbest &&
            fabsf((float)i * s->df - (float)nfqso) <= ftol) {
            /* Upstream also stores an uninitialized snr here;
             * the value is never read. */
            ccfbest = ccfmax;
            ibest = i;
            lagbest = lagpk;
            idrift_best = idrift_max;
        }
    }

    s->ipk = ibest - s->i0;
    s->jpk = lagbest;
    s->f0 = (float)nfqso + (float)s->ipk * s->df;
    s->xdt = (float)s->jpk * s->dtstep;
    s->drift = s->df * (float)idrift_best;
    for (i = 0; i < ia; i++)
        out[i] = 0.0f;
    for (i = ib - 1; i < s->iz; i++)
        out[i] = 0.0f;

    jzz = ib - ia + 1;
    wsjtx_q65sync_indexx(out + ia - 1, jzz, s->indx);
    ave = wsjtx_jt65sync_pctile(out + ia - 1, jzz, 50);
    base_q = wsjtx_jt65sync_pctile(out + ia - 1, jzz, 84);
    rms = base_q - ave;
    s->ncand = 0;
    for (j = 1; j <= WSJTX_Q65SYNC_MAXCAND; j++) {
        float biggest, snr, f;
        int i3, i4;

        k = jzz - j + 1;
        if (k < 1 || k > s->iz)
            continue;
        i = s->indx[k - 1] + ia;
        f = (float)i * s->df;
        i3 = i - s->mode_q65 < 1 ? 1 : i - s->mode_q65;
        i4 = i + s->mode_q65 > s->iz ? s->iz : i + s->mode_q65;
        biggest = out[i3 - 1];
        for (kk = i3; kk <= i4; kk++) {
            if (out[kk - 1] > biggest)
                biggest = out[kk - 1];
        }
        if (out[i - 1] != biggest)
            continue;
        snr = (out[i - 1] - ave) / rms;
        if (snr < 6.0f)
            break;
        s->cands[s->ncand].snr = snr;
        s->cands[s->ncand].xdt = s->xdt2[i - 1];
        s->cands[s->ncand].freq = f;
        s->ncand++;
        if (s->ncand >= WSJTX_Q65SYNC_MAXCAND)
            break;
    }

    for (i = 0; i < s->ncand; i++)
        tmp[i] = s->cands[i];
    memset(s->cands, 0, sizeof(s->cands));
    {
        float freqs[WSJTX_Q65SYNC_MAXCAND];
        int order[WSJTX_Q65SYNC_MAXCAND];

        for (i = 0; i < s->ncand; i++)
            freqs[i] = tmp[i].freq;
        wsjtx_q65sync_indexx(freqs, s->ncand, order);
        for (i = 0; i < s->ncand; i++)
            s->cands[i] = tmp[order[i]];
    }
}

void wsjtx_q65sync_curve(float *ccf, int ia, int ib, float *rms)
{
    int ic = (ib - ia) / 8;
    int nsum = 2 * (ic + 1);
    float base, sq = 0.0f;
    int i;

    base = 0.0f;
    for (i = ia; i <= ia + ic; i++)
        base += ccf[i];
    for (i = ib - ic; i <= ib; i++)
        base += ccf[i];
    base /= (float)nsum;
    for (i = ia; i <= ib; i++)
        ccf[i] -= base;
    for (i = ia; i <= ia + ic; i++)
        sq += ccf[i] * ccf[i];
    for (i = ib - ic; i <= ib; i++)
        sq += ccf[i] * ccf[i];
    *rms = 0.0f;
    if (nsum > 0)
        *rms = sqrtf(sq / (float)nsum);
    if (*rms > 0.0f) {
        for (i = ia; i <= ib; i++)
            ccf[i] /= *rms;
    }
}

float wsjtx_q65sync_snr1(wsjtx_q65sync_t *s)
{
    float rms, smax;
    int i;

    wsjtx_q65sync_curve(s->ccf2, 0, s->iz - 1, &rms);
    smax = s->ccf2[0];
    for (i = 1; i < s->iz; i++) {
        if (s->ccf2[i] > smax)
            smax = s->ccf2[i];
    }
    if (rms > 0.0f)
        return smax / rms;
    return 0.0f;
}

float wsjtx_q65sync_width(const float *ccf1, int ia, float df)
{
    float smax = ccf1[0];
    int i, i1 = -9999, i2 = -9999;
    int n = 2 * ia + 1;

    for (i = 1; i < n; i++) {
        if (ccf1[i] > smax)
            smax = ccf1[i];
    }
    for (i = -ia; i <= ia; i++) {
        if (i1 == -9999 && ccf1[i + ia] >= 0.5f * smax)
            i1 = i;
        if (i2 == -9999 && ccf1[-i + ia] >= 0.5f * smax)
            i2 = -i;
    }
    return df * (float)(i2 - i1);
}

int wsjtx_q65sync_iz(const wsjtx_q65sync_t *s)
{
    return s->iz;
}

int wsjtx_q65sync_jz(const wsjtx_q65sync_t *s)
{
    return s->jz;
}

int wsjtx_q65sync_nsps(const wsjtx_q65sync_t *s)
{
    return s->nsps;
}

int wsjtx_q65sync_mode(const wsjtx_q65sync_t *s)
{
    return s->mode_q65;
}

int wsjtx_q65sync_istep(const wsjtx_q65sync_t *s)
{
    return s->istep;
}

int wsjtx_q65sync_j0(const wsjtx_q65sync_t *s)
{
    return s->j0;
}

int wsjtx_q65sync_lag1(const wsjtx_q65sync_t *s)
{
    return s->lag1;
}

int wsjtx_q65sync_lag2(const wsjtx_q65sync_t *s)
{
    return s->lag2;
}

int wsjtx_q65sync_nsmo(const wsjtx_q65sync_t *s)
{
    return s->nsmo;
}

float wsjtx_q65sync_df(const wsjtx_q65sync_t *s)
{
    return s->df;
}

float wsjtx_q65sync_dtstep(const wsjtx_q65sync_t *s)
{
    return s->dtstep;
}

int wsjtx_q65sync_i0(const wsjtx_q65sync_t *s)
{
    return s->i0;
}

int wsjtx_q65sync_navg(const wsjtx_q65sync_t *s, int iseq)
{
    return s->navg[iseq];
}

float wsjtx_q65sync_s1(const wsjtx_q65sync_t *s, int j, int i)
{
    return s->s1[(size_t)j * (size_t)s->iz + (size_t)i];
}

float wsjtx_q65sync_s1a(const wsjtx_q65sync_t *s, int iseq, int j,
    int i)
{
    return s->s1a[((size_t)iseq * (size_t)s->jz + (size_t)j) *
        (size_t)s->iz + (size_t)i];
}

void wsjtx_q65sync_drift_comp(wsjtx_q65sync_t *s, int iavg,
    int iseq, float drift)
{
    const float *plane = s->s1;
    int j, i;

    if (iavg != 0)
        plane = s->s1a +
            (size_t)iseq * (size_t)s->iz * (size_t)s->jz;
    memcpy(s->s1w, plane,
        (size_t)s->iz * (size_t)s->jz * sizeof(*s->s1w));
    for (j = 0; j < s->jz; j++) {
        int shift = (int)roundf(drift * (float)(j + 1) /
            ((float)s->jz * s->df));

        for (i = 0; i < s->iz; i++) {
            int mm = i + 1 + shift;

            if (mm >= 1 && mm <= s->iz)
                s->s1w[(size_t)j * (size_t)s->iz + (size_t)i] =
                    plane[(size_t)j * (size_t)s->iz +
                    (size_t)(mm - 1)];
        }
    }
}

float wsjtx_q65sync_s1w(const wsjtx_q65sync_t *s, int j, int i)
{
    return s->s1w[(size_t)j * (size_t)s->iz + (size_t)i];
}

const float *wsjtx_q65sync_ccf2(const wsjtx_q65sync_t *s)
{
    return s->ccf2;
}

const float *wsjtx_q65sync_ccf2_avg(const wsjtx_q65sync_t *s)
{
    return s->ccf2_avg;
}

int wsjtx_q65sync_ipk(const wsjtx_q65sync_t *s)
{
    return s->ipk;
}

int wsjtx_q65sync_jpk(const wsjtx_q65sync_t *s)
{
    return s->jpk;
}

float wsjtx_q65sync_f0(const wsjtx_q65sync_t *s)
{
    return s->f0;
}

float wsjtx_q65sync_xdt(const wsjtx_q65sync_t *s)
{
    return s->xdt;
}

float wsjtx_q65sync_drift(const wsjtx_q65sync_t *s)
{
    return s->drift;
}

int wsjtx_q65sync_ncand(const wsjtx_q65sync_t *s)
{
    return s->ncand;
}

const wsjtx_q65sync_cand_t *wsjtx_q65sync_cands(
    const wsjtx_q65sync_t *s)
{
    return s->cands;
}
