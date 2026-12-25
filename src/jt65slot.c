/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65slot.h>
#include <wsjtx/jt65demod.h>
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
    wsjtx_jt65slot_one_t carry;
    wsjtx_jt65sync_pattern_t pat;
    float *dd7;
    float *ddwork;
    wsjtx_complex_f *cx;
    wsjtx_complex_f *cx1;
    wsjtx_complex_f *c5x;
    float *s1;
    float *s2;
    float *s1b;
    float *s1save;
    int iutc[64];
    int nfsave[64];
    int nflipsave[64];
    float dtsave[64];
    int nsave;
    int nutc0;
    int nfreq0;
    int avg_clear;
};

wsjtx_jt65slot_t *wsjtx_jt65slot_alloc(void)
{
    wsjtx_jt65slot_t *s = (wsjtx_jt65slot_t *)calloc(1, sizeof(*s));
    int i;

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
    s->s1b = (float *)malloc(126 * 512 * sizeof(float));
    s->s1save = (float *)malloc(64 * 126 * 512 * sizeof(float));
    if (s->code == NULL || s->sync == NULL || s->demod == NULL ||
        s->decode == NULL || s->sub == NULL || s->dd7 == NULL ||
        s->ddwork == NULL || s->cx == NULL || s->cx1 == NULL ||
        s->c5x == NULL || s->s1 == NULL || s->s2 == NULL ||
        s->s1b == NULL || s->s1save == NULL) {
        wsjtx_jt65slot_free(s);
        return NULL;
    }
    wsjtx_jt65sync_setup(&s->pat);
    memset(s->carry.dec.decoded, ' ', 22);
    for (i = 0; i < 64; i++)
        s->iutc[i] = -1;
    s->nsave = 0;
    s->nutc0 = -999;
    s->nfreq0 = -999;
    s->avg_clear = 1;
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
    free(s->s1save);
    free(s->s1b);
    free(s->s2);
    free(s->s1);
    free(s->c5x);
    free(s->cx1);
    free(s->cx);
    free(s->ddwork);
    free(s->dd7);
    free(s);
}

static void slot_select_s2(float *dst, const float *src, int mode65)
{
    float df = 1378.125f / 512.0f;
    int i, k;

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
            dst[k * 66 + i] = src[k * 512 + jj + 255];
        }
    }
}

/* Average this candidate's spectra with matching saved periods
 * and decode the sum. Upstream leaves qave, nsmo, and the
 * short-sum nsum unset on some paths; this port reports the
 * decode quality, the winning index, and zero instead. The
 * saved s3 spectra accumulate into a sum nothing reads, so
 * they are not kept. */
static void slot_avg(wsjtx_jt65slot_t *s, int nsave, int nutc, float dtx,
    int nflip, int nfreq, int mode65, int ntol, int ntrials,
    int naggressive, const wsjtx_jt65hint_opts_t *hint,
    const wsjtx_jt65ap_opts_t *ap, int *nsum,
    int *nftt, char *avemsg, float *qave, int *nsmo)
{
    float s2b[126 * 66];
    float s3c[126 * 66];
    int i, k;

    if (s->avg_clear) {
        for (i = 0; i < 64; i++)
            s->iutc[i] = -1;
        s->avg_clear = 0;
    }
    for (i = 0; i < 64; i++) {
        if (nutc + s->iutc[i] == 0 ||
            (nfreq + s->nfsave[i] == 0 && nutc == s->iutc[i])) {
            *nsum = 0;
            *nftt = 0;
            memset(avemsg, ' ', 22);
            *qave = 0.0f;
            *nsmo = 0;
            return;
        }
    }
    s->iutc[nsave - 1] = nutc;
    s->nfsave[nsave - 1] = nfreq;
    s->nflipsave[nsave - 1] = nflip;
    s->dtsave[nsave - 1] = dtx;
    memcpy(s->s1save + (size_t)(nsave - 1) * 126 * 512, s->s1,
        126 * 512 * sizeof(float));
    memset(s->s1b, 0, 126 * 512 * sizeof(float));
    *nsum = 0;
    for (i = 0; i < 64; i++) {
        int iadj;
        float *s1s;

        if (s->iutc[i] < 0)
            continue;
        iadj = (nutc - s->iutc[i]) / 2;
        if (abs(nutc - s->iutc[i]) != 2 * iadj)
            continue;
        if (fabsf(dtx - s->dtsave[i]) > 0.2f)
            continue;
        if (abs(nfreq - s->nfsave[i]) > ntol)
            continue;
        if (nflip != s->nflipsave[i] || nflip == 0)
            continue;
        s1s = s->s1save + (size_t)i * 126 * 512;
        for (k = 0; k < 126 * 512; k++)
            s->s1b[k] += s1s[k];
        (*nsum)++;
    }
    if (*nsum < 2) {
        *nftt = 0;
        memset(avemsg, ' ', 22);
        *qave = 0.0f;
        *nsmo = 0;
        return;
    }
    /* Upstream smooths the sum only for nonzero VHF widths;
     * HF takes the single unsmoothed pass. */
    slot_select_s2(s2b, s->s1b, mode65);
    for (k = 0; k < 126 * 66; k++)
        s3c[k] = 4e-5f * s2b[k];
    {
        wsjtx_jt65decode_result_t res;

        wsjtx_jt65decode_decode65b_ap(s->decode, s->code, s3c, &s->pat,
            nflip, 0, ntrials, naggressive, hint, ap, &res);
        *nftt = res.nft;
        memcpy(avemsg, res.decoded, 22);
        if (res.nft >= 1) {
            *qave = res.qual;
            *nsmo = 0;
        } else {
            *qave = 0.0f;
            *nsmo = 0;
        }
    }
}

void wsjtx_jt65slot_oneshot(wsjtx_jt65slot_t *s, const float *dd, int npts,
    const float *ref, float freq, float dt, int nflip, int mode65,
    int ntrials, int naggressive, float width, int bvhf, int ntol,
    const wsjtx_jt65hint_opts_t *hint,
    const wsjtx_jt65ap_opts_t *ap, wsjtx_jt65slot_one_t *one)
{
    float ccfbest, dtbest, sq0;
    int n5, n6;

    *one = s->carry;
    one->dt = dt;
    one->dec.nft = 0;
    one->nspecial = 0;
    /* The smoothing index restarts per call: upstream zeroes
     * the whole diagnostics block before each attempt. */
    one->nsmo = 0;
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
    if (bvhf && mode65 != 101) {
        float xdf;

        wsjtx_jt65demod_sh65(s->demod, s->cx, n5, mode65, ntol, &xdf,
            &one->nspecial, &one->sync2);
        if (one->nspecial > 0) {
            memset(one->a, 0, sizeof(one->a));
            one->a[0] = xdf;
            nflip = 0;
        }
    }
    if (nflip == 0) {
        s->carry = *one;
        return;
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
        int minsmo = 0, maxsmo = 0, ismo, nn = 0;
        float qual0 = -1.0e30f, qualbest = 0.0f;
        int nftbest = 0, nsmobest = 0, k;
        char best[22];

        if (mode65 >= 2 && mode65 != 101) {
            int nw = (int)roundf(width / df);

            minsmo = nw - 1;
            maxsmo = 2 * nw;
        }
        for (ismo = minsmo; ismo <= maxsmo; ismo++) {
            if (ismo > 0) {
                for (k = 0; k < 126; k++) {
                    wsjtx_jt65demod_smo121(s->s1 + (size_t)k * 512,
                        512);
                    if (k == 0)
                        nn++;
                    if (nn >= 4) {
                        wsjtx_jt65demod_smo121(
                            s->s1 + (size_t)k * 512, 512);
                        if (k == 0)
                            nn++;
                    }
                }
            }
            slot_select_s2(s->s2, s->s1, mode65);
            wsjtx_jt65decode_decode65b_ap(s->decode, s->code, s->s2,
                &s->pat, nflip, ismo, ntrials, naggressive, hint, ap,
                &one->dec);
            if (one->dec.nft == 1) {
                one->nsmo = ismo;
                break;
            }
            if (one->dec.nft == 2 && one->dec.qual > qualbest) {
                memcpy(best, one->dec.decoded, 22);
                qualbest = one->dec.qual;
                nsmobest = ismo;
                nftbest = 2;
            }
            if (one->dec.qual < qual0)
                break;
            qual0 = one->dec.qual;
        }
        if (nftbest == 2) {
            memcpy(one->dec.decoded, best, 22);
            one->dec.qual = qualbest;
            one->nsmo = nsmobest;
            one->dec.nft = 2;
        }
    }
    s->carry = *one;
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
        int nfa = opts->nf1;
        int nfb = opts->nf2;
        int ncand, icand, i;
        int prtavg = 0;
        float freq0 = 0.0f;
        float width = 0.0f;

        /* Upstream keys this on npass, which is 1 only for
         * VHF; HF callers use npass 1 for the first pass. */
        if (opts->bvhf && npass == 1) {
            nsubtract = 0;
            thresh = 2.0f;
        }
        if (opts->single_decode ||
            (opts->bvhf && opts->ntol < 1000)) {
            nfa = opts->nfqso - opts->ntol;
            nfb = opts->nfqso + opts->ntol;
            if (nfa < 200)
                nfa = 200;
            if (nfb > 4000)
                nfb = 4000;
            thresh = 1.0f;
        }
        if (opts->clearave) {
            s->nsave = 0;
            s->avg_clear = 1;
        }
        memset(decoded0, ' ', 22);
        decoded0[22] = '\0';
        memset(s->carry.dec.decoded, ' ', 22);
        wsjtx_jt65sync_symspec(s->sync, s->ddwork, npts);
        if (opts->bvhf) {
            const float *savg = wsjtx_jt65sync_savg(s->sync);
            float df = 12000.0f / 8192.0f;
            float la[5], ssum = 0.0f;
            int ia = (int)roundf((float)(nfa - 100) / df);
            int ib = (int)roundf((float)(nfb + 100) / df);
            int nz;

            if (ia < 1)
                ia = 1;
            if (ib > WSJTX_JT65SYNC_NSZ)
                ib = WSJTX_JT65SYNC_NSZ;
            nz = ib - ia + 1;
            if (nz < 50)
                return;
            for (i = 0; i < nz; i++)
                ssum += savg[ia - 1 + i];
            if (isnan(ssum))
                return;
            wsjtx_jt65sync_lorentzian(savg + ia - 1, nz, la);
            width = la[3] * df;
            memcpy(s->carry.a, la, sizeof(s->carry.a));
        }
        ncand = wsjtx_jt65sync_search(s->sync, &s->pat, nfa, nfb,
            thresh, nrob, opts->bvhf, ca, 300);
        if (ncand > 50 / ipass)
            ncand = 50 / ipass;
        if (opts->bvhf && ncand < 300) {
            ca[ncand].sync = 5.0f;
            ca[ncand].dt = 2.5f;
            ca[ncand].freq = (float)opts->nfqso;
            ca[ncand].flip = 0.0f;
            ncand++;
        }
        if (opts->pass_cb != NULL)
            opts->pass_cb(ctx, ipass, ncand, ca);
        for (icand = 0; icand < ncand; icand++) {
            float sync1 = ca[icand].sync;
            float dtx = ca[icand].dt;
            float freq = ca[icand].freq;
            int nflip = 1;
            int nfreq, ndrift, nsnr, nqual, ndupe;
            float s2db;

            if (opts->bvhf)
                nflip = (int)ca[icand].flip;
            if (sync1 < (float)opts->minsync)
                nflip = 0;
            wsjtx_jt65slot_oneshot(s, s->ddwork, npts,
                wsjtx_jt65sync_ref(s->sync), freq, dtx, nflip,
                opts->mode65, opts->ntrials, naggressive, width,
                opts->bvhf, opts->ntol, &opts->hint, &opts->ap,
                &one);
            if (!opts->bvhf) {
                int ibad = 0;

                if (fabsf(one.a[0]) > 10.0f / (float)ipass)
                    continue;
                if (fabsf(one.a[0]) > 5.0f)
                    ibad++;
                if (fabsf(one.a[1]) > 2.0f)
                    ibad++;
                if (fabsf(one.dt - 1.0f) > 2.5f)
                    ibad++;
                if (ibad >= 2)
                    continue;
            }
            if (one.nspecial == 0 && sync1 == 5.0f && one.dt == 2.5f)
                continue;
            if (one.nspecial >= 2 && one.nspecial <= 4) {
                static const char *tag[5] =
                    { "", "", "RO", "RRR", "73" };
                size_t n = strlen(tag[one.nspecial]);

                memcpy(one.dec.decoded, tag[one.nspecial], n);
                memset(one.dec.decoded + n, ' ', 22 - n);
                nflip = 0;
                s->carry = one;
            }
            if (sync1 < (float)opts->minsync &&
                memcmp(one.dec.decoded, "                      ",
                    22) == 0)
                nflip = 0;
            nfreq = (int)roundf(freq + one.a[0]);
            ndrift = (int)roundf(2.0f * one.a[1]);
            if (opts->bvhf) {
                float xtmp = powf(10.0f, (sync1 + 16.0f) / 10.0f);

                s2db = 1.1f * wsjtx_jt65sync_db(xtmp) +
                    1.4f * (wsjtx_jt65sync_db(width) - 4.3f) - 52.0f;
                if (one.nspecial > 0)
                    s2db = one.sync2;
            } else {
                s2db = 10.0f * log10f(one.sync2) - 35.0f;
            }
            nsnr = (int)roundf(s2db);
            if (nsnr < -30)
                nsnr = -30;
            if (nsnr > -1)
                nsnr = -1;
            if (opts->navg && one.dec.nft != 1 &&
                sync1 >= (float)opts->minsync && !prtavg) {
                if (opts->nutc != s->nutc0 ||
                    abs(nfreq - s->nfreq0) > opts->ntol) {
                    char avemsg[22];
                    float qave;
                    int nftt, nsum, nsmo, nqave;

                    s->nutc0 = opts->nutc;
                    s->nfreq0 = nfreq;
                    s->nsave++;
                    s->nsave = (s->nsave - 1) % 64 + 1;
                    slot_avg(s, s->nsave, opts->nutc, dtx, nflip,
                        nfreq, opts->mode65, opts->ntol,
                        opts->ntrials, naggressive, &opts->hint,
                        &opts->ap, &nsum, &nftt, avemsg, &qave,
                        &nsmo);
                    if (nftt >= 1 && nsum >= 2) {
                        nqave = (int)qave;
                        if (nqave > 9999)
                            nqave = 9999;
                        cb(ctx, sync1, nsnr, dtx - 1.0f, nfreq,
                            ndrift, nflip, width, avemsg, nftt,
                            nqave, nsmo, nsum, opts->minsync);
                        prtavg = 1;
                    }
                }
            }
            {
                int nhard = one.dec.param[1];
                int ntotal = one.dec.param[5];
                float rtt = 0.001f * one.dec.param[4];

                if (one.dec.nft < 2 && opts->minsync >= 0 &&
                    one.nspecial == 0 && !opts->bvhf) {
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
                    22) == 0 && !opts->bvhf)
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
            if (ndupe == 0 &&
                (sync1 >= (float)opts->minsync || opts->bvhf)) {
                if (ndecoded < 50) {
                    memcpy(dec[ndecoded], one.dec.decoded, 22);
                    ndecoded++;
                }
                nqual = (int)one.dec.qual;
                if (nqual > 9999)
                    nqual = 9999;
                cb(ctx, sync1, nsnr, one.dt - 1.0f, nfreq, ndrift,
                    nflip, width, one.dec.decoded, one.dec.nft, nqual,
                    one.nsmo, 1, opts->minsync);
            }
            memcpy(decoded0, one.dec.decoded, 22);
            freq0 = freq;
            if (memcmp(decoded0, "                      ", 22) == 0)
                decoded0[0] = '*';
            if (opts->single_decode && ndecoded > 0)
                return;
        }
        if (ipass > 1 && ndecoded == ndecoded0)
            break;
        ndecoded0 = ndecoded;
    }
}
