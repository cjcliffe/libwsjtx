/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65decode.h>
#include <wsjtx/q65slot.h>
#include <wsjtx/q65sync.h>

struct wsjtx_q65slot {
    wsjtx_q65sync_t *sync;
    wsjtx_q65decode_t *dec;
    wsjtx_jt77code_t *jc;
    wsjtx_complex_f *c00;
    wsjtx_complex_f *c0;
    int have_geom;
    int g_period;
    int g_mode;
    int g_ibwa;
    int g_ibwb;
    int g_maxiters;
    float g_emedelay;
    int navg0;
    int iseq_last;
    int c00_ready;
    int ndupe_last;
    int top_idec;
    float top_f0;
    float top_xdt;
    float top_snr1;
};

static const int ap0[WSJTX_Q65DECODE_DAT4] = { 0 };

wsjtx_q65slot_t *wsjtx_q65slot_alloc(void)
{
    wsjtx_q65slot_t *s =
        (wsjtx_q65slot_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->sync = wsjtx_q65sync_alloc();
    s->dec = wsjtx_q65decode_alloc();
    s->jc = wsjtx_jt77code_alloc();
    if (s->sync == NULL || s->dec == NULL || s->jc == NULL) {
        wsjtx_q65slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_q65slot_free(wsjtx_q65slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_q65sync_free(s->sync);
    wsjtx_q65decode_free(s->dec);
    wsjtx_jt77code_free(s->jc);
    free(s->c00);
    free(s->c0);
    free(s);
}

int wsjtx_q65slot_ana64(const int16_t *iwave, int npts,
    wsjtx_complex_f *c00)
{
    int nfft1 = npts;
    int nfft2 = npts / 2;
    float fac = 2.0f / (32767.0f * (float)nfft1);
    wsjtx_complex_f *t1;
    wsjtx_fft_cc_t *pf, *pb;
    int i;

    t1 = (wsjtx_complex_f *)malloc(
        (size_t)nfft1 * sizeof(*t1));
    pf = wsjtx_fft_cc_alloc(nfft1);
    pb = wsjtx_fft_cc_alloc(nfft2);
    if (t1 == NULL || pf == NULL || pb == NULL) {
        free(t1);
        wsjtx_fft_cc_free(pf);
        wsjtx_fft_cc_free(pb);
        return -1;
    }
    for (i = 0; i < nfft1; i++) {
        t1[i].re = fac * (float)iwave[i];
        t1[i].im = 0.0f;
    }
    wsjtx_fft_cc_forward(pf, t1, t1);
    memcpy(c00, t1, (size_t)nfft2 * sizeof(*c00));
    for (i = nfft2 / 2 + 1; i <= nfft2 - 1; i++) {
        c00[i].re = 0.0f;
        c00[i].im = 0.0f;
    }
    c00[0].re *= 0.5f;
    c00[0].im *= 0.5f;
    wsjtx_fft_cc_backward(pb, c00, t1);
    memcpy(c00, t1, (size_t)nfft2 * sizeof(*c00));
    free(t1);
    wsjtx_fft_cc_free(pf);
    wsjtx_fft_cc_free(pb);
    return 0;
}

void wsjtx_q65slot_spread(int mode_q65, int ndepth, int *ibwa,
    int *ibwb, int *maxiters)
{
    int a = 1, b, m = 40;

    if (mode_q65 == 2)
        a = 3;
    if (mode_q65 == 4)
        a = 8;
    if (mode_q65 == 8)
        a = 8;
    if (mode_q65 == 16)
        a = 8;
    b = a + 6 < 15 ? a + 6 : 15;
    if ((ndepth & 3) == 2)
        m = 60;
    if ((ndepth & 3) == 3) {
        a = a - 2 > 1 ? a - 2 : 1;
        b = b + 2 < 15 ? b + 2 : 15;
        m = 100;
    }
    *ibwa = a;
    *ibwb = b;
    *maxiters = m;
}

/* Two-digit field with an optional sign, matching
 * the upstream time-tag read. */
static int field2(const char *p)
{
    int v = 0, neg = 0, i;

    for (i = 0; i < 2; i++) {
        if (p[i] == '-')
            neg = 1;
        else if (p[i] >= '0' && p[i] <= '9')
            v = v * 10 + (p[i] - '0');
    }
    return neg ? -v : v;
}

int wsjtx_q65slot_iseq(int nutc, int ntrperiod)
{
    char cutc[7];
    int n = nutc;
    int ih, im, is, nsec;

    if (ntrperiod >= 60 && nutc <= 2359)
        n = 100 * n;
    snprintf(cutc, sizeof(cutc), "%6.6d", n);
    ih = field2(cutc);
    im = field2(cutc + 2);
    is = field2(cutc + 4);
    nsec = 3600 * ih + 60 * im + is;
    return (nsec / ntrperiod) % 2;
}

/* Nominal signal start sample for the time offset. */
static int slot_jpk0(float xdt, int ntrperiod)
{
    float v = (xdt + (ntrperiod <= 30 ? 0.5f : 1.0f)) * 6000.0f;
    int jpk0 = (int)v;

    return jpk0 < 0 ? 0 : jpk0;
}

static int slot_nsps(int ntrperiod)
{
    if (ntrperiod == 30)
        return 3600;
    if (ntrperiod == 60)
        return 7200;
    if (ntrperiod == 120)
        return 16000;
    if (ntrperiod == 300)
        return 41472;
    return 1800;
}

/* Unpack, dupe gate, SNR report, and callback row for one
 * decode. Returns nonzero on accept. The report feeds the
 * running SNR, carried by later failed refinements. */
static int slot_accept(wsjtx_q65slot_t *s,
    const int dat4[WSJTX_Q65DECODE_DAT4], float dtdec,
    float f0dec, float snr1a, int nutc, int idec, int ntrperiod,
    char decodes[][WSJTX_Q65DECODE_MSG], float *f0decodes,
    int *ndecodes, float *snr2, wsjtx_q65slot_cb cb, void *ctx)
{
    char c77[77];
    char decoded[WSJTX_Q65DECODE_MSG + 1];
    int nsnr, i;

    memset(decoded, ' ', WSJTX_Q65DECODE_MSG);
    decoded[WSJTX_Q65DECODE_MSG] = '\0';
    wsjtx_q65decode_c77(dat4, c77);
    wsjtx_jt77code_unpack77(s->jc, c77, 1, decoded);
    for (i = 0; i < *ndecodes; i++) {
        if (memcmp(decodes[i], decoded, WSJTX_Q65DECODE_MSG) ==
            0)
            return 0;
    }
    *ndecodes = *ndecodes + 1 < 100 ? *ndecodes + 1 : 100;
    memcpy(decodes[*ndecodes - 1], decoded,
        WSJTX_Q65DECODE_MSG);
    f0decodes[*ndecodes - 1] = f0dec;
    *snr2 = wsjtx_q65decode_snr(s->dec, s->sync, dat4, dtdec,
        f0dec);
    nsnr = (int)roundf(*snr2);
    cb(ctx, nutc, snr1a, nsnr, dtdec, f0dec, *snr2, decoded,
        idec, 1, ntrperiod);
    return 1;
}

int wsjtx_q65slot_decode(wsjtx_q65slot_t *s, const int16_t *iwave,
    int npts, const wsjtx_q65slot_opts_t *opts,
    wsjtx_q65slot_cb cb, wsjtx_q65slot_cand_cb cand_cb,
    void *ctx)
{
    int mode, nsps, ibwa, ibwb, maxiters, iseq, ncand, icand;
    int dat4[WSJTX_Q65DECODE_DAT4];
    int idec, ibw_win;
    int ndecodes = 0;
    char decodes[100][WSJTX_Q65DECODE_MSG];
    char decoded[WSJTX_Q65DECODE_MSG];
    float f0decodes[100];
    float f0, xdt, snr1, snr2, dtdec = 0.0f, f0dec = 0.0f, baud;
    const wsjtx_q65sync_cand_t *cands;

    if (s == NULL || iwave == NULL || opts == NULL || cb == NULL)
        return -1;
    if (opts->ntrperiod != 15 && opts->ntrperiod != 30 &&
        opts->ntrperiod != 60 && opts->ntrperiod != 120 &&
        opts->ntrperiod != 300)
        return -1;
    if (opts->nsubmode < 0 || opts->nsubmode > 4)
        return -1;
    if (npts != opts->ntrperiod * 12000)
        return -1;
    if ((opts->ndepth & ~3) != 0 || (opts->ndepth & 3) == 0)
        return -1;
    if (opts->max_drift < 0 || opts->max_drift >= 50)
        return -1;
    mode = 1 << opts->nsubmode;
    nsps = slot_nsps(opts->ntrperiod);
    baud = 12000.0f / (float)nsps;
    wsjtx_q65slot_spread(mode, opts->ndepth, &ibwa, &ibwb,
        &maxiters);
    iseq = wsjtx_q65slot_iseq(opts->nutc, opts->ntrperiod);
    if (!s->have_geom || opts->ntrperiod != s->g_period ||
        mode != s->g_mode || opts->clearave) {
        if (wsjtx_q65sync_setup(s->sync, opts->ntrperiod, mode,
            opts->emedelay) != 0)
            return -1;
        if (wsjtx_q65decode_setup(s->dec, opts->nsubmode, mode,
            nsps, ibwa, ibwb, maxiters) != 0)
            return -1;
        free(s->c00);
        s->c00 = NULL;
        free(s->c0);
        s->c0 = NULL;
        s->c00 = (wsjtx_complex_f *)malloc(
            (size_t)(npts / 2) * sizeof(*s->c00));
        s->c0 = (wsjtx_complex_f *)malloc(
            (size_t)(npts / 2) * sizeof(*s->c0));
        if (s->c00 == NULL || s->c0 == NULL)
            return -1;
        s->have_geom = 1;
        s->g_period = opts->ntrperiod;
        s->g_mode = mode;
        s->g_ibwa = ibwa;
        s->g_ibwb = ibwb;
        s->g_maxiters = maxiters;
        s->g_emedelay = opts->emedelay;
    } else {
        if (opts->emedelay != s->g_emedelay) {
            wsjtx_q65sync_set_emedelay(s->sync, opts->emedelay);
            s->g_emedelay = opts->emedelay;
        }
        if (ibwa != s->g_ibwa || ibwb != s->g_ibwb ||
            maxiters != s->g_maxiters) {
            if (wsjtx_q65decode_setup(s->dec, opts->nsubmode,
                mode, nsps, ibwa, ibwb, maxiters) != 0)
                return -1;
            s->g_ibwa = ibwa;
            s->g_ibwb = ibwb;
            s->g_maxiters = maxiters;
        }
    }
    wsjtx_jt77code_set_mycall(s->jc,
        opts->mycall != NULL ? opts->mycall : "");
    wsjtx_jt77code_set_dxcall(s->jc,
        opts->hiscall != NULL ? opts->hiscall : "");
    wsjtx_q65sync_symspec(s->sync, iwave, iseq, 1);
    wsjtx_q65sync_search(s->sync, opts->nfqso, opts->ntol,
        opts->nfa, opts->nfb, opts->max_drift, 0, iseq);
    f0 = wsjtx_q65sync_f0(s->sync);
    xdt = wsjtx_q65sync_xdt(s->sync);
    snr1 = wsjtx_q65sync_snr1(s->sync);
    wsjtx_q65decode_extract(s->dec, s->sync,
        wsjtx_q65sync_ipk(s->sync), wsjtx_q65sync_jpk(s->sync));
    snr2 = -999.0f;
    wsjtx_q65decode_run(s->dec, s->jc, ap0, ap0, 0, dat4,
        decoded, &snr2, &idec, &ibw_win);
    s->c00_ready = 0;
    s->ndupe_last = 0;
    s->top_idec = idec;
    s->top_f0 = f0;
    s->top_xdt = xdt;
    s->top_snr1 = snr1;
    if (idec < 0) {
        float xdt1, f1;
        int jpk0 = slot_jpk0(xdt, opts->ntrperiod);
        int ibw_o, irc_o, idfb, idtb, ndistb;

        if (wsjtx_q65slot_ana64(iwave, npts, s->c00) != 0)
            return -1;
        s->c00_ready = 1;
        wsjtx_q65decode_loops(s->dec, s->jc, s->c00, s->c0,
            npts / 2, opts->ndepth, jpk0, xdt, f0,
            wsjtx_q65sync_drift(s->sync), ap0, ap0, 0, &xdt1,
            &f1, &snr2, dat4, &idec, &ibw_o, &irc_o, &idfb,
            &idtb, &ndistb);
        if (cand_cb != NULL) {
            wsjtx_q65slot_cand_t rep;

            memset(&rep, 0, sizeof(rep));
            rep.f0 = f0;
            rep.xdt = xdt;
            rep.snr1 = snr1;
            rep.tried = 1;
            rep.jpk0 = jpk0;
            rep.f1 = f1;
            rep.xdt1 = xdt1;
            rep.snr2 = snr2;
            rep.idec = idec;
            rep.ibw = ibw_o;
            rep.irc = irc_o;
            rep.idfbest = idfb;
            rep.idtbest = idtb;
            rep.ndistbest = ndistb;
            memcpy(rep.dat4, dat4, sizeof(rep.dat4));
            cand_cb(ctx, &rep);
        }
        if (idec >= 0) {
            dtdec = xdt1;
            f0dec = f1;
        }
    } else {
        dtdec = xdt;
        f0dec = f0;
    }
    if (idec >= 0 && !slot_accept(s, dat4, dtdec, f0dec,
        snr1, opts->nutc, idec, opts->ntrperiod, decodes,
        f0decodes, &ndecodes, &snr2, cb, ctx))
        s->ndupe_last++;
    s->navg0 = 1000 * wsjtx_q65sync_navg(s->sync, 0) +
        wsjtx_q65sync_navg(s->sync, 1);
    s->iseq_last = iseq;
    ncand = wsjtx_q65sync_ncand(s->sync);
    cands = wsjtx_q65sync_cands(s->sync);
    for (icand = 1; icand <= ncand; icand++) {
        float f0c = cands[icand - 1].freq;
        float xdtc = cands[icand - 1].xdt;
        float snr1c = cands[icand - 1].snr;
        int skip = 0;
        int di;

        for (di = 0; di < ndecodes; di++) {
            float fdiff = f0c - f0decodes[di];
            float blo = -baud * (float)mode;
            float bhi = 65.0f * baud * (float)mode;

            if (fdiff > blo && fdiff < bhi)
                skip = 1;
        }
        if (skip) {
            if (cand_cb != NULL) {
                wsjtx_q65slot_cand_t rep;

                memset(&rep, 0, sizeof(rep));
                rep.icand = icand;
                rep.f0 = f0c;
                rep.xdt = xdtc;
                rep.snr1 = snr1c;
                cand_cb(ctx, &rep);
            }
            continue;
        }
        {
            float xdt1, f1;
            int jpk0 = slot_jpk0(xdtc, opts->ntrperiod);
            int ibw_o, irc_o, idfb, idtb, ndistb;

            if (!s->c00_ready) {
                if (wsjtx_q65slot_ana64(iwave, npts, s->c00) !=
                    0)
                    return -1;
                s->c00_ready = 1;
            }
            wsjtx_q65decode_loops(s->dec, s->jc, s->c00, s->c0,
                npts / 2, opts->ndepth, jpk0, xdtc, f0c,
                wsjtx_q65sync_drift(s->sync), ap0, ap0, 0,
                &xdt1, &f1, &snr2, dat4, &idec, &ibw_o,
                &irc_o, &idfb, &idtb, &ndistb);
            if (cand_cb != NULL) {
                wsjtx_q65slot_cand_t rep;

                memset(&rep, 0, sizeof(rep));
                rep.icand = icand;
                rep.f0 = f0c;
                rep.xdt = xdtc;
                rep.snr1 = snr1c;
                rep.tried = 1;
                rep.jpk0 = jpk0;
                rep.f1 = f1;
                rep.xdt1 = xdt1;
                rep.snr2 = snr2;
                rep.idec = idec;
                rep.ibw = ibw_o;
                rep.irc = irc_o;
                rep.idfbest = idfb;
                rep.idtbest = idtb;
                rep.ndistbest = ndistb;
                memcpy(rep.dat4, dat4, sizeof(rep.dat4));
                cand_cb(ctx, &rep);
            }
            if (idec >= 0) {
                dtdec = xdt1;
                f0dec = f1;
                if (!slot_accept(s, dat4, dtdec, f0dec, snr1c,
                    opts->nutc, idec, opts->ntrperiod, decodes,
                    f0decodes, &ndecodes, &snr2, cb, ctx))
                    s->ndupe_last++;
            }
        }
    }
    return 0;
}

int wsjtx_q65slot_navg0(const wsjtx_q65slot_t *s)
{
    return s->navg0;
}

int wsjtx_q65slot_last_iseq(const wsjtx_q65slot_t *s)
{
    return s->iseq_last;
}

int wsjtx_q65slot_c00_ready(const wsjtx_q65slot_t *s)
{
    return s->c00_ready;
}

const wsjtx_complex_f *wsjtx_q65slot_c00(
    const wsjtx_q65slot_t *s)
{
    return s->c00_ready ? s->c00 : NULL;
}

int wsjtx_q65slot_ndupe(const wsjtx_q65slot_t *s)
{
    return s->ndupe_last;
}

int wsjtx_q65slot_top_idec(const wsjtx_q65slot_t *s)
{
    return s->top_idec;
}

float wsjtx_q65slot_top_f0(const wsjtx_q65slot_t *s)
{
    return s->top_f0;
}

float wsjtx_q65slot_top_xdt(const wsjtx_q65slot_t *s)
{
    return s->top_xdt;
}

float wsjtx_q65slot_top_snr1(const wsjtx_q65slot_t *s)
{
    return s->top_snr1;
}

int wsjtx_q65slot_ncand(const wsjtx_q65slot_t *s)
{
    return wsjtx_q65sync_ncand(s->sync);
}

const wsjtx_q65sync_cand_t *wsjtx_q65slot_cands(
    const wsjtx_q65slot_t *s)
{
    return wsjtx_q65sync_cands(s->sync);
}
