/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <rs2.h>
#include <wsjtx/jt65decode.h>

/* Error-probability table from ftrsdap. */
static const int ftrsd_perr[8][8] = {
    { 4, 9, 11, 13, 14, 14, 15, 15 },
    { 2, 20, 20, 30, 40, 50, 50, 50 },
    { 7, 24, 27, 40, 50, 50, 50, 50 },
    { 13, 25, 35, 46, 52, 70, 50, 50 },
    { 17, 30, 42, 54, 55, 64, 71, 70 },
    { 25, 39, 48, 57, 64, 66, 77, 77 },
    { 32, 45, 54, 63, 66, 75, 78, 83 },
    { 51, 58, 57, 66, 72, 77, 82, 86 }
};

struct wsjtx_jt65decode {
    void *rs;
};

wsjtx_jt65decode_t *wsjtx_jt65decode_alloc(void)
{
    wsjtx_jt65decode_t *d = (wsjtx_jt65decode_t *)malloc(sizeof(*d));

    if (d == NULL)
        return NULL;
    d->rs = init_rs_int(6, 0x43, 3, 1, 51, 0);
    if (d->rs == NULL) {
        free(d);
        return NULL;
    }
    return d;
}

void wsjtx_jt65decode_free(wsjtx_jt65decode_t *d)
{
    if (d == NULL)
        return;
    free_rs_int(d->rs);
    free(d);
}

void wsjtx_jt65decode_demod64a(const float *s3, int *mrsym, int *mrprob,
    int *mr2sym, int *mr2prob, int *ntest, int *nlow)
{
    int i, j;

    /* Upstream also averages the spectra for an unused metric. */
    for (j = 0; j < 63; j++) {
        double s1 = -1.0e30;
        double psum = 0.0;
        double s2 = -1.0e30;
        double p1, p2;
        int i1 = 0, i2 = 0;

        for (i = 0; i < 64; i++) {
            psum += s3[j * 64 + i];
            if (s3[j * 64 + i] > s1) {
                s1 = s3[j * 64 + i];
                i1 = i;
            }
        }
        if (psum == 0.0)
            psum = 1.0e-6;
        for (i = 0; i < 64; i++) {
            if (i != i1 && s3[j * 64 + i] > s2) {
                s2 = s3[j * 64 + i];
                i2 = i;
            }
        }
        p1 = s1 / psum;
        p2 = s2 / psum;
        mrsym[j] = i1;
        mr2sym[j] = i2;
        mrprob[j] = (int)(255.999 * p1);
        mr2prob[j] = (int)(255.999 * p2);
    }
    *nlow = 0;
    for (j = 0; j < 63; j++) {
        if (mrprob[j] <= 5)
            (*nlow)++;
    }
    *ntest = 0;
    for (j = 0; j < 63; j++)
        *ntest += mrprob[j];
}

void wsjtx_jt65decode_chkhist(const int *mrsym, int *nmax, int *ipk)
{
    int hist[64] = { 0 };
    int i, j;

    for (j = 0; j < 63; j++)
        hist[mrsym[j]]++;
    *nmax = 0;
    *ipk = 1;
    for (i = 0; i < 64; i++) {
        if (hist[i] > *nmax) {
            *nmax = hist[i];
            *ipk = i + 1;
        }
    }
}

/* Candidate score from getpp: mean power under the mapped tones. */
static float jt65decode_pp(const float *s3a, const int *workdat)
{
    int a[63];
    float psum = 0.0f;
    int j;

    for (j = 0; j < 63; j++)
        a[j] = workdat[62 - j];
    wsjtx_jt65code_interleave(a, 1);
    wsjtx_jt65code_gray(a, 63, 1);
    for (j = 0; j < 63; j++)
        psum += s3a[j * 64 + a[j]];
    return psum / 63.0f;
}

void wsjtx_jt65decode_ftrsd(wsjtx_jt65decode_t *d, const int *mrsym,
    const int *mrprob, const int *mr2sym, const int *mr2prob,
    const float *s3a, const int *ap, int ntrials, int *correct,
    int *param, int *ntry)
{
    int rxdat[63], rxprob[63], rxdat2[63], rxprob2[63];
    int workdat[63], indexes[63], probs[63], era_pos[51], thresh0[63];
    int nhard_min = 32768, nsoft_min = 32768, ntotal_min = 32768;
    int ncandidates = 0, nera_best = 0, nsum = 0;
    unsigned int nseed = 1;
    float pp1 = 0.0f, pp2 = 0.0f;
    int i, j, k;

    for (i = 0; i < 9; i++)
        param[i] = 0;
    for (i = 0; i < 63; i++) {
        rxdat[i] = mrsym[62 - i];
        rxprob[i] = mrprob[62 - i];
        rxdat2[i] = mr2sym[62 - i];
        rxprob2[i] = mr2prob[62 - i];
    }
    for (i = 0; i < 12; i++) {
        if (ap[i] >= 0) {
            rxdat[11 - i] = ap[i];
            rxprob2[11 - i] = -1;
        }
    }
    for (i = 0; i < 63; i++) {
        indexes[i] = i;
        probs[i] = rxprob[i];
    }
    for (i = 1; i <= 62; i++) {
        for (k = 0; k < 63 - i; k++) {
            if (probs[k] < probs[k + 1]) {
                int tmp = probs[k];

                probs[k] = probs[k + 1];
                probs[k + 1] = tmp;
                tmp = indexes[k];
                indexes[k] = indexes[k + 1];
                indexes[k + 1] = tmp;
            }
        }
    }
    memset(era_pos, 0, sizeof(era_pos));
    memcpy(workdat, rxdat, sizeof(rxdat));
    if (decode_rs_int(d->rs, workdat, era_pos, 0, 1) >= 0) {
        int nhard = 0;

        for (i = 0; i < 63; i++) {
            if (workdat[i] != rxdat[i])
                nhard++;
        }
        memcpy(correct, workdat, sizeof(workdat));
        param[0] = 0;
        param[1] = nhard;
        param[2] = 0;
        param[3] = 0;
        param[4] = 0;
        param[5] = 0;
        param[7] = 1000 * 1000;
        *ntry = 0;
        return;
    }
    for (i = 0; i < 63; i++) {
        nsum += rxprob[i];
        j = indexes[62 - i];
        if (rxprob2[j] >= 0) {
            float ratio = (float)rxprob2[j] / ((float)rxprob[j] + 0.01f);
            int ii = (int)(7.999 * ratio);
            int jj = (62 - i) / 8;

            thresh0[i] = (int)(1.3 * ftrsd_perr[ii][jj]);
        } else {
            thresh0[i] = 0;
        }
    }
    if (nsum <= 0)
        return;
    for (k = 1; k <= ntrials; k++) {
        int numera = 0;

        memset(era_pos, 0, sizeof(era_pos));
        memcpy(workdat, rxdat, sizeof(rxdat));
        for (i = 0; i < 63; i++) {
            int ir;

            j = indexes[62 - i];
            nseed = nseed * 1103515245u + 12345u;
            ir = (int)((nseed / 65536u) % 32768u);
            ir = (100 * ir) / 32768;
            if (ir < thresh0[i] && numera < 51) {
                era_pos[numera] = j;
                numera++;
            }
        }
        /* Syndrome caching skipped: same data decodes identically. */
        if (decode_rs_int(d->rs, workdat, era_pos, numera, 1) >= 0) {
            float pp = jt65decode_pp(s3a, workdat);
            int nhard = 0, nsoft = 0, ntotal;

            ncandidates++;
            for (i = 0; i < 63; i++) {
                if (workdat[i] != rxdat[i]) {
                    nhard++;
                    if (workdat[i] != rxdat2[i])
                        nsoft += rxprob[i];
                }
            }
            nsoft = 63 * nsoft / nsum;
            ntotal = nsoft + nhard;
            if (pp > pp1) {
                pp2 = pp1;
                pp1 = pp;
                nsoft_min = nsoft;
                nhard_min = nhard;
                ntotal_min = ntotal;
                memcpy(correct, workdat, sizeof(workdat));
                nera_best = numera;
                *ntry = k;
            } else if (pp > pp2 && pp != pp1) {
                pp2 = pp;
            }
            if (nhard_min <= 41 && ntotal_min <= 71)
                break;
        }
        if (k == ntrials)
            *ntry = k;
    }
    param[0] = ncandidates;
    param[1] = nhard_min;
    param[2] = nsoft_min;
    param[3] = nera_best;
    param[4] = pp1 > 0.0f ? (int)(1000.0f * pp2 / pp1) : 0;
    param[5] = ntotal_min;
    param[6] = *ntry;
    param[7] = (int)(1000.0f * pp2);
    param[8] = (int)(1000.0f * pp1);
    if (param[0] == 0)
        param[2] = -1;
}

void wsjtx_jt65decode_decode65b(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int ntrials,
    int naggressive, wsjtx_jt65decode_result_t *res)
{
    float s3[63 * 64];
    int mrsym[63], mrprob[63], mr2sym[63], mr2prob[63];
    int correct[63], ap[12];
    float base;
    int ntest, nlow, nfail = 0, ipk, ncount, ntry;
    int i, j;

    for (j = 0; j < 63; j++) {
        int k = nflip < 0 ? pat->mdat2[j] : pat->mdat[j];

        for (i = 0; i < 64; i++)
            s3[j * 64 + i] = s2[(k - 1) * 66 + i + 2];
    }
    res->qual = 0.0f;
    res->nft = 0;
    res->nhist = 0;
    memset(res->decoded, ' ', 22);
    res->decoded[22] = '\0';
    memset(res->chansym, 0, sizeof(res->chansym));
    base = wsjtx_jt65sync_pctile(s3, 63 * 64, 50);
    for (i = 0; i < 63 * 64; i++)
        s3[i] /= base;
    memcpy(res->s3a, s3, sizeof(s3));
    for (;;) {
        wsjtx_jt65decode_demod64a(s3, mrsym, mrprob, mr2sym, mr2prob,
            &ntest, &nlow);
        wsjtx_jt65decode_chkhist(mrsym, &res->nhist, &ipk);
        if (res->nhist < 20)
            break;
        nfail++;
        base = wsjtx_jt65sync_pctile(s3, 63 * 64, 50);
        for (j = 0; j < 63; j++)
            s3[j * 64 + ipk - 1] = base;
        if (nfail > 30) {
            ncount = -1;
            goto suppress;
        }
    }
    wsjtx_jt65code_gray(mrsym, 63, -1);
    wsjtx_jt65code_interleave(mrsym, -1);
    wsjtx_jt65code_interleave(mrprob, -1);
    wsjtx_jt65code_gray(mr2sym, 63, -1);
    wsjtx_jt65code_interleave(mr2sym, -1);
    wsjtx_jt65code_interleave(mr2prob, -1);
    for (i = 0; i < 12; i++)
        ap[i] = -1;
    ntry = 0;
    wsjtx_jt65decode_ftrsd(d, mrsym, mrprob, mr2sym, mr2prob, s3, ap,
        ntrials, correct, res->param, &ntry);
    res->qual = 0.001f * res->param[7];
    {
        int ntotal = res->param[5];
        float rtt = 0.001f * res->param[4];
        int nd0 = 81;
        float r0 = 0.87f;

        if (naggressive == 10) {
            nd0 = 83;
            r0 = 0.90f;
        }
        if (ntotal <= nd0 && rtt <= r0)
            res->nft = 1;
    }
    ncount = -1;
    memset(res->decoded, ' ', 22);
    if (res->nft > 0) {
        int dat4[12];

        for (i = 0; i < 12; i++)
            dat4[i] = correct[11 - i];
        for (i = 0; i < 63; i++)
            res->chansym[i] = correct[62 - i];
        wsjtx_jt65code_interleave(res->chansym, 1);
        wsjtx_jt65code_gray(res->chansym, 63, 1);
        wsjtx_jt65code_unpack(code, dat4, res->decoded);
        ncount = 0;
        if (nflip < 0 && (dat4[9] & 8) != 0)
            ncount = -1;
    }
suppress:
    if (memcmp(res->decoded, "000AAA ", 7) == 0 ||
        memcmp(res->decoded, "0L6MWK ", 7) == 0)
        ncount = -1;
    if (ncount < 0) {
        res->nft = 0;
        memset(res->decoded, ' ', 22);
        res->decoded[22] = '\0';
    }
}
