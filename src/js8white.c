// Copyright (c) Charles J. Cliffe
// SPDX-License-Identifier: GPL-2.0+
#include <wsjtx/js8white.h>

#include <math.h>
#include <stdlib.h>

#define NR WSJTX_JS8WHITE_NR
#define ND WSJTX_JS8WHITE_ND

/* Insertion sort; the inputs are tiny and the order
 * must be deterministic. */
static void js8white_sort(float *v, int n)
{
    int i, j;

    for (i = 1; i < n; i++) {
        float x = v[i];

        j = i - 1;
        while (j >= 0 && v[j] > x) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = x;
    }
}

/* Median with the two-middle average on even counts.
 * Returns 0 with no median on empty input. */
static int js8white_median(float *v, int n, float *out)
{
    int mid;

    if (n <= 0)
        return 0;
    js8white_sort(v, n);
    mid = n / 2;
    if (n % 2 == 0 && mid > 0)
        *out = 0.5f * (v[mid] + v[mid - 1]);
    else
        *out = v[mid];
    return 1;
}

static int js8white_finite(float v)
{
    return isfinite(v) != 0;
}

/* Stable log-sum-exp over the tones whose bit group
 * matches, for one bit position. */
static float js8white_lse(const float *scores, int shift,
    int bit)
{
    float m = -HUGE_VALF;
    float s = 0.0f;
    int i;

    for (i = 0; i < NR; i++) {
        if ((((i >> shift) & 1) == bit) && scores[i] > m)
            m = scores[i];
    }
    if (!js8white_finite(m) && m < 0.0f)
        return 0.0f;
    for (i = 0; i < NR; i++) {
        if (((i >> shift) & 1) == bit)
            s += expf(scores[i] - m);
    }
    return m + logf(s);
}

void wsjtx_js8white_process(const float s1[NR][ND],
    const int winners[ND], float erasure_threshold,
    const wsjtx_js8white_blend_t *blend, float llr_scale,
    float llr0[WSJTX_JS8WHITE_N],
    float llr1[WSJTX_JS8WHITE_N], int *whitening_applied,
    int *erasure_applied, size_t *nerasures)
{
    float tone_samples[NR][ND];
    float tone_noise[NR];
    float symbol_noise[ND];
    float bins[NR];
    int tone_counts[NR];
    int coherent_usable = 0;
    float coherent_alpha = 0.0f;
    int whitening_available;
    int apply_erasure;
    size_t erasures = 0;
    int i, j;

    if (!(llr_scale > 0.0f) || !js8white_finite(llr_scale))
        llr_scale = 1.0f;
    for (i = 0; i < NR; i++)
        tone_counts[i] = 0;
    for (j = 0; j < ND; j++) {
        int winner = winners[j];

        for (i = 0; i < NR; i++) {
            if (i != winner) {
                tone_samples[i][tone_counts[i]] =
                    s1[i][j];
                tone_counts[i]++;
            }
        }
    }
    whitening_available = 1;
    for (i = 0; i < NR; i++) {
        if (!js8white_median(tone_samples[i],
                tone_counts[i], &tone_noise[i])) {
            whitening_available = 0;
            break;
        }
    }
    for (j = 0; j < ND && whitening_available; j++) {
        int winner = winners[j];
        int n = 0;

        for (i = 0; i < NR; i++) {
            if (i != winner)
                bins[n++] = s1[i][j];
        }
        if (!js8white_median(bins, n, &symbol_noise[j]))
            whitening_available = 0;
    }
    /* MSVC deprecates POSIX getenv; the call is
     * read-only and safe here. */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    if (getenv("JS8_DISABLE_WHITENING") != NULL)
        whitening_available = 0;
#ifdef _MSC_VER
#pragma warning(pop)
#endif
    if (blend != NULL && blend->alpha > 0.0f &&
        js8white_finite(blend->alpha) &&
        isfinite(blend->amplitude) != 0 &&
        blend->amplitude > 0.0) {
        coherent_usable = 1;
        for (i = 0; i < NR && coherent_usable; i++) {
            for (j = 0; j < ND; j++) {
                if (!js8white_finite(
                        blend->numerators[i][j])) {
                    coherent_usable = 0;
                    break;
                }
            }
        }
        if (coherent_usable) {
            coherent_alpha = blend->alpha;
            if (coherent_alpha < 0.0f)
                coherent_alpha = 0.0f;
            if (coherent_alpha > 1.0f)
                coherent_alpha = 1.0f;
        }
    }
    apply_erasure = whitening_available &&
        erasure_threshold > 0.0f;
    for (j = 0; j < ND; j++) {
        float ps[NR], w[NR], noncoherent[NR];
        float inv_sigma2;
        int i1 = 3 * j;
        int bit;

        for (i = 0; i < NR; i++)
            ps[i] = s1[i][j];
        if (whitening_available) {
            float tn = tone_noise[winners[j]];
            float sn = symbol_noise[j];

            if (tn < 0.0f)
                tn = 0.0f;
            if (sn < 0.0f)
                sn = 0.0f;
            inv_sigma2 = 1.0f / (tn * sn + 1e-12f);
        } else {
            inv_sigma2 = 1.0f;
        }
        for (i = 0; i < NR; i++)
            w[i] = 0.5f * ps[i] * ps[i] * inv_sigma2;
        for (i = 0; i < NR; i++)
            noncoherent[i] = w[i];
        if (coherent_usable) {
            float coherent[NR], blended[NR];
            int ok = 1;

            for (i = 0; i < NR; i++) {
                coherent[i] =
                    blend->numerators[i][j] * inv_sigma2;
            }
            for (i = 0; i < NR; i++) {
                if (!js8white_finite(w[i]) ||
                    !js8white_finite(coherent[i])) {
                    ok = 0;
                    break;
                }
                blended[i] = (1.0f - coherent_alpha) *
                        w[i] +
                    coherent_alpha * coherent[i];
            }
            if (ok) {
                for (i = 0; i < NR; i++)
                    w[i] = blended[i];
            }
        }
        for (bit = 0; bit < 3; bit++) {
            int shift = 2 - bit;

            llr0[i1 + bit] =
                (js8white_lse(w, shift, 1) -
                    js8white_lse(w, shift, 0)) *
                llr_scale;
            if (coherent_usable) {
                llr1[i1 + bit] =
                    (js8white_lse(noncoherent, shift,
                         1) -
                        js8white_lse(noncoherent, shift,
                            0)) *
                    llr_scale;
            } else {
                llr1[i1 + bit] = llr0[i1 + bit];
            }
        }
        if (whitening_available) {
            for (bit = 0; bit < 3; bit++) {
                float *slots[6] = {
                    &llr0[i1], &llr0[i1 + 1],
                    &llr0[i1 + 2], &llr1[i1],
                    &llr1[i1 + 1], &llr1[i1 + 2],
                };
                float v = *slots[bit];

                if (apply_erasure && fabsf(v) <
                        erasure_threshold) {
                    *slots[bit] = 0.0f;
                    erasures++;
                }
                v = *slots[bit + 3];
                if (apply_erasure && fabsf(v) <
                        erasure_threshold) {
                    *slots[bit + 3] = 0.0f;
                    erasures++;
                }
            }
        }
    }
    if (whitening_applied != NULL)
        *whitening_applied = whitening_available;
    if (erasure_applied != NULL)
        *erasure_applied = apply_erasure;
    if (nerasures != NULL)
        *nerasures = erasures;
}
