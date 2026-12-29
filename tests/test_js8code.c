/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/js8code.h>
#include "js8code_vectors.inc"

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
    wsjtx_js8code_t *fc = wsjtx_js8code_alloc();
    int v;

    check("alloc", fc != NULL);
    if (fc == NULL)
        return 1;
    for (v = 0; v < js8code_nvec; v++) {
        const js8code_vec_t *w = &js8code_vec[v];
        char tag[96];
        char umsg[13];
        int tones[79];
        int codeword[174];
        int msgbits[87];
        int cw2[174];
        int flip[87];
        int crc, i, ok = 1;

        wsjtx_js8code_encode(fc, w->msg, w->icos, w->i3bit,
            tones, codeword, msgbits);
        for (i = 0; i < 87; i++) {
            if (msgbits[i] != w->msgbits[i])
                ok = 0;
        }
        for (i = 0; i < 174; i++) {
            if (codeword[i] != w->codeword[i])
                ok = 0;
        }
        for (i = 0; i < 79; i++) {
            if (tones[i] != w->tones[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "case %d %s/%d/%d", v, w->msg,
            w->i3bit, w->icos);
        check(tag, ok);
        crc = 0;
        for (i = 0; i < 12; i++)
            crc |= w->msgbits[75 + i] << (11 - i);
        snprintf(tag, sizeof(tag), "crc %d", v);
        check(tag,
            wsjtx_js8code_crc12(fc, w->msg, w->i3bit) == crc);
        wsjtx_js8code_encode_nocrc(fc, msgbits, cw2);
        ok = 1;
        for (i = 0; i < 174; i++) {
            if (cw2[i] != w->codeword[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "nocrc %d", v);
        check(tag, ok);
        snprintf(tag, sizeof(tag), "check %d", v);
        check(tag, wsjtx_js8code_check(fc, msgbits) != 0);
        for (i = 0; i < 87; i++)
            flip[i] = msgbits[i];
        flip[(v * 37 + 11) % 87] ^= 1;
        snprintf(tag, sizeof(tag), "flip %d", v);
        check(tag, wsjtx_js8code_check(fc, flip) == 0);
        memset(umsg, 'X', sizeof(umsg));
        snprintf(tag, sizeof(tag), "unpack %d", v);
        check(tag,
            wsjtx_js8code_unpack(fc, msgbits, umsg) != 0 &&
            memcmp(umsg, w->msg, 12) == 0 && umsg[12] == '\0');
        memset(umsg, 'X', sizeof(umsg));
        umsg[12] = '\0';
        snprintf(tag, sizeof(tag), "unpackflip %d", v);
        check(tag,
            wsjtx_js8code_unpack(fc, flip, umsg) == 0 &&
            umsg[0] == 'X');
    }
    for (v = 0; v < js8code_nunpack; v++) {
        const js8code_unpack_t *w = &js8code_unpack[v];
        char tag[96];
        char umsg[13];
        int dec[87];
        int i, want = w->flag == 1;

        for (i = 0; i < 87; i++)
            dec[i] = w->decoded[i];
        snprintf(tag, sizeof(tag), "uveccheck %d", v);
        check(tag,
            (wsjtx_js8code_check(fc, dec) != 0) == want);
        memset(umsg, 'X', sizeof(umsg));
        umsg[12] = '\0';
        snprintf(tag, sizeof(tag), "uvecunpack %d", v);
        if (want) {
            check(tag,
                wsjtx_js8code_unpack(fc, dec, umsg) != 0 &&
                memcmp(umsg, w->msg, 12) == 0);
        } else {
            check(tag,
                wsjtx_js8code_unpack(fc, dec, umsg) == 0 &&
                umsg[0] == 'X');
        }
    }
    {
        static const struct {
            int nsubmode;
            char id;
            int costas;
            int nsps;
            int ntxdur;
        } subs[] = {
            { 0, 'A', 1, 1920, 15 },
            { 1, 'B', 2, 1200, 10 },
            { 2, 'C', 2, 600, 6 },
            { 4, 'E', 2, 3840, 28 },
            { 8, 'I', 2, 384, 4 },
        };
        static const int bad[] = { -1, 3, 5, 6, 7, 9, 16 };
        wsjtx_js8sub_t sub;
        char tag[64];
        unsigned i;

        for (i = 0; i < sizeof(subs) / sizeof(subs[0]); i++) {
            memset(&sub, 0, sizeof(sub));
            snprintf(tag, sizeof(tag), "submode %d",
                subs[i].nsubmode);
            check(tag,
                wsjtx_js8_submode(subs[i].nsubmode, &sub) != 0 &&
                sub.id == subs[i].id &&
                sub.costas == subs[i].costas &&
                sub.nsps == subs[i].nsps &&
                sub.ntxdur == subs[i].ntxdur);
        }
        for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            wsjtx_js8sub_t keep;

            memset(&sub, 0xA5, sizeof(sub));
            memset(&keep, 0xA5, sizeof(keep));
            snprintf(tag, sizeof(tag), "badsubmode %d", bad[i]);
            check(tag, wsjtx_js8_submode(bad[i], &sub) == 0 &&
                memcmp(&sub, &keep, sizeof(sub)) == 0);
        }
    }
    {
        /* Characters outside the 64-character wire alphabet
         * read as '0'; the oracle cannot encode them. */
        int t1[79], t2[79];

        wsjtx_js8code_encode(fc, "/?. [\\]^_`{|", 2, 3, t1,
            NULL, NULL);
        wsjtx_js8code_encode(fc, "000000000000", 2, 3, t2,
            NULL, NULL);
        check("wiremap", memcmp(t1, t2, sizeof(t1)) == 0);
    }
    wsjtx_js8code_free(fc);
    if (fails == 0)
        printf("PASS js8code %d+%d vectors\n", js8code_nvec,
            js8code_nunpack);
    return fails != 0;
}
