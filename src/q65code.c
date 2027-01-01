/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */

/* q65.h declares a static helper this file never defines, a
 * case GCC reports at end of translation unit. Clang needs its
 * own spelling: it also warns on the bare prototype, which the
 * GCC spelling does not cover. */
#ifdef __clang__
#pragma clang diagnostic ignored "-Wunused-function"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "namespace.h"
#include "q65.h"
#include "qra15_65_64_irr_e23.h"
#include <stdlib.h>
#include <string.h>
#include <wsjtx/q65code.h>

struct wsjtx_q65code {
    q65_codec_ds codec;
};

wsjtx_q65code_t *wsjtx_q65code_alloc(void)
{
    wsjtx_q65code_t *q =
        (wsjtx_q65code_t *)calloc(1, sizeof(*q));

    if (q == NULL)
        return NULL;
    if (q65_init(&q->codec, &qra15_65_64_irr_e23) != 1) {
        free(q);
        return NULL;
    }
    return q;
}

void wsjtx_q65code_free(wsjtx_q65code_t *q)
{
    if (q == NULL)
        return;
    q65_free(&q->codec);
    free(q);
}

/* 12-bit CRC over the 78 message bits, stored into bits 79-90
 * and returned as two 6-bit symbols. */
static void q65_crc12(int *mbits, int *ncrc1, int *ncrc2)
{
    static const int p[13] =
        {1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1};
    int r[13], mc[90];
    int i, k;

    for (i = 0; i < 90; i += 6) {
        for (k = 0; k < 6; k++)
            mc[i + k] = mbits[i + 5 - k];
    }
    for (i = 0; i < 13; i++)
        r[i] = mc[i];
    for (i = 0; i < 78; i++) {
        int t;

        r[12] = mc[i + 12];
        if (r[0] == 1) {
            for (k = 0; k < 13; k++)
                r[k] ^= p[k];
        }
        t = r[0];
        for (k = 0; k < 12; k++)
            r[k] = r[k + 1];
        r[12] = t;
    }
    *ncrc1 = 0;
    for (k = 0; k < 6; k++) {
        *ncrc1 = 2 * (*ncrc1) + r[5 - k];
        mbits[78 + k] = r[5 - k];
    }
    *ncrc2 = 0;
    for (k = 0; k < 6; k++) {
        *ncrc2 = 2 * (*ncrc2) + r[11 - k];
        mbits[84 + k] = r[11 - k];
    }
}

void wsjtx_q65code_encode(wsjtx_q65code_t *q, const char c77[77],
    int tones[85], int message[15], int codeword[65])
{
    static const int syncpos[22] = {0, 8, 11, 12, 14, 21, 22, 25,
        26, 32, 34, 37, 45, 49, 54, 59, 61, 65, 68, 73, 75, 84};
    int mbits[90], msg[15], cw63[63], cw65[65];
    int ncrc1, ncrc2, i, k, s;

    for (i = 0; i < 77; i++)
        mbits[i] = c77[i] == '1';
    mbits[77] = 0;
    for (i = 78; i < 90; i++)
        mbits[i] = 0;
    q65_crc12(mbits, &ncrc1, &ncrc2);
    for (i = 0; i < 15; i++) {
        msg[i] = 0;
        for (k = 0; k < 6; k++)
            msg[i] = 2 * msg[i] + mbits[6 * i + k];
    }
    q65_encode(&q->codec, cw63, msg);
    for (i = 0; i < 13; i++)
        cw65[i] = cw63[i];
    cw65[13] = msg[13];
    cw65[14] = msg[14];
    for (i = 13; i < 63; i++)
        cw65[i + 2] = cw63[i];
    k = 0;
    s = 0;
    for (i = 0; i < 85; i++) {
        if (s < 22 && syncpos[s] == i) {
            tones[i] = 0;
            s++;
        } else {
            tones[i] = cw63[k++] + 1;
        }
    }
    if (message != NULL)
        memcpy(message, msg, sizeof(msg));
    if (codeword != NULL)
        memcpy(codeword, cw65, sizeof(cw65));
}
