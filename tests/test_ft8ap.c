/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft8ap.h>
#include <wsjtx/jt77code.h>
#include "ft8ap_vectors.inc"

static int fails = 0;

static int want_val(char c)
{
    if (c == '+')
        return 1;
    if (c == '-')
        return -1;
    if (c == '9')
        return 99;
    return 0;
}

int main(void)
{
    int k, i;

    for (k = 0; k < ft8ap_ncases; k++) {
        wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
        char my[12], hi[12];
        int apsym[58], aph10[10];
        size_t ml = strlen(ft8ap_cases[k].mycall);
        size_t hl = strlen(ft8ap_cases[k].hiscall);

        memset(my, ' ', sizeof(my));
        memcpy(my, ft8ap_cases[k].mycall, ml);
        memset(hi, ' ', sizeof(hi));
        memcpy(hi, ft8ap_cases[k].hiscall, hl);
        wsjtx_ft8ap_encode(jc, my, hi, ft8ap_cases[k].ncontest,
            apsym, aph10);
        for (i = 0; i < 58; i++) {
            if (apsym[i] != want_val(ft8ap_cases[k].apsym[i])) {
                printf("FAIL ap[%d] sym[%d] got %d want %c\n", k,
                    i, apsym[i], ft8ap_cases[k].apsym[i]);
                fails++;
            }
        }
        for (i = 0; i < 10; i++) {
            if (aph10[i] != want_val(ft8ap_cases[k].aph10[i])) {
                printf("FAIL ap[%d] h10[%d] got %d want %c\n", k,
                    i, aph10[i], ft8ap_cases[k].aph10[i]);
                fails++;
            }
        }
        wsjtx_jt77code_free(jc);
    }
    if (fails == 0)
        printf("ft8ap: all ok\n");
    return fails != 0;
}
