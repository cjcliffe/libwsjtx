/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65decode.h>
#include <wsjtx/jt65sync.h>
#include "jt65hint_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static void hint_case(const char *name, const jt65hint_case_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65decode_t *dec = wsjtx_jt65decode_alloc();
    wsjtx_jt65hint_result_t res;
    const char (*msgs)[23];
    const int8_t (*syms)[63];
    char label[64], msg[23];
    float s3[63 * 64];
    int mrsym[63], mrprob[63], mr2sym[63], mr2prob[63];
    int dat[12], rev[63], itype, ntest, nlow;
    int i, j, ok;
    float base;

    for (i = 0; i < 22; i++)
        msg[i] = v->sigmsg[i] == '\0' ? ' ' : v->sigmsg[i];
    msg[22] = '\0';
    wsjtx_jt65code_format(msg);
    wsjtx_jt65code_pack(code, msg, dat, &itype);
    wsjtx_jt65code_rs_encode(code, dat, rev);
    wsjtx_jt65code_interleave(rev, 1);
    wsjtx_jt65code_gray(rev, 63, 1);
    for (j = 0; j < 63; j++) {
        for (i = 0; i < 64; i++)
            s3[j * 64 + i] = v->floor;
        s3[j * 64 + rev[j]] = v->peak;
    }
    base = wsjtx_jt65sync_pctile(s3, 63 * 64, 50);
    for (i = 0; i < 63 * 64; i++)
        s3[i] /= base;
    wsjtx_jt65decode_demod64a(s3, mrsym, mrprob, mr2sym, mr2prob,
        &ntest, &nlow);
    wsjtx_jt65decode_hint65(dec, code, s3, mrsym, mr2sym, v->nadd,
        v->nflip, v->mycall, v->hiscall, v->hisgrid, v->bank,
        v->nbank, &res);
    ok = res.nused == v->nused && res.ipk == v->ipk &&
        res.ipk2 == v->ipk2 && res.u1 == v->u1 &&
        res.u2 == v->u2 && res.bias == v->bias &&
        res.qual == v->qual &&
        memcmp(res.decoded, v->decoded, 22) == 0;
    snprintf(label, sizeof(label), "%s outcome", name);
    check(label, ok);
    msgs = wsjtx_jt65decode_hint_msgs(dec);
    syms = wsjtx_jt65decode_hint_syms(dec);
    ok = 1;
    for (i = 0; i < v->nused && ok; i++) {
        if (memcmp(msgs[i], v->msgs[i], 23) != 0 ||
            memcmp(syms[i], v->syms[i], 63) != 0)
            ok = 0;
    }
    snprintf(label, sizeof(label), "%s bank", name);
    check(label, ok);
    wsjtx_jt65code_free(code);
    wsjtx_jt65decode_free(dec);
}

int main(void)
{
    hint_case("h_strong", &jt65hint_h_strong);
    hint_case("h_cq", &jt65hint_h_cq);
    hint_case("h_rpt", &jt65hint_h_rpt);
    hint_case("h_call3", &jt65hint_h_call3);
    hint_case("h_cq3", &jt65hint_h_cq3);
    hint_case("h_miss", &jt65hint_h_miss);
    hint_case("h_weak_hit", &jt65hint_h_weak_hit);
    hint_case("h_weak_miss", &jt65hint_h_weak_miss);
    hint_case("h_gate_hi", &jt65hint_h_gate_hi);
    hint_case("h_gate_lo", &jt65hint_h_gate_lo);
    hint_case("h_weak_miss2", &jt65hint_h_weak_miss2);
    hint_case("h_nflip_cq", &jt65hint_h_nflip_cq);
    hint_case("h_nadd4", &jt65hint_h_nadd4);
    hint_case("h_nadd8", &jt65hint_h_nadd8);
    hint_case("h_empty", &jt65hint_h_empty);
    hint_case("h_blankhi", &jt65hint_h_blankhi);
    hint_case("h_hionly", &jt65hint_h_hionly);
    hint_case("h_ph", &jt65hint_h_ph);
    hint_case("h_dup", &jt65hint_h_dup);
    hint_case("h_trunc", &jt65hint_h_trunc);
    if (fails == 0)
        printf("jt65hint: all ok\n");
    return fails ? 1 : 0;
}
