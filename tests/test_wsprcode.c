/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>
#include "wsprcode_vectors.inc"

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
    static char hashtab[32768 * 13];
    static char loctab[32768 * 5];
    static char hashtab2[32768 * 13];
    static char loctab2[32768 * 5];
    int v;

    for (v = 0; v < wsprpack_nvec; v++) {
        const wsprpack_vec_t *w = &wsprpack_vec[v];
        int8_t data[11];
        uint8_t bits[162];
        uint8_t back[162];
        int tones[162];
        char tag[64];
        int type, i, ok;

        memset(data, 0xA5, sizeof(data));
        type = wsjtx_wsprcode_pack(w->msg, data);
        snprintf(tag, sizeof(tag), "pack %s", w->tag);
        ok = (type == w->type);
        for (i = 0; i < 11; i++)
            ok &= (data[i] == w->data[i]);
        check(tag, ok);
        memset(tones, 0xA5, sizeof(tones));
        type = wsjtx_wsprcode_channel_symbols(w->msg,
            tones);
        snprintf(tag, sizeof(tag), "tones %s", w->tag);
        ok = (type == w->type);
        for (i = 0; i < 162; i++)
            ok &= (tones[i] == w->tones[i]);
        check(tag, ok);
        wsjtx_wsprcode_encode(data, bits);
        memcpy(back, bits, sizeof(back));
        wsjtx_wsprcode_interleave(back);
        wsjtx_wsprcode_deinterleave(back);
        snprintf(tag, sizeof(tag), "roundtrip %s", w->tag);
        check(tag, memcmp(back, bits, 162) == 0);
    }
    for (v = 0; v < wsprreject_nvec; v++) {
        int8_t data[11];
        int tones[162];
        char tag[96];
        int i;

        memset(data, 0xA5, sizeof(data));
        for (i = 0; i < 162; i++)
            tones[i] = 0x5A5A5A5A;
        snprintf(tag, sizeof(tag), "reject %d", v);
        check(tag,
            wsjtx_wsprcode_pack(wsprreject_vec[v], data) ==
            0 && wsjtx_wsprcode_channel_symbols(
            wsprreject_vec[v], tones) == 0 &&
            tones[0] == 0x5A5A5A5A &&
            tones[161] == 0x5A5A5A5A);
    }
    {
        int8_t a[11], b[11];

        check("null", wsjtx_wsprcode_pack(NULL, a) == 0);
        check("truncate",
            wsjtx_wsprcode_pack(
            "K1ABC FN42 33 EXTRA PADDING HERE", a) == 1 &&
            wsjtx_wsprcode_pack("K1ABC FN42 33", b) == 1 &&
            memcmp(a, b, 11) == 0);
    }
    for (v = 0; v < wsprnhash_nvec; v++) {
        const wsprnhash_vec_t *w = &wsprnhash_vec[v];
        char tag[64];

        snprintf(tag, sizeof(tag), "nhash %s", w->call);
        check(tag,
            wsjtx_wsprcode_nhash(w->call) == w->hash);
    }

    for (v = 0; v < wsprunpk_nvec; v++) {
        const wsprunpk_vec_t *w = &wsprunpk_vec[v];
        char msg[23];
        char call[13];
        char tag[64];
        int32_t n1 = 0, n2 = 0;
        int i, ok, good;

        wsjtx_wsprcode_unpack50(w->data, &n1, &n2);
        snprintf(tag, sizeof(tag), "split %s", w->tag);
        check(tag, n1 == w->n1 && n2 == w->n2);
        memset(hashtab, 0, sizeof(hashtab));
        memset(loctab, 0, sizeof(loctab));
        for (i = 0; i < w->nseed; i++) {
            snprintf(hashtab + w->seedidx[i] * 13, 13, "%s",
                w->seedcall[i]);
            snprintf(loctab + w->seedidx[i] * 5, 5, "%s",
                w->seedgrid[i]);
        }
        memcpy(hashtab2, hashtab, sizeof(hashtab));
        memcpy(loctab2, loctab, sizeof(loctab));
        memset(msg, 0xA5, sizeof(msg));
        memset(call, 0xA5, sizeof(call));
        good = wsjtx_wsprcode_unpack(w->data, hashtab,
            loctab, msg, call);
        snprintf(tag, sizeof(tag), "unpack %s", w->tag);
        ok = ((good != 0) == (w->noprint == 0));
        if (w->noprint == 0) {
            ok &= (strcmp(msg, w->msg) == 0 &&
                strcmp(call, w->call) == 0);
        }
        check(tag, ok);
        if (w->noprint == 0 && w->ntype >= 0) {
            uint32_t h = wsjtx_wsprcode_nhash(call);
            int nu = w->ntype % 10;

            snprintf(tag, sizeof(tag), "save %s", w->tag);
            ok = (strcmp(hashtab + h * 13, call) == 0);
            if (nu == 0 || nu == 3 || nu == 7) {
                const char *grid = w->msg + strlen(call) +
                    1;

                ok &= (strncmp(loctab + h * 5, grid, 4) ==
                    0 && loctab[h * 5 + 4] == '\0');
            } else {
                ok &= (memcmp(loctab, loctab2,
                    sizeof(loctab)) == 0);
            }
            check(tag, ok);
        } else {
            snprintf(tag, sizeof(tag), "nosave %s", w->tag);
            check(tag,
                memcmp(hashtab, hashtab2,
                sizeof(hashtab)) == 0 &&
                memcmp(loctab, loctab2, sizeof(loctab)) ==
                0);
        }
    }
    if (fails == 0)
        printf("wsprcode: all ok\n");
    return fails != 0;
}
