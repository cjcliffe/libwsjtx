/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <wsjtx/fft.h>

#define TEST_NFFT 1024
#define TEST_TONE_BIN 10
#define TEST_PI 3.141592653589793f

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int is_fast(int n)
{
    if (n < 2 || (n & 1) != 0)
        return 0;
    while (n % 2 == 0)
        n /= 2;
    while (n % 3 == 0)
        n /= 3;
    while (n % 5 == 0)
        n /= 5;
    return n == 1;
}

int main(void)
{
    wsjtx_fft_t *plan;
    float *in, *mag2, sum, energy, expect;
    wsjtx_complex_f *spec;
    int i, peak, r;

    in = (float *)malloc(TEST_NFFT * sizeof(*in));
    mag2 = (float *)malloc((TEST_NFFT / 2 + 1) * sizeof(*mag2));
    spec = (wsjtx_complex_f *)malloc((TEST_NFFT / 2 + 1) * sizeof(*spec));
    if (in == NULL || mag2 == NULL || spec == NULL) {
        printf("FAIL setup: out of memory\n");
        return 1;
    }

    check("alloc-odd", wsjtx_fft_alloc(1023) == NULL);
    check("alloc-small", wsjtx_fft_alloc(1) == NULL);
    plan = wsjtx_fft_alloc(TEST_NFFT);
    check("alloc", plan != NULL);
    if (plan == NULL)
        return 1;
    check("size", wsjtx_fft_size(plan) == TEST_NFFT);

    check("fast-identity", wsjtx_fft_next_fast_size(1000) == 1000);
    /* 1024 is the next even 2-3-5-smooth length at or above 1001. */
    r = wsjtx_fft_next_fast_size(1001);
    check("fast-range", r >= 1001 && r <= 1024 && (r & 1) == 0);
    check("fast-smooth", is_fast(r));
    check("fast-min", wsjtx_fft_next_fast_size(0) == 2);

    for (i = 0; i < TEST_NFFT; i++)
        in[i] = 0.0f;
    in[0] = 1.0f;
    wsjtx_fft_forward_mag2(plan, in, mag2);
    for (i = 0; i < TEST_NFFT / 2 + 1; i++) {
        if (fabsf(mag2[i] - 1.0f) > 1e-4f)
            break;
    }
    check("impulse-flat", i == TEST_NFFT / 2 + 1);

    wsjtx_fft_forward(plan, in, spec);
    check("impulse-dc", fabsf(spec[0].re - 1.0f) < 1e-4f &&
        fabsf(spec[0].im) < 1e-4f);
    check("impulse-bin", fabsf(spec[100].re - 1.0f) < 1e-4f &&
        fabsf(spec[100].im) < 1e-4f);

    for (i = 0; i < TEST_NFFT; i++)
        in[i] = cosf(2.0f * TEST_PI * (float)TEST_TONE_BIN * (float)i /
            (float)TEST_NFFT);
    wsjtx_fft_forward_mag2(plan, in, mag2);
    peak = 0;
    for (i = 1; i < TEST_NFFT / 2 + 1; i++) {
        if (mag2[i] > mag2[peak])
            peak = i;
    }
    check("tone-peak", peak == TEST_TONE_BIN);
    expect = (float)(TEST_NFFT / 2) * (float)(TEST_NFFT / 2);
    check("tone-level", fabsf(mag2[peak] - expect) / expect < 1e-4f);
    check("tone-clean", mag2[peak - 1] + mag2[peak + 1] < mag2[peak] * 1e-6f);

    energy = mag2[0] + mag2[TEST_NFFT / 2];
    for (i = 1; i < TEST_NFFT / 2; i++)
        energy += 2.0f * mag2[i];
    energy /= (float)TEST_NFFT;
    sum = 0.0f;
    for (i = 0; i < TEST_NFFT; i++)
        sum += in[i] * in[i];
    check("parseval", fabsf(energy - sum) / sum < 1e-4f);

    {
        float *back = (float *)malloc(TEST_NFFT * sizeof(*back));

        if (back == NULL) {
            printf("FAIL setup: out of memory\n");
            return 1;
        }
        wsjtx_fft_forward(plan, in, spec);
        wsjtx_fft_backward(plan, spec, back);
        for (i = 0; i < TEST_NFFT; i++) {
            if (fabsf(back[i] / (float)TEST_NFFT - in[i]) > 1e-3f)
                break;
        }
        check("real-roundtrip", i == TEST_NFFT);
        free(back);
    }

    wsjtx_fft_free(plan);
    wsjtx_fft_free(NULL);
    free(spec);
    free(mag2);
    free(in);

    {
        static const int sizes[] = { 1, 7, 12, 512, 1024 };
        wsjtx_fft_cc_t *cc;
        wsjtx_complex_f *cin, *cout, *back;
        int s, n;

        check("cc-alloc-small", wsjtx_fft_cc_alloc(0) == NULL);
        for (s = 0; s < 5; s++) {
            n = sizes[s];
            cin = (wsjtx_complex_f *)malloc((size_t)n * sizeof(*cin));
            cout = (wsjtx_complex_f *)malloc((size_t)n * sizeof(*cout));
            back = (wsjtx_complex_f *)malloc((size_t)n * sizeof(*back));
            if (cin == NULL || cout == NULL || back == NULL) {
                printf("FAIL cc setup: out of memory\n");
                return 1;
            }
            cc = wsjtx_fft_cc_alloc(n);
            check("cc-alloc", cc != NULL);
            if (cc == NULL)
                return 1;
            check("cc-size", wsjtx_fft_cc_size(cc) == n);
            for (i = 0; i < n; i++) {
                cin[i].re = (float)(i % 7) - 3.0f;
                cin[i].im = (float)((i * 3) % 5) - 2.0f;
            }
            wsjtx_fft_cc_forward(cc, cin, cout);
            wsjtx_fft_cc_backward(cc, cout, back);
            for (i = 0; i < n; i++) {
                if (fabsf(back[i].re / (float)n - cin[i].re) > 1e-3f ||
                    fabsf(back[i].im / (float)n - cin[i].im) > 1e-3f)
                    break;
            }
            check("cc-roundtrip", i == n);
            wsjtx_fft_cc_free(cc);
            free(back);
            free(cout);
            free(cin);
        }
        wsjtx_fft_cc_free(NULL);
        cc = wsjtx_fft_cc_alloc(64);
        if (cc != NULL) {
            wsjtx_complex_f imp[64], spectrum[64];

            for (i = 0; i < 64; i++) {
                imp[i].re = 0.0f;
                imp[i].im = 0.0f;
            }
            imp[0].re = 1.0f;
            wsjtx_fft_cc_forward(cc, imp, spectrum);
            for (i = 0; i < 64; i++) {
                if (fabsf(spectrum[i].re - 1.0f) > 1e-4f ||
                    fabsf(spectrum[i].im) > 1e-4f)
                    break;
            }
            check("cc-impulse", i == 64);
            wsjtx_fft_cc_free(cc);
        } else {
            check("cc-impulse", 0);
        }
    }

    if (fails == 0)
        printf("fft: all checks passed\n");
    return fails != 0;
}
