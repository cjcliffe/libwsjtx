/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fst4ap.h>
#include <wsjtx/fst4code.h>
#include <wsjtx/fst4decode.h>
#include <wsjtx/fst4demod.h>
#include <wsjtx/fst4slot.h>
#include <wsjtx/fst4sync.h>
#include <wsjtx/jt77code.h>

struct wsjtx_fst4slot {
    wsjtx_jt77code_t *jc;
    wsjtx_fst4code_t *fc;
    wsjtx_fst4sync_t *fs;
    wsjtx_fst4demod_t *fd;
    wsjtx_fst4decode_t *dd;
};

wsjtx_fst4slot_t *wsjtx_fst4slot_alloc(void)
{
    wsjtx_fst4slot_t *s;

    s = (wsjtx_fst4slot_t *)calloc(1, sizeof(*s));
    if (s == NULL)
        return NULL;
    s->jc = wsjtx_jt77code_alloc();
    s->fc = wsjtx_fst4code_alloc();
    s->fs = wsjtx_fst4sync_alloc();
    s->fd = wsjtx_fst4demod_alloc();
    if (s->jc == NULL || s->fc == NULL || s->fs == NULL ||
        s->fd == NULL) {
        wsjtx_fst4slot_free(s);
        return NULL;
    }
    s->dd = wsjtx_fst4decode_alloc(s->fc);
    if (s->dd == NULL) {
        wsjtx_fst4slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_fst4slot_free(wsjtx_fst4slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fst4decode_free(s->dd);
    wsjtx_fst4demod_free(s->fd);
    wsjtx_fst4sync_free(s->fs);
    wsjtx_fst4code_free(s->fc);
    wsjtx_jt77code_free(s->jc);
    free(s);
}

int wsjtx_fst4slot_nmax(int ntrperiod)
{
    switch (ntrperiod) {
    case 15:
    case 30:
    case 60:
    case 120:
    case 300:
    case 900:
    case 1800:
        return ntrperiod * 12000;
    default:
        return -1;
    }
}

static void fst4slot_calls(const char *call, char c12[12])
{
    size_t n;

    memset(c12, ' ', 12);
    if (call == NULL)
        return;
    n = strlen(call);
    if (n > 12)
        n = 12;
    memcpy(c12, call, n);
}

static int fst4slot_allzero(const int *cw)
{
    int i;

    for (i = 0; i < 240; i++) {
        if (cw[i] == 1)
            return 0;
    }
    return 1;
}

int wsjtx_fst4slot_decode(wsjtx_fst4slot_t *s,
    const int16_t *iwave, const wsjtx_fst4slot_opts_t *opts,
    wsjtx_fst4slot_cb cb, wsjtx_fst4slot_rep_cb rep_cb,
    void *ctx)
{
    static const int ioff[3] = { 0, 1, -1 };
    char my12[12], hi12[12];
    char decodes[WSJTX_FST4SLOT_MAXDEC][37];
    char msg[37], c77[77];
    int apbits[77];
    float bitmetrics[4 * 320];
    float s4[160 * 4];
    float llrs[4 * 240];
    float llr[240];
    int8_t apmask[240];
    int8_t m8[101];
    int m101[101], cw[240], itone[160];
    wsjtx_complex_f *c2;
    int nblock = 4;
    int ndepth, nqso, ntrperiod, nutc, nexp, ntol;
    int lapcqonly, single, looping;
    int nfft2, nss, nsps, nspsec;
    float fs2, baud;
    int jittermax, nb, npct, inb1, inb2, inb;
    int ndecodes, ic, ncand, ijitter;
    int i;

    if (s == NULL || iwave == NULL || opts == NULL ||
        cb == NULL)
        return -1;
    ndepth = opts->ndepth;
    nqso = opts->nqso;
    ntrperiod = opts->ntrperiod;
    nutc = opts->nutc;
    nexp = opts->nexp;
    ntol = opts->ntol;
    lapcqonly = opts->lapcqonly;
    if (ndepth < 1 || ndepth > 3)
        return -1;
    if (nqso < 0 || nqso > 5)
        return -1;
    if (wsjtx_fst4slot_nmax(ntrperiod) < 0)
        return -1;
    fst4slot_calls(opts->mycall, my12);
    fst4slot_calls(opts->hiscall, hi12);
    single = (nexp & 32) != 0;
    if (wsjtx_fst4sync_setup(s->fs, ntrperiod, opts->nfa,
        opts->nfb, opts->nfqso, single,
        opts->emedelay) != 0)
        return -1;
    nss = wsjtx_fst4sync_nss(s->fs);
    nfft2 = wsjtx_fst4sync_nfft2(s->fs);
    nsps = wsjtx_fst4sync_nsps(s->fs);
    nspsec = wsjtx_fst4sync_nspsec(s->fs);
    fs2 = wsjtx_fst4sync_fs2(s->fs);
    baud = wsjtx_fst4sync_baud(s->fs);
    if (wsjtx_fst4demod_setup(s->fd, nss) != 0)
        return -1;
    c2 = (wsjtx_complex_f *)malloc(
        (size_t)nfft2 * sizeof(*c2));
    if (c2 == NULL)
        return -1;
    wsjtx_fst4ap_encode(s->jc, my12, hi12, apbits);
    jittermax = (ndepth == 1) ? 0 : 2;
    nb = nexp / 256 - 3;
    npct = 0;
    if (nb >= 0)
        npct = nb;
    inb1 = 20;
    inb2 = 5;
    if (nb == -1)
        inb2 = 5;
    else if (nb == -2)
        inb2 = 2;
    else if (nb == -3)
        inb2 = 1;
    else
        inb1 = 0;
    looping = (nb < 0);
    ndecodes = 0;
    for (inb = 0; inb <= inb1; inb += inb2) {
        if (looping)
            npct = inb;
        if (looping)
            wsjtx_fst4sync_search_loop(s->fs, iwave, npct,
                ntol);
        else
            wsjtx_fst4sync_search(s->fs, iwave, npct);
        ncand = wsjtx_fst4sync_ncand(s->fs);
        for (ic = 0; ic < ncand; ic++) {
            const wsjtx_fst4sync_cand_t *cd =
                &wsjtx_fst4sync_cands(s->fs)[ic];
            wsjtx_fst4slot_rep_t rep;
            float fc_synced = cd->fc_sync;
            float xdt;
            int isbest = cd->isbest;
            int won = 0;

            xdt = ((float)(isbest - nspsec)) / fs2;
            if (ntrperiod == 15)
                xdt = ((float)isbest -
                    (float)nspsec / 2.0f) / fs2;
            wsjtx_fst4sync_downsample(s->fs, fc_synced, c2);
            rep.inb = inb;
            rep.icand = ic + 1;
            rep.ijitter = 0;
            rep.itry = 0;
            rep.iaptype = 0;
            rep.ntype = 0;
            rep.nhard = -1;
            memset(rep.msg, ' ', 37);
            rep.msg[37] = '\0';
            for (ijitter = 0;
                ijitter <= jittermax && !won; ijitter++) {
                int is0 = isbest + ioff[ijitter];
                int iend = is0 + 160 * nss - 1;
                int nsync_qual = 0, badsync = 0;
                float apmag, best = 0.0f;
                int ntmax, itry;

                if (is0 < 0 || iend > nfft2 - 1)
                    continue;
                memset(bitmetrics, 0, sizeof(bitmetrics));
                wsjtx_fst4demod_demod(s->fd, c2 + is0,
                    bitmetrics, s4, &nsync_qual, &badsync);
                if (badsync)
                    continue;
                wsjtx_fst4demod_llrs(bitmetrics, llrs);
                for (i = 0; i < 240; i++) {
                    float a = llrs[(nblock - 1) * 240 + i];

                    if (a < 0.0f)
                        a = -a;
                    if (a > best)
                        best = a;
                }
                apmag = best * 1.1f;
                ntmax = nblock +
                    wsjtx_fst4ap_npasses(nqso);
                if (lapcqonly)
                    ntmax = nblock + 1;
                if (ndepth == 1)
                    ntmax = nblock;
                for (itry = 1; itry <= ntmax; itry++) {
                    int iaptype = 0, ntype = 0, nhard = -1;
                    int ok = 0, idupe = 0;
                    float dmin = 0.0f;

                    if (itry <= nblock) {
                        memcpy(llr,
                            llrs + (itry - 1) * 240,
                            sizeof(llr));
                        memset(apmask, 0, sizeof(apmask));
                    } else {
                        memcpy(llr,
                            llrs + (nblock - 1) * 240,
                            sizeof(llr));
                        iaptype = wsjtx_fst4ap_iaptype(nqso,
                            itry - nblock, lapcqonly);
                        if (wsjtx_fst4ap_apply(apbits,
                            iaptype, apmag, llr,
                            apmask) == 0)
                            continue;
                    }
                    memset(msg, ' ', sizeof(msg));
                    ntype = wsjtx_fst4decode_decode(s->dd,
                        llr, 91, 2, 3, apmask, m101, cw,
                        &nhard, &dmin);
                    if (fst4slot_allzero(cw)) {
                        nhard = -nhard;
                        continue;
                    }
                    wsjtx_fst4code_unwhiten(m101, c77);
                    ok = wsjtx_jt77code_unpack77(s->jc, c77,
                        1, msg);
                    rep.ijitter = ijitter;
                    rep.itry = itry;
                    rep.iaptype = iaptype;
                    rep.ntype = ntype;
                    rep.nhard = nhard;
                    if (nhard >= 0 && ok) {
                        for (i = 0; i < ndecodes; i++) {
                            if (memcmp(msg, decodes[i],
                                37) == 0)
                                idupe = 1;
                        }
                        memcpy(rep.msg, msg, 37);
                        if (idupe == 0) {
                            float xsnr = 0.0f, fsig;
                            int nsnr = 0;

                            if (ndecodes <
                                WSJTX_FST4SLOT_MAXDEC) {
                                memcpy(decodes[ndecodes],
                                    msg, 37);
                                ndecodes++;
                            }
                            for (i = 0; i < 101; i++)
                                m8[i] = (int8_t)m101[i];
                            wsjtx_fst4code_tones(s->fc, m8,
                                0, itone);
                            wsjtx_fst4decode_snr(ntrperiod,
                                nsps, s4, itone, cd->sbase,
                                &xsnr, &nsnr);
                            fsig = fc_synced - 1.5f * baud;
                            cb(ctx, nutc, cd->detmet, nsnr,
                                xdt, fsig, rep.msg, iaptype,
                                0.0f, ntrperiod, -999.0f,
                                0.0f);
                        }
                        won = 1;
                        break;
                    }
                }
            }
            if (rep_cb != NULL)
                rep_cb(ctx, &rep);
        }
    }
    free(c2);
    return 0;
}
