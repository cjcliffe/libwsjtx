/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8decode.h>
#include <wsjtx/jt77code.h>
#include "ft8decode_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

/* Mirror the oracle driver's LLR construction. */
static void build_llr(wsjtx_jt77code_t *jc, wsjtx_ft8code_t *fc,
    const ft8decode_vec_t *w, float llr[174],
    signed char apmask[174])
{
    char c77[77];
    int tones[79];
    int codeword[174];
    int i, i3 = -1, n3 = -1;

    wsjtx_jt77code_pack77(jc, w->msg, &i3, &n3, c77);
    wsjtx_ft8code_encode(fc, c77, tones, codeword);
    for (i = 0; i < 174; i++) {
        llr[i] = codeword[i] ? w->l : -w->l;
        apmask[i] = 0;
    }
    for (i = 0; i < w->nflip; i++) {
        int pos = (i * 37 + 11 + w->flippat * 13) % 174;

        llr[pos] = -llr[pos];
    }
    if (w->apmpat == 1) {
        for (i = 0; i < 77; i++) {
            apmask[i] = 1;
            llr[i] = codeword[i] ? 8.0f : -8.0f;
        }
    } else if (w->apmpat == 2) {
        for (i = 0; i < 28; i++)
            apmask[i] = 1;
        for (i = 56; i < 66; i++)
            apmask[i] = 1;
        for (i = 71; i < 77; i++)
            apmask[i] = 1;
        for (i = 0; i < 174; i++) {
            if (apmask[i] == 1)
                llr[i] = codeword[i] ? 8.0f : -8.0f;
        }
    } else if (w->apmpat == 3) {
        for (i = 0; i < 174; i++)
            llr[i] = 0.0f;
    } else if (w->apmpat == 4) {
        for (i = 0; i < 174; i++)
            llr[i] = (float)(((i * 53 + 7) % 5) - 2) * 0.15f;
    }
}

int main(void)
{
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *fc = wsjtx_ft8code_alloc();
    wsjtx_ft8decode_t *fd = wsjtx_ft8decode_alloc();
    int v;

    check("alloc", jc != NULL && fc != NULL && fd != NULL);
    if (jc == NULL || fc == NULL || fd == NULL) {
        wsjtx_jt77code_free(jc);
        wsjtx_ft8code_free(fc);
        wsjtx_ft8decode_free(fd);
        return 1;
    }
    /* One decoder for the whole battery, exercising the
     * OSD generator refill across keff values. */
    for (v = 0; v < ft8decode_nvec; v++) {
        const ft8decode_vec_t *w = &ft8decode_vec[v];
        float llr[174];
        signed char apmask[174];
        int message91[91];
        int cw[174];
        char tag[64];
        int nhard = -7;
        float dmin = -125.0f;
        int nt, i, ok = 1;

        build_llr(jc, fc, w, llr, apmask);
        for (i = 0; i < 91; i++)
            message91[i] = -7;
        for (i = 0; i < 174; i++)
            cw[i] = -7;
        nt = wsjtx_ft8decode_decode(fd, llr, w->keff, w->maxosd,
            w->norder, w->apmpat == 0 || w->apmpat >= 3 ? NULL : apmask,
            message91, cw, &nhard, &dmin);
        snprintf(tag, sizeof(tag), "ntype %d", v);
        check(tag, nt == w->ntype);
        snprintf(tag, sizeof(tag), "nhard %d", v);
        check(tag, nhard == w->nhard);
        if (w->ntype != 0) {
            snprintf(tag, sizeof(tag), "dmin %d", v);
            check(tag, dmin == w->dmin);
            for (i = 0; i < 91; i++) {
                if (message91[i] != w->message91[i])
                    ok = 0;
            }
            snprintf(tag, sizeof(tag), "msg91 %d", v);
            check(tag, ok);
        } else {
            snprintf(tag, sizeof(tag), "dmin-untouched %d", v);
            check(tag, dmin == -125.0f);
            if (w->maxosd < 0) {
                for (i = 0; i < 91; i++) {
                    if (message91[i] != -7)
                        ok = 0;
                }
                snprintf(tag, sizeof(tag), "msg91-untouched %d", v);
                check(tag, ok);
            }
        }
        ok = 1;
        for (i = 0; i < 174; i++) {
            if (cw[i] != w->cw[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "cw %d", v);
        check(tag, ok);
        snprintf(tag, sizeof(tag), "trajlen %d", v);
        check(tag, wsjtx_ft8decode_traj_len(fd) == w->ntraj);
        ok = 1;
        for (i = 0; i < w->ntraj; i++) {
            int gotcheck = wsjtx_ft8decode_traj_ncheck(fd, i);
            int wantcheck = w->traj_ncheck[i];
            int bad = 0;

            /* Case 23 runs BP for the full 30 iterations,
             * amplifying proven 1ulp tanhf differences
             * across libms (three tails observed) into late
             * hard-decision flips. Iters 0-25 agree on all
             * three and stay exact, keeping the sensitivity
             * that caught a systematic platanh shift at
             * iter 21; iters 26-30 carry a band at twice
             * the maximum observed cross-libm deviation. */
            if (v == 23 && i > 25) {
                if (gotcheck < wantcheck - 6 ||
                    gotcheck > wantcheck + 6)
                    bad = 1;
            } else if (gotcheck != wantcheck) {
                bad = 1;
            }
            if (bad) {
                printf("traj %d iter %d: got %d want %d\n", v,
                    i, gotcheck, wantcheck);
                ok = 0;
            }
            if (wsjtx_ft8decode_traj_ncnt(fd, i) != w->traj_ncnt[i])
                ok = 0;
        }
        snprintf(tag, sizeof(tag), "traj %d", v);
        check(tag, ok);
    }
    {
        float llr[174];
        int message91[91];
        int cw[174];
        int nhard;
        float dmin;

        check("keff-low",
            wsjtx_ft8decode_decode(fd, llr, 76, -1, 2, NULL,
                message91, cw, &nhard, &dmin) == -1);
        check("keff-high",
            wsjtx_ft8decode_decode(fd, llr, 92, -1, 2, NULL,
                message91, cw, &nhard, &dmin) == -1);
        check("null-dec",
            wsjtx_ft8decode_decode(NULL, llr, 91, -1, 2, NULL,
                message91, cw, &nhard, &dmin) == -1);
        check("traj-oob",
            wsjtx_ft8decode_traj_ncheck(fd, -1) == -1 &&
            wsjtx_ft8decode_traj_ncnt(fd, 99) == -1);
    }
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(fc);
    wsjtx_ft8decode_free(fd);
    if (fails == 0)
        printf("ft8decode: all ok\n");
    return fails != 0;
}
