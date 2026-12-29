/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8demod.h>
#include "synth.h"
#include "js8demod_vectors.inc"

/* The oracle renders through four2a while the port uses
 * kissfft; float metrics carry measured tolerances
 * while discrete outcomes stay exact. */
#define DMIN_ABS 1e-2f
#define DMIN_REL 1e-3f
#define XSNR_ABS 5e-2f
#define XSNR_REL 1e-3f
#define DD_ABS 1000.0
#define DD_REL 1e-6

static int fails = 0;

int main(void)
{
    wsjtx_js8demod_t *demod = wsjtx_js8demod_alloc();
    wsjtx_js8code_t *code = wsjtx_js8code_alloc();
    int16_t *raw = NULL;
    float *dd = NULL;
    int cap = 0;
    int c, i;

    for (c = 0; c < js8demod_nvec; c++) {
        const js8demod_vec_t *v = &js8demod_vec[c];
        int nmax;
        float f1, xdt, dmin, xsnr;
        int iaptype, nhard, nbadcrc, ipass;
        char msg37[37];
        int itone[79];
        double ddsum;
        int subsetup;

        subsetup = wsjtx_js8demod_setup(demod,
            v->nsubmode);
        if (!subsetup) {
            printf("FAIL setup-%s\n", v->name);
            fails++;
            continue;
        }
        nmax = wsjtx_js8demod_nmax(demod);
        if (nmax > cap) {
            free(raw);
            free(dd);
            raw = malloc((size_t)nmax * sizeof(*raw));
            dd = malloc((size_t)nmax * sizeof(*dd));
            if (!raw || !dd) {
                printf("FAIL alloc-%s\n", v->name);
                fails++;
                break;
            }
            cap = nmax;
        }
        if (v->kind == 0) {
            wsjtx_synth_js8(v->it1, v->nsubmode, v->f0,
                v->snrdb, v->xdt0, (uint32_t)v->seed, raw,
                nmax);
        } else if (v->kind == 1) {
            wsjtx_synth_js8mix(v->it1, v->nsubmode, v->f0,
                v->snrdb, v->it2, v->f0b, v->snrdbb,
                (uint32_t)v->seed, raw, nmax);
        } else {
            wsjtx_synth_noisen((uint32_t)v->seed, raw,
                nmax);
        }
        double ddsum0 = 0.0;

        for (i = 0; i < nmax; i++)
            dd[i] = (float)raw[i];
        for (i = 0; i < nmax; i++)
            ddsum0 += dd[i];

        f1 = v->f1seed;
        xdt = v->xdtseed;
        iaptype = -99;
        nhard = -99;
        dmin = -99.0f;
        nbadcrc = -99;
        ipass = -99;
        memset(msg37, '?', sizeof(msg37));
        xsnr = -99.0f;
        for (i = 0; i < 79; i++)
            itone[i] = -1;
        wsjtx_js8demod_decode(demod, dd, 1, v->nfqso,
            v->ndepth, v->napwid, v->lsubtract, v->nagain,
            &iaptype, &f1, &xdt, v->xbase, &nhard, &dmin,
            &nbadcrc, &ipass, msg37, &xsnr, itone);

        if (f1 != v->f1 || xdt != v->xdt) {
            printf("FAIL refine-%s got %.9g/%.9g want %.9g/%.9g\n",
                v->name, f1, xdt, v->f1, v->xdt);
            fails++;
        }
        if (nhard != v->nhard || nbadcrc != v->nbadcrc ||
            ipass != v->ipass || iaptype != v->iaptype) {
            printf("FAIL outcome-%s got %d/%d/%d/%d want %d/%d/%d/%d\n",
                v->name, nhard, nbadcrc, ipass, iaptype,
                v->nhard, v->nbadcrc, v->ipass,
                v->iaptype);
            fails++;
        }
        {
            float diff = fabsf(dmin - v->dmin);
            float tol = DMIN_ABS + DMIN_REL *
                fabsf(v->dmin);

            if (diff > tol) {
                printf("FAIL dmin-%s got %.9g want %.9g\n",
                    v->name, dmin, v->dmin);
                fails++;
            }
        }
        if (memcmp(msg37, v->msg37, 37) != 0) {
            printf("FAIL msg-%s got %.37s want %.37s\n",
                v->name, msg37, v->msg37);
            fails++;
        }
        {
            float diff = fabsf(xsnr - v->xsnr);
            float tol = XSNR_ABS + XSNR_REL *
                fabsf(v->xsnr);

            if (diff > tol) {
                printf("FAIL xsnr-%s got %.9g want %.9g\n",
                    v->name, xsnr, v->xsnr);
                fails++;
            }
        }
        if (v->nbadcrc == 0) {
            int extone[79];
            char msg12[13];
            int i3bit = v->msg37[21] - '0';

            memcpy(msg12, v->msg37, 12);
            msg12[12] = '\0';
            wsjtx_js8code_encode(code, msg12, v->nsubmode ==
                0 ? 1 : 2, i3bit, extone, NULL, NULL);
            for (i = 0; i < 79; i++) {
                if (itone[i] != extone[i]) {
                    printf("FAIL itone-%s.%d got %d want %d\n",
                        v->name, i, itone[i], extone[i]);
                    fails++;
                    break;
                }
            }
        }
        ddsum = 0.0;
        for (i = 0; i < nmax; i++)
            ddsum += dd[i];
        if (!v->lsubtract && ddsum != ddsum0) {
            printf("FAIL ddtouch-%s got %.17g want %.17g\n",
                v->name, ddsum, ddsum0);
            fails++;
        }
        {
            double diff = fabs(ddsum - v->ddsum);
            double tol = DD_ABS + DD_REL * fabs(v->ddsum);

            if (diff > tol) {
                printf("FAIL ddsum-%s got %.17g want %.17g\n",
                    v->name, ddsum, v->ddsum);
                fails++;
            }
        }
        {
            int taps[8];

            taps[0] = 0;
            taps[1] = nmax / 7 - 1;
            taps[2] = 2 * nmax / 7 - 1;
            taps[3] = 3 * nmax / 7 - 1;
            taps[4] = 4 * nmax / 7 - 1;
            taps[5] = 5 * nmax / 7 - 1;
            taps[6] = 6 * nmax / 7 - 1;
            taps[7] = nmax - 1;
            for (i = 0; i < 8; i++) {
                float diff = fabsf(dd[taps[i]] -
                    v->ddtaps[i]);
                float tol = 1e-2f + 1e-5f *
                    fabsf(v->ddtaps[i]);

                if (diff > tol) {
                    printf("FAIL ddtap-%s.%d got %.9g want %.9g\n",
                        v->name, i, dd[taps[i]],
                        v->ddtaps[i]);
                    fails++;
                    break;
                }
            }
        }
    }

    free(raw);
    free(dd);
    wsjtx_js8demod_free(demod);
    wsjtx_js8code_free(code);
    if (fails == 0)
        printf("js8demod: all ok\n");
    return fails != 0;
}
