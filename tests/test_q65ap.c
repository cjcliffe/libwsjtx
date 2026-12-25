/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <wsjtx/q65ap.h>
#include "q65ap_vectors.inc"
#include "q65list_vectors.inc"
#include "q65list2_vectors.inc"

static int fails = 0;

static void check(int k, const char *what, int i, int got, int want)
{
    if (got != want) {
        printf("FAIL ap[%d] %s[%d] got %d want %d\n", k, what, i,
            got, want);
        fails++;
    }
}

int main(void)
{
    int k, i;

    for (k = 0; k < q65ap_ncases; k++) {
        int apsym0[WSJTX_Q65AP_NAPSYM];
        int aph10[10];
        int apmask[WSJTX_Q65AP_NPACK];
        int apsymbols[WSJTX_Q65AP_NPACK];
        int iaptype;

        for (i = 0; i < WSJTX_Q65AP_NAPSYM; i++)
            apsym0[i] = q65ap_cases[k].apsym0[i] - '0';
        for (i = 0; i < 10; i++)
            aph10[i] = q65ap_cases[k].aph10[i];
        iaptype = wsjtx_q65ap_masks(q65ap_cases[k].progress,
            q65ap_cases[k].ipass, q65ap_cases[k].ncontest,
            q65ap_cases[k].lapcqonly, apsym0, aph10, apmask,
            apsymbols);
        if (iaptype != q65ap_cases[k].iaptype) {
            printf("FAIL ap[%d] iaptype got %d want %d\n", k,
                iaptype, q65ap_cases[k].iaptype);
            fails++;
        }
        for (i = 0; i < WSJTX_Q65AP_NPACK; i++) {
            check(k, "mask", i, apmask[i],
                q65ap_cases[k].apmask[i]);
            check(k, "sym", i, apsymbols[i],
                q65ap_cases[k].apsymbols[i]);
        }
    }
    for (k = 0; k < q65list_ncases; k++) {
        wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
        wsjtx_q65code_t *qc = wsjtx_q65code_alloc();
        int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN];
        int ncw, e, s;

        ncw = wsjtx_q65ap_set_list(jc, qc, q65list_cases[k].mycall,
            q65list_cases[k].hiscall, q65list_cases[k].hisgrid,
            codewords);
        if (ncw != q65list_cases[k].ncw) {
            printf("FAIL list[%d] ncw got %d want %d\n", k, ncw,
                q65list_cases[k].ncw);
            fails++;
        }
        for (e = 0; e < q65list_cases[k].ncw; e++) {
            for (s = 0; s < WSJTX_Q65AP_CWLEN; s++) {
                if (codewords[e][s] !=
                    q65list_cases[k].codewords[e][s]) {
                    printf("FAIL list[%d] cw[%d][%d] got %d "
                        "want %d\n", k, e, s, codewords[e][s],
                        q65list_cases[k].codewords[e][s]);
                    fails++;
                }
            }
        }
        wsjtx_jt77code_free(jc);
        wsjtx_q65code_free(qc);
    }
    for (k = 0; k < q65list2_ncases; k++) {
        wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
        wsjtx_q65code_t *qc = wsjtx_q65code_alloc();
        wsjtx_q65ap_caller_t
            callers[WSJTX_Q65AP_MAXCALLERS];
        int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN];
        int ncw, e, s;

        for (e = 0; e < q65list2_cases[k].ncallers; e++) {
            snprintf(callers[e].call,
                sizeof(callers[e].call), "%s",
                q65list2_cases[k].calls[e]);
            snprintf(callers[e].grid,
                sizeof(callers[e].grid), "%s",
                q65list2_cases[k].grids[e]);
            callers[e].nsec = 0;
            callers[e].nfreq = 0;
        }
        ncw = wsjtx_q65ap_set_list2(jc, qc,
            q65list2_cases[k].mycall,
            q65list2_cases[k].hiscall,
            q65list2_cases[k].hisgrid, callers,
            q65list2_cases[k].ncallers, codewords);
        if (ncw != q65list2_cases[k].ncw) {
            printf("FAIL list2[%d] ncw got %d want %d\n", k,
                ncw, q65list2_cases[k].ncw);
            fails++;
        }
        for (e = 0; e < q65list2_cases[k].ncw; e++) {
            for (s = 0; s < WSJTX_Q65AP_CWLEN; s++) {
                if (codewords[e][s] !=
                    q65list2_cases[k].codewords[e][s]) {
                    printf("FAIL list2[%d] cw[%d][%d] got %d "
                        "want %d\n", k, e, s, codewords[e][s],
                        q65list2_cases[k].codewords[e][s]);
                    fails++;
                }
            }
        }
        wsjtx_jt77code_free(jc);
        wsjtx_q65code_free(qc);
    }
    if (fails == 0)
        printf("q65ap: all ok\n");
    return fails != 0;
}
