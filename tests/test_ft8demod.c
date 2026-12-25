/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8demod.h>
#include <wsjtx/jt77code.h>
#include "synth.h"
#include "ft8demod_vectors.inc"

/* The oracle computes spectra with FFTW while the port uses
 * kissfft. The two agree bit-exactly on coherent sums but differ
 * where long sums cancel; decode outcomes are unaffected.
 * Measured worst noise-peak LLR dev across the battery is
 * 1.44e-3 on MSVC, 6e-6 on GCC. */
#define TOL_LLR 5e-3f
#define TOL_DMIN 1e-2f
#define TOL_XSNR 1e-3f
#define TOL_SNR 1e-4f

static int fails = 0;
static float dev_llr = 0.0f;
static float dev_dmin = 0.0f;
static float dev_xsnr = 0.0f;
static float dev_snr = 0.0f;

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

/* Render stimulus samples shared by the oracle wavs. */
static void render_stim(wsjtx_jt77code_t *jc, wsjtx_ft8code_t *fc,
    const ft8demod_stim_t *s, int16_t *pcm)
{
    if (s->kind == 2) {
        memset(pcm, 0, 180000 * sizeof(*pcm));
    } else if (s->kind == 1) {
        wsjtx_synth_noisen(s->seed, pcm, 180000);
    } else {
        char c77[77];
        int tones[79];
        int i3 = -1, n3 = -1;

        wsjtx_jt77code_pack77(jc, s->msg, &i3, &n3, c77);
        wsjtx_ft8code_encode(fc, c77, tones, NULL);
        wsjtx_synth_ft8(tones, s->f0, s->snrdb, s->xdt, s->seed,
            pcm);
    }
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *fc = wsjtx_ft8code_alloc();
    static int16_t pcm[11][180000];
    static float dd0[11][180000];
    int v, i;

    check("alloc", jc != NULL && fc != NULL);
    if (jc == NULL || fc == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft8code_free(fc);
        return 1;
    }
    if (ft8demod_nstim > 11) {
        printf("FAIL stim-count\n");
        return 1;
    }
    for (v = 0; v < ft8demod_nstim; v++) {
        render_stim(jc, fc, &ft8demod_stim[v], pcm[v]);
        for (i = 0; i < 180000; i++)
            dd0[v][i] = (float)pcm[v][i];
    }
    for (v = 0; v < ft8demod_nvec; v++) {
        const ft8demod_vec_t *w = &ft8demod_vec[v];
        wsjtx_ft8demod_t *fd = wsjtx_ft8demod_alloc();
        float f1 = w->f1g;
        float xdt = w->xdtg;
        int nhard = -7;
        float dmin = -125.0f;
        int nbadcrc = -7;
        int ipass = -7;
        int iaptype = -7;
        char msg37[37];
        float xsnr = -125.0f;
        int itone[79];
        char tag[64];
        int ok;

        if (!fd) {
            snprintf(tag, sizeof(tag), "alloc %d", v);
            check(tag, 0);
            continue;
        }
        memset(msg37, 0x5a, sizeof(msg37));
        for (i = 0; i < 79; i++)
            itone[i] = -7;
        wsjtx_ft8demod_decode(fd, dd0[w->stim], 1, w->nqso,
            w->nfqso, w->nftx, w->ndepth, w->nzh, w->lapon,
            w->lapcq, w->napwid, 0, w->nagain, w->ncontest,
            w->mycall, w->hiscall, &f1, &xdt, w->xbase,
            w->apsym, w->aph10, &nhard, &dmin, &nbadcrc,
            &ipass, &iaptype, msg37, &xsnr, itone);
        snprintf(tag, sizeof(tag), "ibest %d", v);
        check(tag, wsjtx_ft8demod_ibest(fd) == w->ibest);
        snprintf(tag, sizeof(tag), "delf %d", v);
        check(tag, wsjtx_ft8demod_delfbest(fd) == w->delf);
        snprintf(tag, sizeof(tag), "f1 %d", v);
        check(tag, f1 == w->f1r);
        snprintf(tag, sizeof(tag), "xdt %d", v);
        if (fdev(xdt, w->xdtr) > 1e-6f) {
            printf("  xdt got=%.9g want=%.9g\n", xdt, w->xdtr);
            check(tag, 0);
        } else {
            check(tag, 1);
        }
        snprintf(tag, sizeof(tag), "syncq %d", v);
        check(tag, wsjtx_ft8demod_is1(fd) == w->is1 &&
            wsjtx_ft8demod_is2(fd) == w->is2 &&
            wsjtx_ft8demod_is3(fd) == w->is3 &&
            wsjtx_ft8demod_nsync(fd) == w->nsync);
        snprintf(tag, sizeof(tag), "npasses %d", v);
        check(tag, wsjtx_ft8demod_npasses(fd) == w->npasses);
        if (w->has_front) {
            const float *ll[4];

            ll[0] = wsjtx_ft8demod_llra(fd);
            ll[1] = wsjtx_ft8demod_llrb(fd);
            ll[2] = wsjtx_ft8demod_llrc(fd);
            ll[3] = wsjtx_ft8demod_llrd(fd);
            ok = 1;
            {
                float worst = 0.0f;
                int wi = -1, ws = -1;

                for (i = 0; i < 174; i++) {
                    int s;

                    for (s = 0; s < 4; s++) {
                        const float *want = s == 0 ? w->llra :
                            s == 1 ? w->llrb :
                            s == 2 ? w->llrc : w->llrd;
                        float d = fdev(ll[s][i], want[i]);

                        if (d > worst) {
                            worst = d;
                            wi = i;
                            ws = s;
                        }
                    }
                }
                if (worst > TOL_LLR) {
                    const float *want = ws == 0 ? w->llra :
                        ws == 1 ? w->llrb :
                        ws == 2 ? w->llrc : w->llrd;

                    printf("  llr worst: set=%d i=%d got=%.9g want=%.9g\n",
                        ws, wi, ll[ws][wi], want[wi]);
                }
            }
            for (i = 0; i < 174; i++) {
                float d;

                d = fdev(ll[0][i], w->llra[i]);
                if (d > dev_llr)
                    dev_llr = d;
                if (d > TOL_LLR)
                    ok = 0;
                d = fdev(ll[1][i], w->llrb[i]);
                if (d > dev_llr)
                    dev_llr = d;
                if (d > TOL_LLR)
                    ok = 0;
                d = fdev(ll[2][i], w->llrc[i]);
                if (d > dev_llr)
                    dev_llr = d;
                if (d > TOL_LLR)
                    ok = 0;
                d = fdev(ll[3][i], w->llrd[i]);
                if (d > dev_llr)
                    dev_llr = d;
                if (d > TOL_LLR)
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "llr %d", v);
            check(tag, ok);
        }
        {
            int nh = 0;

            for (i = 0; i < 8; i++) {
                if (w->pass[i].executed || w->pass[i].skipreason)
                    nh++;
            }
            snprintf(tag, sizeof(tag), "nhist %d", v);
            check(tag, wsjtx_ft8demod_nhist(fd) == nh);
            ok = 1;
            for (i = 0; i < nh; i++) {
                const wsjtx_ft8demod_pass_t *h =
                    wsjtx_ft8demod_hist(fd, i);
                const ft8demod_pass_t *p = NULL;
                int k, n = 0, fk = -1;

                for (k = 0; k < 8; k++) {
                    if (w->pass[k].executed ||
                        w->pass[k].skipreason) {
                        if (n == i) {
                            p = &w->pass[k];
                            fk = k;
                        }
                        n++;
                    }
                }
                if (!h || !p || h->ipass != fk + 1 ||
                    h->executed != p->executed ||
                    h->iaptype != p->iaptype ||
                    h->skipreason != p->skipreason ||
                    h->rej != p->rej)
                    ok = 0;
                if (h && p && h->executed) {
                    float d;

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
                        int m;

                        for (m = 0; m < 174; m++) {
                            if (h->apmask[m] !=
                                (p->apm[m] - '0'))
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
        }
        snprintf(tag, sizeof(tag), "nhard %d", v);
        check(tag, nhard == w->nhard);
        snprintf(tag, sizeof(tag), "nbadcrc %d", v);
        check(tag, nbadcrc == w->nbadcrc);
        {
            float d = fdev(dmin, w->dmino);

            if (w->has_front) {
                if (d > dev_dmin)
                    dev_dmin = d;
                snprintf(tag, sizeof(tag), "dmino %d", v);
                check(tag, d <= TOL_DMIN);
            }
        }
        if (w->has_front) {
            snprintf(tag, sizeof(tag), "ipass %d", v);
            check(tag, ipass == w->ipasso);
            snprintf(tag, sizeof(tag), "iaptype %d", v);
            check(tag, iaptype == w->iapo);
        } else {
            snprintf(tag, sizeof(tag), "ipass-bail %d", v);
            check(tag, ipass == -7);
            snprintf(tag, sizeof(tag), "iaptype-bail %d", v);
            check(tag, iaptype == -7);
        }
        if (w->has_msg) {
            snprintf(tag, sizeof(tag), "msg %d", v);
            check(tag, memcmp(msg37, w->msg, 37) == 0);
        } else {
            ok = 1;
            for (i = 0; i < 37; i++) {
                if (msg37[i] != 0x5a)
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "msg-bail %d", v);
            check(tag, ok);
        }
        if (w->has_snr) {
            float d = fdev(xsnr, w->xsnr);
            float xsig, xnoi, a, b;

            if (d > dev_xsnr)
                dev_xsnr = d;
            snprintf(tag, sizeof(tag), "xsnr %d", v);
            check(tag, d <= TOL_XSNR);
            ok = 1;
            for (i = 0; i < 79; i++) {
                if (itone[i] != w->itone[i])
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "itone %d", v);
            check(tag, ok);
            wsjtx_ft8demod_snr_detail(fd, &xsig, &xnoi, &a,
                &b);
            d = fdev(xsig, w->xsig);
            if (d > dev_snr)
                dev_snr = d;
            if (d > TOL_SNR)
                ok = 0;
            d = fdev(xnoi, w->xnoi);
            if (d > dev_snr)
                dev_snr = d;
            if (d > TOL_SNR)
                ok = 0;
            /* The oracle dumps the nagain-selected value in the
             * snr_a slot, so xa is pinned only when nagain set. */
            d = w->nagain ? fdev(a, w->snr_a) : 0.0f;
            if (d > dev_snr)
                dev_snr = d;
            if (d > TOL_SNR)
                ok = 0;
            d = fdev(b, w->snr_b);
            if (d > dev_snr)
                dev_snr = d;
            if (d > TOL_SNR)
                ok = 0;
            if (!ok) {
                printf("  snr got: xs=%.9g xn=%.9g a=%.9g b=%.9g\n",
                    xsig, xnoi, a, b);
                printf("  snr want: xs=%.9g xn=%.9g a=%.9g b=%.9g\n",
                    w->xsig, w->xnoi, w->snr_a, w->snr_b);
            }
            snprintf(tag, sizeof(tag), "snr %d", v);
            check(tag, ok);
        } else {
            snprintf(tag, sizeof(tag), "xsnr-skip %d", v);
            check(tag, xsnr == -125.0f);
            ok = 1;
            for (i = 0; i < 79; i++) {
                if (itone[i] != -7)
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "itone-skip %d", v);
            check(tag, ok);
        }
        wsjtx_ft8demod_free(fd);
    }
    {
        wsjtx_ft8demod_t *fd = wsjtx_ft8demod_alloc();
        float f1a, f1b, xdta, xdtb, dna, dnb, xsa, xsb;
        int nha, nhb, nba, nbb, ipa, ipb, iaa, iab;
        char ma[37], mb[37];
        int ta[79], tb[79];

        f1a = f1b = ft8demod_vec[0].f1g;
        xdta = xdtb = ft8demod_vec[0].xdtg;
        wsjtx_ft8demod_decode(fd, dd0[ft8demod_vec[0].stim], 1,
            0, 1000, 1000, 3, 50, 0, 0, 20, 0, 0, 0, "K1ABC",
            "W2XYZ", &f1a, &xdta, 1.0e7, ft8demod_vec[0].apsym,
            ft8demod_vec[0].aph10, &nha, &dna, &nba, &ipa,
            &iaa, ma, &xsa, ta);
        wsjtx_ft8demod_decode(fd, dd0[ft8demod_vec[0].stim], 0,
            0, 1000, 1000, 3, 50, 0, 0, 20, 0, 0, 0, "K1ABC",
            "W2XYZ", &f1b, &xdtb, 1.0e7, ft8demod_vec[0].apsym,
            ft8demod_vec[0].aph10, &nhb, &dnb, &nbb, &ipb,
            &iab, mb, &xsb, tb);
        check("newdat-reuse",
            f1a == f1b && xdta == xdtb && nha == nhb &&
            dna == dnb && nba == nbb && ipa == ipb &&
            iaa == iab && memcmp(ma, mb, 37) == 0 &&
            xsa == xsb && memcmp(ta, tb, sizeof(ta)) == 0);
        wsjtx_ft8demod_free(fd);
    }
    {
        static const int qso[4] = { -1, 0, 9, 5 };
        float f1q[4], xdtq[4], dnq[4], xsq[4];
        int nhq[4], nbq[4], ipq[4], iaq[4];
        char mq[4][37];
        int tq[4][79], k;

        for (k = 0; k < 4; k++) {
            wsjtx_ft8demod_t *fd = wsjtx_ft8demod_alloc();

            f1q[k] = ft8demod_vec[0].f1g;
            xdtq[k] = ft8demod_vec[0].xdtg;
            wsjtx_ft8demod_decode(fd, dd0[ft8demod_vec[0].stim],
                1, qso[k], 1000, 1000, 3, 50, 0, 0, 20, 0, 0,
                0, "K1ABC", "W2XYZ", &f1q[k], &xdtq[k], 1.0e7,
                ft8demod_vec[0].apsym, ft8demod_vec[0].aph10,
                &nhq[k], &dnq[k], &nbq[k], &ipq[k], &iaq[k],
                mq[k], &xsq[k], tq[k]);
            wsjtx_ft8demod_free(fd);
        }
        check("nqso-clamp-lo",
            f1q[0] == f1q[1] && xdtq[0] == xdtq[1] &&
            nhq[0] == nhq[1] && dnq[0] == dnq[1] &&
            nbq[0] == nbq[1] && ipq[0] == ipq[1] &&
            iaq[0] == iaq[1] && memcmp(mq[0], mq[1], 37) == 0 &&
            xsq[0] == xsq[1] &&
            memcmp(tq[0], tq[1], sizeof(tq[0])) == 0);
        check("nqso-clamp-hi",
            f1q[2] == f1q[3] && xdtq[2] == xdtq[3] &&
            nhq[2] == nhq[3] && dnq[2] == dnq[3] &&
            nbq[2] == nbq[3] && ipq[2] == ipq[3] &&
            iaq[2] == iaq[3] && memcmp(mq[2], mq[3], 37) == 0 &&
            xsq[2] == xsq[3] &&
            memcmp(tq[2], tq[3], sizeof(tq[2])) == 0);
    }
    printf("dev: llr=%.3g dmin=%.3g xsnr=%.3g snr=%.3g\n",
        dev_llr, dev_dmin, dev_xsnr, dev_snr);
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(fc);
    if (fails == 0)
        printf("ft8demod: all ok\n");
    return fails != 0;
}
