/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4decode.h>
#include <wsjtx/jt4slot.h>
#include <wsjtx/jt4sync.h>
#include <wsjtx/jt65code.h>

/* Slot ported from WSJT-X lib/jt4_decode.f90 (the decode
 * wrapper, wsjt4, avg4, and getsnr). Module state becomes
 * workspace state; the timer calls, the average-message
 * file, the diagnostic unit, and the candidate callsign
 * file stay out. The list UTCs and the EME delay, DT
 * tolerance, and second-pass arguments only guard
 * upstream and stay out with them. Fallback fields that
 * read stale or uninitialized state upstream when no
 * candidate qualifies reset every call instead. */

#define JT4_NSPS 1260
#define JT4_NH 630
#define JT4_DD11 661500
#define JT4_DAT ((JT4_DD11 + 1) / 2 + 8)

static const int jt4_nch[7] = { 1, 2, 4, 9, 18, 36, 72 };

struct wsjtx_jt4slot {
    wsjtx_jt65code_t *code;
    wsjtx_jt4sync_t *sync;
    wsjtx_jt4decode_t *dec;
    wsjtx_fft_t *plan;
    float *dd11;
    float *dat;
    float *s2;
    float *rsymbol;
    float *ppsave;
    int iutc[WSJTX_JT4SLOT_MAXAVE];
    int nfsave[WSJTX_JT4SLOT_MAXAVE];
    float syncsave[WSJTX_JT4SLOT_MAXAVE];
    float dtsave[WSJTX_JT4SLOT_MAXAVE];
    float flipsave[WSJTX_JT4SLOT_MAXAVE];
    int nsave;
    int nutc0;
    int nfreq0;
    float dtdiff;
    int first;
    int avg_first;
};

wsjtx_jt4slot_t *wsjtx_jt4slot_alloc(void)
{
    wsjtx_jt4slot_t *s =
        (wsjtx_jt4slot_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->code = wsjtx_jt65code_alloc();
    s->sync = wsjtx_jt4sync_alloc();
    s->dec = wsjtx_jt4decode_alloc();
    s->plan = wsjtx_fft_alloc(JT4_NSPS);
    s->dd11 = (float *)malloc(
        (size_t)JT4_DD11 * sizeof(float));
    s->dat = (float *)malloc(
        (size_t)JT4_DAT * sizeof(float));
    s->s2 = (float *)malloc((size_t)WSJTX_JT4SYNC_NH *
        WSJTX_JT4SYNC_NSMAX * sizeof(float));
    s->rsymbol = (float *)malloc(
        (size_t)WSJTX_JT4DECODE_NSYM * 7 * sizeof(float));
    s->ppsave = (float *)malloc(
        (size_t)WSJTX_JT4SLOT_MAXAVE * 7 *
        WSJTX_JT4DECODE_NSYM * sizeof(float));
    if (s->code == NULL || s->sync == NULL ||
        s->dec == NULL || s->plan == NULL ||
        s->dd11 == NULL || s->dat == NULL ||
        s->s2 == NULL || s->rsymbol == NULL ||
        s->ppsave == NULL) {
        wsjtx_jt4slot_free(s);
        return NULL;
    }
    s->nutc0 = -999;
    s->nfreq0 = -999999;
    s->first = 1;
    s->avg_first = 1;
    return s;
}

void wsjtx_jt4slot_free(wsjtx_jt4slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_jt65code_free(s->code);
    wsjtx_jt4sync_free(s->sync);
    wsjtx_jt4decode_free(s->dec);
    wsjtx_fft_free(s->plan);
    free(s->dd11);
    free(s->dat);
    free(s->s2);
    free(s->rsymbol);
    free(s->ppsave);
    free(s);
}

/* Mean and RMS of x skipping the peak neighborhood, for
 * the SNR floor. */
static void jt4_averms(const float *x, int n, int nskip,
    float *ave, float *rms)
{
    float s = 0.0f, sq = 0.0f;
    int ipk = 0, i, ns = 0;

    for (i = 1; i < n; i++) {
        if (x[i] > x[ipk])
            ipk = i;
    }
    for (i = 0; i < n; i++) {
        if (nskip < 0 || abs(i - ipk) > nskip) {
            s += x[i];
            sq += x[i] * x[i];
            ns++;
        }
    }
    *ave = s / (float)ns;
    *rms = sqrtf(sq / (float)ns - *ave * *ave);
}

/* Three-point 1-2-1 smoother, endpoints fixed. */
static void jt4_smo121(float *x, int nz)
{
    float x0 = x[0], x1;
    int i;

    for (i = 1; i < nz - 1; i++) {
        x1 = x[i];
        x[i] = 0.5f * x[i] + 0.25f * (x0 + x[i + 1]);
        x0 = x1;
    }
}

/* Power ratio in dB with the low floor. */
static float jt4_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

/* Integer SNR from the raw data, the time offset, and
 * the decoded message: per-symbol spectra shifted so
 * every tone lands on the lowest, then the peak lobe
 * over the noise floor. The unused tone-slope line and
 * the lobe width stay out. */
static void jt4_getsnr(wsjtx_jt4slot_t *s, const float *dat,
    int npts, int mode4, float dtx, const char *decoded,
    int *nsnr)
{
    float x[JT4_NSPS];
    float savg[JT4_NH];
    float mag2[JT4_NSPS / 2 + 1];
    char msgsent[23];
    int itone[206];
    float dt = 1.0f / 5512.5f;
    float df = 5512.5f / (float)JT4_NSPS;
    float ave, rms, psig, pnoise, snrdb;
    int istart, itype, i, j, k, nshift, ipk;

    wsjtx_jt4code_gen4(s->code, decoded, 0, msgsent, itone,
        &itype);
    istart = (int)((dtx + 1.08f) / dt);
    for (i = 0; i < JT4_NH; i++)
        savg[i] = 0.0f;
    for (j = 0; j < 206; j++) {
        memset(x, 0, sizeof(x));
        for (i = 0; i < JT4_NSPS; i++) {
            k = j * JT4_NSPS + i + istart;
            if (k >= 0 && k < npts)
                x[i] = dat[k];
        }
        wsjtx_fft_forward_mag2(s->plan, x, mag2);
        nshift = mode4 * itone[j];
        for (i = 0; i < JT4_NH; i++)
            savg[i] += mag2[(i + nshift) % JT4_NH + 1];
    }
    jt4_averms(savg, JT4_NH, mode4 / 2, &ave, &rms);
    for (i = 0; i < JT4_NH; i++)
        savg[i] = (savg[i] - ave) / rms;
    for (i = 0; i < mode4 / 4; i++)
        jt4_smo121(savg, JT4_NH);
    ipk = 0;
    for (i = 1; i < JT4_NH; i++) {
        if (savg[i] > savg[ipk])
            ipk = i;
    }
    psig = 0.0f;
    for (i = ipk; i >= 0; i--) {
        if (savg[i] < 0.0f)
            break;
        psig += savg[i];
    }
    for (i = ipk; i < JT4_NH; i++) {
        if (savg[i] < 0.0f)
            break;
        psig += savg[i];
    }
    pnoise = 2500.0f * sqrtf(206.0f) / df;
    snrdb = jt4_db(psig / pnoise);
    *nsnr = (int)roundf(snrdb);
}

/* Blank a 23-char message field. */
static void jt4_blank(char *msg)
{
    memset(msg, ' ', 22);
    msg[22] = '\0';
}

/* Decodes the message average: save the current symbols
 * unless this minute and frequency already have a slot,
 * fold the matching slots, report every live slot, and
 * run Fano with the deep fallback over the average. The
 * caller bumps nsave first. nfanoave, ndeepave, and
 * ichbest only assign on their success paths; qave and
 * deepave reset on entry. The unused spread block stays
 * out. */
static void jt4_avg(wsjtx_jt4slot_t *s,
    const wsjtx_jt4slot_opts_t *opts, int nutc, float snrsync,
    float dtxx, float flip, int nfqso, int mode4, char *avemsg,
    float *qave, char *deepave, int *ichbest, int *nfanoave,
    int *ndeepave, wsjtx_jt4slot_avgcb avgcb, void *avgctx)
{
    float sym[WSJTX_JT4DECODE_NSYM][7];
    float col[WSJTX_JT4DECODE_NSYM];
    char deepbest[23];
    float qbest, ql;
    int used[WSJTX_JT4SLOT_MAXAVE];
    int nsum, ncount, kbest;
    int ich1, ich2 = 0, i, k, r;
    const char *mycall = opts->mycall != NULL ?
        opts->mycall : "";
    const char *hiscall = opts->hiscall != NULL ?
        opts->hiscall : "";
    const char *hisgrid = opts->hisgrid != NULL ?
        opts->hisgrid : "";

    if (s->avg_first) {
        for (i = 0; i < WSJTX_JT4SLOT_MAXAVE; i++)
            s->iutc[i] = -1;
        s->dtdiff = 0.2f;
        s->avg_first = 0;
        s->nsave = 1;
    }
    jt4_blank(avemsg);
    jt4_blank(deepave);
    jt4_blank(deepbest);
    *qave = 0.0f;
    for (i = 0; i < WSJTX_JT4SLOT_MAXAVE; i++) {
        if (nutc == s->iutc[i] &&
            abs(nfqso - s->nfsave[i]) <= opts->ntol)
            goto accum;
    }
    s->iutc[s->nsave - 1] = nutc;
    s->syncsave[s->nsave - 1] = snrsync;
    s->dtsave[s->nsave - 1] = dtxx;
    s->nfsave[s->nsave - 1] = nfqso;
    s->flipsave[s->nsave - 1] = flip;
    memcpy(s->ppsave + (size_t)(s->nsave - 1) * 7 *
        WSJTX_JT4DECODE_NSYM, s->rsymbol,
        (size_t)7 * WSJTX_JT4DECODE_NSYM * sizeof(float));
accum:
    memset(sym, 0, sizeof(sym));
    nsum = 0;
    for (i = 0; i < WSJTX_JT4SLOT_MAXAVE; i++) {
        used[i] = 0;
        if (s->iutc[i] < 0)
            continue;
        if (s->iutc[i] % 2 != nutc % 2)
            continue;
        if (fabsf(dtxx - s->dtsave[i]) > s->dtdiff)
            continue;
        if (abs(nfqso - s->nfsave[i]) > opts->ntol)
            continue;
        if (flip != s->flipsave[i])
            continue;
        for (k = 0; k < 7; k++) {
            for (r = 0; r < WSJTX_JT4DECODE_NSYM; r++) {
                sym[r][k] += s->ppsave[((size_t)i * 7 +
                    (size_t)k) * WSJTX_JT4DECODE_NSYM +
                    (size_t)r];
            }
        }
        used[i] = 1;
        nsum++;
    }
    if (nsum > 0) {
        for (k = 0; k < 7; k++) {
            for (r = 0; r < WSJTX_JT4DECODE_NSYM; r++)
                sym[r][k] /= (float)nsum;
        }
    }
    for (i = 0; i < s->nsave; i++) {
        if (avgcb != NULL) {
            avgcb(avgctx, used[i], s->iutc[i],
                s->syncsave[i], s->dtsave[i], s->nfsave[i],
                s->flipsave[i] < 0.0f);
        }
    }
    ich1 = opts->minw + 1;
    for (k = 1; k <= 7; k++) {
        if (jt4_nch[k - 1] <= mode4)
            ich2 = k;
    }
    kbest = ich1;
    for (k = ich1; k <= ich2; k++) {
        for (r = 0; r < WSJTX_JT4DECODE_NSYM; r++)
            col[r] = sym[r][k - 1];
        wsjtx_jt4decode_extract(s->dec, s->code, col, avemsg,
            &ncount, NULL);
        *nfanoave = 0;
        if (ncount >= 0) {
            *ichbest = k;
            *nfanoave = nsum;
            return;
        }
        if (jt4_nch[k - 1] >= mode4)
            break;
    }
    if ((opts->ndepth & 32) == 32) {
        qbest = 0.0f;
        for (k = ich1; k <= ich2; k++) {
            for (r = 0; r < WSJTX_JT4DECODE_NSYM; r++)
                col[r] = sym[r][k - 1];
            wsjtx_jt4decode_deep(s->dec, s->code, col + 1, 0,
                1.0f, mycall, hiscall, hisgrid, opts->call3,
                opts->ncall3, deepave, &ql, NULL);
            if (ql > qbest) {
                qbest = ql;
                memcpy(deepbest, deepave, 23);
                kbest = k;
                *ndeepave = nsum;
            }
            if (jt4_nch[k - 1] >= mode4)
                break;
        }
        memcpy(deepave, deepbest, 23);
        *qave = qbest;
        *ichbest = kbest;
    }
}

int wsjtx_jt4slot_decode(wsjtx_jt4slot_t *s, const int16_t *id2,
    int npts, const wsjtx_jt4slot_opts_t *opts,
    wsjtx_jt4slot_cb cb, void *ctx,
    wsjtx_jt4slot_avgcb avgcb, void *avgctx)
{
    char decoded[23], deepmsg[23], avemsg[23], deepave[23];
    char deepmsg0[23], deepave1[23], blank[23];
    float dtx, dfx, snrx, snrsync, flip, width, sync;
    float syncmin, dtxz, qbest, qabest, qual, qave;
    float dtx0, dtx1;
    int nfreqz, nfreq, nfreq1, nsnr, nq1, naggressive;
    int nuse, n11, n2, nsteps, mode4, idt, i;
    int nfano, ich, ich0, ich1s, nfanoave, ndeepave;
    int prtavg;
    char csync;
    const char *mycall;
    const char *hiscall;
    const char *hisgrid;

    if (s == NULL || id2 == NULL || opts == NULL)
        return -1;
    if (opts->ncall3 < 0 ||
        (opts->call3 == NULL && opts->ncall3 > 0))
        return -1;
    if (opts->nsubmode < 0 || opts->nsubmode > 6)
        return -1;
    if (opts->minw < 0 || opts->minw > 6)
        return -1;
    if (npts < WSJTX_JT4SLOT_MINPTS)
        return -1;
    nuse = npts > WSJTX_JT4SLOT_MAXPTS ?
        WSJTX_JT4SLOT_MAXPTS : npts;
    mycall = opts->mycall != NULL ? opts->mycall : "";
    hiscall = opts->hiscall != NULL ? opts->hiscall : "";
    hisgrid = opts->hisgrid != NULL ? opts->hisgrid : "";
    mode4 = jt4_nch[opts->nsubmode];
    jt4_blank(blank);

    if (s->first) {
        s->nsave = 0;
        s->first = 0;
    }
    syncmin = 1.0f + (float)opts->minsync;
    naggressive = (opts->ndepth & 7) >= 2;
    nq1 = naggressive ? 1 : 3;
    if (opts->clearave) {
        s->nsave = 0;
        for (i = 0; i < WSJTX_JT4SLOT_MAXAVE; i++) {
            s->iutc[i] = -1;
            s->nfsave[i] = 0;
            s->dtsave[i] = 0.0f;
            s->syncsave[i] = 0.0f;
        }
        memset(s->ppsave, 0, (size_t)WSJTX_JT4SLOT_MAXAVE *
            7 * WSJTX_JT4DECODE_NSYM * sizeof(float));
    }

    n11 = wsjtx_jt4sync_resample(s->sync, id2, nuse, s->dd11);
    n2 = wsjtx_jt4sync_lowpass(s->sync, s->dd11, n11, s->dat);
    nsteps = wsjtx_jt4sync_spectra(s->sync, s->dat, n2, s->s2);
    dtx = 0.0f;
    dfx = 0.0f;
    snrsync = 0.0f;
    flip = 0.0f;
    width = 0.0f;
    wsjtx_jt4sync_search(s->sync, s->s2, nsteps, opts->ntol,
        opts->nfqso, mode4, opts->minw + 1, &dtx, &dfx,
        &snrx, &snrsync, &flip, &width, NULL, NULL);
    (void)snrx;
    (void)width;
    sync = snrsync;
    dtxz = dtx - 0.8f;
    nfreqz = (int)roundf(dfx);
    if (sync < syncmin) {
        if (cb != NULL) {
            cb(ctx, -26, dtxz, nfreqz, 0, ' ', 0, blank,
                0.0f, 0, 0, 0);
        }
        return 0;
    }

    nsnr = (int)roundf(snrsync - 22.9f);
    csync = flip < 0.0f ? '#' : '*';
    qbest = 0.0f;
    qabest = 0.0f;
    prtavg = 0;
    dtx0 = 0.0f;
    ich0 = 0;
    jt4_blank(deepmsg0);
    dtx1 = 0.0f;
    nfreq1 = 0;
    ich1s = 0;
    jt4_blank(deepave1);
    nfanoave = 0;
    ndeepave = 0;
    qave = 0.0f;
    jt4_blank(avemsg);
    jt4_blank(deepave);

    for (idt = -2; idt <= 2; idt++) {
        dtx = dtxz + 0.03f * (float)idt;
        nfreq = nfreqz;
        wsjtx_jt4decode_decode(s->dec, s->code, s->dat, n2,
            dtx, nfreq, flip, mode4, opts->ndepth, 0,
            opts->minw, mycall, hiscall, hisgrid, opts->call3,
            opts->ncall3, decoded, &nfano, deepmsg, &qual,
            &ich, s->rsymbol);
        if (nfano > 0) {
            jt4_getsnr(s, s->dat, n2, mode4, dtx, decoded,
                &nsnr);
            if (cb != NULL) {
                cb(ctx, nsnr, dtx, nfreq, 1, csync, 0,
                    decoded, 99.0f, ich, 0, 0);
            }
            return 0;
        }
        if (qual > qbest) {
            dtx0 = dtx;
            s->nfreq0 = nfreq;
            memcpy(deepmsg0, deepmsg, 23);
            ich0 = ich;
            qbest = qual;
        }
        if (idt != 0)
            continue;
        if ((opts->ndepth & 16) == 16 && !prtavg) {
            if (opts->nutc != s->nutc0 ||
                abs(nfreq - s->nfreq0) > opts->ntol) {
                s->nutc0 = opts->nutc;
                s->nfreq0 = nfreq;
                s->nsave++;
                s->nsave = (s->nsave - 1) % 64 + 1;
                /* The average decode reuses the width
                 * decode's width on paths the averager
                 * leaves alone. */
                jt4_avg(s, opts, opts->nutc, sync, dtx, flip,
                    nfreq, mode4, avemsg, &qave, deepave,
                    &ich, &nfanoave, &ndeepave, avgcb,
                    avgctx);
            }
            if (nfanoave > 0) {
                if (cb != NULL) {
                    cb(ctx, nsnr, dtx, nfreq, 1, csync, 0,
                        avemsg, 99.0f, ich, 1, nfanoave);
                }
                prtavg = 1;
                continue;
            }
            if (qave > qabest) {
                dtx1 = dtx;
                nfreq1 = nfreq;
                memcpy(deepave1, deepave, 23);
                ich1s = ich;
                qabest = qave;
            }
        }
    }

    dtx = dtx0;
    memcpy(deepmsg, deepmsg0, 23);
    ich = ich0;
    qual = qbest;
    if (cb != NULL) {
        if (qual > 0.0f) {
            jt4_getsnr(s, s->dat, n2, mode4, dtx, deepmsg,
                &nsnr);
        }
        if ((int)qual >= nq1) {
            cb(ctx, nsnr, dtx, nfreqz, 1, csync, 1, deepmsg,
                qual, ich, 0, 0);
        } else {
            cb(ctx, nsnr, dtxz, nfreqz, 1, csync, 0, blank,
                0.0f, ich, 0, 0);
        }
    }

    dtx = dtx1;
    nfreq = nfreq1;
    memcpy(deepave, deepave1, 23);
    ich = ich1s;
    qave = qabest;
    if (cb != NULL && ndeepave >= 2 && (int)qave >= nq1) {
        cb(ctx, nsnr, dtx, nfreq, 1, csync, 1, deepave,
            qave, ich, 1, ndeepave);
    }
    return 0;
}
