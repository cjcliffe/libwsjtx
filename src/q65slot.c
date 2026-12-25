/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/ft8ap.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65ap.h>
#include <wsjtx/q65code.h>
#include <wsjtx/q65decode.h>
#include <wsjtx/q65slot.h>
#include <wsjtx/q65sync.h>

struct wsjtx_q65slot {
    wsjtx_q65sync_t *sync;
    wsjtx_q65decode_t *dec;
    wsjtx_jt77code_t *jc;
    wsjtx_q65code_t *qc;
    int (*codewords)[WSJTX_Q65AP_CWLEN];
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
    int hist_n;
    int hist_f0[100];
    char hist_msg[100][37];
    int ncallers;
    wsjtx_q65ap_caller_t callers[WSJTX_Q65AP_MAXCALLERS];
    int nqf_n;
    int nqf[20];
    int ncw;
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
    s->qc = wsjtx_q65code_alloc();
    s->codewords = (int (*)[WSJTX_Q65AP_CWLEN])malloc(
        (size_t)WSJTX_Q65AP_MAXCW * WSJTX_Q65AP_CWLEN *
        sizeof(int));
    if (s->sync == NULL || s->dec == NULL || s->jc == NULL ||
        s->qc == NULL || s->codewords == NULL) {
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
    wsjtx_q65code_free(s->qc);
    free(s->codewords);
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

/* Blank-padded 12-character call field, NULL for blank. */
static void slot_call12(const char *call, char out[12])
{
    size_t n = 0;

    memset(out, ' ', 12);
    if (call != NULL) {
        n = strlen(call);
        if (n > 12)
            n = 12;
        memcpy(out, call, n);
    }
}

/* AP pass loop over the refinement loops for one sync
 * point, shared by the top fallback and the candidate
 * loop. Pass zero runs without AP information; later
 * passes run the QSO-progress masks, stopping at the
 * first decode. Reports the last pass run. */
static void slot_ap_passes(wsjtx_q65slot_t *s, int npts2,
    int ndepth, int jpk0, float xdt0, float f0,
    const int apsym0[WSJTX_Q65AP_NAPSYM], const int aph10[10],
    int progress, int lapcqonly, int ncontest, int npass,
    float *xdt1, float *f1,
    float *snr2, int dat4[WSJTX_Q65DECODE_DAT4], int *idec,
    int *ibw_o, int *irc_o, int *idfb, int *idtb, int *ndistb)
{
    int apmask[WSJTX_Q65DECODE_DAT4];
    int apsymbols[WSJTX_Q65DECODE_DAT4];
    int ipass;

    for (ipass = 0; ipass <= npass; ipass++) {
        const int *mp = ap0, *sp = ap0;
        int iaptype = 0;

        if (ipass >= 1) {
            iaptype = wsjtx_q65ap_masks(progress, ipass,
                ncontest, lapcqonly, apsym0, aph10, apmask,
                apsymbols);
            mp = apmask;
            sp = apsymbols;
        }
        wsjtx_q65decode_loops(s->dec, s->jc, s->c00, s->c0,
            npts2, ndepth, jpk0, xdt0, f0,
            wsjtx_q65sync_drift(s->sync), mp, sp, iaptype,
            xdt1, f1, snr2, dat4, idec, ibw_o, irc_o, idfb,
            idtb, ndistb);
        if (*idec >= 0)
            break;
    }
}

/* List sync and decode for one spectra plane. f0 and
 * xdt take the list winners on a hit. Retry mode reads
 * the drift-compensated plane with the strict gate,
 * always takes the list winners, and reports a hit as
 * idec 5. Returns 0, or -1 on allocation failure. */
static int slot_q3(wsjtx_q65slot_t *s, int ncw, int mode,
    int nfqso, int ntol, int iavg, int iseq, int retry,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win, float *f0, float *xdt)
{
    int q3ipk, q3jpk, imsg_best, i0, ia, ia2;
    float q3f0, q3xdt, better;
    float *ccf1;
    int plane = retry ? 3 : iavg;

    *idec = -1;
    if (ncw <= 0)
        return 0;
    wsjtx_q65decode_ccf85_geom(wsjtx_q65sync_df(s->sync), mode,
        nfqso, ntol, &i0, &ia, &ia2);
    ccf1 = (float *)malloc((size_t)(2 * ia2 + 1) *
        sizeof(*ccf1));
    if (ccf1 == NULL)
        return -1;
    if (wsjtx_q65decode_ccf85(s->sync, &s->codewords[0][0],
        ncw, nfqso, i0, ia, ia2, plane, iseq, &q3ipk, &q3jpk,
        &q3f0, &q3xdt, &imsg_best, &better, ccf1) != 0) {
        free(ccf1);
        return -1;
    }
    free(ccf1);
    if (retry) {
        *f0 = q3f0;
        *xdt = q3xdt;
    }
    if (better >= 1.10f || (!retry && mode >= 8)) {
        wsjtx_q65decode_extract(s->dec, s->sync, q3ipk, q3jpk,
            plane, iseq);
        wsjtx_q65decode_run_q3(s->dec, s->jc,
            &s->codewords[0][0], ncw, dat4, decoded, snr2,
            idec, ibw_win);
        if (*idec == 3) {
            *f0 = q3f0;
            *xdt = q3xdt;
            if (retry)
                *idec = 5;
        }
    }
    return 0;
}

/* Pinned-progress AP loop over the workspace grid. */
static void slot_q012(wsjtx_q65slot_t *s,
    const int apsym0[WSJTX_Q65AP_NAPSYM], const int aph10[10],
    int ncontest, int npass012,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win)
{
    int apmask[WSJTX_Q65DECODE_DAT4];
    int apsymbols[WSJTX_Q65DECODE_DAT4];
    int ipass, iaptype;

    *idec = -1;
    for (ipass = 0; ipass <= npass012; ipass++) {
        const int *mp = ap0, *sp = ap0;

        iaptype = 0;
        if (ipass >= 1) {
            iaptype = wsjtx_q65ap_masks(0, ipass, ncontest, 0,
                apsym0, aph10, apmask, apsymbols);
            mp = apmask;
            sp = apsymbols;
        }
        wsjtx_q65decode_run(s->dec, s->jc, mp, sp, iaptype,
            dat4, decoded, snr2, idec, ibw_win);
        if (*idec >= 0)
            break;
    }
}

/* Contest history load with the 24 h purge. The scan
 * runs a fixed trip count over the loaded entries: a
 * purge shifts the tail left but the scan keeps
 * advancing, so an entry shifted into a passed slot
 * survives and the stale copy past the shrunken count
 * can itself be purged. Out-of-range counts empty the
 * history. A zero clock keeps every entry. */
static void slot_hist_load(wsjtx_q65slot_t *s,
    const wsjtx_q65ap_caller_t *callers, int ncallers,
    long now)
{
    int n, trip, j, k;

    if (ncallers < 0 ||
        ncallers > WSJTX_Q65AP_MAXCALLERS ||
        (ncallers > 0 && callers == NULL))
        ncallers = 0;
    n = ncallers;
    for (j = 0; j < n; j++)
        s->callers[j] = callers[j];
    trip = n;
    for (j = 0; j < trip; j++) {
        float hours =
            (float)(now - s->callers[j].nsec) / 3600.0f;
        if (hours > 24.0f) {
            for (k = j; k < n - 1; k++)
                s->callers[k] = s->callers[k + 1];
            n--;
        }
    }
    s->ncallers = n;
}

/* Decode-history save into the 100-deep ring, saturated. */
static void slot_hist_save(wsjtx_q65slot_t *s, int f0,
    const char *msg)
{
    int i;

    if (s->hist_n >= 100) {
        for (i = 0; i < 99; i++) {
            int k;

            s->hist_f0[i] = s->hist_f0[i + 1];
            for (k = 0; k < 37; k++)
                s->hist_msg[i][k] = s->hist_msg[i + 1][k];
        }
        s->hist_n = 99;
    }
    s->hist_f0[s->hist_n] = f0;
    for (i = 0; i < 37; i++) {
        char ch = msg[i];
        s->hist_msg[s->hist_n][i] = ch == '\0' ? ' ' : ch;
    }
    s->hist_n++;
}

/* Decode-history lookup: with a blank hiscall, the
 * newest decode within 10 Hz whose first token is 3 to
 * 12 chars long supplies the second token as hiscall
 * and the third as hisgrid when the grid validates;
 * otherwise both stay blank. */
static void slot_hist_lookup(wsjtx_q65slot_t *s, int f0,
    char *hiscall, char *hisgrid)
{
    int i, i1, i2, k;

    if (hiscall[0] != ' ' || hiscall[1] != ' ' ||
        hiscall[2] != ' ')
        return;
    for (i = 0; i < 12; i++)
        hiscall[i] = ' ';
    for (i = 0; i < 6; i++)
        hisgrid[i] = ' ';
    for (i = s->hist_n - 1; i >= 0; i--) {
        char g4[4];

        if (abs(s->hist_f0[i] - f0) > 10)
            continue;
        i1 = -1;
        for (k = 0; k < 37; k++) {
            if (s->hist_msg[i][k] == ' ') {
                i1 = k;
                break;
            }
        }
        if (i1 < 3 || i1 > 12)
            continue;
        i2 = -1;
        for (k = i1 + 1; k < 37; k++) {
            if (s->hist_msg[i][k] == ' ') {
                i2 = k;
                break;
            }
        }
        if (i2 < 0)
            i2 = i1;
        for (k = 0; k < 12 && i1 + 1 + k < i2; k++)
            hiscall[k] = s->hist_msg[i][i1 + 1 + k];
        for (k = 0; k < 4; k++)
            g4[k] = ' ';
        for (k = 0; k < 4 && i2 + 1 + k < 37; k++)
            g4[k] = s->hist_msg[i][i2 + 1 + k];
        if (g4[0] >= 'A' && g4[0] <= 'R' &&
            g4[1] >= 'A' && g4[1] <= 'R' &&
            g4[2] >= '0' && g4[2] <= '9' &&
            g4[3] >= '0' && g4[3] <= '9' &&
            !(g4[0] == 'R' && g4[1] == 'R' &&
            g4[2] == '7' && g4[3] == '3')) {
            for (k = 0; k < 4; k++)
                hisgrid[k] = g4[k];
        }
        return;
    }
}

/* Contest-history update from one decoded message, stamped
 * with now. The second token is the DX call and the third
 * starts the DX grid. A known call is refreshed; a new
 * call with a valid grid is appended, dropping the oldest
 * entry at the cap. Messages with compound calls are
 * ignored. The file write stays out. */
static void slot_hist2(wsjtx_q65slot_t *s, const char *msg,
    int nfreq, long now)
{
    char msg0[37];
    char c6[6], g4[4];
    int i, j, i0, i1, i2, k;

    for (i = 0; i < 37; i++) {
        char ch = msg[i];
        msg0[i] = ch == '\0' ? ' ' : ch;
    }
    for (i = 0; i < 37; i++) {
        if (msg0[i] == '/')
            return;
    }
    i0 = -1;
    for (i = 0; i + 2 < 37; i++) {
        if (msg0[i] == ' ' && msg0[i + 1] == 'R' &&
            msg0[i + 2] == ' ') {
            i0 = i;
            break;
        }
    }
    if (i0 >= 6) {
        for (i = i0 + 1; i + 2 < 37; i++)
            msg0[i] = msg0[i + 2];
        msg0[35] = ' ';
        msg0[36] = ' ';
    }
    i1 = -1;
    for (i = 0; i < 37; i++) {
        if (msg0[i] == ' ') {
            i1 = i;
            break;
        }
    }
    for (i = 0; i < 6; i++)
        c6[i] = ' ';
    for (i = 0; i < 4; i++)
        g4[i] = ' ';
    if (i1 >= 3 && i1 <= 12) {
        i2 = -1;
        for (i = i1 + 1; i < 37; i++) {
            if (msg0[i] == ' ') {
                i2 = i;
                break;
            }
        }
        if (i2 < 0)
            i2 = i1;
        for (k = 0; k < 6 && i1 + 1 + k < i2; k++)
            c6[k] = msg0[i1 + 1 + k];
        for (k = 0; k < 4 && i2 + 1 + k < 37; k++)
            g4[k] = msg0[i2 + 1 + k];
    }
    for (j = 0; j < s->ncallers; j++) {
        char cj[6];
        int same = 1;
        for (i = 0; i < 6; i++)
            cj[i] = ' ';
        for (i = 0; i < 6 && s->callers[j].call[i] != '\0';
            i++)
            cj[i] = s->callers[j].call[i];
        for (i = 0; i < 6; i++) {
            if (cj[i] != c6[i]) {
                same = 0;
                break;
            }
        }
        if (same) {
            s->callers[j].nsec = now;
            s->callers[j].nfreq = nfreq;
            return;
        }
    }
    if (!(g4[0] >= 'A' && g4[0] <= 'R' &&
        g4[1] >= 'A' && g4[1] <= 'R' &&
        g4[2] >= '0' && g4[2] <= '9' &&
        g4[3] >= '0' && g4[3] <= '9') ||
        (g4[0] == 'R' && g4[1] == 'R' && g4[2] == '7' &&
        g4[3] == '3'))
        return;
    if (s->ncallers >= WSJTX_Q65AP_MAXCALLERS) {
        for (j = 0; j < s->ncallers - 1; j++)
            s->callers[j] = s->callers[j + 1];
        s->ncallers--;
    }
    for (i = 0; i < 6 && c6[i] != ' '; i++)
        s->callers[s->ncallers].call[i] = c6[i];
    s->callers[s->ncallers].call[i] = '\0';
    for (i = 0; i < 4; i++)
        s->callers[s->ncallers].grid[i] = g4[i];
    s->callers[s->ncallers].grid[4] = '\0';
    s->callers[s->ncallers].nsec = now;
    s->callers[s->ncallers].nfreq = nfreq;
    s->ncallers++;
}

/* Unpack, dupe gate, SNR report, and callback row for one
 * decode. Returns nonzero on accept. The report feeds the
 * running SNR, carried by later failed refinements. The
 * SNR reads the last decode plane; AutoClrAvg wipes the
 * running average on an in-tolerance accept, except on
 * lagain decodes. */
static int slot_accept(wsjtx_q65slot_t *s,
    const int dat4[WSJTX_Q65DECODE_DAT4], float dtdec,
    float f0dec, float snr1a, int nutc, int idec, int nused,
    int iavg, int iseq, const wsjtx_q65slot_opts_t *opts,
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
        f0dec, iavg, iseq);
    nsnr = (int)roundf(*snr2);
    cb(ctx, nutc, snr1a, nsnr, dtdec, f0dec, *snr2, decoded,
        idec, nused, opts->ntrperiod);
    if (opts->ncontest == 1)
        slot_hist2(s, decoded, (int)roundf(f0dec),
            opts->hist_now);
    else
        slot_hist_save(s, (int)roundf(f0dec), decoded);
    if ((opts->ndepth & 128) != 0 && !opts->lagain &&
        (int)fabsf(f0dec - (float)opts->nfqso) <= opts->ntol)
        wsjtx_q65sync_clravg(s->sync, iseq);
    return 1;
}

/* Averaged decodes over the iseq plane: list decode, then
 * the pinned AP loop when the list misses. Refreshes the
 * accept estimates from each average search, marking the
 * last decode tried. Returns 0, or -1 on allocation
 * failure. */
static int slot_averages(wsjtx_q65slot_t *s,
    const wsjtx_q65slot_opts_t *opts, int iseq, int mode,
    int ncw, const int apsym0[WSJTX_Q65AP_NAPSYM],
    const int aph10[10],
    int npass012, int dat4[WSJTX_Q65DECODE_DAT4],
    char decoded[WSJTX_Q65DECODE_MSG], float *snr2, int *idec,
    int *ibw_win, float *f0, float *xdt, float *snr1,
    int *iavg)
{
    *iavg = 1;
    wsjtx_q65sync_search(s->sync, opts->nfqso, opts->ntol,
        opts->nfa, opts->nfb, opts->max_drift, 1, iseq);
    *f0 = wsjtx_q65sync_f0(s->sync);
    *xdt = wsjtx_q65sync_xdt(s->sync);
    *snr1 = wsjtx_q65sync_snr1(s->sync);
    if (slot_q3(s, ncw, mode, opts->nfqso, opts->ntol, 1,
        iseq, 0, dat4, decoded, snr2, idec, ibw_win, f0,
        xdt) != 0)
        return -1;
    if (*idec >= 0)
        return 0;
    *iavg = 2;
    wsjtx_q65sync_search(s->sync, opts->nfqso, opts->ntol,
        opts->nfa, opts->nfb, opts->max_drift, 2, iseq);
    *f0 = wsjtx_q65sync_f0(s->sync);
    *xdt = wsjtx_q65sync_xdt(s->sync);
    *snr1 = wsjtx_q65sync_snr1(s->sync);
    wsjtx_q65decode_extract(s->dec, s->sync,
        wsjtx_q65sync_ipk(s->sync),
        wsjtx_q65sync_jpk(s->sync), 2, iseq);
    slot_q012(s, apsym0, aph10, opts->ncontest, npass012,
        dat4, decoded, snr2, idec, ibw_win);
    return 0;
}

/* Single-period refinement sweep over the last search
 * candidates with the frequency and dupe gates. Shares
 * the running message, accept lists, and SNR. Returns 0,
 * or -1 on allocation failure. */
static int slot_candidates(wsjtx_q65slot_t *s,
    const int16_t *iwave, int npts,
    const wsjtx_q65slot_opts_t *opts, float baud, int mode,
    const int apsym0[WSJTX_Q65AP_NAPSYM], const int aph10[10],
    int ndepth, int npassloop, int npass012, int ncw,
    int nused, int iavg, int iseq,
    int dat4[WSJTX_Q65DECODE_DAT4],
    char decodes[][WSJTX_Q65DECODE_MSG], float *f0decodes,
    int *ndecodes, float *snr2, wsjtx_q65slot_cb cb,
    wsjtx_q65slot_cand_cb cand_cb, void *ctx)
{
    int ncand = wsjtx_q65sync_ncand(s->sync);
    int icand;

    for (icand = 1; icand <= ncand; icand++) {
        const wsjtx_q65sync_cand_t *cands =
            wsjtx_q65sync_cands(s->sync);
        float f0c = cands[icand - 1].freq;
        float xdtc = cands[icand - 1].xdt;
        float snr1c = cands[icand - 1].snr;
        int skip = 0;
        int di;

        for (di = 0; di < *ndecodes; di++) {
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
            float lxdt = xdtc, lf0 = f0c, lsnr1 = snr1c;
            int jpk0;
            int ibw_o, irc_o, idfb, idtb, ndistb;
            int idec = -1;

            if (opts->ncontest == -1) {
                float f0 = f0c, xdt = xdtc, snr1 = snr1c;
                char decoded0[WSJTX_Q65DECODE_MSG];
                int nfqso = (int)roundf(f0c);
                int ibw_win = 0;

                wsjtx_q65sync_symspec(s->sync, iwave, iseq,
                    1);
                wsjtx_q65sync_search(s->sync, nfqso,
                    opts->ntol, opts->nfa, opts->nfb,
                    opts->max_drift, iavg, iseq);
                f0 = wsjtx_q65sync_f0(s->sync);
                xdt = wsjtx_q65sync_xdt(s->sync);
                snr1 = wsjtx_q65sync_snr1(s->sync);
                if (slot_q3(s, ncw, mode, nfqso, opts->ntol,
                    iavg, iseq, 0, dat4, decoded0, snr2,
                    &idec, &ibw_win, &f0, &xdt) != 0)
                    return -1;
                if (idec < 0 && iavg == 2) {
                    wsjtx_q65decode_extract(s->dec, s->sync,
                        wsjtx_q65sync_ipk(s->sync),
                        wsjtx_q65sync_jpk(s->sync), iavg,
                        iseq);
                    slot_q012(s, apsym0, aph10,
                        opts->ncontest, npass012, dat4,
                        decoded0, snr2, &idec, &ibw_win);
                }
                if (idec >= 0) {
                    if (!slot_accept(s, dat4, xdt, f0, snr1,
                        opts->nutc, idec, nused, iavg, iseq,
                        opts, decodes, f0decodes, ndecodes,
                        snr2, cb, ctx))
                        s->ndupe_last++;
                    continue;
                }
                lxdt = xdt;
                lf0 = f0;
                lsnr1 = snr1;
            }
            jpk0 = slot_jpk0(lxdt, opts->ntrperiod);
            if (!s->c00_ready) {
                if (wsjtx_q65slot_ana64(iwave, npts, s->c00) !=
                    0)
                    return -1;
                s->c00_ready = 1;
            }
            slot_ap_passes(s, npts / 2, ndepth, jpk0,
                lxdt, lf0, apsym0, aph10, opts->qsoprogress,
                opts->lapcqonly != 0, opts->ncontest,
                npassloop, &xdt1, &f1,
                snr2, dat4, &idec, &ibw_o, &irc_o, &idfb,
                &idtb, &ndistb);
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
                rep.snr2 = *snr2;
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
                if (!slot_accept(s, dat4, xdt1, f1, lsnr1,
                    opts->nutc, idec, nused, iavg, iseq, opts,
                    decodes, f0decodes, ndecodes, snr2, cb,
                    ctx))
                    s->ndupe_last++;
            }
        }
    }
    return 0;
}

int wsjtx_q65slot_decode(wsjtx_q65slot_t *s, const int16_t *iwave,
    int npts, const wsjtx_q65slot_opts_t *opts,
    wsjtx_q65slot_cb cb, wsjtx_q65slot_cand_cb cand_cb,
    void *ctx)
{
    int mode, nsps, ibwa, ibwb, maxiters, iseq;
    int dat4[WSJTX_Q65DECODE_DAT4];
    int idec, ibw_win, iavg = 0, nused = 1;
    int ndecodes = 0;
    int apsym0[WSJTX_Q65AP_NAPSYM], aph10[10];
    int ncw, npass012, npassloop, ndepth, i;
    int lagain_skip = 0;
    char decodes[100][WSJTX_Q65DECODE_MSG];
    char decoded[WSJTX_Q65DECODE_MSG];
    char mycall12[12], hiscall12[12];
    char hi[13], gr[7];
    float f0decodes[100];
    float f0, xdt, snr1, snr2, dtdec = 0.0f, f0dec = 0.0f, baud;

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
    if ((opts->ndepth & 3) == 0 ||
        (opts->ndepth & ~(3 | 16 | 128)) != 0)
        return -1;
    if (opts->max_drift < 0 || opts->max_drift > 50)
        return -1;
    if (opts->ncontest < -1 || opts->ncontest > 7)
        return -1;
    if (opts->qsoprogress < 0 || opts->qsoprogress > 5)
        return -1;
    ndepth = opts->ndepth;
    if (opts->lagain)
        ndepth |= 3;
    if (opts->ncontest == 1)
        slot_hist_load(s, opts->callers, opts->ncallers,
            opts->hist_now);
    else
        s->ncallers = 0;
    s->nqf_n = 0;
    for (i = 0; i < 20; i++)
        s->nqf[i] = 0;
    mode = 1 << opts->nsubmode;
    nsps = slot_nsps(opts->ntrperiod);
    baud = 12000.0f / (float)nsps;
    wsjtx_q65slot_spread(mode, ndepth, &ibwa, &ibwb,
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
    for (i = 0; i < 12; i++)
        hi[i] = ' ';
    hi[12] = '\0';
    for (i = 0; i < 12 && opts->hiscall != NULL &&
        opts->hiscall[i] != '\0'; i++)
        hi[i] = opts->hiscall[i];
    for (i = 0; i < 6; i++)
        gr[i] = ' ';
    gr[6] = '\0';
    for (i = 0; i < 6 && opts->hisgrid != NULL &&
        opts->hisgrid[i] != '\0'; i++)
        gr[i] = opts->hisgrid[i];
    if (opts->lagain)
        slot_hist_lookup(s, opts->nfqso, hi, gr);
    slot_call12(opts->mycall, mycall12);
    slot_call12(hi, hiscall12);
    wsjtx_ft8ap_encode(s->jc, mycall12, hiscall12,
        opts->ncontest, apsym0, aph10);
    for (i = 0; i < WSJTX_Q65AP_NAPSYM; i++) {
        if (apsym0[i] == -1)
            apsym0[i] = 0;
    }
    if (opts->ncontest == 1)
        ncw = wsjtx_q65ap_set_list2(s->jc, s->qc,
            opts->mycall != NULL ? opts->mycall : "", hi, gr,
            s->callers, s->ncallers, s->codewords);
    else
        ncw = wsjtx_q65ap_set_list(s->jc, s->qc,
            opts->mycall != NULL ? opts->mycall : "", hi, gr,
            s->codewords);
    s->ncw = ncw;
    memset(dat4, 0, sizeof(dat4));
    memset(decoded, 0, sizeof(decoded));
    wsjtx_q65sync_symspec(s->sync, iwave, iseq, 1);
    wsjtx_q65sync_search(s->sync, opts->nfqso, opts->ntol,
        opts->nfa, opts->nfb, opts->max_drift, 0, iseq);
    f0 = wsjtx_q65sync_f0(s->sync);
    xdt = wsjtx_q65sync_xdt(s->sync);
    snr1 = wsjtx_q65sync_snr1(s->sync);
    snr2 = -999.0f;
    npass012 = opts->qsoprogress == 5 ? 3 : 2;
    if (slot_q3(s, ncw, mode, opts->nfqso, opts->ntol, 0,
        iseq, 0, dat4, decoded, &snr2, &idec, &ibw_win, &f0,
        &xdt) != 0)
        return -1;
    if (idec < 0) {
        wsjtx_q65decode_extract(s->dec, s->sync,
            wsjtx_q65sync_ipk(s->sync),
            wsjtx_q65sync_jpk(s->sync), 0, iseq);
        slot_q012(s, apsym0, aph10, opts->ncontest, npass012,
            dat4, decoded, &snr2, &idec, &ibw_win);
    }
    npassloop = opts->qsoprogress == 5 ? 3 : 2;
    if (opts->lapcqonly)
        npassloop = 1;
    s->c00_ready = 0;
    s->ndupe_last = 0;
    s->top_idec = idec;
    s->top_f0 = f0;
    s->top_xdt = xdt;
    s->top_snr1 = snr1;
    lagain_skip = opts->lagain && opts->ncontest == 1;
    if (idec < 0 && !lagain_skip) {
        float xdt1, f1;
        int jpk0 = slot_jpk0(xdt, opts->ntrperiod);
        int ibw_o, irc_o, idfb, idtb, ndistb;

        if (wsjtx_q65slot_ana64(iwave, npts, s->c00) != 0)
            return -1;
        s->c00_ready = 1;
        slot_ap_passes(s, npts / 2, ndepth, jpk0, xdt,
            f0, apsym0, aph10, opts->qsoprogress,
            opts->lapcqonly != 0, opts->ncontest,
            npassloop, &xdt1, &f1, &snr2, dat4, &idec, &ibw_o,
            &irc_o, &idfb, &idtb, &ndistb);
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
    } else if (idec >= 0) {
        dtdec = xdt;
        f0dec = f0;
    }
    if (idec >= 0 && !slot_accept(s, dat4, dtdec, f0dec,
        snr1, opts->nutc, idec, nused, iavg, iseq, opts,
        decodes, f0decodes, &ndecodes, &snr2, cb, ctx))
        s->ndupe_last++;
    if (idec < 0 && (lagain_skip ?
        ((opts->ndepth & 16) != 0 &&
        wsjtx_q65sync_navg(s->sync, iseq) >= 1) :
        ((opts->ndepth & 16) != 0 &&
        wsjtx_q65sync_navg(s->sync, iseq) >= 2))) {
        if (slot_averages(s, opts, iseq, mode, ncw, apsym0,
            aph10, npass012, dat4, decoded, &snr2, &idec,
            &ibw_win, &f0, &xdt, &snr1, &iavg) != 0)
            return -1;
        if (idec >= 0) {
            dtdec = xdt;
            f0dec = f0;
            nused = wsjtx_q65sync_navg(s->sync, iseq);
            if (!slot_accept(s, dat4, dtdec, f0dec, snr1,
                opts->nutc, idec, nused, iavg, iseq, opts,
                decodes, f0decodes, &ndecodes, &snr2, cb,
                ctx))
                s->ndupe_last++;
        }
    }
    if (idec < 0 && opts->max_drift == 50) {
        if (iavg == 0)
            wsjtx_q65sync_symspec(s->sync, iwave, iseq, 1);
        wsjtx_q65sync_drift_comp(s->sync, iavg, iseq,
            wsjtx_q65sync_drift(s->sync));
        if (slot_q3(s, ncw, mode, opts->nfqso, opts->ntol,
            iavg, iseq, 1, dat4, decoded, &snr2, &idec,
            &ibw_win, &f0, &xdt) != 0)
            return -1;
        if (idec >= 0) {
            dtdec = xdt;
            f0dec = f0;
            if (!slot_accept(s, dat4, dtdec, f0dec, snr1,
                opts->nutc, idec, nused, iavg, iseq, opts,
                decodes, f0decodes, &ndecodes, &snr2, cb,
                ctx))
                s->ndupe_last++;
        }
    }
    s->navg0 = 1000 * wsjtx_q65sync_navg(s->sync, 0) +
        wsjtx_q65sync_navg(s->sync, 1);
    s->iseq_last = iseq;
    if (opts->single_decode || opts->lagain)
        return 0;
    if (slot_candidates(s, iwave, npts, opts, baud, mode,
        apsym0, aph10, ndepth, npassloop, npass012, ncw,
        nused, iavg, iseq, dat4, decodes, f0decodes,
        &ndecodes, &snr2, cb, cand_cb, ctx) != 0)
        return -1;
    if (iavg == 0 && (opts->ndepth & 16) != 0 &&
        wsjtx_q65sync_navg(s->sync, iseq) >= 2) {
        if (slot_averages(s, opts, iseq, mode, ncw, apsym0,
            aph10, npass012, dat4, decoded, &snr2, &idec,
            &ibw_win, &f0, &xdt, &snr1, &iavg) != 0)
            return -1;
        if (idec >= 0) {
            dtdec = xdt;
            f0dec = f0;
            nused = wsjtx_q65sync_navg(s->sync, iseq);
            if (!slot_accept(s, dat4, dtdec, f0dec, snr1,
                opts->nutc, idec, nused, iavg, iseq, opts,
                decodes, f0decodes, &ndecodes, &snr2, cb,
                ctx))
                s->ndupe_last++;
        }
        s->navg0 = 1000 * wsjtx_q65sync_navg(s->sync, 0) +
            wsjtx_q65sync_navg(s->sync, 1);
        if (slot_candidates(s, iwave, npts, opts, baud, mode,
            apsym0, aph10, ndepth, npassloop, npass012, ncw,
            nused, iavg, iseq, dat4, decodes, f0decodes,
            &ndecodes, &snr2, cb, cand_cb, ctx) != 0)
            return -1;
    }
    /* Contest 60A sync-frequency list: every candidate
     * not already decoded at or near its frequency. Only
     * this mode fills nqf; other paths leave it zeroed. */
    if (!opts->lagain && opts->ncontest == 1 &&
        opts->ntrperiod == 60 && opts->nsubmode == 0) {
        const wsjtx_q65sync_cand_t *cands =
            wsjtx_q65sync_cands(s->sync);
        int nc = wsjtx_q65sync_ncand(s->sync);
        float bw = baud * (float)mode * 65.0f;
        int k = 0;

        for (i = 0; i < 20; i++)
            s->nqf[i] = 0;
        for (i = 0; i < nc; i++) {
            float f0c = cands[i].freq;
            int j, skip = 0;

            for (j = 0; j < ndecodes; j++) {
                float fj = f0decodes[j];

                if (f0c > fj - 5.0f &&
                    f0c < fj + bw + 5.0f) {
                    skip = 1;
                    break;
                }
            }
            if (skip)
                continue;
            s->nqf[k] = (int)roundf(f0c);
            k++;
        }
        s->nqf_n = k;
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

int wsjtx_q65slot_ncallers(const wsjtx_q65slot_t *s)
{
    return s->ncallers;
}

const wsjtx_q65ap_caller_t *wsjtx_q65slot_callers(
    const wsjtx_q65slot_t *s)
{
    return s->callers;
}

int wsjtx_q65slot_nqf_n(const wsjtx_q65slot_t *s)
{
    return s->nqf_n;
}

const int *wsjtx_q65slot_nqf(const wsjtx_q65slot_t *s)
{
    return s->nqf;
}

int wsjtx_q65slot_ncw(const wsjtx_q65slot_t *s)
{
    return s->ncw;
}
