/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft4ap.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/jt77code.h>
#include "ft4ap_vectors.inc"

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

    for (k = 0; k < ft4ap_ncases; k++) {
        wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
        wsjtx_ft4code_t *fc = wsjtx_ft4code_alloc();
        char my[12], hi[12];
        int apbits[174], apmy[28], aphi[28];
        size_t ml = strlen(ft4ap_cases[k].mycall);
        size_t hl = strlen(ft4ap_cases[k].hiscall);

        memset(my, ' ', sizeof(my));
        memcpy(my, ft4ap_cases[k].mycall, ml);
        memset(hi, ' ', sizeof(hi));
        memcpy(hi, ft4ap_cases[k].hiscall, hl);
        wsjtx_ft4ap_encode(jc, fc, my, hi, apbits, apmy,
            aphi);
        for (i = 0; i < 174; i++) {
            if (apbits[i] != want_val(ft4ap_cases[k].apbits[i])) {
                printf("FAIL ap[%d] bits[%d] got %d want %c\n",
                    k, i, apbits[i], ft4ap_cases[k].apbits[i]);
                fails++;
            }
        }
        for (i = 0; i < 28; i++) {
            if (apmy[i] != want_val(ft4ap_cases[k].apmy[i])) {
                printf("FAIL ap[%d] my[%d] got %d want %c\n", k,
                    i, apmy[i], ft4ap_cases[k].apmy[i]);
                fails++;
            }
            if (aphi[i] != want_val(ft4ap_cases[k].aphi[i])) {
                printf("FAIL ap[%d] hi[%d] got %d want %c\n", k,
                    i, aphi[i], ft4ap_cases[k].aphi[i]);
                fails++;
            }
        }
        wsjtx_jt77code_free(jc);
        wsjtx_ft4code_free(fc);
    }
    if (fails == 0)
        printf("ft4ap: all ok\n");
    return fails != 0;
}
