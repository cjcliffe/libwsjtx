/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <wsjtx/window.h>

#define TEST_N 4096

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

int main(void)
{
    float *w, *x, mean;
    int i;

    w = (float *)malloc(TEST_N * sizeof(*w));
    x = (float *)malloc(TEST_N * sizeof(*x));
    if (w == NULL || x == NULL) {
        printf("FAIL setup: out of memory\n");
        return 1;
    }

    wsjtx_window_hann(w, TEST_N);
    mean = 0.0f;
    for (i = 0; i < TEST_N; i++)
        mean += w[i];
    mean /= (float)TEST_N;
    /* The symmetric Hann counts both endpoints, so its mean is 0.5*(1-1/N). */
    check("hann-gain", fabsf(mean - 0.5f * (1.0f - 1.0f / (float)TEST_N)) < 1e-6f);
    check("hann-ends", fabsf(w[0]) < 1e-9f && fabsf(w[TEST_N - 1]) < 1e-9f);
    check("hann-peak", fabsf(w[TEST_N / 2] - 1.0f) < 1e-5f);
    for (i = 0; i < TEST_N; i++) {
        if (fabsf(w[i] - w[TEST_N - 1 - i]) > 1e-6f)
            break;
    }
    check("hann-symmetry", i == TEST_N);

    wsjtx_window_hamming(w, TEST_N);
    mean = 0.0f;
    for (i = 0; i < TEST_N; i++)
        mean += w[i];
    mean /= (float)TEST_N;
    check("hamming-gain", fabsf(mean - 0.54f) < 1e-3f);
    check("hamming-ends", fabsf(w[0] - 0.08f) < 1e-6f &&
        fabsf(w[TEST_N - 1] - 0.08f) < 1e-6f);

    {
        /* Double-precision reference pins the coefficients,
         * signs, and the divide-by-n argument order. */
        double pi = 4.0 * atan(1.0);
        double maxd = 0.0;

        wsjtx_window_nuttal(w, 3840);
        for (i = 0; i < 3840; i++) {
            double fi = (double)i;
            double ref = 0.3635819 - 0.4891775 *
                cos(2.0 * pi * fi / 3840.0) + 0.1365995 *
                cos(4.0 * pi * fi / 3840.0) - 0.0106411 *
                cos(6.0 * pi * fi / 3840.0);
            double d = fabs(ref - (double)w[i]);

            if (d > maxd)
                maxd = d;
        }
        check("nuttal-formula", maxd < 1e-6);
        check("nuttal-ends", fabsf(w[0] - 0.0003628f) < 1e-6f);
        check("nuttal-peak", fabsf(w[1920] - 1.0f) < 1e-6f);
    }

    wsjtx_window_hann(w, 1);
    check("edge-single", w[0] == 1.0f);
    wsjtx_window_hann(w, 0);
    wsjtx_window_hann(NULL, 0);
    check("edge-empty", 1);

    x[0] = 1.0f;
    x[1] = 2.0f;
    x[2] = 3.0f;
    x[3] = 4.0f;
    w[0] = 0.5f;
    w[1] = 0.5f;
    w[2] = 0.5f;
    w[3] = 0.5f;
    wsjtx_window_apply(w, x, 4);
    check("apply", x[0] == 0.5f && x[1] == 1.0f && x[2] == 1.5f && x[3] == 2.0f);

    free(x);
    free(w);
    if (fails == 0)
        printf("window: all checks passed\n");
    return fails != 0;
}
