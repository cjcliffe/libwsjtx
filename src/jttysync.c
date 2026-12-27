/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/jttysync.h>

/* Sync search ported from WSJT-X
 * lib/jtty/jtty_mdecode.f90, lib/jtty/ana64a.f90,
 * lib/jtty/jtty_peakup.f90, lib/jtty/gen_syncwave.f90,
 * lib/jtty/jtty_frequency_mixer.f90, and
 * lib/twkfreq.f90. The memoization caches stay out
 * as pure recomputation; kiss covers both FFT
 * paths. */

#define JSYNC_NFFT 8192
#define JSYNC_NSPS_MIN 240
#define JSYNC_NSPS_MAX 480
#define JSYNC_NSYNC_SYM 13
#define JSYNC_NFZ 14
#define JSYNC_NTZ 8
#define JSYNC_NC0_MAX 8
#define JSYNC_CH0_MAX 16

static const int jsync_is13[13] = {
    0, 2, 2, 3, 0, 0, 3, 2, 1, 3, 1, 2, 0
};

struct wsjtx_jttysync {
    int nsps;
    int nss;
    int nchunk;
    int nchunk6;
    int nana;
    int nframe6;
    int ntstep;
    int ntgrid;
    int nfft2;
    int nh2;
    float df2;
    float dt;
    int nfa;
    int nfb;
    float f0;
    float ftol;
    int ch0_ja[JSYNC_CH0_MAX];
    int ch0_jb[JSYNC_CH0_MAX];
    int n_ch0_ok;
    wsjtx_fft_cc_t *ana_fwd;
    wsjtx_fft_cc_t *ana_bwd;
    wsjtx_fft_cc_t *full_plan;
    wsjtx_fft_cc_t *chirp_plan;
    int chirp_size;
    wsjtx_complex_f *c0;
    wsjtx_complex_f *c1;
    wsjtx_complex_f *tmp;
    wsjtx_complex_f *full_in;
    wsjtx_complex_f *full_out;
    wsjtx_complex_f *csync;
    wsjtx_complex_f *ctones;
    float *s0;
    float *s0ch0;
    float *col_peak;
    int *col_bin;
    wsjtx_complex_f *chirp_w;
    wsjtx_complex_f *chirp_kernel;
    wsjtx_complex_f *chirp_in;
    wsjtx_complex_f *chirp_spec;
    wsjtx_complex_f *chirp_inv;
};

static int jsync_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

static int jsync_nchan(int span)
{
    int nchan = jsync_nint((float)span / 300.0f);

    if (nchan > 16)
        nchan = 16;
    if (nchan < 2)
        nchan = 2;
    return nchan;
}

static float jsync_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

static void jsync_twkfreq(const wsjtx_complex_f *c3,
    wsjtx_complex_f *c4, int npts, float fsample,
    const float *a)
{
    float w_re = 1.0f;
    float w_im = 0.0f;
    float x0 = 0.5f * (float)(npts + 1);
    float s = 2.0f / (float)npts;
    int i;

    for (i = 0; i < npts; i++) {
        float x = s * ((float)(i + 1) - x0);
        float p2 = 1.5f * x * x - 0.5f;
        float dphi = (a[0] + x * a[1] + p2 * a[2]) *
            (6.283185307f / fsample);
        float step_re = cosf(dphi);
        float step_im = sinf(dphi);
        float nre = w_re * step_re - w_im * step_im;
        float nim = w_re * step_im + w_im * step_re;

        w_re = nre;
        w_im = nim;
        c4[i].re = w_re * c3[i].re - w_im * c3[i].im;
        c4[i].im = w_re * c3[i].im + w_im * c3[i].re;
    }
}

wsjtx_jttysync_t *wsjtx_jttysync_alloc(int nsps, int nchunk)
{
    wsjtx_jttysync_t *sync;
    int nss = nsps / 2;
    int nframe6 = 59 * nss;
    int ntstep = nframe6 / 4;
    int ntgrid = ntstep / 12;
    int nana;
    int i;

    if (nsps < JSYNC_NSPS_MIN || nsps > JSYNC_NSPS_MAX ||
        nchunk <= 0)
        return NULL;
    nana = 1;
    {
        int exp = jsync_nint(logf((float)nchunk) /
            logf(2.0f) + 0.5f);

        for (i = 0; i < exp; i++)
            nana *= 2;
    }
    if (nana < 2)
        return NULL;
    sync = calloc(1, sizeof(*sync));
    if (sync == NULL)
        return NULL;
    sync->nsps = nsps;
    sync->nss = nss;
    sync->nchunk = nchunk;
    sync->nchunk6 = nchunk / 2;
    sync->nana = nana;
    sync->nframe6 = nframe6;
    sync->ntstep = ntstep;
    sync->ntgrid = ntgrid;
    sync->nfft2 = nana / 2;
    sync->nh2 = JSYNC_NFFT / 2;
    sync->df2 = 6000.0f / (float)JSYNC_NFFT;
    sync->dt = 1.0f / 6000.0f;
    sync->ana_fwd = wsjtx_fft_cc_alloc(nana);
    sync->ana_bwd = wsjtx_fft_cc_alloc(nana / 2);
    sync->full_plan = wsjtx_fft_cc_alloc(JSYNC_NFFT);
    sync->c0 = malloc(sizeof(*sync->c0) * (size_t)nana);
    sync->c1 = malloc(sizeof(*sync->c1) *
        (size_t)sync->nchunk6);
    sync->tmp = malloc(sizeof(*sync->tmp) * (size_t)nana);
    sync->full_in = malloc(sizeof(*sync->full_in) *
        JSYNC_NFFT);
    sync->full_out = malloc(sizeof(*sync->full_out) *
        JSYNC_NFFT);
    sync->csync = malloc(sizeof(*sync->csync) *
        (size_t)(JSYNC_NSYNC_SYM * nss));
    sync->ctones = malloc(sizeof(*sync->ctones) *
        (size_t)(nss * 4));
    sync->s0 = malloc(sizeof(*sync->s0) *
        (size_t)(sync->nh2 + 1) * (size_t)(ntgrid + 1));
    sync->s0ch0 = malloc(sizeof(*sync->s0ch0) *
        (size_t)(sync->nh2 + 1) * (size_t)(ntgrid + 1));
    sync->col_peak = malloc(sizeof(*sync->col_peak) *
        (size_t)(ntgrid + 1));
    sync->col_bin = malloc(sizeof(*sync->col_bin) *
        (size_t)(ntgrid + 1));
    sync->chirp_w = malloc(sizeof(*sync->chirp_w) *
        (size_t)(JSYNC_NSYNC_SYM * nss));
    sync->chirp_kernel = malloc(sizeof(*sync->chirp_kernel) *
        (JSYNC_NFFT / 2));
    sync->chirp_in = malloc(sizeof(*sync->chirp_in) *
        (JSYNC_NFFT / 2));
    sync->chirp_spec = malloc(sizeof(*sync->chirp_spec) *
        (JSYNC_NFFT / 2));
    sync->chirp_inv = malloc(sizeof(*sync->chirp_inv) *
        (JSYNC_NFFT / 2));
    if (sync->ana_fwd == NULL || sync->ana_bwd == NULL ||
        sync->full_plan == NULL || sync->c0 == NULL ||
        sync->c1 == NULL || sync->tmp == NULL ||
        sync->full_in == NULL || sync->full_out == NULL ||
        sync->csync == NULL || sync->ctones == NULL ||
        sync->s0 == NULL || sync->s0ch0 == NULL ||
        sync->col_peak == NULL || sync->col_bin == NULL ||
        sync->chirp_w == NULL || sync->chirp_kernel == NULL ||
        sync->chirp_in == NULL || sync->chirp_spec == NULL ||
        sync->chirp_inv == NULL) {
        wsjtx_jttysync_free(sync);
        return NULL;
    }
    {
        float twopi = 8.0f * atanf(1.0f);
        float dt = 1.0f / 6000.0f;
        float baud = 6000.0f / (float)nss;
        float phi = 0.0f;
        int k = 0;
        int si;
        int j;

        for (si = 0; si < JSYNC_NSYNC_SYM; si++) {
            float dphi = twopi * baud *
                (float)jsync_is13[si] * dt;

            for (j = 0; j < nss; j++) {
                sync->csync[k].re = cosf(phi);
                sync->csync[k].im = sinf(phi);
                k++;
                phi += dphi;
            }
        }
    }
    {
        float twopi = 6.283185307179586f;
        int tone, j;

        for (tone = 0; tone < 4; tone++) {
            float phi = 0.0f;
            float dphi = (float)tone * twopi / (float)nss;

            for (j = 0; j < nss; j++) {
                sync->ctones[(size_t)j * 4 + tone].re =
                    cosf(phi);
                sync->ctones[(size_t)j * 4 + tone].im =
                    sinf(phi);
                phi += dphi;
            }
        }
    }
    return sync;
}

void wsjtx_jttysync_free(wsjtx_jttysync_t *sync)
{
    if (sync == NULL)
        return;
    wsjtx_fft_cc_free(sync->ana_fwd);
    wsjtx_fft_cc_free(sync->ana_bwd);
    wsjtx_fft_cc_free(sync->full_plan);
    wsjtx_fft_cc_free(sync->chirp_plan);
    free(sync->c0);
    free(sync->c1);
    free(sync->tmp);
    free(sync->full_in);
    free(sync->full_out);
    free(sync->csync);
    free(sync->ctones);
    free(sync->s0);
    free(sync->s0ch0);
    free(sync->col_peak);
    free(sync->col_bin);
    free(sync->chirp_w);
    free(sync->chirp_kernel);
    free(sync->chirp_in);
    free(sync->chirp_spec);
    free(sync->chirp_inv);
    free(sync);
}

wsjtx_complex_f *wsjtx_jttysync_base(wsjtx_jttysync_t *sync)
{
    return sync->c0;
}

static void jsync_search_window(float fc, float fwid,
    int nfa, int nfb, int constrain, float df,
    int first_bin, int last_bin, int *ja, int *jb,
    int *usable)
{
    *ja = first_bin;
    *jb = last_bin;
    *usable = 0;
    if (df <= 0.0f || fwid < 0.0f ||
        first_bin > last_bin)
        return;
    if (constrain) {
        if (nfa > nfb)
            return;
        if (fc < (float)nfa)
            fc = (float)nfa;
        if (fc > (float)nfb)
            fc = (float)nfb;
    }
    *ja = first_bin;
    {
        int lo = (int)((fc - fwid) / df);

        if (lo > *ja)
            *ja = lo;
    }
    *jb = last_bin;
    {
        int hi = (int)((fc + fwid) / df);

        if (hi < *jb)
            *jb = hi;
    }
    if (constrain) {
        int glo = (int)ceilf((float)nfa / df);
        int ghi = (int)floorf((float)nfb / df);

        if (glo > *ja)
            *ja = glo;
        if (ghi < *jb)
            *jb = ghi;
    }
    *usable = *ja <= *jb;
}

static void jsync_channel_window(const wsjtx_jttysync_t *sync,
    int ichan, float *fc, float *fwid)
{
    int nchan;
    int span;

    if (ichan == 0) {
        *fc = sync->f0;
        *fwid = sync->ftol;
        return;
    }
    span = sync->nfb - sync->nfa;
    nchan = jsync_nchan(span);
    *fwid = 0.5f * (float)span / (float)nchan;
    *fc = (float)sync->nfa +
        (float)(2 * ichan - 1) * *fwid;
    *fwid = *fwid + 10.0f;
}

static void jsync_analytic(wsjtx_jttysync_t *sync,
    const int16_t *iwave)
{
    float fac = 2.0f / (32767.0f * (float)sync->nana);
    int i;

    for (i = 0; i < sync->nchunk; i++) {
        sync->c0[i].re = fac * (float)iwave[i];
        sync->c0[i].im = 0.0f;
    }
    for (i = sync->nchunk; i < sync->nana; i++) {
        sync->c0[i].re = 0.0f;
        sync->c0[i].im = 0.0f;
    }
    wsjtx_fft_cc_forward(sync->ana_fwd, sync->c0, sync->tmp);
    for (i = sync->nfft2 / 2 + 1; i < sync->nfft2; i++) {
        sync->tmp[i].re = 0.0f;
        sync->tmp[i].im = 0.0f;
    }
    sync->tmp[0].re *= 0.5f;
    sync->tmp[0].im *= 0.5f;
    wsjtx_fft_cc_backward(sync->ana_bwd, sync->tmp, sync->c0);
    for (i = sync->nchunk6; i < sync->nana; i++) {
        sync->c0[i].re = 0.0f;
        sync->c0[i].im = 0.0f;
    }
}

static void jsync_build_chirp(wsjtx_jttysync_t *sync,
    int first_sync_bin, int last_sync_bin,
    int first_output_bin, int output_count, int chirp_nfft)
{
    double twopi = 8.0 * atan(1.0);
    int nsync = JSYNC_NSYNC_SYM * sync->nss;
    float chirp_scale = 1.0f / (float)chirp_nfft;
    int dmax = nsync > output_count ? nsync : output_count;
    int i0;
    int istep = 0;
    int d;
    int i;

    if (sync->chirp_plan == NULL ||
        sync->chirp_size != chirp_nfft) {
        wsjtx_fft_cc_free(sync->chirp_plan);
        sync->chirp_plan = wsjtx_fft_cc_alloc(chirp_nfft);
        sync->chirp_size = chirp_nfft;
    }
    for (i = 0; i < nsync; i++) {
        double fob = (double)first_output_bin;
        double phase = -twopi *
            (fob * (double)i + (double)i * (double)i / 2.0) /
            (double)JSYNC_NFFT;
        float w_re = (float)cos(phase);
        float w_im = (float)sin(phase);
        float s_re = sync->csync[i].re;
        float s_im = -sync->csync[i].im;

        sync->chirp_w[i].re = s_re * w_re - s_im * w_im;
        sync->chirp_w[i].im = s_re * w_im + s_im * w_re;
    }
    for (i = 0; i < chirp_nfft; i++) {
        sync->chirp_in[i].re = 0.0f;
        sync->chirp_in[i].im = 0.0f;
    }
    for (d = 0; d < dmax; d++) {
        double phase = twopi * (double)d * (double)d / 2.0 /
            (double)JSYNC_NFFT;
        float k_re = (float)cos(phase);
        float k_im = (float)sin(phase);

        if (d < output_count) {
            sync->chirp_in[d].re = k_re;
            sync->chirp_in[d].im = k_im;
        }
        if (d > 0 && d < nsync) {
            sync->chirp_in[chirp_nfft - d].re = k_re;
            sync->chirp_in[chirp_nfft - d].im = k_im;
        }
    }
    wsjtx_fft_cc_forward(sync->chirp_plan, sync->chirp_in,
        sync->chirp_spec);
    for (i = 0; i < chirp_nfft; i++)
        sync->chirp_kernel[i] = sync->chirp_spec[i];
    for (i0 = 0; i0 <= sync->ntstep; i0 += 12) {
        float p0;
        float p1;
        float p2;
        float p3;
        int j;

        for (i = 0; i < chirp_nfft; i++) {
            sync->chirp_in[i].re = 0.0f;
            sync->chirp_in[i].im = 0.0f;
        }
        for (i = 0; i < nsync; i++) {
            sync->chirp_in[i].re =
                sync->chirp_w[i].re * sync->c0[i0 + i].re -
                sync->chirp_w[i].im * sync->c0[i0 + i].im;
            sync->chirp_in[i].im =
                sync->chirp_w[i].re * sync->c0[i0 + i].im +
                sync->chirp_w[i].im * sync->c0[i0 + i].re;
        }
        wsjtx_fft_cc_forward(sync->chirp_plan, sync->chirp_in,
            sync->chirp_spec);
        for (i = 0; i < chirp_nfft; i++) {
            float a_re = sync->chirp_spec[i].re;
            float a_im = sync->chirp_spec[i].im;

            sync->chirp_spec[i].re =
                a_re * sync->chirp_kernel[i].re -
                a_im * sync->chirp_kernel[i].im;
            sync->chirp_spec[i].im =
                a_re * sync->chirp_kernel[i].im +
                a_im * sync->chirp_kernel[i].re;
        }
        wsjtx_fft_cc_backward(sync->chirp_plan,
            sync->chirp_spec, sync->chirp_inv);
        {
            float c0re = sync->chirp_inv[0].re * chirp_scale;
            float c0im = sync->chirp_inv[0].im * chirp_scale;
            float c1re = sync->chirp_inv[1].re * chirp_scale;
            float c1im = sync->chirp_inv[1].im * chirp_scale;
            float c2re = sync->chirp_inv[2].re * chirp_scale;
            float c2im = sync->chirp_inv[2].im * chirp_scale;
            float c3re = sync->chirp_inv[3].re * chirp_scale;
            float c3im = sync->chirp_inv[3].im * chirp_scale;

            p0 = c0re * c0re + c0im * c0im;
            p1 = c1re * c1re + c1im * c1im;
            p2 = c2re * c2re + c2im * c2im;
            p3 = c3re * c3re + c3im * c3im;
        }
        for (j = first_sync_bin; j <= last_sync_bin; j++) {
            float c4re = sync->chirp_inv[j - first_sync_bin +
                    4].re * chirp_scale;
            float c4im = sync->chirp_inv[j - first_sync_bin +
                    4].im * chirp_scale;
            float p4 = c4re * c4re + c4im * c4im;

            sync->s0[(size_t)j * (sync->ntgrid + 1) + istep] =
                p0 + 2.0f * p1 + 3.0f * p2 + 2.0f * p3 + p4;
            p0 = p1;
            p1 = p2;
            p2 = p3;
            p3 = p4;
        }
        istep++;
    }
}

static void jsync_build_full(wsjtx_jttysync_t *sync,
    int first_sync_bin, int last_sync_bin)
{
    int nsync = JSYNC_NSYNC_SYM * sync->nss;
    int i0;
    int istep = 0;
    int i;

    for (i0 = 0; i0 <= sync->ntstep; i0 += 12) {
        float cz_re;
        float cz_im;
        float p0;
        float p1;
        float p2;
        float p3;
        int j;

        for (i = 0; i < JSYNC_NFFT; i++) {
            sync->full_in[i].re = 0.0f;
            sync->full_in[i].im = 0.0f;
        }
        for (i = 0; i < nsync; i++) {
            float s_re = sync->csync[i].re;
            float s_im = -sync->csync[i].im;

            sync->full_in[i].re =
                s_re * sync->c0[i0 + i].re -
                s_im * sync->c0[i0 + i].im;
            sync->full_in[i].im =
                s_re * sync->c0[i0 + i].im +
                s_im * sync->c0[i0 + i].re;
        }
        wsjtx_fft_cc_forward(sync->full_plan, sync->full_in,
            sync->full_out);
        cz_re = sync->full_out[first_sync_bin - 2].re;
        cz_im = sync->full_out[first_sync_bin - 2].im;
        p0 = cz_re * cz_re + cz_im * cz_im;
        cz_re = sync->full_out[first_sync_bin - 1].re;
        cz_im = sync->full_out[first_sync_bin - 1].im;
        p1 = cz_re * cz_re + cz_im * cz_im;
        cz_re = sync->full_out[first_sync_bin].re;
        cz_im = sync->full_out[first_sync_bin].im;
        p2 = cz_re * cz_re + cz_im * cz_im;
        cz_re = sync->full_out[first_sync_bin + 1].re;
        cz_im = sync->full_out[first_sync_bin + 1].im;
        p3 = cz_re * cz_re + cz_im * cz_im;
        for (j = first_sync_bin; j <= last_sync_bin; j++) {
            float c4re = sync->full_out[j + 2].re;
            float c4im = sync->full_out[j + 2].im;
            float p4 = c4re * c4re + c4im * c4im;

            sync->s0[(size_t)j * (sync->ntgrid + 1) + istep] =
                p0 + 2.0f * p1 + 3.0f * p2 + 2.0f * p3 + p4;
            p0 = p1;
            p1 = p2;
            p2 = p3;
            p3 = p4;
        }
        istep++;
    }
}

static void jsync_build_surface(wsjtx_jttysync_t *sync)
{
    int nchan;
    int span;
    int ichan;
    int first_sync_bin;
    int last_sync_bin;
    int ja;
    int jb;
    int usable;

    span = sync->nfb - sync->nfa;
    nchan = jsync_nchan(span);
    first_sync_bin = sync->nh2 - 2;
    last_sync_bin = 3;
    for (ichan = 0; ichan <= nchan; ichan++) {
        float fc;
        float fwid;

        jsync_channel_window(sync, ichan, &fc, &fwid);
        jsync_search_window(fc, fwid, sync->nfa, sync->nfb,
            ichan != 0, sync->df2, 3, sync->nh2 - 2, &ja, &jb,
            &usable);
        if (!usable)
            continue;
        if (ja < first_sync_bin)
            first_sync_bin = ja;
        if (jb > last_sync_bin)
            last_sync_bin = jb;
    }
    {
        int first_output_bin = first_sync_bin - 2;
        int output_count = last_sync_bin - first_sync_bin + 5;
        int conv = JSYNC_NSYNC_SYM * sync->nss + output_count -
            1;
        int chirp_nfft = 1;
        int use_chirp;

        while (chirp_nfft < conv)
            chirp_nfft *= 2;
        use_chirp = output_count > 0 &&
            chirp_nfft < JSYNC_NFFT &&
            chirp_nfft <= JSYNC_NFFT / 2;
        if (use_chirp) {
            if (sync->chirp_plan == NULL ||
                sync->chirp_size != chirp_nfft) {
                wsjtx_fft_cc_free(sync->chirp_plan);
                sync->chirp_plan =
                    wsjtx_fft_cc_alloc(chirp_nfft);
                sync->chirp_size = chirp_nfft;
            }
            if (sync->chirp_plan == NULL)
                use_chirp = 0;
        }
        if (use_chirp)
            jsync_build_chirp(sync, first_sync_bin,
                last_sync_bin, first_output_bin, output_count,
                chirp_nfft);
        else
            jsync_build_full(sync, first_sync_bin,
                last_sync_bin);
    }
}

static void jsync_refresh_peaks(wsjtx_jttysync_t *sync,
    int first_col, int last_col, int use_ch0, int ja, int jb,
    int use_bins)
{
    int col;

    if (first_col < 0)
        first_col = 0;
    if (last_col > sync->ntgrid)
        last_col = sync->ntgrid;
    for (col = first_col; col <= last_col; col++) {
        float *s = use_ch0 ? sync->s0ch0 : sync->s0;
        int bin;

        if (use_bins &&
            (sync->col_bin[col] < ja ||
                sync->col_bin[col] > jb))
            continue;
        sync->col_peak[col] = -FLT_MAX;
        sync->col_bin[col] = ja;
        for (bin = ja; bin <= jb; bin++) {
            float v = s[(size_t)bin * (sync->ntgrid + 1) +
                col];

            if (v > sync->col_peak[col]) {
                sync->col_peak[col] = v;
                sync->col_bin[col] = bin;
            }
        }
    }
}

static void jsync_mix_candidate(wsjtx_jttysync_t *sync,
    float f1, int first, int symbol_count)
{
    if (first < 0) {
        float a[3] = { -f1, 0.0f, 0.0f };

        jsync_twkfreq(sync->c0, sync->c1, sync->nchunk6,
            6000.0f, a);
        return;
    }
    if (first >= sync->nchunk6)
        return;
    {
        float step_re;
        float step_im;
        float osc_re = 1.0f;
        float osc_im = 0.0f;
        int available = symbol_count;
        int room = (sync->nchunk6 - first) / sync->nss;
        int last;
        int i;

        if (room < available)
            available = room;
        last = first + available * sync->nss;
        {
            float phase = -f1 * 6.283185307f / 6000.0f;

            step_re = cosf(phase);
            step_im = sinf(phase);
        }
        for (i = 0; i < first; i++) {
            float nre = osc_re * step_re - osc_im * step_im;
            float nim = osc_re * step_im + osc_im * step_re;

            osc_re = nre;
            osc_im = nim;
        }
        for (i = first; i < last; i++) {
            float nre = osc_re * step_re - osc_im * step_im;
            float nim = osc_re * step_im + osc_im * step_re;

            osc_re = nre;
            osc_im = nim;
            sync->c1[i].re =
                osc_re * sync->c0[i].re - osc_im * sync->c0[i].im;
            sync->c1[i].im =
                osc_re * sync->c0[i].im + osc_im * sync->c0[i].re;
        }
    }
}

static void jsync_peakup(wsjtx_jttysync_t *sync, float *f1,
    float *xdt)
{
    int npsync = JSYNC_NSYNC_SYM * sync->nss;
    wsjtx_complex_f qstep[JSYNC_NSYNC_SYM];
    wsjtx_complex_f zcur[JSYNC_NSYNC_SYM] = { { 0.0f, 0.0f } };
    wsjtx_complex_f zbest[JSYNC_NSYNC_SYM] = { { 0.0f, 0.0f } };
    float a[3];
    float pmax = 0.0f;
    float fpk = 0.0f;
    float xdtpk = 0.0f;
    int ia;
    int ib;
    int idf;
    int i0;
    int i;

    for (i = 0; i < JSYNC_NSYNC_SYM; i++) {
        int istart = i * sync->nss;
        float a_re = sync->csync[istart + 4].re;
        float a_im = sync->csync[istart + 4].im;
        float b_re = sync->csync[istart].re;
        float b_im = -sync->csync[istart].im;

        qstep[i].re = a_re * b_re - a_im * b_im;
        qstep[i].im = a_re * b_im + a_im * b_re;
    }
    ia = jsync_nint((*xdt - 0.004f) / sync->dt);
    if (ia < 0)
        ia = 0;
    ib = sync->nchunk6 - npsync;
    {
        int hi = jsync_nint((*xdt + 0.004f) / sync->dt);

        if (hi < ib)
            ib = hi;
    }
    for (idf = -5; idf <= 5; idf++) {
        a[0] = -*f1 + 0.5f * (float)idf;
        a[1] = 0.0f;
        a[2] = 0.0f;
        jsync_twkfreq(sync->c0, sync->c1, ib + npsync,
            6000.0f, a);
        if (ia <= ib) {
            for (i = 0; i < JSYNC_NSYNC_SYM; i++) {
                int istart = i * sync->nss;
                int iend = istart + sync->nss - 1;
                float sum_re = 0.0f;
                float sum_im = 0.0f;
                int k;

                for (k = istart; k <= iend; k++) {
                    float s_re = sync->csync[k].re;
                    float s_im = -sync->csync[k].im;

                    sum_re += s_re * sync->c1[ia + k].re -
                        s_im * sync->c1[ia + k].im;
                    sum_im += s_re * sync->c1[ia + k].im +
                        s_im * sync->c1[ia + k].re;
                }
                zcur[i].re = sum_re;
                zcur[i].im = sum_im;
            }
        }
        for (i0 = ia; i0 <= ib; i0 += 4) {
            if (ia <= ib) {
                float p = 0.0f;

                for (i = 0; i < JSYNC_NSYNC_SYM; i++)
                    p += zcur[i].re * zcur[i].re +
                        zcur[i].im * zcur[i].im;
                if (p > pmax) {
                    pmax = p;
                    fpk = -a[0];
                    xdtpk = (float)i0 * sync->dt;
                    for (i = 0; i < JSYNC_NSYNC_SYM; i++)
                        zbest[i] = zcur[i];
                }
                if (i0 + 4 <= ib) {
                    for (i = 0; i < JSYNC_NSYNC_SYM; i++) {
                        int istart = i * sync->nss;
                        float z_re = 0.0f;
                        float z_im = 0.0f;
                        float d_re;
                        float d_im;
                        int r;

                        for (r = 0; r < 4; r++) {
                            float s_re =
                                sync->csync[istart + r].re;
                            float s_im =
                                -sync->csync[istart + r].im;

                            z_re += s_re *
                                sync->c1[i0 + istart + r]
                                    .re -
                                s_im * sync->c1[i0 + istart +
                                    r].im;
                            z_im += s_re *
                                sync->c1[i0 + istart + r]
                                    .im +
                                s_im * sync->c1[i0 + istart +
                                    r].re;
                        }
                        d_re = zcur[i].re - z_re;
                        d_im = zcur[i].im - z_im;
                        zcur[i].re = qstep[i].re * d_re -
                            qstep[i].im * d_im;
                        zcur[i].im = qstep[i].re * d_im +
                            qstep[i].im * d_re;
                        z_re = 0.0f;
                        z_im = 0.0f;
                        for (r = 0; r < 4; r++) {
                            float s_re = sync->csync[istart +
                                sync->nss - 4 + r].re;
                            float s_im = -sync->csync[istart +
                                sync->nss - 4 + r].im;

                            z_re += s_re * sync->c1[i0 +
                                istart + sync->nss + r].re -
                                s_im * sync->c1[i0 + istart +
                                    sync->nss + r].im;
                            z_im += s_re * sync->c1[i0 +
                                istart + sync->nss + r].im +
                                s_im * sync->c1[i0 + istart +
                                    sync->nss + r].re;
                        }
                        zcur[i].re += z_re;
                        zcur[i].im += z_im;
                    }
                }
            }
        }
    }
    if (pmax > 0.0f) {
        float twopi = 6.283185307179586f;
        float pi = 3.141592653589793f;
        float tsym = (float)sync->nss / 6000.0f;
        float phase[JSYNC_NSYNC_SYM];
        float uw[JSYNC_NSYNC_SYM];
        float xm = 6.0f;
        float ym = 0.0f;
        float sxy = 0.0f;
        float sxx = 0.0f;
        float slope;
        float intercept;
        float resid_rms = 0.0f;
        float dfhz;

        for (i = 0; i < JSYNC_NSYNC_SYM; i++)
            phase[i] = atan2f(zbest[i].im, zbest[i].re);
        uw[0] = phase[0];
        for (i = 1; i < JSYNC_NSYNC_SYM; i++) {
            float dphi = phase[i] - phase[i - 1];

            while (dphi > pi)
                dphi -= twopi;
            while (dphi < -pi)
                dphi += twopi;
            uw[i] = uw[i - 1] + dphi;
        }
        for (i = 0; i < JSYNC_NSYNC_SYM; i++)
            ym += uw[i];
        ym /= 13.0f;
        for (i = 0; i < JSYNC_NSYNC_SYM; i++) {
            float dx = (float)i - xm;
            float dy = uw[i] - ym;

            sxy += dx * dy;
            sxx += dx * dx;
        }
        slope = sxy / sxx;
        intercept = ym - slope * xm;
        for (i = 0; i < JSYNC_NSYNC_SYM; i++) {
            float resid = uw[i] - (slope * (float)i +
                intercept);

            resid_rms += resid * resid;
        }
        resid_rms = sqrtf(resid_rms / 13.0f);
        dfhz = slope / (twopi * tsym);
        {
            float adf = dfhz < 0.0f ? -dfhz : dfhz;

            if (resid_rms < 1.0f && adf <= 0.5f) {
                float tot_re = 0.0f;
                float tot_im = 0.0f;

                for (i = 0; i < JSYNC_NSYNC_SYM; i++) {
                    float ang = -(slope * (float)i);
                    float c_re = cosf(ang);
                    float c_im = sinf(ang);

                    tot_re += zbest[i].re * c_re -
                        zbest[i].im * c_im;
                    tot_im += zbest[i].re * c_im +
                        zbest[i].im * c_re;
                }
                fpk += dfhz;
                pmax = tot_re * tot_re + tot_im * tot_im;
            }
        }
    }
    *f1 = fpk;
    *xdt = xdtpk;
}

static void jsync_gate(wsjtx_jttysync_t *sync, float f1,
    float xdt, int *nsync, float *snrdb, float *pt_out,
    float *pa_out, int *irx_out)
{
    float pwrs[JSYNC_NSYNC_SYM][4];
    int irx[JSYNC_NSYNC_SYM];
    int i0;
    int j;

    for (j = 0; j < JSYNC_NSYNC_SYM; j++) {
        irx[j] = 0;
        pwrs[j][0] = 0.0f;
        pwrs[j][1] = 0.0f;
        pwrs[j][2] = 0.0f;
        pwrs[j][3] = 0.0f;
    }
    i0 = jsync_nint(xdt / sync->dt);
    jsync_mix_candidate(sync, f1, i0, JSYNC_NSYNC_SYM);
    for (j = 0; j < JSYNC_NSYNC_SYM; j++) {
        int base = i0 + j * sync->nss;
        int tone;

        if (base + sync->nss > sync->nchunk6)
            break;
        for (tone = 0; tone < 4; tone++) {
            float sum_re = 0.0f;
            float sum_im = 0.0f;
            int k;

            for (k = 0; k < sync->nss; k++) {
                float t_re =
                    sync->ctones[(size_t)k * 4 + tone].re;
                float t_im =
                    sync->ctones[(size_t)k * 4 + tone].im;
                float c_re = sync->c1[base + k].re;
                float c_im = sync->c1[base + k].im;

                sum_re += t_re * c_re + t_im * c_im;
                sum_im += t_re * c_im - t_im * c_re;
            }
            pwrs[j][tone] = sum_re * sum_re + sum_im * sum_im;
        }
        irx[j] = 0;
        for (tone = 1; tone < 4; tone++) {
            if (pwrs[j][tone] > pwrs[j][irx[j]])
                irx[j] = tone;
        }
    }
    {
        float pt = 0.0f;
        float pa = 0.0f;
        int ns = 0;

        for (j = 0; j < JSYNC_NSYNC_SYM; j++) {
            int tone;

            for (tone = 0; tone < 4; tone++)
                pa += pwrs[j][tone];
            pt += pwrs[j][jsync_is13[j]];
            if (irx[j] == jsync_is13[j])
                ns++;
        }
        *nsync = ns;
        *pt_out = pt;
        *pa_out = pa;
        for (j = 0; j < JSYNC_NSYNC_SYM; j++)
            irx_out[j] = irx[j];
        *snrdb = -99.9f;
        {
            float pn = (pa - pt) / 3.0f;

            if (pn > 0.0f)
                *snrdb = jsync_db(pt / pn);
        }
    }
}

void wsjtx_jttysync_load(wsjtx_jttysync_t *sync,
    const int16_t *iwave, int nfa, int nfb, float f0,
    float ftol)
{
    sync->nfa = nfa;
    sync->nfb = nfb;
    sync->f0 = f0;
    sync->ftol = ftol;
    sync->n_ch0_ok = 0;
    jsync_analytic(sync, iwave);
    jsync_build_surface(sync);
}

void wsjtx_jttysync_refresh(wsjtx_jttysync_t *sync)
{
    jsync_build_surface(sync);
}

void wsjtx_jttysync_record_ch0(wsjtx_jttysync_t *sync,
    float f1)
{
    int bin = jsync_nint(f1 / sync->df2);

    if (sync->n_ch0_ok >= JSYNC_CH0_MAX)
        return;
    sync->ch0_ja[sync->n_ch0_ok] = bin - JSYNC_NFZ;
    sync->ch0_jb[sync->n_ch0_ok] = bin + JSYNC_NFZ;
    sync->n_ch0_ok++;
}

int wsjtx_jttysync_channel(wsjtx_jttysync_t *sync, int ichan,
    int nc, float smin, wsjtx_jttycand_t *cand, int maxcand)
{
    return wsjtx_jttysync_channel_cb(sync, ichan, nc, smin,
        cand, maxcand, NULL, NULL);
}

int wsjtx_jttysync_channel_cb(wsjtx_jttysync_t *sync,
    int ichan, int nc, float smin,
    wsjtx_jttycand_t *cand, int maxcand,
    wsjtx_jttysync_pickcb cb, void *ctx)
{
    float fc;
    float fwid;
    int ja;
    int jb;
    int usable;
    int nc0;
    int ic;
    int n = 0;
    int col;

    (void)smin;
    jsync_channel_window(sync, ichan, &fc, &fwid);
    jsync_search_window(fc, fwid, sync->nfa, sync->nfb,
        ichan != 0, sync->df2, 3, sync->nh2 - 2, &ja, &jb,
        &usable);
    if (!usable)
        return 0;
    if (ichan != 0 && sync->n_ch0_ok > 0) {
        int k;

        for (k = 0; k < sync->n_ch0_ok; k++) {
            int xa = ja > sync->ch0_ja[k] ? ja :
                sync->ch0_ja[k];
            int xb = jb < sync->ch0_jb[k] ? jb :
                sync->ch0_jb[k];
            int bin;

            for (bin = xa; bin <= xb; bin++) {
                for (col = 0; col <= sync->ntgrid; col++)
                    sync->s0[(size_t)bin * (sync->ntgrid + 1) +
                        col] = 0.0f;
            }
        }
    }
    if (ichan == 0) {
        int bin;

        for (bin = 0; bin <= sync->nh2; bin++) {
            for (col = 0; col <= sync->ntgrid; col++)
                sync->s0ch0[(size_t)bin * (sync->ntgrid + 1) +
                    col] =
                    sync->s0[(size_t)bin * (sync->ntgrid + 1) +
                        col];
        }
    }
    nc0 = nc;
    if (ichan == 0) {
        nc0 = jsync_nint(fwid / ((float)JSYNC_NFZ * sync->df2));
        if (nc0 > JSYNC_NC0_MAX)
            nc0 = JSYNC_NC0_MAX;
        if (nc0 < 2)
            nc0 = 2;
    }
    jsync_refresh_peaks(sync, 0, sync->ntgrid, ichan == 0,
        ja, jb, 0);
    for (ic = 1; ic <= nc0; ic++) {
        int ncol;
        int nrow;
        float f1;
        float xdt;
        int nsync;
        float snrdb;
        int b0;
        int b1;
        int c0;
        int c1;
        int bin;

        ncol = 0;
        for (col = 1; col <= sync->ntgrid; col++) {
            if (sync->col_peak[col] > sync->col_peak[ncol])
                ncol = col;
        }
        nrow = sync->col_bin[ncol] - ja + 1;
        f1 = (float)(nrow - 1 + ja) * sync->df2;
        xdt = (float)ncol * sync->dt * 12.0f;
        b0 = ja > nrow - JSYNC_NFZ + ja ? ja :
            nrow - JSYNC_NFZ + ja;
        b1 = jb < nrow + JSYNC_NFZ + ja ? jb :
            nrow + JSYNC_NFZ + ja;
        c0 = 0 > ncol + 1 - JSYNC_NTZ ? 0 : ncol + 1 - JSYNC_NTZ;
        c1 = sync->ntgrid < ncol + 1 + JSYNC_NTZ ?
            sync->ntgrid :
            ncol + 1 + JSYNC_NTZ;
        if (ichan == 0) {
            for (bin = b0; bin <= b1; bin++) {
                for (col = c0; col <= c1; col++)
                    sync->s0ch0[(size_t)bin *
                        (sync->ntgrid + 1) + col] = -FLT_MAX;
            }
        } else {
            for (bin = b0; bin <= b1; bin++) {
                for (col = c0; col <= c1; col++)
                    sync->s0[(size_t)bin * (sync->ntgrid + 1) +
                        col] = 0.0f;
            }
        }
        jsync_refresh_peaks(sync, c0, c1, ichan == 0, ja, jb,
            1);
        if (ichan == 0)
            jsync_peakup(sync, &f1, &xdt);
        if (n >= maxcand)
            break;
        jsync_gate(sync, f1, xdt, &nsync, &snrdb,
            &cand[n].pt, &cand[n].pa, cand[n].irxsync);
        cand[n].ichan = ichan;
        cand[n].ic = ic;
        cand[n].nsync = nsync;
        cand[n].f1 = f1;
        cand[n].xdt = xdt;
        cand[n].snrdb = snrdb;
        n++;
        if (cb != NULL)
            cb(ctx, &cand[n - 1]);
    }
    return n;
}

void wsjtx_jttysync_window(const wsjtx_jttysync_t *sync,
    int ichan, float *fc, float *fwid)
{
    jsync_channel_window(sync, ichan, fc, fwid);
}

int wsjtx_jttysync_sweep(wsjtx_jttysync_t *sync,
    const int16_t *iwave, int nfa, int nfb, float f0,
    float ftol, float smin, wsjtx_jttycand_t *cand,
    int maxcand)
{
    int span;
    int nchan;
    int ichan;
    int n = 0;
    long sum = 0;
    int i;

    for (i = 0; i < sync->nchunk; i++)
        sum += iwave[i] < 0 ? -(long)iwave[i] :
            (long)iwave[i];
    if (sum == 0)
        return 0;
    wsjtx_jttysync_load(sync, iwave, nfa, nfb, f0, ftol);
    n += wsjtx_jttysync_channel(sync, 0, 0, smin, cand + n,
        maxcand - n);
    span = nfb - nfa;
    nchan = jsync_nchan(span);
    for (ichan = 1; ichan <= nchan; ichan++) {
        if (n >= maxcand)
            break;
        n += wsjtx_jttysync_channel(sync, ichan, 2, smin,
            cand + n, maxcand - n);
    }
    return n;
}
