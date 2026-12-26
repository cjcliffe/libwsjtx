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
#include <wsjtx/fst4wdecode.h>
#include <wsjtx/jt77code.h>

struct wsjtx_fst4slot {
    wsjtx_jt77code_t *jc;
    wsjtx_fst4code_t *fc;
    wsjtx_fst4sync_t *fs;
    wsjtx_fst4demod_t *fd;
    wsjtx_fst4decode_t *dd;
    wsjtx_fst4wdecode_t *wd;
    char seen[WSJTX_FST4SLOT_MAXWCALLS]
        [WSJTX_FST4SLOT_WCALLEN + 1];
    int nseen;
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
    s->wd = wsjtx_fst4wdecode_alloc(s->fc);
    if (s->wd == NULL) {
        wsjtx_fst4slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_fst4slot_free(wsjtx_fst4slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fst4wdecode_free(s->wd);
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

int wsjtx_fst4slot_nwcalls(const wsjtx_fst4slot_t *s)
{
    if (s == NULL)
        return -1;
    return s->nseen;
}

const char *wsjtx_fst4slot_wcall(const wsjtx_fst4slot_t *s,
    int i)
{
    if (s == NULL || i < 0 || i >= s->nseen)
        return NULL;
    return s->seen[i];
}

static int fst4slot_seed(wsjtx_fst4slot_t *s,
    const char *const *seen, int nseen)
{
    int i;

    s->nseen = 0;
    if (nseen < 0)
        return -1;
    if (nseen == 0)
        return 0;
    if (seen == NULL)
        return -1;
    for (i = 0; i < nseen &&
        s->nseen < WSJTX_FST4SLOT_MAXWCALLS; i++) {
        const char *e = seen[i];
        size_t n;

        if (e == NULL)
            return -1;
        while (*e == ' ')
            e++;
        if (*e == '\0')
            break;
        n = strlen(e);
        if (n > WSJTX_FST4SLOT_WCALLEN)
            n = WSJTX_FST4SLOT_WCALLEN;
        memcpy(s->seen[s->nseen], e, n);
        s->seen[s->nseen][n] = '\0';
        s->nseen++;
    }
    return 0;
}

static int fst4slot_wpart_eq(const char *entry,
    const char *wpart)
{
    int i;

    for (i = 0; i < WSJTX_FST4SLOT_WCALLEN; i++) {
        char a = entry[i] == '\0' ? ' ' : entry[i];
        char b = wpart[i] == '\0' ? ' ' : wpart[i];

        if (a != b)
            return 0;
    }
    return 1;
}

static void fst4slot_learn(wsjtx_fst4slot_t *s,
    const char msg[37])
{
    char wpart[WSJTX_FST4SLOT_WCALLEN + 1];
    int i1, i2, i;

    for (i1 = 0; i1 < 37 && msg[i1] != ' '; i1++)
        ;
    if (i1 == 37)
        i2 = 0;
    else {
        i2 = i1 + 1;
        while (i2 < 37 && msg[i2] != ' ')
            i2++;
        if (i2 == 37)
            i2 = i1 + 1;
        else
            i2++;
    }
    for (i = i2; i > 0 && msg[i - 1] == ' '; i--)
        ;
    if (i > WSJTX_FST4SLOT_WCALLEN)
        i = WSJTX_FST4SLOT_WCALLEN;
    memcpy(wpart, msg, (size_t)i);
    wpart[i] = '\0';
    for (i = 0; wpart[i] != '\0'; i++) {
        if (wpart[i] == '/' || wpart[i] == '<')
            return;
    }
    for (i = 0; i < s->nseen; i++) {
        if (fst4slot_wpart_eq(s->seen[i], wpart))
            return;
    }
    if (s->nseen < WSJTX_FST4SLOT_MAXWCALLS) {
        memcpy(s->seen[s->nseen], wpart, strlen(wpart) + 1);
        s->nseen++;
        return;
    }
    for (i = 0; i + 1 < WSJTX_FST4SLOT_MAXWCALLS; i++)
        memcpy(s->seen[i], s->seen[i + 1],
            WSJTX_FST4SLOT_WCALLEN + 1);
    memcpy(s->seen[WSJTX_FST4SLOT_MAXWCALLS - 1], wpart,
        strlen(wpart) + 1);
}

static void fst4slot_hash22(const char c77[77], char msg[37])
{
    char out[37];
    int i1, i, n22 = 0, n = 0;

    for (i1 = 0; i1 < 37 && msg[i1] != ' '; i1++)
        ;
    for (i = 0; i < 22; i++)
        n22 = n22 * 2 + (c77[i] == '1' ? 1 : 0);
    out[n++] = '<';
    for (i = 1000000; i > 0; i /= 10)
        out[n++] = (char)('0' + (n22 / i) % 10);
    out[n++] = '>';
    out[n++] = ' ';
    for (i = i1 + 1; i < 37 && n < 37; i++)
        out[n++] = msg[i];
    while (n > 10 && out[n - 1] == ' ')
        n--;
    while (n < 37)
        out[n++] = ' ';
    memcpy(msg, out, 37);
}

static int fst4slot_has(const char msg[37], const char *s)
{
    size_t n = strlen(s);
    size_t i;

    if (n == 0)
        return 1;
    if (n > 37)
        return 0;
    for (i = 0; i + n <= 37; i++) {
        if (memcmp(msg + i, s, n) == 0)
            return 1;
    }
    return 0;
}

static void fst4slot_wpack(const int *m74, char c77[77])
{
    static const char suffix[27] = {
        '0', '0', '0', '0', '0', '0', '0', '0', '0', '0',
        '0', '0', '0', '0', '0', '0', '0', '0', '0', '0',
        '0', '1', '1', '0', '0', '0', '0'
    };
    int i;

    for (i = 0; i < 50; i++)
        c77[i] = (m74[i] == 1) ? '1' : '0';
    memcpy(c77 + 50, suffix, 27);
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
    int m74[74];
    wsjtx_complex_f *c2;
    int nblock = 4;
    int ndepth, nqso, ntrperiod, nutc, nexp, ntol;
    int lapcqonly, single, looping, iwspr, lhash, dok50;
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
    iwspr = opts->iwspr;
    lhash = opts->lprinthash22;
    if (ndepth < 1 || ndepth > 3)
        return -1;
    if (nqso < 0 || nqso > 5)
        return -1;
    if (iwspr != 0 && iwspr != 1)
        return -1;
    if (wsjtx_fst4slot_nmax(ntrperiod) < 0)
        return -1;
    if (fst4slot_seed(s, opts->seen, opts->nseen) != 0)
        return -1;
    fst4slot_calls(opts->mycall, my12);
    fst4slot_calls(opts->hiscall, hi12);
    single = (nexp & 32) != 0;
    if (iwspr) {
        if (wsjtx_fst4sync_setup(s->fs, ntrperiod,
            opts->nfqso - ntol, opts->nfqso + ntol,
            opts->nfqso, 1, opts->emedelay) != 0)
            return -1;
    } else if (wsjtx_fst4sync_setup(s->fs, ntrperiod,
        opts->nfa, opts->nfb, opts->nfqso, single,
        opts->emedelay) != 0) {
        return -1;
    }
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
    dok50 = (iwspr && ndepth == 3);
    ndecodes = 0;
    for (inb = 0; inb <= inb1; inb += inb2) {
        if (looping)
            npct = inb;
        if (looping && !iwspr)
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
                if (iwspr) {
                    ntmax = nblock;
                } else {
                    ntmax = nblock +
                        wsjtx_fst4ap_npasses(nqso);
                    if (lapcqonly)
                        ntmax = nblock + 1;
                    if (ndepth == 1)
                        ntmax = nblock;
                }
                for (itry = 1; itry <= ntmax; itry++) {
                    int iaptype = 0, ntype = 0, nhard = -1;
                    int ok = 0, idupe = 0;
                    float dmin = 0.0f;

                    if (iwspr) {
                        memcpy(llr,
                            llrs + (itry - 1) * 240,
                            sizeof(llr));
                        memset(msg, ' ', sizeof(msg));
                        ntype = wsjtx_fst4wdecode_decode(
                            s->wd, llr, 66, 2, 3, m74, cw,
                            &nhard, &dmin);
                        if (nhard >= 0) {
                            if (fst4slot_allzero(cw)) {
                                nhard = -nhard;
                                continue;
                            }
                            fst4slot_wpack(m74, c77);
                            ok = wsjtx_jt77code_unpack77(
                                s->jc, c77, 1, msg);
                            if (lhash && ok &&
                                fst4slot_has(msg, "<...>"))
                                fst4slot_hash22(c77, msg);
                            if (ok && dok50)
                                fst4slot_learn(s, msg);
                        }
                        if (!ok && dok50) {
                            ntype =
                                wsjtx_fst4wdecode_decode(
                                s->wd, llr, 50, 1, 4, m74,
                                cw, &nhard, &dmin);
                            if (fst4slot_allzero(cw)) {
                                nhard = -nhard;
                                continue;
                            }
                            fst4slot_wpack(m74, c77);
                            ok = wsjtx_jt77code_unpack77(
                                s->jc, c77, 1, msg);
                            if (ok) {
                                ok = 0;
                                for (i = 0; i < s->nseen;
                                    i++) {
                                    if (fst4slot_has(msg,
                                        s->seen[i]))
                                        ok = 1;
                                }
                            }
                        }
                    } else {
                        if (itry <= nblock) {
                            memcpy(llr,
                                llrs + (itry - 1) * 240,
                                sizeof(llr));
                            memset(apmask, 0, sizeof(apmask));
                        } else {
                            memcpy(llr,
                                llrs + (nblock - 1) * 240,
                                sizeof(llr));
                            iaptype =
                                wsjtx_fst4ap_iaptype(nqso,
                                itry - nblock, lapcqonly);
                            if (wsjtx_fst4ap_apply(apbits,
                                iaptype, apmag, llr,
                                apmask) == 0)
                                continue;
                        }
                        memset(msg, ' ', sizeof(msg));
                        ntype = wsjtx_fst4decode_decode(
                            s->dd, llr, 91, 2, 3, apmask,
                            m101, cw, &nhard, &dmin);
                        if (fst4slot_allzero(cw)) {
                            nhard = -nhard;
                            continue;
                        }
                        wsjtx_fst4code_unwhiten(m101, c77);
                        ok = wsjtx_jt77code_unpack77(s->jc,
                            c77, 1, msg);
                    }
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
                            if (iwspr) {
                                for (i = 0; i < 74; i++)
                                    m8[i] = (int8_t)m74[i];
                                wsjtx_fst4code_tones(s->fc,
                                    m8, 1, itone);
                            } else {
                                for (i = 0; i < 101; i++)
                                    m8[i] = (int8_t)m101[i];
                                wsjtx_fst4code_tones(s->fc,
                                    m8, 0, itone);
                            }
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
