/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt65code.h>
#include "jt4code_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static void code_case(const jt4code_vec_t *v, int idx)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    char msgsent[23], chk[23];
    int itone[206];
    int itype, i, ok = 1;
    char label[64];

    wsjtx_jt4code_gen4(code, v->msg, 0, msgsent, itone, &itype);
    if (itype != v->itype)
        ok = 0;
    if (memcmp(msgsent, v->msgsent, 22) != 0)
        ok = 0;
    for (i = 0; i < 206; i++) {
        if (itone[i] != v->tone[i])
            ok = 0;
    }
    /* The ichk path stops after unpacking. */
    memset(itone, 0x5a, sizeof(itone));
    memset(chk, 0, sizeof(chk));
    wsjtx_jt4code_gen4(code, v->msg, 1, chk, itone, &itype);
    if (itype != v->itype)
        ok = 0;
    if (memcmp(chk, v->msgsent, 22) != 0)
        ok = 0;
    for (i = 0; i < 206; i++) {
        if (itone[i] != 0x5a5a5a5a)
            ok = 0;
    }
    snprintf(label, sizeof(label), "vec-%d", idx);
    check(label, ok);
    wsjtx_jt65code_free(code);
}

static void at_case(const char *msg, int want)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    char msgsent[23];
    int itone[206];
    int itype, ok = 1;
    char label[64];

    memset(itone, 0, sizeof(itone));
    wsjtx_jt4code_gen4(code, msg, 0, msgsent, itone, &itype);
    if (itone[0] != want)
        ok = 0;
    if (itype != 0)
        ok = 0;
    snprintf(label, sizeof(label), "at [%s]", msg);
    check(label, ok);
    wsjtx_jt65code_free(code);
}

static void met_case(void)
{
    int mettab[256][2];
    int ndelta, i, ok = 1;

    wsjtx_jt4code_getmet(mettab, &ndelta);
    if (ndelta != jt4code_ndelta)
        ok = 0;
    for (i = 0; i < 256; i++) {
        if (mettab[i][0] != jt4code_met0[i])
            ok = 0;
        if (mettab[i][1] != jt4code_met1[i])
            ok = 0;
    }
    check("met", ok);
}

int main(void)
{
    int i;

    for (i = 0; i < jt4code_nvecs; i++)
        code_case(&jt4code_vecs[i], i);
    at_case("@1000", 1000);
    at_case("@1500", 1500);
    at_case("@", 1000);
    at_case("@XY", 1000);
    met_case();
    if (fails == 0)
        printf("PASS jt4code %d vectors\n", jt4code_nvecs);
    return fails != 0;
}
