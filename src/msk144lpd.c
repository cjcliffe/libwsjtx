/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144demod.h>
#include <wsjtx/msk144lpd.h>
#include <wsjtx/msk144sync.h>

/* Long-ping decoder ported from WSJT-X lib/msk144spd.f90
 * and lib/indexx.f90, composing the sync and frame
 * demodulator units. */

static const int msk_navpat[6][3] = {
    { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 },
    { 1, 1, 0 }, { 0, 1, 1 }, { 1, 1, 1 },
};

struct wsjtx_msk144lpd {
    wsjtx_msk144sync_t *sync;
    wsjtx_msk144demod_t *demod;
    wsjtx_fft_cc_t *plan864;
    wsjtx_complex_f *ctmp;
    wsjtx_complex_f *cspec;
    float *tonespec;
    float *detmet;
    float *detmet2;
    float *detfer;
    int *indices;
    float rcw[12];
};

wsjtx_msk144lpd_t *wsjtx_msk144lpd_alloc(void)
{
    wsjtx_msk144lpd_t *l =
        (wsjtx_msk144lpd_t *)calloc(1, sizeof(*l));
    double pid = 4.0 * atan(1.0);
    int i;

    if (l == NULL)
        return NULL;
    l->sync = wsjtx_msk144sync_alloc();
    l->demod = wsjtx_msk144demod_alloc();
    l->plan864 = wsjtx_fft_cc_alloc(864);
    l->ctmp = (wsjtx_complex_f *)malloc(
        864 * sizeof(wsjtx_complex_f));
    l->cspec = (wsjtx_complex_f *)malloc(
        864 * sizeof(wsjtx_complex_f));
    l->tonespec = (float *)malloc(864 * sizeof(float));
    l->detmet = (float *)malloc(106 * sizeof(float));
    l->detmet2 = (float *)malloc(106 * sizeof(float));
    l->detfer = (float *)malloc(100 * sizeof(float));
    l->indices = (int *)malloc(100 * sizeof(int));
    if (l->sync == NULL || l->demod == NULL ||
        l->plan864 == NULL || l->ctmp == NULL ||
        l->cspec == NULL || l->tonespec == NULL ||
        l->detmet == NULL || l->detmet2 == NULL ||
        l->detfer == NULL || l->indices == NULL) {
        wsjtx_msk144lpd_free(l);
        return NULL;
    }
    for (i = 0; i < 12; i++) {
        float angle = (float)((double)i * pid / 12.0);

        l->rcw[i] = (1.0f - cosf(angle)) / 2.0f;
    }
    return l;
}

void wsjtx_msk144lpd_free(wsjtx_msk144lpd_t *l)
{
    if (l == NULL)
        return;
    wsjtx_msk144sync_free(l->sync);
    wsjtx_msk144demod_free(l->demod);
    wsjtx_fft_cc_free(l->plan864);
    free(l->ctmp);
    free(l->cspec);
    free(l->tonespec);
    free(l->detmet);
    free(l->detmet2);
    free(l->detfer);
    free(l->indices);
    free(l);
}

static void msk_indexx(const float *arr, int n, int *indx)
{
    int istack[50];
    int i, indxt, ir, itemp, j, jstack, k, l;
    float a;

    for (j = 0; j < n; j++)
        indx[j] = j;
    jstack = 0;
    l = 0;
    ir = n - 1;
l1:
    if (ir - l < 7) {
        for (j = l + 1; j <= ir; j++) {
            indxt = indx[j];
            a = arr[indxt];
            for (i = j - 1; i >= 0; i--) {
                if (arr[indx[i]] <= a)
                    goto l2;
                indx[i + 1] = indx[i];
            }
            i = -1;
l2:
            indx[i + 1] = indxt;
        }
        if (jstack == 0)
            return;
        ir = istack[jstack - 1];
        l = istack[jstack - 2];
        jstack -= 2;
    } else {
        k = (l + ir) / 2;
        itemp = indx[k];
        indx[k] = indx[l + 1];
        indx[l + 1] = itemp;
        if (arr[indx[l + 1]] > arr[indx[ir]]) {
            itemp = indx[l + 1];
            indx[l + 1] = indx[ir];
            indx[ir] = itemp;
        }
        if (arr[indx[l]] > arr[indx[ir]]) {
            itemp = indx[l];
            indx[l] = indx[ir];
            indx[ir] = itemp;
        }
        if (arr[indx[l + 1]] > arr[indx[l]]) {
            itemp = indx[l + 1];
            indx[l + 1] = indx[l];
            indx[l] = itemp;
        }
        i = l + 1;
        j = ir;
        indxt = indx[l];
        a = arr[indxt];
l3:
        i++;
        if (arr[indx[i]] < a)
            goto l3;
l4:
        j--;
        if (arr[indx[j]] > a)
            goto l4;
        if (j < i)
            goto l5;
        itemp = indx[i];
        indx[i] = indx[j];
        indx[j] = itemp;
        goto l3;
l5:
        indx[l] = indx[j];
        indx[j] = indxt;
        jstack += 2;
        if (ir - i + 1 >= j - l) {
            istack[jstack - 1] = ir;
            istack[jstack - 2] = i;
            ir = j - 1;
        } else {
            istack[jstack - 1] = j - 1;
            istack[jstack - 2] = l;
            l = i;
        }
    }
    goto l1;
}

static float msk_parabola(const wsjtx_complex_f *cspec, int ipk)
{
    wsjtx_complex_f hm1 = cspec[ipk - 1];
    wsjtx_complex_f h0 = cspec[ipk];
    wsjtx_complex_f hp1 = cspec[ipk + 1];
    wsjtx_complex_f num, den;
    float inv;

    num.re = hm1.re - hp1.re;
    num.im = hm1.im - hp1.im;
    den.re = 2.0f * h0.re - hm1.re - hp1.re;
    den.im = 2.0f * h0.im - hm1.im - hp1.im;
    inv = 1.0f / (den.re * den.re + den.im * den.im);
    return -((num.re * den.re + num.im * den.im) * inv);
}

void wsjtx_msk144lpd_decode(wsjtx_msk144lpd_t *l,
    wsjtx_jt77code_t *code, const wsjtx_complex_f *cbig,
    int n, int ntol, int *nsuccess, char *msgreceived,
    float fc, float *fret, float *tret, int *navg,
    wsjtx_complex_f *ct, float *softbits)
{
    wsjtx_complex_f cdat[3 * WSJTX_MSK144LPD_NSPM];
    wsjtx_complex_f cav[WSJTX_MSK144LPD_NSPM];
    int nstart[5], npkloc[2];
    float ferrs[5];
    float fest, xmax;
    int nstep, ndet, nsyncsuccess, ndecsuccess, ic0;
    int nfhi, nflo, ihlo, ihhi, illo, ilhi, i2000, i4000;
    int istp, ip, icand, iav, ipk, is, i;

    *nsuccess = 0;
    memset(msgreceived, ' ', 37);
    msgreceived[37] = '\0';
    *fret = 0.0f;
    *tret = 0.0f;
    *navg = 0;
    for (i = 0; i < WSJTX_MSK144LPD_NSPM; i++) {
        ct[i].re = 0.0f;
        ct[i].im = 0.0f;
    }
    for (i = 0; i < 144; i++)
        softbits[i] = 0.0f;
    nstep = (n - WSJTX_MSK144LPD_NSPM) / 216;
    for (i = 0; i < 106; i++) {
        l->detmet[i] = 0.0f;
        l->detmet2[i] = 0.0f;
    }
    for (i = 0; i < 100; i++)
        l->detfer[i] = -999.99f;
    nfhi = (int)(2.0f * (fc + 500.0f));
    nflo = (int)(2.0f * (fc - 500.0f));
    {
        double df = 12000.0 / 864.0;

        ihlo = (int)round((double)(nfhi - 2 * ntol) / df) + 1;
        ihhi = (int)round((double)(nfhi + 2 * ntol) / df) + 1;
        illo = (int)round((double)(nflo - 2 * ntol) / df) + 1;
        ilhi = (int)round((double)(nflo + 2 * ntol) / df) + 1;
        i2000 = (int)round((double)nflo / df) + 1;
        i4000 = (int)round((double)nfhi / df) + 1;
    }
    for (istp = 0; istp < nstep; istp++) {
        int ns = 216 * istp;
        int ihpk, ilpk;
        float deltah, deltal, ah, al, ahavp, alavp;
        float trath, tratl, ferrh, ferrl, ferr;
        float sumh, suml;

        if (ns + WSJTX_MSK144LPD_NSPM > n)
            break;
        for (i = 0; i < 864; i++) {
            l->ctmp[i].re = 0.0f;
            l->ctmp[i].im = 0.0f;
        }
        for (i = 0; i < WSJTX_MSK144LPD_NSPM; i++)
            l->ctmp[i] = cbig[ns + i];
        for (i = 0; i < 864; i++)
            l->ctmp[i] = wsjtx_cmul(l->ctmp[i], l->ctmp[i]);
        for (i = 0; i < 12; i++) {
            l->ctmp[i] = wsjtx_cscale(l->ctmp[i], l->rcw[i]);
            l->ctmp[852 + i] =
                wsjtx_cscale(l->ctmp[852 + i], l->rcw[11 - i]);
        }
        wsjtx_fft_cc_forward(l->plan864, l->ctmp, l->cspec);
        for (i = 0; i < 864; i++)
            l->tonespec[i] = wsjtx_cabs2(l->cspec[i]);
        ihpk = ihlo - 1;
        for (i = ihlo; i <= ihhi; i++) {
            if (l->tonespec[i - 1] > l->tonespec[ihpk])
                ihpk = i - 1;
        }
        deltah = msk_parabola(l->cspec, ihpk);
        ah = l->tonespec[ihpk];
        sumh = 0.0f;
        for (i = ihlo; i <= ihhi; i++)
            sumh += l->tonespec[i - 1];
        ahavp = (sumh - ah) / (float)(ihhi - ihlo + 1);
        trath = ah / (ahavp + 0.01f);
        ilpk = illo - 1;
        for (i = illo; i <= ilhi; i++) {
            if (l->tonespec[i - 1] > l->tonespec[ilpk])
                ilpk = i - 1;
        }
        deltal = msk_parabola(l->cspec, ilpk);
        al = l->tonespec[ilpk];
        suml = 0.0f;
        for (i = illo; i <= ilhi; i++)
            suml += l->tonespec[i - 1];
        alavp = (suml - al) / (float)(ilhi - illo + 1);
        tratl = al / (alavp + 0.01f);
        {
            double df = 12000.0 / 864.0;
            float th = (float)(ihpk + 1) + deltah -
                (float)i4000;
            float tl = (float)(ilpk + 1) + deltal -
                (float)i2000;

            ferrh = (float)((double)th * df / 2.0);
            ferrl = (float)((double)tl * df / 2.0);
        }
        ferr = (ah >= al) ? ferrh : ferrl;
        l->detmet[istp + 2] = (ah >= al) ? ah : al;
        l->detmet2[istp + 2] = (trath >= tratl) ? trath : tratl;
        l->detfer[istp] = ferr;
    }
    msk_indexx(l->detmet + 2, nstep, l->indices);
    {
        float xmed = l->detmet[l->indices[nstep / 4 - 1] + 2];

        for (i = 0; i < 106; i++)
            l->detmet[i] /= xmed;
    }
    ndet = 0;
    for (ip = 0; ip < 5; ip++) {
        int il = 0;

        for (i = 1; i < nstep; i++) {
            if (l->detmet[i + 2] > l->detmet[il + 2])
                il = i;
        }
        if (l->detmet[il + 2] < 3.0f)
            break;
        if (fabsf(l->detfer[il]) <= (float)ntol) {
            nstart[ndet] = il * 216 + 2;
            ferrs[ndet] = l->detfer[il];
            ndet++;
        }
        l->detmet[il + 2] = 0.0f;
    }
    if (ndet < 3) {
        int ncand2 = 5 - ndet;

        for (ip = 0; ip < ncand2; ip++) {
            int il = 0;

            for (i = 1; i < nstep; i++) {
                if (l->detmet2[i + 2] > l->detmet2[il + 2])
                    il = i;
            }
            if (l->detmet2[il + 2] < 12.0f)
                break;
            if (fabsf(l->detfer[il]) <= (float)ntol) {
                nstart[ndet] = il * 216 + 2;
                ferrs[ndet] = l->detfer[il];
                ndet++;
            }
            l->detmet2[il + 2] = 0.0f;
        }
    }
    for (icand = 0; icand < ndet; icand++) {
        int ib = nstart[icand] - WSJTX_MSK144LPD_NSPM;
        int ie = ib + 3 * WSJTX_MSK144LPD_NSPM - 1;
        float fo;

        if (ib < 1)
            ib = 1;
        if (ie > n) {
            ie = n;
            ib = ie - 3 * WSJTX_MSK144LPD_NSPM + 1;
        }
        for (i = 0; i < 3 * WSJTX_MSK144LPD_NSPM; i++)
            cdat[i] = cbig[ib - 1 + i];
        fo = fc + ferrs[icand];
        for (iav = 0; iav < 6; iav++) {
            wsjtx_msk144sync_search(l->sync, cdat, 3, 8, 2.0f,
                msk_navpat[iav], 2, fo, &fest, npkloc,
                &nsyncsuccess, &xmax, cav);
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
                        ct[i] = cav[(i + ic0 - 1) % 864];
                    wsjtx_msk144demod_demod(l->demod, code, ct,
                        softbits, msgreceived, &ndecsuccess);
                    if (ndecsuccess > 0) {
                        *tret = (float)((double)(nstart[icand] +
                            WSJTX_MSK144LPD_NSPM / 2) /
                            12000.0);
                        *fret = fest;
                        *navg = msk_navpat[iav][0] +
                            msk_navpat[iav][1] +
                            msk_navpat[iav][2];
                        *nsuccess = 1;
                        return;
                    }
                }
            }
        }
    }
}