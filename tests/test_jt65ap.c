/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65decode.h>
#include <wsjtx/jt65sync.h>
#include "jt65ap_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Procedural tone powers mirroring the apvec oracle driver:
 * packed message symbols at peak over floor, with stride,
 * offset, and direction selecting ncorr peaks to move to a
 * wrong tone. */
static void ap_synth(wsjtx_jt65code_t *code,
    const wsjtx_jt65sync_pattern_t *pat, const char *msg0,
    int ncorr, int stride, int off, int dir, int nflip,
    float *s2)
{
    char msg[23];
    int dat[12], rev[63], itype;
    int i, jj, k, n = 0;

    for (i = 0; i < 22 && msg0[i] != '\0'; i++)
        msg[i] = msg0[i];
    for (; i < 22; i++)
        msg[i] = ' ';
    msg[22] = '\0';
    wsjtx_jt65code_format(msg);
    wsjtx_jt65code_pack(code, msg, dat, &itype);
    wsjtx_jt65code_rs_encode(code, dat, rev);
    wsjtx_jt65code_interleave(rev, 1);
    wsjtx_jt65code_gray(rev, 63, 1);
    for (i = 0; i < 126 * 66; i++)
        s2[i] = 1.0f;
    for (i = 0; i < 63; i++) {
        k = nflip < 0 ? pat->mdat2[i] : pat->mdat[i];
        s2[(k - 1) * 66 + rev[i] + 2] = 10.0f;
    }
    for (jj = 1; jj <= 63; jj++) {
        int m = dir == 0 ? jj : 64 - jj;

        if (n < ncorr && (m - 1) % stride == off) {
            k = nflip < 0 ? pat->mdat2[m - 1] : pat->mdat[m - 1];
            s2[(k - 1) * 66 + rev[m - 1] + 2] = 1.0f;
            s2[(k - 1) * 66 + (rev[m - 1] + 13) % 64 + 2] =
                10.0f;
            n++;
        }
        if (n >= ncorr)
            break;
    }
}

static void bank_case(const char *name, const jt65ap_bank_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65decode_t *dec = wsjtx_jt65decode_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65ap_opts_t ap;
    wsjtx_jt65decode_result_t res;
    const int (*bank)[12];
    float s2[126 * 66];
    char label[64];
    int i, k, ok = 1;

    for (i = 0; i < 126 * 66; i++)
        s2[i] = 1.0f;
    wsjtx_jt65sync_setup(&pat);
    ap.enable = 1;
    ap.nqsoprogress = 0;
    ap.mycall = v->mycall;
    ap.hiscall = v->hiscall;
    ap.hisgrid = v->hisgrid;
    wsjtx_jt65decode_decode65b_ap(dec, code, s2, &pat, 1, 0, 10,
        10, NULL, &ap, &res);
    bank = wsjtx_jt65decode_ap_bank(dec);
    for (i = 0; i < 7 && ok; i++) {
        for (k = 0; k < 12; k++) {
            if (bank[i][k] != v->bank[i][k])
                ok = 0;
        }
    }
    if (!ok) {
        printf("WORST %s bank:\n", name);
        for (i = 0; i < 7; i++) {
            printf("  got ");
            for (k = 0; k < 12; k++)
                printf(" %d", bank[i][k]);
            printf("\n  want");
            for (k = 0; k < 12; k++)
                printf(" %d", v->bank[i][k]);
            printf("\n");
        }
    }
    snprintf(label, sizeof(label), "%s bank", name);
    check(label, ok);
    wsjtx_jt65decode_free(dec);
    wsjtx_jt65code_free(code);
}

static void rebuild_case(void)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65decode_t *dec = wsjtx_jt65decode_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65ap_opts_t ap;
    wsjtx_jt65decode_result_t res;
    const int (*bank)[12];
    float s2[126 * 66];
    int i, k, ok = 1;

    for (i = 0; i < 126 * 66; i++)
        s2[i] = 1.0f;
    wsjtx_jt65sync_setup(&pat);
    ap.enable = 1;
    ap.nqsoprogress = 0;
    ap.mycall = "K1ABC";
    ap.hiscall = "W9XYZ";
    ap.hisgrid = "EN37";
    wsjtx_jt65decode_decode65b_ap(dec, code, s2, &pat, 1, 0, 10,
        10, NULL, &ap, &res);
    ap.mycall = "W1AW";
    wsjtx_jt65decode_decode65b_ap(dec, code, s2, &pat, 1, 0, 10,
        10, NULL, &ap, &res);
    bank = wsjtx_jt65decode_ap_bank(dec);
    for (i = 0; i < 7 && ok; i++) {
        for (k = 0; k < 12; k++) {
            if (bank[i][k] != jt65ap_b_rebuild2.bank[i][k])
                ok = 0;
        }
    }
    check("rebuild bank", ok);
    wsjtx_jt65decode_free(dec);
    wsjtx_jt65code_free(code);
}

static void ft_case(const char *name, const jt65ap_ft_t *v)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65decode_t *dec = wsjtx_jt65decode_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65ap_opts_t ap;
    wsjtx_jt65decode_result_t res;
    float s2[126 * 66];
    char label[64];
    int i, ok;

    wsjtx_jt65sync_setup(&pat);
    ap_synth(code, &pat, v->msg, v->ncorr, v->stride, v->off,
        v->dir, v->nflip, s2);
    ap.enable = v->apon;
    ap.nqsoprogress = v->nqsop;
    ap.mycall = v->mycall;
    ap.hiscall = v->hiscall;
    ap.hisgrid = v->hisgrid;
    wsjtx_jt65decode_decode65b_ap(dec, code, s2, &pat, v->nflip,
        0, 10000, 10, NULL, &ap, &res);
    ok = res.nft == v->nft && res.nhist == v->nhist &&
        res.qual == v->qual &&
        memcmp(res.decoded, v->decoded, 22) == 0;
    for (i = 0; i < 9; i++) {
        if (res.param[i] != v->param[i])
            ok = 0;
    }
    if (!ok) {
        printf("WORST %s ft: nft %d/%d nhist %d/%d "
            "qual %.9g/%.9g param", name, res.nft, v->nft,
            res.nhist, v->nhist, res.qual, v->qual);
        for (i = 0; i < 9; i++)
            printf(" %d/%d", res.param[i], v->param[i]);
        printf("\n");
    }
    snprintf(label, sizeof(label), "%s ft", name);
    check(label, ok);
    wsjtx_jt65decode_free(dec);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    bank_case("full", &jt65ap_b_full);
    bank_case("blank_my", &jt65ap_b_blank_my);
    bank_case("blank_hi", &jt65ap_b_blank_hi);
    bank_case("blank_grid", &jt65ap_b_blank_grid);
    bank_case("grid2", &jt65ap_b_grid2);
    bank_case("compound", &jt65ap_b_compound);
    bank_case("invalid", &jt65ap_b_invalid);
    bank_case("trunc", &jt65ap_b_trunc);
    rebuild_case();
    ft_case("plain24", &jt65ap_f_plain24);
    ft_case("plain30", &jt65ap_f_plain30);
    ft_case("t1", &jt65ap_f_t1);
    ft_case("t2", &jt65ap_f_t2);
    ft_case("t2_em00", &jt65ap_f_t2_em00);
    ft_case("t2_ve3", &jt65ap_f_t2_ve3);
    ft_case("t2_en38", &jt65ap_f_t2_en38);
    ft_case("t3", &jt65ap_f_t3);
    ft_case("t6a", &jt65ap_f_t6a);
    ft_case("t6b", &jt65ap_f_t6b);
    ft_case("t7", &jt65ap_f_t7);
    ft_case("t4", &jt65ap_f_t4);
    ft_case("t5", &jt65ap_f_t5);
    ft_case("t4x", &jt65ap_f_t4x);
    ft_case("off_t1", &jt65ap_f_off_t1);
    ft_case("fail_t3", &jt65ap_f_fail_t3);
    ft_case("skip_hi", &jt65ap_f_skip_hi);
    ft_case("skip_grid", &jt65ap_f_skip_grid);
    if (fails == 0)
        printf("jt65ap: all ok\n");
    return fails ? 1 : 0;
}
