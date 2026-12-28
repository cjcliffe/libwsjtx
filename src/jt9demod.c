/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9demod.h>
#include <wsjtx/jt9sync.h>

/* Demod front end ported from WSJT-X lib/downsam9.f90,
 * peakdt9.f90, afc9.f90, fchisq.f90, twkfreq.f90,
 * getlags.f90, symspec2.f90, chkss2.f90, softsym.f90,
 * and jt9sync.f90 (wsjtx 967c85a). */

/* Sync symbol flags and one-based sync locs. */
static const int jt9_isync[WSJTX_JT9_NSYM] = {
    1, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 1,
    0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 1
};
static const int jt9_ii[WSJTX_JT9SYNC_NSYNC] = {
    1, 2, 5, 10, 16, 23, 33, 35, 51, 52, 55, 60, 66, 73, 83, 85
};

struct wsjtx_jt9demod {
    wsjtx_fft_t *plan_big;
    wsjtx_fft_cc_t *plan_small;
    float *x1;
    wsjtx_complex_f *c1;
    float s[5000];
    float fca[3];
    wsjtx_complex_f *c4;
    wsjtx_complex_f *c2tmp;
};

wsjtx_jt9demod_t *wsjtx_jt9demod_alloc(void)
{
    wsjtx_jt9demod_t *d =
        (wsjtx_jt9demod_t *)malloc(sizeof(*d));

    if (d == NULL)
        return NULL;
    d->plan_big = NULL;
    d->plan_small = NULL;
    d->x1 = NULL;
    d->c1 = NULL;
    d->c4 = NULL;
    d->c2tmp = NULL;
    d->plan_big = wsjtx_fft_alloc(WSJTX_JT9DEMOD_NFFT1);
    d->plan_small = wsjtx_fft_cc_alloc(WSJTX_JT9DEMOD_NFFT2);
    d->x1 = (float *)malloc(
        (size_t)WSJTX_JT9DEMOD_NFFT1 * sizeof(float));
    d->c1 = (wsjtx_complex_f *)malloc(
        ((size_t)WSJTX_JT9DEMOD_NFFT1 / 2 + 1) * sizeof(*d->c1));
    d->c4 = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_JT9DEMOD_NZ3 * sizeof(*d->c4));
    d->c2tmp = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_JT9DEMOD_NFFT2 * sizeof(*d->c2tmp));
    if (d->plan_big == NULL || d->plan_small == NULL ||
        d->x1 == NULL || d->c1 == NULL || d->c4 == NULL ||
        d->c2tmp == NULL) {
        wsjtx_jt9demod_free(d);
        return NULL;
    }
    d->fca[0] = 99.0f;
    d->fca[1] = 99.0f;
    d->fca[2] = 99.0f;
    return d;
}

void wsjtx_jt9demod_free(wsjtx_jt9demod_t *d)
{
    if (d == NULL)
        return;
    wsjtx_fft_free(d->plan_big);
    wsjtx_fft_cc_free(d->plan_small);
    free(d->x1);
    free(d->c1);
    free(d->c4);
    free(d->c2tmp);
    free(d);
}

void wsjtx_jt9demod_downsam(wsjtx_jt9demod_t *d,
    const int16_t *id2, int npts8, int nsps8, int *newdat,
    int nspsd, float fpk, wsjtx_complex_f *c2)
{
    float df1 = 12000.0f / WSJTX_JT9DEMOD_NFFT1;
    int npts = 8 * npts8;
    int nh2 = WSJTX_JT9DEMOD_NFFT2 / 2;
    int nf = (int)roundf(fpk);
    int i0 = (int)(fpk / df1);
    int nw = 100;
    int ia = nf - nw < 1 ? 1 : nf - nw;
    int ib = nf + nw > 5000 ? 5000 : nf + nw;
    float avenoise, fac;
    int i, j;

    (void)nsps8;
    (void)nspsd;
    if (npts > WSJTX_JT9DEMOD_NFFT1)
        npts = WSJTX_JT9DEMOD_NFFT1;
    if (*newdat != 0) {
        int nadd = (int)(1.0f / df1);

        for (i = 0; i < npts; i++)
            d->x1[i] = (float)id2[i];
        for (i = npts; i < WSJTX_JT9DEMOD_NFFT1; i++)
            d->x1[i] = 0.0f;
        wsjtx_fft_forward(d->plan_big, d->x1, d->c1);
        for (i = 1; i <= 5000; i++) {
            int n;

            j = (int)((i - 1) / df1);
            d->s[i - 1] = 0.0f;
            for (n = 1; n <= nadd; n++) {
                j++;
                d->s[i - 1] += wsjtx_cabs2(d->c1[j]);
            }
        }
        *newdat = 0;
    }
    avenoise = wsjtx_jt65sync_pctile(d->s + ia - 1, ib - ia + 1, 40);
    fac = sqrtf(1.0f / avenoise);
    for (i = 0; i < WSJTX_JT9DEMOD_NFFT2; i++) {
        j = i0 + i;
        if (i > nh2)
            j -= WSJTX_JT9DEMOD_NFFT2;
        c2[i] = wsjtx_cscale(d->c1[j], fac);
    }
    wsjtx_fft_cc_backward(d->plan_small, c2, d->c2tmp);
    for (i = 0; i < WSJTX_JT9DEMOD_NFFT2; i++)
        c2[i] = d->c2tmp[i];
}

int wsjtx_jt9demod_getlags(int nsps8, int *lag0, int *lag1,
    int *lag2)
{
    switch (nsps8) {
    case 864:
        *lag1 = 39;
        *lag2 = 291;
        *lag0 = 123;
        break;
    case 1920:
        *lag1 = 70;
        *lag2 = 184;
        *lag0 = 108;
        break;
    case 5120:
        *lag1 = 84;
        *lag2 = 129;
        *lag0 = 99;
        break;
    case 10368:
        *lag1 = 91;
        *lag2 = 112;
        *lag0 = 98;
        break;
    case 31500:
        *lag1 = 93;
        *lag2 = 102;
        *lag0 = 96;
        break;
    default:
        return -1;
    }
    return 0;
}

int wsjtx_jt9demod_peakdt(const wsjtx_complex_f *c2, int nsps8,
    int nspsd, wsjtx_complex_f *c3, float *xdt)
{
    float p[3301];
    int lag0, lag1, lag2;
    float tsymbol, dtlag, smax = 0.0f;
    int i0 = 5 * nspsd;
    int lagpk = 0;
    int lag, i, j;

    if (wsjtx_jt9demod_getlags(nsps8, &lag0, &lag1, &lag2) != 0)
        return -1;
    for (i = 0; i < 3301; i++)
        p[i] = 0.0f;
    for (i = 0; i < WSJTX_JT9DEMOD_NZ2; i++) {
        wsjtx_complex_f z = { 0.0f, 0.0f };
        int lo = i - (nspsd - 1) < 0 ? 0 : i - (nspsd - 1);

        for (j = lo; j <= i; j++)
            z = wsjtx_cadd(z, c2[j]);
        z = wsjtx_cscale(z, 1.0e-3f);
        p[i0 + i] = wsjtx_cabs2(z);
    }
    tsymbol = nsps8 / 1500.0f;
    dtlag = tsymbol / nspsd;
    for (lag = lag1; lag <= lag2; lag++) {
        float sum0 = 0.0f, sum1 = 0.0f, ss;

        j = -nspsd;
        for (i = 1; i <= WSJTX_JT9_NSYM; i++) {
            j += nspsd;
            if (jt9_isync[i - 1] == 1)
                sum1 += p[j + lag];
            else
                sum0 += p[j + lag];
        }
        ss = (sum1 / 16.0f) / (sum0 / 69.0f) - 1.0f;
        *xdt = (lag - lag0) * dtlag;
        if (ss > smax) {
            smax = ss;
            lagpk = lag;
        }
    }
    *xdt = (lagpk - lag0) * dtlag;
    for (i = 0; i < WSJTX_JT9DEMOD_NZ3; i++) {
        j = i + lagpk - i0 - nspsd + 1;
        if (j >= 0 && j < WSJTX_JT9DEMOD_NZ2) {
            c3[i] = c2[j];
        } else {
            c3[i].re = 0.0f;
            c3[i].im = 0.0f;
        }
    }
    return 0;
}

void wsjtx_jt9demod_twkfreq(const wsjtx_complex_f *c3,
    wsjtx_complex_f *c4, int npts, float fsample,
    const float *a)
{
    wsjtx_complex_f w = { 1.0f, 0.0f };
    float x0 = 0.5f * (npts + 1);
    float s = 2.0f / npts;
    int i;

    for (i = 1; i <= npts; i++) {
        float x = s * (i - x0);
        float p2 = 1.5f * x * x - 0.5f;
        float dphi = (a[0] + x * a[1] + p2 * a[2]) *
            (6.283185307f / fsample);
        wsjtx_complex_f wstep = { cosf(dphi), sinf(dphi) };

        w = wsjtx_cmul(w, wstep);
        c4[i - 1] = wsjtx_cmul(w, c3[i - 1]);
    }
}

float wsjtx_jt9demod_fchisq(wsjtx_jt9demod_t *d,
    const wsjtx_complex_f *c3, int npts, float fsample,
    const float *a)
{
    float sum1 = 0.0f, sum0 = 0.0f;
    int nspsd = 16;
    int k = -1;
    int i, j;

    if (a[0] != d->fca[0] || a[1] != d->fca[1] ||
        a[2] != d->fca[2]) {
        d->fca[0] = a[0];
        d->fca[1] = a[1];
        d->fca[2] = a[2];
        wsjtx_jt9demod_twkfreq(c3, d->c4, npts, fsample, a);
    }
    for (i = 1; i <= WSJTX_JT9_NSYM; i++) {
        wsjtx_complex_f z = { 0.0f, 0.0f };
        float pp;

        for (j = 1; j <= nspsd; j++) {
            k++;
            z = wsjtx_cadd(z, d->c4[k]);
        }
        pp = wsjtx_cabs2(z);
        if (jt9_isync[i - 1] == 1)
            sum1 += pp;
        else
            sum0 += pp;
    }
    (void)sum0;
    return -(sum1 / 10000.0f);
}

/* Integer-sample shift. Positive n shifts toward lower
 * indices and zero-fills the top; negative n rotates with
 * wraparound, matching the upstream section bounds. */
static void jt9_shft(const wsjtx_complex_f *c3a, int n,
    wsjtx_complex_f *c3, int npts)
{
    int i;

    if (n > 0) {
        if (n > npts)
            n = npts;
        for (i = 0; i < npts - n; i++)
            c3[i] = c3a[i + n];
        for (i = npts - n; i < npts; i++) {
            c3[i].re = 0.0f;
            c3[i].im = 0.0f;
        }
    } else if (n < 0) {
        for (i = 0; i < npts; i++) {
            int j = (i + n) % npts;

            if (j < 0)
                j += npts;
            c3[i] = c3a[j];
        }
    } else {
        for (i = 0; i < npts; i++)
            c3[i] = c3a[i];
    }
}

void wsjtx_jt9demod_afc(wsjtx_jt9demod_t *d, wsjtx_complex_f *c3,
    int npts, float fsample, float *a, float *syncpk)
{
    wsjtx_complex_f *c3a;
    wsjtx_complex_f *c3w;
    float deltaa[3] = { 1.736f, 1.736f, 1.0f };
    float chisqr = 0.0f, chisqr0 = 1.0e6f;
    float a3;
    int iter, j, i;

    a[0] = 0.0f;
    a[1] = 0.0f;
    a[2] = 0.0f;
    c3a = (wsjtx_complex_f *)malloc((size_t)npts * sizeof(*c3a));
    c3w = (wsjtx_complex_f *)malloc((size_t)npts * sizeof(*c3w));
    if (c3a == NULL || c3w == NULL) {
        free(c3a);
        free(c3w);
        return;
    }
    for (i = 0; i < npts; i++) {
        c3a[i] = c3[i];
        c3w[i] = c3[i];
    }
    a3 = a[2];
    for (iter = 1; iter <= 4; iter++) {
        for (j = 0; j < 3; j++) {
            float chisq1, chisq2, chisq3, fn = 0.0f, delta, tmp;

            if (a[2] != a3) {
                jt9_shft(c3a, (int)roundf(a[2]), c3w, npts);
                a3 = a[2];
            }
            chisq1 = wsjtx_jt9demod_fchisq(d, c3w, npts, fsample, a);
            delta = deltaa[j];
            for (;;) {
                a[j] += delta;
                if (a[2] != a3) {
                    jt9_shft(c3a, (int)roundf(a[2]), c3w, npts);
                    a3 = a[2];
                }
                chisq2 = wsjtx_jt9demod_fchisq(d, c3w, npts, fsample, a);
                if (chisq2 != chisq1)
                    break;
            }
            if (chisq2 > chisq1) {
                delta = -delta;
                a[j] += delta;
                tmp = chisq1;
                chisq1 = chisq2;
                chisq2 = tmp;
            }
            for (;;) {
                fn += 1.0f;
                a[j] += delta;
                if (a[2] != a3) {
                    jt9_shft(c3a, (int)roundf(a[2]), c3w, npts);
                    a3 = a[2];
                }
                chisq3 = wsjtx_jt9demod_fchisq(d, c3w, npts, fsample, a);
                if (chisq3 >= chisq2)
                    break;
                chisq1 = chisq2;
                chisq2 = chisq3;
            }
            delta = delta * (1.0f / (1.0f + (chisq1 - chisq2) /
                (chisq3 - chisq2)) + 0.5f);
            a[j] -= delta;
            if (j < 2)
                deltaa[j] = deltaa[j] * fn / 3.0f;
        }
        if (a[2] != a3) {
            jt9_shft(c3a, (int)roundf(a[2]), c3w, npts);
            a3 = a[2];
        }
        chisqr = wsjtx_jt9demod_fchisq(d, c3w, npts, fsample, a);
        if (chisqr / chisqr0 > 0.99f)
            break;
        chisqr0 = chisqr;
    }
    *syncpk = -chisqr;
    for (i = 0; i < npts; i++)
        c3[i] = c3w[i];
    free(c3a);
    free(c3w);
}

void wsjtx_jt9demod_symspec(wsjtx_complex_f *c5, int nz3,
    int nsps8, int nspsd, float fsample, float freq,
    float drift, float *snrdb, float *schk, int8_t *scr)
{
    float aa[3];
    float ss2[9][85];
    float ss3[8][69];
    float ave, sig, ss, smax, t, s1;
    int m0 = 3;
    int i, j, k, m, n;

    aa[0] = -1500.0f / nsps8;
    aa[1] = 0.0f;
    aa[2] = 0.0f;
    for (i = 0; i <= 8; i++) {
        if (i >= 1)
            wsjtx_jt9demod_twkfreq(c5, c5, nz3, fsample, aa);
        m = 0;
        k = -1;
        for (j = 1; j <= WSJTX_JT9_NSYM; j++) {
            wsjtx_complex_f z = { 0.0f, 0.0f };

            for (n = 1; n <= nspsd; n++) {
                k++;
                z = wsjtx_cadd(z, c5[k]);
            }
            ss2[i][j - 1] = wsjtx_cabs2(z);
            if (i >= 1 && jt9_isync[j - 1] == 0) {
                m++;
                ss3[i - 1][m - 1] = ss2[i][j - 1];
            }
        }
    }
    ave = 0.0f;
    for (i = 0; i <= 8; i++) {
        for (j = 0; j < WSJTX_JT9_NSYM; j++)
            ave += ss2[i][j];
    }
    ave /= 9.0f * 85.0f;
    if (freq + drift == -999999.0f)
        ave = 0.0f;
    s1 = 0.0f;
    for (i = 0; i < WSJTX_JT9SYNC_NSYNC; i++) {
        j = jt9_ii[i];
        if (j <= WSJTX_JT9_NSYM)
            s1 += ss2[0][j - 1] / ave - 1.0f;
    }
    *schk = s1 / 16.0f;
    ss = 0.0f;
    sig = 0.0f;
    for (j = 0; j < WSJTX_JT9_NDATA; j++) {
        smax = 0.0f;
        for (i = 0; i < 8; i++) {
            if (ss3[i][j] > smax)
                smax = ss3[i][j];
            ss += ss3[i][j];
        }
        sig += smax;
        ss -= smax;
    }
    ave = ss / (69.0f * 7.0f);
    (void)wsjtx_jt65sync_pctile(&ss2[0][0], 9 * 85, 35);
    for (j = 0; j < WSJTX_JT9_NDATA; j++) {
        for (i = 0; i < 8; i++)
            ss3[i][j] /= ave;
    }
    sig /= 69.0f;
    t = sig - 1.0f < 1.0f ? 1.0f : sig - 1.0f;
    *snrdb = wsjtx_jt65sync_db(t) - 61.3f;
    k = 0;
    for (j = 0; j < WSJTX_JT9_NDATA; j++) {
        for (m = m0 - 1; m >= 0; m--) {
            float r1, r0;
            int i4;

            if (m == 2) {
                r1 = ss3[4][j];
                if (ss3[5][j] > r1)
                    r1 = ss3[5][j];
                if (ss3[6][j] > r1)
                    r1 = ss3[6][j];
                if (ss3[7][j] > r1)
                    r1 = ss3[7][j];
                r0 = ss3[0][j];
                if (ss3[1][j] > r0)
                    r0 = ss3[1][j];
                if (ss3[2][j] > r0)
                    r0 = ss3[2][j];
                if (ss3[3][j] > r0)
                    r0 = ss3[3][j];
            } else if (m == 1) {
                r1 = ss3[2][j];
                if (ss3[3][j] > r1)
                    r1 = ss3[3][j];
                if (ss3[4][j] > r1)
                    r1 = ss3[4][j];
                if (ss3[5][j] > r1)
                    r1 = ss3[5][j];
                r0 = ss3[0][j];
                if (ss3[1][j] > r0)
                    r0 = ss3[1][j];
                if (ss3[6][j] > r0)
                    r0 = ss3[6][j];
                if (ss3[7][j] > r0)
                    r0 = ss3[7][j];
            } else {
                r1 = ss3[1][j];
                if (ss3[2][j] > r1)
                    r1 = ss3[2][j];
                if (ss3[4][j] > r1)
                    r1 = ss3[4][j];
                if (ss3[7][j] > r1)
                    r1 = ss3[7][j];
                r0 = ss3[0][j];
                if (ss3[3][j] > r0)
                    r0 = ss3[3][j];
                if (ss3[5][j] > r0)
                    r0 = ss3[5][j];
                if (ss3[6][j] > r0)
                    r0 = ss3[6][j];
            }
            i4 = (int)roundf(10.0f * (r1 - r0));
            if (i4 < -127)
                i4 = -127;
            if (i4 > 127)
                i4 = 127;
            scr[k] = (int8_t)i4;
            k++;
        }
    }
}

int wsjtx_jt9demod_softsym(wsjtx_jt9demod_t *d,
    const int16_t *id2, int npts8, int nsps8, int *newdat,
    float fpk, float *syncpk, float *snrdb, float *xdt,
    float *freq, float *drift, float *a3, float *schk,
    int8_t *sym)
{
    wsjtx_complex_f c2[WSJTX_JT9DEMOD_NZ2];
    wsjtx_complex_f c3[WSJTX_JT9DEMOD_NZ3];
    wsjtx_complex_f c5[WSJTX_JT9DEMOD_NZ3];
    int8_t scr[WSJTX_JT9_NSOFT];
    int nspsd = 16;
    int ndown = nsps8 / nspsd;
    float fsample = 1500.0f / ndown;
    float a[3] = { 0.0f, 0.0f, 0.0f };

    wsjtx_jt9demod_downsam(d, id2, npts8, nsps8, newdat, nspsd,
        fpk, c2);
    if (wsjtx_jt9demod_peakdt(c2, nsps8, nspsd, c3, xdt) != 0)
        return -1;
    wsjtx_jt9demod_afc(d, c3, WSJTX_JT9DEMOD_NZ3, fsample, a,
        syncpk);
    *freq = fpk - a[0];
    *drift = -2.0f * a[1];
    *a3 = a[2];
    a[2] = 0.0f;
    wsjtx_jt9demod_twkfreq(c3, c5, WSJTX_JT9DEMOD_NZ3, fsample,
        a);
    wsjtx_jt9demod_symspec(c5, WSJTX_JT9DEMOD_NZ3, nsps8,
        nspsd, fsample, *freq, *drift, snrdb, schk, scr);
    wsjtx_jt9code_interleave9(scr, 0, sym);
    return 0;
}
