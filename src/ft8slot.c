/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/ft8ap.h>
#include <wsjtx/ft8demod.h>
#include <wsjtx/ft8slot.h>
#include <wsjtx/ft8sync.h>

#define FT8SLOT_MAXCAND 600
#define FT8SLOT_MAXEARLY 200

struct wsjtx_ft8slot {
    wsjtx_ft8sync_t *sync;
    wsjtx_ft8demod_t *demod;
    float *dd;
    int apsym[58];
    int aph10[10];
};

wsjtx_ft8slot_t *wsjtx_ft8slot_alloc(void)
{
    wsjtx_ft8slot_t *s =
        (wsjtx_ft8slot_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->sync = wsjtx_ft8sync_alloc();
    s->demod = wsjtx_ft8demod_alloc();
    s->dd = (float *)malloc(
        WSJTX_FT8SLOT_NMAX * sizeof(*s->dd));
    if (s->sync == NULL || s->demod == NULL || s->dd == NULL) {
        wsjtx_ft8slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_ft8slot_free(wsjtx_ft8slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_ft8sync_free(s->sync);
    wsjtx_ft8demod_free(s->demod);
    free(s->dd);
    free(s);
}

static void ft8slot_pad12(const char *src, char dst[12])
{
    size_t n;

    memset(dst, ' ', 12);
    if (src == NULL)
        return;
    n = strlen(src);
    if (n > 12)
        n = 12;
    memcpy(dst, src, n);
}

int wsjtx_ft8slot_decode(wsjtx_ft8slot_t *s,
    const int16_t iwave[WSJTX_FT8SLOT_NMAX],
    const wsjtx_ft8slot_opts_t *opts, wsjtx_ft8slot_cb cb,
    wsjtx_ft8slot_cand_cb cand_cb, void *ctx)
{
    char mycall12[12], hiscall12[12];
    char allmessages[FT8SLOT_MAXEARLY][37];
    int ifa = opts->nfa, ifb = opts->nfb;
    float syncmin = 1.3f;
    int npass = 3, ndecodes = 0, n2 = 0;
    int ipass, icand, i;
    const char *mycall = opts->mycall != NULL ? opts->mycall : "";
    const char *hiscall =
        opts->hiscall != NULL ? opts->hiscall : "";
    float dmin = 0.0f, xsnr = 0.0f;
    int iappass = 0, iaptype = 0;

    if (opts->ndepth <= 2)
        syncmin = 1.6f;
    if (opts->ndepth == 1)
        npass = 2;
    if (opts->nagain) {
        ifa = opts->nfqso - 20;
        ifb = opts->nfqso + 20;
    }
    if (wsjtx_ft8sync_setup(s->sync, ifa, ifb, syncmin,
        opts->nfqso, FT8SLOT_MAXCAND) != 0)
        return -1;
    ft8slot_pad12(opts->mycall, mycall12);
    ft8slot_pad12(opts->hiscall, hiscall12);
    wsjtx_ft8ap_encode(wsjtx_ft8demod_jc(s->demod), mycall12,
        hiscall12, opts->ncontest, s->apsym, s->aph10);
    for (i = 0; i < WSJTX_FT8SLOT_NMAX; i++)
        s->dd[i] = (float)iwave[i];
    for (ipass = 1; ipass <= npass; ipass++) {
        const wsjtx_ft8sync_cand_t *cands;
        const float *sbase;
        int newdat = 1, ndeep, ncand;

        if (ipass == 1) {
            ndeep = opts->ndepth;
            if (opts->ndepth == 3)
                ndeep = 2;
        } else if (ipass == 2) {
            n2 = ndecodes;
            if (ndecodes == 0)
                continue;
            ndeep = opts->ndepth;
        } else {
            if (ndecodes - n2 == 0)
                continue;
            ndeep = opts->ndepth;
        }
        wsjtx_ft8sync_symspec_f(s->sync, s->dd);
        wsjtx_ft8sync_search(s->sync);
        ncand = wsjtx_ft8sync_ncand(s->sync);
        cands = wsjtx_ft8sync_cands(s->sync);
        sbase = wsjtx_ft8sync_sbase(s->sync);
        for (icand = 1; icand <= ncand; icand++) {
            float sync = cands[icand - 1].sync;
            float f1 = cands[icand - 1].freq;
            float xdt = cands[icand - 1].xdt;
            float f1g = f1, xdtg = xdt, xbase;
            int nhard, nbadcrc, nsnr;
            int itone[79], id, ldupe = 0;
            char msg37[37];

            xbase = powf(10.0f, 0.1f *
                (sbase[(int)roundf(f1 / 3.125f) - 1] - 40.0f));
            memset(msg37, ' ', sizeof(msg37));
            wsjtx_ft8demod_decode(s->demod, s->dd, newdat,
                opts->nqso, opts->nfqso, opts->nftx, ndeep,
                50, opts->lft8ap, opts->lapcqonly,
                opts->napwid, 1, opts->nagain, opts->ncontest,
                mycall, hiscall, &f1, &xdt, xbase,
                s->apsym, s->aph10, &nhard, &dmin, &nbadcrc,
                &iappass, &iaptype, msg37, &xsnr, itone);
            newdat = 0;
            nsnr = (int)roundf(xsnr);
            if (cand_cb != NULL) {
                wsjtx_ft8slot_cand_t c;

                c.pass = ipass;
                c.icand = icand;
                c.sync = sync;
                c.f1g = f1g;
                c.xdtg = xdtg;
                c.f1r = f1;
                c.xdtr = xdt;
                c.nhard = nhard;
                c.nbad = nbadcrc;
                c.ipass = iappass;
                c.iap = iaptype;
                c.nsnr = nsnr;
                c.dmin = dmin;
                c.xsnr = xsnr;
                memcpy(c.msg, msg37, 37);
                c.msg[37] = '\0';
                cand_cb(ctx, &c);
            }
            xdt -= 0.5f;
            if (nbadcrc == 0) {
                for (id = 0; id < ndecodes; id++) {
                    if (memcmp(msg37, allmessages[id], 37) ==
                        0)
                        ldupe = 1;
                }
                if (!ldupe) {
                    if (ndecodes >= FT8SLOT_MAXEARLY)
                        continue;
                    ndecodes++;
                    memcpy(allmessages[ndecodes - 1], msg37,
                        37);
                }
                if (!ldupe && cb != NULL) {
                    float xd = xdt;
                    float qual =
                        1.0f - (float)(nhard + dmin) / 60.0f;
                    char m38[38];

                    if (opts->emedelay != 0.0f)
                        xd += 2.0f;
                    memcpy(m38, msg37, 37);
                    m38[37] = '\0';
                    cb(ctx, sync, nsnr, xd, f1, m38, iaptype,
                        qual);
                }
            }
        }
    }
    return 0;
}
