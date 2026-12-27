/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jttydemod.h>

/* Payload correlator ported from WSJT-X
 * lib/jtty/jtty_payload_correlators.f90. The
 * reference tables build once at allocation;
 * correlate mirrors the segment accumulation
 * order, the real64 half energy, and the
 * real64 square root. */

struct wsjtx_jttydemod {
    int nss;
    float *ref_re;
    float *ref_im;
};

wsjtx_jttydemod_t *wsjtx_jttydemod_alloc(int nss)
{
    wsjtx_jttydemod_t *d;
    float twopi = 6.283185307179586f;
    int tone;
    int sample;

    if (nss <= 0 || nss % 2 != 0)
        return NULL;
    d = calloc(1, sizeof(*d));
    if (d == NULL)
        return NULL;
    d->nss = nss;
    d->ref_re = malloc(sizeof(*d->ref_re) *
        (size_t)(4 * nss));
    d->ref_im = malloc(sizeof(*d->ref_im) *
        (size_t)(4 * nss));
    if (d->ref_re == NULL || d->ref_im == NULL) {
        wsjtx_jttydemod_free(d);
        return NULL;
    }
    for (tone = 0; tone < 4; tone++) {
        float phase = 0.0f;
        float step = twopi * (float)tone / (float)nss;

        for (sample = 0; sample < nss; sample++) {
            d->ref_re[(size_t)tone * nss + sample] =
                cosf(phase);
            d->ref_im[(size_t)tone * nss + sample] =
                sinf(phase);
            phase += step;
        }
    }
    return d;
}

void wsjtx_jttydemod_free(wsjtx_jttydemod_t *d)
{
    if (d == NULL)
        return;
    free(d->ref_re);
    free(d->ref_im);
    free(d);
}

int wsjtx_jttydemod_correlate(wsjtx_jttydemod_t *d,
    const wsjtx_complex_f *samples, int nsamples,
    int payload_start, wsjtx_complex_f *zsym,
    wsjtx_complex_f *zhalf, int nsym)
{
    int available;
    int half;
    int symbol;
    int tone;

    if (nsym <= 0)
        return 0;
    memset(zsym, 0, sizeof(*zsym) * (size_t)(4 * nsym));
    memset(zhalf, 0, sizeof(*zhalf) * (size_t)(4 * nsym));
    if (payload_start < 0 || payload_start >= nsamples)
        return 0;
    available = (nsamples - payload_start) / d->nss;
    if (available > nsym)
        available = nsym;
    half = d->nss / 2;
    for (symbol = 0; symbol < available; symbol++) {
        int first = payload_start + symbol * d->nss;
        float full_re[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float full_im[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        double energy[4] = { 0.0, 0.0, 0.0, 0.0 };
        int segment;

        for (segment = 0; segment < 2; segment++) {
            float half_re[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            float half_im[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            int offset;

            for (offset = segment * half;
                offset < (segment + 1) * half; offset++) {
                float sr = samples[first + offset].re;
                float si = samples[first + offset].im;

                for (tone = 0; tone < 4; tone++) {
                    float rr = d->ref_re[(size_t)tone *
                        d->nss + offset] * sr;
                    float ii = d->ref_im[(size_t)tone *
                        d->nss + offset] * si;
                    float ri = d->ref_re[(size_t)tone *
                        d->nss + offset] * si;
                    float ir = d->ref_im[(size_t)tone *
                        d->nss + offset] * sr;

                    full_re[tone] =
                        (full_re[tone] + rr) + ii;
                    full_im[tone] =
                        (full_im[tone] + ri) - ir;
                    half_re[tone] =
                        (half_re[tone] + rr) + ii;
                    half_im[tone] =
                        (half_im[tone] + ri) - ir;
                }
            }
            for (tone = 0; tone < 4; tone++) {
                float e = half_re[tone] * half_re[tone] +
                    half_im[tone] * half_im[tone];

                energy[tone] += (double)e;
            }
        }
        for (tone = 0; tone < 4; tone++) {
            double e = energy[tone] > 0.0 ? energy[tone] :
                0.0;

            zsym[(size_t)symbol * 4 + tone].re =
                full_re[tone];
            zsym[(size_t)symbol * 4 + tone].im =
                full_im[tone];
            zhalf[(size_t)symbol * 4 + tone].re =
                (float)sqrt(e);
            zhalf[(size_t)symbol * 4 + tone].im = 0.0f;
        }
    }
    return available;
}
