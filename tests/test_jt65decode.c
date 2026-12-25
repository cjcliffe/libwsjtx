/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65decode.h>
#include <wsjtx/jt65demod.h>
#include <wsjtx/jt65sync.h>
#include "synth.h"
#include "jt65decode_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int16_t epcm[WSJTX_SYNTH_N];
static float edd[WSJTX_SYNTH_N];
static float edd7[720000];
static wsjtx_complex_f ecx[77175];
static wsjtx_complex_f ec5x[22500];
static float es1[126 * 512];
static float es2[126 * 66];

static void decode_case(const char *name, const char *msg, float snrdb,
    uint32_t seed, const float *os2, int oflip,
    const jt65decode_vec_t *vec)
{
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt65sync_t *sync = wsjtx_jt65sync_alloc();
    wsjtx_jt65sync_pattern_t pat;
    wsjtx_jt65sync_cand_t ca[300];
    wsjtx_jt65demod_t *demod = wsjtx_jt65demod_alloc();
    wsjtx_jt65decode_t *dec = wsjtx_jt65decode_alloc();
    const float *ref;
    float fsample = 1378.125f / 4.0f;
    float a[5], ccfbest, dtbest, sq0;
    float s3[63 * 64], s3a[63 * 64];
    int mrsym[63], mrprob[63], mr2sym[63], mr2prob[63];
    int correct[63], param[9], ap[12];
    char label[64], dmsg[23];
    int i, j, k, n5, n6, ncand, kbest, nflip, ntry;
    int ntest, nlow, nfail, ipk, nmax, ok;
    float f0, base;

    wsjtx_synth_jt65(code, msg, 1500.0f, snrdb, 0.0f, 0.0f, seed, 1,
        epcm);
    for (i = 0; i < WSJTX_SYNTH_N; i++) {
        edd[i] = (float)epcm[i];
        edd7[i] = (float)epcm[i];
    }
    for (i = WSJTX_SYNTH_N; i < 720000; i++)
        edd7[i] = 0.0f;
    wsjtx_jt65sync_symspec(sync, edd, WSJTX_SYNTH_N);
    ref = wsjtx_jt65sync_ref(sync);
    wsjtx_jt65sync_setup(&pat);
    ncand = wsjtx_jt65sync_search(sync, &pat, 200, 4000, 2.5f, 0, 0,
        ca, 300);
    kbest = 0;
    for (i = 1; i < ncand; i++) {
        if (ca[i].sync > ca[kbest].sync)
            kbest = i;
    }
    f0 = ca[kbest].freq;
    nflip = (int)ca[kbest].flip;
    (void)kbest;
    n5 = wsjtx_jt65demod_filbig(demod, edd7, WSJTX_SYNTH_N, f0, 1, ref,
        ecx, &sq0);
    n6 = wsjtx_jt65demod_fil6521(ecx, n5, ec5x);
    wsjtx_jt65demod_afc(demod, ec5x, n6, fsample, nflip, 1, a, &ccfbest,
        &dtbest);
    dtbest += 0.003628f;
    a[2] = 0.0f;
    wsjtx_jt65demod_twkfreq(ecx, n5, a);
    wsjtx_jt65demod_specgram(demod, ecx, n5, dtbest, es1);
    for (k = 0; k < 126; k++) {
        for (i = 0; i < 66; i++)
            es2[k * 66 + i] = es1[k * 512 + 256 + i];
    }
    ok = 1;
    for (k = 0; k < 126; k++) {
        double sum = 0.0;
        float mn, mx;

        mn = es2[k * 66];
        mx = mn;
        for (i = 0; i < 66; i++) {
            sum += es2[k * 66 + i];
            if (es2[k * 66 + i] < mn)
                mn = es2[k * 66 + i];
            if (es2[k * 66 + i] > mx)
                mx = es2[k * 66 + i];
        }
        if (fabs(sum - vec->s2_sum[k]) > 1.0 + 1e-3 * fabs(vec->s2_sum[k]))
            ok = 0;
        if (fabsf(mn - vec->s2_min[k]) > 25.0f + 1e-2f * vec->s2_min[k])
            ok = 0;
        if (fabsf(mx - vec->s2_max[k]) > 1.0f + 1e-2f * vec->s2_max[k])
            ok = 0;
    }
    snprintf(label, sizeof(label), "%s s2", name);
    check(label, ok);
    if (!ok) {
        double wsum = 0.0, wmn = 0.0, wmx = 0.0;

        for (k = 0; k < 126; k++) {
            double sum = 0.0;
            float mn, mx;

            mn = es2[k * 66];
            mx = mn;
            for (i = 0; i < 66; i++) {
                sum += es2[k * 66 + i];
                if (es2[k * 66 + i] < mn)
                    mn = es2[k * 66 + i];
                if (es2[k * 66 + i] > mx)
                    mx = es2[k * 66 + i];
            }
            if (fabs(sum - vec->s2_sum[k]) / fabs(vec->s2_sum[k]) > wsum)
                wsum = fabs(sum - vec->s2_sum[k]) /
                    fabs(vec->s2_sum[k]);
            if (fabsf(mn - vec->s2_min[k]) > wmn)
                wmn = fabsf(mn - vec->s2_min[k]);
            if (fabsf(mx - vec->s2_max[k]) /
                (1.0f + vec->s2_max[k]) > wmx)
                wmx = fabsf(mx - vec->s2_max[k]) /
                    (1.0f + vec->s2_max[k]);
        }
        printf("WORST %s s2: sum %.3g minabs %.3g maxrel %.3g\n", name,
            wsum, wmn, wmx);
    }

    for (j = 0; j < 63; j++) {
        k = oflip < 0 ? pat.mdat2[j] : pat.mdat[j];
        for (i = 0; i < 64; i++)
            s3[j * 64 + i] = os2[(k - 1) * 66 + i + 2];
    }
    base = wsjtx_jt65sync_pctile(s3, 63 * 64, 50);
    snprintf(label, sizeof(label), "%s s3base", name);
    check(label, base == vec->s3base);
    for (i = 0; i < 63 * 64; i++)
        s3[i] /= base;
    memcpy(s3a, s3, sizeof(s3));
    nfail = 0;
    for (;;) {
        wsjtx_jt65decode_demod64a(s3, mrsym, mrprob, mr2sym, mr2prob,
            &ntest, &nlow);
        wsjtx_jt65decode_chkhist(mrsym, &nmax, &ipk);
        if (nmax < 20)
            break;
        nfail++;
        base = wsjtx_jt65sync_pctile(s3, 63 * 64, 50);
        for (j = 0; j < 63; j++)
            s3[j * 64 + ipk - 1] = base;
        if (nfail > 30)
            break;
    }
    snprintf(label, sizeof(label), "%s bird", name);
    check(label, nfail == vec->bird[0] && nmax == vec->bird[1] &&
        ntest == vec->bird[2] && nlow == vec->bird[3]);
    ok = 1;
    for (j = 0; j < 63; j++) {
        if (mrsym[j] != vec->mrsym[j] || mrprob[j] != vec->mrprob[j] ||
            mr2sym[j] != vec->mr2sym[j] || mr2prob[j] != vec->mr2prob[j])
            ok = 0;
    }
    snprintf(label, sizeof(label), "%s demod", name);
    check(label, ok);
    wsjtx_jt65code_gray(mrsym, 63, -1);
    wsjtx_jt65code_interleave(mrsym, -1);
    wsjtx_jt65code_interleave(mrprob, -1);
    wsjtx_jt65code_gray(mr2sym, 63, -1);
    wsjtx_jt65code_interleave(mr2sym, -1);
    wsjtx_jt65code_interleave(mr2prob, -1);
    ok = 1;
    for (j = 0; j < 63; j++) {
        if (mrsym[j] != vec->dint[0][j] || mrprob[j] != vec->dint[1][j] ||
            mr2sym[j] != vec->dint[2][j] || mr2prob[j] != vec->dint[3][j])
            ok = 0;
    }
    snprintf(label, sizeof(label), "%s dint", name);
    check(label, ok);
    for (i = 0; i < 12; i++)
        ap[i] = -1;
    ntry = 0;
    wsjtx_jt65decode_ftrsd(dec, mrsym, mrprob, mr2sym, mr2prob, s3a,
        ap, 100000, correct, param, &ntry);
    ok = ntry == vec->ntry;
    for (j = 0; j < 63; j++) {
        if (correct[j] != vec->correct[j])
            ok = 0;
    }
    for (i = 0; i < 9; i++) {
        if (param[i] != vec->param[i])
            ok = 0;
    }
    if (!ok) {
        printf("WORST %s ftrsd: ntry %d/%d param", name, ntry,
            vec->ntry);
        for (i = 0; i < 9; i++)
            printf(" %d/%d", param[i], vec->param[i]);
        printf("\n");
    }
    snprintf(label, sizeof(label), "%s ftrsd", name);
    check(label, ok);
    {
        int dat4[12];

        for (i = 0; i < 12; i++)
            dat4[i] = correct[11 - i];
        wsjtx_jt65code_unpack(code, dat4, dmsg);
        snprintf(label, sizeof(label), "%s pdec", name);
        check(label, memcmp(dmsg, vec->pdec, 22) == 0);
    }
    {
        wsjtx_jt65decode_result_t res;
        int chan[63];

        wsjtx_jt65decode_decode65b(dec, code, os2, &pat, oflip, 100000,
            10, &res);
        ok = res.nft == vec->nft && res.qual == vec->qual &&
            res.nhist == vec->nhist &&
            memcmp(res.decoded, vec->decoded, 22) == 0;
        for (i = 0; i < 9; i++) {
            if (res.param[i] != vec->param[i])
                ok = 0;
        }
        if (memcmp(res.s3a, s3a, sizeof(s3a)) != 0)
            ok = 0;
        if (res.nft > 0) {
            for (i = 0; i < 63; i++)
                chan[i] = correct[62 - i];
            wsjtx_jt65code_interleave(chan, 1);
            wsjtx_jt65code_gray(chan, 63, 1);
            for (i = 0; i < 63; i++) {
                if (res.chansym[i] != chan[i])
                    ok = 0;
            }
        } else {
            /* Failed decodes report the last soft-decision
             * codeword, matching the upstream channel-symbol
             * common block. */
            for (i = 0; i < 63; i++) {
                if (res.chansym[i] != correct[i])
                    ok = 0;
            }
        }
        snprintf(label, sizeof(label), "%s decode", name);
        check(label, ok);
        if (res.nft != vec->nft || res.qual != vec->qual ||
            res.nhist != vec->nhist ||
            memcmp(res.decoded, vec->decoded, 22) != 0) {
            printf("WORST %s decode: nft %d/%d qual %.9g/%.9g "
                "nhist %d/%d\n", name, res.nft, vec->nft, res.qual,
                vec->qual, res.nhist, vec->nhist);
        }
    }
    wsjtx_jt65decode_free(dec);
    wsjtx_jt65demod_free(demod);
    wsjtx_jt65sync_free(sync);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    decode_case("jt65", "KA1ABC WB9XYZ EN34", -15.0f, 999u,
        decode_s2_jt65, 1, &decode_vec_jt65);
    decode_case("ooo", "KA1ABC WB9XYZ OOO", -15.0f, 777u, decode_s2_ooo,
        -1, &decode_vec_ooo);
    decode_case("weak", "KA1ABC WB9XYZ EN34", -25.0f, 4242u,
        decode_s2_weak, 1, &decode_vec_weak);
    return fails ? 1 : 0;
}
