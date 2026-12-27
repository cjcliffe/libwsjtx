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
            float xphi;

            phi += dphi;
            if (phi > twopi)
                phi -= twopi;
            xphi = (float)phi;
            out[k].re = cosf(xphi);
            out[k].im = sinf(xphi);
            k++;
        }
    }
}

/* One-sample-short first symbol, like the JT4, Q65, and MSK
 * simulator paint loops: the 1-based sample index maps to
 * i/nsps + 1, so symbol boundaries fall one sample early. */

void wsjtx_mod_fsk_q(const int *itone, int nsym,
    int nsps, double fsample, double spacing,
    double f0, wsjtx_complex_f *out)
{
    double dt = 1.0 / fsample;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    int i, k = 0;

    if (itone == NULL || out == NULL || nsym <= 0 ||
        nsps <= 0)
        return;
    for (i = 1; i <= nsym * nsps; i++) {
        double dphi;
        float xphi;
        int isym = i / nsps + 1;

        if (isym > nsym)
            break;
        dphi = twopi *
            (f0 + (double)itone[isym - 1] * spacing) *
            dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        out[k].re = cosf(xphi);
        out[k].im = sinf(xphi);
        k++;
    }
}

/* Fractional symbol length, like the JT65 simulator: the
 * 1-based sample index maps to floor(i/sps) + 1 with sps in
 * single precision. Returns samples written; out must hold
 * nsym * sps + 2. */

int wsjtx_mod_fsk_frac(const int *itone, int nsym,
    double sps, double fsample, double spacing,
    double f0, wsjtx_complex_f *out)
{
    double dt = 1.0 / fsample;
    double twopi = 8.0 * atan(1.0);
    double phi = 0.0;
    float spsf = (float)sps;
    int i, k = 0;

    if (itone == NULL || out == NULL || nsym <= 0 ||
        sps <= 0.0)
        return 0;
    for (i = 1; ; i++) {
        double dphi;
        float xphi;
        int isym = (int)floorf((float)i / spsf) + 1;

        if (isym > nsym)
            break;
        dphi = twopi *
            (f0 + (double)itone[isym - 1] * spacing) * dt;
        phi += dphi;
        if (phi > twopi)
            phi -= twopi;
        xphi = (float)phi;
        out[k].re = cosf(xphi);
        out[k].im = sinf(xphi);
        k++;
    }
    return k;
}

/* Kernel GFSK render ported from the taken paths of
 * lib/waveform_kernels.f90 render_gfsk: constant
 * pulse, narrow steps, table emit. */

static const float wmod_gfsk_coefs[6][8] = {
    { 5.0000001060e-01f, -4.0143699492e-01f,
        2.7879711670e-05f, 6.7525139834e-02f,
        8.4390282254e-04f, -1.2019631203e-02f,
        1.8832168991e-03f, 3.2416026847e-04f },
    { 1.5714766810e-01f, -2.4196063061e-01f,
        1.2248410863e-01f, -4.0768555284e-04f,
        -2.0931988665e-02f, 4.9998295295e-03f,
        1.3055976697e-03f, -5.5327145377e-04f },
    { 2.2083633794e-02f, -5.2982998986e-02f,
        5.3648991606e-02f, -2.7283679391e-02f,
        4.7874692750e-03f, 2.1822789881e-03f,
        -1.4261730032e-03f, 2.5957854055e-04f },
    { 1.2691003031e-03f, -4.2149261689e-03f,
        6.4025699484e-03f, -5.7789798419e-03f,
        3.3382097089e-03f, -1.2173568110e-03f,
        2.5020123015e-04f, -2.0330375958e-05f },
    { 2.8487585466e-05f, -1.2180120633e-04f,
        2.4641871082e-04f, -3.1031749180e-04f,
        2.6601979334e-04f, -1.5570536506e-04f,
        5.6917427841e-05f, -9.7759014033e-06f },
    { 2.4364111365e-07f, -1.2782691538e-06f,
        3.2216653813e-06f, -5.1118894247e-06f,
        5.5147612333e-06f, -3.9805748439e-06f,
        1.7311866883e-06f, -3.3974367042e-07f }
};

static void wmod_narrow_steps(int first, int n, int nsps,
    double next_tone, double current_tone, double prev_tone,
    double peak, double carrier, double scale, double *steps)
{
    double inverse_nsps = 1.0 / (double)nsps;
    float inverse_nsps32 = 1.0f / (float)nsps;
    double cutoff = 6.0 / 15.0;
    double center = current_tone;
    int i = 1;

    while (i <= n) {
        int position = first + i;

        if (position > cutoff * nsps &&
            position < (1.0 - cutoff) * nsps) {
            int last = n;
            int edge = (int)ceil((1.0 - cutoff) * nsps) - 1 -
                first;
            int j;

            if (edge < i)
                edge = i;
            if (edge < last)
                last = edge;
            for (j = i; j <= last; j++)
                steps[j - 1] =
                    (peak * center + carrier) * scale;
            i = last + 1;
        } else {
            int region;
            int last;
            int origin;
            int direction;
            double difference;
            int j;

            if (position >= (1.0 - cutoff) * nsps) {
                double f = (nsps - position) * inverse_nsps *
                    15.0;

                region = (int)f;
                if (region < 0)
                    region = 0;
                if (region > 5)
                    region = 5;
                last = (int)floor(nsps *
                    (1.0 - region / 15.0)) - first;
                origin = nsps - first;
                direction = -1;
                difference = next_tone - center;
            } else {
                double f = position * inverse_nsps * 15.0;

                region = (int)f;
                if (region < 0)
                    region = 0;
                if (region > 5)
                    region = 5;
                last = (int)ceil(nsps * (region + 1) / 15.0) -
                    1 - first;
                origin = first;
                direction = 1;
                difference = prev_tone - center;
            }
            if (last < i)
                last = i;
            if (last > n)
                last = n;
            for (j = i; j <= last; j++) {
                float u = (float)(origin + direction * j) *
                    inverse_nsps32 * 15.0f - (float)region;
                const float *c = wmod_gfsk_coefs[region];
                float tail = c[0] + u *
                    (c[1] + u *
                    (c[2] + u *
                    (c[3] + u *
                    (c[4] + u *
                    (c[5] + u *
                    (c[6] + u * c[7]))))));

                if (tail < 0.0f)
                    tail = 0.0f;
                steps[j - 1] = (peak *
                    (center + difference * (double)tail) +
                    carrier) * scale;
            }
            i = last + 1;
        }
    }
}

static void wmod_integrate(double *phases, int n, double *phi,
    int wrap, double *out)
{
    double twopi64 = 8.0 * atan(1.0);
    int i;

    if (wrap == 2) {
        for (i = 0; i < n; i++) {
            double increment = phases[i];

            out[i] = *phi;
            *phi += increment;
            if (*phi >= twopi64)
                *phi -= twopi64;
        }
        return;
    }
    if (wrap == 1) {
        for (i = 0; i < n; i++) {
            double increment = phases[i];
            double s;

            out[i] = *phi;
            s = *phi + increment;
            if (s >= twopi64)
                *phi = s - twopi64;
            else if (s <= -twopi64)
                *phi = s + twopi64;
            else
                *phi = s;
        }
        return;
    }
    for (i = 0; i < n; i++) {
        double increment = phases[i];

        out[i] = *phi;
        *phi = fmod(*phi + increment, twopi64);
    }
}

static float wmod_emit_real(double phase)
{
    const float pi = 3.14159265358979323846f;
    const float inverse_pi = 1.0f / pi;
    const float tau_lo = -1.748455600074495e-7f;
    const float c1 = -1.66666567325592041e-01f;
    const float c2 = 8.33301711827516556e-03f;
    const float c3 = -1.98066147277131677e-04f;
    const float c4 = 2.60005481322878040e-06f;
    const float twopi32 = 8.0f * atanf(1.0f);
    float x = (float)phase;
    float t = fabsf(x) * inverse_pi;
    float x2;
    float c;
    float m;
    float other;
    int i = (int)t;

    if (i > 1)
        i = 1;
    c = copysignf((float)i, x);
    x = (x - c * twopi32) - c * tau_lo;
    m = fabsf(x);
    other = pi - m;
    if (other < m)
        m = other;
    x = copysignf(m, x);
    x2 = x * x;
    return x + (x * x2) *
        (c1 + x2 * (c2 + x2 * (c3 + x2 * c4)));
}

static void wmod_kernel_core(wsjtx_mod_t *m,
    const int *tones, int nsym, int nss,
    double carrier, wsjtx_complex_f *out_c, float *out_r,
    int nframe)
{
    double twopi64 = 8.0 * atan(1.0);
    float twopi32 = 8.0f * atanf(1.0f);
    float pulse_bound = twopi32 * 1.0f / (float)nss;
    double peak = twopi64 * 1.0 / (double)nss;
    double phases[256];
    double iphases[256];
    int maxabs = 0;
    int minval = 0;
    int first = 0;
    double phi = 0.0;
    int i;

    if (m == NULL || tones == NULL ||
        (out_c == NULL && out_r == NULL) || nsym <= 0 ||
        nss <= 0 || nframe <= 0)
        return;
    if (pulse_bound < 0.0f)
        pulse_bound = -pulse_bound;
    for (i = 0; i < nsym; i++) {
        int a = tones[i] < 0 ? -tones[i] : tones[i];

        if (a > maxabs)
            maxabs = a;
        if (i == 0 || tones[i] < minval)
            minval = tones[i];
    }
    while (first < nframe) {
        int raw = nss + first;
        int q = raw / nss;
        int r = raw - q * nss;
        int n = nframe - first;
        int t0 = 0;
        int t1;
        int t2 = 0;
        double bound;
        int wrap;
        int k;

        if (n > 256)
            n = 256;
        if (r == 0) {
            if (n > nss)
                n = nss;
        } else if (n > nss - r) {
            n = nss - r;
        }
        if (q >= 2 && q <= nsym + 1)
            t0 = tones[q - 2];
        if (q >= 1 && q <= nsym)
            t1 = tones[q - 1];
        else
            t1 = 0;
        if (q >= 0 && q < nsym)
            t2 = tones[q];
        if (q == 0)
            t1 = tones[0];
        if (q == 1)
            t0 = tones[0];
        if (q == nsym)
            t2 = tones[nsym - 1];
        if (q == nsym + 1)
            t1 = tones[nsym - 1];
        if (q == nsym + 2)
            t0 = tones[nsym - 1];
        bound = (carrier < 0.0 ? -carrier : carrier) + 3.0 *
            (double)pulse_bound * (double)maxabs;
        if (bound <= 0.5 * twopi64)
            wrap = 1;
        else
            wrap = 0;
        if (wrap == 1 && carrier >= 0.0 && minval >= 0)
            wrap = 2;
        if (n > 0) {
            wmod_narrow_steps(r, n, nss, (double)t2,
                (double)t1, (double)t0, peak, 0.0, 1.0,
                phases);
            if (wrap == 2 && out_r == NULL) {
                for (k = 0; k < n; k++) {
                    int index = (int)(phi *
                        (65536.0 / twopi64)) & 65535;

                    out_c[first + k] = m->ctab[index];
                    phi += phases[k] + carrier;
                    if (phi >= twopi64)
                        phi -= twopi64;
                }
            } else {
                for (k = 0; k < n; k++)
                    phases[k] += carrier;
                wmod_integrate(phases, n, &phi, wrap,
                    iphases);
                for (k = 0; k < n; k++) {
                    if (out_r == NULL) {
                        int index = (int)(iphases[k] *
                            (65536.0 / twopi64)) & 65535;

                        out_c[first + k] = m->ctab[index];
                    } else {
                        out_r[first + k] =
                            wmod_emit_real(iphases[k]);
                    }
                }
            }
            first += n;
        } else {
            break;
        }
    }
}

void wsjtx_mod_kernel_render(wsjtx_mod_t *m,
    const int *tones, int nsym, int nss,
    double carrier, wsjtx_complex_f *out, int nframe)
{
    if (m == NULL || tones == NULL || out == NULL ||
        nsym <= 0 || nss <= 0 || nframe <= 0)
        return;
    wmod_kernel_core(m, tones, nsym, nss, carrier, out,
        NULL, nframe);
}

void wsjtx_mod_jttywave(wsjtx_mod_t *m, const int *tones,
    int nsym, int nss, float f1,
    wsjtx_complex_f *cwave, float *wave)
{
    double carrier;
    int nframe;
    int nramp;

    if (m == NULL || tones == NULL ||
        (cwave == NULL && wave == NULL) || nsym <= 0 ||
        nss <= 0)
        return;
    carrier = 8.0 * atan(1.0) * (double)f1 / 6000.0;
    nframe = nsym * nss;
    if (cwave != NULL) {
        wmod_kernel_core(m, tones, nsym, nss, carrier,
            cwave, NULL, nframe);
    } else {
        wmod_kernel_core(m, tones, nsym, nss, carrier,
            NULL, wave, nframe);
    }
    nramp = (int)((float)nss / 8.0f + 0.5f);
    if (nramp <= 0)
        return;
    if (cwave != NULL) {
        wsjtx_mod_ramp_c(cwave, 0, nramp,
            (float)(2 * nramp), -1.0f);
        wsjtx_mod_ramp_c(cwave, nframe - nramp, nramp,
            (float)(2 * nramp), 1.0f);
    } else {
        wmod_ramp_r(wave, 0, nramp, (float)(2 * nramp),
            -1.0f);
        wmod_ramp_r(wave, nframe - nramp, nramp,
            (float)(2 * nramp), 1.0f);
    }
}

void wsjtx_mod_ramp_c(wsjtx_complex_f *w, int start,
    int length, float denom, float direction)
{
    float twopi32 = 8.0f * atanf(1.0f);
    int k;

    if (w == NULL || length <= 0)
        return;
    for (k = start; k < start + length; k++) {
        int i = k - start;
        float g = 1.0f + direction *
            cosf(twopi32 * (float)i / denom);

        w[k].re = w[k].re * g / 2.0f;
        w[k].im = w[k].im * g / 2.0f;
    }
}
