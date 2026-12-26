/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9decode.h>
#include <wsjtx/jt9demod.h>
#include <wsjtx/jt9slot.h>
#include <wsjtx/jt9sync.h>

/* Slot driver ported from WSJT-X lib/jt9_decode.f90 and
 * the jt9.f90 disk path (wsjtx 967c85a). Counters, the
 * unused gated sync integer, and the unread schk limit
 * stay out; the npts8 block length rides the fixed
 * upstream value. */

struct wsjtx_jt9slot {
    wsjtx_jt65code_t *code;
    wsjtx_jt9sync_t *sync;
    wsjtx_jt9demod_t *demod;
    wsjtx_jt9decode_t *decode;
    float *ss;
    float *ccfred;
    float *red2;
};

wsjtx_jt9slot_t *wsjtx_jt9slot_alloc(void)
{
    wsjtx_jt9slot_t *s =
        (wsjtx_jt9slot_t *)malloc(sizeof(*s));

    if (s == NULL)
        return NULL;
    s->code = NULL;
    s->sync = NULL;
    s->demod = NULL;
    s->decode = NULL;
    s->ss = NULL;
    s->ccfred = NULL;
    s->red2 = NULL;
    s->code = wsjtx_jt65code_alloc();
    s->sync = wsjtx_jt9sync_alloc();
    s->demod = wsjtx_jt9demod_alloc();
    s->decode = wsjtx_jt9decode_alloc();
    s->ss = (float *)malloc((size_t)WSJTX_JT9SYNC_NHSYM *
        WSJTX_JT9SYNC_NSMAX * sizeof(float));
    s->ccfred = (float *)malloc(
        (size_t)WSJTX_JT9SYNC_NSMAX * sizeof(float));
    s->red2 = (float *)malloc(
        (size_t)WSJTX_JT9SYNC_NSMAX * sizeof(float));
    if (s->code == NULL || s->sync == NULL ||
        s->demod == NULL || s->decode == NULL ||
        s->ss == NULL || s->ccfred == NULL ||
        s->red2 == NULL) {
        wsjtx_jt9slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_jt9slot_free(wsjtx_jt9slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_jt65code_free(s->code);
    wsjtx_jt9sync_free(s->sync);
    wsjtx_jt9demod_free(s->demod);
    wsjtx_jt9decode_free(s->decode);
    free(s->ss);
    free(s->ccfred);
    free(s->red2);
    free(s);
}

int wsjtx_jt9slot_decode(wsjtx_jt9slot_t *s, const int16_t *id2,
    int npts, const wsjtx_jt9slot_opts_t *opts,
    wsjtx_jt9slot_cb cb, void *ctx)
{
    static const int nsps = 6912;
    float df3 = 1500.0f / 2048.0f;
    float tstep = 0.5f * nsps / 12000.0f;
    int done[WSJTX_JT9SYNC_NSMAX];
    int ccfok[WSJTX_JT9SYNC_NSMAX];
    int nf0 = 0, nf1, ia, ib, lag1, lag2, ipk, nhsym;
    int nsps8 = nsps / 8;
    float df8 = 1500.0f / nsps8;
    float dblim = wsjtx_jt65sync_db(864.0f / nsps8) - 26.2f;
    int ia1 = 1, ib1 = 1, nqd, newdat = 1, i;

    if (npts < 8 * WSJTX_JT9SLOT_NPTS8)
        return -1;
    if (opts->nmode != 9 && opts->nmode != 65 + 9)
        return -1;
    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
        done[i] = 0;
    nf1 = opts->nfa;
    if (opts->nmode == 65 + 9)
        nf1 = opts->nfsplit;
    ia = (int)roundf((nf1 - nf0) / df3);
    if (ia < 1)
        ia = 1;
    ib = (int)roundf((opts->nfb - nf0) / df3);
    if (ib > WSJTX_JT9SYNC_NSMAX)
        ib = WSJTX_JT9SYNC_NSMAX;
    lag1 = -(int)(2.5f / tstep + 0.9999f);
    lag2 = (int)(5.0f / tstep + 0.9999f);
    nhsym = wsjtx_jt9sync_spectra(s->sync, id2, npts, nsps, 0,
        s->ss);
    wsjtx_jt9sync_search(s->ss, nhsym, lag1, lag2, ia, ib,
        s->ccfred, s->red2, &ipk);
    for (nqd = 1; nqd >= 0; nqd--) {
        int limit = 5000;
        float ccflim = 3.0f, red2lim = 1.6f;
        float fgood = 0.0f;
        int nfa1, nfb1;

        if ((opts->ndepth & 7) == 2) {
            limit = 10000;
            ccflim = 2.7f;
        }
        if ((opts->ndepth & 7) == 3 || nqd == 1) {
            limit = 30000;
            ccflim = 2.5f;
        }
        if (opts->nagain != 0) {
            limit = 100000;
            ccflim = 2.4f;
        }
        for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
            ccfok[i] = 0;
        if (nqd == 1) {
            nfa1 = opts->nfqso - opts->ntol;
            nfb1 = opts->nfqso + opts->ntol;
            ia = (int)roundf((nfa1 - nf0) / df3);
            if (ia < 1)
                ia = 1;
            ib = (int)roundf((nfb1 - nf0) / df3);
            if (ib > WSJTX_JT9SYNC_NSMAX)
                ib = WSJTX_JT9SYNC_NSMAX;
            for (i = ia; i <= ib; i++) {
                ccfok[i - 1] = s->ccfred[i - 1] > ccflim - 2.0f &&
                    s->red2[i - 1] > red2lim - 1.0f;
            }
            ia1 = ia;
            ib1 = ib;
        } else {
            nfa1 = nf1;
            nfb1 = opts->nfb;
            ia = (int)roundf((nfa1 - nf0) / df3);
            if (ia < 1)
                ia = 1;
            ib = (int)roundf((nfb1 - nf0) / df3);
            if (ib > WSJTX_JT9SYNC_NSMAX)
                ib = WSJTX_JT9SYNC_NSMAX;
            for (i = ia; i <= ib; i++) {
                ccfok[i - 1] = s->ccfred[i - 1] > ccflim &&
                    s->red2[i - 1] > red2lim;
            }
            for (i = ia1; i <= ib1; i++)
                ccfok[i - 1] = 0;
        }
        for (i = ia; i <= ib; i++) {
            float f = (i - 1) * df3;

            if (done[i - 1] || !ccfok[i - 1])
                continue;
            if (nqd != 1 &&
                (s->ccfred[i - 1] < ccflim ||
                    fabsf(f - fgood) <= 10.0f * df8))
                continue;
            {
                float fpk = nf0 + df3 * (i - 1);
                float syncpk, snrdb, xdt, freq, drift, a3, schk;
                float sync;
                int8_t sym[WSJTX_JT9DEMOD_NSOFT];
                char msg[23];
                int nlim, rc, nsnr, ndrift, iaa, ibb, k;

                rc = wsjtx_jt9demod_softsym(s->demod, id2,
                    WSJTX_JT9SLOT_NPTS8, nsps8, &newdat, fpk,
                    &syncpk, &snrdb, &xdt, &freq, &drift, &a3,
                    &schk, sym);
                if (rc != 0)
                    continue;
                sync = (syncpk + 1.0f) / 4.0f;
                if (nqd == 1 && (sync < 0.5f || schk < 1.0f))
                    continue;
                if (nqd != 1 && (sync < 1.0f || schk < 1.5f))
                    continue;
                wsjtx_jt9decode_jt9fano(s->decode, s->code,
                    sym, limit, &nlim, msg);
                if (sync < 0.0f || snrdb < dblim - 2.0f)
                    sync = 0.0f;
                nsnr = (int)roundf(snrdb);
                ndrift = (int)roundf(drift / df3);
                for (k = 0; k < 22; k++) {
                    if (msg[k] != ' ')
                        break;
                }
                if (k == 22)
                    continue;
                if (cb != NULL) {
                    cb(ctx, sync, nsnr, xdt, freq, ndrift,
                        msg);
                }
                iaa = i - 1 < 1 ? 1 : i - 1;
                ibb = i + 22 > WSJTX_JT9SYNC_NSMAX ?
                    WSJTX_JT9SYNC_NSMAX : i + 22;
                fgood = f;
                for (k = iaa; k <= ibb; k++) {
                    ccfok[k - 1] = 0;
                    done[k - 1] = 1;
                }
            }
        }
        if (opts->nagain != 0)
            break;
    }
    return 0;
}
