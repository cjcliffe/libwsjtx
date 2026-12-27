/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include <wsjtx/wsprdecode.h>
#include <wsjtx/wsprdemod.h>
#include <wsjtx/wsprslot.h>
#include <wsjtx/wsprsync.h>

/* Slot driver absorbed from WSJT-X lib/wsprd/wsprd.c
 * main. The report caps at 50 rows where the original
 * overruns past 50 uniques. */

struct wsjtx_wsprslot {
    wsjtx_wsprsync_t *sync;
    wsjtx_wsprdecode_snode_t *stackbuf;
    float *sub[6];
    char *hashtab;
    char *loctab;
    unsigned char decdata[11];
};

struct wspr_row {
    float sync, snr, dt, drift;
    double freq;
    char message[23];
    unsigned int cycles;
    int jitter, blocksize;
    unsigned int metric;
    int nhardmin, ipass, decodetype;
};

static wsjtx_wsprslot_t *wspr_alloc(int is15)
{
    wsjtx_wsprslot_t *s =
        (wsjtx_wsprslot_t *)malloc(sizeof(*s));
    int i;

    if (s == NULL)
        return NULL;
    s->sync = is15 ? wsjtx_wsprsync_alloc15() :
        wsjtx_wsprsync_alloc();
    s->stackbuf = (wsjtx_wsprdecode_snode_t *)calloc(
        200000, sizeof(*s->stackbuf));
    for (i = 0; i < 6; i++)
        s->sub[i] = NULL;
    for (i = 0; i < 6; i++)
        s->sub[i] = (float *)malloc(
            sizeof(float) * 45000);
    s->hashtab = (char *)calloc(32768 * 13, 1);
    s->loctab = (char *)calloc(32768 * 5, 1);
    if (s->sync == NULL || s->stackbuf == NULL ||
        s->sub[0] == NULL || s->sub[1] == NULL ||
        s->sub[2] == NULL || s->sub[3] == NULL ||
        s->sub[4] == NULL || s->sub[5] == NULL ||
        s->hashtab == NULL || s->loctab == NULL) {
        wsjtx_wsprslot_free(s);
        return NULL;
    }
    memset(s->decdata, 0, sizeof(s->decdata));
    return s;
}

wsjtx_wsprslot_t *wsjtx_wsprslot_alloc(void)
{
    return wspr_alloc(0);
}

wsjtx_wsprslot_t *wsjtx_wsprslot_alloc15(void)
{
    return wspr_alloc(1);
}

void wsjtx_wsprslot_free(wsjtx_wsprslot_t *s)
{
    int i;

    if (s == NULL)
        return;
    wsjtx_wsprsync_free(s->sync);
    free(s->stackbuf);
    for (i = 0; i < 6; i++)
        free(s->sub[i]);
    free(s->hashtab);
    free(s->loctab);
    free(s);
}

void wsjtx_wsprslot_subtract(wsjtx_wsprslot_t *s,
    float *idat, float *qdat, int npoints, float f0,
    int shift0, float drift0, const unsigned char *chsym)
{
    float dt = (float)(1.0 / 375.0);
    float df = (float)(375.0 / 256.0);
    float pi = (float)(4.0 * atan(1.0));
    float twopidt, phi = 0.0f, dphi, cs;
    int i, j, k, ii, nsym = 162, nspersym = 256;
    int nfilt = 360;
    int nsig = nsym * nspersym;
    long np = npoints;
    float *refi = s->sub[0];
    float *refq = s->sub[1];
    float *ci = s->sub[2];
    float *cq = s->sub[3];
    float *cfi = s->sub[4];
    float *cfq = s->sub[5];
    float w[360], norm = 0.0f, partialsum[360];

    memset(refi, 0, sizeof(float) * 45000);
    memset(refq, 0, sizeof(float) * 45000);
    memset(ci, 0, sizeof(float) * 45000);
    memset(cq, 0, sizeof(float) * 45000);
    memset(cfi, 0, sizeof(float) * 45000);
    memset(cfq, 0, sizeof(float) * 45000);
    twopidt = 2.0f * pi * dt;
    for (i = 0; i < nsym; i++) {
        cs = (float)chsym[i];
        dphi = (float)(twopidt *
            (f0 + (drift0 / 2.0) * ((float)i -
            (float)nsym / 2.0) / ((float)nsym / 2.0) +
            (cs - 1.5) * df));
        for (j = 0; j < nspersym; j++) {
            ii = nspersym * i + j;
            refi[ii] = (float)cos((double)phi);
            refq[ii] = (float)sin((double)phi);
            phi = phi + dphi;
        }
    }
    for (i = 0; i < nfilt; i++)
        partialsum[i] = 0.0f;
    for (i = 0; i < nfilt; i++) {
        w[i] = (float)sin((double)(pi * (float)i /
            (float)(nfilt - 1)));
        norm = norm + w[i];
    }
    for (i = 0; i < nfilt; i++)
        w[i] = w[i] / norm;
    for (i = 1; i < nfilt; i++)
        partialsum[i] = partialsum[i - 1] + w[i];
    for (i = 0; i < nsym * nspersym; i++) {
        k = shift0 + i;
        if ((k > 0) && (k < np)) {
            ci[i + nfilt] = idat[k] * refi[i] + qdat[k] *
                refq[i];
            cq[i + nfilt] = qdat[k] * refi[i] - idat[k] *
                refq[i];
        }
    }
    for (i = nfilt / 2; i < 45000 - nfilt / 2; i++) {
        cfi[i] = 0.0f;
        cfq[i] = 0.0f;
        for (j = 0; j < nfilt; j++) {
            cfi[i] = cfi[i] + w[j] * ci[i - nfilt / 2 +
                j];
            cfq[i] = cfq[i] + w[j] * cq[i - nfilt / 2 +
                j];
        }
    }
    for (i = 0; i < nsig; i++) {
        if (i < nfilt / 2) {
            norm = partialsum[nfilt / 2 + i];
        } else if (i > (nsig - 1 - nfilt / 2)) {
            norm = partialsum[nfilt / 2 + nsig - 1 - i];
        } else {
            norm = 1.0f;
        }
        k = shift0 + i;
        j = i + nfilt;
        if ((k > 0) && (k < np)) {
            idat[k] = idat[k] - (cfi[j] * refi[i] - cfq[j] *
                refq[i]) / norm;
            qdat[k] = qdat[k] - (cfi[j] * refq[i] + cfq[j] *
                refi[i]) / norm;
        }
    }
}

void wsjtx_wsprslot_oneshot(wsjtx_wsprslot_t *s,
    const float *idat, const float *qdat, int npoints,
    const wsjtx_wsprsync_cand_t *cand, char *hashtab,
    char *loctab, int nblocksize, int stack, int ndepth,
    int quick, unsigned int maxcycles, float bias,
    wsjtx_wsprslot_one_t *one)
{
    const int symfac = 50;
    float minrms = (float)(52.0 * (symfac / 64.0));
    int mettab[2][256];
    unsigned char symbols[162];
    unsigned char apmask[162];
    int8_t cw[162];
    unsigned int metric = 0, cycles = 0, maxnp = 0;
    float f1 = cand->freq;
    float drift1 = cand->drift;
    int shift1 = cand->shift;
    int not_decoded = 1;
    int osd_decode = 0;
    int nhardmin = 0;
    float dmin = 0.0f;
    int ib, idt, ii = 0, jittered_shift;
    int blocksize = 1, bitmetric = 0;

    wsjtx_wsprdecode_metrics(mettab, bias);
    memset(symbols, 0, sizeof(symbols));
    memset(apmask, 0, sizeof(apmask));
    memset(one, 0, sizeof(*one));
    one->noprint = 1;
    ib = 1;
    while (ib <= nblocksize && not_decoded) {
        if (ib < 4) {
            blocksize = ib;
            bitmetric = 0;
        }
        if (ib == 4) {
            blocksize = 1;
            bitmetric = 1;
        }
        idt = 0;
        ii = 0;
        while (not_decoded && idt <= (128 / 8)) {
            float rms;

            ii = (idt + 1) / 2;
            if (idt % 2 == 1)
                ii = -ii;
            ii = 8 * ii;
            jittered_shift = shift1 + ii;
            nhardmin = 0;
            dmin = 0.0f;
            wsjtx_wsprdemod_detect(idat, qdat, npoints,
                symbols, f1, jittered_shift, drift1,
                symfac, blocksize, bitmetric);
            rms = wsjtx_wsprdemod_rms(symbols);
            if (rms > minrms) {
                int i;

                wsjtx_wsprcode_deinterleave(symbols);
                if (stack) {
                    not_decoded = wsjtx_wsprdecode_stack(
                        &metric, &cycles, s->decdata,
                        symbols, 81, 200000, s->stackbuf,
                        mettab, maxcycles);
                } else {
                    not_decoded = wsjtx_wsprdecode_fano(
                        &metric, &cycles, &maxnp,
                        s->decdata, symbols, 81, mettab,
                        60, maxcycles);
                }
                if (ndepth >= 0 && not_decoded) {
                    int rc = wsjtx_wsprdecode_osd(symbols,
                        apmask, ndepth, cw, &nhardmin,
                        &dmin);

                    if (rc == 0) {
                        for (i = 0; i < 162; i++)
                            symbols[i] =
                                (unsigned char)(255 *
                                cw[i]);
                        wsjtx_wsprdecode_fano(&metric,
                            &cycles, &maxnp, s->decdata,
                            symbols, 81, mettab, 60,
                            maxcycles);
                        if (wsjtx_wsprdecode_osd_accept(
                            s->decdata, hashtab,
                            loctab)) {
                            not_decoded = 0;
                            osd_decode = 1;
                        }
                    }
                }
            }
            idt++;
            if (quick)
                break;
        }
        ib++;
    }
    one->nhardmin = nhardmin;
    one->metric = metric;
    one->cycles = cycles;
    one->jitter = ii;
    one->blocksize = blocksize;
    one->bitmetric = bitmetric;
    one->osd = osd_decode;
    memcpy(one->symbols, symbols, sizeof(symbols));
    if (!not_decoded) {
        one->decoded = 1;
        one->noprint = !wsjtx_wsprdecode_message(
            s->decdata, hashtab, loctab, one->message,
            one->callsign);
    }
}

void wsjtx_wsprslot_decode(wsjtx_wsprslot_t *s, float *idat,
    float *qdat, int npoints,
    const wsjtx_wsprslot_opts_t *opts, wsjtx_wsprslot_cb cb,
    void *ctx)
{
    float wspr_dt = (float)(1.0 / 375.0);
    wsjtx_wsprsync_cand_t cands[WSJTX_WSPRSLOT_MAXCAND];
    wsjtx_wsprsync_cand_t nwat[WSJTX_WSPRSLOT_MAXCAND];
    wsjtx_wsprsync_opts_t sopts;
    wsjtx_wsprslot_one_t one;
    char allcalls[WSJTX_WSPRSLOT_MAXDEC][13];
    float allfreqs[WSJTX_WSPRSLOT_MAXDEC];
    struct wspr_row rows[WSJTX_WSPRSLOT_MAXDEC];
    float fmin = opts->fmin;
    float fmax = opts->fmax;
    double dialfreq = opts->dialfreq - opts->dialerr * 1e-6;
    int npasses = opts->npasses;
    int ipass, nblocksize = 1, maxdrift = 4;
    float minsync2 = 0.12f;
    int uniques = 0, ndecodes_pass = 0;
    int i, j, k;

    wsjtx_wsprslot_clear_tables(s);
    for (i = 0; i < opts->hash_n; i++)
        wsjtx_wsprslot_seed(s, opts->hash_calls[i],
            opts->hash_grids[i]);
    memset(s->decdata, 0, sizeof(s->decdata));
    for (i = 0; i < WSJTX_WSPRSLOT_MAXDEC; i++)
        allfreqs[i] = 0.0f;
    memset(allcalls, 0, sizeof(allcalls));
    for (ipass = 0; ipass < npasses; ipass++) {
        int npk, nwatn = 0;

        if (ipass == 1 && ndecodes_pass == 0 && npasses > 2)
            ipass = 2;
        if (ipass < 2) {
            nblocksize = 1;
            maxdrift = 4;
            minsync2 = 0.12f;
        }
        if (ipass == 2) {
            nblocksize = 4;
            maxdrift = 0;
            minsync2 = 0.10f;
        }
        ndecodes_pass = 0;
        fmin = (float)(fmin + opts->dialerr);
        fmax = (float)(fmax + opts->dialerr);
        wsjtx_wsprsync_spectra(s->sync, idat, qdat,
            npoints);
        sopts.fmin = fmin;
        sopts.fmax = fmax;
        sopts.maxdrift = maxdrift;
        sopts.more = opts->more;
        sopts.wspr15 = opts->wspr15;
        npk = wsjtx_wsprsync_candidates(s->sync, &sopts,
            cands, WSJTX_WSPRSLOT_MAXCAND);
        for (j = 0; j < npk; j++)
            wsjtx_wsprdemod_refine(idat, qdat, npoints,
                &cands[j].freq, &cands[j].shift,
                &cands[j].drift, &cands[j].sync, ipass);
        for (j = 0; j < npk; j++) {
            int idupe = 0;

            for (k = 0; k < nwatn; k++) {
                if (fabsf(cands[j].freq - nwat[k].freq) <
                    0.05f &&
                    abs(cands[j].shift - nwat[k].shift) <
                    16) {
                    idupe = 1;
                    break;
                }
            }
            if (idupe == 1) {
                if (cands[j].sync > nwat[k].sync)
                    nwat[k] = cands[j];
            } else if (cands[j].sync > minsync2) {
                nwat[nwatn] = cands[j];
                nwatn++;
            }
        }
        if (opts->pass_cb != NULL)
            opts->pass_cb(ctx, ipass, npk, nwatn, nwat);
        for (j = 0; j < nwatn; j++) {
            wsjtx_wsprslot_oneshot(s, idat, qdat, npoints,
                &nwat[j], s->hashtab, s->loctab,
                nblocksize, opts->stack, opts->ndepth,
                opts->quick, opts->maxcycles, opts->bias,
                &one);
            if (one.decoded) {
                int dupe = 0;

                ndecodes_pass++;
                if (opts->subtraction && !one.noprint) {
                    int tones[162];

                    if (wsjtx_wsprcode_channel_symbols(
                        one.message, tones)) {
                        unsigned char ch[162];

                        for (i = 0; i < 162; i++)
                            ch[i] = (unsigned char)
                                tones[i];
                        wsjtx_wsprslot_subtract(s, idat, qdat,
                            npoints, nwat[j].freq,
                            nwat[j].shift, nwat[j].drift,
                            ch);
                        if (!one.osd)
                            one.nhardmin = (int)
                                wsjtx_wsprdecode_hard_errors(
                                one.symbols, tones);
                    } else {
                        break;
                    }
                }
                for (i = 0; i < uniques; i++) {
                    if (strcmp(one.callsign, allcalls[i]) ==
                        0 &&
                        fabsf(nwat[j].freq - allfreqs[i]) <
                        4.0f)
                        dupe = 1;
                }
                if ((opts->verbose || !dupe) &&
                    !one.noprint &&
                    uniques < WSJTX_WSPRSLOT_MAXDEC) {
                    struct wspr_row *r = &rows[uniques];

                    memcpy(allcalls[uniques], one.callsign,
                        sizeof(allcalls[uniques]));
                    allfreqs[uniques] = nwat[j].freq;
                    if (opts->wspr15) {
                        r->freq = dialfreq +
                            (1500.0 + 112.5 +
                            nwat[j].freq / 8.0) / 1e6;
                        r->dt = (float)(nwat[j].shift * 8 *
                            wspr_dt - 1.0);
                    } else {
                        r->freq = dialfreq +
                            (1500.0f + nwat[j].freq) / 1e6;
                        r->dt = (float)(nwat[j].shift *
                            wspr_dt - 1.0);
                    }
                    r->sync = nwat[j].sync;
                    r->snr = nwat[j].snr;
                    memcpy(r->message, one.message,
                        sizeof(r->message));
                    r->drift = nwat[j].drift;
                    r->cycles = one.cycles;
                    r->jitter = one.jitter;
                    r->blocksize = one.blocksize +
                        3 * one.bitmetric;
                    r->metric = one.metric;
                    r->nhardmin = one.nhardmin;
                    r->ipass = ipass;
                    r->decodetype = one.osd;
                    uniques++;
                }
            }
        }
    }
    for (j = 1; j <= uniques - 1; j++) {
        for (k = 0; k < uniques - j; k++) {
            if (rows[k].freq > rows[k + 1].freq) {
                struct wspr_row temp = rows[k];

                rows[k] = rows[k + 1];
                rows[k + 1] = temp;
            }
        }
    }
    if (cb != NULL) {
        for (i = 0; i < uniques; i++) {
            const struct wspr_row *r = &rows[i];

            cb(ctx, r->sync, r->snr, r->dt, r->freq,
                r->message, r->drift, r->ipass,
                r->blocksize, r->jitter, r->decodetype,
                r->nhardmin, r->cycles, r->metric);
        }
    }
}

void wsjtx_wsprslot_clear_tables(wsjtx_wsprslot_t *s)
{
    memset(s->hashtab, 0, 32768 * 13);
    memset(s->loctab, 0, 32768 * 5);
}

void wsjtx_wsprslot_seed(wsjtx_wsprslot_t *s,
    const char *call, const char *grid)
{
    uint32_t h;

    if (strlen(call) > 12 || strlen(grid) > 4)
        return;
    h = wsjtx_wsprcode_nhash(call);
    snprintf(s->hashtab + h * 13, 13, "%s", call);
    snprintf(s->loctab + h * 5, 5, "%s", grid);
}

void wsjtx_wsprslot_tables(wsjtx_wsprslot_t *s,
    char **hashtab, char **loctab)
{
    *hashtab = s->hashtab;
    *loctab = s->loctab;
}
