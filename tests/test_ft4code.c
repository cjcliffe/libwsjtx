/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/jt77code.h>
#include "ft4code_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft4code_t *fc = wsjtx_ft4code_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL);
    if (jc == NULL || fc == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft4code_free(fc);
        return 1;
    }
    for (v = 0; v < ft4code_nvec; v++) {
        const ft4code_vec_t *w = &ft4code_vec[v];
        char c77[77];
        char tag[96];
        int tones[103];
        int codeword[174];
        int message77[77];
        int i, ok = 1;
        int i3 = -1, n3 = -1;

        wsjtx_jt77code_pack77(jc, w->msg, &i3, &n3, c77);
        wsjtx_ft4code_encode(fc, c77, tones, codeword);
        for (i = 0; i < 174; i++) {
            if (codeword[i] != w->codeword[i])
                ok = 0;
        }
        for (i = 0; i < 103; i++) {
            if (tones[i] != w->tones[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "case %d %s", v, w->msg);
        check(tag, ok);
        for (i = 0; i < 77; i++)
            message77[i] = c77[i] == '1';
        wsjtx_ft4code_encode_bits(fc, message77, tones);
        ok = 1;
        for (i = 0; i < 103; i++) {
            if (tones[i] != w->tones[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "bits %d", v);
        check(tag, ok);
    }
    /* Nullable codeword output. */
    {
        char c77[77];
        int tones[103];
        int i3 = -1, n3 = -1;
        int ok = 1, i;

        wsjtx_jt77code_pack77(jc, ft4code_vec[7].msg, &i3, &n3,
            c77);
        wsjtx_ft4code_encode(fc, c77, tones, NULL);
        for (i = 0; i < 103; i++) {
            if (tones[i] != ft4code_vec[7].tones[i])
                ok = 0;
        }
        check("null codeword", ok);
    }
    wsjtx_jt77code_free(jc);
    wsjtx_ft4code_free(fc);
    if (fails == 0)
        printf("ft4code: all ok\n");
    return fails != 0;
}
