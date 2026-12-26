/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/jt77code.h>
#include "fst4code_vectors.inc"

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
    wsjtx_fst4code_t *fc = wsjtx_fst4code_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL);
    if (jc == NULL || fc == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_fst4code_free(fc);
        return 1;
    }
    for (v = 0; v < fst4code_nvec; v++) {
        const fst4code_vec_t *w = &fst4code_vec[v];
        char c77[77];
        char tag[96];
        int8_t msgbits[101];
        int tones[160];
        int tones2[160];
        int codeword[240];
        int flip[3] = { 0, 45, 90 };
        int iwspr = 0;
        int i3 = -1, n3 = -1;
        int nlen, i, ok = 1;

        if (w->with_hint) {
            i3 = 0;
            n3 = 6;
        }
        wsjtx_jt77code_pack77(jc, w->msg, &i3, &n3, c77);
        snprintf(tag, sizeof(tag), "pack %d %s", v, w->msg);
        check(tag, i3 == w->i3 && n3 == w->n3);
        wsjtx_fst4code_encode(fc, c77, i3, n3, tones, codeword,
            msgbits, &iwspr);
        if (iwspr != w->iwspr)
            ok = 0;
        nlen = (w->iwspr == 1) ? 74 : 101;
        for (i = 0; i < 101; i++) {
            int want = (i < nlen) ? w->msgbits[i] : 0;

            if (msgbits[i] != want)
                ok = 0;
        }
        for (i = 0; i < 240; i++) {
            if (codeword[i] != w->codeword[i])
                ok = 0;
        }
        for (i = 0; i < 160; i++) {
            if (tones[i] != w->tones[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "case %d %s", v, w->msg);
        check(tag, ok);
        snprintf(tag, sizeof(tag), "crc %d", v);
        check(tag, wsjtx_fst4code_crc24(msgbits, nlen) == 0);
        for (i = 0; i < 3; i++) {
            int at = flip[i] % nlen;

            msgbits[at] ^= 1;
            snprintf(tag, sizeof(tag), "flip %d/%d", v, at);
            check(tag, wsjtx_fst4code_crc24(msgbits, nlen) != 0);
            msgbits[at] ^= 1;
        }
        wsjtx_fst4code_tones(fc, msgbits, w->iwspr, tones2);
        ok = 1;
        for (i = 0; i < 160; i++) {
            if (tones2[i] != w->tones[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "tones %d", v);
        check(tag, ok);
    }
    wsjtx_jt77code_free(jc);
    wsjtx_fst4code_free(fc);
    if (fails == 0)
        printf("fst4code: all ok\n");
    return fails != 0;
}
