/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65code.h>
#include <wsjtx/q65decode.h>
#include <wsjtx/q65slot.h>
#include <wsjtx/q65sync.h>
#include "synth.h"
#include "q65slot_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Sync SNR shares the sync-suite epsilon class; loop and
 * report SNR the decode-suite class; spectra the energy
 * class. Complex FFT outputs compare per value and in
 * double block sums. */
#define SNR_ABS 1e-3f
#define SNR_REL 5e-4f
#define ESN_ABS 1e-4f
#define ESN_REL 1e-5f
#define S3_ABS 5e-2f
#define S3_REL 1e-4f
#define CX_ABS 1e-6f
#define CX_REL 1e-4f
#define SUM_ABS 1e-3
#define SUM_REL 1e-3

static float worst_abs;
static float worst_rel;
static float worst_got;
static float worst_want;
static float worst_relg;
static float worst_relw;

static int closetol(float got, float want, float abstol,
    float reltol)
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

static int closetol_d(double got, double want)
{
    double d = fabs(got - want);

    if ((float)d > worst_abs) {
        worst_abs = (float)d;
        worst_got = (float)got;
        worst_want = (float)want;
    }
    if (fabs(want) > 1e-30 && d / fabs(want) > worst_rel) {
        worst_rel = (float)(d / fabs(want));
        worst_relg = (float)got;
        worst_relw = (float)want;
    }
    return d <= SUM_ABS + SUM_REL * fabs(want);
}

static void report(const char *name, const char *what, int ok)
{
    char label[96];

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

static int16_t pcm[60 * 12000];
static int tones_a[85];
static int tones_b[85];
static int tones_h[85];
static int tones_q3[85];
static int tones_cq[85];
static int tones_con1[85];
static const int ap0[WSJTX_Q65DECODE_DAT4] = { 0 };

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
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, 90.0f, 0.0f,
            0.0f, 0, 999u, pcm);
    else if (strcmp(name, "30a_n") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 1001u, pcm);
    else if (strcmp(name, "weak") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -20.0f, 0.7f,
            0.0f, 0, 4242u, pcm);
    else if (strcmp(name, "dual") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_b,
            2300.0f, -12.0f, 30, 1, 31337u, pcm);
    else if (strcmp(name, "30b") == 0)
        wsjtx_synth_q65(tones_a, 30, 2, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 5150u, pcm);
    else if (strcmp(name, "30c") == 0)
        wsjtx_synth_q65(tones_a, 30, 4, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 5151u, pcm);
    else if (strcmp(name, "30d") == 0)
        wsjtx_synth_q65(tones_a, 30, 8, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 5152u, pcm);
    else if (strcmp(name, "dual2") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_a,
            2300.0f, -12.0f, 30, 1, 31338u, pcm);
    else if (strcmp(name, "dual3") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_a,
            1600.0f, -12.0f, 30, 1, 31339u, pcm);
    else if (strcmp(name, "60a") == 0)
        wsjtx_synth_q65(tones_a, 60, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 9000u, pcm);
    else if (strcmp(name, "60e") == 0)
        wsjtx_synth_q65(tones_a, 60, 16, 1000.0f, -10.0f, 0.0f,
            0.0f, 0, 9001u, pcm);
    else if (strcmp(name, "eme") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -10.0f, 2.0f,
            0.0f, 0, 777u, pcm);
    else if (strcmp(name, "v24") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -24.0f, 0.0f,
            0.0f, 0, 4243u, pcm);
    else if (strcmp(name, "v26") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -26.0f, 0.0f,
            0.0f, 0, 4244u, pcm);
    else if (strcmp(name, "30a_h") == 0)
        wsjtx_synth_q65(tones_h, 30, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 5153u, pcm);
    else if (strcmp(name, "15a") == 0)
        wsjtx_synth_q65(tones_a, 15, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 5154u, pcm);
    else if (strcmp(name, "ap_q3") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -10.0f, 0.0f,
            0.0f, 0, 6001u, pcm);
    else if (strcmp(name, "drift") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -10.0f, 0.0f,
            200.0f, 0, 6004u, pcm);
    else if (strcmp(name, "ap_weak") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -24.0f, 0.0f,
            0.0f, 0, 6002u, pcm);
    else if (strcmp(name, "ap_v26") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -26.0f, 0.0f,
            0.0f, 0, 6003u, pcm);
    else if (strcmp(name, "ap_save22") == 0)
        wsjtx_synth_q65mix(tones_a, 1500.0f, -10.0f, tones_q3,
            2300.0f, -22.0f, 30, 1, 7001u, pcm);
    else if (strcmp(name, "ap_cq24") == 0)
        wsjtx_synth_q65(tones_cq, 30, 1, 1500.0f, -24.0f, 0.0f,
            0.0f, 0, 7002u, pcm);
    else if (strcmp(name, "avg_q25a") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -25.0f,
            0.0f, 0.0f, 0, 8001u, pcm);
    else if (strcmp(name, "avg_q25b") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -25.0f,
            0.0f, 0.0f, 0, 8002u, pcm);
    else if (strcmp(name, "avg_q25c") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -25.0f,
            0.0f, 0.0f, 0, 8003u, pcm);
    else if (strcmp(name, "avg_q26a") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -26.0f,
            0.0f, 0.0f, 0, 8004u, pcm);
    else if (strcmp(name, "avg_q26b") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -26.0f,
            0.0f, 0.0f, 0, 8005u, pcm);
    else if (strcmp(name, "avg_q26c") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -26.0f,
            0.0f, 0.0f, 0, 8006u, pcm);
    else if (strcmp(name, "avg_a25a") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -25.0f, 0.0f,
            0.0f, 0, 8011u, pcm);
    else if (strcmp(name, "avg_a25b") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -25.0f, 0.0f,
            0.0f, 0, 8012u, pcm);
    else if (strcmp(name, "avg_a25c") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -25.0f, 0.0f,
            0.0f, 0, 8013u, pcm);
    else if (strcmp(name, "avg_a26a") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -26.0f, 0.0f,
            0.0f, 0, 8014u, pcm);
    else if (strcmp(name, "avg_a26b") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -26.0f, 0.0f,
            0.0f, 0, 8015u, pcm);
    else if (strcmp(name, "avg_a26c") == 0)
        wsjtx_synth_q65(tones_a, 30, 1, 1500.0f, -26.0f, 0.0f,
            0.0f, 0, 8016u, pcm);
    else if (strcmp(name, "avg_q27a") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -27.0f,
            0.0f, 0.0f, 0, 8021u, pcm);
    else if (strcmp(name, "avg_q27b") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -27.0f,
            0.0f, 0.0f, 0, 8022u, pcm);
    else if (strcmp(name, "avg_q27c") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -27.0f,
            0.0f, 0.0f, 0, 8023u, pcm);
    else if (strcmp(name, "avg_q28a") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -28.0f,
            0.0f, 0.0f, 0, 8024u, pcm);
    else if (strcmp(name, "avg_q28b") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -28.0f,
            0.0f, 0.0f, 0, 8025u, pcm);
    else if (strcmp(name, "avg_q28c") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -28.0f,
            0.0f, 0.0f, 0, 8026u, pcm);
    else if (strcmp(name, "avg_q29a") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -29.0f,
            0.0f, 0.0f, 0, 8031u, pcm);
    else if (strcmp(name, "avg_q29b") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -29.0f,
            0.0f, 0.0f, 0, 8032u, pcm);
    else if (strcmp(name, "avg_q29c") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -29.0f,
            0.0f, 0.0f, 0, 8033u, pcm);
    else if (strcmp(name, "avg_q30a") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -30.0f,
            0.0f, 0.0f, 0, 8034u, pcm);
    else if (strcmp(name, "avg_q30b") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -30.0f,
            0.0f, 0.0f, 0, 8035u, pcm);
    else if (strcmp(name, "avg_q30c") == 0)
        wsjtx_synth_q65(tones_q3, 30, 1, 1500.0f, -30.0f,
            0.0f, 0.0f, 0, 8036u, pcm);
    else if (strcmp(name, "con1") == 0)
        wsjtx_synth_q65(tones_con1, 30, 1, 1500.0f, -10.0f,
            0.0f, 0.0f, 0, 6005u, pcm);
    else if (strcmp(name, "60tone") == 0) {
        int n;

        wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
        for (n = WSJTX_SYNTH_N; n < 60 * 12000; n++)
            pcm[n] = pcm[n - WSJTX_SYNTH_N];
    }
}

typedef struct {
    int nutc;
    float snr1;
    int nsnr;
    float dt;
    float freq;
    float snr2;
    char decoded[WSJTX_Q65DECODE_MSG];
    int idec;
    int nused;
    int ntrperiod;
} got_row_t;

typedef struct {
    got_row_t rows[110];
    int nrows;
    wsjtx_q65slot_cand_t cands[44];
    int ncands;
    wsjtx_q65slot_cand_t rep0;
    int saw0;
} collect_t;

static void dec_cb(void *ctx, int nutc, float snr1, int nsnr,
    float dt, float freq, float snr2,
    const char decoded[WSJTX_Q65DECODE_MSG + 1], int idec,
    int nused, int ntrperiod)
{
    collect_t *g = (collect_t *)ctx;

    if (g->nrows < 110) {
        got_row_t *r = &g->rows[g->nrows++];

        r->nutc = nutc;
        r->snr1 = snr1;
        r->nsnr = nsnr;
        r->dt = dt;
        r->freq = freq;
        r->snr2 = snr2;
        memcpy(r->decoded, decoded, WSJTX_Q65DECODE_MSG);
        r->idec = idec;
        r->nused = nused;
        r->ntrperiod = ntrperiod;
    }
}

static void cand_cb(void *ctx, const wsjtx_q65slot_cand_t *cand)
{
    collect_t *g = (collect_t *)ctx;

    if (cand->icand == 0) {
        g->rep0 = *cand;
        g->saw0 = 1;
    } else if (g->ncands < 44) {
        g->cands[g->ncands++] = *cand;
    }
}

/* Sampled complex comparison following the oracle dump:
 * double block sums and float peaks over 64 blocks,
 * strided sparse values, and corners. */
static int check_cx(const wsjtx_complex_f *cx, int n,
    const double *sumr, const double *sumi, const float *smax,
    int nv, const int *vi, const float *vre, const float *vim,
    const float corn[4])
{
    int nb = n < 64 ? n : 64;
    int step = n / 200 < 1 ? 1 : n / 200;
    int b, k, idx, ok = 1;

    for (b = 0; b < nb && ok; b++) {
        int k0 = (b * n) / nb;
        int k1 = ((b + 1) * n) / nb - 1;
        double sr = 0.0, si = 0.0;
        float mx = 0.0f;

        for (k = k0; k <= k1; k++) {
            float m;

            sr += (double)cx[k].re;
            si += (double)cx[k].im;
            m = hypotf(cx[k].re, cx[k].im);
            if (m > mx)
                mx = m;
        }
        if (!closetol_d(sr, sumr[b]))
            ok = 0;
        if (!closetol_d(si, sumi[b]))
            ok = 0;
        if (!closetol(mx, smax[b], CX_ABS, CX_REL))
            ok = 0;
    }
    idx = 0;
    for (k = 0; k < n && ok; k += step) {
        if (idx >= nv || vi[idx] != k)
            ok = 0;
        if (!closetol(cx[k].re, vre[idx], CX_ABS, CX_REL))
            ok = 0;
        if (!closetol(cx[k].im, vim[idx], CX_ABS, CX_REL))
            ok = 0;
        idx++;
    }
    if (idx != nv)
        ok = 0;
    if (!closetol(cx[0].re, corn[0], CX_ABS, CX_REL))
        ok = 0;
    if (!closetol(cx[0].im, corn[1], CX_ABS, CX_REL))
        ok = 0;
    if (!closetol(cx[n - 1].re, corn[2], CX_ABS, CX_REL))
        ok = 0;
    if (!closetol(cx[n - 1].im, corn[3], CX_ABS, CX_REL))
        ok = 0;
    return ok;
}

static int check_spec(wsjtx_q65decode_t *d,
    const q65slot_spec_t *sp)
{
    int LL = sp->LL, NN = sp->NN;
    int n = LL * NN;
    int step = n / 1500 < 1 ? 1 : n / 1500;
    int j, k, idx, ok = 1;

    if (wsjtx_q65decode_LL(d) != LL || NN != 63)
        return 0;
    for (j = 0; j < NN && ok; j++) {
        double sum = 0.0;
        float mn, mx;

        mn = wsjtx_q65decode_s3(d, j, 0);
        mx = mn;
        for (k = 0; k < LL; k++) {
            float v = wsjtx_q65decode_s3(d, j, k);

            sum += (double)v;
            if (v < mn)
                mn = v;
            if (v > mx)
                mx = v;
        }
        if (!closetol_d(sum, sp->colsum[j]))
            ok = 0;
        if (!closetol(mn, sp->colmin[j], S3_ABS, S3_REL))
            ok = 0;
        if (!closetol(mx, sp->colmax[j], S3_ABS, S3_REL))
            ok = 0;
    }
    idx = 0;
    for (k = 0; k < n && ok; k += step) {
        int kr = k % LL;
        int kc = k / LL;

        if (idx >= sp->nv || sp->vi[idx] != k)
            ok = 0;
        if (!closetol(wsjtx_q65decode_s3(d, kc, kr),
            sp->vv[idx], S3_ABS, S3_REL))
            ok = 0;
        idx++;
    }
    if (idx != sp->nv)
        ok = 0;
    for (j = 0; j < NN && ok; j++) {
        if (!closetol(wsjtx_q65decode_s3(d, j, 0),
            sp->rows[j], S3_ABS, S3_REL))
            ok = 0;
        if (!closetol(wsjtx_q65decode_s3(d, j, 1),
            sp->rows[NN + j], S3_ABS, S3_REL))
            ok = 0;
        if (!closetol(wsjtx_q65decode_s3(d, j, LL - 2),
            sp->rows[2 * NN + j], S3_ABS, S3_REL))
            ok = 0;
        if (!closetol(wsjtx_q65decode_s3(d, j, LL - 1),
            sp->rows[3 * NN + j], S3_ABS, S3_REL))
            ok = 0;
    }
    if (!closetol(wsjtx_q65decode_s3(d, 0, 0), sp->corn[0],
        S3_ABS, S3_REL))
        ok = 0;
    if (!closetol(wsjtx_q65decode_s3(d, 0, LL - 1),
        sp->corn[1], S3_ABS, S3_REL))
        ok = 0;
    if (!closetol(wsjtx_q65decode_s3(d, NN - 1, 0),
        sp->corn[2], S3_ABS, S3_REL))
        ok = 0;
    if (!closetol(wsjtx_q65decode_s3(d, NN - 1, LL - 1),
        sp->corn[3], S3_ABS, S3_REL))
        ok = 0;
    return ok;
}

static int check_rows(const got_row_t *got, int ngot,
    const q65slot_row_t *want, int nwant, int pin_snr1)
{
    int i, k, ok = ngot == nwant;

    for (i = 0; i < nwant && i < ngot && ok; i++) {
        const got_row_t *r = &got[i];
        const q65slot_row_t *w = &want[i];
        char wdec[WSJTX_Q65DECODE_MSG];

        if (r->nutc != w->nutc || r->nsnr != w->nsnr ||
            r->idec != w->idec || r->nused != w->nused ||
            r->ntrperiod != w->ntrperiod)
            ok = 0;
        if (pin_snr1 &&
            !closetol(r->snr1, w->snr1, SNR_ABS, SNR_REL))
            ok = 0;
        if (r->dt != w->dt || r->freq != w->freq)
            ok = 0;
        if (!closetol(r->snr2, w->snr2, ESN_ABS, ESN_REL))
            ok = 0;
        for (k = 0; k < WSJTX_Q65DECODE_MSG; k++)
            wdec[k] = (char)w->decoded[k];
        if (memcmp(r->decoded, wdec, sizeof(wdec)) != 0)
            ok = 0;
    }
    return ok;
}

static int check_cand_out(const wsjtx_q65slot_cand_t *got,
    const q65slot_candrow_t *w)
{
    int k, ok = got->tried == w->tried &&
        got->jpk0 == w->jpk0 && got->idec == w->idec &&
        got->ibw == w->ibw && got->irc == w->nrc &&
        got->idfbest == w->idfbest &&
        got->idtbest == w->idtbest &&
        got->ndistbest == w->ndistbest &&
        got->f1 == w->f1 && got->xdt1 == w->xdt1;

    /* A failed refinement carries the last report, a
     * log-domain value; only the untouched sentinel is
     * exact. */
    if (!w->tried || (w->idec < 0 && w->snr2 == -999.0f)) {
        if (got->snr2 != w->snr2)
            ok = 0;
    } else if (!closetol(got->snr2, w->snr2, ESN_ABS,
        ESN_REL)) {
        ok = 0;
    }
    for (k = 0; k < WSJTX_Q65DECODE_DAT4; k++) {
        if (got->dat4[k] != w->dat4[k])
            ok = 0;
    }
    return ok;
}

static int check_callers(const wsjtx_q65ap_caller_t *got,
    int ngot, const wsjtx_q65ap_caller_t *want, int nwant)
{
    int k, ok = ngot == nwant;

    for (k = 0; k < nwant && k < ngot && ok; k++) {
        if (strcmp(got[k].call, want[k].call) != 0 ||
            strcmp(got[k].grid, want[k].grid) != 0 ||
            got[k].nsec != want[k].nsec ||
            got[k].nfreq != want[k].nfreq)
            ok = 0;
    }
    return ok;
}

static void check_period(const char *name, wsjtx_q65slot_t *s,
    const collect_t *g, const q65slot_case_t *v, int pin_c00)
{
    int ibwa, ibwb, maxiters, mode, ok, k;

    mode = 1 << v->nsubmode;
    wsjtx_q65slot_spread(mode, v->ndepth, &ibwa, &ibwb,
        &maxiters);
    ok = ibwa == v->ibwa && ibwb == v->ibwb &&
        maxiters == v->maxiters &&
        wsjtx_q65slot_iseq(v->nutc, v->ntrperiod) == v->iseq &&
        12000.0f / (float)v->nsps == v->baud;
    report(name, "setup", ok);
    ok = wsjtx_q65slot_top_idec(s) == v->top_idec &&
        closetol(wsjtx_q65slot_top_snr1(s), v->top_snr1,
        SNR_ABS, SNR_REL);
    if (v->pin_freq)
        ok &= wsjtx_q65slot_top_f0(s) == v->top_f0;
    if (v->pin_lag)
        ok &= wsjtx_q65slot_top_xdt(s) == v->top_xdt;
    report(name, "top", ok);
    /* Refinement geometry derives from the sync peak, so
     * unpinnable sync skips the fallback report. */
    if (v->pin_freq && v->pin_lag) {
        if (v->has_tloop) {
            q65slot_candrow_t w;

            memset(&w, 0, sizeof(w));
            w.tried = 1;
            w.jpk0 = v->tjpk0;
            w.idec = v->tidec;
            w.ibw = v->tibw;
            w.nrc = v->tnrc;
            w.idfbest = v->tidfbest;
            w.idtbest = v->tidtbest;
            w.ndistbest = v->tndistbest;
            w.f1 = v->tf1;
            w.xdt1 = v->txdt1;
            w.snr2 = v->tsnr2;
            memcpy(w.dat4, v->tdat4, sizeof(w.dat4));
            ok = g->saw0 && check_cand_out(&g->rep0, &w);
        } else {
            ok = !g->saw0;
        }
    } else {
        ok = 1;
    }
    report(name, "tloop", ok);
    /* Average periods skip the analytic-signal pins; the
     * tried reports prove the loop stage ran. */
    if (pin_c00) {
        ok = wsjtx_q65slot_c00_ready(s) == v->has_c00;
        if (v->has_c00) {
            const wsjtx_complex_f *c00 =
                wsjtx_q65slot_c00(s);

            ok &= c00 != NULL && v->c00n == v->npts / 2;
            if (c00 != NULL)
                ok &= check_cx(c00, v->npts / 2, v->c00sumr,
                    v->c00sumi, v->c00max, v->c00nv, v->c00vi,
                    v->c00vre, v->c00vim, v->c00corn);
        }
        report(name, "c00", ok);
    }
    ok = wsjtx_q65slot_navg0(s) == v->navg0 &&
        wsjtx_q65slot_ndupe(s) == v->ndupe &&
        wsjtx_q65slot_last_iseq(s) == v->iseq;
    report(name, "navg", ok);
    ok = wsjtx_q65slot_ncand(s) == v->ncand;
    if (ok) {
        const wsjtx_q65sync_cand_t *c =
            wsjtx_q65slot_cands(s);

        for (k = 0; k < v->ncand && ok; k++) {
            if (!closetol(c[k].snr, v->cand[3 * k], SNR_ABS,
                SNR_REL))
                ok = 0;
            if (v->pin_lag && c[k].xdt != v->cand[3 * k + 1])
                ok = 0;
            if (v->pin_freq &&
                c[k].freq != v->cand[3 * k + 2])
                ok = 0;
        }
    }
    report(name, "cands", ok);
    ok = g->ncands == v->ncandrows;
    for (k = 0; k < v->ncandrows && k < g->ncands && ok;
        k++) {
        const wsjtx_q65slot_cand_t *r = &g->cands[k];
        const q65slot_candrow_t *w = &v->candrows[k];

        if (r->icand != w->icand)
            ok = 0;
        if (v->pin_freq && r->f0 != w->f0)
            ok = 0;
        if (v->pin_lag && r->xdt != w->xdt)
            ok = 0;
        if (!closetol(r->snr1, w->snr1, SNR_ABS, SNR_REL))
            ok = 0;
        if (v->pin_freq && v->pin_lag) {
            if (!check_cand_out(r, w))
                ok = 0;
        } else if (r->tried != w->tried) {
            ok = 0;
        }
    }
    report(name, "candrows", ok);
    report(name, "rows",
        check_rows(g->rows, g->nrows, v->rows, v->nrows, 1));
    report(name, "ncw", wsjtx_q65slot_ncw(s) == v->ncw);
    report(name, "callers",
        check_callers(wsjtx_q65slot_callers(s),
        wsjtx_q65slot_ncallers(s), v->callers_out,
        v->ncallers_out));
    ok = wsjtx_q65slot_nqf_n(s) == v->nqf_n;
    if (ok && v->nqf_n > 0)
        ok = memcmp(wsjtx_q65slot_nqf(s), v->nqf,
            sizeof(int) * (size_t)v->nqf_n) == 0;
    report(name, "nqf", ok);
}

static void s_case(const char *name, const char *signame,
    const q65slot_case_t *v)
{
    wsjtx_q65slot_t *s = wsjtx_q65slot_alloc();
    wsjtx_q65slot_opts_t opts;
    collect_t g;
    int ok;

    memset(&opts, 0, sizeof(opts));
    opts.ntrperiod = v->ntrperiod;
    opts.nsubmode = v->nsubmode;
    opts.nfqso = v->nfqso;
    opts.ntol = v->ntol;
    opts.ndepth = v->ndepth;
    opts.nfa = v->nfa;
    opts.nfb = v->nfb;
    opts.nutc = v->nutc;
    opts.max_drift = v->maxdrift;
    opts.clearave = 0;
    opts.emedelay = v->emedelay;
    opts.mycall = v->mycall;
    opts.hiscall = v->hiscall;
    opts.hisgrid = v->hisgrid;
    opts.qsoprogress = v->qsoprogress;
    opts.lapcqonly = v->lapcqonly;
    opts.single_decode = v->single_decode;
    opts.ncontest = v->ncontest;
    opts.lagain = v->lagain;
    opts.callers = v->callers_in;
    opts.ncallers = v->ncallers_in;
    opts.hist_now = v->hist_now;
    memset(&g, 0, sizeof(g));
    render(signame);
    ok = s != NULL && wsjtx_q65slot_decode(s, pcm,
        v->ntrperiod * 12000, &opts, dec_cb, cand_cb,
        &g) == 0;
    report(name, "rc", ok);
    if (!ok) {
        wsjtx_q65slot_free(s);
        return;
    }
    check_period(name, s, &g, v, 1);
    wsjtx_q65slot_free(s);
}

/* White-box loop probe inputs mirror the oracle recipe:
 * sync point, frequency and time offsets, and the two
 * far-lag probes. */
static void loop_point(int p, float candf0, float candxdt,
    float baud, float tstep, float *f0w, float *xdt0, int *nd)
{
    switch (p) {
    case 1:
        *f0w = candf0;
        *xdt0 = candxdt;
        *nd = 1;
        break;
    case 2:
        *f0w = candf0 + 0.5f * baud;
        *xdt0 = candxdt;
        *nd = 1;
        break;
    case 3:
        *f0w = candf0 + 0.5f * baud;
        *xdt0 = candxdt + tstep;
        *nd = 3;
        break;
    case 4:
        *f0w = candf0 + baud;
        *xdt0 = candxdt;
        *nd = 2;
        break;
    case 5:
        *f0w = candf0 + baud;
        *xdt0 = candxdt;
        *nd = 3;
        break;
    case 6:
        *f0w = candf0 + 2.0f * baud;
        *xdt0 = candxdt;
        *nd = 3;
        break;
    case 7:
        *f0w = candf0;
        *xdt0 = -1.0f;
        *nd = 1;
        break;
    case 8:
        *f0w = candf0 + 1.5f * baud;
        *xdt0 = candxdt;
        *nd = 3;
        break;
    case 9:
        *f0w = candf0 - 1.5f * baud;
        *xdt0 = candxdt;
        *nd = 3;
        break;
    case 10:
        *f0w = candf0;
        *xdt0 = candxdt + 1280.0f / 6000.0f;
        *nd = 3;
        break;
    default:
        *f0w = candf0;
        *xdt0 = candxdt + 1390.0f / 6000.0f;
        *nd = 3;
        break;
    }
}

static int slot_jpk0(float xdt, int ntrperiod)
{
    float v = (xdt + (ntrperiod <= 30 ? 0.5f : 1.0f)) *
        6000.0f;
    int jpk0 = (int)v;

    return jpk0 < 0 ? 0 : jpk0;
}

static void w_case(const char *name, const char *signame,
    const q65slot_w_t *v)
{
    wsjtx_q65sync_t *s = wsjtx_q65sync_alloc();
    wsjtx_q65decode_t *d = wsjtx_q65decode_alloc();
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    int npts = v->ntrperiod * 12000;
    int npts2 = npts / 2;
    int nsps2 = v->nsps / 2;
    int mode = 1 << v->nsubmode;
    float baud = 12000.0f / (float)v->nsps;
    float tstep = (float)nsps2 / (16.0f * 6000.0f);
    wsjtx_complex_f *c00 = NULL;
    wsjtx_complex_f *c0 = NULL;
    float drift, f0, xdt, candf0, candxdt;
    int ok, k;

    render(signame);
    ok = s != NULL && d != NULL && jc != NULL;
    if (ok)
        ok = wsjtx_q65sync_setup(s, v->ntrperiod, mode,
            0.0f) == 0;
    if (ok) {
        c00 = (wsjtx_complex_f *)malloc(
            (size_t)npts2 * sizeof(*c00));
        c0 = (wsjtx_complex_f *)malloc(
            (size_t)npts2 * sizeof(*c0));
        ok = c00 != NULL && c0 != NULL;
    }
    if (ok)
        ok = wsjtx_q65decode_setup(d, v->nsubmode, mode,
            v->nsps, v->ibwa, v->ibwb, v->maxiters) == 0;
    report(name, "rc", ok);
    if (!ok) {
        free(c00);
        free(c0);
        wsjtx_q65sync_free(s);
        wsjtx_q65decode_free(d);
        wsjtx_jt77code_free(jc);
        return;
    }
    wsjtx_q65sync_symspec(s, pcm, 0, 1);
    wsjtx_q65sync_search(s, 1500, 100, 200, 4000, 0, 0, 0);
    drift = wsjtx_q65sync_drift(s);
    f0 = wsjtx_q65sync_f0(s);
    xdt = wsjtx_q65sync_xdt(s);
    candf0 = wsjtx_q65sync_cands(s)[0].freq;
    candxdt = wsjtx_q65sync_cands(s)[0].xdt;
    ok = baud == v->baud &&
        wsjtx_q65sync_ncand(s) == v->ncand;
    if (v->pin) {
        ok &= drift == v->drift && f0 == v->f0 &&
            xdt == v->xdt && candf0 == v->candf0 &&
            candxdt == v->candxdt;
    } else {
        drift = v->drift;
        candf0 = v->candf0;
        candxdt = v->candxdt;
    }
    report(name, "wsync", ok);
    ok = wsjtx_q65slot_ana64(pcm, npts, c00) == 0 &&
        v->c00n == npts2;
    if (ok)
        ok = check_cx(c00, npts2, v->c00sumr, v->c00sumi,
            v->c00max, v->c00nv, v->c00vi, v->c00vre,
            v->c00vim, v->c00corn);
    report(name, "c00", ok);
    ok = 1;
    for (k = 0; k < v->ntwk && ok; k++) {
        const q65slot_twk_t *tw = &v->twk[k];
        float a[3];
        int endf = k == 1 ? 2 : 0;
        int endt = k == 2 ? -1 : 0;

        if (tw->ndf != endf || tw->ndt != endt ||
            tw->n != npts2)
            ok = 0;
        a[0] = -(candf0 + 0.5f * baud * (float)tw->ndf);
        a[1] = -0.5f * drift;
        a[2] = 0.0f;
        if (a[0] != tw->a1 || a[1] != tw->a2)
            ok = 0;
        wsjtx_q65decode_twkfreq(c00, c0, npts2, 6000.0f, a);
        if (!check_cx(c0, npts2, tw->sumr, tw->sumi,
            tw->smax, tw->nv, tw->vi, tw->vre, tw->vim,
            tw->corn))
            ok = 0;
        if (k == 0) {
            int q;

            for (q = 0; q < v->nspec && ok; q++) {
                const q65slot_spec_t *sp = &v->spec[q];
                int ejpk = sp->jpk;

                if (q == 0)
                    ejpk = slot_jpk0(candxdt, v->ntrperiod);
                else if (q == 1)
                    ejpk = -100;
                else if (q == 2)
                    ejpk = npts2 - 1 - 83 * nsps2 - 100;
                if (sp->jpk != ejpk)
                    ok = 0;
                wsjtx_q65decode_spec64(d, c0, npts2,
                    sp->jpk);
                if (!check_spec(d, sp))
                    ok = 0;
            }
        }
    }
    report(name, "twk", ok);
    ok = 1;
    for (k = 0; k < v->nloops && ok; k++) {
        const q65slot_loop_t *lp = &v->loops[k];
        float f0w, xdt0, xdt1, f1, snr2 = -999.0f;
        int dat4[WSJTX_Q65DECODE_DAT4];
        int nd, jpk0, idec, ibw, irc, idfb, idtb, ndb, m;

        loop_point(lp->p, candf0, candxdt, baud, tstep, &f0w,
            &xdt0, &nd);
        jpk0 = slot_jpk0(xdt0, v->ntrperiod);
        if (lp->xdt0 != xdt0 || lp->f0 != f0w ||
            lp->ndepth != nd || lp->jpk0 != jpk0)
            ok = 0;
        memset(dat4, 0, sizeof(dat4));
        wsjtx_q65decode_loops(d, jc, c00, c0, npts2, nd,
            jpk0, xdt0, f0w, drift, ap0, ap0, 0, &xdt1, &f1,
            &snr2, dat4, &idec, &ibw, &irc, &idfb, &idtb,
            &ndb);
        if (xdt1 != lp->xdt1 || f1 != lp->f1 ||
            idec != lp->idec || ibw != lp->ibw ||
            irc != lp->nrc || idfb != lp->idfbest ||
            idtb != lp->idtbest || ndb != lp->ndistbest)
            ok = 0;
        if (lp->idec >= 0) {
            if (!closetol(snr2, lp->snr2, ESN_ABS, ESN_REL))
                ok = 0;
        } else if (snr2 != lp->snr2) {
            ok = 0;
        }
        for (m = 0; m < WSJTX_Q65DECODE_DAT4; m++) {
            if (dat4[m] != lp->dat4[m])
                ok = 0;
        }
    }
    report(name, "loops", ok);
    free(c00);
    free(c0);
    wsjtx_q65sync_free(s);
    wsjtx_q65decode_free(d);
    wsjtx_jt77code_free(jc);
}

static void s2_case(const char *name, const q65slot_s2_t *v,
    int nutc2, int clear2)
{
    wsjtx_q65slot_t *s = wsjtx_q65slot_alloc();
    wsjtx_q65slot_opts_t opts;
    collect_t g;
    int ok;

    memset(&opts, 0, sizeof(opts));
    opts.ntrperiod = 30;
    opts.nsubmode = 0;
    opts.nfqso = 1500;
    opts.ntol = 100;
    opts.ndepth = 1;
    opts.nfa = 200;
    opts.nfb = 4000;
    opts.max_drift = 0;
    opts.emedelay = 0.0f;
    opts.mycall = "K1ABC";
    opts.hiscall = "W9XYZ";
    opts.hisgrid = "FN42";
    memset(&g, 0, sizeof(g));
    render("30a");
    opts.nutc = 0;
    opts.clearave = 0;
    ok = s != NULL && wsjtx_q65slot_decode(s, pcm,
        30 * 12000, &opts, dec_cb, cand_cb, &g) == 0;
    /* Single-period sync stays live-only; the running
     * average feeds only the averaged paths. */
    if (ok)
        ok = wsjtx_q65slot_last_iseq(s) == v->iseq1 &&
            wsjtx_q65slot_navg0(s) == v->navg01 &&
            check_rows(g.rows, g.nrows, v->rows1,
            v->nrows1, 1);
    report(name, "slot1", ok);
    memset(&g, 0, sizeof(g));
    render("30a_n");
    opts.nutc = nutc2;
    opts.clearave = clear2;
    ok = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g) == 0;
    if (ok)
        ok = wsjtx_q65slot_last_iseq(s) == v->iseq2 &&
            wsjtx_q65slot_navg0(s) == v->navg02 &&
            check_rows(g.rows, g.nrows, v->rows2,
            v->nrows2, 1);
    report(name, "slot2", ok);
    wsjtx_q65slot_free(s);
}

static void c2_case(const char *name, const q65slot_c2_t *v)
{
    wsjtx_q65slot_t *s = wsjtx_q65slot_alloc();
    wsjtx_q65slot_opts_t opts;
    collect_t g;
    int ok;

    memset(&opts, 0, sizeof(opts));
    opts.ntrperiod = 30;
    opts.nsubmode = 0;
    opts.nfqso = 1500;
    opts.ntol = 100;
    opts.ndepth = v->ndepth;
    opts.nfa = 200;
    opts.nfb = 4000;
    opts.max_drift = 0;
    opts.emedelay = 0.0f;
    opts.mycall = "K1ABC";
    opts.hiscall = "";
    opts.hisgrid = "";
    memset(&g, 0, sizeof(g));
    render("30a");
    opts.nutc = 0;
    opts.clearave = 0;
    ok = s != NULL && wsjtx_q65slot_decode(s, pcm,
        30 * 12000, &opts, dec_cb, cand_cb, &g) == 0;
    if (ok)
        ok = wsjtx_q65slot_navg0(s) == v->navg01 &&
            wsjtx_q65slot_ncw(s) == v->ncw1 &&
            wsjtx_q65slot_ncallers(s) == 0 &&
            wsjtx_q65slot_nqf_n(s) == 0 &&
            check_rows(g.rows, g.nrows, v->rows1,
            v->nrows1, 1);
    report(name, "chain1", ok);
    memset(&g, 0, sizeof(g));
    render("30a");
    opts.nutc = v->nutc2;
    opts.lagain = 1;
    opts.ncontest = v->ncon2;
    opts.callers = v->callers_in;
    opts.ncallers = v->ncallers_in;
    opts.hist_now = v->hist_now;
    ok = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g) == 0;
    if (ok)
        ok = wsjtx_q65slot_navg0(s) == v->navg02 &&
            wsjtx_q65slot_ncw(s) == v->ncw2 &&
            wsjtx_q65slot_nqf_n(s) == 0 &&
            check_rows(g.rows, g.nrows, v->rows2,
            v->nrows2, 1) &&
            check_callers(wsjtx_q65slot_callers(s),
            wsjtx_q65slot_ncallers(s), v->callers2,
            v->ncallers2);
    report(name, "chain2", ok);
    wsjtx_q65slot_free(s);
}

static void avg_case(const char *name, const q65slot_avg_t *v,
    const char *const *wavs, const int *clears)
{
    wsjtx_q65slot_t *s = wsjtx_q65slot_alloc();
    wsjtx_q65slot_opts_t opts;
    collect_t g;
    char tag[64];
    int p, ok;

    for (p = 0; p < v->nperiods; p++) {
        const q65slot_case_t *c = v->periods[p];

        memset(&opts, 0, sizeof(opts));
        opts.ntrperiod = c->ntrperiod;
        opts.nsubmode = c->nsubmode;
        opts.nfqso = c->nfqso;
        opts.ntol = c->ntol;
        opts.ndepth = c->ndepth;
        opts.nfa = c->nfa;
        opts.nfb = c->nfb;
        opts.nutc = c->nutc;
        opts.max_drift = c->maxdrift;
        opts.clearave = clears[p];
        opts.emedelay = c->emedelay;
        opts.mycall = c->mycall;
        opts.hiscall = c->hiscall;
        opts.hisgrid = c->hisgrid;
        opts.qsoprogress = c->qsoprogress;
        opts.lapcqonly = c->lapcqonly;
        memset(&g, 0, sizeof(g));
        render(wavs[p]);
        snprintf(tag, sizeof(tag), "%s/p%d", name, p + 1);
        ok = s != NULL && wsjtx_q65slot_decode(s, pcm,
            c->ntrperiod * 12000, &opts, dec_cb, cand_cb,
            &g) == 0;
        report(tag, "rc", ok);
        if (ok)
            check_period(tag, s, &g, c, 0);
    }
    wsjtx_q65slot_free(s);
}

static void tab_case(void)
{
    int i;

    for (i = 0; i < 15; i++) {
        const q65slot_tab_t *t = &q65slot_tab[i];
        char tag[64];
        int ibwa = 0, ibwb = 0, maxiters = 0;

        wsjtx_q65slot_spread(t->mode, t->ndepth, &ibwa, &ibwb,
            &maxiters);
        snprintf(tag, sizeof(tag), "tab %d/%d", t->mode,
            t->ndepth);
        check(tag, ibwa == t->ibwa && ibwb == t->ibwb &&
            maxiters == t->maxiters);
    }
}

static void reject_case(void)
{
    wsjtx_q65slot_t *s = wsjtx_q65slot_alloc();
    wsjtx_q65slot_opts_t opts;
    collect_t g;
    int rc;

    memset(&opts, 0, sizeof(opts));
    opts.ntrperiod = 30;
    opts.nsubmode = 0;
    opts.nfqso = 1500;
    opts.ntol = 100;
    opts.ndepth = 1;
    opts.nfa = 200;
    opts.nfb = 4000;
    opts.max_drift = 0;
    render("30a_n");
    memset(&g, 0, sizeof(g));
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000 - 1, &opts,
        dec_cb, cand_cb, &g);
    check("reject npts", rc == -1);
    opts.ntrperiod = 31;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject period", rc == -1);
    opts.ntrperiod = 30;
    opts.nsubmode = 5;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject submode", rc == -1);
    opts.nsubmode = 0;
    opts.ndepth = 0;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject depth0", rc == -1);
    opts.ndepth = 35;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject depthbits", rc == -1);
    opts.ndepth = 1;
    opts.max_drift = 51;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject drift51", rc == -1);
    opts.max_drift = -1;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject driftneg", rc == -1);
    opts.max_drift = 0;
    opts.qsoprogress = 6;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject prog6", rc == -1);
    opts.qsoprogress = -1;
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject progneg", rc == -1);
    opts.qsoprogress = 0;
    rc = wsjtx_q65slot_decode(NULL, pcm, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject nulls", rc == -1);
    rc = wsjtx_q65slot_decode(s, NULL, 30 * 12000, &opts,
        dec_cb, cand_cb, &g);
    check("reject nullpcm", rc == -1);
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, NULL,
        dec_cb, cand_cb, &g);
    check("reject nullopts", rc == -1);
    rc = wsjtx_q65slot_decode(s, pcm, 30 * 12000, &opts,
        NULL, cand_cb, &g);
    check("reject nullcb", rc == -1);
    wsjtx_q65slot_free(s);
}

static void empty_case(void)
{
    wsjtx_q65decode_t *d = wsjtx_q65decode_alloc();
    wsjtx_complex_f *c0;
    int npts2 = 30 * 6000;
    int i, ok = 1;

    c0 = (wsjtx_complex_f *)calloc((size_t)npts2,
        sizeof(*c0));
    check("empty alloc", d != NULL && c0 != NULL);
    if (d == NULL || c0 == NULL) {
        free(c0);
        wsjtx_q65decode_free(d);
        return;
    }
    wsjtx_q65decode_setup(d, 0, 1, 3600, 1, 7, 40);
    wsjtx_q65decode_spec64(d, c0, npts2, npts2);
    for (i = 0; i < wsjtx_q65decode_LL(d) * 63; i++) {
        if (wsjtx_q65decode_s3(d, i / wsjtx_q65decode_LL(d),
            i % wsjtx_q65decode_LL(d)) != 0.0f)
            ok = 0;
    }
    check("empty zeros", ok);
    free(c0);
    wsjtx_q65decode_free(d);
}

static void e15_case(void)
{
    wsjtx_q65slot_opts_t opts;
    collect_t g1, g2;
    int r, ok = 1, i, k;

    memset(&g1, 0, sizeof(g1));
    memset(&g2, 0, sizeof(g2));
    memset(&opts, 0, sizeof(opts));
    opts.ntrperiod = 15;
    opts.nsubmode = 4;
    opts.nfqso = 1500;
    opts.ntol = 100;
    opts.ndepth = 1;
    opts.nfa = 200;
    opts.nfb = 4000;
    opts.max_drift = 0;
    for (r = 0; r < 2; r++) {
        wsjtx_q65slot_t *s = wsjtx_q65slot_alloc();
        collect_t *g = r == 0 ? &g1 : &g2;
        int rc;

        memset(g, 0, sizeof(*g));
        wsjtx_synth_q65(tones_a, 15, 16, 1500.0f, -10.0f,
            0.0f, 0.0f, 0, 5155u, pcm);
        rc = wsjtx_q65slot_decode(s, pcm, 15 * 12000, &opts,
            dec_cb, cand_cb, g);
        if (rc != 0)
            ok = 0;
        wsjtx_q65slot_free(s);
    }
    check("e15 rc", ok);
    ok = g1.nrows == g2.nrows && g1.ncands == g2.ncands &&
        g1.saw0 == g2.saw0;
    for (i = 0; ok && i < g1.nrows; i++) {
        ok = g1.rows[i].nutc == g2.rows[i].nutc &&
            g1.rows[i].nsnr == g2.rows[i].nsnr &&
            g1.rows[i].idec == g2.rows[i].idec &&
            g1.rows[i].snr1 == g2.rows[i].snr1 &&
            g1.rows[i].dt == g2.rows[i].dt &&
            g1.rows[i].freq == g2.rows[i].freq &&
            g1.rows[i].snr2 == g2.rows[i].snr2 &&
            memcmp(g1.rows[i].decoded, g2.rows[i].decoded,
            WSJTX_Q65DECODE_MSG) == 0;
    }
    for (i = 0; ok && i < g1.ncands; i++) {
        const wsjtx_q65slot_cand_t *a = &g1.cands[i];
        const wsjtx_q65slot_cand_t *b = &g2.cands[i];

        ok = a->icand == b->icand && a->tried == b->tried &&
            a->jpk0 == b->jpk0 && a->idec == b->idec &&
            a->ibw == b->ibw && a->irc == b->irc &&
            a->f0 == b->f0 && a->xdt == b->xdt &&
            a->snr1 == b->snr1 && a->f1 == b->f1 &&
            a->xdt1 == b->xdt1 && a->snr2 == b->snr2;
        for (k = 0; ok && k < 13; k++)
            ok = a->dat4[k] == b->dat4[k];
    }
    check("e15 deterministic", ok);
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_q65code_t *qc = wsjtx_q65code_alloc();

    make_tones(jc, qc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, qc, "CQ W2XYZ FN42", tones_b);
    make_tones(jc, qc, "K1ABC RR73; W9XYZ <W9XYZ> -11",
        tones_h);
    make_tones(jc, qc, "K1ABC W9XYZ -10", tones_q3);
    make_tones(jc, qc, "CQ DL7ABC JO62", tones_cq);
    make_tones(jc, qc, "K1ABC W9XYZ FN42", tones_con1);

    s_case("s30a", "30a", &q65slot_s30a);
    s_case("s30a_n", "30a_n", &q65slot_s30a_n);
    s_case("sweak", "weak", &q65slot_sweak);
    s_case("sdual", "dual", &q65slot_sdual);
    s_case("sdual2", "dual2", &q65slot_sdual2);
    s_case("sdual3", "dual3", &q65slot_sdual3);
    s_case("s30b", "30b", &q65slot_s30b);
    s_case("s30c", "30c", &q65slot_s30c);
    s_case("s30d", "30d", &q65slot_s30d);
    s_case("s60a", "60a", &q65slot_s60a);
    s_case("s15a", "15a", &q65slot_s15a);
    s_case("s30a_h", "30a_h", &q65slot_s30a_h);
    s_case("snoise", "noise", &q65slot_snoise);
    s_case("stone", "tone", &q65slot_stone);
    s_case("sv24", "v24", &q65slot_sv24);
    s_case("sv26", "v26", &q65slot_sv26);
    s_case("seme1", "eme", &q65slot_seme1);
    s_case("s30a_n_eme1", "30a_n", &q65slot_s30a_n_eme1);
    s_case("s30a_n_d2", "30a_n", &q65slot_s30a_n_d2);
    s_case("sap_q3", "ap_q3", &q65slot_sap_q3);
    s_case("sap_weak", "ap_weak", &q65slot_sap_weak);
    s_case("sap_v26", "ap_v26", &q65slot_sap_v26);
    s_case("sap_blank", "ap_q3", &q65slot_sap_blank);
    s_case("sap_apsave", "ap_save22", &q65slot_sap_apsave);
    s_case("sap_cq", "ap_cq24", &q65slot_sap_cq);
    s_case("sap_cqonly", "ap_save22", &q65slot_sap_cqonly);
    s_case("sap_signoff", "ap_save22", &q65slot_sap_signoff);
    s_case("sdual_s1", "dual", &q65slot_sdual_s1);
    s_case("s60e", "60e", &q65slot_s60e);
    s_case("sdrift", "drift", &q65slot_sdrift);
    s_case("scon1", "con1", &q65slot_scon1);
    s_case("scon_bnd", "con1", &q65slot_scon_bnd);
    s_case("scon_skip", "con1", &q65slot_scon_skip);
    s_case("scon60a", "60tone", &q65slot_scon60a);
    s_case("scon60b", "60a", &q65slot_scon60b);
    s_case("sneg1", "30a", &q65slot_sneg1);

    w_case("w30a_n", "30a_n", &q65slot_w30a_n);
    w_case("w30b", "30b", &q65slot_w30b);
    w_case("wweak", "weak", &q65slot_wweak);
    w_case("wnoise", "noise", &q65slot_wnoise);
    w_case("wv24", "v24", &q65slot_wv24);

    s2_case("accum", &q65slot_accum, 0, 0);
    s2_case("clear", &q65slot_clear, 0, 1);
    s2_case("iseq1", &q65slot_iseq1, 30, 0);

    c2_case("slag0", &q65slot_slag0);
    c2_case("slag1", &q65slot_slag1);

    {
        static const char *wavs_q3n[] = {
            "avg_q29a", "avg_q29b", "avg_q29c",
        };
        static const char *wavs_q012n[] = {
            "avg_a26a", "avg_a26b", "avg_a26c",
        };
        static const char *wavs_bottom[] = {
            "dual", "dual", "dual",
        };
        static const char *wavs_clr[] = {
            "30a_n", "30a_n", "30a_n",
        };
        static const char *wavs_mix[] = {
            "avg_q29a", "avg_q29b", "noise",
        };
        static const int clears[] = { 1, 0, 0 };

        avg_case("avg_q3n", &q65slot_avg_q3n, wavs_q3n, clears);
        avg_case("avg_q012n", &q65slot_avg_q012n, wavs_q012n,
            clears);
        avg_case("avg_bottom", &q65slot_avg_bottom, wavs_bottom,
            clears);
        avg_case("avg_clr", &q65slot_avg_clr, wavs_clr, clears);
        avg_case("avg_mix", &q65slot_avg_mix, wavs_mix, clears);
    }

    tab_case();
    reject_case();
    empty_case();
    e15_case();

    wsjtx_jt77code_free(jc);
    wsjtx_q65code_free(qc);
    if (fails == 0)
        printf("q65slot: all ok\n");
    return fails != 0;
}



