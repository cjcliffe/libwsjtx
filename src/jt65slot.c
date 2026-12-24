/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65sub.h>

static const int slot_h0[12] = {
    41, 42, 43, 43, 44, 45, 46, 47, 48, 48, 49, 49
};
static const int slot_d0[12] = {
    71, 72, 73, 74, 76, 77, 78, 80, 81, 82, 83, 83
};
static const float slot_r0[12] = {
    0.70f, 0.72f, 0.74f, 0.76f, 0.78f, 0.80f, 0.82f, 0.84f, 0.86f,
    0.88f, 0.90f, 0.90f
};

struct wsjtx_jt65slot {
    wsjtx_jt65code_t *code;
    wsjtx_jt65sync_t *sync;
    wsjtx_jt65demod_t *demod;
    wsjtx_jt65decode_t *decode;
    wsjtx_jt65sub_t *sub;
    wsjtx_jt65sync_pattern_t pat;
    float *dd7;
    float *ddwork;
    wsjtx_complex_f *cx;
    wsjtx_complex_f *cx1;
    wsjtx_complex_f *c5x;
    float *s1;
    float *s2;
};

wsjtx_jt65slot_t *wsjtx_jt65slot_alloc(void)
{
    wsjtx_jt65slot_t *s = (wsjtx_jt65slot_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->code = wsjtx_jt65code_alloc();
    s->sync = wsjtx_jt65sync_alloc();
    s->demod = wsjtx_jt65demod_alloc();
    s->decode = wsjtx_jt65decode_alloc();
    s->sub = wsjtx_jt65sub_alloc();
    s->dd7 = (float *)malloc(WSJTX_JT65SLOT_NMAX * sizeof(float));
    s->ddwork = (float *)malloc(WSJTX_JT65SLOT_NMAX * sizeof(float));
    s->cx = (wsjtx_complex_f *)malloc(
        WSJTX_JT65SLOT_NMAX / 8 * sizeof(wsjtx_complex_f));
    s->cx1 = (wsjtx_complex_f *)malloc(
        WSJTX_JT65SLOT_NMAX / 8 * sizeof(wsjtx_complex_f));
    s->c5x = (wsjtx_complex_f *)malloc(
        WSJTX_JT65SLOT_NMAX / 32 * sizeof(wsjtx_complex_f));
    s->s1 = (float *)malloc(126 * 512 * sizeof(float));
    s->s2 = (float *)malloc(126 * 66 * sizeof(float));
    if (s->code == NULL || s->sync == NULL || s->demod == NULL ||
        s->decode == NULL || s->sub == NULL || s->dd7 == NULL ||
        s->ddwork == NULL || s->cx == NULL || s->cx1 == NULL ||
        s->c5x == NULL || s->s1 == NULL || s->s2 == NULL) {
        wsjtx_jt65slot_free(s);
        return NULL;
    }
    wsjtx_jt65sync_setup(&s->pat);
    return s;
}

void wsjtx_jt65slot_free(wsjtx_jt65slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_jt65sub_free(s->sub);
    wsjtx_jt65decode_free(s->decode);
    wsjtx_jt65demod_free(s->demod);
    wsjtx_jt65sync_free(s->sync);
    wsjtx_jt65code_free(s->code);
    free(s->s2);
    free(s->s1);
    free(s->c5x);
    free(s->cx1);
    free(s->cx);
    free(s->ddwork);
    free(s->dd7);
    free(s);
}

void wsjtx_jt65slot_oneshot(wsjtx_jt65slot_t *s, const float *dd, int npts,
    const float *ref, float freq, float dt, int nflip, int mode65,
    int ntrials, int naggressive, wsjtx_jt65slot_one_t *one)
{
    float ccfbest, dtbest, sq0;
    int n5, n6, i, k;

    memset(one, 0, sizeof(*one));
    memset(one->dec.decoded, ' ', 22);
    one->dt = dt;
    if (nflip == 0)
        return;
    memcpy(s->dd7, dd, (size_t)npts * sizeof(float));
    memset(s->dd7 + npts, 0,
        (size_t)(WSJTX_JT65SLOT_NMAX - npts) * sizeof(float));
    n5 = wsjtx_jt65demod_filbig(s->demod, s->dd7, npts, freq, 1, ref,
        s->cx, &sq0);
    if (mode65 == 4) {
        float f1 = (float)((double)freq + 355.297852);

        n5 = wsjtx_jt65demod_filbig(s->demod, s->dd7, npts, f1, 1, ref,
            s->cx1, &sq0);
    }
    n6 = wsjtx_jt65demod_fil6521(s->cx, n5, s->c5x);
    dtbest = dt;
    wsjtx_jt65demod_afc(s->demod, s->c5x, n6, 1378.125f / 4.0f, nflip,
        mode65, one->a, &ccfbest, &dtbest);
    dtbest += 0.003628f;
    one->dt = dtbest;
    one->sync2 = 3.7e-4f * ccfbest / sq0;
    if (mode65 == 4) {
        memcpy(s->cx, s->cx1, (size_t)(WSJTX_JT65SLOT_NMAX / 8) *
            sizeof(wsjtx_complex_f));
    }
    one->a[2] = 0.0f;
    wsjtx_jt65demod_twkfreq(s->cx, n5, one->a);
    wsjtx_jt65demod_specgram(s->demod, s->cx, n5, dtbest, s->s1);
    {
        float df = 1378.125f / 512.0f;

        for (k = 0; k < 126; k++) {
            for (i = 0; i < 66; i++) {
                int jj = i + 1;

                if (mode65 == 2) {
                    jj = 2 * i + 1;
                } else if (mode65 == 4) {
                    float ff = (float)((double)((float)(4 * i) * df) -
                        355.297852);

                    jj = (int)roundf(ff / df) + 1;
                }
                s->s2[k * 66 + i] = s->s1[k * 512 + jj + 255];
            }
        }
    }
    wsjtx_jt65decode_decode65b(s->decode, s->code, s->s2, &s->pat,
        nflip, ntrials, naggressive, &one->dec);
    /* HF width is zero, so the smoothing loop is inert and the
     * first index wins. */
    if (one->dec.nft == 1 && (mode65 == 2 || mode65 == 4))
        one->nsmo = -1;
}

void wsjtx_jt65slot_decode(wsjtx_jt65slot_t *s, const float *dd, int npts,
    const wsjtx_jt65slot_opts_t *opts, wsjtx_jt65slot_cb cb, void *ctx)
{
    wsjtx_jt65sync_cand_t ca[300];
    wsjtx_jt65slot_one_t one;
    char decoded0[23], dec[50][23];
    int naggressive = opts->naggressive;
    int npass = opts->npass;
    int ndecoded = 0, ndecoded0 = 0, ipass;

    if (naggressive < 0)
        naggressive = 0;
    if (naggressive > 11)
        naggressive = 11;
    if (npass < 1)
        npass = 1;
    if (npass > 4)
        npass = 4;
    memcpy(s->ddwork, dd, (size_t)npts * sizeof(float));
    for (ipass = 1; ipass <= npass; ipass++) {
        float thresh = ipass == 1 ? 2.5f : 2.0f;
        int nrob = ipass == 4 ? 1 : 0;
        int nsubtract = ipass < 4 ? 1 : 0;
        int ncand, icand, i;
        float freq0 = 0.0f;

        memset(decoded0, ' ', 22);
        decoded0[22] = '\0';
        wsjtx_jt65sync_symspec(s->sync, s->ddwork, npts);
        ncand = wsjtx_jt65sync_search(s->sync, &s->pat, opts->nf1,
            opts->nf2, thresh, nrob, ca, 300);
        if (ncand > 50 / ipass)
            ncand = 50 / ipass;
        if (opts->pass_cb != NULL)
            opts->pass_cb(ctx, ipass, ncand, ca);
        for (icand = 0; icand < ncand; icand++) {
            float sync1 = ca[icand].sync;
            float dtx = ca[icand].dt;
            float freq = ca[icand].freq;
            int nflip = 1;
            int nfreq, ndrift, nsnr, nqual, ndupe;
            float s2db;

            if (sync1 < (float)opts->minsync)
                nflip = 0;
            wsjtx_jt65slot_oneshot(s, s->ddwork, npts,
                wsjtx_jt65sync_ref(s->sync), freq, dtx, nflip,
                opts->mode65, opts->ntrials, naggressive, &one);
            if (fabsf(one.a[0]) > 10.0f / (float)ipass)
                continue;
            {
                int ibad = 0;

                if (fabsf(one.a[0]) > 5.0f)
                    ibad++;
                if (fabsf(one.a[1]) > 2.0f)
                    ibad++;
                if (fabsf(one.dt - 1.0f) > 2.5f)
                    ibad++;
                if (ibad >= 2)
                    continue;
            }
            if (one.nspecial == 0 && sync1 == 5.0f && dtx == 2.5f)
                continue;
            if (sync1 < (float)opts->minsync &&
                memcmp(one.dec.decoded, "                      ",
                    22) == 0)
                nflip = 0;
            {
                int nhard = one.dec.param[1];
                int ntotal = one.dec.param[5];
                float rtt = 0.001f * one.dec.param[4];

                if (one.dec.nft < 2 && opts->minsync >= 0) {
                    if (nhard > 50)
                        continue;
                    if (nhard > slot_h0[naggressive])
                        continue;
                    if (ntotal > slot_d0[naggressive])
                        continue;
                    if (rtt > slot_r0[naggressive])
                        continue;
                }
            }
            if (memcmp(one.dec.decoded, decoded0, 22) == 0 &&
                fabsf(freq - freq0) < 3.0f && opts->minsync >= 0)
                continue;
            if (memcmp(one.dec.decoded, "                      ",
                    22) == 0)
                continue;
            if (nsubtract)
                wsjtx_jt65sub_subtract(s->sub, s->ddwork, npts, freq,
                    one.dt, s->pat.mdat, one.dec.chansym);
            ndupe = 0;
            for (i = 0; i < ndecoded; i++) {
                if (memcmp(one.dec.decoded, dec[i], 22) == 0) {
                    ndupe = 1;
                    break;
                }
            }
            if (ndupe == 0 && sync1 >= (float)opts->minsync) {
                if (ndecoded < 50) {
                    memcpy(dec[ndecoded], one.dec.decoded, 22);
                    ndecoded++;
                }
                nfreq = (int)roundf(freq + one.a[0]);
                ndrift = (int)roundf(2.0f * one.a[1]);
                s2db = 10.0f * log10f(one.sync2) - 35.0f;
                nsnr = (int)roundf(s2db);
                if (nsnr < -30)
                    nsnr = -30;
                if (nsnr > -1)
                    nsnr = -1;
                nqual = (int)one.dec.qual;
                if (nqual > 9999)
                    nqual = 9999;
                cb(ctx, sync1, nsnr, one.dt - 1.0f, nfreq, ndrift,
                    nflip, 0.0f, one.dec.decoded, one.dec.nft, nqual,
                    one.nsmo, 1, opts->minsync);
            }
            memcpy(decoded0, one.dec.decoded, 22);
            freq0 = freq;
            if (memcmp(decoded0, "                      ", 22) == 0)
                decoded0[0] = '*';
        }
        if (ipass > 1 && ndecoded == ndecoded0)
            break;
        ndecoded0 = ndecoded;
    }
}
