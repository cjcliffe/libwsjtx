/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft8decode.h>
#include <wsjtx/q65sync.h>

#define FT8D_N 174
#define FT8D_K 91
#define FT8D_M 83
#define FT8D_MAXITER 30
#define FT8D_MAXOSD 3
#define FT8D_BOXN 5000
#define FT8D_BOXF 525001

/* Parity tables from ldpc_174_91_c_parity.f90, converted to
 * 0-based indices. ft8_nm rows past ft8_nrw hold -1 and are
 * never read; upstream pads them with 0 and bounds every
 * loop by nrw the same way. */
static const int8_t ft8_mn[174][3] = {
    { 15, 44, 72 },
    { 24, 50, 61 },
    { 32, 57, 77 },
    { 0, 43, 44 },
    { 1, 6, 60 },
    { 2, 5, 53 },
    { 3, 34, 47 },
    { 4, 12, 20 },
    { 7, 55, 78 },
    { 8, 63, 68 },
    { 9, 18, 65 },
    { 10, 35, 59 },
    { 11, 36, 57 },
    { 13, 31, 42 },
    { 14, 62, 79 },
    { 16, 27, 76 },
    { 17, 73, 82 },
    { 21, 52, 80 },
    { 22, 29, 33 },
    { 23, 30, 39 },
    { 25, 40, 75 },
    { 26, 56, 69 },
    { 28, 48, 64 },
    { 2, 37, 77 },
    { 4, 38, 81 },
    { 45, 49, 72 },
    { 50, 51, 73 },
    { 54, 70, 71 },
    { 43, 66, 71 },
    { 42, 67, 77 },
    { 0, 31, 58 },
    { 1, 5, 70 },
    { 3, 15, 53 },
    { 6, 64, 66 },
    { 7, 29, 41 },
    { 8, 21, 30 },
    { 9, 17, 75 },
    { 10, 22, 81 },
    { 11, 27, 60 },
    { 12, 51, 78 },
    { 13, 49, 50 },
    { 14, 80, 82 },
    { 16, 28, 59 },
    { 18, 32, 63 },
    { 19, 25, 72 },
    { 20, 33, 39 },
    { 23, 26, 76 },
    { 24, 54, 57 },
    { 34, 52, 65 },
    { 35, 47, 67 },
    { 36, 45, 74 },
    { 37, 44, 46 },
    { 38, 56, 68 },
    { 40, 55, 61 },
    { 19, 48, 52 },
    { 45, 51, 62 },
    { 44, 69, 74 },
    { 26, 34, 79 },
    { 0, 14, 29 },
    { 1, 67, 79 },
    { 2, 35, 50 },
    { 3, 27, 50 },
    { 4, 30, 55 },
    { 5, 19, 36 },
    { 6, 39, 81 },
    { 7, 59, 68 },
    { 8, 9, 48 },
    { 10, 43, 56 },
    { 11, 38, 58 },
    { 12, 23, 54 },
    { 13, 20, 64 },
    { 15, 70, 77 },
    { 16, 29, 75 },
    { 17, 24, 79 },
    { 18, 60, 82 },
    { 21, 37, 76 },
    { 22, 40, 49 },
    { 6, 25, 57 },
    { 28, 31, 80 },
    { 32, 39, 72 },
    { 17, 33, 47 },
    { 12, 41, 63 },
    { 4, 25, 42 },
    { 46, 68, 71 },
    { 53, 54, 69 },
    { 44, 61, 67 },
    { 9, 62, 66 },
    { 13, 65, 71 },
    { 21, 59, 73 },
    { 34, 38, 78 },
    { 0, 45, 63 },
    { 0, 23, 65 },
    { 1, 4, 69 },
    { 2, 30, 64 },
    { 3, 48, 57 },
    { 0, 3, 4 },
    { 5, 59, 66 },
    { 6, 31, 74 },
    { 7, 47, 81 },
    { 8, 34, 40 },
    { 9, 38, 61 },
    { 10, 13, 60 },
    { 11, 70, 73 },
    { 12, 22, 77 },
    { 10, 34, 54 },
    { 14, 15, 78 },
    { 6, 8, 15 },
    { 16, 53, 62 },
    { 17, 49, 56 },
    { 18, 29, 46 },
    { 19, 63, 79 },
    { 20, 27, 68 },
    { 21, 24, 42 },
    { 12, 21, 36 },
    { 1, 46, 50 },
    { 22, 53, 73 },
    { 25, 33, 71 },
    { 26, 35, 36 },
    { 20, 35, 62 },
    { 28, 39, 43 },
    { 18, 25, 56 },
    { 2, 45, 81 },
    { 13, 14, 57 },
    { 32, 51, 52 },
    { 29, 42, 51 },
    { 5, 8, 51 },
    { 26, 32, 64 },
    { 24, 68, 72 },
    { 37, 54, 82 },
    { 19, 38, 76 },
    { 17, 28, 55 },
    { 31, 47, 70 },
    { 41, 50, 58 },
    { 27, 43, 78 },
    { 33, 59, 61 },
    { 30, 44, 60 },
    { 45, 67, 76 },
    { 5, 23, 75 },
    { 7, 9, 77 },
    { 39, 40, 69 },
    { 16, 49, 52 },
    { 41, 65, 67 },
    { 3, 21, 71 },
    { 35, 63, 80 },
    { 12, 28, 46 },
    { 1, 7, 80 },
    { 55, 66, 72 },
    { 4, 37, 49 },
    { 11, 37, 63 },
    { 58, 71, 79 },
    { 2, 25, 78 },
    { 44, 75, 80 },
    { 0, 64, 73 },
    { 6, 17, 76 },
    { 10, 55, 58 },
    { 13, 38, 53 },
    { 15, 36, 65 },
    { 9, 27, 54 },
    { 14, 59, 69 },
    { 16, 24, 81 },
    { 19, 29, 30 },
    { 11, 66, 67 },
    { 22, 74, 79 },
    { 26, 31, 61 },
    { 23, 68, 74 },
    { 18, 20, 70 },
    { 33, 52, 60 },
    { 34, 45, 46 },
    { 32, 58, 75 },
    { 39, 42, 82 },
    { 40, 41, 62 },
    { 48, 74, 82 },
    { 19, 43, 47 },
    { 41, 48, 56 },
};
static const int16_t ft8_nm[83][7] = {
    { 3, 30, 58, 90, 91, 95, 152 },
    { 4, 31, 59, 92, 114, 145, -1 },
    { 5, 23, 60, 93, 121, 150, -1 },
    { 6, 32, 61, 94, 95, 142, -1 },
    { 7, 24, 62, 82, 92, 95, 147 },
    { 5, 31, 63, 96, 125, 137, -1 },
    { 4, 33, 64, 77, 97, 106, 153 },
    { 8, 34, 65, 98, 138, 145, -1 },
    { 9, 35, 66, 99, 106, 125, -1 },
    { 10, 36, 66, 86, 100, 138, 157 },
    { 11, 37, 67, 101, 104, 154, -1 },
    { 12, 38, 68, 102, 148, 161, -1 },
    { 7, 39, 69, 81, 103, 113, 144 },
    { 13, 40, 70, 87, 101, 122, 155 },
    { 14, 41, 58, 105, 122, 158, -1 },
    { 0, 32, 71, 105, 106, 156, -1 },
    { 15, 42, 72, 107, 140, 159, -1 },
    { 16, 36, 73, 80, 108, 130, 153 },
    { 10, 43, 74, 109, 120, 165, -1 },
    { 44, 54, 63, 110, 129, 160, 172 },
    { 7, 45, 70, 111, 118, 165, -1 },
    { 17, 35, 75, 88, 112, 113, 142 },
    { 18, 37, 76, 103, 115, 162, -1 },
    { 19, 46, 69, 91, 137, 164, -1 },
    { 1, 47, 73, 112, 127, 159, -1 },
    { 20, 44, 77, 82, 116, 120, 150 },
    { 21, 46, 57, 117, 126, 163, -1 },
    { 15, 38, 61, 111, 133, 157, -1 },
    { 22, 42, 78, 119, 130, 144, -1 },
    { 18, 34, 58, 72, 109, 124, 160 },
    { 19, 35, 62, 93, 135, 160, -1 },
    { 13, 30, 78, 97, 131, 163, -1 },
    { 2, 43, 79, 123, 126, 168, -1 },
    { 18, 45, 80, 116, 134, 166, -1 },
    { 6, 48, 57, 89, 99, 104, 167 },
    { 11, 49, 60, 117, 118, 143, -1 },
    { 12, 50, 63, 113, 117, 156, -1 },
    { 23, 51, 75, 128, 147, 148, -1 },
    { 24, 52, 68, 89, 100, 129, 155 },
    { 19, 45, 64, 79, 119, 139, 169 },
    { 20, 53, 76, 99, 139, 170, -1 },
    { 34, 81, 132, 141, 170, 173, -1 },
    { 13, 29, 82, 112, 124, 169, -1 },
    { 3, 28, 67, 119, 133, 172, -1 },
    { 0, 3, 51, 56, 85, 135, 151 },
    { 25, 50, 55, 90, 121, 136, 167 },
    { 51, 83, 109, 114, 144, 167, -1 },
    { 6, 49, 80, 98, 131, 172, -1 },
    { 22, 54, 66, 94, 171, 173, -1 },
    { 25, 40, 76, 108, 140, 147, -1 },
    { 1, 26, 40, 60, 61, 114, 132 },
    { 26, 39, 55, 123, 124, 125, -1 },
    { 17, 48, 54, 123, 140, 166, -1 },
    { 5, 32, 84, 107, 115, 155, -1 },
    { 27, 47, 69, 84, 104, 128, 157 },
    { 8, 53, 62, 130, 146, 154, -1 },
    { 21, 52, 67, 108, 120, 173, -1 },
    { 2, 12, 47, 77, 94, 122, -1 },
    { 30, 68, 132, 149, 154, 168, -1 },
    { 11, 42, 65, 88, 96, 134, 158 },
    { 4, 38, 74, 101, 135, 166, -1 },
    { 1, 53, 85, 100, 134, 163, -1 },
    { 14, 55, 86, 107, 118, 170, -1 },
    { 9, 43, 81, 90, 110, 143, 148 },
    { 22, 33, 70, 93, 126, 152, -1 },
    { 10, 48, 87, 91, 141, 156, -1 },
    { 28, 33, 86, 96, 146, 161, -1 },
    { 29, 49, 59, 85, 136, 141, 161 },
    { 9, 52, 65, 83, 111, 127, 164 },
    { 21, 56, 84, 92, 139, 158, -1 },
    { 27, 31, 71, 102, 131, 165, -1 },
    { 27, 28, 83, 87, 116, 142, 149 },
    { 0, 25, 44, 79, 127, 146, -1 },
    { 16, 26, 88, 102, 115, 152, -1 },
    { 50, 56, 97, 162, 164, 171, -1 },
    { 20, 36, 72, 137, 151, 168, -1 },
    { 15, 46, 75, 129, 136, 153, -1 },
    { 2, 23, 29, 71, 103, 138, -1 },
    { 8, 39, 89, 105, 133, 150, -1 },
    { 14, 57, 59, 73, 110, 149, 162 },
    { 17, 41, 78, 143, 145, 151, -1 },
    { 24, 37, 64, 98, 121, 159, -1 },
    { 16, 41, 74, 128, 169, 171, -1 },
};
static const int8_t ft8_nrw[83] = {
    7, 6, 6, 6, 7, 6, 7, 6, 6, 7, 6, 6, 7, 7, 6, 6,
    6, 7, 6, 7, 6, 7, 6, 6, 6, 7, 6, 6, 6, 7, 6, 6,
    6, 6, 7, 6, 6, 6, 7, 7, 6, 6, 6, 6, 7, 7, 6, 6,
    6, 6, 7, 6, 6, 6, 7, 6, 6, 6, 6, 7, 6, 6, 6, 7,
    6, 6, 6, 7, 7, 6, 6, 7, 6, 6, 6, 6, 6, 6, 6, 7,
    6, 6, 6,
};

struct wsjtx_ft8decode {
    wsjtx_ft8code_t *code;
    int gen_cached;
    int gen_k;
    int8_t gen[FT8D_K][FT8D_N];
    float toc[FT8D_M][7];
    float tov[FT8D_N][3];
    float tanhtoc[FT8D_M][7];
    float zn[FT8D_N];
    float zsum[FT8D_N];
    float zsave[FT8D_N][FT8D_MAXOSD];
    int8_t genmrb[FT8D_K][FT8D_N];
    int8_t g2[FT8D_N][FT8D_K];
    int box_indexes[FT8D_BOXN][2];
    int box_fp[FT8D_BOXF];
    int box_np[FT8D_BOXN];
    int box_lastpat;
    int box_inext;
    int traj_len;
    int traj_ncheck[FT8D_MAXITER + 1];
    int traj_ncnt[FT8D_MAXITER + 1];
};

wsjtx_ft8decode_t *wsjtx_ft8decode_alloc(void)
{
    wsjtx_ft8decode_t *d;

    d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    d->code = wsjtx_ft8code_alloc();
    if (!d->code) {
        free(d);
        return NULL;
    }
    return d;
}

void wsjtx_ft8decode_free(wsjtx_ft8decode_t *d)
{
    if (!d)
        return;
    wsjtx_ft8code_free(d->code);
    free(d);
}

/* Piecewise-linear atanh from platanh.f90. The undecorated
 * constants upstream are default REAL, so every comparison
 * and operation here stays single precision. */
static float ft8_platanh(float x)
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

/* CRC14 remainder from get_crc14.f90. len covers message
 * plus CRC field; a zero remainder checks a received word. */
static int ft8_crc14(const int *mc, int len)
{
    static const int p[15] = {
        1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1
    };
    int r[15];
    int i, j, ncrc;

    for (i = 0; i < 15; i++)
        r[i] = mc[i] & 1;
    for (i = 0; i <= len - 15; i++) {
        int r1, tmp;

        r[14] = mc[i + 14] & 1;
        r1 = r[0];
        for (j = 0; j < 15; j++)
            r[j] = (r[j] + r1 * p[j]) & 1;
        tmp = r[0];
        for (j = 0; j < 14; j++)
            r[j] = r[j + 1];
        r[14] = tmp;
    }
    ncrc = 0;
    for (i = 0; i < 14; i++)
        ncrc = ncrc * 2 + (r[i] & 1);
    return ncrc;
}

/* Check a 174-bit candidate: first 91 bits carry message
 * plus CRC14 with five zero bits gap-filled like upstream. */
static int ft8_check_cw(const int *cw)
{
    int m96[96];
    int i;

    for (i = 0; i < 96; i++)
        m96[i] = 0;
    for (i = 0; i < 77; i++)
        m96[i] = cw[i] & 1;
    for (i = 0; i < 14; i++)
        m96[82 + i] = cw[77 + i] & 1;
    return ft8_crc14(m96, 96);
}

/* Hard errors of cw against llr signs, plus the flip
 * distance accumulated in index order. */
static int ft8_hard_errors(const int *cw, const float *llr,
    float *dmin)
{
    float d = 0.0f;
    int n = 0;
    int i;

    for (i = 0; i < FT8D_N; i++) {
        if ((2 * cw[i] - 1) * llr[i] < 0.0f) {
            n++;
            d += fabsf(llr[i]);
        }
    }
    *dmin = d;
    return n;
}

static void ft8_mrbencode(const int8_t *me, int8_t *codeword,
    const int8_t g2[FT8D_N][FT8D_K], int k)
{
    int i, j;

    for (i = 0; i < FT8D_N; i++)
        codeword[i] = 0;
    for (j = 0; j < k; j++) {
        if (me[j] == 1) {
            for (i = 0; i < FT8D_N; i++)
                codeword[i] = (int8_t)(codeword[i] ^ g2[i][j]);
        }
    }
}

/* Next test error pattern; iflag goes negative past the
 * last weight-iorder pattern. Mirrors nextpat91. */
static void ft8_nextpat(int8_t *mi, int k, int iorder,
    int *iflag)
{
    int8_t ms[FT8D_K];
    int ind = -1;
    int i, nz;

    for (i = 0; i < k - 1; i++) {
        if (mi[i] == 0 && mi[i + 1] == 1)
            ind = i;
    }
    if (ind < 0) {
        *iflag = ind;
        return;
    }
    for (i = 0; i < k; i++)
        ms[i] = 0;
    for (i = 0; i < ind; i++)
        ms[i] = mi[i];
    ms[ind] = 1;
    ms[ind + 1] = 0;
    if (ind + 1 < k - 1) {
        nz = iorder;
        for (i = 0; i < k; i++)
            nz -= ms[i];
        for (i = k - nz; i < k; i++)
            ms[i] = 1;
    }
    for (i = 0; i < k; i++)
        mi[i] = ms[i];
    for (i = 0; i < k; i++) {
        if (mi[i] == 1) {
            *iflag = i;
            return;
        }
    }
}

static void ft8_boxit(wsjtx_ft8decode_t *d, const int8_t *e2,
    int ntau, int npindex, int i1, int i2, int *reset)
{
    int ipat = 0;
    int i, ip;

    if (*reset) {
        for (i = 0; i < FT8D_BOXN; i++) {
            d->box_indexes[i][0] = -1;
            d->box_indexes[i][1] = -1;
            d->box_np[i] = -1;
        }
        for (i = 0; i < FT8D_BOXF; i++)
            d->box_fp[i] = -1;
        *reset = 0;
    }
    d->box_indexes[npindex][0] = i1;
    d->box_indexes[npindex][1] = i2;
    for (i = 0; i < ntau; i++) {
        if (e2[i] == 1)
            ipat |= 1 << (ntau - 1 - i);
    }
    ip = d->box_fp[ipat];
    if (ip == -1) {
        d->box_fp[ipat] = npindex;
    } else {
        while (d->box_np[ip] != -1)
            ip = d->box_np[ip];
        d->box_np[ip] = npindex;
    }
}

static void ft8_fetchit(wsjtx_ft8decode_t *d, const int8_t *e2,
    int ntau, int *i1, int *i2, int *reset)
{
    int ipat = 0;
    int ibox;
    int i;

    if (*reset) {
        d->box_lastpat = -1;
        *reset = 0;
    }
    for (i = 0; i < ntau; i++) {
        if (e2[i] == 1)
            ipat |= 1 << (ntau - 1 - i);
    }
    ibox = d->box_fp[ipat];
    if (d->box_lastpat != ipat && ibox >= 0) {
        *i1 = d->box_indexes[ibox][0];
        *i2 = d->box_indexes[ibox][1];
        d->box_inext = d->box_np[ibox];
    } else if (d->box_lastpat == ipat && d->box_inext >= 0) {
        *i1 = d->box_indexes[d->box_inext][0];
        *i2 = d->box_indexes[d->box_inext][1];
        d->box_inext = d->box_np[d->box_inext];
    } else {
        *i1 = -1;
        *i2 = -1;
        d->box_inext = -1;
    }
    d->box_lastpat = ipat;
}

/* Fill the cached OSD generator, refilling when k differs.
 * Upstream save-caches the first k and assumes it never
 * changes, which holds in real use; refilling keeps varied-k
 * calls history-independent and in bounds. */
static void ft8_gen_fill(wsjtx_ft8decode_t *d, int k)
{
    int m91[FT8D_K];
    int cw[FT8D_N];
    int m96[96];
    int i, j, ncrc;

    if (d->gen_cached && d->gen_k == k)
        return;
    for (i = 0; i < k; i++) {
        for (j = 0; j < FT8D_K; j++)
            m91[j] = 0;
        m91[i] = 1;
        if (i < 77) {
            for (j = 0; j < 96; j++)
                m96[j] = 0;
            for (j = 0; j < FT8D_K; j++)
                m96[j] = m91[j];
            ncrc = ft8_crc14(m96, 96);
            for (j = 0; j < 14; j++)
                m91[77 + j] = (ncrc >> (13 - j)) & 1;
            for (j = 77; j < k; j++)
                m91[j] = 0;
        }
        wsjtx_ft8code_encode_nocrc(d->code, m91, cw);
        for (j = 0; j < FT8D_N; j++)
            d->gen[i][j] = (int8_t)(cw[j] & 1);
    }
    d->gen_cached = 1;
    d->gen_k = k;
}

static int ft8_osd(wsjtx_ft8decode_t *d, const float *llr, int k,
    const signed char *apmask, int ndeep, int *message91,
    int *cw, float *dmin)
{
    int8_t hdec[FT8D_N];
    int8_t c0[FT8D_N];
    int8_t ce[FT8D_N];
    int8_t m0[FT8D_K];
    int8_t me[FT8D_K];
    int8_t mi[FT8D_K];
    int8_t misub[FT8D_K];
    int8_t e2sub[FT8D_N];
    int8_t e2[FT8D_N];
    int8_t ui[FT8D_N];
    int8_t r2pat[FT8D_N];
    int8_t tmpc[FT8D_N];
    int8_t tmpm[FT8D_K];
    int8_t apmaskr[FT8D_N];
    int8_t best[FT8D_N];
    float absrx[FT8D_N];
    float tmpr[FT8D_N];
    int indices[FT8D_N];
    int indx[FT8D_N];
    int nord, npre1, npre2, nt, ntheta, ntau = 0;
    int nhardmin;
    float dminl;
    int i, j;

    if (k < 77 || k > FT8D_K)
        return 0;
    ft8_gen_fill(d, k);
    for (i = 0; i < FT8D_N; i++) {
        apmaskr[i] = apmask ? apmask[i] : 0;
        hdec[i] = (int8_t)(llr[i] >= 0.0f);
        absrx[i] = fabsf(llr[i]);
    }
    wsjtx_q65sync_indexx(absrx, FT8D_N, indx);
    for (i = 0; i < FT8D_N; i++) {
        int col = indx[FT8D_N - 1 - i];

        for (j = 0; j < k; j++)
            d->genmrb[j][i] = d->gen[j][col];
        indices[i] = col;
    }
    for (i = 0; i < k; i++) {
        for (j = i; j < k + 20 && j < FT8D_N; j++) {
            if (d->genmrb[i][j] == 1) {
                int ii, jj;

                if (j != i) {
                    for (jj = 0; jj < k; jj++) {
                        tmpm[jj] = d->genmrb[jj][i];
                        d->genmrb[jj][i] = d->genmrb[jj][j];
                        d->genmrb[jj][j] = tmpm[jj];
                    }
                    jj = indices[i];
                    indices[i] = indices[j];
                    indices[j] = jj;
                }
                for (ii = 0; ii < k; ii++) {
                    if (ii != i && d->genmrb[ii][i] == 1) {
                        for (jj = 0; jj < FT8D_N; jj++) {
                            d->genmrb[ii][jj] = (int8_t)(
                                d->genmrb[ii][jj] ^ d->genmrb[i][jj]);
                        }
                    }
                }
                break;
            }
        }
    }
    for (i = 0; i < FT8D_N; i++) {
        for (j = 0; j < k; j++)
            d->g2[i][j] = d->genmrb[j][i];
    }
    for (i = 0; i < FT8D_N; i++) {
        tmpc[i] = hdec[indices[i]];
        tmpr[i] = absrx[indices[i]];
    }
    for (i = 0; i < FT8D_N; i++) {
        hdec[i] = tmpc[i];
        absrx[i] = tmpr[i];
        tmpc[i] = apmaskr[indices[i]];
    }
    for (i = 0; i < FT8D_N; i++)
        apmaskr[i] = tmpc[i];
    for (i = 0; i < k; i++)
        m0[i] = hdec[i];
    ft8_mrbencode(m0, c0, d->g2, k);
    nhardmin = 0;
    dminl = 0.0f;
    for (i = 0; i < FT8D_N; i++) {
        int nxor = c0[i] ^ hdec[i];

        nhardmin += nxor;
        dminl += (float)nxor * absrx[i];
    }
    for (i = 0; i < FT8D_N; i++)
        best[i] = c0[i];

    if (ndeep == 0)
        goto reorder;
    if (ndeep > 6)
        ndeep = 6;
    if (ndeep == 1) {
        nord = 1;
        npre1 = 0;
        npre2 = 0;
        nt = 40;
        ntheta = 12;
    } else if (ndeep == 2) {
        nord = 1;
        npre1 = 1;
        npre2 = 0;
        nt = 40;
        ntheta = 10;
    } else if (ndeep == 3) {
        nord = 1;
        npre1 = 1;
        npre2 = 1;
        nt = 40;
        ntheta = 12;
        ntau = 14;
    } else if (ndeep == 4) {
        nord = 2;
        npre1 = 1;
        npre2 = 1;
        nt = 40;
        ntheta = 12;
        ntau = 17;
    } else if (ndeep == 5) {
        nord = 3;
        npre1 = 1;
        npre2 = 1;
        nt = 40;
        ntheta = 12;
        ntau = 15;
    } else {
        nord = 4;
        npre1 = 1;
        npre2 = 1;
        nt = 95;
        ntheta = 12;
        ntau = 15;
    }

    for (i = 1; i <= nord; i++) {
        int iorder = i;
        int iflag;

        for (j = 0; j < k - iorder; j++)
            misub[j] = 0;
        for (j = k - iorder; j < k; j++)
            misub[j] = 1;
        iflag = k - iorder;
        while (iflag >= 0) {
            int iend = (iorder == nord && npre1 == 0) ? iflag : 0;
            int n1;
            float d1 = 0.0f;

            for (n1 = iflag; n1 >= iend; n1--) {
                int skip = 0;
                int nd1kpt, n2;
                float dd;

                for (j = 0; j < k; j++)
                    mi[j] = misub[j];
                mi[n1] = 1;
                for (j = 0; j < k; j++) {
                    if ((apmaskr[j] & mi[j]) == 1) {
                        skip = 1;
                        break;
                    }
                }
                if (skip)
                    continue;
                for (j = 0; j < k; j++)
                    me[j] = (int8_t)(m0[j] ^ mi[j]);
                if (n1 == iflag) {
                    ft8_mrbencode(me, ce, d->g2, k);
                    nd1kpt = 1;
                    for (j = 0; j < FT8D_N - k; j++) {
                        e2sub[j] = (int8_t)(ce[k + j] ^ hdec[k + j]);
                        e2[j] = e2sub[j];
                        if (j < nt)
                            nd1kpt += e2sub[j];
                    }
                    d1 = 0.0f;
                    for (j = 0; j < k; j++)
                        d1 += (float)(me[j] ^ hdec[j]) * absrx[j];
                } else {
                    nd1kpt = 2;
                    for (j = 0; j < FT8D_N - k; j++) {
                        e2[j] = (int8_t)(e2sub[j] ^ d->g2[k + j][n1]);
                        if (j < nt)
                            nd1kpt += e2[j];
                    }
                }
                if (nd1kpt <= ntheta) {
                    ft8_mrbencode(me, ce, d->g2, k);
                    if (n1 == iflag) {
                        dd = d1;
                        for (j = 0; j < FT8D_N - k; j++)
                            dd += (float)e2sub[j] * absrx[k + j];
                    } else {
                        dd = d1 + (float)(ce[n1] ^ hdec[n1]) * absrx[n1];
                        for (j = 0; j < FT8D_N - k; j++)
                            dd += (float)e2[j] * absrx[k + j];
                    }
                    if (dd < dminl) {
                        dminl = dd;
                        nhardmin = 0;
                        for (n2 = 0; n2 < FT8D_N; n2++) {
                            best[n2] = ce[n2];
                            nhardmin += ce[n2] ^ hdec[n2];
                        }
                    }
                }
            }
            ft8_nextpat(misub, k, iorder, &iflag);
        }
    }

    if (npre2 == 1) {
        int reset = 1;
        int ntotal = 0;
        int i2;

        for (i = k - 1; i >= 0; i--) {
            for (j = i - 1; j >= 0; j--) {
                for (i2 = 0; i2 < ntau; i2++)
                    mi[i2] = (int8_t)(d->g2[k + i2][i] ^ d->g2[k + i2][j]);
                ft8_boxit(d, mi, ntau, ntotal, i, j, &reset);
                ntotal++;
            }
        }
        reset = 1;
        for (j = 0; j < k - nord; j++)
            misub[j] = 0;
        for (j = k - nord; j < k; j++)
            misub[j] = 1;
        i = k - nord;
        while (i >= 0) {
            int iflag = i;

            for (j = 0; j < k; j++)
                me[j] = (int8_t)(m0[j] ^ misub[j]);
            ft8_mrbencode(me, ce, d->g2, k);
            for (j = 0; j < FT8D_N - k; j++)
                e2sub[j] = (int8_t)(ce[k + j] ^ hdec[k + j]);
            for (i2 = 0; i2 <= ntau; i2++) {
                int in1, in2;

                for (j = 0; j < FT8D_N - k; j++)
                    ui[j] = 0;
                if (i2 > 0)
                    ui[i2 - 1] = 1;
                for (j = 0; j < FT8D_N - k; j++)
                    r2pat[j] = (int8_t)(e2sub[j] ^ ui[j]);
                for (;;) {
                    int w = 0;

                    ft8_fetchit(d, r2pat, ntau, &in1, &in2, &reset);
                    if (in1 < 0 || in2 < 0)
                        break;
                    for (j = 0; j < k; j++)
                        mi[j] = misub[j];
                    mi[in1] = 1;
                    mi[in2] = 1;
                    for (j = 0; j < k; j++)
                        w += mi[j];
                    if (w >= nord + npre1 + npre2) {
                        int ok = 1;

                        for (j = 0; j < k; j++) {
                            if ((apmaskr[j] & mi[j]) == 1) {
                                ok = 0;
                                break;
                            }
                        }
                        if (ok) {
                            float dd = 0.0f;

                            for (j = 0; j < k; j++)
                                me[j] = (int8_t)(m0[j] ^ mi[j]);
                            ft8_mrbencode(me, ce, d->g2, k);
                            for (j = 0; j < FT8D_N; j++)
                                dd += (float)(ce[j] ^ hdec[j]) * absrx[j];
                            if (dd < dminl) {
                                dminl = dd;
                                nhardmin = 0;
                                for (j = 0; j < FT8D_N; j++) {
                                    best[j] = ce[j];
                                    nhardmin += ce[j] ^ hdec[j];
                                }
                            }
                        }
                    }
                }
            }
            ft8_nextpat(misub, k, nord, &iflag);
            i = iflag;
        }
    }

reorder:
    for (i = 0; i < FT8D_N; i++)
        tmpc[indices[i]] = best[i];
    for (i = 0; i < FT8D_N; i++)
        cw[i] = tmpc[i];
    for (i = 0; i < FT8D_K; i++)
        message91[i] = cw[i];
    *dmin = dminl;
    if (ft8_check_cw(cw) != 0)
        nhardmin = -nhardmin;
    return nhardmin;
}

int wsjtx_ft8decode_decode(wsjtx_ft8decode_t *d,
    const float llr[174], int keff, int maxosd, int norder,
    const signed char apmask[174], int message91[91],
    int cw[174], int *nhard, float *dmin)
{
    int nosd, mosd, iter;
    int ncnt = 0;
    int nclast = 0;
    int i, j;

    if (!d || !llr || !message91 || !cw || !nhard || !dmin)
        return -1;
    if (keff < 77 || keff > 91)
        return -1;
    mosd = maxosd;
    if (mosd > FT8D_MAXOSD)
        mosd = FT8D_MAXOSD;
    nosd = 0;
    if (mosd == 0)
        nosd = 1;
    else if (mosd > 0)
        nosd = mosd;
    for (i = 0; i < FT8D_M; i++) {
        for (j = 0; j < 7; j++) {
            d->toc[i][j] = 0.0f;
            d->tanhtoc[i][j] = 0.0f;
        }
    }
    for (i = 0; i < FT8D_N; i++) {
        d->tov[i][0] = 0.0f;
        d->tov[i][1] = 0.0f;
        d->tov[i][2] = 0.0f;
        d->zsum[i] = 0.0f;
        for (j = 0; j < FT8D_MAXOSD; j++)
            d->zsave[i][j] = 0.0f;
    }
    if (mosd == 0) {
        for (i = 0; i < FT8D_N; i++)
            d->zsave[i][0] = llr[i];
    }
    for (j = 0; j < FT8D_M; j++) {
        for (i = 0; i < ft8_nrw[j]; i++)
            d->toc[j][i] = llr[ft8_nm[j][i]];
    }
    d->traj_len = 0;
    for (iter = 0; iter <= FT8D_MAXITER; iter++) {
        int ncheck = 0;

        for (i = 0; i < FT8D_N; i++) {
            if (!apmask || apmask[i] != 1)
                d->zn[i] = llr[i] +
                    (d->tov[i][0] + d->tov[i][1] + d->tov[i][2]);
            else
                d->zn[i] = llr[i];
            d->zsum[i] += d->zn[i];
        }
        if (iter > 0 && iter <= mosd) {
            for (i = 0; i < FT8D_N; i++)
                d->zsave[i][iter - 1] = d->zsum[i];
        }
        for (i = 0; i < FT8D_N; i++)
            cw[i] = d->zn[i] > 0.0f;
        for (j = 0; j < FT8D_M; j++) {
            int synd = 0;

            for (i = 0; i < ft8_nrw[j]; i++)
                synd += cw[ft8_nm[j][i]];
            if ((synd & 1) != 0)
                ncheck++;
        }
        d->traj_ncheck[d->traj_len] = ncheck;
        d->traj_ncnt[d->traj_len] = ncnt;
        d->traj_len++;
        if (ncheck == 0) {
            float dm;

            *nhard = ft8_hard_errors(cw, llr, &dm);
            if (ft8_check_cw(cw) == 0) {
                for (i = 0; i < FT8D_K; i++)
                    message91[i] = cw[i];
                *dmin = dm;
                return 1;
            }
        }
        if (iter > 0) {
            int nd = ncheck - nclast;

            if (nd < 0)
                ncnt = 0;
            else
                ncnt++;
            if (ncnt >= 5 && iter >= 10 && ncheck > 15) {
                *nhard = -1;
                break;
            }
        }
        nclast = ncheck;
        for (j = 0; j < FT8D_M; j++) {
            for (i = 0; i < ft8_nrw[j]; i++) {
                int ibj = ft8_nm[j][i];
                float t = d->zn[ibj];
                int kk;

                for (kk = 0; kk < 3; kk++) {
                    if (ft8_mn[ibj][kk] == j)
                        t -= d->tov[ibj][kk];
                }
                d->toc[j][i] = t;
            }
        }
        for (j = 0; j < FT8D_M; j++) {
            for (i = 0; i < 7; i++)
                d->tanhtoc[j][i] = tanhf(-d->toc[j][i] / 2.0f);
        }
        for (j = 0; j < FT8D_N; j++) {
            for (i = 0; i < 3; i++) {
                int ichk = ft8_mn[j][i];
                float tmn = 1.0f;
                int r;

                for (r = 0; r < ft8_nrw[ichk]; r++) {
                    if (ft8_nm[ichk][r] != j)
                        tmn *= d->tanhtoc[ichk][r];
                }
                d->tov[j][i] = 2.0f * ft8_platanh(-tmn);
            }
        }
    }
    for (i = 0; i < nosd; i++) {
        float dm;
        int no;

        for (j = 0; j < FT8D_N; j++)
            d->zn[j] = d->zsave[j][i];
        no = ft8_osd(d, d->zn, keff, apmask, norder, message91,
            cw, &dm);
        if (no > 0) {
            float dm2;

            *nhard = no;
            ft8_hard_errors(cw, llr, &dm2);
            *dmin = dm2;
            return 2;
        }
    }
    *nhard = -1;
    return 0;
}

int wsjtx_ft8decode_traj_len(const wsjtx_ft8decode_t *d)
{
    return d ? d->traj_len : 0;
}

int wsjtx_ft8decode_traj_ncheck(const wsjtx_ft8decode_t *d, int i)
{
    if (!d || i < 0 || i >= d->traj_len)
        return -1;
    return d->traj_ncheck[i];
}

int wsjtx_ft8decode_traj_ncnt(const wsjtx_ft8decode_t *d, int i)
{
    if (!d || i < 0 || i >= d->traj_len)
        return -1;
    return d->traj_ncnt[i];
}
