/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65ap.h>
#include <wsjtx/q65code.h>
#include <wsjtx/q65decode.h>
#include <wsjtx/q65sync.h>
#include "synth.h"
#include "q65decode_vectors.inc"
#include "q65q3_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Extracted energies copy sync spectra, so they share the
 * sync-suite epsilon class. Intrinsic probabilities span
 * 1e-19 to 1 and match within 2e-5 relative on signals
 * (tone floor divisions amplify to 3e-3); estimates add
 * log-domain libm shifts within 8e-6 absolute. */
#define S3_ABS 5e-2f
#define S3_REL 1e-4f
#define PROB_ABS 1e-20f
#define PROB_REL 1e-4f
#define PSUM_ABS 1e-6
#define PSUM_REL 1e-5
#define ESN_ABS 1e-4f
#define ESN_REL 1e-5f
#define BET_ABS 1e-6f
#define BET_REL 1e-4f

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;
static float worst_relg;
static float worst_relw;

static int closetol(float got, float want, float abstol, float reltol)
{
    float d = fabsf(got - want);

    if (d > worst_abs) {
        worst_abs = d;
        worst_got = got;
        worst_want = want;
    }
    if (fabsf(want) > 1e-30f && d / fabsf(want) > worst_rel) {
        worst_rel = d / fabsf(want);
        worst_relg = got;
        worst_relw = want;
    }
    return d <= abstol + reltol * fabsf(want);
}

static void report(const char *name, const char *what, int ok)
{
    char label[64];

    snprintf(label, sizeof(label), "%s %s", name, what);
    if (!ok) {
        printf("WORST %s: abs %.3g rel %.3g got %.9g want %.9g "
            "relgot %.9g relwant %.9g\n", label, worst_abs,
            worst_rel, worst_got, worst_want, worst_relg,
            worst_relw);
    }
    check(label, ok);
    worst_abs = 0.0f;
    worst_rel = 0.0f;
    worst_got = 0.0f;
    worst_want = 0.0f;
    worst_relg = 0.0f;
    worst_relw = 0.0f;
}

static int16_t pcm[300 * 12000];
static int tones_a[85];
static int tones_b[85];
static int tones_q3[85];
static int ap0[WSJTX_Q65DECODE_DAT4];
static float bz3[1152 * WSJTX_Q65DECODE_NDATA];
static float bzbefore[1152 * WSJTX_Q65DECODE_NDATA];

static void make_tones(wsjtx_jt77code_t *jc, wsjtx_q65code_t *qc,
    const char *msg, int tones[85])
{
    char c77[77];
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_q65code_encode(qc, c77, tones, NULL, NULL);
}

static void render(const char *name)
{
    if (strcmp(name, "tone") == 0)
        wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    else if (strcmp(name, "noise") == 0)
        wsjtx_synth_noise(12345u, pcm);
    else if (strcmp(name, "30a") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, 90.0f, 0.0f, 0.0f,
            0, 999u, pcm);
    else if (strcmp(name, "30a_n") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 0.0f, 0.0f,
            0, 1001u, pcm);
    else if (strcmp(name, "weak") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -20.0f, 0.7f, 0.0f,
            0, 4242u, pcm);
    else if (strcmp(name, "dual") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_b,
            2300.0f, -12.0f, 30, 1, 31337u, pcm);
    else if (strcmp(name, "30b") == 0)
        wsjtx_synth_q65(tones_a, 30, 2, 1500.0f, -10.0f, 0.0f, 0.0f,
            0, 5150u, pcm);
    else if (strcmp(name, "30c") == 0)
        wsjtx_synth_q65(tones_a, 30, 4, 1500.0f, -10.0f, 0.0f, 0.0f,
            0, 5151u, pcm);
    else if (strcmp(name, "30d") == 0)
        wsjtx_synth_q65(tones_a, 30, 8, 1500.0f, -10.0f, 0.0f, 0.0f,
            0, 5152u, pcm);
    else if (strcmp(name, "dual2") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_a,
            2300.0f, -12.0f, 30, 1, 31338u, pcm);
    else if (strcmp(name, "dual3") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_a,
            1600.0f, -12.0f, 30, 1, 31339u, pcm);
    else if (strcmp(name, "60a") == 0)
        wsjtx_synth_q65(tones_a, 60, 1, 1500.0f, -10.0f, 0.0f, 0.0f,
            0, 9000u, pcm);
    else if (strcmp(name, "v24") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -24.0f, 0.0f, 0.0f,
            0, 4243u, pcm);
    else if (strcmp(name, "v26") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -26.0f, 0.0f, 0.0f,
            0, 4244u, pcm);
    else if (strcmp(name, "q3hit") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 777u, pcm);
    else if (strcmp(name, "q3weak") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -24.0f, 0.0f,
            0.0f, 0, 778u, pcm);
    else if (strcmp(name, "q3miss") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 779u, pcm);
    else if (strcmp(name, "q3noise") == 0)
        wsjtx_synth_noisen(780u, pcm, 30 * 12000);
    else if (strcmp(name, "q3sil") == 0)
        memset(pcm, 0, sizeof(int16_t) * 30 * 12000);
    else if (strcmp(name, "q3off") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -10.0f, 0.7f,
            0.0f, 0, 781u, pcm);
    else if (strcmp(name, "q360a") == 0)
        wsjtx_synth_q65(tones_q3, 60, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 782u, pcm);
}

/* Sync, extract, and handoff pins shared by decode cases.
 * Without pin_hand the oracle peak offsets drive extraction,
 * isolating decode from an unpinnable sync argmax. */
static void front(const char *name, wsjtx_q65sync_t *s,
    wsjtx_q65decode_t *d, int ntrperiod, int nsubmode, int mode,
    int nsps, int ibwa, int ibwb, int ipk_w, int jpk_w, float f0_w,
    float xdt_w, int pin_hand)
{
    int ok;
    int ipk, jpk;

    ok = wsjtx_q65sync_setup(s, ntrperiod, mode, 0.0f) == 0;
    report(name, "syncsetup", ok);
    wsjtx_q65sync_symspec(s, pcm, 0, 0);
    wsjtx_q65sync_search(s, 1500, 100, 200, 4000, 0, 0, 0);
    if (pin_hand) {
        ok = wsjtx_q65sync_ipk(s) == ipk_w;
        ok &= wsjtx_q65sync_jpk(s) == jpk_w;
        ok &= wsjtx_q65sync_f0(s) == f0_w;
        ok &= wsjtx_q65sync_xdt(s) == xdt_w;
        ipk = wsjtx_q65sync_ipk(s);
        jpk = wsjtx_q65sync_jpk(s);
    } else {
        ok = 1;
        ipk = ipk_w;
        jpk = jpk_w;
    }
    report(name, "synchand", ok);
    ok = wsjtx_q65decode_setup(d, nsubmode, mode, nsps, ibwa, ibwb,
        40) == 0;
    report(name, "setup", ok);
    wsjtx_q65decode_extract(d, s, ipk, jpk, 0, 0);
}

/* Tone floor divisions amplify epsilon a thousandfold, so
 * tone probabilities pin ballpark only. */
static void d_case(const char *name, wsjtx_q65sync_t *s,
    wsjtx_q65decode_t *d, wsjtx_jt77code_t *jc, int ntrperiod,
    int nsubmode, int mode, int nsps, const q65decode_vec_t *vec,
    int pin_hand, float prob_rel)
{
    int LL = vec->LL;
    int j, k, m, w, ok;

    render(name);
    front(name, s, d, ntrperiod, nsubmode, mode, nsps, vec->ibwa,
        vec->ibwb, vec->ipk, vec->jpk, vec->f0a, vec->xdta,
        pin_hand);

    ok = wsjtx_q65decode_LL(d) == LL;
    for (j = 0; j < WSJTX_Q65DECODE_NDATA && ok; j++) {
        for (k = 0; k < LL; k++) {
            if (!closetol(wsjtx_q65decode_s3(d, j, k),
                vec->s3[j * LL + k], S3_ABS, S3_REL)) {
                ok = 0;
                break;
            }
        }
    }
    report(name, "s3", ok);

    ok = 1;
    for (w = 0; w < vec->nbw; w++) {
        int ibw = vec->ibwa + w;

        if (wsjtx_q65decode_b90ts(ibw, nsps) != vec->b90ts[w])
            ok = 0;
    }
    report(name, "b90ts", ok);

    ok = wsjtx_q65decode_intrinsics(d, vec->b90ts[vec->wb -
        vec->ibwa]) == 1;
    for (j = 0; j < WSJTX_Q65DECODE_NDATA && ok; j++) {
        for (m = 0; m < WSJTX_Q65DECODE_NALPHA; m++) {
            if (!closetol(wsjtx_q65decode_s3prob(d, j, m),
                vec->s3pw[j * WSJTX_Q65DECODE_NALPHA + m],
                PROB_ABS, prob_rel)) {
                ok = 0;
                break;
            }
        }
    }
    report(name, "s3pw", ok);

    {
        int dat4[WSJTX_Q65DECODE_DAT4];
        char decoded[WSJTX_Q65DECODE_MSG];
        float esnodb = 0.0f;
        int irc = -99;

        memset(dat4, 0, sizeof(dat4));
        wsjtx_q65decode_dec2(d, jc, vec->b90ts[vec->wb - vec->ibwa],
            ap0, ap0, dat4, decoded, &esnodb, &irc);
        ok = irc == vec->irc;
        ok &= closetol(esnodb, vec->esnodb, ESN_ABS, ESN_REL);
        ok &= memcmp(dat4, vec->dat4,
            sizeof(dat4)) == 0;
        {
            char want[WSJTX_Q65DECODE_MSG];
            int i;

            for (i = 0; i < WSJTX_Q65DECODE_MSG; i++)
                want[i] = (char)vec->decoded[i];
            ok &= memcmp(decoded, want, sizeof(want)) == 0;
        }
        report(name, "dec2", ok);
    }

    ok = 1;
    for (w = 0; w < vec->nbw && ok; w++) {
        int dat4[WSJTX_Q65DECODE_DAT4];
        char decoded[WSJTX_Q65DECODE_MSG];
        char want[WSJTX_Q65DECODE_MSG];
        float esnodb = 0.0f;
        int irc = -99;
        int i;

        memset(dat4, 0, sizeof(dat4));
        wsjtx_q65decode_dec2(d, jc, vec->b90ts[w], ap0, ap0, dat4,
            decoded, &esnodb, &irc);
        if (irc != vec->sw_irc[w])
            ok = 0;
        if (!closetol(esnodb, vec->sw_esnodb[w], ESN_ABS, ESN_REL))
            ok = 0;
        for (i = 0; i < WSJTX_Q65DECODE_DAT4; i++) {
            if (dat4[i] != vec->sw_dat4[w * WSJTX_Q65DECODE_DAT4 +
                i])
                ok = 0;
        }
        for (i = 0; i < WSJTX_Q65DECODE_MSG; i++)
            want[i] = (char)vec->sw_decoded[w *
                WSJTX_Q65DECODE_MSG + i];
        if (memcmp(decoded, want, sizeof(want)) != 0)
            ok = 0;
    }
    report(name, "sweep", ok);

    {
        int dat4[WSJTX_Q65DECODE_DAT4];
        char decoded[WSJTX_Q65DECODE_MSG];
        char want[WSJTX_Q65DECODE_MSG];
        float snr2 = -999.0f;
        int idec = -99, ibw_win = -99;
        int i;

        wsjtx_q65decode_run(d, jc, ap0, ap0, 0, dat4, decoded,
            &snr2, &idec, &ibw_win);
        ok = idec == vec->idec;
        ok &= ibw_win == vec->ibw_win;
        ok &= memcmp(dat4, vec->dat4, sizeof(dat4)) == 0;
        for (i = 0; i < WSJTX_Q65DECODE_MSG; i++)
            want[i] = (char)vec->decoded[i];
        ok &= memcmp(decoded, want, sizeof(want)) == 0;
        if (vec->idec >= 0)
            ok &= closetol(snr2, vec->snr2, ESN_ABS, ESN_REL);
        else
            ok &= snr2 == -999.0f;
        report(name, "run", ok);
    }

    if (vec->has_snrq) {
        int dat4[WSJTX_Q65DECODE_DAT4];
        int i;

        for (i = 0; i < WSJTX_Q65DECODE_DAT4; i++)
            dat4[i] = vec->dat4[i];
        ok = closetol(wsjtx_q65decode_snr(d, s, dat4, vec->xdta,
            vec->f0a, 0, 0), vec->snr_q65, ESN_ABS, ESN_REL);
        report(name, "snrq", ok);
    }
}

static void i_case(const char *name, const char *signame,
    wsjtx_q65sync_t *s, wsjtx_q65decode_t *d, int ntrperiod,
    int nsubmode, int mode, int nsps, const q65decode_vec_t *dvec,
    const q65decode_sw_t *vec)
{
    int w, j, m, ok;

    render(signame);
    front(name, s, d, ntrperiod, nsubmode, mode, nsps, vec->ibwa,
        vec->ibwb, dvec->ipk, dvec->jpk, dvec->f0a, dvec->xdta, 1);

    ok = 1;
    for (w = 0; w < vec->nbw && ok; w++) {
        float b90ts = wsjtx_q65decode_b90ts(vec->ibwa + w, nsps);

        if (wsjtx_q65decode_intrinsics(d, b90ts) != 1)
            ok = 0;
        for (j = 0; j < WSJTX_Q65DECODE_NDATA && ok; j++) {
            double sum = 0.0;
            float mn, mx;

            mn = wsjtx_q65decode_s3prob(d, j, 0);
            mx = mn;
            for (m = 0; m < WSJTX_Q65DECODE_NALPHA; m++) {
                float v = wsjtx_q65decode_s3prob(d, j, m);

                sum += v;
                if (v < mn)
                    mn = v;
                if (v > mx)
                    mx = v;
            }
            if (fabs(sum - vec->s3psum[w * WSJTX_Q65DECODE_NDATA +
                j]) > PSUM_ABS + PSUM_REL * fabs(vec->s3psum[w *
                WSJTX_Q65DECODE_NDATA + j]))
                ok = 0;
            if (!closetol(mn, vec->s3pmin[w *
                WSJTX_Q65DECODE_NDATA + j], PROB_ABS, PROB_REL))
                ok = 0;
            if (!closetol(mx, vec->s3pmax[w *
                WSJTX_Q65DECODE_NDATA + j], PROB_ABS, PROB_REL))
                ok = 0;
        }
        if (vec->ibwa + w == vec->full_ibw) {
            for (j = 0; j < WSJTX_Q65DECODE_NDATA && ok; j++) {
                for (m = 0; m < WSJTX_Q65DECODE_NALPHA; m++) {
                    if (!closetol(wsjtx_q65decode_s3prob(d, j, m),
                        vec->s3pfull[j * WSJTX_Q65DECODE_NALPHA +
                        m], PROB_ABS, PROB_REL)) {
                        ok = 0;
                        break;
                    }
                }
            }
        }
    }
    report(name, "sweep", ok);
}

static void bz_fill(float *s3, int b1, int n1, int b2, int n2)
{
    int LL = 192;
    int j, k;

    for (j = 0; j < WSJTX_Q65DECODE_NDATA; j++) {
        for (k = 0; k < LL; k++) {
            int iu = k - 64;
            int ju = j + 1;
            int v = (iu * 37 + ju * 91 + 5000) % 97;

            s3[j * LL + k] = (float)v / 97.0f;
        }
    }
    for (j = 0; j < n1; j++)
        s3[j * LL + (b1 + 64)] = 99.0f;
    for (j = 0; j < n2; j++)
        s3[(WSJTX_Q65DECODE_NDATA - 1 - j) * LL + (b2 + 64)] = 99.0f;
}

static void bz_case(void)
{
    static const struct {
        const char *name;
        int b1, n1, b2, n2;
    } shapes[5] = {
        { "none", 0, 0, 0, 0 },
        { "one", 10, 63, 0, 0 },
        { "two", -20, 40, 100, 23 },
        { "fifteen", 0, 15, 0, 0 },
        { "sixteen", 0, 16, 0, 0 },
    };
    int LL = 192;
    int t, j, k, ok;

    for (t = 0; t < 5; t++) {
        const q65decode_bz_t *vec = &q65decode_bz[t];
        double sum = 0.0;
        float mn, mx;
        int nch = 0;

        ok = strcmp(vec->name, shapes[t].name) == 0;
        bz_fill(bz3, shapes[t].b1, shapes[t].n1, shapes[t].b2,
            shapes[t].n2);
        memcpy(bzbefore, bz3, sizeof(bz3));
        wsjtx_q65decode_bzap(bz3, LL);
        mn = bz3[0];
        mx = bz3[0];
        for (j = 0; j < WSJTX_Q65DECODE_NDATA; j++) {
            for (k = 0; k < LL; k++) {
                float v = bz3[j * LL + k];

                if (v != bzbefore[j * LL + k])
                    nch++;
                sum += v;
                if (v < mn)
                    mn = v;
                if (v > mx)
                    mx = v;
            }
        }
        ok &= nch == vec->nch;
        ok &= sum == vec->sum;
        ok &= mn == vec->min;
        ok &= mx == vec->max;
        if (vec->after != NULL) {
            for (j = 0; j < WSJTX_Q65DECODE_NDATA && ok; j++) {
                for (k = 0; k < LL; k++) {
                    if (bz3[j * LL + k] != vec->after[j * LL + k]) {
                        ok = 0;
                        break;
                    }
                }
            }
        }
        report("bzap", vec->name, ok);
    }
}

/* List-decode battery: ccf_85 sync and q3 decode against the
 * K1ABC/W9XYZ list. The q3 stages run at the oracle peak
 * offsets, isolating decode from the sync argmax; exact_ccf
 * pins the port argmax itself where the margin holds. */
static void q3_case(wsjtx_q65sync_t *s, wsjtx_q65decode_t *d,
    wsjtx_jt77code_t *jc, wsjtx_q65code_t *qc,
    const q65q3_case_t *vec, int exact_ccf)
{
    const char *name = vec->name;
    int mode = 1 << vec->nsubmode;
    int nsps = 0;
    int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN];
    float *ccf1;
    int ncw, i0, ia, ia2, ipk, jpk, imsg, ok, i;

    if (vec->ntrperiod == 15)
        nsps = 1800;
    else if (vec->ntrperiod == 30)
        nsps = 3600;
    else if (vec->ntrperiod == 60)
        nsps = 7200;
    else if (vec->ntrperiod == 120)
        nsps = 16000;
    else if (vec->ntrperiod == 300)
        nsps = 41472;
    ok = nsps != 0;
    report(name, "nsps", ok);
    render(name);
    ok = wsjtx_q65sync_setup(s, vec->ntrperiod, mode, 0.0f) == 0;
    ok &= wsjtx_q65sync_iz(s) == vec->iz;
    ok &= wsjtx_q65sync_jz(s) == vec->jz;
    report(name, "syncsetup", ok);
    wsjtx_q65sync_symspec(s, pcm, 0, 0);
    wsjtx_q65sync_search(s, 1500, 100, 200, 4000, 0, 0, 0);

    wsjtx_q65decode_ccf85_geom(wsjtx_q65sync_df(s), mode, 1500,
        100, &i0, &ia, &ia2);
    ok = i0 == vec->i0 && ia == vec->ia && ia2 == vec->ia2;
    report(name, "geom", ok);

    ncw = wsjtx_q65ap_set_list(jc, qc, "K1ABC", "W9XYZ", "FN42",
        codewords);
    ok = ncw == 206;
    report(name, "ncw", ok);

    ccf1 = (float *)malloc((size_t)(2 * ia2 + 1) * sizeof(*ccf1));
    ok = ccf1 != NULL;
    report(name, "ccfalloc", ok);
    if (ccf1 != NULL) {
        float f0 = -999.0f, xdt = -999.0f, better = -999.0f;
        int rc;

        rc = wsjtx_q65decode_ccf85(s, &codewords[0][0], ncw,
            1500, i0, ia, ia2, 0, 0, &ipk, &jpk, &f0, &xdt,
            &imsg, &better, ccf1);
        ok = rc == 0;
        report(name, "ccfrc", ok);
        if (exact_ccf) {
            ok = ipk == vec->ipk && jpk == vec->jpk &&
                imsg == vec->imsg_best;
            report(name, "ccfpeak", ok);
            ok = f0 == vec->f0 && xdt == vec->xdt;
            report(name, "ccffx", ok);
            ok = closetol(better, vec->better, BET_ABS, BET_REL);
            report(name, "better", ok);
            for (i = 0; i < 2 * ia2 + 1 && ok; i++) {
                if (!closetol(ccf1[i], vec->ccf1[i], S3_ABS,
                    S3_REL))
                    ok = 0;
            }
            report(name, "ccf1", ok);
            ok = ((better >= 1.10f || mode >= 8) && ncw > 0) ==
                vec->q3ran;
            report(name, "q3gate", ok);
        } else {
            ok = (better < 1.10f) == (vec->q3ran == 0);
            report(name, "q3gate", ok);
        }
        free(ccf1);
    }

    if (vec->q3ran) {
        int dat4[WSJTX_Q65DECODE_DAT4];
        char decoded[WSJTX_Q65DECODE_MSG];
        float snr2 = -999.0f;
        int idec = -99, ibw_win = -99;

        ok = wsjtx_q65decode_setup(d, vec->nsubmode, mode, nsps,
            1, 7, 40) == 0;
        report(name, "setup", ok);
        wsjtx_q65decode_extract(d, s, vec->ipk, vec->jpk, 0, 0);
        if (vec->idec == 3) {
            float b90ts = wsjtx_q65decode_b90ts(vec->ibw_win,
                nsps);
            float esnodb = 0.0f, plog = 0.0f;
            int irc = -99;

            memset(dat4, 0, sizeof(dat4));
            wsjtx_q65decode_dec1(d, jc, &codewords[0][0], ncw,
                b90ts, dat4, decoded, &esnodb, &irc, &plog);
            ok = irc == vec->d1irc;
            ok &= closetol(esnodb, vec->d1esno, ESN_ABS,
                ESN_REL);
            ok &= closetol(plog, vec->plog, ESN_ABS, ESN_REL);
            ok &= memcmp(dat4, vec->d1dat4, sizeof(dat4)) == 0;
            ok &= memcmp(decoded, vec->d1dec,
                WSJTX_Q65DECODE_MSG) == 0;
            report(name, "dec1", ok);
        }
        wsjtx_q65decode_run_q3(d, jc, &codewords[0][0], ncw,
            dat4, decoded, &snr2, &idec, &ibw_win);
        ok = idec == vec->idec && ibw_win == vec->ibw_win;
        ok &= memcmp(dat4, vec->dat4, sizeof(dat4)) == 0;
        ok &= memcmp(decoded, vec->decoded,
            WSJTX_Q65DECODE_MSG) == 0;
        if (vec->idec == 3)
            ok &= closetol(snr2, vec->snr2, ESN_ABS, ESN_REL);
        else
            ok &= snr2 == -999.0f;
        report(name, "runq3", ok);
    }
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_q65code_t *qc = wsjtx_q65code_alloc();
    wsjtx_q65sync_t *s = wsjtx_q65sync_alloc();
    wsjtx_q65decode_t *d = wsjtx_q65decode_alloc();

    make_tones(jc, qc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, qc, "CQ W2XYZ FN42", tones_b);
    make_tones(jc, qc, "K1ABC W9XYZ -10", tones_q3);

    d_case("30a", s, d, jc, 30, 0, 1, 3600, &q65decode_30a, 1,
        PROB_REL);
    d_case("30a_n", s, d, jc, 30, 0, 1, 3600, &q65decode_30a_n, 1,
        PROB_REL);
    d_case("weak", s, d, jc, 30, 0, 1, 3600, &q65decode_weak, 1,
        PROB_REL);
    d_case("dual", s, d, jc, 30, 0, 1, 3600, &q65decode_dual, 1,
        PROB_REL);
    d_case("30b", s, d, jc, 30, 1, 2, 3600, &q65decode_30b, 1,
        PROB_REL);
    d_case("30c", s, d, jc, 30, 2, 4, 3600, &q65decode_30c, 1,
        PROB_REL);
    d_case("30d", s, d, jc, 30, 3, 8, 3600, &q65decode_30d, 1,
        PROB_REL);
    d_case("dual2", s, d, jc, 30, 0, 1, 3600, &q65decode_dual2, 1,
        PROB_REL);
    d_case("dual3", s, d, jc, 30, 0, 1, 3600, &q65decode_dual3, 1,
        PROB_REL);
    d_case("60a", s, d, jc, 60, 0, 1, 7200, &q65decode_60a, 1,
        PROB_REL);
    d_case("noise", s, d, jc, 30, 0, 1, 3600, &q65decode_noise, 0,
        PROB_REL);
    d_case("tone", s, d, jc, 30, 0, 1, 3600, &q65decode_tone, 0,
        1e-2f);
    d_case("v24", s, d, jc, 30, 0, 1, 3600, &q65decode_v24, 1,
        PROB_REL);
    d_case("v26", s, d, jc, 30, 0, 1, 3600, &q65decode_v26, 1,
        PROB_REL);

    q3_case(s, d, jc, qc, &q65q3_cases[0], 1);
    q3_case(s, d, jc, qc, &q65q3_cases[1], 1);
    q3_case(s, d, jc, qc, &q65q3_cases[2], 1);
    q3_case(s, d, jc, qc, &q65q3_cases[3], 0);
    q3_case(s, d, jc, qc, &q65q3_cases[4], 1);
    q3_case(s, d, jc, qc, &q65q3_cases[5], 1);
    q3_case(s, d, jc, qc, &q65q3_cases[6], 1);

    i_case("i30a_n", "30a_n", s, d, 30, 0, 1, 3600,
        &q65decode_30a_n, &q65decode_sw_30a_n);
    i_case("i30b", "30b", s, d, 30, 1, 2, 3600, &q65decode_30b,
        &q65decode_sw_30b);
    i_case("i30c", "30c", s, d, 30, 2, 4, 3600, &q65decode_30c,
        &q65decode_sw_30c);
    i_case("i30d", "30d", s, d, 30, 3, 8, 3600, &q65decode_30d,
        &q65decode_sw_30d);

    bz_case();

    wsjtx_q65decode_free(d);
    wsjtx_q65sync_free(s);
    wsjtx_jt77code_free(jc);
    wsjtx_q65code_free(qc);
    if (fails == 0)
        printf("q65decode: all ok\n");
    return fails != 0;
}
