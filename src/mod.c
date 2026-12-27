/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <wsjtx/complex.h>
#include <wsjtx/mod.h>

/* Classic modulators ported from lib/ft8/gen_ft8wave.f90,
 * lib/ft4/gen_ft4wave.f90, lib/fst4/gen_fst4wave.f90,
 * lib/genwave.f90, and the simulator paint loops. The
 * memoization is pure recomputation and stays out;
 * each call rebuilds its tables. */

#define WMOD_NTAB 65536

struct wsjtx_mod {
    wsjtx_complex_f ctab[WMOD_NTAB];
};

wsjtx_mod_t *wsjtx_mod_alloc(void)
{
    wsjtx_mod_t *m = calloc(1, sizeof(*m));
    int i;

    if (m == NULL)
        return NULL;
    {
        float twopi = 8.0f * atanf(1.0f);

        for (i = 0; i < WMOD_NTAB; i++) {
            float phi = (float)i * twopi / 65536.0f;

            m->ctab[i].re = cosf(phi);
            m->ctab[i].im = sinf(phi);
        }
    }
    return m;
}

void wsjtx_mod_free(wsjtx_mod_t *m)
{
    free(m);
}

float wsjtx_mod_gfsk_pulse(float bt, float t)
{
    float pi = 4.0f * atanf(1.0f);
    float c = pi * sqrtf(2.0f / logf(2.0f));

    return 0.5f * (erff(c * bt * (t + 0.5f)) -
        erff(c * bt * (t - 0.5f)));
}

static void wmod_pulse(float bt, int nsps, float *pulse)
{
    int i;

    for (i = 0; i < 3 * nsps; i++) {
        float tt = ((float)(i + 1) - 1.5f * (float)nsps) /
            (float)nsps;

        pulse[i] = wsjtx_mod_gfsk_pulse(bt, tt);
    }
}

static void wmod_ramp_r(float *w, int start, int n,
    float denom, float dir)
{
    float twopi = 8.0f * atanf(1.0f);
    int k;

    for (k = 0; k < n; k++) {
        float g = 1.0f + dir *
            cosf(twopi * (float)k / denom);

        w[start + k] = w[start + k] * g / 2.0f;
    }
}

static void wmod_ramp_c(wsjtx_complex_f *w, int start,
    int n, float denom, float dir)
{
    float twopi = 8.0f * atanf(1.0f);
    int k;

    for (k = 0; k < n; k++) {
        float g = 1.0f + dir *
            cosf(twopi * (float)k / denom);

        w[start + k].re = w[start + k].re * g / 2.0f;
        w[start + k].im = w[start + k].im * g / 2.0f;
    }
}

static int wmod_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

void wsjtx_mod_ft8wave(wsjtx_mod_t *m, const int *itone,
    int nsym, int nsps, float fsample, float f0,
    wsjtx_complex_f *cwave, float *wave, int nwave)
{
    float twopi = 8.0f * atanf(1.0f);
    float dt = 1.0f / fsample;
    float dphi_peak = twopi / (float)nsps;
    float *pulse;
    float *dphi;
    float phi = 0.0f;
    int n = (nsym + 2) * nsps;
    int j, k;

    if (m == NULL || itone == NULL ||
        (cwave == NULL && wave == NULL) || nsym <= 0 ||
        nsps <= 0 || nwave <= 0)
        return;
    if (nwave > nsym * nsps)
        nwave = nsym * nsps;
    pulse = malloc((size_t)(3 * nsps) * sizeof(float));
    dphi = calloc((size_t)n, sizeof(float));
    if (pulse == NULL || dphi == NULL) {
        free(pulse);
        free(dphi);
        return;
    }
    wmod_pulse(2.0f, nsps, pulse);
    for (j = 0; j < nsym; j++) {
        int ib = j * nsps;

        for (k = 0; k < 3 * nsps; k++)
            dphi[ib + k] += (dphi_peak * pulse[k]) *
                (float)itone[j];
    }
    for (k = 0; k < 2 * nsps; k++)
        dphi[k] += (dphi_peak * (float)itone[0]) *
            pulse[nsps + k];
    for (k = 0; k < 2 * nsps; k++)
        dphi[nsym * nsps + k] +=
            (dphi_peak * (float)itone[nsym - 1]) *
            pulse[k];
    for (k = 0; k < n; k++)
        dphi[k] += twopi * f0 * dt;
    if (cwave == NULL) {
        for (k = 0; k < nwave; k++)
            wave[k] = 0.0f;
    } else {
        for (k = 0; k < nwave; k++) {
            cwave[k].re = 0.0f;
            cwave[k].im = 0.0f;
        }
    }
    for (k = 0; k < nwave; k++) {
        if (cwave == NULL) {
            wave[k] = sinf(phi);
        } else {
            int i = (int)(phi * 65536.0f / twopi);

            cwave[k] = m->ctab[i];
        }
        phi = fmodf(phi + dphi[nsps + k], twopi);
    }
    {
        int nramp = wmod_nint((float)nsps / 8.0f);
        int tail = nsym * nsps - nramp;

        if (tail + nramp > nwave)
            nramp = nwave - tail;
        if (nramp > 0) {
            if (cwave == NULL) {
                wmod_ramp_r(wave, 0, nramp,
                    2.0f * (float)nramp, -1.0f);
                wmod_ramp_r(wave, nsym * nsps - nramp,
                    nramp, 2.0f * (float)nramp, 1.0f);
            } else {
                wmod_ramp_c(cwave, 0, nramp,
                    2.0f * (float)nramp, -1.0f);
                wmod_ramp_c(cwave, nsym * nsps - nramp,
                    nramp, 2.0f * (float)nramp, 1.0f);
            }
        }
    }
    free(pulse);
    free(dphi);
}

void wsjtx_mod_ft4wave(wsjtx_mod_t *m, const int *itone,
    int nsym, int nsps, float fsample, float f0,
    wsjtx_complex_f *cwave, float *wave)
{
    float twopi = 8.0f * atanf(1.0f);
    float dt = 1.0f / fsample;
    float dphi_peak = twopi / (float)nsps;
    float *pulse;
    float *dphi;
    float phi = 0.0f;
    int n = (nsym + 2) * nsps;
    int j, k;

    (void)m;
    if (itone == NULL ||
        (cwave == NULL && wave == NULL) || nsym <= 0 ||
        nsps <= 0)
        return;
    pulse = malloc((size_t)(3 * nsps) * sizeof(float));
    dphi = calloc((size_t)n, sizeof(float));
    if (pulse == NULL || dphi == NULL) {
        free(pulse);
        free(dphi);
        return;
    }
    wmod_pulse(1.0f, nsps, pulse);
    for (j = 0; j < nsym; j++) {
        int ib = j * nsps;

        for (k = 0; k < 3 * nsps; k++)
            dphi[ib + k] += (dphi_peak * pulse[k]) *
                (float)itone[j];
    }
    for (k = 0; k < n; k++)
        dphi[k] += twopi * f0 * dt;
    if (cwave == NULL) {
        for (k = 0; k < n; k++)
            wave[k] = 0.0f;
    } else {
        for (k = 0; k < n; k++) {
            cwave[k].re = 0.0f;
            cwave[k].im = 0.0f;
        }
    }
    for (k = 0; k < n; k++) {
        if (cwave == NULL)
            wave[k] = sinf(phi);
        else {
            cwave[k].re = cosf(phi);
            cwave[k].im = sinf(phi);
        }
        phi = fmodf(phi + dphi[k], twopi);
    }
    if (cwave == NULL) {
        wmod_ramp_r(wave, 0, nsps, 2.0f * (float)nsps,
            -1.0f);
        wmod_ramp_r(wave, (nsym + 1) * nsps, nsps,
            2.0f * (float)nsps, 1.0f);
    } else {
        wmod_ramp_c(cwave, 0, nsps, 2.0f * (float)nsps,
            -1.0f);
        wmod_ramp_c(cwave, (nsym + 1) * nsps, nsps,
            2.0f * (float)nsps, 1.0f);
    }
    free(pulse);
    free(dphi);
}

void wsjtx_mod_fst4wave(wsjtx_mod_t *m, const int *itone,
    int nsym, int nsps, float fsample, int hmod,
    float f0, int shape, wsjtx_complex_f *cwave,
    float *wave)
{
    float twopi = 8.0f * atanf(1.0f);
    float dt = 1.0f / fsample;
    float tsym = (float)nsps / fsample;
    float dphi_peak = twopi * (float)hmod / (float)nsps;
    float *pulse;
    float *dphi;
    float phi = 0.0f;
    int n = (nsym + 2) * nsps;
    int j, k;

    if (m == NULL || itone == NULL ||
        (cwave == NULL && wave == NULL) || nsym <= 0 ||
        nsps <= 0)
        return;
    pulse = malloc((size_t)(3 * nsps) * sizeof(float));
    dphi = calloc((size_t)n, sizeof(float));
    if (pulse == NULL || dphi == NULL) {
        free(pulse);
        free(dphi);
        return;
    }
    wmod_pulse(2.0f, nsps, pulse);
    for (j = 0; j < nsym; j++) {
        int ib = j * nsps;

        for (k = 0; k < 3 * nsps; k++)
            dphi[ib + k] += (dphi_peak * pulse[k]) *
                (float)itone[j];
    }
    for (k = 0; k < n; k++)
        dphi[k] += twopi * (f0 - 1.5f * (float)hmod /
            tsym) * dt;
    if (cwave == NULL) {
        for (k = 0; k <= nsym * nsps; k++)
            wave[k] = 0.0f;
    } else {
        for (k = 0; k <= nsym * nsps; k++) {
            cwave[k].re = 0.0f;
            cwave[k].im = 0.0f;
        }
    }
    for (k = 0; k < nsym * nsps; k++) {
        int i = (int)(phi * 65536.0f / twopi) & 65535;

        if (cwave == NULL)
            wave[k] = m->ctab[i].im;
        else
            cwave[k] = m->ctab[i];
        phi += dphi[nsps + k];
        if (phi > twopi)
            phi -= twopi;
    }
    if (shape) {
        int q = nsps / 4;
        float denom = (float)(nsps / 2);
        int k1 = (nsym - 1) * nsps + 3 * nsps / 4;

        if (cwave == NULL) {
            wmod_ramp_r(wave, 0, q, denom, -1.0f);
            wmod_ramp_r(wave, k1, q + 1, denom, 1.0f);
        } else {
            wmod_ramp_c(cwave, 0, q, denom, -1.0f);
            wmod_ramp_c(cwave, k1, q + 1, denom, 1.0f);
        }
    }
    free(pulse);
    free(dphi);
}

void wsjtx_mod_fsk(const int *itone, int nsym, int nsps,
    double fsample, double spacing, double f0,
    wsjtx_complex_f *cwave, float *wave)
{
    double dt = 1.0 / fsample;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    int j, k = 0;

    if (itone == NULL ||
        (cwave == NULL && wave == NULL) || nsym <= 0 ||
        nsps <= 0)
        return;
    for (j = 0; j < nsym; j++) {
        double dphi = twopi *
            (f0 + (double)itone[j] * spacing) * dt;
        int t;

        for (t = 0; t < nsps; t++) {
            if (cwave != NULL) {
                cwave[k].re = (float)cos(phi);
                cwave[k].im = (float)sin(phi);
            } else {
                wave[k] = (float)sin(phi);
            }
            k++;
            phi += dphi;
            if (phi > twopi)
                phi -= twopi;
        }
    }
}

void wsjtx_mod_fsk_tx(const int *itone, int nsym,
    int nsps, double fsample, double spacing,
    double f0, wsjtx_complex_f *out)
{
    double dt = 1.0 / fsample;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    int j, k = 0;

    if (itone == NULL || out == NULL || nsym <= 0 ||
        nsps <= 0)
        return;
    for (j = 0; j < nsym; j++) {
        double dphi = twopi *
            (f0 + (double)itone[j] * spacing) * dt;
        int t;

        for (t = 0; t < nsps; t++) {
            phi += dphi;
            if (phi > twopi)
                phi -= twopi;
            out[k].re = (float)cos(phi);
            out[k].im = (float)sin(phi);
            k++;
        }
    }
}
