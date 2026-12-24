/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/resample.h>

#define WSJTX_RS_PI 3.141592653589793
#define WSJTX_RS_BETA 8.0
#define WSJTX_RS_TAPS 64

struct wsjtx_resample {
    int l;
    int m;
    int k;
    int n;
    float *bank;
    float *hist;
    int hpos;
    long long fed;
    long long tabs;
    int phase;
};

static int wsjtx_rs_gcd(int a, int b)
{
    while (b != 0) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/* Zeroth-order modified Bessel function; the series converges fast for x <= 8. */
static double wsjtx_rs_i0(double x)
{
    double sum = 1.0, term = 1.0, x2 = x * x / 4.0;
    int i;

    for (i = 1; i < 25; i++) {
        term *= x2 / ((double)i * (double)i);
        sum += term;
    }
    return sum;
}

/* One polyphase output: phase selects the sub-filter, tabs the newest tap. */
static float wsjtx_rs_dot(const wsjtx_resample_t *rs, int phase)
{
    const float *row = rs->bank + (size_t)phase * (size_t)rs->k;
    float acc = 0.0f;
    int j;

    for (j = 0; j < rs->k; j++) {
        int s;

        /* Taps past the stream start read as zero. */
        if ((long long)j >= rs->fed)
            continue;
        s = rs->hpos - 1 - j;
        s %= rs->k;
        if (s < 0)
            s += rs->k;
        acc += row[j] * rs->hist[s];
    }
    return acc;
}

wsjtx_resample_t *wsjtx_resample_alloc(int in_rate, int out_rate)
{
    wsjtx_resample_t *rs;
    int g, l, m, k, n, p, j;
    double fc, mid, i0b, sum;

    if (in_rate <= 0 || out_rate <= 0)
        return NULL;
    g = wsjtx_rs_gcd(in_rate, out_rate);
    l = out_rate / g;
    m = in_rate / g;
    /* Taps per phase grow with decimation to hold stopband attenuation. */
    k = WSJTX_RS_TAPS * ((m + l - 1) / l);
    n = l * k;

    rs = (wsjtx_resample_t *)malloc(sizeof(*rs));
    if (rs == NULL)
        return NULL;
    rs->bank = (float *)malloc((size_t)n * sizeof(*rs->bank));
    rs->hist = (float *)malloc((size_t)k * sizeof(*rs->hist));
    if (rs->bank == NULL || rs->hist == NULL) {
        free(rs->bank);
        free(rs->hist);
        free(rs);
        return NULL;
    }
    rs->l = l;
    rs->m = m;
    rs->k = k;
    rs->n = n;

    /* Kaiser-windowed sinc prototype with interpolation gain l, laid out
     * directly in polyphase order: phase p holds taps p, p+l, p+2l, ... */
    /* Cutoff in cycles per high-rate sample: the filter runs at L times
     * the input rate, so the edge is set by the larger of L and M. */
    fc = 0.5 / (double)(l < m ? m : l);
    mid = (double)(n - 1) / 2.0;
    i0b = wsjtx_rs_i0(WSJTX_RS_BETA);
    sum = 0.0;
    for (p = 0; p < l; p++) {
        for (j = 0; j < k; j++) {
            int tap = p + j * l;
            double t = (double)tap - mid;
            double x = 2.0 * fc * t;
            double s = x == 0.0 ? 1.0 : sin(WSJTX_RS_PI * x) / (WSJTX_RS_PI * x);
            double r = (double)tap / (double)(n - 1) * 2.0 - 1.0;
            double w = wsjtx_rs_i0(WSJTX_RS_BETA * sqrt(1.0 - r * r)) / i0b;
            float h = (float)((double)l * s * w);

            rs->bank[(size_t)p * (size_t)k + (size_t)j] = h;
            sum += h;
        }
    }
    /* Force exact DC gain; the windowed sinc only approximates it. */
    for (p = 0; p < l * k; p++)
        rs->bank[p] = (float)((double)rs->bank[p] * (double)l / sum);

    wsjtx_resample_reset(rs);
    return rs;
}

void wsjtx_resample_free(wsjtx_resample_t *rs)
{
    if (rs == NULL)
        return;
    free(rs->hist);
    free(rs->bank);
    free(rs);
}

void wsjtx_resample_reset(wsjtx_resample_t *rs)
{
    memset(rs->hist, 0, (size_t)rs->k * sizeof(*rs->hist));
    rs->hpos = 0;
    rs->fed = 0;
    rs->tabs = 0;
    rs->phase = 0;
}

double wsjtx_resample_latency(const wsjtx_resample_t *rs)
{
    /* (N-1)/2 high-rate samples of group delay, in output samples. */
    return (double)(rs->n - 1) / 2.0 / (double)rs->m;
}

int wsjtx_resample_max_out(const wsjtx_resample_t *rs, int n_in)
{
    if (n_in <= 0)
        return 0;
    return (int)(((long long)n_in * (long long)rs->l) / (long long)rs->m) + 3;
}

int wsjtx_resample_process(wsjtx_resample_t *rs, const float *in, int n_in,
    float *out, int max_out)
{
    long long t, fed, need;
    int i, o, phase;

    if (n_in < 0 || max_out < 0)
        return -1;
    if (n_in == 0)
        return 0;

    /* Count first so a short buffer fails without touching the stream. */
    t = rs->tabs;
    phase = rs->phase;
    fed = rs->fed;
    need = 0;
    for (i = 0; i < n_in; i++) {
        fed++;
        while (t < fed) {
            need++;
            phase += rs->m;
            while (phase >= rs->l) {
                phase -= rs->l;
                t++;
            }
        }
    }
    if (need > (long long)max_out)
        return -1;

    o = 0;
    for (i = 0; i < n_in; i++) {
        rs->hist[rs->hpos] = in[i];
        rs->hpos++;
        if (rs->hpos == rs->k)
            rs->hpos = 0;
        rs->fed++;
        /* Each output consumes the just-fed sample as its newest tap. */
        while (rs->tabs < rs->fed) {
            out[o++] = wsjtx_rs_dot(rs, rs->phase);
            rs->phase += rs->m;
            while (rs->phase >= rs->l) {
                rs->phase -= rs->l;
                rs->tabs++;
            }
        }
    }
    return o;
}
