/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "wav.h"
#include <wsjtx/fft.h>

static void print_db(double ratio, double scale, const char *unit)
{
    if (ratio > 0.0)
        printf("%.2f %s", scale * log10(ratio), unit);
    else
        printf("-inf %s", unit);
}

int main(int argc, char **argv)
{
    float *samples = NULL;
    wav_info_t info;
    wsjtx_fft_t *plan;
    float *mag2;
    double peak, sum, dc;
    int i, n, t, top[5];

    if (argc != 2) {
        fprintf(stderr, "usage: wavinfo <file.wav>\n");
        return 1;
    }
    if (wav_read_mono(argv[1], &samples, &info) != 0) {
        fprintf(stderr, "wavinfo: %s: %s\n", argv[1], wav_last_error());
        return 1;
    }
    peak = 0.0;
    sum = 0.0;
    dc = 0.0;
    for (i = 0; i < info.samples; i++) {
        double v = samples[i];
        double a = v < 0.0 ? -v : v;

        if (a > peak)
            peak = a;
        sum += v * v;
        dc += v;
    }
    printf("file: %s\n", argv[1]);
    printf("rate: %d Hz, channels: %d, bits: %d, samples: %d (%.3f s)\n",
        info.rate, info.channels, info.bits, info.samples,
        info.rate > 0 ? (double)info.samples / (double)info.rate : 0.0);
    printf("peak: %.6f (", peak);
    print_db(peak, 20.0, "dBFS");
    printf("), rms: %.6f (", info.samples > 0 ? sqrt(sum / info.samples) : 0.0);
    print_db(info.samples > 0 ? sum / info.samples : 0.0, 10.0, "dBFS");
    printf("), dc: %.6f\n", info.samples > 0 ? dc / info.samples : 0.0);
    if (info.samples < 16) {
        printf("spectrum: too short\n");
        free(samples);
        return 0;
    }
    n = info.samples < info.rate ? info.samples : info.rate;
    n = wsjtx_fft_next_fast_size(n);
    /* Fast size can overshoot short files; any even length works. */
    if (n > info.samples)
        n = info.samples & ~1;
    plan = wsjtx_fft_alloc(n);
    mag2 = (float *)malloc((size_t)(n / 2 + 1) * sizeof(*mag2));
    if (plan == NULL || mag2 == NULL) {
        fprintf(stderr, "wavinfo: out of memory\n");
        free(samples);
        return 1;
    }
    wsjtx_fft_forward_mag2(plan, samples, mag2);
    printf("spectrum: first %d samples (%.3f s), %.2f Hz/bin\n", n,
        (double)n / (double)info.rate, (double)info.rate / (double)n);
    for (t = 0; t < 5; t++)
        top[t] = -1;
    for (t = 0; t < 5; t++) {
        int best = -1;

        for (i = 1; i < n / 2 + 1; i++) {
            int taken = 0, k;

            for (k = 0; k < t; k++) {
                if (top[k] == i)
                    taken = 1;
            }
            if (!taken && (best < 0 || mag2[i] > mag2[best]))
                best = i;
        }
        top[t] = best;
    }
    for (t = 0; t < 5 && top[t] >= 0; t++) {
        printf("  %.2f Hz  ", (double)top[t] * (double)info.rate / (double)n);
        print_db(mag2[top[t]] / mag2[top[0]], 10.0, "dB");
        printf("\n");
    }
    wsjtx_fft_free(plan);
    free(mag2);
    free(samples);
    return 0;
}
