/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/echodecode.h>
#include "echodecode_vectors.inc"
#include "synth.h"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int close_abs(int a, int b, int tol)
{
    int d = a - b;

    if (d < 0)
        d = -d;
    return d <= tol;
}

static int close_rel(double a, double b, double rel)
{
    double d = a - b;
    double m = b < 0.0 ? -b : b;

    if (d < 0.0)
        d = -d;
    if (m == 0.0)
        return d == 0.0;
    return d <= rel * m;
}

static void render_case(int v, int16_t *pcm)
{
    static const int k1jt[6] = { 21, 2, 20, 30, 0, 0 };
    static const int w9xyz[6] = { 33, 10, 34, 35, 36, 0 };
    static const int zeros[6] = { 0, 0, 0, 0, 0, 0 };

    switch (v) {
    case 0:
    case 4:
        wsjtx_synth_echo(k1jt, 1500.0f, 0.0f, 10.0f, 10,
            4.0f, 7u, pcm);
        break;
    case 1:
        wsjtx_synth_echo(k1jt, 1500.0f, 0.0f, -15.0f, 10,
            4.0f, 7u, pcm);
        break;
    case 2:
        wsjtx_synth_echo(zeros, 1500.0f, 0.0f, -30.0f, 10,
            4.0f, 7u, pcm);
        break;
    case 3:
        wsjtx_synth_echo(w9xyz, 1500.0f, 50.0f, 5.0f, 20,
            4.0f, 7u, pcm);
        break;
    case 5:
        wsjtx_synth_echo(k1jt, 1500.0f, 0.0f, 10.0f, 5,
            4.0f, 7u, pcm);
        break;
    case 6:
        wsjtx_synth_echo(k1jt, 11800.0f, 0.0f, 10.0f, 10,
            4.0f, 7u, pcm);
        break;
    default:
        wsjtx_synth_echo(k1jt, 0.0f, 0.0f, 10.0f, 10,
            4.0f, 7u, pcm);
        break;
    }
}

int main(void)
{
    static int16_t pcm[WSJTX_ECHODECODE_N];
    static int16_t keep[WSJTX_ECHODECODE_N];
    wsjtx_echodecode_t *dec;
    size_t v, n;
    char label[64];
    char rxcall[7];

    dec = wsjtx_echodecode_alloc();
    if (dec == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(echodecode_cases) / sizeof(echodecode_cases[0]);
    for (v = 0; v < n; v++) {
        const struct echodecode_case *c = &echodecode_cases[v];
        double sq = 0.0;
        double peak = 0.0;
        int i, ok;

        render_case((int)v, pcm);
        memcpy(keep, pcm, sizeof(pcm));
        wsjtx_echodecode_clear(dec);
        wsjtx_echodecode_run(dec, pcm, v == 4 ? 1 : 0,
            rxcall);
        snprintf(label, sizeof(label), "v%d rx", (int)v);
        check(label, memcmp(rxcall, c->rxcall, 6) == 0);
        if (v == 5 || v == 6) {
            snprintf(label, sizeof(label), "v%d intact",
                (int)v);
            check(label, memcmp(pcm, keep, sizeof(pcm)) ==
                0);
        }
        for (i = 15; i < WSJTX_ECHODECODE_N; i++) {
            double s = (double)pcm[i];
            double a = s < 0.0 ? -s : s;

            sq += s * s;
            if (a > peak)
                peak = a;
        }
        snprintf(label, sizeof(label), "v%d pr", (int)v);
        check(label, close_rel(peak, c->peak, 1e-4) &&
            close_rel(sq / (double)(WSJTX_ECHODECODE_N - 15),
                c->rms * c->rms, 1e-4));
        snprintf(label, sizeof(label), "v%d s64", (int)v);
        ok = 1;
        for (i = 0; i < 64; i++)
            ok = ok && close_abs(pcm[15 + i], c->s64[i],
                2);
        check(label, ok);
        snprintf(label, sizeof(label), "v%d s64e", (int)v);
        ok = 1;
        for (i = 0; i < 64; i++)
            ok = ok && close_abs(
                pcm[WSJTX_ECHODECODE_N - 64 + i],
                c->s64e[i], 2);
        check(label, ok);
    }
    render_case(2, pcm);
    wsjtx_echodecode_clear(dec);
    wsjtx_echodecode_run(dec, pcm, 0, rxcall);
    check("acc first", memcmp(rxcall, "V4FHF ", 6) == 0);
    render_case(1, pcm);
    wsjtx_echodecode_run(dec, pcm, 0, rxcall);
    check("acc noise-weak", memcmp(rxcall, "K1JT  ", 6) == 0);
    render_case(1, pcm);
    wsjtx_echodecode_clear(dec);
    wsjtx_echodecode_run(dec, pcm, 0, rxcall);
    render_case(2, pcm);
    wsjtx_echodecode_run(dec, pcm, 0, rxcall);
    check("acc weak-noise", memcmp(rxcall, "K1JT  ", 6) == 0);
    wsjtx_echodecode_free(dec);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
