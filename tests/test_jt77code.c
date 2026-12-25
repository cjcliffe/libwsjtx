/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include "jt77_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Run one message battery in order with a shared c77 buffer,
 * mirroring msgvec exactly (including the stale-c77 case). */
static void run_msgs(const char *name, const jt77_msg_t *rows, int n,
    const char *mycall, const char *dxcall, const char *dxbase,
    int nrx, int i3h, int n3h)
{
    wsjtx_jt77code_t *c = wsjtx_jt77code_alloc();
    char c77[77];
    char msg[37];
    char label[128];
    int k;

    if (mycall != NULL)
        wsjtx_jt77code_set_mycall(c, mycall);
    if (dxcall != NULL)
        wsjtx_jt77code_set_dxcall(c, dxcall);
    if (dxbase != NULL)
        wsjtx_jt77code_set_dxbase(c, dxbase);
    memset(c77, 0, sizeof(c77));
    for (k = 0; k < n; k++) {
        int i3 = i3h, n3 = n3h, ok;

        wsjtx_jt77code_pack77(c, rows[k].msg, &i3, &n3, c77);
        snprintf(label, sizeof(label), "%s[%d] pack type (%s)", name, k, rows[k].msg);
        check(label, i3 == rows[k].i3 && n3 == rows[k].n3);
        snprintf(label, sizeof(label), "%s[%d] pack bits", name, k);
        check(label, memcmp(c77, rows[k].c77, 77) == 0);
        ok = wsjtx_jt77code_unpack77(c, c77, nrx, msg);
        snprintf(label, sizeof(label), "%s[%d] unpack ok", name, k);
        check(label, ok == rows[k].unpk_ok);
        snprintf(label, sizeof(label), "%s[%d] unpack msg", name, k);
        check(label, memcmp(msg, rows[k].unpk, 37) == 0);
    }
    wsjtx_jt77code_free(c);
}

int main(void)
{
    run_msgs("b1", jt77_b1, jt77_nb1, NULL, NULL, NULL, 1, -1, -1);
    run_msgs("bsub1", jt77_bsub1, jt77_nbsub1, "K1ABC", "W9XYZ",
        NULL, 1, -1, -1);
    run_msgs("bsub0", jt77_bsub0, jt77_nbsub0, "K1ABC", "W9XYZ",
        NULL, 0, -1, -1);
    run_msgs("bhint", jt77_bhint, jt77_nbhint, NULL, NULL, NULL, 1,
        0, 6);
    run_msgs("bdx", jt77_bdx, jt77_nbdx, NULL, NULL, "KH1/KH7Z", 1,
        -1, -1);
    run_msgs("bempty", jt77_bempty, 1, NULL, NULL, NULL, 1, -1, -1);
    {
        wsjtx_jt77code_t *c = wsjtx_jt77code_alloc();
        char c13[13], ucall[13], label[128];
        int k;

        for (k = 0; k < jt77_nc28; k++) {
            int n28, ok;

            memset(c13, ' ', 13);
            memcpy(c13, jt77_c28[k].call,
                strlen(jt77_c28[k].call));
            n28 = wsjtx_jt77code_pack28(c, c13);
            snprintf(label, sizeof(label), "c28[%d] pack", k);
            check(label, n28 == jt77_c28[k].n28);
            ok = wsjtx_jt77code_unpack28(c, n28, ucall);
            snprintf(label, sizeof(label), "c28[%d] unpack ok", k);
            check(label, ok == jt77_c28[k].unpk_ok);
            snprintf(label, sizeof(label), "c28[%d] unpack call", k);
            check(label, memcmp(ucall, jt77_c28[k].ucall, 13) == 0);
        }
        wsjtx_jt77code_free(c);
        c = wsjtx_jt77code_alloc();
        for (k = 0; k < jt77_nc28edge; k++) {
            int n28, ok;

            memset(c13, ' ', 13);
            memcpy(c13, jt77_c28edge[k].call,
                strlen(jt77_c28edge[k].call));
            n28 = wsjtx_jt77code_pack28(c, c13);
            snprintf(label, sizeof(label), "c28edge[%d] pack", k);
            check(label, n28 == jt77_c28edge[k].n28);
            ok = wsjtx_jt77code_unpack28(c, n28, ucall);
            snprintf(label, sizeof(label), "c28edge[%d] unpack ok",
                k);
            check(label, ok == jt77_c28edge[k].unpk_ok);
            snprintf(label, sizeof(label), "c28edge[%d] unpack call",
                k);
            check(label,
                memcmp(ucall, jt77_c28edge[k].ucall, 13) == 0);
        }
        for (k = 0; k < jt77_nu28; k++) {
            int ok = wsjtx_jt77code_unpack28(c, jt77_u28[k].n28,
                ucall);

            snprintf(label, sizeof(label), "u28[%d] unpack ok", k);
            check(label, ok == jt77_u28[k].unpk_ok);
            snprintf(label, sizeof(label), "u28[%d] unpack call", k);
            check(label, memcmp(ucall, jt77_u28[k].ucall, 13) == 0);
        }
        wsjtx_jt77code_free(c);
        c = wsjtx_jt77code_alloc();
        for (k = 0; k < jt77_nraw; k++) {
            char msg[37];
            int ok = wsjtx_jt77code_unpack77(c, jt77_raw[k].c77,
                1, msg);

            snprintf(label, sizeof(label), "raw[%d] unpack ok", k);
            check(label, ok == jt77_raw[k].unpk_ok);
            snprintf(label, sizeof(label), "raw[%d] unpack msg",
                k);
            check(label, memcmp(msg, jt77_raw[k].unpk, 37) == 0);
        }
        wsjtx_jt77code_free(c);
    }
    {
        static const struct {
            const char *call;
            int std;
            int n10, n12, n22;
        } rows[] = {
            { "K1ABC", 1, 712, 2851, 2920267 },
            { "W2XYZ", 1, 562, 2248, 2302009 },
            { "KA1ABC", 1, 180, 723, 740896 },
            { "K1ABC/P", 0, 320, 1282, 1312907 },
            { "W9XYZ/MM", 0, 566, 2267, 2321819 },
            { "AB", 0, -11, -11, -11 },
            { "A", 0, -11, -11, -11 },
            { "", 0, -11, -11, -11 },
            { "K1A", 1, 505, 2020, 2069295 },
            { "12ABC", 0, 435, 1743, 1785451 },
            { "ABCDE", 0, 190, 762, 780920 },
            { "K12ABCDEF", 0, 541, 2167, 2219127 },
            { "K1ABCD", 0, 538, 2154, 2205960 },
            { "<K1ABC>", 1, 712, 2851, 2920267 },
            { "<...>", 0, -11, -11, -11 },
            { "3DA0AG", 0, 1012, 4048, 4145461 },
            { "VP8ABC", 1, 510, 2042, 2091852 },
            { "K1", 1, -11, -11, -11 },
            { "1ABC", 0, 706, 2824, 2892685 },
            { "AB1CDEFG", 0, 62, 250, 256617 },
            { "KH1/KH7Z", 0, 201, 806, 825805 },
            { "VE3ABC/R", 0, 117, 470, 481967 },
            { "K1ABC/P/Q", 0, 325, 1303, 1335046 },
            { "WA9XYZ", 1, 774, 3096, 3171247 },
        };
        wsjtx_jt77code_t *c = wsjtx_jt77code_alloc();
        char label[128];
        int k;

        for (k = 0; k < 24; k++) {
            char c12[12], c13[13];
            int n10 = -11, n12 = -11, n22 = -11;

            memset(c12, ' ', sizeof(c12));
            memcpy(c12, rows[k].call, strlen(rows[k].call));
            memset(c13, ' ', sizeof(c13));
            memcpy(c13, rows[k].call, strlen(rows[k].call));
            snprintf(label, sizeof(label), "stdhash[%d] std", k);
            check(label,
                wsjtx_jt77code_is_standard_call(c12) ==
                rows[k].std);
            wsjtx_jt77code_save_hash_call(c, c13, &n10, &n12,
                &n22);
            snprintf(label, sizeof(label), "stdhash[%d] hash", k);
            check(label,
                n10 == rows[k].n10 && n12 == rows[k].n12 &&
                n22 == rows[k].n22);
        }
        wsjtx_jt77code_free(c);
    }
    if (fails == 0)
        printf("jt77code: all ok\n");
    return fails != 0;
}
