/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>
#include "jt9code_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static void fmt_msg(const char *src, char *msg)
{
    int i;

    for (i = 0; i < 22 && src[i] != '\0'; i++)
        msg[i] = src[i];
    for (; i < 22; i++)
        msg[i] = ' ';
    msg[22] = '\0';
    wsjtx_jt65code_format(msg);
}

static void code_case(const char *name, const jt9code_vec_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65code_t *code2 = wsjtx_jt65code_alloc();
    char msg[23], msgsent[23], sent2[23];
    int dgen[12], data[69], gray[69], tone[85];
    int8_t data0[13], enc[207], scr[207], unscr[207];
    int itype, itype2, i, ok = 1;
    char label[64];

    fmt_msg(v->msg, msg);
    wsjtx_jt65code_pack(code, msg, dgen, &itype);
    for (i = 0; i < 12; i++) {
        if (dgen[i] != v->dat[i])
            ok = 0;
    }
    if (itype != v->itype)
        ok = 0;
    wsjtx_jt65code_unpack(code, dgen, msgsent);
    if (memcmp(msgsent, v->msgsent, 22) != 0)
        ok = 0;
    wsjtx_jt9code_entail(dgen, data0);
    for (i = 0; i < 13; i++) {
        if (data0[i] != v->entail[i])
            ok = 0;
    }
    wsjtx_jt9code_encode232(data0, 206, enc);
    enc[206] = 0;
    for (i = 0; i < 207; i++) {
        if (enc[i] != v->enc[i])
            ok = 0;
    }
    wsjtx_jt9code_interleave9(enc, 1, scr);
    scr[206] = 0;
    for (i = 0; i < 207; i++) {
        if (scr[i] != v->scr[i])
            ok = 0;
    }
    memcpy(unscr, scr, sizeof(unscr));
    wsjtx_jt9code_interleave9(unscr, -1, unscr);
    for (i = 0; i < 207; i++) {
        if (unscr[i] != v->unscr[i])
            ok = 0;
    }
    wsjtx_jt9code_packbits(scr, 69, 3, data);
    for (i = 0; i < 69; i++) {
        if (data[i] != v->data[i])
            ok = 0;
    }
    memcpy(gray, data, sizeof(gray));
    wsjtx_jt65code_gray(gray, 69, 1);
    for (i = 0; i < 69; i++) {
        if (gray[i] != v->gray[i])
            ok = 0;
    }
    wsjtx_jt9code_gen9(code2, v->msg, 0, sent2, tone, &itype2);
    if (itype2 != v->itype || memcmp(sent2, v->msgsent, 22) != 0)
        ok = 0;
    for (i = 0; i < 85; i++) {
        if (tone[i] != v->tone[i])
            ok = 0;
    }
    if (!ok) {
        printf("WORST %s code: itype %d/%d\n", name, itype2,
            v->itype);
        for (i = 0; i < 12 && dgen[i] == v->dat[i]; i++)
            ;
        if (i < 12)
            printf("  dat[%d] %d/%d\n", i, dgen[i], v->dat[i]);
        for (i = 0; i < 85 && tone[i] == v->tone[i]; i++)
            ;
        if (i < 85)
            printf("  tone[%d] %d/%d\n", i, tone[i], v->tone[i]);
    }
    snprintf(label, sizeof(label), "%s code", name);
    check(label, ok);
    wsjtx_jt65code_free(code);
    wsjtx_jt65code_free(code2);
}

static void at_case(const char *msg, int want)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    char msgsent[23], label[64];
    int tone[85], itype, i, ok = 1;

    memset(msgsent, 'Z', 22);
    msgsent[22] = '\0';
    for (i = 0; i < 85; i++)
        tone[i] = -99;
    itype = -7;
    wsjtx_jt9code_gen9(code, msg, 0, msgsent, tone, &itype);
    if (tone[0] != want)
        ok = 0;
    for (i = 1; i < 85; i++) {
        if (tone[i] != -99)
            ok = 0;
    }
    for (i = 0; i < 22; i++) {
        if (msgsent[i] != 'Z')
            ok = 0;
    }
    if (itype != -7)
        ok = 0;
    if (!ok)
        printf("WORST at [%s]: tone0 %d/%d\n", msg, tone[0],
            want);
    snprintf(label, sizeof(label), "at [%s]", msg);
    check(label, ok);
    wsjtx_jt65code_free(code);
}

static void ichk_case(void)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    const jt9code_vec_t *v = &jt9code_v_std;
    char msgsent[23];
    int tone[85], itype, i, ok = 1;

    for (i = 0; i < 85; i++)
        tone[i] = -99;
    wsjtx_jt9code_gen9(code, v->msg, 1, msgsent, tone, &itype);
    if (itype != v->itype || memcmp(msgsent, v->msgsent, 22) != 0)
        ok = 0;
    for (i = 0; i < 85; i++) {
        if (tone[i] != -99)
            ok = 0;
    }
    check("ichk short-circuits encode", ok);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    code_case("std", &jt9code_v_std);
    code_case("cq", &jt9code_v_cq);
    code_case("rpt", &jt9code_v_rpt);
    code_case("rptr", &jt9code_v_rptr);
    code_case("rrr", &jt9code_v_rrr);
    code_case("s73", &jt9code_v_s73);
    code_case("twocall", &jt9code_v_twocall);
    code_case("pfx1", &jt9code_v_pfx1);
    code_case("sfx1", &jt9code_v_sfx1);
    code_case("pfx2", &jt9code_v_pfx2);
    code_case("sfx2", &jt9code_v_sfx2);
    code_case("text", &jt9code_v_text);
    code_case("trunc", &jt9code_v_trunc);
    code_case("ooo", &jt9code_v_ooo);
    at_case("@XYZ", 1000);
    at_case("@12", 12);
    at_case("@1 2", 1);
    at_case("@", 1000);
    at_case("@1000", 1000);
    at_case("@-500", -500);
    at_case("@+7", 7);
    at_case("@12X4", 1000);
    at_case("@ 42", 42);
    ichk_case();
    if (fails == 0)
        printf("jt9code: all ok\n");
    return fails ? 1 : 0;
}
