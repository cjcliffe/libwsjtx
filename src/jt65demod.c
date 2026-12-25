/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65demod.h>
#include <wsjtx/jt65sync.h>

/* Sync pattern from ccf2. */
static const int ccf2_npr[126] = {
    1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0,
    0, 1, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 1,
    0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1,
    0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1,
    0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1,
    1, 1, 1, 1, 1, 1
};

/* Decimation filter taps from fil6521. The upstream table carries
 * seven unread garbage words past these. */
static const float fil6521_taps[21] = {
    -0.011958606980f, -0.013888627387f, -0.015601306443f,
    -0.010602249570f, 0.003804023436f, 0.028320058273f,
    0.060903935217f, 0.096841904411f, 0.129639871228f,
    0.152644580853f, 0.160917511283f, 0.152644580853f,
    0.129639871228f, 0.096841904411f, 0.060903935217f,
    0.028320058273f, 0.003804023436f, -0.010602249570f,
    -0.015601306443f, -0.013888627387f, -0.011958606980f
};

void wsjtx_jt65demod_smo121(float *x, int nz)
{
    float x0 = x[0];
    int i;

    for (i = 1; i < nz - 1; i++) {
        float x1 = x[i];

        x[i] = 0.5f * x[i] + 0.25f * (x0 + x[i + 1]);
        x0 = x1;
    }
}

void wsjtx_jt65demod_twkfreq(wsjtx_complex_f *cx, int n5, const float *a)
{
    wsjtx_complex_f w = { 1.0f, 0.0f };
    wsjtx_complex_f wstep = { 1.0f, 0.0f };
    float x0 = 0.5f * (n5 + 1);
    float s = 2.0f / n5;
    int i;

    for (i = 1; i <= n5; i++) {
        float x = s * (i - x0);

        if (i % 100 == 1) {
            float p2 = 1.5f * x * x - 0.5f;
            float dphi = (a[0] + x * a[1] + p2 * a[2]) *
                (6.283185307f / 1378.125f);

            wstep.re = cosf(dphi);
            wstep.im = sinf(dphi);
        }
        w = wsjtx_cmul(w, wstep);
        cx[i - 1] = wsjtx_cmul(w, cx[i - 1]);
    }
}

void wsjtx_jt65demod_ccf2(const float *ss, int nz, int nflip,
    float *ccfbest, float *xlagpk)
{
    /* Zeroed: upstream leaves edge cells uninitialized. */
    float ccf[2 * WSJTX_JT65DEMOD_LAGMAX + 1] = { 0.0f };
    float best = 0.0f;
    int lagpk = WSJTX_JT65DEMOD_LAGMIN;
    int lag, i;

    *xlagpk = (float)WSJTX_JT65DEMOD_LAGMIN;
    for (lag = WSJTX_JT65DEMOD_LAGMIN; lag <= WSJTX_JT65DEMOD_LAGMAX;
        lag++) {
        float s0 = 0.0f;
        float s1 = 0.0f;

        for (i = 0; i < 126; i++) {
            int j = 16 * i + 1 + lag;

            if (j >= 1 && j <= nz - 8) {
                if (ccf2_npr[i] == 0)
                    s0 += ss[j - 1];
                else
                    s1 += ss[j - 1];
            }
        }
        ccf[lag + WSJTX_JT65DEMOD_LAGMAX] = nflip * (s1 - s0);
        if (ccf[lag + WSJTX_JT65DEMOD_LAGMAX] > best) {
            best = ccf[lag + WSJTX_JT65DEMOD_LAGMAX];
            lagpk = lag;
            *xlagpk = (float)lagpk;
        }
    }
    if (lagpk > -WSJTX_JT65DEMOD_LAGMAX &&
        lagpk < WSJTX_JT65DEMOD_LAGMAX) {
        float dx;

        wsjtx_jt65sync_peakup(ccf[lagpk - 1 + WSJTX_JT65DEMOD_LAGMAX],
            ccf[lagpk + WSJTX_JT65DEMOD_LAGMAX],
            ccf[lagpk + 1 + WSJTX_JT65DEMOD_LAGMAX], &dx);
        *xlagpk = lagpk + dx;
    }
    *ccfbest = best;
}

int wsjtx_jt65demod_fil6521(const wsjtx_complex_f *c1, int n1,
    wsjtx_complex_f *c2)
{
    int n2 = (n1 - 21 + 4) / 4;
    int i, j;

    if (n2 <= 0)
        return 0;
    for (i = 1; i <= n2; i++) {
        float re = 0.0f;
        float im = 0.0f;
        int k = 7 + 4 * i;

        for (j = -10; j <= 10; j++) {
            re += c1[j + k - 1].re * fil6521_taps[j + 10];
            im += c1[j + k - 1].im * fil6521_taps[j + 10];
        }
        c2[i - 1].re = re;
        c2[i - 1].im = im;
    }
    return n2;
}

/* Filter impulse response from filbig, one sided. */
static const float filbig_halfpulse[8] = {
    114.97547150f, 36.57879257f, -20.93789101f, 5.89886379f,
    1.59355187f, -2.49138308f, 0.60910773f, -0.04248129f
};

struct wsjtx_jt65demod {
    wsjtx_fft_t *plan_big;
    wsjtx_fft_cc_t *plan_small;
    wsjtx_fft_cc_t *plan_sym;
    wsjtx_fft_cc_t *plan_sh;
    float *rca;
    wsjtx_complex_f *ca;
    float *rfilt;
    wsjtx_complex_f *work;
    wsjtx_complex_f *csx;
    float *fss;
    double df;
};

wsjtx_jt65demod_t *wsjtx_jt65demod_alloc(void)
{
    wsjtx_jt65demod_t *d = (wsjtx_jt65demod_t *)calloc(1, sizeof(*d));
    wsjtx_complex_f *cfilt;
    float fac, base;
    int i;

    if (d == NULL)
        return NULL;
    d->plan_big = wsjtx_fft_alloc(WSJTX_JT65DEMOD_NFFT1);
    d->plan_small = wsjtx_fft_cc_alloc(WSJTX_JT65DEMOD_NFFT2);
    d->plan_sym = wsjtx_fft_cc_alloc(512);
    d->plan_sh = wsjtx_fft_cc_alloc(2048);
    d->rca = (float *)malloc(
        (size_t)WSJTX_JT65DEMOD_NFFT1 * sizeof(float));
    d->ca = (wsjtx_complex_f *)malloc(
        (size_t)(WSJTX_JT65DEMOD_NFFT1 / 2 + 1) * sizeof(*d->ca));
    d->rfilt = (float *)malloc(
        (size_t)WSJTX_JT65DEMOD_NFFT2 * sizeof(float));
    d->work = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_JT65DEMOD_NFFT2 * sizeof(*d->work));
    d->csx = (wsjtx_complex_f *)malloc(
        (size_t)90001 * sizeof(*d->csx));
    d->fss = (float *)malloc((size_t)11251 * sizeof(float));
    cfilt = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_JT65DEMOD_NFFT2 * sizeof(*cfilt));
    if (d->plan_big == NULL || d->plan_small == NULL ||
        d->plan_sym == NULL || d->plan_sh == NULL || d->rca == NULL ||
        d->ca == NULL || d->rfilt == NULL || d->work == NULL ||
        d->csx == NULL || d->fss == NULL || cfilt == NULL) {
        free(cfilt);
        wsjtx_jt65demod_free(d);
        return NULL;
    }
    for (i = 0; i < WSJTX_JT65DEMOD_NFFT2; i++) {
        cfilt[i].re = 0.0f;
        cfilt[i].im = 0.0f;
    }
    fac = 0.00625f / WSJTX_JT65DEMOD_NFFT1;
    cfilt[0].re = fac * filbig_halfpulse[0];
    for (i = 1; i < 8; i++) {
        cfilt[i].re = fac * filbig_halfpulse[i];
        cfilt[WSJTX_JT65DEMOD_NFFT2 - i].re = fac * filbig_halfpulse[i];
    }
    wsjtx_fft_cc_backward(d->plan_small, cfilt, d->work);
    free(cfilt);
    base = d->work[WSJTX_JT65DEMOD_NH2].re;
    for (i = 0; i < WSJTX_JT65DEMOD_NFFT2; i++)
        d->rfilt[i] = d->work[i].re - base;
    d->df = 12000.0 / WSJTX_JT65DEMOD_NFFT1;
    return d;
}

void wsjtx_jt65demod_free(wsjtx_jt65demod_t *d)
{
    if (d == NULL)
        return;
    wsjtx_fft_free(d->plan_big);
    wsjtx_fft_cc_free(d->plan_small);
    wsjtx_fft_cc_free(d->plan_sym);
    wsjtx_fft_cc_free(d->plan_sh);
    free(d->rca);
    free(d->ca);
    free(d->rfilt);
    free(d->work);
    free(d->csx);
    free(d->fss);
    free(d);
}

int wsjtx_jt65demod_filbig(wsjtx_jt65demod_t *d, const float *dd,
    int npts, float f0, int newdat, const float *ref,
    wsjtx_complex_f *cx, float *sq0)
{
    /* Sync bin width, matching the sync spectra by construction. */
    float dfref = 12000.0f / 8192.0f;
    float s[1000];
    int n4, nz, ib, i, j, k, n;

    if (npts < 1)
        return 0;
    if (newdat != 0) {
        nz = npts < WSJTX_JT65DEMOD_NFFT1 ? npts : WSJTX_JT65DEMOD_NFFT1;
        for (i = 0; i < nz; i++)
            d->rca[i] = dd[i];
        for (i = nz; i < WSJTX_JT65DEMOD_NFFT1; i++)
            d->rca[i] = 0.0f;
        wsjtx_fft_forward(d->plan_big, d->rca, d->ca);
        ib = 0;
        for (j = 1; j <= WSJTX_JT65SYNC_NSZ; j++) {
            int ia = ib + 1;
            float inv = 1.0f / ref[j - 1];
            float fac;

            ib = (int)floor((double)(j * dfref) / d->df + 0.5);
            fac = sqrtf(inv < 30.0f ? inv : 30.0f);
            for (k = ia; k <= ib; k++) {
                d->ca[k - 1].re *= fac;
                d->ca[k - 1].im *= -fac;
            }
        }
    }
    i = (int)floor((double)f0 / d->df + 0.5) + 1;
    for (k = 1; k <= WSJTX_JT65DEMOD_NH2; k++) {
        j = i + k - 1;
        if (j >= 1 && j <= WSJTX_JT65DEMOD_NFFT1 / 2 + 1) {
            d->work[k - 1].re = d->rfilt[k - 1] * d->ca[j - 1].re;
            d->work[k - 1].im = d->rfilt[k - 1] * d->ca[j - 1].im;
        } else {
            d->work[k - 1].re = 0.0f;
            d->work[k - 1].im = 0.0f;
        }
    }
    for (k = WSJTX_JT65DEMOD_NH2 + 1; k <= WSJTX_JT65DEMOD_NFFT2; k++) {
        j = i + k - 1 - WSJTX_JT65DEMOD_NFFT2;
        /* Upstream trusts f0 here; absurd values yield zeros. */
        if (j >= 1 && j <= WSJTX_JT65DEMOD_NFFT1 / 2 + 1) {
            d->work[k - 1].re = d->rfilt[k - 1] * d->ca[j - 1].re;
            d->work[k - 1].im = d->rfilt[k - 1] * d->ca[j - 1].im;
        } else if (j < 1 && 2 - j <= WSJTX_JT65DEMOD_NFFT1 / 2 + 1) {
            d->work[k - 1].re = d->rfilt[k - 1] * d->ca[1 - j].re;
            d->work[k - 1].im = d->rfilt[k - 1] * -d->ca[1 - j].im;
        } else {
            d->work[k - 1].re = 0.0f;
            d->work[k - 1].im = 0.0f;
        }
    }
    i = 0;
    for (j = 0; j < 1000; j++) {
        s[j] = 0.0f;
        for (n = 0; n < 77; n++) {
            s[j] += d->work[i].re * d->work[i].re +
                d->work[i].im * d->work[i].im;
            i++;
        }
    }
    *sq0 = wsjtx_jt65sync_pctile(s, 1000, 30);
    wsjtx_fft_cc_forward(d->plan_small, d->work, cx);
    n4 = npts / 8 < WSJTX_JT65DEMOD_NFFT2 ?
        npts / 8 : WSJTX_JT65DEMOD_NFFT2;
    return n4;
}

float wsjtx_jt65demod_fchisq(wsjtx_jt65demod_t *d,
    const wsjtx_complex_f *cx, int npts, float fsample, int nflip,
    const float *a, float *ccfmax, float *dtmax)
{
    float baud = 11025.0f / 4096.0f;
    int nsps = (int)(fsample / baud + 0.5f);
    int nout;
    float dtstep = 1.0f / (16 * baud);
    wsjtx_complex_f w = { 1.0f, 0.0f };
    wsjtx_complex_f wstep = { 1.0f, 0.0f };
    float x0 = 0.5f * (npts + 1);
    float s = 2.0f / npts;
    float ccf, xlagpk;
    int i, j, k;

    *ccfmax = 0.0f;
    *dtmax = 0.0f;
    if (npts < 1 || npts > 90000 || nsps < 1)
        return 0.0f;
    nout = 16 * npts / nsps;
    if (nout > 11251)
        return 0.0f;
    d->csx[0].re = 0.0f;
    d->csx[0].im = 0.0f;
    for (i = 1; i <= npts; i++) {
        float x = s * (i - x0);

        if (i % 100 == 1) {
            float p2 = 1.5f * x * x - 0.5f;
            float dphi = (a[0] + x * a[1] + p2 * a[2]) *
                (6.283185307f / fsample);

            wstep.re = cosf(dphi);
            wstep.im = sinf(dphi);
        }
        w = wsjtx_cmul(w, wstep);
        d->csx[i] = wsjtx_cadd(d->csx[i - 1],
            wsjtx_cmul(w, cx[i - 1]));
    }
    for (i = 1; i <= nout; i++) {
        j = nsps + (i - 1) * nsps / 16;
        k = j - nsps;
        d->fss[i - 1] = 0.0f;
        if (k >= 0 && j <= npts) {
            wsjtx_complex_f z =
                wsjtx_csub(d->csx[j], d->csx[k]);

            d->fss[i - 1] = 1.0e-4f * wsjtx_cabs2(z);
        }
    }
    wsjtx_jt65demod_ccf2(d->fss, nout, nflip, &ccf, &xlagpk);
    if (ccf > *ccfmax) {
        *ccfmax = ccf;
        *dtmax = xlagpk * dtstep;
    }
    return -*ccfmax;
}

void wsjtx_jt65demod_afc(wsjtx_jt65demod_t *d, const wsjtx_complex_f *cx,
    int npts, float fsample, int nflip, int mode65, float *a,
    float *ccfbest, float *dtbest)
{
    float deltaa[3];
    float a1 = 0.0f;
    float a2 = 0.0f;
    float ccfmax = 0.0f;
    float chisqr0 = 1.0e6f;
    int i2, i1, j2, j1, istep, iter, i, j;

    if (mode65 < 1)
        mode65 = 1;
    for (i = 0; i < 5; i++)
        a[i] = 0.0f;
    i2 = 8 * mode65;
    i1 = -i2;
    j2 = 8 * mode65;
    j1 = -j2;
    istep = 2 * mode65;
    for (iter = 0; iter < 2; iter++) {
        for (i = i1; i <= i2; i += istep) {
            a[0] = (float)i;
            for (j = j1; j <= j2; j += istep) {
                float ccf, dtmax;

                a[1] = (float)j;
                wsjtx_jt65demod_fchisq(d, cx, npts, fsample, nflip, a,
                    &ccf, &dtmax);
                if (ccf > ccfmax) {
                    a1 = a[0];
                    a2 = a[1];
                    ccfmax = ccf;
                }
            }
        }
        i1 = (int)a1 - istep;
        i2 = (int)a1 + istep;
        j1 = (int)a2 - istep;
        j2 = (int)a2 + istep;
        istep = 1;
    }
    a[0] = a1;
    a[1] = a2;
    a[2] = 0.0f;
    a[3] = 0.0f;
    deltaa[0] = 2.0f * mode65;
    deltaa[1] = 2.0f * mode65;
    deltaa[2] = 1.0f;
    for (iter = 0; iter < 100; iter++) {
        float chisqr, fdiff;

        for (j = 0; j < 2; j++) {
            float chisq1, chisq2, chisq3, ccf, dtmax, fn, delta, tmp;

            chisq1 = wsjtx_jt65demod_fchisq(d, cx, npts, fsample, nflip,
                a, &ccf, &dtmax);
            fn = 0.0f;
            delta = deltaa[j];
            do {
                a[j] += delta;
                chisq2 = wsjtx_jt65demod_fchisq(d, cx, npts, fsample,
                    nflip, a, &ccf, &dtmax);
            } while (chisq2 == chisq1);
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
                chisq3 = wsjtx_jt65demod_fchisq(d, cx, npts, fsample,
                    nflip, a, &ccf, &dtmax);
                if (chisq3 < chisq2) {
                    chisq1 = chisq2;
                    chisq2 = chisq3;
                } else {
                    break;
                }
            }
            delta = delta * (1.0f / (1.0f + (chisq1 - chisq2) /
                (chisq3 - chisq2)) + 0.5f);
            a[j] -= delta;
            deltaa[j] = deltaa[j] * fn / 3.0f;
        }
        chisqr = wsjtx_jt65demod_fchisq(d, cx, npts, fsample, nflip, a,
            &ccfmax, dtbest);
        fdiff = chisqr / chisqr0 - 1.0f;
        if (fabsf(fdiff) < 0.0001f)
            break;
        chisqr0 = chisqr;
    }
    {
        float t = 1378.125f / fsample;

        *ccfbest = ccfmax * t * t;
    }
}

/* Peak-to-rms ratio over a tone band, skipping the peak
 * bins. Ports sh65snr; the upstream dead accumulators stay
 * out. */
static float demod_shsnr(const float *x, int nz)
{
    float smax = -1.0e30f, s = 0.0f, ave, sq = 0.0f;
    int ipk = 0, ns = 0, i;

    for (i = 0; i < nz; i++) {
        if (x[i] > smax) {
            ipk = i;
            smax = x[i];
        }
    }
    for (i = 0; i < nz; i++) {
        if (abs(i - ipk) >= 3) {
            s += x[i];
            ns++;
        }
    }
    ave = s / (float)ns;
    for (i = 0; i < nz; i++) {
        if (abs(i - ipk) >= 3) {
            float d = x[i] - ave;

            sq += d * d;
        }
    }
    return (smax - ave) / sqrtf(sq / (float)(nz - 2));
}

void wsjtx_jt65demod_sh65(wsjtx_jt65demod_t *d,
    const wsjtx_complex_f *cx, int n5, int mode65, int ntol,
    float *xdf, int *nspecial, float *snrdb)
{
    wsjtx_complex_f c[2048], cb[2048];
    float ss[16 * 2048];
    float sigmax[16];
    int ipk[16];
    float df = 1378.1285f / 2048.0f;
    int nfac = 40 * mode65;
    int ia2 = -1023, ib2 = 1024;
    int lo = (int)roundf(-(float)ntol / df);
    int hi = (int)roundf((float)ntol / df + 4.1f * (float)nfac);
    int nbest = 0, n2best, n, i, iblk, ia;
    float sbest = 0.0f;

    (void)n5;
    if (lo > ia2)
        ia2 = lo;
    if (hi < ib2)
        ib2 = hi;
    for (i = 0; i < 16 * 2048; i++)
        ss[i] = 0.0f;
    ia = 0;
    for (iblk = 0; iblk < 272; iblk++) {
        n = iblk % 16;
        for (i = 0; i < 2048; i++)
            c[i] = cx[ia + i];
        ia += 256;
        wsjtx_fft_cc_backward(d->plan_sh, c, cb);
        for (i = 0; i < 2048; i++) {
            int j = i <= 1024 ? i : i - 2048;

            ss[n * 2048 + j + 1023] += wsjtx_cabs2(cb[i]);
        }
    }
    for (i = 0; i < 16 * 2048; i++)
        ss[i] *= 1.0e-5f;
    for (i = 0; i < 2 * mode65; i++)
        wsjtx_jt65demod_smo121(ss, 16 * 2048);
    for (n = 0; n < 16; n++) {
        sigmax[n] = 0.0f;
        ipk[n] = 0;
        for (i = ia2; i <= ib2; i++) {
            float sig = ss[n * 2048 + i + 1023];

            if (sig >= sigmax[n]) {
                ipk[n] = i;
                sigmax[n] = sig;
                if (sig >= sbest) {
                    sbest = sig;
                    nbest = n;
                }
            }
        }
    }
    n2best = nbest + 8;
    if (n2best > 15)
        n2best = nbest - 8;
    *xdf = (float)(ipk[nbest] < ipk[n2best] ?
        ipk[nbest] : ipk[n2best]) * df;
    *nspecial = 0;
    if (fabsf(*xdf) <= (float)ntol) {
        int idiff = abs(ipk[nbest] - ipk[n2best]);
        float xk = (float)idiff / (float)nfac;
        int k = (int)roundf(xk);
        int iderr = (int)roundf((xk - (float)k) * (float)nfac);
        int maxerr = (int)roundf(0.02f * (float)abs(idiff) + 0.51f);

        if (abs(iderr) <= maxerr && k >= 2 && k <= 4)
            *nspecial = k;
        *snrdb = -30.0f;
        if (*nspecial > 0) {
            float snr1 = demod_shsnr(
                ss + nbest * 2048 + ia2 + 1023, ib2 - ia2 + 1);
            float snr2 = demod_shsnr(
                ss + n2best * 2048 + ia2 + 1023, ib2 - ia2 + 1);
            float snr = 0.5f * (snr1 + snr2);

            *snrdb = wsjtx_jt65sync_db(snr) -
                wsjtx_jt65sync_db(2500.0f / df) -
                wsjtx_jt65sync_db(sqrtf(272.0f / 4.0f)) + 8.0f;
            if (snr1 < 4.0f || snr2 < 4.0f || snr < 5.0f)
                *nspecial = 0;
        }
    }
}

void wsjtx_jt65demod_specgram(wsjtx_jt65demod_t *d,
    const wsjtx_complex_f *cx, int n5, float dtbest, float *s1)
{
    wsjtx_complex_f c5a[512], c5b[512];
    int j = (int)(dtbest * 1378.125f);
    int k, i;

    for (k = 0; k < 126; k++) {
        for (i = 0; i < 512; i++) {
            j++;
            if (j >= 1 && j <= n5) {
                c5a[i] = cx[j - 1];
            } else {
                c5a[i].re = 0.0f;
                c5a[i].im = 0.0f;
            }
        }
        wsjtx_fft_cc_backward(d->plan_sym, c5a, c5b);
        for (i = 0; i < 512; i++) {
            int b = i < 256 ? i + 256 : i - 256;

            s1[k * 512 + b] = wsjtx_cabs2(c5b[i]);
        }
    }
}
