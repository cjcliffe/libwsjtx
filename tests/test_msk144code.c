/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144code.h>
#include "msk144code_vectors.inc"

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
    wsjtx_jt77code_t *code = wsjtx_jt77code_alloc();
    wsjtx_msk144code_t *f = wsjtx_msk144code_alloc();
    char msgsent[38], chk[38];
    int itone[144], i, v, itype;
    char label[96];

    for (v = 0; v < msk144code_nvecs; v++) {
        const msk144code_vec_t *vec = &msk144code_vecs[v];

        for (i = 0; i < 144; i++)
            itone[i] = 12345;
        memset(msgsent, 'Q', sizeof(msgsent));
        wsjtx_msk144code_genmsk(f, code, vec->msg, 0,
            msgsent, itone, &itype);
        snprintf(label, sizeof(label), "v%d sent", v);
        /* The fixed-tone branch leaves the sent message
         * untouched, like the uninitialized oracle. */
        if (vec->msg[0] != '@') {
            check(label, memcmp(msgsent, vec->sent, 37) == 0 &&
                msgsent[37] == '\0');
        }
        snprintf(label, sizeof(label), "v%d itype", v);
        check(label, itype == vec->itype);
        for (i = 0; i < vec->ntones; i++) {
            if (itone[i] != vec->itone[i])
                break;
        }
        snprintf(label, sizeof(label), "v%d itone", v);
        check(label, i == vec->ntones);
    }
    /* A check flag of one stops the 77-bit path after
     * unpacking; the short path encodes normally. */
    for (v = 0; v < msk144code_nvecs; v++) {
        const msk144code_vec_t *vec = &msk144code_vecs[v];

        if (vec->msg[0] == '@')
            continue;
        for (i = 0; i < 144; i++)
            itone[i] = 12345;
        wsjtx_msk144code_genmsk(f, code, vec->msg, 1,
            chk, itone, &itype);
        snprintf(label, sizeof(label), "v%d chk", v);
        if (vec->itype == 1) {
            check(label, memcmp(chk, vec->sent, 37) == 0 &&
                itone[0] == 12345 && itone[143] == 12345);
        } else {
            for (i = 0; i < vec->ntones; i++) {
                if (itone[i] != vec->itone[i])
                    break;
            }
            check(label, memcmp(chk, vec->sent, 37) == 0 &&
                i == vec->ntones);
        }
    }
    /* The fixed-tone branch touches itone[0] only. */
    memset(msgsent, 'Q', sizeof(msgsent));
    for (i = 0; i < 144; i++)
        itone[i] = 12345;
    wsjtx_msk144code_genmsk(f, code, "@1500", 0, msgsent,
        itone, &itype);
    check("at tone", itone[0] == 1500 && itone[1] == 12345 &&
        itone[143] == 12345 && msgsent[0] == 'Q' &&
        itype == 1);
    wsjtx_msk144code_genmsk(f, code, "@", 0, msgsent,
        itone, &itype);
    check("at default", itone[0] == 1000 && itype == 1);
    wsjtx_msk144code_free(f);
    wsjtx_jt77code_free(code);
    if (fails == 0)
        printf("msk144code: all ok\n");
    return fails != 0;
}
