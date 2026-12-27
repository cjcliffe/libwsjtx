/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144demod.h>
#include <wsjtx/msk144lpd.h>
#include <wsjtx/msk144slot.h>
#include <wsjtx/msk144spd.h>
#include <wsjtx/msk144sync.h>

/* Block slot ported from WSJT-X lib/mskrtd.f90 and
 * lib/update_recent_shmsgs, composing the sync,
 * demodulator, and ping decoder units. Signal quality
 * stays out: its corrections never reach the report
 * line. The short-list hashes start at the
 * updated-empty value rather than unassigned. */

static const int msk_iavpat[4][8] = {
    { 1, 1, 1, 1, 0, 0, 0, 0 },
    { 0, 0, 1, 1, 1, 1, 0, 0 },
    { 1, 1, 1, 1, 1, 0, 0, 0 },
    { 1, 1, 1, 1, 1, 1, 1, 0 },
};

static const float msk_xmc[4] = { 2.0f, 4.5f, 2.5f, 3.5f };

struct wsjtx_msk144slot {
    wsjtx_msk144sync_t *sync;
    wsjtx_msk144demod_t *demod;
    wsjtx_msk144spd_t *spd;
    wsjtx_msk144lpd_t *lpd;
    float *d;
    wsjtx_complex_f *cdat;
    int first;
    float tsec0;
    int nutc00;
    float pnoise;
    int nsnrlast;
    int nsnrlastswl;
    int nhasharray[WSJTX_JT77_MAXRECENT][WSJTX_JT77_MAXRECENT];
    char recent_shmsgs[5][37];
    int nshmem;
    char msglast[37];
    char msglastswl[37];
    char mycall13[13];
    char dxcall13[13];
};

wsjtx_msk144slot_t *wsjtx_msk144slot_alloc(void)
{
    wsjtx_msk144slot_t *slot =
        (wsjtx_msk144slot_t *)calloc(1, sizeof(*slot));

    if (slot == NULL)
        return NULL;
    slot->sync = wsjtx_msk144sync_alloc();
    slot->demod = wsjtx_msk144demod_alloc();
    slot->spd = wsjtx_msk144spd_alloc();
    slot->lpd = wsjtx_msk144lpd_alloc();
    slot->d = (float *)malloc(
        (size_t)WSJTX_MSK144SYNC_NFFT * sizeof(float));
    slot->cdat = (wsjtx_complex_f *)malloc(
        (size_t)WSJTX_MSK144SYNC_NFFT *
        sizeof(wsjtx_complex_f));
    if (slot->sync == NULL || slot->demod == NULL ||
        slot->spd == NULL || slot->lpd == NULL ||
        slot->d == NULL || slot->cdat == NULL) {
        wsjtx_msk144slot_free(slot);
        return NULL;
    }
    slot->first = 1;
    return slot;
}

void wsjtx_msk144slot_free(wsjtx_msk144slot_t *slot)
{
    if (slot == NULL)
        return;
    wsjtx_msk144sync_free(slot->sync);
    wsjtx_msk144demod_free(slot->demod);
    wsjtx_msk144spd_free(slot->spd);
    wsjtx_msk144lpd_free(slot->lpd);
    free(slot->d);
    free(slot->cdat);
    free(slot);
}

void wsjtx_msk144slot_decode(wsjtx_msk144slot_t *slot,
    wsjtx_jt77code_t *code, const int16_t *id2, int nutc0,
    float tsec, int ntol, int nrxfreq, int ndepth,
    const char *mycall, const char *hiscall, int bshmsg,
    int btrain, int bswl, char *line)
{
    char mc[12], hc[12];
    char msgreceived[37];
    char decsym[4];
    wsjtx_complex_f c[864], ct[864];
    float softbits[144];
    float tframe = (float)864 / 12000.0f;
    float fc = (float)nrxfreq;
    float fest = 0.0f, tdec = 0.0f, xmax = 0.0f;
    float pmax, pavg, rms, snr0;
    int nsnr, navg = 0, npat, iavg, ipk, is, ic0;
    int iavmask[8], npkloc[2];
    int nsyncsuccess = 0, ndecodesuccess = 0;
    int bshdecode = 0;
    size_t mclen, hclen;
    int i, j;

    memset(mc, ' ', sizeof(mc));
    memset(hc, ' ', sizeof(hc));
    mclen = strlen(mycall);
    hclen = strlen(hiscall);
    if (mclen > 12)
        mclen = 12;
    if (hclen > 12)
        hclen = 12;
    memcpy(mc, mycall, mclen);
    memcpy(hc, hiscall, hclen);
    line[0] = '\0';
    memset(msgreceived, ' ', sizeof(msgreceived));
    if (slot->first) {
        slot->first = 0;
        slot->tsec0 = -1.0f;
        slot->nutc00 = -1;
        slot->pnoise = -1.0f;
        memset(slot->recent_shmsgs, ' ',
            sizeof(slot->recent_shmsgs));
        slot->nshmem = 0;
        memset(slot->msglast, ' ', sizeof(slot->msglast));
        memset(slot->msglastswl, ' ',
            sizeof(slot->msglastswl));
        slot->nsnrlast = -99;
        slot->nsnrlastswl = -99;
        memset(slot->mycall13, ' ', sizeof(slot->mycall13));
        memset(slot->dxcall13, ' ', sizeof(slot->dxcall13));
        memcpy(slot->mycall13, mc, 12);
        memcpy(slot->dxcall13, hc, 12);
        for (i = 0; i < WSJTX_JT77_MAXRECENT; i++) {
            for (j = 0; j < WSJTX_JT77_MAXRECENT; j++)
                slot->nhasharray[i][j] = -1;
        }
    }
    if (memcmp(mc, slot->mycall13, 12) != 0 ||
        memcmp(hc, slot->dxcall13, 12) != 0)
        slot->first = 1;
    if (slot->nutc00 != nutc0 || tsec < slot->tsec0) {
        slot->nutc00 = nutc0;
        memset(slot->msglast, ' ', sizeof(slot->msglast));
        memset(slot->msglastswl, ' ',
            sizeof(slot->msglastswl));
        slot->nsnrlast = -99;
        slot->nsnrlastswl = -99;
    }
    {
        float sum = 0.0f;

        for (i = 0; i < WSJTX_MSK144SLOT_NZ; i++) {
            slot->d[i] = (float)id2[i];
            sum += slot->d[i] * slot->d[i];
        }
        rms = sqrtf(sum / (float)WSJTX_MSK144SLOT_NZ);
    }
    if (rms < 1.0f)
        goto done;
    {
        float fac = 1.0f / rms;

        for (i = 0; i < WSJTX_MSK144SLOT_NZ; i++)
            slot->d[i] *= fac;
    }
    for (i = WSJTX_MSK144SLOT_NZ; i < WSJTX_MSK144SYNC_NFFT;
        i++)
        slot->d[i] = 0.0f;
    wsjtx_msk144sync_analytic(slot->sync, slot->d,
        WSJTX_MSK144SLOT_NZ, slot->cdat);
    pmax = -99.0f;
    pavg = 0.0f;
    for (i = 0; i < 8; i++) {
        float pow = 0.0f;

        for (j = 0; j < 864; j++)
            pow += wsjtx_cabs2(slot->cdat[i * 864 + j]);
        pow *= rms * rms;
        if (pow > pmax)
            pmax = pow;
        pavg += pow;
    }
    pavg /= 8.0f;
    wsjtx_msk144lpd_decode(slot->lpd, code, slot->cdat,
        8 * 864, ntol, &ndecodesuccess, msgreceived, fc,
        &fest, &tdec, &navg, ct, softbits);
    if (ndecodesuccess == 0 && (bshmsg || bswl)) {
        wsjtx_msk144spd_decode(slot->spd, code, slot->cdat,
            8 * 864, ntol, mycall, hiscall, bswl,
            slot->nhasharray, &ndecodesuccess, msgreceived,
            fc, &fest, &tdec, &navg);
        if (ndecodesuccess >= 1)
            bshdecode = 1;
    }
    if (ndecodesuccess >= 1) {
        tdec = tsec + tdec;
        goto decoded;
    }
    npat = 4;
    if (ndepth == 1)
        npat = 0;
    if (ndepth == 2)
        npat = 2;
    for (iavg = 0; iavg < npat; iavg++) {
        float deltaf;

        navg = 0;
        for (i = 0; i < 8; i++) {
            iavmask[i] = msk_iavpat[iavg][i];
            navg += iavmask[i];
        }
        deltaf = 10.0f / (float)navg;
        wsjtx_msk144sync_search(slot->sync, slot->cdat, 8,
            ntol, deltaf, iavmask, 2, fc, &fest, npkloc,
            &nsyncsuccess, &xmax, c);
        if (nsyncsuccess == 0)
            continue;
        for (ipk = 0; ipk < 2; ipk++) {
            for (is = 1; is <= 3; is++) {
                ic0 = npkloc[ipk];
                if (is == 2)
                    ic0 = (ic0 - 1 > 1) ? ic0 - 1 : 1;
                if (is == 3)
                    ic0 = (ic0 + 1 < 864) ? ic0 + 1 : 864;
                for (i = 0; i < 864; i++)
                    ct[i] = c[(i + ic0 - 1) % 864];
                wsjtx_msk144demod_demod(slot->demod, code, ct,
                    softbits, msgreceived, &ndecodesuccess);
                if (ndecodesuccess > 0) {
                    tdec = tsec + msk_xmc[iavg] * tframe;
                    goto decoded;
                }
            }
        }
    }
    memset(msgreceived, ' ', sizeof(msgreceived));
    if (slot->pnoise < 0.0f) {
        slot->pnoise = pavg;
    } else if (pavg > slot->pnoise) {
        slot->pnoise = 0.9f * slot->pnoise + 0.1f * pavg;
    } else if (pavg < slot->pnoise) {
        slot->pnoise = pavg;
    }
    goto done;
decoded:
    if (slot->pnoise > 0.0f)
        snr0 = 10.0f * log10f(pmax / slot->pnoise - 1.0f);
    else
        snr0 = 0.0f;
    nsnr = (int)roundf(snr0);
    memcpy(decsym, btrain ? " ^  " : " &  ", 4);
    if (nsnr < -8)
        nsnr = -8;
    if (nsnr > 24)
        nsnr = 24;
    if (ndecodesuccess == 1 &&
        (memcmp(msgreceived, slot->msglast, 37) != 0 ||
        nsnr > slot->nsnrlast || tsec < slot->tsec0)) {
        memcpy(slot->msglast, msgreceived, 37);
        slot->nsnrlast = nsnr;
        if (!bshdecode) {
            wsjtx_msk144spd_update_hashes(slot->spd, code,
                slot->nhasharray);
        }
        snprintf(line, WSJTX_MSK144SLOT_LINE_LEN,
            "%06d%4d%5.1f%5d%.4s%.37s", nutc0, nsnr, tdec,
            (int)roundf(fest), decsym, msgreceived);
    } else if (bswl && ndecodesuccess >= 2) {
        int seenb4 = 0;

        for (i = 0; i < slot->nshmem; i++) {
            if (memcmp(msgreceived, slot->recent_shmsgs[i],
                37) == 0)
                seenb4 = 1;
        }
        if (slot->nshmem < 5) {
            memcpy(slot->recent_shmsgs[slot->nshmem],
                msgreceived, 37);
            slot->nshmem++;
        } else {
            for (i = 0; i < 4; i++) {
                memcpy(slot->recent_shmsgs[i],
                    slot->recent_shmsgs[i + 1], 37);
            }
            memcpy(slot->recent_shmsgs[4], msgreceived, 37);
        }
        if (seenb4 &&
            (memcmp(msgreceived, slot->msglastswl, 37) != 0 ||
            nsnr > slot->nsnrlastswl || tsec < slot->tsec0) &&
            nsnr > -6) {
            memcpy(slot->msglastswl, msgreceived, 37);
            slot->nsnrlastswl = nsnr;
            snprintf(line, WSJTX_MSK144SLOT_LINE_LEN,
                "%06d%4d%5.1f%5d%.4s%.37s", nutc0, nsnr, tdec,
                (int)roundf(fest), decsym, msgreceived);
        }
    }
done:
    slot->tsec0 = tsec;
    (void)xmax;
}
