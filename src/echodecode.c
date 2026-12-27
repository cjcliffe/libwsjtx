/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/echocode.h>
#include <wsjtx/echodecode.h>
#include <wsjtx/fft.h>

/* EchoCall decode ported from WSJT-X
 * lib/decode_echo.f90 and lib/twkfreq.f90. The
 * half-spectrum tail sums port-defined zeros where
 * the original adds unset bins, and the window top
 * clamps to the table where the original guard
 * admits one cell past it. */

#define ECHO_NSPS 4096
#define ECHO_NZ (6 * ECHO_NSPS)
#define ECHO_RATE 12000.0f

struct wsjtx_echodecode {
    float p[WSJTX_ECHO_NTONES][ECHO_NSPS];
    wsjtx_fft_cc_t *plan_big;
    wsjtx_fft_cc_t *plan_char;
    wsjtx_complex_f *c0;
    wsjtx_complex_f *c1;
    wsjtx_complex_f *c2;
};

static int echo_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

static void echo_twkfreq(const wsjtx_complex_f *c3,
    wsjtx_complex_f *c4, int npts, float fsample,
    const float *a)
{
    float w_re = 1.0f;
    float w_im = 0.0f;
    float x0 = 0.5f * (float)(npts + 1);
    float s = 2.0f / (float)npts;
    int i;

    for (i = 0; i < npts; i++) {
        float x = s * ((float)(i + 1) - x0);
        float p2 = 1.5f * x * x - 0.5f;
        float dphi = (a[0] + x * a[1] + p2 * a[2]) *
            (6.283185307f / fsample);
        float step_re = cosf(dphi);
        float step_im = sinf(dphi);
        float nre = w_re * step_re - w_im * step_im;
        float nim = w_re * step_im + w_im * step_re;

        w_re = nre;
        w_im = nim;
        c4[i].re = w_re * c3[i].re - w_im * c3[i].im;
        c4[i].im = w_re * c3[i].im + w_im * c3[i].re;
    }
}

wsjtx_echodecode_t *wsjtx_echodecode_alloc(void)
{
    wsjtx_echodecode_t *dec;

    dec = calloc(1, sizeof(*dec));
    if (dec == NULL)
        return NULL;
    dec->plan_big = wsjtx_fft_cc_alloc(ECHO_NZ);
    dec->plan_char = wsjtx_fft_cc_alloc(ECHO_NSPS);
    dec->c0 = malloc(sizeof(*dec->c0) * ECHO_NZ);
    dec->c1 = malloc(sizeof(*dec->c1) * ECHO_NSPS);
    dec->c2 = malloc(sizeof(*dec->c2) * ECHO_NZ);
    if (dec->plan_big == NULL || dec->plan_char == NULL ||
        dec->c0 == NULL || dec->c1 == NULL ||
        dec->c2 == NULL) {
        wsjtx_echodecode_free(dec);
        return NULL;
    }
    return dec;
}

void wsjtx_echodecode_free(wsjtx_echodecode_t *dec)
{
    if (dec == NULL)
        return;
    wsjtx_fft_cc_free(dec->plan_big);
    wsjtx_fft_cc_free(dec->plan_char);
    free(dec->c0);
    free(dec->c1);
    free(dec->c2);
    free(dec);
}

void wsjtx_echodecode_clear(wsjtx_echodecode_t *dec)
{
    memset(dec->p, 0, sizeof(dec->p));
}

void wsjtx_echodecode_run(wsjtx_echodecode_t *dec,
    int16_t *id2, int searching, char rxcall[7])
{
    static const char echo_chars[] =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    wsjtx_echoparam_t prm;
    float df = ECHO_RATE / (float)ECHO_NSPS;
    float fac = 2.0f / (32767.0f * (float)ECHO_NZ);
    float s[ECHO_NSPS];
    int i1, i2, i, j;

    memset(rxcall, ' ', WSJTX_ECHO_CALL_LEN);
    rxcall[WSJTX_ECHO_CALL_LEN] = '\0';
    wsjtx_echocode_restore(&prm, id2);
    if (prm.ndf < 10 || prm.ndf > 30)
        return;
    if (prm.f1 == 0.0f)
        prm.f1 = 1500.0f;
    i1 = echo_nint((prm.f1 - 5.0f * (float)prm.ndf) / df);
    i2 = echo_nint((prm.f1 + 42.0f * (float)prm.ndf) / df);
    if (i1 <= 0 || i1 > ECHO_NSPS || i2 <= 0 ||
        i2 > ECHO_NSPS)
        return;
    if (i2 == ECHO_NSPS)
        i2--;
    for (i = 0; i < ECHO_NZ; i++) {
        dec->c0[i].re = fac * (float)id2[i];
        dec->c0[i].im = 0.0f;
    }
    for (i = 0; i < 15; i++) {
        dec->c0[i].re = 0.0f;
        dec->c0[i].im = 0.0f;
    }
    wsjtx_fft_cc_forward(dec->plan_big, dec->c0, dec->c2);
    for (i = ECHO_NZ / 2 + 1; i < ECHO_NZ; i++) {
        dec->c2[i].re = 0.0f;
        dec->c2[i].im = 0.0f;
    }
    dec->c2[0].re *= 0.5f;
    dec->c2[0].im *= 0.5f;
    wsjtx_fft_cc_backward(dec->plan_big, dec->c2, dec->c0);
    for (j = 0; j < WSJTX_ECHO_NTONES; j++) {
        int base = j * ECHO_NSPS;
        int ipk = i1;
        int k;

        wsjtx_fft_cc_forward(dec->plan_char, dec->c0 + base,
            dec->c1);
        for (i = 0; i <= ECHO_NSPS / 2; i++)
            s[i] = dec->c1[i].re * dec->c1[i].re +
                dec->c1[i].im * dec->c1[i].im;
        for (i = ECHO_NSPS / 2 + 1; i < ECHO_NSPS; i++)
            s[i] = 0.0f;
        if (!searching) {
            for (i = 0; i < ECHO_NSPS; i++)
                dec->p[j][i] += s[i];
            for (i = i1 + 1; i <= i2; i++) {
                if (dec->p[j][i] > dec->p[j][ipk])
                    ipk = i;
            }
            k = echo_nint(((float)ipk * df - prm.f1) /
                (float)prm.ndf) + 1;
            if (k >= 1 && k <= 37)
                rxcall[j] = echo_chars[k - 1];
        }
    }
    for (j = 0; j < WSJTX_ECHO_NTONES; j++) {
        float a[3] = { 0.0f, 0.0f, 0.0f };

        a[0] = -(float)(prm.itone[j] * prm.ndf);
        echo_twkfreq(dec->c0 + j * ECHO_NSPS,
            dec->c2 + j * ECHO_NSPS, ECHO_NSPS, ECHO_RATE,
            a);
    }
    for (i = 15; i < ECHO_NZ; i++) {
        float v = 32767.0f * dec->c2[i].re;
        int q = (int)v;

        if (q > 32767)
            q = 32767;
        if (q < -32768)
            q = -32768;
        id2[i] = (int16_t)q;
    }
}
