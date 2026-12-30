/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8demod.h>
#include <wsjtx/js8ldpc.h>
#include <wsjtx/q65sync.h>

/* Candidate demodulation ported from js8call v2.3.1
 * lib/js8/js8dec.f90, lib/js8/js8_downsample.f90,
 * lib/js8/syncjs8d.f90, lib/js8/subtractjs8.f90, and
 * lib/js8/genjs8refsig.f90. */

#define JS8D_NN 79
#define JS8D_ND 58
#define JS8D_CD0 3200
#define JS8D_NP2DEC 2812
#define JS8D_NFSRCH 5

static const int js8d_icos7a[2][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 0, 6, 2, 3, 5, 4, 1 },
};
static const int js8d_icos7b[2][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 1, 5, 0, 2, 3, 6, 4 },
};
static const int js8d_icos7c[2][7] = {
    { 4, 2, 5, 6, 1, 3, 0 },
    { 2, 5, 0, 6, 4, 1, 3 },
};

struct wsjtx_js8demod {
    int nsubmode;
    int icos;
    int nsps;
    int ntxdur;
    int ndownsps;
    int ndd;
    int ndown;
    int nmax;
    int nqsymbol;
    int ndfft1;
    int ndfft2;
    float astart;
    float fs2;
    float dt2;
    wsjtx_js8code_t *code;
    wsjtx_fft_t *plan_ds;
    wsjtx_fft_cc_t *plan_c1;
    wsjtx_fft_cc_t *plan_sym;
    wsjtx_fft_cc_t *plan_sub;
    float *ds_x;
    wsjtx_complex_f *ds_cx;
    wsjtx_complex_f *c1;
    wsjtx_complex_f *c1tmp;
    wsjtx_complex_f *cd0;
    wsjtx_complex_f *csymb;
    wsjtx_complex_f *csymb_tmp;
    float *taper;
    wsjtx_complex_f *csynca;
    wsjtx_complex_f *csyncb;
    wsjtx_complex_f *csyncc;
    wsjtx_complex_f *ctwk;
    wsjtx_complex_f *sub_cw;
    wsjtx_complex_f *sub_cref;
    wsjtx_complex_f *sub_camp;
    wsjtx_complex_f *sub_cfilt;
    wsjtx_complex_f *sub_tmp;
    float *s1sort;
    int *indxs1;
    int ds_have;
};

wsjtx_js8demod_t *wsjtx_js8demod_alloc(void)
{
    wsjtx_js8demod_t *d = calloc(1, sizeof(*d));

    if (!d)
        return NULL;
    d->nsubmode = -1;
    d->code = wsjtx_js8code_alloc();
    if (!d->code) {
        wsjtx_js8demod_free(d);
        return NULL;
    }
    return d;
}

static void js8d_release(wsjtx_js8demod_t *d)
{
    wsjtx_fft_free(d->plan_ds);
    d->plan_ds = NULL;
    wsjtx_fft_cc_free(d->plan_c1);
    d->plan_c1 = NULL;
    wsjtx_fft_cc_free(d->plan_sym);
    d->plan_sym = NULL;
    wsjtx_fft_cc_free(d->plan_sub);
    d->plan_sub = NULL;
    free(d->ds_x);
    d->ds_x = NULL;
    free(d->ds_cx);
    d->ds_cx = NULL;
    free(d->c1);
    d->c1 = NULL;
    free(d->c1tmp);
    d->c1tmp = NULL;
    free(d->cd0);
    d->cd0 = NULL;
    free(d->csymb);
    d->csymb = NULL;
    free(d->csymb_tmp);
    d->csymb_tmp = NULL;
    free(d->taper);
    d->taper = NULL;
    free(d->csynca);
    d->csynca = NULL;
    free(d->csyncb);
    d->csyncb = NULL;
    free(d->csyncc);
    d->csyncc = NULL;
    free(d->ctwk);
    d->ctwk = NULL;
    free(d->sub_cw);
    d->sub_cw = NULL;
    free(d->sub_cref);
    d->sub_cref = NULL;
    free(d->sub_camp);
    d->sub_camp = NULL;
    free(d->sub_cfilt);
    d->sub_cfilt = NULL;
    free(d->sub_tmp);
    d->sub_tmp = NULL;
    free(d->s1sort);
    d->s1sort = NULL;
    free(d->indxs1);
    d->indxs1 = NULL;
}

void wsjtx_js8demod_free(wsjtx_js8demod_t *d)
{
    if (!d)
        return;
    js8d_release(d);
    wsjtx_js8code_free(d->code);
    free(d);
}

/* Four-argument max as upstream lowers it: a left-fold
 * cascade where a trailing NaN poisons. */
static float js8d_max4(float a, float b, float c, float e)
{
    float m = a >= b ? a : b;

    m = m >= c ? m : c;
    return m >= e ? m : e;
}

/* Guarded log magnitude matching db(). */
static float js8d_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

int wsjtx_js8demod_setup(wsjtx_js8demod_t *d, int nsubmode)
{
    wsjtx_js8sub_t sub;
    float pi, twopi;
    int i, j, nframe;

    if (!d || !wsjtx_js8_submode(nsubmode, &sub))
        return 0;
    js8d_release(d);
    d->nsubmode = nsubmode;
    d->icos = sub.costas;
    d->nsps = sub.nsps;
    d->ntxdur = sub.ntxdur;
    d->ndownsps = sub.ndownsps;
    d->ndd = sub.ndd;
    d->ndown = sub.nsps / sub.ndownsps;
    d->nmax = sub.ntxdur * 12000;
    d->nqsymbol = sub.ndownsps / 4;
    d->ndfft1 = sub.nsps * sub.ndd;
    d->ndfft2 = d->ndfft1 / d->ndown;
    d->astart = (float)sub.astart;
    d->fs2 = 12000.0f / (float)d->ndown;
    d->dt2 = 1.0f / d->fs2;
    nframe = JS8D_NN * sub.nsps;

    d->plan_ds = wsjtx_fft_alloc(d->ndfft1);
    d->plan_c1 = wsjtx_fft_cc_alloc(d->ndfft2);
    d->plan_sym = wsjtx_fft_cc_alloc(sub.ndownsps);
    d->plan_sub = wsjtx_fft_cc_alloc(d->nmax);
    d->ds_x = calloc((size_t)d->ndfft1, sizeof(float));
    d->ds_cx = calloc((size_t)(d->ndfft1 / 2 + 1),
        sizeof(wsjtx_complex_f));
    d->c1 = calloc((size_t)d->ndfft2,
        sizeof(wsjtx_complex_f));
    d->c1tmp = calloc((size_t)d->ndfft2,
        sizeof(wsjtx_complex_f));
    d->cd0 = calloc(JS8D_CD0, sizeof(wsjtx_complex_f));
    d->csymb = calloc((size_t)sub.ndownsps,
        sizeof(wsjtx_complex_f));
    d->csymb_tmp = calloc((size_t)sub.ndownsps,
        sizeof(wsjtx_complex_f));
    d->taper = calloc((size_t)(sub.ndd + 1), sizeof(float));
    d->csynca = calloc((size_t)(7 * sub.ndownsps),
        sizeof(wsjtx_complex_f));
    d->csyncb = calloc((size_t)(7 * sub.ndownsps),
        sizeof(wsjtx_complex_f));
    d->csyncc = calloc((size_t)(7 * sub.ndownsps),
        sizeof(wsjtx_complex_f));
    d->ctwk = calloc((size_t)sub.ndownsps,
        sizeof(wsjtx_complex_f));
    d->sub_cw = calloc((size_t)d->nmax,
        sizeof(wsjtx_complex_f));
    d->sub_cref = calloc((size_t)nframe,
        sizeof(wsjtx_complex_f));
    d->sub_camp = calloc((size_t)d->nmax,
        sizeof(wsjtx_complex_f));
    d->sub_cfilt = calloc((size_t)d->nmax,
        sizeof(wsjtx_complex_f));
    d->sub_tmp = calloc((size_t)d->nmax,
        sizeof(wsjtx_complex_f));
    d->s1sort = calloc((size_t)(8 * JS8D_ND), sizeof(float));
    d->indxs1 = calloc((size_t)(8 * JS8D_ND), sizeof(int));
    if (!d->plan_ds || !d->plan_c1 || !d->plan_sym ||
        !d->plan_sub || !d->ds_x || !d->ds_cx || !d->c1 ||
        !d->c1tmp || !d->cd0 || !d->csymb ||
        !d->csymb_tmp || !d->taper || !d->csynca ||
        !d->csyncb || !d->csyncc || !d->ctwk ||
        !d->sub_cw || !d->sub_cref || !d->sub_camp ||
        !d->sub_cfilt || !d->sub_tmp || !d->s1sort ||
        !d->indxs1) {
        js8d_release(d);
        d->nsubmode = -1;
        return 0;
    }

    pi = 4.0f * atanf(1.0f);
    for (i = 0; i <= sub.ndd; i++)
        d->taper[i] = 0.5f *
            (1.0f + cosf((float)i * pi / (float)sub.ndd));

    /* Costas reference waveforms. Upstream advances the
     * end-array phase from the beginning-array phase. */
    twopi = 8.0f * atanf(1.0f);
    {
        const int (*ca)[7] = d->icos == 1 ? &js8d_icos7a[0] :
            &js8d_icos7a[1];
        const int (*cb)[7] = d->icos == 1 ? &js8d_icos7b[0] :
            &js8d_icos7b[1];
        const int (*cc)[7] = d->icos == 1 ? &js8d_icos7c[0] :
            &js8d_icos7c[1];

        for (i = 0; i < 7; i++) {
            float phia = 0.0f;
            float phib = 0.0f;
            float phic = 0.0f;
            float dphia = twopi * (float)(*ca)[i] /
                (float)sub.ndownsps;
            float dphib = twopi * (float)(*cb)[i] /
                (float)sub.ndownsps;
            float dphic = twopi * (float)(*cc)[i] /
                (float)sub.ndownsps;

            for (j = 0; j < sub.ndownsps; j++) {
                d->csynca[i * sub.ndownsps + j].re =
                    cosf(phia);
                d->csynca[i * sub.ndownsps + j].im =
                    sinf(phia);
                d->csyncb[i * sub.ndownsps + j].re =
                    cosf(phib);
                d->csyncb[i * sub.ndownsps + j].im =
                    sinf(phib);
                d->csyncc[i * sub.ndownsps + j].re =
                    cosf(phic);
                d->csyncc[i * sub.ndownsps + j].im =
                    sinf(phic);
                phia = fmodf(phia + dphia, twopi);
                phib = fmodf(phib + dphib, twopi);
                phic = fmodf(phia + dphic, twopi);
            }
        }
    }

    /* Subtraction low-pass window, NSHIFT=0 path. Upstream
     * allocates this buffer per call but fills it only
     * once, so later calls filter with leftovers; the
     * handle retains the once-computed filter instead. */
    {
        float fac = 1.0f / (float)d->nmax;
        float sum = 0.0f;

        for (i = 0; i < d->nmax; i++) {
            d->sub_cw[i].re = 0.0f;
            d->sub_cw[i].im = 0.0f;
        }
        for (i = -700; i <= 700; i++) {
            float w = cosf(pi * (float)i / 1400.0f);

            w *= w;
            sum += w;
            if (i >= 1 && i <= 700)
                d->sub_cw[i - 1].re = w;
            if (i >= -700 && i <= 0)
                d->sub_cw[d->nmax - 1 + i].re = w;
        }
        for (i = 699; i <= 1400; i++) {
            d->sub_cw[i].re = 0.0f;
            d->sub_cw[i].im = 0.0f;
        }
        for (i = 0; i < d->nmax; i++)
            d->sub_cw[i] = wsjtx_cscale(d->sub_cw[i],
                1.0f / sum);
        wsjtx_fft_cc_forward(d->plan_sub, d->sub_cw,
            d->sub_tmp);
        for (i = 0; i < d->nmax; i++)
            d->sub_cw[i] = wsjtx_cscale(d->sub_tmp[i],
                fac);
    }

    d->ds_have = 0;
    return 1;
}

int wsjtx_js8demod_nmax(const wsjtx_js8demod_t *d)
{
    return d ? d->nmax : 0;
}

/* Mix f0 to baseband and downsample, caching the long
 * spectrum while the input is unchanged. Mirrors
 * js8_downsample. */
static void js8d_downsample(wsjtx_js8demod_t *d,
    const float *dd, int newdat, float f0)
{
    float df, baud, ft, fb, fac;
    int i0, it, ib, k, i, n;

    if (newdat || !d->ds_have) {
        for (i = 0; i < d->nmax; i++)
            d->ds_x[i] = dd[i];
        for (i = d->nmax; i < d->ndfft1; i++)
            d->ds_x[i] = 0.0f;
        wsjtx_fft_forward(d->plan_ds, d->ds_x, d->ds_cx);
        d->ds_have = 1;
    }
    df = 12000.0f / (float)d->ndfft1;
    baud = 12000.0f / (float)d->nsps;
    i0 = (int)roundf(f0 / df);
    ft = f0 + 8.5f * baud;
    it = (int)roundf(ft / df);
    if (it > d->ndfft1 / 2)
        it = d->ndfft1 / 2;
    fb = f0 - 1.5f * baud;
    ib = (int)roundf(fb / df);
    if (ib < 1)
        ib = 1;
    k = 0;
    for (i = 0; i < d->ndfft2; i++) {
        d->c1[i].re = 0.0f;
        d->c1[i].im = 0.0f;
    }
    for (i = ib; i <= it; i++) {
        d->c1[k] = d->ds_cx[i];
        k++;
    }
    if (k < d->ndd + 2) {
        for (i = 0; i < JS8D_CD0; i++) {
            d->cd0[i].re = 0.0f;
            d->cd0[i].im = 0.0f;
        }
        return;
    }
    for (i = 0; i <= d->ndd; i++) {
        d->c1[i] = wsjtx_cscale(d->c1[i],
            d->taper[d->ndd - i]);
        d->c1[k - 1 - d->ndd + i] =
            wsjtx_cscale(d->c1[k - 1 - d->ndd + i],
                d->taper[i]);
    }
    {
        int shift = i0 - ib;

        shift %= d->ndfft2;
        if (shift < 0)
            shift += d->ndfft2;
        for (i = 0; i < d->ndfft2; i++)
            d->c1tmp[i] = d->c1[(i + shift) % d->ndfft2];
        for (i = 0; i < d->ndfft2; i++)
            d->c1[i] = d->c1tmp[i];
    }
    wsjtx_fft_cc_backward(d->plan_c1, d->c1, d->c1tmp);
    fac = 1.0f / sqrtf((float)d->ndfft1 *
        (float)d->ndfft2);
    for (n = 0; n < d->ndfft2; n++)
        d->cd0[n] = wsjtx_cscale(d->c1tmp[n], fac);
    for (n = d->ndfft2; n < JS8D_CD0; n++) {
        d->cd0[n].re = 0.0f;
        d->cd0[n].im = 0.0f;
    }
}

/* Sync power for a complex, downsampled signal. Mirrors
 * syncjs8d. */
static float js8d_sync(wsjtx_js8demod_t *d, int i0, float delf)
{
    int np2 = JS8D_NN * d->ndownsps;
    float sync = 0.0f;
    float twopi = 8.0f * atanf(1.0f);
    int i, j;

    if (delf != 0.0f) {
        float dphi = twopi * delf * d->dt2;
        float phi = 0.0f;

        for (i = 0; i < d->ndownsps; i++) {
            d->ctwk[i].re = cosf(phi);
            d->ctwk[i].im = sinf(phi);
            phi = fmodf(phi + dphi, twopi);
        }
    }
    for (i = 0; i < 7; i++) {
        int i1 = i0 + i * d->ndownsps;
        int i2 = i1 + 36 * d->ndownsps;
        int i3 = i1 + 72 * d->ndownsps;
        wsjtx_complex_f z1 = { 0.0f, 0.0f };
        wsjtx_complex_f z2 = { 0.0f, 0.0f };
        wsjtx_complex_f z3 = { 0.0f, 0.0f };

        if (i1 >= 0 && i1 + d->ndownsps - 1 <= np2 - 1) {
            for (j = 0; j < d->ndownsps; j++) {
                wsjtx_complex_f r =
                    d->csynca[i * d->ndownsps + j];

                if (delf != 0.0f)
                    r = wsjtx_cmul(d->ctwk[j], r);
                z1 = wsjtx_cadd(z1, wsjtx_cmul(d->cd0[i1 + j],
                    wsjtx_cconj(r)));
            }
        }
        if (i2 >= 0 && i2 + d->ndownsps - 1 <= np2 - 1) {
            for (j = 0; j < d->ndownsps; j++) {
                wsjtx_complex_f r =
                    d->csyncb[i * d->ndownsps + j];

                if (delf != 0.0f)
                    r = wsjtx_cmul(d->ctwk[j], r);
                z2 = wsjtx_cadd(z2, wsjtx_cmul(d->cd0[i2 + j],
                    wsjtx_cconj(r)));
            }
        }
        if (i3 >= 0 && i3 + d->ndownsps - 1 <= np2 - 1) {
            for (j = 0; j < d->ndownsps; j++) {
                wsjtx_complex_f r =
                    d->csyncc[i * d->ndownsps + j];

                if (delf != 0.0f)
                    r = wsjtx_cmul(d->ctwk[j], r);
                z3 = wsjtx_cadd(z3, wsjtx_cmul(d->cd0[i3 + j],
                    wsjtx_cconj(r)));
            }
        }
        sync += wsjtx_cabs2(z1) + wsjtx_cabs2(z2) +
            wsjtx_cabs2(z3);
    }
    return sync;
}

/* Reference waveform for subtraction. Mirrors
 * genjs8refsig. */
static void js8d_refsig(wsjtx_js8demod_t *d, const int *itone,
    float f0)
{
    double twopi = 8.0 * atan(1.0);
    double dt = 1.0 / 12000.0;
    double xnsps = (double)d->nsps;
    double phi = 0.0;
    int i, is, k = 0;

    for (i = 0; i < JS8D_NN; i++) {
        double dphi = twopi * (f0 * dt +
            (double)itone[i] / xnsps);

        for (is = 0; is < d->nsps; is++) {
            d->sub_cref[k].re = (float)cos(phi);
            d->sub_cref[k].im = (float)sin(phi);
            phi = fmod(phi + dphi, twopi);
            k++;
        }
    }
}

/* Remove a decoded signal. Mirrors subtractjs8. */
static void js8d_subtract(wsjtx_js8demod_t *d, float *dd,
    const int *itone, float f0, float dt)
{
    int nframe = JS8D_NN * d->nsps;
    int nstart = (int)(dt * 12000.0f + 1.0f);
    int i, id, j;

    js8d_refsig(d, itone, f0);
    for (i = 0; i < d->nmax; i++) {
        d->sub_camp[i].re = 0.0f;
        d->sub_camp[i].im = 0.0f;
    }
    for (i = 0; i < nframe; i++) {
        id = nstart - 1 + i;
        if (id >= 0 && id < d->nmax)
            d->sub_camp[i] = wsjtx_cscale(
                wsjtx_cconj(d->sub_cref[i]), dd[id]);
    }
    for (i = 0; i < d->nmax; i++) {
        d->sub_cfilt[i].re = 0.0f;
        d->sub_cfilt[i].im = 0.0f;
    }
    for (i = 0; i < nframe; i++)
        d->sub_cfilt[i] = d->sub_camp[i];
    wsjtx_fft_cc_forward(d->plan_sub, d->sub_cfilt,
        d->sub_tmp);
    for (i = 0; i < d->nmax; i++)
        d->sub_tmp[i] = wsjtx_cmul(d->sub_tmp[i],
            d->sub_cw[i]);
    wsjtx_fft_cc_backward(d->plan_sub, d->sub_tmp,
        d->sub_cfilt);
    for (i = 0; i < nframe; i++) {
        j = nstart + i - 1;
        if (j >= 0 && j < d->nmax) {
            wsjtx_complex_f p = wsjtx_cmul(d->sub_cfilt[i],
                d->sub_cref[i]);

            dd[j] -= 2.0f * p.re;
        }
    }
}

/* Normalize bit metrics to unit variance. Mirrors
 * normalizebmet. */
static void js8d_normalize(float *bmet, int n)
{
    float sum = 0.0f;
    float sum2 = 0.0f;
    float mean, mean2, var, sig;
    int i;

    for (i = 0; i < n; i++)
        sum += bmet[i];
    for (i = 0; i < n; i++)
        sum2 += bmet[i] * bmet[i];
    mean = sum / (float)n;
    mean2 = sum2 / (float)n;
    var = mean2 - mean * mean;
    if (var > 0.0f)
        sig = sqrtf(var);
    else
        sig = sqrtf(mean2);
    for (i = 0; i < n; i++)
        bmet[i] /= sig;
}

void wsjtx_js8demod_decode(wsjtx_js8demod_t *d, float *dd0,
    int newdat, int nfqso, int ndepth, int napwid,
    int lsubtract, int nagain, int *iaptype, float *f1,
    float *xdt, float xbase, int *nhard, float *dmin,
    int *nbadcrc, int *ipass, char msg37[37], float *xsnr,
    int itone[79])
{
    float s2[8][JS8D_NN];
    float s1[8][JS8D_ND];
    float bmeta[3 * JS8D_ND];
    float bmetb[3 * JS8D_ND];
    float llr[3 * JS8D_ND];
    float llr0[3 * JS8D_ND];
    float llr1[3 * JS8D_ND];
    float llrap[3 * JS8D_ND];
    int decoded[87];
    int cw[174];
    int it[JS8D_NN];
    float f1l, xdt2, xdtl, sync, smax, delfbest;
    float twopi = 8.0f * atanf(1.0f);
    int i0, ibest, idt, ifr, i1, k, j, q;
    int is1, is2, is3, nsync;
    int npass, i3bit;
    const int (*ca)[7] = d->icos == 1 ? &js8d_icos7a[0] :
        &js8d_icos7a[1];
    const int (*cb)[7] = d->icos == 1 ? &js8d_icos7b[0] :
        &js8d_icos7b[1];
    const int (*cc)[7] = d->icos == 1 ? &js8d_icos7c[0] :
        &js8d_icos7c[1];

    *nhard = -1;
    f1l = *f1;
    xdtl = *xdt;
    delfbest = 0.0f;
    ibest = 0;

    js8d_downsample(d, dd0, newdat, f1l);

    i0 = (int)roundf((xdtl + d->astart) * d->fs2);
    smax = 0.0f;
    for (idt = i0 - d->nqsymbol; idt <= i0 + d->nqsymbol;
        idt++) {
        sync = js8d_sync(d, idt, 0.0f);
        if (sync > smax) {
            smax = sync;
            ibest = idt;
        }
    }
    xdt2 = (float)ibest * d->dt2;

    i0 = (int)roundf(xdt2 * d->fs2);
    smax = 0.0f;
    for (ifr = -JS8D_NFSRCH; ifr <= JS8D_NFSRCH; ifr++) {
        float delf = (float)ifr * 0.5f;

        sync = js8d_sync(d, i0, delf);
        if (sync > smax) {
            smax = sync;
            delfbest = delf;
        }
    }

    /* The Fortran leaves w and wstep implicitly
     * real, truncating the rotation into a taper; the
     * live C++ path rotates, so rotate here too. */
    {
        float dphi = -delfbest * (twopi / d->fs2);
        wsjtx_complex_f wstep;
        wsjtx_complex_f w;

        wstep.re = cosf(dphi);
        wstep.im = sinf(dphi);
        w.re = 1.0f;
        w.im = 0.0f;
        for (i1 = 1; i1 <= JS8D_NP2DEC; i1++) {
            w = wsjtx_cmul(w, wstep);
            d->cd0[i1] = wsjtx_cmul(d->cd0[i1], w);
        }
    }

    xdtl = xdt2;
    f1l += delfbest;
    *xdt = xdtl;
    *f1 = f1l;

    sync = js8d_sync(d, i0, 0.0f);

    for (k = 0; k < JS8D_NN; k++) {
        i1 = ibest + k * d->ndownsps;
        for (q = 0; q < d->ndownsps; q++) {
            d->csymb[q].re = 0.0f;
            d->csymb[q].im = 0.0f;
        }
        if (i1 >= 0 && i1 + d->ndownsps - 1 <=
            JS8D_NP2DEC - 1) {
            for (q = 0; q < d->ndownsps; q++)
                d->csymb[q] = d->cd0[i1 + q];
        }
        wsjtx_fft_cc_forward(d->plan_sym, d->csymb,
            d->csymb_tmp);
        for (q = 0; q < d->ndownsps; q++)
            d->csymb[q] = d->csymb_tmp[q];
        for (q = 0; q < 8; q++)
            s2[q][k] = wsjtx_cabs(d->csymb[q]) / 1000.0f;
    }

    is1 = 0;
    is2 = 0;
    is3 = 0;
    for (k = 0; k < 7; k++) {
        int p1 = 0;
        int p2 = 0;
        int p3 = 0;

        for (q = 1; q < 8; q++) {
            if (s2[q][k] > s2[p1][k])
                p1 = q;
            if (s2[q][k + 36] > s2[p2][k + 36])
                p2 = q;
            if (s2[q][k + 72] > s2[p3][k + 72])
                p3 = q;
        }
        if ((*ca)[k] == p1)
            is1++;
        if ((*cb)[k] == p2)
            is2++;
        if ((*cc)[k] == p3)
            is3++;
    }
    nsync = is1 + is2 + is3;
    if (nsync <= 6) {
        *nbadcrc = 1;
        return;
    }

    j = 0;
    for (k = 0; k < JS8D_NN; k++) {
        if (k < 7)
            continue;
        if (k >= 36 && k < 43)
            continue;
        if (k >= 72)
            continue;
        for (q = 0; q < 8; q++)
            s1[q][j] = s2[q][k];
        j++;
    }

    for (q = 0; q < JS8D_ND; q++) {
        for (i1 = 0; i1 < 8; i1++)
            d->s1sort[q * 8 + i1] = s1[i1][q];
    }
    wsjtx_q65sync_indexx(d->s1sort, 8 * JS8D_ND,
        d->indxs1);
    {
        float xmed = d->s1sort[d->indxs1[231]];

        for (q = 0; q < JS8D_ND; q++) {
            for (i1 = 0; i1 < 8; i1++)
                s1[i1][q] /= xmed;
        }
    }

    for (j = 0; j < JS8D_ND; j++) {
        float ps[8];
        float psl[8];
        float r1, r2, r4;
        int i4 = 3 * j;
        int i2 = 3 * j + 1;
        int i1b = 3 * j + 2;

        for (q = 0; q < 8; q++)
            ps[q] = s1[q][j];
        r1 = js8d_max4(ps[1], ps[3], ps[5], ps[7]) -
            js8d_max4(ps[0], ps[2], ps[4], ps[6]);
        r2 = js8d_max4(ps[2], ps[3], ps[6], ps[7]) -
            js8d_max4(ps[0], ps[1], ps[4], ps[5]);
        r4 = js8d_max4(ps[4], ps[5], ps[6], ps[7]) -
            js8d_max4(ps[0], ps[1], ps[2], ps[3]);
        bmeta[i4] = r4;
        bmeta[i2] = r2;
        bmeta[i1b] = r1;
        for (q = 0; q < 8; q++)
            psl[q] = logf(ps[q] + 1e-32f);
        r1 = js8d_max4(psl[1], psl[3], psl[5], psl[7]) -
            js8d_max4(psl[0], psl[2], psl[4], psl[6]);
        r2 = js8d_max4(psl[2], psl[3], psl[6], psl[7]) -
            js8d_max4(psl[0], psl[1], psl[4], psl[5]);
        r4 = js8d_max4(psl[4], psl[5], psl[6], psl[7]) -
            js8d_max4(psl[0], psl[1], psl[2], psl[3]);
        bmetb[i4] = r4;
        bmetb[i2] = r2;
        bmetb[i1b] = r1;
    }

    js8d_normalize(bmeta, 3 * JS8D_ND);
    js8d_normalize(bmetb, 3 * JS8D_ND);
    for (i1 = 0; i1 < 3 * JS8D_ND; i1++) {
        llr0[i1] = 2.83f * bmeta[i1];
        llr1[i1] = 2.83f * bmetb[i1];
    }

    for (npass = 1; npass <= 4; npass++) {
        int ndeep = 3;
        int nzero = 0;

        for (i1 = 0; i1 < 3 * JS8D_ND; i1++)
            llr[i1] = npass == 2 ? llr1[i1] : llr0[i1];
        if (npass == 3) {
            for (i1 = 0; i1 < 24; i1++)
                llr[i1] = 0.0f;
        }
        if (npass == 4) {
            for (i1 = 0; i1 < 48; i1++)
                llr[i1] = 0.0f;
        }
        for (i1 = 0; i1 < 3 * JS8D_ND; i1++)
            llrap[i1] = llr[i1];
        *iaptype = 0;

        for (i1 = 0; i1 < 174; i1++)
            cw[i1] = 0;
        wsjtx_js8ldpc_bp(llrap, 30, decoded, cw, nhard);
        *dmin = 0.0f;
        if (ndepth >= 3 && *nhard < 0) {
            if (fabsf((float)nfqso - f1l) <=
                (float)napwid) {
                if ((npass == 3 || npass == 4) && !nagain)
                    ndeep = 3;
                else
                    ndeep = 4;
            }
            if (nagain)
                ndeep = 5;
            *nhard = wsjtx_js8ldpc_osd(llrap, ndeep,
                decoded, cw, dmin);
        }
        *nbadcrc = 1;
        *xsnr = -99.0f;

        for (i1 = 0; i1 < 174; i1++) {
            if (cw[i1] == 0)
                nzero++;
        }
        if (nzero == 174)
            continue;
        if (!(*nhard >= 0 && *nhard + *dmin < 60.0f &&
            !(sync < 2.0f && *nhard > 35) &&
            !(npass > 2 && *nhard > 39) &&
            !(npass == 4 && *nhard > 30))) {
            *nhard = -1;
            continue;
        }
        if (!wsjtx_js8code_check(d->code, decoded)) {
            *nbadcrc = 1;
            continue;
        }
        *nbadcrc = 0;
        *ipass = npass;

        i3bit = 4 * decoded[72] + 2 * decoded[73] +
            decoded[74];
        {
            char msg12[13];
            int msb[87];
            int cwd[174];

            wsjtx_js8code_unpack(d->code, decoded, msg12);
            wsjtx_js8code_encode(d->code, msg12, d->icos,
                i3bit, it, cwd, msb);
            if (lsubtract)
                js8d_subtract(d, dd0, it, f1l, xdt2);
            {
                float xsig = 0.0f;
                float xnoi = 0.0f;

                for (i1 = 0; i1 < JS8D_NN; i1++) {
                    float sv = s2[it[i1]][i1];
                    int ios = (it[i1] + 4) % 7;
                    float nv = s2[ios][i1];

                    xsig += sv * sv;
                    xnoi += nv * nv;
                }
                *xsnr = 0.001f;
                if (xnoi > 0.0f && xnoi < xsig)
                    *xsnr = xsig / xnoi - 1.0f;
                *xsnr = 10.0f * log10f(*xsnr) - 27.0f;
                {
                    float snr2 = js8d_db(xsig / xbase -
                        1.0f) - 32.0f;

                    if (!nagain)
                        *xsnr = snr2;
                }
                if (*xsnr < -28.0f)
                    *xsnr = -28.0f;
            }
            for (i1 = 0; i1 < 12; i1++)
                msg37[i1] = msg12[i1];
            for (i1 = 12; i1 < 21; i1++)
                msg37[i1] = ' ';
            msg37[21] = (char)('0' + i3bit);
            for (i1 = 22; i1 < 37; i1++)
                msg37[i1] = ' ';
            for (i1 = 0; i1 < JS8D_NN; i1++)
                itone[i1] = it[i1];
            return;
        }
    }
    *ipass = npass;
}
