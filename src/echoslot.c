/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/echocode.h>
#include <wsjtx/echodecode.h>
#include <wsjtx/echoslot.h>
#include <wsjtx/fft.h>

/* Slot driver ported from WSJT-X lib/avecho.f90 and
 * lib/echo_snr.f90 with static copies of the smooth,
 * percentile, mean, and decibel helpers. */

#define ECHO_NTX 24576
#define ECHO_NFFT 32768
#define ECHO_NH 16384
#define ECHO_RATE 12000.0f

struct wsjtx_echoslot {
    float *sax;
    float *sbx;
    int navg0;
    int nsum;
    float dop0;
    wsjtx_echodecode_t *dec;
    wsjtx_fft_t *plan;
    float *x;
    wsjtx_complex_f *c;
    int16_t *id2;
};

static int echo_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

static float echo_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

static void echo_smo121(float *x, int nz)
{
    float x0 = x[0];
    int i;

    for (i = 1; i < nz - 1; i++) {
        float x1 = x[i];

        x[i] = 0.5f * x[i] + 0.25f * (x0 + x[i + 1]);
        x0 = x1;
    }
}

static void echo_shell(int npts, float *tmp)
{
    int gap = npts / 2;

    while (gap > 0) {
        int i;

        for (i = gap; i < npts; i++) {
            float v = tmp[i];
            int j = i;

            while (j >= gap && tmp[j - gap] > v) {
                tmp[j] = tmp[j - gap];
                j -= gap;
            }
            tmp[j] = v;
        }
        gap /= 2;
    }
}

static float echo_pctile(const float *x, int npts, int npct)
{
    float *tmp;
    float xpct;
    int j;

    if (npts < 0 || npct < 0 || npct > 100)
        return 1.0f;
    tmp = (float *)malloc(
        (size_t)(npts > 0 ? npts : 1) * sizeof(float));
    if (tmp == NULL)
        return 1.0f;
    memcpy(tmp, x, (size_t)npts * sizeof(float));
    echo_shell(npts, tmp);
    j = echo_nint((float)npts * 0.01f * (float)npct);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = tmp[j - 1];
    free(tmp);
    return xpct;
}

static void echo_snr(const float *sa, const float *sb,
    float fspread, float *blue, float *red, float *snrdb,
    float *db_err, float *fpeak, float *snr_detect)
{
    float df = ECHO_RATE / (float)ECHO_NFFT;
    float wh = 0.5f * fspread + 10.0f;
    int j1 = echo_nint((1500.0f - 2.0f * wh) / df) - 2049;
    int j2 = echo_nint((1500.0f - wh) / df) - 2049;
    int j3 = echo_nint((1500.0f + wh) / df) - 2049;
    int j4 = echo_nint((1500.0f + 2.0f * wh) / df) - 2049;
    float baseline, psig, smax;
    float s1, sq1, s2, sq2, ave1, rms1, ave2, rms2, perr;
    int mh, i, ipk;

    baseline = 0.0f;
    for (i = j1; i < j2; i++)
        baseline += sb[i];
    for (i = j3 + 1; i <= j4; i++)
        baseline += sb[i];
    baseline /= (float)(j2 - j1 + j4 - j3);
    for (i = 0; i < WSJTX_ECHOSLOT_NZ; i++) {
        blue[i] = sa[i] / baseline;
        red[i] = sb[i] / baseline;
    }
    psig = 0.0f;
    for (i = j2; i <= j3; i++)
        psig += red[i] - 1.0f;
    *snrdb = echo_db(psig / (2500.0f / df));
    smax = 0.0f;
    mh = echo_nint(0.2f * fspread / df);
    if (mh < 1)
        mh = 1;
    ipk = j2;
    for (i = j2; i <= j3; i++) {
        float ssum = 0.0f;
        int k;

        for (k = i - mh; k <= i + mh; k++)
            ssum += red[k];
        if (ssum > smax) {
            smax = ssum;
            ipk = i;
        }
    }
    *fpeak = (float)(ipk + 1) * df - 750.0f;
    s1 = 0.0f;
    sq1 = 0.0f;
    for (i = j1; i < j2; i++) {
        s1 += red[i];
        sq1 += red[i] * red[i];
    }
    ave1 = s1 / (float)(j2 - j1);
    rms1 = sqrtf(sq1 / (float)(j2 - j1) - ave1 * ave1);
    s2 = 0.0f;
    sq2 = 0.0f;
    for (i = j3 + 1; i <= j4; i++) {
        s2 += red[i];
        sq2 += red[i] * red[i];
    }
    ave2 = s2 / (float)(j4 - j3);
    rms2 = sqrtf(sq2 / (float)(j4 - j3) - ave2 * ave2);
    perr = 0.707f * (rms1 + rms2) *
        sqrtf((float)(j2 - j1 + j4 - j3));
    *snr_detect = psig / perr;
    *db_err = 0.8f;
    if (*snrdb < -10.0f)
        *db_err = 0.8f;
    if (*snrdb < -11.0f)
        *db_err = 0.9f;
    if (*snrdb < -12.0f)
        *db_err = 1.0f;
    if (*snrdb < -13.0f)
        *db_err = 1.1f;
    if (*snrdb < -14.0f)
        *db_err = 1.2f;
    if (*snrdb < -15.0f)
        *db_err = 1.3f;
    if (*snrdb < -16.0f)
        *db_err = 1.4f;
    if (*snrdb < -17.0f)
        *db_err = 1.5f;
    if (*snrdb < -18.0f)
        *db_err = 1.6f;
    if (*snrdb < -19.0f)
        *db_err = 1.7f;
    if (*snrdb < -20.0f)
        *db_err = 1.8f;
}

wsjtx_echoslot_t *wsjtx_echoslot_alloc(void)
{
    wsjtx_echoslot_t *slot;

    slot = calloc(1, sizeof(*slot));
    if (slot == NULL)
        return NULL;
    slot->navg0 = -1;
    slot->dec = wsjtx_echodecode_alloc();
    slot->plan = wsjtx_fft_alloc(ECHO_NFFT);
    slot->x = malloc(sizeof(*slot->x) * ECHO_NFFT);
    slot->c = malloc(sizeof(*slot->c) * (ECHO_NH + 1));
    slot->id2 = malloc(sizeof(*slot->id2) * WSJTX_ECHOSLOT_N);
    if (slot->dec == NULL || slot->plan == NULL ||
        slot->x == NULL || slot->c == NULL ||
        slot->id2 == NULL) {
        wsjtx_echoslot_free(slot);
        return NULL;
    }
    return slot;
}

void wsjtx_echoslot_free(wsjtx_echoslot_t *slot)
{
    if (slot == NULL)
        return;
    wsjtx_echodecode_free(slot->dec);
    wsjtx_fft_free(slot->plan);
    free(slot->sax);
    free(slot->sbx);
    free(slot->x);
    free(slot->c);
    free(slot->id2);
    free(slot);
}

void wsjtx_echoslot_run(wsjtx_echoslot_t *slot,
    int16_t *id2, const wsjtx_echoreq_t *req,
    wsjtx_echores_t *res, float *blue, float *red)
{
    float df = ECHO_RATE / (float)ECHO_NFFT;
    float fspread, dop, sq;
    float s[8192];
    float sa[WSJTX_ECHOSLOT_NZ];
    float sb[WSJTX_ECHOSLOT_NZ];
    int navg, ia, ib, i, j;

    if (req->echocall && !req->diskdata) {
        int itone[WSJTX_ECHO_NTONES];

        wsjtx_echocode_gen(req->txcall, itone);
        for (i = 0; i < WSJTX_ECHO_NTONES; i++)
            ((uint8_t *)id2)[24 + i] = (uint8_t)itone[i];
    }
    fspread = req->fspread_dx;
    if (req->diskdata)
        fspread = req->width;
    if (req->nauto == 1)
        fspread = req->fspread_self;
    if (fspread < 0.04f)
        fspread = 0.04f;
    if (fspread > 700.0f)
        fspread = 700.0f;
    res->width = fspread;
    navg = req->navg < 1 ? 1 : req->navg;
    if (navg != slot->navg0) {
        free(slot->sax);
        free(slot->sbx);
        slot->sax = malloc(
            (size_t)navg * WSJTX_ECHOSLOT_NZ * sizeof(float));
        slot->sbx = malloc(
            (size_t)navg * WSJTX_ECHOSLOT_NZ * sizeof(float));
        if (slot->sax == NULL || slot->sbx == NULL) {
            free(slot->sax);
            slot->sax = NULL;
            free(slot->sbx);
            slot->sbx = NULL;
            slot->navg0 = -1;
            slot->nsum = 0;
            res->snrdb = 0.0f;
            res->db_err = 0.0f;
            res->dfreq = 0.0f;
            return;
        }
        slot->nsum = 0;
        slot->navg0 = navg;
    }
    sq = 0.0f;
    for (i = 15; i < ECHO_NTX; i++)
        sq += (float)id2[i] * (float)id2[i];
    res->xlevel = 10.0f * log10f(sq / (float)(ECHO_NTX - 15));
    dop = (float)req->ndop;
    if (req->clear || navg == 1)
        slot->nsum = 0;
    if (slot->nsum == 0) {
        slot->dop0 = dop;
        memset(slot->sax, 0, (size_t)navg *
            WSJTX_ECHOSLOT_NZ * sizeof(float));
        memset(slot->sbx, 0, (size_t)navg *
            WSJTX_ECHOSLOT_NZ * sizeof(float));
    }
    ia = echo_nint((1500.0f + slot->dop0 - (float)req->nfrit) /
        df);
    ib = echo_nint((req->f1 + dop - (float)req->nfrit) / df);
    res->snrdb = 0.0f;
    res->db_err = 0.0f;
    res->dfreq = 0.0f;
    if (ia < 2048 || ib < 2048 || ia > 6144 || ib > 6144)
        return;
    memcpy(slot->id2, id2, sizeof(*slot->id2) *
        WSJTX_ECHOSLOT_N);
    wsjtx_echodecode_run(slot->dec, slot->id2, 0, res->rxcall);
    for (i = 0; i < 15; i++)
        slot->x[i] = 0.0f;
    for (i = 15; i < ECHO_NTX; i++)
        slot->x[i] = (float)slot->id2[i];
    for (i = ECHO_NTX; i < ECHO_NFFT; i++)
        slot->x[i] = 0.0f;
    for (i = 0; i < ECHO_NFFT; i++)
        slot->x[i] /= (float)ECHO_NTX;
    wsjtx_fft_forward(slot->plan, slot->x, slot->c);
    for (i = 0; i < 8192; i++)
        s[i] = slot->c[i + 1].re * slot->c[i + 1].re +
            slot->c[i + 1].im * slot->c[i + 1].im;
    slot->nsum++;
    j = (slot->nsum - 1) % navg;
    for (i = 0; i < WSJTX_ECHOSLOT_NZ; i++) {
        float sa_sum = 0.0f;
        float sb_sum = 0.0f;
        int k;

        slot->sax[(size_t)j * WSJTX_ECHOSLOT_NZ + i] =
            s[ia + i - 2048];
        slot->sbx[(size_t)j * WSJTX_ECHOSLOT_NZ + i] =
            s[ib + i - 2048];
        for (k = 0; k < navg; k++) {
            sa_sum += slot->sax[(size_t)k *
                WSJTX_ECHOSLOT_NZ + i];
            sb_sum += slot->sbx[(size_t)k *
                WSJTX_ECHOSLOT_NZ + i];
        }
        sa[i] = sa_sum;
        sb[i] = sb_sum;
    }
    {
        float snr_detect;

        echo_snr(sa, sb, fspread, blue, red, &res->snrdb,
            &res->db_err, &res->dfreq, &snr_detect);
        res->db_err /= sqrtf((float)slot->nsum);
        res->nqual = (int)(snr_detect - 2.0f);
        if (res->nqual < 0)
            res->nqual = 0;
        if (res->nqual > 10)
            res->nqual = 10;
    }
    {
        float redmax = red[0];
        float fac, bred1, bblue1, bred2, bblue2;
        int nsmo, pa, pb;

        for (i = 1; i < WSJTX_ECHOSLOT_NZ; i++) {
            if (red[i] > redmax)
                redmax = red[i];
        }
        fac = 10.0f / (redmax > 10.0f ? redmax : 10.0f);
        for (i = 0; i < WSJTX_ECHOSLOT_NZ; i++) {
            blue[i] *= fac;
            red[i] *= fac;
        }
        nsmo = (int)(0.25f * res->width / df);
        for (i = 0; i < nsmo; i++) {
            echo_smo121(red, WSJTX_ECHOSLOT_NZ);
            echo_smo121(blue, WSJTX_ECHOSLOT_NZ);
        }
        pa = (int)(50.0f / df);
        pb = (int)(250.0f / df);
        bred1 = echo_pctile(red + pa - 1, pb - pa + 1, 50);
        bblue1 = echo_pctile(blue + pa - 1, pb - pa + 1, 50);
        pa = (int)(1250.0f / df);
        pb = (int)(1450.0f / df);
        bred2 = echo_pctile(red + pa - 1, pb - pa + 1, 50);
        bblue2 = echo_pctile(blue + pa - 1, pb - pa + 1, 50);
        for (i = 0; i < WSJTX_ECHOSLOT_NZ; i++) {
            red[i] -= 0.5f * (bred1 + bred2);
            blue[i] -= 0.5f * (bblue1 + bblue2);
        }
    }
    if (res->dfreq >= 1000.0f || res->dfreq <= -1000.0f)
        res->dfreq = 0.0f;
}
