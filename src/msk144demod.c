/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144demod.h>

/* Frame demodulator ported from WSJT-X
 * lib/msk144decodeframe.f90, lib/bpdecode128_90.f90,
 * lib/platanh.f90, and lib/ft8/chkcrc13a.f90. The
 * a-priori mask stays out: the frame path always
 * passes zeros. */

static const int8_t msk_mn[128][3] = {
    { 20, 33, 35 },
    { 0, 7, 27 },
    { 1, 8, 36 },
    { 2, 6, 18 },
    { 3, 15, 31 },
    { 1, 4, 21 },
    { 5, 12, 24 },
    { 9, 30, 32 },
    { 10, 23, 26 },
    { 11, 14, 22 },
    { 13, 17, 25 },
    { 16, 19, 28 },
    { 16, 29, 33 },
    { 5, 33, 34 },
    { 0, 9, 29 },
    { 2, 17, 22 },
    { 3, 11, 24 },
    { 4, 27, 35 },
    { 6, 13, 20 },
    { 7, 14, 30 },
    { 8, 26, 31 },
    { 10, 18, 34 },
    { 12, 15, 36 },
    { 19, 23, 37 },
    { 20, 21, 25 },
    { 11, 28, 32 },
    { 0, 16, 34 },
    { 1, 27, 29 },
    { 2, 9, 31 },
    { 3, 7, 35 },
    { 4, 18, 28 },
    { 5, 19, 26 },
    { 6, 21, 36 },
    { 8, 10, 32 },
    { 12, 23, 25 },
    { 13, 30, 33 },
    { 14, 15, 24 },
    { 12, 17, 37 },
    { 7, 19, 22 },
    { 0, 31, 32 },
    { 1, 16, 18 },
    { 2, 23, 33 },
    { 3, 6, 37 },
    { 4, 10, 30 },
    { 5, 17, 20 },
    { 8, 14, 35 },
    { 9, 15, 27 },
    { 11, 25, 29 },
    { 13, 26, 28 },
    { 21, 24, 34 },
    { 22, 29, 31 },
    { 3, 10, 36 },
    { 0, 13, 22 },
    { 1, 7, 24 },
    { 2, 12, 26 },
    { 4, 9, 36 },
    { 5, 15, 30 },
    { 6, 14, 17 },
    { 8, 21, 23 },
    { 11, 18, 35 },
    { 16, 25, 37 },
    { 19, 20, 32 },
    { 19, 27, 34 },
    { 3, 28, 33 },
    { 0, 25, 35 },
    { 1, 22, 33 },
    { 2, 8, 37 },
    { 4, 5, 16 },
    { 6, 26, 34 },
    { 7, 13, 31 },
    { 9, 14, 21 },
    { 10, 17, 28 },
    { 11, 12, 27 },
    { 15, 18, 32 },
    { 20, 24, 30 },
    { 23, 29, 36 },
    { 0, 2, 20 },
    { 1, 17, 30 },
    { 3, 5, 8 },
    { 4, 7, 32 },
    { 6, 28, 31 },
    { 9, 12, 18 },
    { 10, 21, 22 },
    { 11, 26, 33 },
    { 13, 14, 29 },
    { 15, 26, 37 },
    { 16, 27, 36 },
    { 19, 24, 25 },
    { 4, 23, 34 },
    { 2, 5, 35 },
    { 0, 11, 30 },
    { 1, 3, 32 },
    { 2, 15, 29 },
    { 0, 1, 23 },
    { 4, 22, 26 },
    { 5, 27, 31 },
    { 6, 16, 35 },
    { 7, 21, 37 },
    { 8, 17, 19 },
    { 9, 20, 28 },
    { 10, 12, 33 },
    { 3, 13, 19 },
    { 10, 29, 37 },
    { 13, 34, 36 },
    { 14, 18, 25 },
    { 2, 27, 28 },
    { 6, 7, 8 },
    { 4, 17, 33 },
    { 12, 14, 16 },
    { 11, 15, 34 },
    { 9, 22, 24 },
    { 18, 20, 36 },
    { 16, 26, 30 },
    { 23, 24, 35 },
    { 0, 17, 18 },
    { 5, 25, 32 },
    { 21, 30, 31 },
    { 2, 19, 21 },
    { 3, 20, 26 },
    { 1, 12, 28 },
    { 5, 6, 11 },
    { 14, 23, 31 },
    { 8, 24, 29 },
    { 22, 36, 37 },
    { 4, 15, 25 },
    { 10, 13, 27 },
    { 32, 35, 37 },
    { 7, 9, 34 },
};
static const int8_t msk_nm[38][11] = {
    { 1, 14, 26, 39, 52, 64, 76, 90, 93, 114, -1 },
    { 2, 5, 27, 40, 53, 65, 77, 91, 93, 119, -1 },
    { 3, 15, 28, 41, 54, 66, 76, 89, 92, 105, 117 },
    { 4, 16, 29, 42, 51, 63, 78, 91, 101, 118, -1 },
    { 5, 17, 30, 43, 55, 67, 79, 88, 94, 107, 124 },
    { 6, 13, 31, 44, 56, 67, 78, 89, 95, 115, 120 },
    { 3, 18, 32, 42, 57, 68, 80, 96, 106, 120, -1 },
    { 1, 19, 29, 38, 53, 69, 79, 97, 106, 127, -1 },
    { 2, 20, 33, 45, 58, 66, 78, 98, 106, 122, -1 },
    { 7, 14, 28, 46, 55, 70, 81, 99, 110, 127, -1 },
    { 8, 21, 33, 43, 51, 71, 82, 100, 102, 125, -1 },
    { 9, 16, 25, 47, 59, 72, 83, 90, 109, 120, -1 },
    { 6, 22, 34, 37, 54, 72, 81, 100, 108, 119, -1 },
    { 10, 18, 35, 48, 52, 69, 84, 101, 103, 125, -1 },
    { 9, 19, 36, 45, 57, 70, 84, 104, 108, 121, -1 },
    { 4, 22, 36, 46, 56, 73, 85, 92, 109, 124, -1 },
    { 11, 12, 26, 40, 60, 67, 86, 96, 108, 112, -1 },
    { 10, 15, 37, 44, 57, 71, 77, 98, 107, 114, -1 },
    { 3, 21, 30, 40, 59, 73, 81, 104, 111, 114, -1 },
    { 11, 23, 31, 38, 61, 62, 87, 98, 101, 117, -1 },
    { 0, 18, 24, 44, 61, 74, 76, 99, 111, 118, -1 },
    { 5, 24, 32, 49, 58, 70, 82, 97, 116, 117, -1 },
    { 9, 15, 38, 50, 52, 65, 82, 94, 110, 123, -1 },
    { 8, 23, 34, 41, 58, 75, 88, 93, 113, 121, -1 },
    { 6, 16, 36, 49, 53, 74, 87, 110, 113, 122, -1 },
    { 10, 24, 34, 47, 60, 64, 87, 104, 115, 124, -1 },
    { 8, 20, 31, 48, 54, 68, 83, 85, 94, 112, 118 },
    { 1, 17, 27, 46, 62, 72, 86, 95, 105, 125, -1 },
    { 11, 25, 30, 48, 63, 71, 80, 99, 105, 119, -1 },
    { 12, 14, 27, 47, 50, 75, 84, 92, 102, 122, -1 },
    { 7, 19, 35, 43, 56, 74, 77, 90, 112, 116, -1 },
    { 4, 20, 28, 39, 50, 69, 80, 95, 116, 121, -1 },
    { 7, 25, 33, 39, 61, 73, 79, 91, 115, 126, -1 },
    { 0, 12, 13, 35, 41, 63, 65, 83, 100, 107, -1 },
    { 13, 21, 26, 49, 62, 68, 88, 103, 109, 127, -1 },
    { 0, 17, 29, 45, 59, 64, 89, 96, 113, 126, -1 },
    { 2, 22, 32, 51, 55, 75, 86, 103, 111, 123, -1 },
    { 23, 37, 42, 60, 66, 85, 97, 102, 123, 126, -1 },
};
static const int8_t msk_nrw[38] = {
    10, 10, 11, 10, 11, 11, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 11, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10,
};

struct wsjtx_msk144demod {
    float pp[12];
    wsjtx_complex_f cb[42];
    float tov[128][3];
    float toc[38][11];
    float tanhtoc[38][11];
    float zn[128];
};

wsjtx_msk144demod_t *wsjtx_msk144demod_alloc(void)
{
    wsjtx_msk144demod_t *d =
        (wsjtx_msk144demod_t *)calloc(1, sizeof(*d));
    double pi = 4.0 * atan(1.0);
    int s8[8] = { 0, 1, 1, 1, 0, 0, 1, 0 };
    int i;

    if (d == NULL)
        return NULL;
    for (i = 0; i < 12; i++) {
        float angle = (float)((double)i * pi / 12.0);

        d->pp[i] = sinf(angle);
    }
    for (i = 0; i < 8; i++)
        s8[i] = 2 * s8[i] - 1;
    for (i = 0; i < 6; i++)
        d->cb[i].im = d->pp[i + 6] * (float)s8[0];
    for (i = 0; i < 12; i++)
        d->cb[6 + i].im = d->pp[i] * (float)s8[2];
    for (i = 0; i < 12; i++)
        d->cb[18 + i].im = d->pp[i] * (float)s8[4];
    for (i = 0; i < 12; i++)
        d->cb[30 + i].im = d->pp[i] * (float)s8[6];
    for (i = 0; i < 12; i++)
        d->cb[i].re = d->pp[i] * (float)s8[1];
    for (i = 0; i < 12; i++)
        d->cb[12 + i].re = d->pp[i] * (float)s8[3];
    for (i = 0; i < 12; i++)
        d->cb[24 + i].re = d->pp[i] * (float)s8[5];
    for (i = 0; i < 6; i++)
        d->cb[36 + i].re = d->pp[i] * (float)s8[7];
    return d;
}

void wsjtx_msk144demod_free(wsjtx_msk144demod_t *d)
{
    free(d);
}

static float msk_platanh(float x)
{
    int isign = 1;
    float z = x;

    if (x < 0.0f) {
        isign = -1;
        z = -x;
    }
    if (z <= 0.664f)
        return x / 0.83f;
    if (z <= 0.9217f)
        return (float)isign * (z - 0.4064f) / 0.322f;
    if (z <= 0.9951f)
        return (float)isign * (z - 0.8378f) / 0.0524f;
    if (z <= 0.9998f)
        return (float)isign * (z - 0.9914f) / 0.0012f;
    return (float)isign * 7.0f;
}

static int msk_crc13(const int8_t *bits)
{
    unsigned rem = 0;
    int i;

    for (i = 0; i < 96; i++) {
        unsigned bit = (i < 77) ? (unsigned)bits[i] & 1u : 0u;
        unsigned out = (rem >> 12) & 1u;

        rem = ((rem << 1) | bit) & 0x1FFFu;
        if (out)
            rem ^= 0x15D7u;
    }
    return (int)rem;
}

static int msk_check_crc13(const int8_t *decoded)
{
    int ncrc, icrc;

    ncrc = (decoded[77] << 12) | (decoded[78] << 11) |
        (decoded[79] << 10) | (decoded[80] << 9) |
        (decoded[81] << 8) | (decoded[82] << 7) |
        (decoded[83] << 6) | (decoded[84] << 5) |
        (decoded[85] << 4) | (decoded[86] << 3) |
        (decoded[87] << 2) | (decoded[88] << 1) | decoded[89];
    icrc = msk_crc13(decoded);
    return (ncrc == icrc) ? 0 : 1;
}

static void msk_bpdecode(wsjtx_msk144demod_t *d,
    const float *llr, int8_t *decoded77, int *nharderror)
{
    int8_t cw[128];
    int8_t decoded[90];
    int iter, i, j, ncheck, ncnt = 0, nclast = 0;

    for (i = 0; i < 128; i++) {
        d->tov[i][0] = 0.0f;
        d->tov[i][1] = 0.0f;
        d->tov[i][2] = 0.0f;
    }
    for (j = 0; j < 38; j++) {
        for (i = 0; i < 11; i++) {
            d->toc[j][i] = 0.0f;
            d->tanhtoc[j][i] = 0.0f;
        }
        for (i = 0; i < msk_nrw[j]; i++)
            d->toc[j][i] = llr[msk_nm[j][i]];
    }
    for (iter = 0; iter <= 10; iter++) {
        for (i = 0; i < 128; i++) {
            d->zn[i] = llr[i] + d->tov[i][0] + d->tov[i][1] +
                d->tov[i][2];
        }
        for (i = 0; i < 128; i++)
            cw[i] = (d->zn[i] > 0.0f) ? 1 : 0;
        ncheck = 0;
        for (j = 0; j < 38; j++) {
            int synd = 0;

            for (i = 0; i < msk_nrw[j]; i++)
                synd += cw[msk_nm[j][i]];
            if (synd % 2 != 0)
                ncheck++;
        }
        if (ncheck == 0) {
            for (i = 0; i < 90; i++)
                decoded[i] = cw[i];
            if (msk_check_crc13(decoded) == 0) {
                int nerr = 0;

                for (i = 0; i < 77; i++)
                    decoded77[i] = decoded[i];
                for (i = 0; i < 128; i++) {
                    if ((float)(2 * cw[i] - 1) * llr[i] < 0.0f)
                        nerr++;
                }
                *nharderror = nerr;
                return;
            }
        }
        if (iter > 0) {
            int nd = ncheck - nclast;

            if (nd < 0)
                ncnt = 0;
            else
                ncnt++;
            if (ncnt >= 3 && iter >= 5 && ncheck > 10) {
                *nharderror = -1;
                return;
            }
        }
        nclast = ncheck;
        for (j = 0; j < 38; j++) {
            for (i = 0; i < msk_nrw[j]; i++) {
                int ibj = msk_nm[j][i];
                int kk;

                d->toc[j][i] = d->zn[ibj];
                for (kk = 0; kk < 3; kk++) {
                    if (msk_mn[ibj][kk] == j)
                        d->toc[j][i] -= d->tov[ibj][kk];
                }
            }
        }
        for (j = 0; j < 38; j++) {
            for (i = 0; i < 11; i++)
                d->tanhtoc[j][i] = tanhf(-d->toc[j][i] / 2.0f);
        }
        for (j = 0; j < 128; j++) {
            for (i = 0; i < 3; i++) {
                int ichk = msk_mn[j][i];
                float tmn = 1.0f;
                int k;

                for (k = 0; k < msk_nrw[ichk]; k++) {
                    if (msk_nm[ichk][k] != j)
                        tmn *= d->tanhtoc[ichk][k];
                }
                d->tov[j][i] = 2.0f * msk_platanh(-tmn);
            }
        }
    }
    *nharderror = -1;
}

void wsjtx_msk144demod_demod(wsjtx_msk144demod_t *d,
    wsjtx_jt77code_t *code, wsjtx_complex_f *c,
    float *softbits, char *msgreceived, int *nsuccess)
{
    static const int s8sgn[8] = { -1, 1, 1, 1, -1, -1, 1, -1 };
    float llr[128];
    int8_t decoded77[77];
    char c77[77];
    float ccare = 0.0f, ccaim = 0.0f;
    float ccbre = 0.0f, ccbim = 0.0f;
    float phase0, sav, s2av, ssig;
    int hardbits[144];
    int nbadsync, nharderror, n3, i3;
    int i, j;

    memset(msgreceived, ' ', 37);
    msgreceived[37] = '\0';
    *nsuccess = 0;
    for (i = 0; i < 42; i++) {
        ccare += c[i].re * d->cb[i].re + c[i].im * d->cb[i].im;
        ccaim += c[i].im * d->cb[i].re - c[i].re * d->cb[i].im;
        ccbre += c[336 + i].re * d->cb[i].re +
            c[336 + i].im * d->cb[i].im;
        ccbim += c[336 + i].im * d->cb[i].re -
            c[336 + i].re * d->cb[i].im;
    }
    phase0 = atan2f(ccaim + ccbim, ccare + ccbre);
    {
        float cfacre = cosf(phase0);
        float cfacim = sinf(phase0);

        for (i = 0; i < WSJTX_MSK144DEMOD_NSPM; i++) {
            float re = c[i].re * cfacre + c[i].im * cfacim;
            float im = c[i].im * cfacre - c[i].re * cfacim;

            c[i].re = re;
            c[i].im = im;
        }
    }
    softbits[0] = 0.0f;
    for (i = 0; i < 6; i++)
        softbits[0] += c[i].im * d->pp[6 + i];
    for (i = 0; i < 6; i++)
        softbits[0] += c[858 + i].im * d->pp[i];
    softbits[1] = 0.0f;
    for (i = 0; i < 12; i++)
        softbits[1] += c[i].re * d->pp[i];
    for (i = 1; i <= 71; i++) {
        float odd = 0.0f, even = 0.0f;

        for (j = 0; j < 12; j++) {
            odd += c[i * 12 - 6 + j].im * d->pp[j];
            even += c[i * 12 + j].re * d->pp[j];
        }
        softbits[2 * i] = odd;
        softbits[2 * i + 1] = even;
    }
    for (i = 0; i < 144; i++)
        hardbits[i] = (softbits[i] >= 0.0f) ? 1 : 0;
    nbadsync = 0;
    {
        int sum1 = 0, sum2 = 0;

        for (i = 0; i < 8; i++) {
            sum1 += (2 * hardbits[i] - 1) * s8sgn[i];
            sum2 += (2 * hardbits[56 + i] - 1) * s8sgn[i];
        }
        nbadsync = (8 - sum1) / 2 + (8 - sum2) / 2;
    }
    if (nbadsync > 4)
        return;
    sav = 0.0f;
    s2av = 0.0f;
    for (i = 0; i < 144; i++) {
        sav += softbits[i];
        s2av += softbits[i] * softbits[i];
    }
    sav /= 144.0f;
    s2av /= 144.0f;
    ssig = sqrtf(s2av - sav * sav);
    for (i = 0; i < 144; i++)
        softbits[i] /= ssig;
    for (i = 0; i < 48; i++)
        llr[i] = softbits[8 + i];
    for (i = 0; i < 80; i++)
        llr[48 + i] = softbits[64 + i];
    {
        float sigma = 0.60f;
        float denom = sigma * sigma;

        for (i = 0; i < 128; i++)
            llr[i] = 2.0f * llr[i] / denom;
    }
    msk_bpdecode(d, llr, decoded77, &nharderror);
    if (nharderror < 0 || nharderror >= 18)
        return;
    for (i = 0; i < 77; i++)
        c77[i] = decoded77[i] ? '1' : '0';
    n3 = (c77[71] - '0') * 4 + (c77[72] - '0') * 2 +
        (c77[73] - '0');
    i3 = (c77[74] - '0') * 4 + (c77[75] - '0') * 2 +
        (c77[76] - '0');
    if ((i3 == 0 && (n3 == 1 || n3 == 3 || n3 == 4 ||
        n3 > 5)) || i3 == 3 || i3 > 5)
        return;
    *nsuccess = wsjtx_jt77code_unpack77(code, c77, 1,
        msgreceived);
}
