/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <stdlib.h>
#include <string.h>
#include <wsjtx/ft4ap.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft4demod.h>
#include <wsjtx/ft4slot.h>
#include <wsjtx/ft4sub.h>
#include <wsjtx/ft4sync.h>
#include <wsjtx/jt77code.h>

struct wsjtx_ft4slot {
    wsjtx_ft4sync_t *sync;
    wsjtx_ft4demod_t *demod;
    wsjtx_ft4sub_t *sub;
    wsjtx_ft4code_t *code;
    float dd[WSJTX_FT4SLOT_NMAX];
};

wsjtx_ft4slot_t *wsjtx_ft4slot_alloc(void)
{
    wsjtx_ft4slot_t *s =
        (wsjtx_ft4slot_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->sync = wsjtx_ft4sync_alloc();
    s->demod = wsjtx_ft4demod_alloc();
    s->sub = wsjtx_ft4sub_alloc();
    s->code = wsjtx_ft4code_alloc();
    if (s->sync == NULL || s->demod == NULL ||
        s->sub == NULL || s->code == NULL) {
        wsjtx_ft4slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_ft4slot_free(wsjtx_ft4slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_ft4sync_free(s->sync);
    wsjtx_ft4demod_free(s->demod);
    wsjtx_ft4sub_free(s->sub);
    wsjtx_ft4code_free(s->code);
    free(s);
}

int wsjtx_ft4slot_decode(wsjtx_ft4slot_t *s,
    const int16_t iwave[WSJTX_FT4SLOT_NMAX],
    const wsjtx_ft4slot_opts_t *o,
    wsjtx_ft4slot_decode_cb cb, wsjtx_ft4slot_cand_cb cand_cb,
    void *ctx)
{
    char allmessages[100][37];
    char mycall12[13], hiscall12[13];
    int apbits[174], apmy[28], aphi[28];
    int nsp, dosubtract, ndecodes, n1, pass, i, k;
    size_t ml, hl;

    if (wsjtx_ft4sync_setup(s->sync, o->nfa, o->nfb, 1.18f,
            o->nfqso, 200) != 0)
        return -1;
    for (i = 0; i < WSJTX_FT4SLOT_NMAX; i++)
        s->dd[i] = (float)iwave[i];
    memset(mycall12, ' ', 12);
    memset(hiscall12, ' ', 12);
    mycall12[12] = '\0';
    hiscall12[12] = '\0';
    ml = o->mycall != NULL ? strlen(o->mycall) : 0;
    hl = o->hiscall != NULL ? strlen(o->hiscall) : 0;
    if (ml > 12)
        ml = 12;
    if (hl > 12)
        hl = 12;
    memcpy(mycall12, o->mycall != NULL ? o->mycall : "", ml);
    memcpy(hiscall12, o->hiscall != NULL ? o->hiscall : "",
        hl);
    wsjtx_ft4ap_encode(wsjtx_ft4demod_jc(s->demod), s->code,
        mycall12, hiscall12, apbits, apmy, aphi);
    nsp = o->ndepth == 1 ? 1 : 3;
    dosubtract = o->ndepth != 1;
    ndecodes = 0;
    n1 = 0;
    for (pass = 1; pass <= nsp; pass++) {
        const wsjtx_ft4sync_cand_t *cands;
        int ncand;

        if (pass == 2) {
            if (ndecodes == 0)
                break;
            n1 = ndecodes;
        }
        if (pass == 3 && ndecodes - n1 == 0)
            break;
        wsjtx_ft4sync_symspec_f(s->sync, s->dd);
        wsjtx_ft4sync_search(s->sync);
        ncand = wsjtx_ft4sync_ncand(s->sync);
        cands = wsjtx_ft4sync_cands(s->sync);
        for (i = 0; i < ncand; i++) {
            float f1 = cands[i].freq;
            float xdt = -999.0f;
            int nhard = -1;
            float dmin = 0.0f;
            int nbadcrc = 1;
            int ipass = -7;
            int iaptype = -7;
            int nsnr = -999;
            float sync = -999.0f;
            float qual = -999.0f;
            char msg37[37];
            int itone[103];

            memset(msg37, ' ', sizeof(msg37));
            wsjtx_ft4demod_decode(s->demod, s->dd,
                pass == 1 && i == 0 ? 1 : 0, o->nqso,
                o->nfqso, o->ndepth, o->lapcqonly,
                o->ncontest, mycall12, hiscall12, apbits,
                apmy, aphi, cands[i].speak, &f1, &xdt,
                &nhard, &dmin, &nbadcrc, &ipass, &iaptype,
                &nsnr, &sync, &qual, msg37, itone);
            if (cand_cb != NULL) {
                wsjtx_ft4slot_cand_t rep;

                rep.pass = pass;
                rep.icand = i + 1;
                rep.sync = cands[i].speak;
                rep.f1g = cands[i].freq;
                rep.f1r = f1;
                rep.xdtr = xdt;
                rep.nhard = nhard;
                rep.nbad = nbadcrc;
                rep.ipass = ipass;
                rep.iap = iaptype;
                rep.nsnr = nsnr;
                rep.dmin = dmin;
                rep.qual = qual;
                memcpy(rep.msg, msg37, 37);
                rep.msg[37] = '\0';
                cand_cb(ctx, &rep);
            }
            if (nbadcrc != 0)
                continue;
            if (dosubtract) {
                float dt =
                    (float)wsjtx_ft4demod_ibest(s->demod) /
                    666.67f;

                wsjtx_ft4sub_subtract(s->sub, s->dd, itone,
                    f1, dt);
            }
            for (k = 0; k < ndecodes; k++) {
                if (memcmp(allmessages[k], msg37, 37) == 0)
                    break;
            }
            if (k < ndecodes)
                continue;
            memcpy(allmessages[ndecodes], msg37, 37);
            ndecodes++;
            if (cb != NULL) {
                char m38[38];

                memcpy(m38, msg37, 37);
                m38[37] = '\0';
                cb(ctx, sync, nsnr, xdt, f1, m38, iaptype,
                    qual);
            }
            if (ndecodes == 100)
                return ndecodes;
        }
    }
    return ndecodes;
}
