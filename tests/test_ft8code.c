/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/jt77code.h>
#include "ft8code_vectors.inc"
#include "ft8code_nocrc.inc"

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
    wsjtx_ft8code_t *fc = wsjtx_ft8code_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL);
    if (jc == NULL || fc == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft8code_free(fc);
        return 1;
    }
    for (v = 0; v < ft8code_nvec; v++) {
        const ft8code_vec_t *w = &ft8code_vec[v];
        char c77[77];
        char tag[96];
        int tones[79];
        int codeword[174];
        int message91[91];
        int flip[3] = { 0, 45, 90 };
        int crc, i, ok = 1;
        int i3 = -1, n3 = -1;

        wsjtx_jt77code_pack77(jc, w->msg, &i3, &n3, c77);
        wsjtx_ft8code_encode(fc, c77, tones, codeword);
        for (i = 0; i < 174; i++) {
            if (codeword[i] != w->codeword[i])
                ok = 0;
        }
        for (i = 0; i < 79; i++) {
            if (tones[i] != w->tones[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "case %d %s", v, w->msg);
        check(tag, ok);
        crc = 0;
        for (i = 0; i < 14; i++)
            crc |= w->codeword[77 + i] << (13 - i);
        snprintf(tag, sizeof(tag), "crc %d", v);
        check(tag, wsjtx_ft8code_crc14(fc, c77) == crc);
        for (i = 0; i < 91; i++)
            message91[i] = codeword[i];
        snprintf(tag, sizeof(tag), "check %d", v);
        check(tag, wsjtx_ft8code_check(fc, message91) != 0);
        for (i = 0; i < 3; i++) {
            message91[flip[i]] ^= 1;
            snprintf(tag, sizeof(tag), "flip %d/%d", v,
                flip[i]);
            check(tag,
                wsjtx_ft8code_check(fc, message91) == 0);
            message91[flip[i]] ^= 1;
        }
    }
    for (v = 0; v < ft8code_nnocrc; v++) {
        const ft8code_nocrc_t *w = &ft8code_nocrc[v];
        int message91[91];
        int codeword[174];
        char tag[64];
        int i, ok = 1;

        for (i = 0; i < 91; i++)
            message91[i] = w->msg91[i] == '1';
        wsjtx_ft8code_encode_nocrc(fc, message91, codeword);
        for (i = 0; i < 174; i++) {
            if (codeword[i] != w->codeword[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "nocrc %d", v);
        check(tag, ok);
    }
    /* Nullable codeword output. */
    {
        char c77[77];
        int tones[79];
        int i3 = -1, n3 = -1;
        int ok = 1, i;

        wsjtx_jt77code_pack77(jc, ft8code_vec[7].msg, &i3, &n3,
            c77);
        wsjtx_ft8code_encode(fc, c77, tones, NULL);
        for (i = 0; i < 79; i++) {
            if (tones[i] != ft8code_vec[7].tones[i])
                ok = 0;
        }
        check("null codeword", ok);
    }
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(fc);
    if (fails == 0)
        printf("ft8code: all ok\n");
    return fails != 0;
}
