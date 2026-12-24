/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <wsjtx/window.h>

#define WSJTX_PI 3.141592653589793f

void wsjtx_window_hann(float *w, int n)
{
    int i;

    if (n <= 0)
        return;
    /* A single point spans no period; unity gain avoids dividing by zero. */
    if (n == 1) {
        w[0] = 1.0f;
        return;
    }
    for (i = 0; i < n; i++)
        w[i] = 0.5f * (1.0f - cosf(2.0f * WSJTX_PI * (float)i / (float)(n - 1)));
}

void wsjtx_window_hamming(float *w, int n)
{
    int i;

    if (n <= 0)
        return;
    /* A single point spans no period; unity gain avoids dividing by zero. */
    if (n == 1) {
        w[0] = 1.0f;
        return;
    }
    for (i = 0; i < n; i++)
        w[i] = 0.54f - 0.46f * cosf(2.0f * WSJTX_PI * (float)i / (float)(n - 1));
}

void wsjtx_window_apply(const float *w, float *x, int n)
{
    int i;

    for (i = 0; i < n; i++)
        x[i] *= w[i];
}
