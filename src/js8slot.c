/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8demod.h>
#include <wsjtx/js8slot.h>
#include <wsjtx/js8sync.h>

/* Slot driver ported from js8call v2.3.1 lib/js8X_decode.f90. */

#define JS8SLOT_MAXDUPE 100

struct wsjtx_js8slot {
    int nsubmode;
    int nmax;
    int nfft1;
    int nh1;
    float asyncmin;
    float astart;
    float xdbase;
    wsjtx_js8sync_t *sync;
    wsjtx_js8demod_t *demod;
    float *dd;
};

wsjtx_js8slot_t *wsjtx_js8slot_alloc(void)
{
    wsjtx_js8slot_t *s = calloc(1, sizeof(*s));

    if (!s)
        return NULL;
    s->nsubmode = -1;
    s->sync = wsjtx_js8sync_alloc();
    s->demod = wsjtx_js8demod_alloc();
    if (!s->sync || !s->demod) {
        wsjtx_js8slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_js8slot_free(wsjtx_js8slot_t *s)
{
    if (!s)
        return;
    wsjtx_js8sync_free(s->sync);
    wsjtx_js8demod_free(s->demod);
    free(s->dd);
    free(s);
}

int wsjtx_js8slot_setup(wsjtx_js8slot_t *s, int nsubmode)
{
    wsjtx_js8sub_t sub;

    if (!s || !wsjtx_js8_submode(nsubmode, &sub))
        return 0;
    free(s->dd);
    s->dd = NULL;
    s->nsubmode = -1;
    if (!wsjtx_js8demod_setup(s->demod, nsubmode))
        return 0;
    s->nmax = sub.ntxdur * 12000;
    s->dd = calloc((size_t)s->nmax, sizeof(float));
    if (!s->dd)
        return 0;
    s->nfft1 = 2 * sub.nsps;
    s->nh1 = sub.nsps;
    s->asyncmin = (float)sub.asyncmin;
    s->astart = (float)sub.astart;
    s->xdbase = 38.0f;
    if (nsubmode == 0)
        s->xdbase = 40.0f;
    else if (nsubmode == 1)
        s->xdbase = 39.0f;
    else if (nsubmode == 4)
        s->xdbase = 42.0f;
    else if (nsubmode == 8)
        s->xdbase = 36.0f;
    s->nsubmode = nsubmode;
    return 1;
}

int wsjtx_js8slot_nmax(const wsjtx_js8slot_t *s)
{
    return s ? s->nmax : 0;
}

int wsjtx_js8slot_decode(wsjtx_js8slot_t *s,
    const int16_t *iwave, const wsjtx_js8slot_opts_t *opts,
    wsjtx_js8slot_cb cb, wsjtx_js8slot_cand_cb cand_cb,
    void *ctx)
{
    char allmessages[JS8SLOT_MAXDUPE][22];
    int allsnrs[JS8SLOT_MAXDUPE];
    int ifa = opts->nfa, ifb = opts->nfb;
    int npass, ndecodes = 0, n2 = 0, n3 = 0;
    int ipass, icand, i;

    if (!s || !iwave || !opts ||
        opts->nsubmode != s->nsubmode || opts->ndepth < 1)
        return -1;
    if (opts->nagain) {
        ifa = opts->nfqso - 10;
        ifb = opts->nfqso + 10;
    }
    if (wsjtx_js8sync_setup(s->sync, s->nsubmode, ifa,
        ifb, s->asyncmin, opts->nfqso) != 0)
        return -1;
    if (opts->ndepth == 1)
        npass = 1;
    else if (opts->ndepth == 2)
        npass = 3;
    else
        npass = 4;
    for (i = 0; i < s->nmax; i++)
        s->dd[i] = (float)iwave[i];
    for (ipass = 1; ipass <= npass; ipass++) {
        const wsjtx_js8sync_cand_t *cands;
        const float *sbase;
        /* Upstream forces newdat true on every pass so the
         * downsample refreshes for each candidate. */
        int newdat = 1, ncand, lsubtract;

        if (ipass == 1) {
            lsubtract = 1;
            if (opts->ndepth == 1)
                lsubtract = 0;
        } else if (ipass == 2) {
            n2 = ndecodes;
            if (ndecodes == 0)
                continue;
            lsubtract = 1;
        } else if (ipass == 3) {
            n3 = ndecodes;
            if (ndecodes - n2 == 0)
                continue;
            lsubtract = 1;
        } else {
            if (ndecodes - n3 == 0)
                continue;
            lsubtract = 0;
        }
        wsjtx_js8sync_symspec_f(s->sync, s->dd);
        wsjtx_js8sync_search(s->sync);
        ncand = wsjtx_js8sync_ncand(s->sync);
        cands = wsjtx_js8sync_cands(s->sync);
        sbase = wsjtx_js8sync_sbase(s->sync);
        for (icand = 1; icand <= ncand; icand++) {
            float sync = cands[icand - 1].sync;
            float f1 = cands[icand - 1].freq;
            float xdt = cands[icand - 1].xdt;
            float f1g = f1, xdtg = xdt, xbase;
            float dmin = -99.0f, xsnr = -99.0f;
            int sb, nhard = -1, nbadcrc = 1, iappass = -99;
            int iaptype = -99, nsnr = 0, itone[79], id;
            int ldupe = 0;
            char msg37[37];
            char message[22];

            sb = (int)roundf(f1 /
                (12000.0f / (float)s->nfft1));
            if (sb < 1)
                sb = 1;
            if (sb > s->nh1)
                sb = s->nh1;
            xbase = powf(10.0f, 0.1f *
                (sbase[sb - 1] - s->xdbase));
            memset(msg37, '?', sizeof(msg37));
            wsjtx_js8demod_decode(s->demod, s->dd, newdat,
                opts->nfqso, opts->ndepth, opts->napwid,
                lsubtract, opts->nagain, &iaptype, &f1,
                &xdt, xbase, &nhard, &dmin, &nbadcrc,
                &iappass, msg37, &xsnr, itone);
            memcpy(message, msg37, 22);
            nsnr = (int)roundf(xsnr);
            xdt -= s->astart;
            if (cand_cb != NULL) {
                wsjtx_js8slot_cand_t rep;

                rep.pass = ipass;
                rep.icand = icand;
                rep.sync = sync;
                rep.f1g = f1g;
                rep.xdtg = xdtg;
                rep.f1r = f1;
                rep.xdtr = xdt;
                rep.nhard = nhard;
                rep.nbad = nbadcrc;
                rep.ipass = iappass;
                rep.iap = iaptype;
                rep.nsnr = nsnr;
                rep.dmin = dmin;
                rep.xsnr = xsnr;
                memcpy(rep.msg, msg37, 37);
                rep.msg[37] = '\0';
                cand_cb(ctx, &rep);
            }
            if (nbadcrc == 0) {
                for (id = 0; id < ndecodes; id++) {
                    if (memcmp(message, allmessages[id],
                        22) == 0 && nsnr <= allsnrs[id])
                        ldupe = 1;
                }
                if (!ldupe) {
                    if (ndecodes >= JS8SLOT_MAXDUPE)
                        continue;
                    ndecodes++;
                    memcpy(allmessages[ndecodes - 1],
                        message, 22);
                    allsnrs[ndecodes - 1] = nsnr;
                }
                if (!ldupe && cb != NULL) {
                    char out[38];
                    float qual = 1.0f - ((float)nhard +
                        dmin) / 60.0f;

                    memcpy(out, msg37, 37);
                    out[37] = '\0';
                    cb(ctx, nsnr, xdt, f1, out, iaptype,
                        qual);
                }
            }
        }
    }
    return 0;
}