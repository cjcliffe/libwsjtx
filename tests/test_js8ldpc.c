/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <wsjtx/js8ldpc.h>
#include "js8ldpc_vectors.inc"

/* dmin accumulates up to 174 reliability terms; allow
 * libm-level drift in the sum. */
#define DMIN_ABS 1e-2f
#define DMIN_REL 1e-4f

static int fails = 0;

int main(void)
{
    int c, d, i;

    for (c = 0; c < JS8LDPC_NCASE; c++) {
        int decoded[87], cw[174];
        int nhard = 99;
        int iter;

        iter = wsjtx_js8ldpc_bp(js8ldpc_llr[c], 30, decoded,
            cw, &nhard);
        if (nhard != js8ldpc_bp_nhard[c] ||
            iter != js8ldpc_bp_iter[c]) {
            printf("FAIL bp-case%d got %d/%d want %d/%d\n",
                c, nhard, iter, js8ldpc_bp_nhard[c],
                js8ldpc_bp_iter[c]);
            fails++;
        }
        for (i = 0; i < 87; i++) {
            if (decoded[i] != js8ldpc_bp_dec[c][i]) {
                printf("FAIL bp-dec%d.%d got %d want %d\n",
                    c, i, decoded[i], js8ldpc_bp_dec[c][i]);
                fails++;
                break;
            }
        }
        for (i = 0; i < 174; i++) {
            if (cw[i] != js8ldpc_bp_cw[c][i]) {
                printf("FAIL bp-cw%d.%d got %d want %d\n",
                    c, i, cw[i], js8ldpc_bp_cw[c][i]);
                fails++;
                break;
            }
        }
        for (d = 0; d < JS8LDPC_NDEEP; d++) {
            float dmin = 0.0f;
            int onhard;

            onhard = wsjtx_js8ldpc_osd(js8ldpc_llr[c], d,
                decoded, cw, &dmin);
            if (onhard != js8ldpc_osd_nhard[c][d]) {
                printf("FAIL osd-nhard%d.%d got %d want %d\n",
                    c, d, onhard, js8ldpc_osd_nhard[c][d]);
                fails++;
            }
            {
                float want = js8ldpc_osd_dmin[c][d];
                float diff = fabsf(dmin - want);
                float tol = DMIN_ABS +
                    DMIN_REL * fabsf(want);

                if (diff > tol) {
                    printf("FAIL osd-dmin%d.%d got %.9g want %.9g\n",
                        c, d, dmin, want);
                    fails++;
                }
            }
            for (i = 0; i < 87; i++) {
                if (decoded[i] != js8ldpc_osd_dec[c][d][i]) {
                    printf("FAIL osd-dec%d.%d.%d got %d want %d\n",
                        c, d, i, decoded[i],
                        js8ldpc_osd_dec[c][d][i]);
                    fails++;
                    break;
                }
            }
            for (i = 0; i < 174; i++) {
                if (cw[i] != js8ldpc_osd_cw[c][d][i]) {
                    printf("FAIL osd-cw%d.%d.%d got %d want %d\n",
                        c, d, i, cw[i],
                        js8ldpc_osd_cw[c][d][i]);
                    fails++;
                    break;
                }
            }
        }
    }

    if (fails == 0)
        printf("js8ldpc: all ok\n");
    return fails != 0;
}
