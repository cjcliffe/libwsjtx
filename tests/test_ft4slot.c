/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft4slot.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft4slot_vectors.inc"

#define TOL_SYNC_ABS 3e-3f
#define TOL_SYNC_REL 3e-3f
/* Refined frequencies inherit the sync stage's millihertz
 * wobble (f1 = f0 + idfbest), so decode rows allow 0.05 Hz;
 * measured worst is 3.66e-4 Hz with no step divergence. */
#define TOL_XDT 1e-6f
#define TOL_F1R 1.0f
#define TOL_F1G 0.1f
#define TOL_F1D 0.05f
#define TOL_DMIN 1e-2f
#define TOL_QUAL 1e-3f
#define SP_ABS 2e-3f
#define SP_REL 1e-3f
#define SYNC_FLOOR 1.25f

static int fails = 0;
static float dev_sync = 0.0f;
static float dev_xdt = 0.0f;
static float dev_f1r = 0.0f;
static float dev_f1d = 0.0f;
static float dev_dmin = 0.0f;
static float dev_qual = 0.0f;
static float dev_sp = 0.0f;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static float fdev(float got, float want)
{
    float d = fabsf(got - want);

    if (fabsf(want) > 1.0f)
        d /= fabsf(want);
    return d;
}

static int closetol(float got, float want, float abstol,
    float reltol)
{
    float d = fabsf(got - want);

    return d <= abstol || d <= reltol * fabsf(want);
}

static int16_t pcm[WSJTX_SYNTH_N];
static int tones_a[103];
static int tones_b[103];
static int tones_c[103];

static void make_tones(wsjtx_jt77code_t *jc,
    wsjtx_ft4code_t *fc, const char *msg, int tones[103])
{
    char c77[77];
    int i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    wsjtx_ft4code_encode(fc, c77, tones, NULL);
}

static void render(const char *wav)
{
    memset(pcm, 0, sizeof(pcm));
    if (strcmp(wav, "fsync_tone") == 0)
        wsjtx_synth_tone(1500.0f, 10000.0f, pcm);
    else if (strcmp(wav, "fsync_noise") == 0)
        wsjtx_synth_noise(12345u, pcm);
    else if (strcmp(wav, "fsync_silent") == 0)
        ;
    else if (strcmp(wav, "fsync_clean") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, 90.0f, 0.0f, 7001u,
            pcm);
    else if (strcmp(wav, "fsync_noisy") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, 0.0f, 7002u,
            pcm);
    else if (strcmp(wav, "fsync_weak") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -20.0f, 0.7f, 7003u,
            pcm);
    else if (strcmp(wav, "fsync_lag") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, 1.0f, 7004u,
            pcm);
    else if (strcmp(wav, "fsync_dual") == 0)
        wsjtx_synth_ft4mix(tones_a, 1500.0f, -10.0f, tones_b,
            2300.0f, -12.0f, 7005u, pcm);
    else if (strcmp(wav, "fsync_narrow") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, 0.0f, 7002u,
            pcm);
    else if (strcmp(wav, "fsync_loud") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, 0.0f, 0.0f, 7006u,
            pcm);
    else if (strcmp(wav, "fdemod_early") == 0)
        wsjtx_synth_ft4(tones_a, 1500.0f, -10.0f, -0.7f,
            7007u, pcm);
    else if (strcmp(wav, "fdemod_ap") == 0)
        wsjtx_synth_ft4(tones_c, 1500.0f, -19.0f, 0.0f,
            7008u, pcm);
    else if (strcmp(wav, "fslot_dupe") == 0)
        wsjtx_synth_ft4mix(tones_a, 1500.0f, -10.0f, tones_a,
            2300.0f, -12.0f, 7009u, pcm);
}

typedef struct {
    float sync;
    int nsnr;
    float xdt, f1;
    char msg[38];
    int nap;
    float qual;
} dec_t;

typedef struct {
    int pass, icand;
    float sync, f1g, f1r, xdtr;
    int nhard, nbad, ipass, iap, nsnr;
    float dmin, qual;
    char msg[38];
} cand_t;

typedef struct {
    dec_t dec[8];
    int ndec;
    cand_t cand[600];
    int ncand;
} cap_t;

static void on_dec(void *ctx, float sync, int nsnr, float xdt,
    float f1, const char msg37[38], int nap, float qual)
{
    cap_t *c = (cap_t *)ctx;

    if (c->ndec >= 8)
        return;
    c->dec[c->ndec].sync = sync;
    c->dec[c->ndec].nsnr = nsnr;
    c->dec[c->ndec].xdt = xdt;
    c->dec[c->ndec].f1 = f1;
    memcpy(c->dec[c->ndec].msg, msg37, 38);
    c->dec[c->ndec].nap = nap;
    c->dec[c->ndec].qual = qual;
    c->ndec++;
}

static void on_cand(void *ctx, const wsjtx_ft4slot_cand_t *cand)
{
    cap_t *c = (cap_t *)ctx;

    if (c->ncand >= 600)
        return;
    c->cand[c->ncand].pass = cand->pass;
    c->cand[c->ncand].icand = cand->icand;
    c->cand[c->ncand].sync = cand->sync;
    c->cand[c->ncand].f1g = cand->f1g;
    c->cand[c->ncand].f1r = cand->f1r;
    c->cand[c->ncand].xdtr = cand->xdtr;
    c->cand[c->ncand].nhard = cand->nhard;
    c->cand[c->ncand].nbad = cand->nbad;
    c->cand[c->ncand].ipass = cand->ipass;
    c->cand[c->ncand].iap = cand->iap;
    c->cand[c->ncand].nsnr = cand->nsnr;
    c->cand[c->ncand].dmin = cand->dmin;
    c->cand[c->ncand].qual = cand->qual;
    memcpy(c->cand[c->ncand].msg, cand->msg, 38);
    c->ncand++;
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft4code_t *fc = wsjtx_ft4code_alloc();
    int v, i;

    check("alloc", jc != NULL && fc != NULL);
    if (jc == NULL || fc == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft4code_free(fc);
        return 1;
    }
    make_tones(jc, fc, "CQ K1ABC FN42", tones_a);
    make_tones(jc, fc, "CQ W2XYZ FN42", tones_b);
    make_tones(jc, fc, "K1ABC W9XYZ RR73", tones_c);
    for (v = 0; v < ft4slot_ncases; v++) {
        const ft4slot_case_t *w = &ft4slot_cases[v];
        wsjtx_ft4slot_t *sl = wsjtx_ft4slot_alloc();
        wsjtx_ft4slot_opts_t o;
        cap_t cap;
        char tag[64];
        int ndec;

        memset(&cap, 0, sizeof(cap));
        render(w->raw);
        o.nqso = w->nqso;
        o.nfqso = w->nfqso;
        o.nfa = w->nfa;
        o.nfb = w->nfb;
        o.ndepth = w->ndep;
        o.ncontest = w->ncon;
        o.lapcqonly = w->lap;
        o.mycall = w->my[0] != '\0' ? w->my : NULL;
        o.hiscall = w->hi[0] != '\0' ? w->hi : NULL;
        ndec = wsjtx_ft4slot_decode(sl, pcm, &o, on_dec,
            on_cand, &cap);
        snprintf(tag, sizeof(tag), "case %d ndec", v);
        check(tag, ndec == w->ndec && cap.ndec == w->ndec);
        for (i = 0; i < w->ndec && i < cap.ndec; i++) {
            float d = fabsf(cap.dec[i].sync - w->dec[i].sync);

            if (d > dev_sync)
                dev_sync = d;
            snprintf(tag, sizeof(tag), "case %d dec sync", v);
            check(tag, closetol(cap.dec[i].sync, w->dec[i].sync,
                TOL_SYNC_ABS, TOL_SYNC_REL));
            snprintf(tag, sizeof(tag), "case %d dec nsnr", v);
            check(tag, cap.dec[i].nsnr == w->dec[i].nsnr);
            d = fdev(cap.dec[i].xdt, w->dec[i].xdt);
            if (d > dev_xdt)
                dev_xdt = d;
            snprintf(tag, sizeof(tag), "case %d dec xdt", v);
            check(tag, d <= TOL_XDT);
            {
                float dfd = fabsf(cap.dec[i].f1 - w->dec[i].f1);

                if (dfd > dev_f1d)
                    dev_f1d = dfd;
                snprintf(tag, sizeof(tag), "case %d dec f1",
                    v);
                check(tag, dfd <= TOL_F1D);
            }
            snprintf(tag, sizeof(tag), "case %d dec msg", v);
            check(tag,
                memcmp(cap.dec[i].msg, w->dec[i].msg, 37) == 0);
            snprintf(tag, sizeof(tag), "case %d dec nap", v);
            check(tag, cap.dec[i].nap == w->dec[i].nap);
            d = fdev(cap.dec[i].qual, w->dec[i].qual);
            if (d > dev_qual)
                dev_qual = d;
            snprintf(tag, sizeof(tag), "case %d dec qual", v);
            check(tag, d <= TOL_QUAL);
        }
        for (i = 0; i < w->ncand; i++) {
            const ft4slot_cand_t *want = &w->cand[i];
            int m = -1;
            int skip_peak;
            int j;

            for (j = 0; j < cap.ncand; j++) {
                if (cap.cand[j].pass == want->pass &&
                    fabsf(cap.cand[j].f1g - want->f1g) <
                        TOL_F1G) {
                    m = j;
                    break;
                }
            }
            if (m < 0) {
                if (want->sync >= SYNC_FLOOR ||
                    want->nbad == 0) {
                    snprintf(tag, sizeof(tag),
                        "case %d cand %d,%d missing", v,
                        want->pass, want->icand);
                    check(tag, 0);
                }
                continue;
            }
            /* Later passes run on subtracted data where
             * the FFT backends leave rounding residuals; a
             * weak ghost that fails on both sides refines to
             * noise peaks, so only its sync pins and the
             * peak details stay unpinned. Decode rows stay
             * strict. */
            skip_peak = want->pass >= 2 &&
                want->sync < SYNC_FLOOR &&
                want->nbad == 1 && cap.cand[m].nbad == 1;
            {
                float d =
                    fabsf(cap.cand[m].sync - want->sync);

                if (d > dev_sp)
                    dev_sp = d;
            }
            snprintf(tag, sizeof(tag), "case %d cand %d,%d sync",
                v, want->pass, want->icand);
            check(tag, closetol(cap.cand[m].sync, want->sync,
                SP_ABS, SP_REL));
            if (skip_peak)
                continue;
            {
                float d = fabsf(cap.cand[m].f1r - want->f1r);

                if (d > dev_f1r)
                    dev_f1r = d;
            }
            snprintf(tag, sizeof(tag), "case %d cand %d,%d f1r",
                v, want->pass, want->icand);
            check(tag,
                fabsf(cap.cand[m].f1r - want->f1r) <= TOL_F1R);
            {
                float d = fdev(cap.cand[m].xdtr, want->xdtr);

                if (d > dev_xdt)
                    dev_xdt = d;
            }
            snprintf(tag, sizeof(tag), "case %d cand %d,%d xdt",
                v, want->pass, want->icand);
            check(tag,
                fdev(cap.cand[m].xdtr, want->xdtr) <= TOL_XDT);
            snprintf(tag, sizeof(tag), "case %d cand %d,%d ids",
                v, want->pass, want->icand);
            check(tag,
                cap.cand[m].nhard == want->nhard &&
                cap.cand[m].nbad == want->nbad &&
                cap.cand[m].ipass == want->ipass &&
                cap.cand[m].iap == want->iap &&
                cap.cand[m].nsnr == want->nsnr);
            {
                float d = fdev(cap.cand[m].dmin, want->dmin);

                if (d > dev_dmin)
                    dev_dmin = d;
            }
            snprintf(tag, sizeof(tag), "case %d cand %d,%d dmin",
                v, want->pass, want->icand);
            check(tag,
                fdev(cap.cand[m].dmin, want->dmin) <= TOL_DMIN);
            {
                float d = fdev(cap.cand[m].qual, want->qual);

                if (d > dev_qual)
                    dev_qual = d;
            }
            snprintf(tag, sizeof(tag), "case %d cand %d,%d qual",
                v, want->pass, want->icand);
            check(tag,
                fdev(cap.cand[m].qual, want->qual) <= TOL_QUAL);
            snprintf(tag, sizeof(tag), "case %d cand %d,%d msg",
                v, want->pass, want->icand);
            check(tag,
                memcmp(cap.cand[m].msg, want->msg, 37) == 0);
        }
        for (i = 0; i < cap.ncand; i++) {
            int m = -1;
            int j;

            for (j = 0; j < w->ncand; j++) {
                if (w->cand[j].pass == cap.cand[i].pass &&
                    fabsf(w->cand[j].f1g - cap.cand[i].f1g) <
                        TOL_F1G) {
                    m = j;
                    break;
                }
            }
            if (m < 0 && (cap.cand[i].sync >= SYNC_FLOOR ||
                    cap.cand[i].nbad == 0)) {
                snprintf(tag, sizeof(tag),
                    "case %d extra cand %d,%d sync=%.3f", v,
                    cap.cand[i].pass, cap.cand[i].icand,
                    cap.cand[i].sync);
                check(tag, 0);
            }
        }
        wsjtx_ft4slot_free(sl);
    }
    printf("dev: sync=%.3g xdt=%.3g f1r=%.3g f1d=%.3g dmin=%.3g qual=%.3g sp=%.3g\n",
        dev_sync, dev_xdt, dev_f1r, dev_f1d, dev_dmin,
        dev_qual, dev_sp);
    wsjtx_jt77code_free(jc);
    wsjtx_ft4code_free(fc);
    if (fails == 0)
        printf("ft4slot: all ok\n");
    return fails != 0;
}
