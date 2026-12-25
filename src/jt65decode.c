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
    int ltext;
    int correct[63];
    char hmsgs[WSJTX_JT65HINT_MAXMSG][23];
    int8_t hsyms[WSJTX_JT65HINT_MAXMSG][63];
    int apbank[WSJTX_JT65AP_NTYPES][WSJTX_JT65AP_NSYM];
};

static void ap_build(wsjtx_jt65decode_t *d, wsjtx_jt65code_t *code,
    const char *mycall, const char *hiscall, const char *hisgrid);
static void hint_pad(char *dst, int n, const char *src);
static int hint_blank(const char *s, int n);

/* A-priori pass counts and one-based message types per QSO
 * state, Tx6 through Tx5. */
static const int ap_npass[6] = { 3, 4, 2, 3, 3, 4 };
static const int ap_ntypes[6][4] = {
    { 1, 2, 6, 0 },
    { 2, 3, 6, 7 },
    { 2, 3, 0, 0 },
    { 3, 4, 5, 0 },
    { 3, 4, 5, 0 },
    { 2, 3, 4, 5 }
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
    d->ltext = 0;
    memset(d->correct, 0, sizeof(d->correct));
    memset(d->apbank, -1, sizeof(d->apbank));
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

static void decode65b_full(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int nadd,
    int ntrials, int naggressive, const wsjtx_jt65hint_opts_t *hint,
    const wsjtx_jt65ap_opts_t *ap,
    wsjtx_jt65decode_result_t *res)
{
    float s3[63 * 64];
    int mrsym[63], mrprob[63], mr2sym[63], mr2prob[63];
    int mrs[63], mrs2[63];
    int apmask[12];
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
    if (ap != NULL && ap->enable)
        ap_build(d, code, ap->mycall, ap->hiscall, ap->hisgrid);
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
            memcpy(res->chansym, d->correct, sizeof(res->chansym));
            goto suppress;
        }
    }
    memcpy(mrs, mrsym, sizeof(mrs));
    memcpy(mrs2, mr2sym, sizeof(mrs2));
    wsjtx_jt65code_gray(mrsym, 63, -1);
    wsjtx_jt65code_interleave(mrsym, -1);
    wsjtx_jt65code_interleave(mrprob, -1);
    wsjtx_jt65code_gray(mr2sym, 63, -1);
    wsjtx_jt65code_interleave(mr2sym, -1);
    wsjtx_jt65code_interleave(mr2prob, -1);
    {
        char my[6];
        int nqso = 0, npass = 1, ipass;

        if (ap != NULL && ap->enable) {
            hint_pad(my, 6, ap->mycall);
            if (!hint_blank(my, 6)) {
                nqso = ap->nqsoprogress;
                if (nqso < 0)
                    nqso = 0;
                if (nqso > 5)
                    nqso = 5;
                npass = 1 + ap_npass[nqso];
            }
        }
        for (ipass = 0; ipass < npass; ipass++) {
            int ntotal, ntype = 0;
            float rtt;
            int nd0 = 81;
            float r0 = 0.87f;

            for (i = 0; i < 12; i++)
                apmask[i] = -1;
            if (ipass > 0) {
                int known = 0;

                ntype = ap_ntypes[nqso][ipass - 1];
                memcpy(apmask, d->apbank[ntype - 1], sizeof(apmask));
                for (i = 0; i < 12; i++) {
                    if (apmask[i] >= 0)
                        known++;
                }
                if (known == 0)
                    continue;
            }
            ntry = 0;
            wsjtx_jt65decode_ftrsd(d, mrsym, mrprob, mr2sym, mr2prob,
                s3, apmask, ntrials, d->correct, res->param, &ntry);
            res->qual = 0.001f * res->param[7];
            ntotal = res->param[5];
            rtt = 0.001f * res->param[4];
            if (naggressive == 10) {
                nd0 = 83;
                r0 = 0.90f;
            }
            if (ntotal <= nd0 && rtt <= r0) {
                res->nft = 1 + (ntype << 2);
                break;
            }
        }
    }
    if (res->nft == 0 && hint != NULL && hint->nhint) {
        wsjtx_jt65hint_result_t hr;
        float qmin = 2.0f - 0.1f * (float)naggressive;

        wsjtx_jt65decode_hint65(d, code, s3, mrs, mrs2, nadd, nflip,
            hint->mycall, hint->hiscall, hint->hisgrid, hint->calls,
            hint->ncalls, &hr);
        res->qual = hr.qual;
        ncount = -1;
        memset(res->decoded, ' ', 22);
        if (hr.qual >= qmin) {
            res->nft = 2;
            memcpy(res->decoded, hr.decoded, 22);
            ncount = 0;
        }
    } else {
        ncount = -1;
        memset(res->decoded, ' ', 22);
        d->ltext = 0;
        if (res->nft > 0) {
            int dat4[12];
            int tmp[63];

            for (i = 0; i < 12; i++)
                dat4[i] = d->correct[11 - i];
            for (i = 0; i < 63; i++)
                tmp[i] = d->correct[62 - i];
            memcpy(d->correct, tmp, sizeof(tmp));
            wsjtx_jt65code_interleave(d->correct, 1);
            wsjtx_jt65code_gray(d->correct, 63, 1);
            wsjtx_jt65code_unpack(code, dat4, res->decoded);
            ncount = 0;
            if ((dat4[9] & 8) != 0)
                d->ltext = 1;
        }
    }
    memcpy(res->chansym, d->correct, sizeof(res->chansym));
    if (nflip < 0 && d->ltext)
        ncount = -1;
suppress:
    if (memcmp(res->decoded, "000AAA ", 7) == 0 ||
        memcmp(res->decoded, "0L6MWK ", 7) == 0)
        ncount = -1;
    if (ncount < 0) {
        res->nft = 0;
        memset(res->decoded, ' ', 22);
        res->decoded[22] = '\0';
    }
    if (res->nft == 1 && res->param[1] < 0)
        memset(res->decoded, ' ', 22);
}

void wsjtx_jt65decode_decode65b(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int ntrials,
    int naggressive, wsjtx_jt65decode_result_t *res)
{
    decode65b_full(d, code, s2, pat, nflip, 0, ntrials,
        naggressive, NULL, NULL, res);
}

void wsjtx_jt65decode_decode65b_hint(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int nadd,
    int ntrials, int naggressive, const wsjtx_jt65hint_opts_t *hint,
    wsjtx_jt65decode_result_t *res)
{
    decode65b_full(d, code, s2, pat, nflip, nadd, ntrials,
        naggressive, hint, NULL, res);
}

void wsjtx_jt65decode_decode65b_ap(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s2,
    const wsjtx_jt65sync_pattern_t *pat, int nflip, int nadd,
    int ntrials, int naggressive, const wsjtx_jt65hint_opts_t *hint,
    const wsjtx_jt65ap_opts_t *ap,
    wsjtx_jt65decode_result_t *res)
{
    decode65b_full(d, code, s2, pat, nflip, nadd, ntrials,
        naggressive, hint, ap, res);
}

static const char hint_rpt[63][5] = {
    "-01", "-02", "-03", "-04", "-05",
    "-06", "-07", "-08", "-09", "-10",
    "-11", "-12", "-13", "-14", "-15",
    "-16", "-17", "-18", "-19", "-20",
    "-21", "-22", "-23", "-24", "-25",
    "-26", "-27", "-28", "-29", "-30",
    "R-01", "R-02", "R-03", "R-04", "R-05",
    "R-06", "R-07", "R-08", "R-09", "R-10",
    "R-11", "R-12", "R-13", "R-14", "R-15",
    "R-16", "R-17", "R-18", "R-19", "R-20",
    "R-21", "R-22", "R-23", "R-24", "R-25",
    "R-26", "R-27", "R-28", "R-29", "R-30",
    "RO", "RRR", "73"
};

static void hint_pad(char *dst, int n, const char *src)
{
    int i, len = 0;

    if (src == NULL)
        src = "";
    while (len < n && src[len] != '\0')
        len++;
    for (i = 0; i < n; i++)
        dst[i] = i < len ? src[i] : ' ';
}

static int hint_blank(const char *s, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        if (s[i] != ' ')
            return 0;
    }
    return 1;
}

static void ap_pack(wsjtx_jt65code_t *code, int *ap, const char *head,
    int hn, const char *mid, const char *tail, int tn)
{
    char msg[23];
    int itype, i;

    memset(msg, ' ', 22);
    msg[22] = '\0';
    memcpy(msg, head, (size_t)hn);
    msg[hn] = ' ';
    memcpy(msg + hn + 1, mid, 6);
    memcpy(msg + hn + 7, tail, (size_t)tn);
    wsjtx_jt65code_pack(code, msg, ap, &itype);
    if (itype != 1) {
        for (i = 0; i < 12; i++)
            ap[i] = -1;
    }
}

/* A-priori bank builder. Upstream rebuilds when the calls or
 * grid change, but never stores the grid, so the bank
 * rebuilds on every enabled call. */
static void ap_build(wsjtx_jt65decode_t *d, wsjtx_jt65code_t *code,
    const char *mycall, const char *hiscall, const char *hisgrid)
{
    static const int cq[4] = { 62, 32, 32, 49 };
    char my[6], hi[6], gr[4];
    int ap[12];
    int i, k;

    for (i = 0; i < WSJTX_JT65AP_NTYPES; i++) {
        for (k = 0; k < WSJTX_JT65AP_NSYM; k++)
            d->apbank[i][k] = -1;
    }
    hint_pad(my, 6, mycall);
    hint_pad(hi, 6, hiscall);
    hint_pad(gr, 4, hisgrid);
    for (i = 0; i < 4; i++)
        d->apbank[0][i] = cq[i];
    if (hint_blank(my, 6))
        return;
    ap_pack(code, ap, my, 6, my, " RRR", 4);
    for (i = 0; i < 4; i++)
        d->apbank[1][i] = ap[i];
    if (hint_blank(hi, 6))
        return;
    ap_pack(code, ap, my, 6, hi, " RRR", 4);
    for (i = 0; i < 9; i++)
        d->apbank[2][i] = ap[i];
    for (i = 0; i < 12; i++)
        d->apbank[3][i] = ap[i];
    ap_pack(code, ap, my, 6, hi, " 73", 3);
    for (i = 0; i < 12; i++)
        d->apbank[4][i] = ap[i];
    if (hint_blank(gr, 4))
        return;
    {
        char tail[5];

        tail[0] = ' ';
        memcpy(tail + 1, gr, 4);
        ap_pack(code, ap, my, 6, hi, tail, 5);
        for (i = 0; i < 12; i++)
            d->apbank[5][i] = ap[i];
        ap_pack(code, ap, "CQ", 2, hi, tail, 5);
        for (i = 0; i < 12; i++)
            d->apbank[6][i] = ap[i];
    }
}

static void hint_bank(wsjtx_jt65decode_t *d, wsjtx_jt65code_t *code,
    const char *mycall, const char *hiscall, const char *hisgrid,
    const wsjtx_jt65hint_call_t *calls, int ncalls, int *nused)
{
    char my[6], hi[6], gr[4];
    char msg[23];
    int dat[12], rev[63];
    int i, m, t, j = 0, itype;

    hint_pad(my, 6, mycall);
    hint_pad(hi, 6, hiscall);
    hint_pad(gr, 4, hisgrid);
    for (i = -1; i <= ncalls; i++) {
        int mz = 2;

        if (i == 0 && hint_blank(hi, 6) && hint_blank(gr, 4))
            continue;
        if (i == -1)
            mz = 1;
        if (i == 0)
            mz = 65;
        for (m = 1; m <= mz; m++) {
            for (t = 0; t < 22; t++)
                msg[t] = ' ';
            msg[22] = '\0';
            if (i == -1) {
                memcpy(msg, "0123456789ABC", 13);
            } else if (i == 0) {
                if (m == 1) {
                    memcpy(msg, my, 6);
                    msg[6] = ' ';
                    memcpy(msg + 7, hi, 6);
                    msg[13] = ' ';
                    memcpy(msg + 14, gr, 4);
                } else if (m == 2) {
                    memcpy(msg, "CQ ", 3);
                    memcpy(msg + 3, hi, 6);
                    msg[9] = ' ';
                    memcpy(msg + 10, gr, 4);
                } else {
                    char rpt[4];

                    hint_pad(rpt, 4, hint_rpt[m - 3]);
                    memcpy(msg, my, 6);
                    msg[6] = ' ';
                    memcpy(msg + 7, hi, 6);
                    msg[13] = ' ';
                    memcpy(msg + 14, rpt, 4);
                }
            } else {
                char call[6], grid[4];

                hint_pad(call, 6, calls[i - 1].call);
                hint_pad(grid, 4, calls[i - 1].grid);
                if (m == 1) {
                    memcpy(msg, my, 6);
                    msg[6] = ' ';
                    memcpy(msg + 7, call, 6);
                    msg[13] = ' ';
                    memcpy(msg + 14, grid, 4);
                } else {
                    memcpy(msg, "CQ ", 3);
                    memcpy(msg + 3, call, 6);
                    msg[9] = ' ';
                    memcpy(msg + 10, grid, 4);
                }
            }
            wsjtx_jt65code_format(msg);
            wsjtx_jt65code_pack(code, msg, dat, &itype);
            wsjtx_jt65code_rs_encode(code, dat, rev);
            wsjtx_jt65code_interleave(rev, 1);
            wsjtx_jt65code_gray(rev, 63, 1);
            memcpy(d->hmsgs[j], msg, 23);
            for (t = 0; t < 63; t++)
                d->hsyms[j][t] = (int8_t)rev[t];
            j++;
        }
    }
    *nused = j;
}

void wsjtx_jt65decode_hint65(wsjtx_jt65decode_t *d,
    wsjtx_jt65code_t *code, const float *s3, const int *mrs,
    const int *mrs2, int nadd, int nflip, const char *mycall,
    const char *hiscall, const char *hisgrid,
    const wsjtx_jt65hint_call_t *calls, int ncalls,
    wsjtx_jt65hint_result_t *res)
{
    char msg00[22];
    float ref0 = 0.0f, u1 = -99.0f, u2 = -99.0f;
    int nused, ipk = 1, ipk2 = 0;
    int k, j;

    if (ncalls < 0 || (ncalls > 0 && calls == NULL))
        ncalls = 0;
    if (ncalls > WSJTX_JT65HINT_MAXCALLS)
        ncalls = WSJTX_JT65HINT_MAXCALLS;
    hint_bank(d, code, mycall, hiscall, hisgrid, calls, ncalls,
        &nused);
    for (j = 0; j < 63; j++)
        ref0 += s3[j * 64 + mrs[j]];
    for (k = 0; k < 22; k++)
        msg00[k] = ' ';
    for (k = 0; k < nused; k++) {
        float psum, ref, p;

        if (k + 1 >= 2 && k + 1 <= 64 && nflip < 0)
            continue;
        if (nflip <= 0 && memcmp(d->hmsgs[k], "CQ ", 3) == 0)
            continue;
        psum = 0.0f;
        ref = ref0;
        for (j = 0; j < 63; j++) {
            int sym = d->hsyms[k][j];

            psum += s3[j * 64 + sym];
            if (sym == mrs[j])
                ref = ref - s3[j * 64 + sym] +
                    s3[j * 64 + mrs2[j]];
        }
        p = psum / ref;
        if (p > u1) {
            if (memcmp(d->hmsgs[k], msg00, 22) != 0) {
                ipk2 = ipk;
                u2 = u1;
            }
            u1 = p;
            ipk = k + 1;
            memcpy(msg00, d->hmsgs[k], 22);
        }
        if (memcmp(d->hmsgs[k], msg00, 22) != 0 && p > u2) {
            u2 = p;
            ipk2 = k + 1;
        }
    }
    res->nused = nused;
    res->ipk = ipk;
    res->ipk2 = ipk2;
    res->u1 = u1;
    res->u2 = u2;
    res->bias = 1.12f * u2 > 0.35f ? 1.12f * u2 : 0.35f;
    if (nadd >= 4)
        res->bias = 1.08f * u2 > 0.45f ? 1.08f * u2 : 0.45f;
    if (nadd >= 8)
        res->bias = 1.04f * u2 > 0.60f ? 1.04f * u2 : 0.60f;
    res->qual = 100.0f * (u1 - res->bias);
    memset(res->decoded, ' ', 22);
    res->decoded[22] = '\0';
    if (res->qual >= 1.0f)
        memcpy(res->decoded, d->hmsgs[ipk - 1], 22);
}

const char (*wsjtx_jt65decode_hint_msgs(
    const wsjtx_jt65decode_t *d))[23]
{
    return d->hmsgs;
}

const int8_t (*wsjtx_jt65decode_hint_syms(
    const wsjtx_jt65decode_t *d))[63]
{
    return d->hsyms;
}

const int (*wsjtx_jt65decode_ap_bank(
    const wsjtx_jt65decode_t *d))[WSJTX_JT65AP_NSYM]
{
    return d->apbank;
}
