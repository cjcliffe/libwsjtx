/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft4demod.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft4demod_vectors.inc"

/* The oracle sums symbol correlations in gfortran order
 * while the port reduces in C order; the two agree
 * bit-exactly on coherent sums but differ where long
 * noise sums cancel, worst on small ghost-candidate LLRs.
 * Decode outcomes are unaffected: every exact check below
 * passes on both platforms. Measured worst LLR dev is
 * 3.47e-3 absolute on MSVC, 5.32e-6 on GCC; dmin worst is
 * 2.47e-5 and sync worst is 1.32e-5, both on MSVC. */
#define TOL_LLR 1e-2f
#define TOL_DMIN 1e-3f
#define TOL_SYNC 1e-4f
#define TOL_XDT 1e-6f
#define TOL_QUAL 1e-4f

static int fails = 0;
static float dev_llr = 0.0f;
static float dev_dmin = 0.0f;
static float dev_sync = 0.0f;
static float dev_xdt = 0.0f;
static float dev_qual = 0.0f;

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
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft4code_t *fc = wsjtx_ft4code_alloc();
    static float dd0[WSJTX_SYNTH_N];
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
    for (v = 0; v < FT4DEMOD_NRUN; v++) {
        const ft4demod_vec_t *w = &ft4demod_vec[v];
        wsjtx_ft4demod_t *fd = wsjtx_ft4demod_alloc();
        int apbits[174], apmy[28], aphi[28];
        float f1 = w->f0;
        float xdt = 111.25f;
        int nhard = 99;
        float dmin = 1e30f;
        int nbadcrc = 99;
        int ipass = -7;
        int iaptype = -7;
        int nsnr = -999;
        float sync = 222.5f;
        float qual = -999.0f;
        char msg37[37];
        int itone[103];
        char tag[64];
        int ok;

        if (!fd) {
            snprintf(tag, sizeof(tag), "alloc %d", v);
            check(tag, 0);
            continue;
        }
        render(w->raw);
        for (i = 0; i < WSJTX_SYNTH_N; i++)
            dd0[i] = (float)pcm[i];
        for (i = 0; i < 174; i++)
            apbits[i] = w->apbits[i];
        for (i = 0; i < 28; i++) {
            apmy[i] = w->apmy[i];
            aphi[i] = w->aphi[i];
        }
        memset(msg37, 0x5a, sizeof(msg37));
        for (i = 0; i < 103; i++)
            itone[i] = -7;
        wsjtx_ft4demod_decode(fd, dd0, 1, w->nqso, w->nfqso,
            w->ndep, w->lap, w->ncon, w->mc, w->hc,
            apbits, apmy, aphi, w->speak, &f1, &xdt,
            &nhard, &dmin, &nbadcrc, &ipass, &iaptype,
            &nsnr, &sync, &qual, msg37, itone);
        snprintf(tag, sizeof(tag), "npasses %d", v);
        check(tag, wsjtx_ft4demod_npasses(fd) == w->npasses);
        snprintf(tag, sizeof(tag), "f1 %d", v);
        check(tag, f1 == w->f1);
        if (w->gated) {
            float d = fdev(xdt, w->xdt);

            if (d > dev_xdt)
                dev_xdt = d;
            snprintf(tag, sizeof(tag), "xdt %d", v);
            check(tag, d <= TOL_XDT);
            d = fdev(sync, w->sync);
            if (d > dev_sync)
                dev_sync = d;
            snprintf(tag, sizeof(tag), "sync %d", v);
            check(tag, d <= TOL_SYNC);
        } else {
            snprintf(tag, sizeof(tag), "xdt-bail %d", v);
            check(tag, xdt == 111.25f);
            snprintf(tag, sizeof(tag), "sync-bail %d", v);
            check(tag, sync == 222.5f);
        }
        snprintf(tag, sizeof(tag), "syncq %d", v);
        check(tag, wsjtx_ft4demod_is1(fd) == w->is1 &&
            wsjtx_ft4demod_is2(fd) == w->is2 &&
            wsjtx_ft4demod_is3(fd) == w->is3 &&
            wsjtx_ft4demod_is4(fd) == w->is4 &&
            wsjtx_ft4demod_nsync(fd) == w->nsync &&
            wsjtx_ft4demod_nsync_qual(fd) == w->nq);
        snprintf(tag, sizeof(tag), "ibest %d", v);
        check(tag, wsjtx_ft4demod_ibest(fd) == w->ibest &&
            wsjtx_ft4demod_idfbest(fd) == w->idfb);
        {
            const float *ll[3];

            ll[0] = wsjtx_ft4demod_llra(fd);
            ll[1] = wsjtx_ft4demod_llrb(fd);
            ll[2] = wsjtx_ft4demod_llrc(fd);
            ok = 1;
            for (i = 0; i < 174; i++) {
                float d;
                int s;

                for (s = 0; s < 3; s++) {
                    const float *want = s == 0 ? w->llra :
                        s == 1 ? w->llrb : w->llrc;

                    d = fdev(ll[s][i], want[i]);
                    if (d > dev_llr)
                        dev_llr = d;
                    if (d > TOL_LLR)
                        ok = 0;
                }
            }
            if (!ok) {
                float worst = 0.0f;
                int wi = -1, ws = -1;

                for (i = 0; i < 174; i++) {
                    int s;

                    for (s = 0; s < 3; s++) {
                        const float *want = s == 0 ?
                            w->llra : s == 1 ? w->llrb :
                            w->llrc;
                        float d = fdev(ll[s][i], want[i]);

                        if (d > worst) {
                            worst = d;
                            wi = i;
                            ws = s;
                        }
                    }
                }
                printf("  llr worst: v=%d set=%d i=%d got=%.9g want=%.9g\n",
                    v, ws, wi, ll[ws][wi],
                    (ws == 0 ? w->llra : ws == 1 ? w->llrb :
                        w->llrc)[wi]);
            }
            snprintf(tag, sizeof(tag), "llr %d", v);
            check(tag, ok);
        }
        snprintf(tag, sizeof(tag), "nhist %d", v);
        check(tag, wsjtx_ft4demod_nhist(fd) == w->nhist);
        ok = 1;
        for (i = 0; i < w->nhist; i++) {
            const wsjtx_ft4demod_pass_t *h =
                wsjtx_ft4demod_hist(fd, i);
            const ft4demod_hist_t *p = &w->hist[i];
            float d;
            int m;

            if (!h || h->iseg != p->iseg ||
                h->ipass != p->ipass ||
                h->executed != p->execd ||
                h->iaptype != p->iaptype ||
                h->skipreason != p->skip ||
                h->rej != p->rej)
                ok = 0;
            if (h && h->executed) {
                if (h->maxosd != p->maxosd ||
                    h->ntype != p->ntype ||
                    h->nhard != p->nhard)
                    ok = 0;
                d = fdev(h->dmin, p->dmin);
                if (d > dev_dmin)
                    dev_dmin = d;
                if (d > TOL_DMIN)
                    ok = 0;
                if (h->has_apm != p->has_apm)
                    ok = 0;
                if (p->has_apm) {
                    for (m = 0; m < 174; m++) {
                        if (h->apmask[m] != p->apmask[m])
                            ok = 0;
                        d = fdev(h->llrz[m], p->llrz[m]);
                        if (d > dev_llr)
                            dev_llr = d;
                        if (d > TOL_LLR)
                            ok = 0;
                    }
                }
            }
        }
        snprintf(tag, sizeof(tag), "hist %d", v);
        check(tag, ok);
        snprintf(tag, sizeof(tag), "nhard %d", v);
        check(tag, nhard == w->nhard);
        snprintf(tag, sizeof(tag), "nbadcrc %d", v);
        check(tag, nbadcrc == w->nbad);
        {
            float d = fdev(dmin, w->dmin);

            if (d > dev_dmin)
                dev_dmin = d;
            snprintf(tag, sizeof(tag), "dmin %d", v);
            check(tag, d <= TOL_DMIN);
        }
        snprintf(tag, sizeof(tag), "ipass %d", v);
        check(tag, ipass == w->ipass);
        snprintf(tag, sizeof(tag), "iaptype %d", v);
        check(tag, iaptype == w->iap);
        snprintf(tag, sizeof(tag), "nsnr %d", v);
        check(tag, nsnr == w->nsnr);
        {
            float d = fdev(qual, w->qual);

            if (d > dev_qual)
                dev_qual = d;
            snprintf(tag, sizeof(tag), "qual %d", v);
            check(tag, d <= TOL_QUAL);
        }
        if (w->nbad == 0) {
            snprintf(tag, sizeof(tag), "msg %d", v);
            check(tag, memcmp(msg37, w->msg, 37) == 0);
            ok = 1;
            for (i = 0; i < 103; i++) {
                if (itone[i] != w->itone[i])
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "itone %d", v);
            check(tag, ok);
        } else {
            ok = 1;
            for (i = 0; i < 37; i++) {
                if (msg37[i] != 0x5a)
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "msg-bail %d", v);
            check(tag, ok);
            ok = 1;
            for (i = 0; i < 103; i++) {
                if (itone[i] != -7)
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "itone-bail %d", v);
            check(tag, ok);
        }
        wsjtx_ft4demod_free(fd);
    }
    {
        const ft4demod_vec_t *w = &ft4demod_vec[0];
        wsjtx_ft4demod_t *fd = wsjtx_ft4demod_alloc();
        int apbits[174], apmy[28], aphi[28];
        float f1a, f1b, xdta, xdtb, dna, dnb, sya, syb;
        float qaa, qab;
        int nha, nhb, nba, nbb, ipa, ipb, iaa, iab;
        int nsa, nsb;
        char ma[37], mb[37];
        int ta[103], tb[103];

        for (i = 0; i < 174; i++)
            apbits[i] = w->apbits[i];
        for (i = 0; i < 28; i++) {
            apmy[i] = w->apmy[i];
            aphi[i] = w->aphi[i];
        }
        render(w->raw);
        for (i = 0; i < WSJTX_SYNTH_N; i++)
            dd0[i] = (float)pcm[i];
        f1a = f1b = w->f0;
        xdta = xdtb = 111.25f;
        sya = syb = 222.5f;
        wsjtx_ft4demod_decode(fd, dd0, 1, w->nqso, w->nfqso,
            w->ndep, w->lap, w->ncon, w->mc, w->hc,
            apbits, apmy, aphi, w->speak, &f1a, &xdta,
            &nha, &dna, &nba, &ipa, &iaa, &nsa, &sya,
            &qaa, ma, ta);
        wsjtx_ft4demod_decode(fd, dd0, 0, w->nqso, w->nfqso,
            w->ndep, w->lap, w->ncon, w->mc, w->hc,
            apbits, apmy, aphi, w->speak, &f1b, &xdtb,
            &nhb, &dnb, &nbb, &ipb, &iab, &nsb, &syb,
            &qab, mb, tb);
        check("newdat-reuse",
            f1a == f1b && xdta == xdtb && nha == nhb &&
            dna == dnb && nba == nbb && ipa == ipb &&
            iaa == iab && nsa == nsb && sya == syb &&
            qaa == qab && memcmp(ma, mb, 37) == 0 &&
            memcmp(ta, tb, sizeof(ta)) == 0);
        wsjtx_ft4demod_free(fd);
    }
    {
        const ft4demod_vec_t *w = &ft4demod_vec[0];
        static const int qso[4] = { -1, 0, 9, 5 };
        int apbits[174], apmy[28], aphi[28];
        float f1q[4], xdtq[4], dnq[4], syq[4], quq[4];
        int nhq[4], nbq[4], ipq[4], iaq[4], nsq[4];
        char mq[4][37];
        int tq[4][103], k;

        for (i = 0; i < 174; i++)
            apbits[i] = w->apbits[i];
        for (i = 0; i < 28; i++) {
            apmy[i] = w->apmy[i];
            aphi[i] = w->aphi[i];
        }
        render(w->raw);
        for (i = 0; i < WSJTX_SYNTH_N; i++)
            dd0[i] = (float)pcm[i];
        for (k = 0; k < 4; k++) {
            wsjtx_ft4demod_t *fd = wsjtx_ft4demod_alloc();

            f1q[k] = w->f0;
            xdtq[k] = 111.25f;
            syq[k] = 222.5f;
            wsjtx_ft4demod_decode(fd, dd0, 1, qso[k],
                w->nfqso, w->ndep, w->lap, w->ncon, w->mc,
                w->hc, apbits, apmy, aphi, w->speak,
                &f1q[k], &xdtq[k], &nhq[k], &dnq[k],
                &nbq[k], &ipq[k], &iaq[k], &nsq[k],
                &syq[k], &quq[k], mq[k], tq[k]);
            wsjtx_ft4demod_free(fd);
        }
        check("nqso-clamp-lo",
            f1q[0] == f1q[1] && xdtq[0] == xdtq[1] &&
            nhq[0] == nhq[1] && dnq[0] == dnq[1] &&
            nbq[0] == nbq[1] && ipq[0] == ipq[1] &&
            iaq[0] == iaq[1] && nsq[0] == nsq[1] &&
            syq[0] == syq[1] && quq[0] == quq[1] &&
            memcmp(mq[0], mq[1], 37) == 0 &&
            memcmp(tq[0], tq[1], sizeof(tq[0])) == 0);
        check("nqso-clamp-hi",
            f1q[2] == f1q[3] && xdtq[2] == xdtq[3] &&
            nhq[2] == nhq[3] && dnq[2] == dnq[3] &&
            nbq[2] == nbq[3] && ipq[2] == ipq[3] &&
            iaq[2] == iaq[3] && nsq[2] == nsq[3] &&
            syq[2] == syq[3] && quq[2] == quq[3] &&
            memcmp(mq[2], mq[3], 37) == 0 &&
            memcmp(tq[2], tq[3], sizeof(tq[2])) == 0);
    }
    printf("dev: llr=%.3g dmin=%.3g sync=%.3g xdt=%.3g qual=%.3g\n",
        dev_llr, dev_dmin, dev_sync, dev_xdt, dev_qual);
    wsjtx_jt77code_free(jc);
    wsjtx_ft4code_free(fc);
    if (fails == 0)
        printf("ft4demod: all ok\n");
    return fails != 0;
}
