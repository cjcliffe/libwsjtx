/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <stdlib.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/ft8code.h>

#define FT4_NTONES 103
#define FT4_NDATA 87

struct wsjtx_ft4code {
    wsjtx_ft8code_t *code;
};

static const int ft4_icos4a[4] = { 0, 1, 3, 2 };
static const int ft4_icos4b[4] = { 1, 0, 2, 3 };
static const int ft4_icos4c[4] = { 2, 3, 1, 0 };
static const int ft4_icos4d[4] = { 3, 2, 0, 1 };
static const int ft4_graymap[4] = { 0, 1, 3, 2 };
static const int ft4_rvec[77] = {
    0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0,
    1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0,
    1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 1, 1, 0, 0, 1, 0, 1, 0, 1,
    0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1
};

wsjtx_ft4code_t *wsjtx_ft4code_alloc(void)
{
    wsjtx_ft4code_t *f = (wsjtx_ft4code_t *)calloc(1, sizeof(*f));

    if (f == NULL)
        return NULL;
    f->code = wsjtx_ft8code_alloc();
    if (f->code == NULL) {
        free(f);
        return NULL;
    }
    return f;
}

void wsjtx_ft4code_free(wsjtx_ft4code_t *f)
{
    if (f == NULL)
        return;
    wsjtx_ft8code_free(f->code);
    free(f);
}

static void ft4_assemble(const int cw[174], int tones[103])
{
    int itmp[FT4_NDATA];
    int i;

    for (i = 0; i < FT4_NDATA; i++) {
        int is = cw[2 * i] * 2 + cw[2 * i + 1];

        itmp[i] = ft4_graymap[is];
    }
    for (i = 0; i < 4; i++) {
        tones[i] = ft4_icos4a[i];
        tones[33 + i] = ft4_icos4b[i];
        tones[66 + i] = ft4_icos4c[i];
        tones[99 + i] = ft4_icos4d[i];
    }
    for (i = 0; i < 29; i++) {
        tones[4 + i] = itmp[i];
        tones[37 + i] = itmp[29 + i];
        tones[70 + i] = itmp[58 + i];
    }
}

void wsjtx_ft4code_encode(wsjtx_ft4code_t *f, const char c77[77],
    int tones[103], int codeword[174])
{
    char scr[77];
    int message[91];
    int cw[174];
    int crc, i;

    for (i = 0; i < 77; i++)
        scr[i] = ((c77[i] == '1') ^ ft4_rvec[i]) ? '1' : '0';
    crc = wsjtx_ft8code_crc14(f->code, scr);
    for (i = 0; i < 77; i++)
        message[i] = scr[i] == '1';
    for (i = 0; i < 14; i++)
        message[77 + i] = (crc >> (13 - i)) & 1;
    wsjtx_ft8code_encode_nocrc(f->code, message, cw);
    if (codeword != NULL) {
        for (i = 0; i < 174; i++)
            codeword[i] = cw[i];
    }
    ft4_assemble(cw, tones);
}

void wsjtx_ft4code_encode_bits(wsjtx_ft4code_t *f,
    const int message77[77], int tones[103])
{
    char c77[77];
    int i;

    for (i = 0; i < 77; i++)
        c77[i] = message77[i] == 1 ? '1' : '0';
    wsjtx_ft4code_encode(f, c77, tones, NULL);
}
