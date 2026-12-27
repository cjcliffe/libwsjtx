/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <wsjtx/fft.h>
#include <kiss_fftr.h>

struct wsjtx_fft {
    kiss_fftr_cfg cfg;
    kiss_fftr_cfg icfg;
    /* Per-plan scratch keeps forward_mag2 allocation-free. */
    kiss_fft_cpx *scratch;
    int nfft;
};

int wsjtx_fft_next_fast_size(int n)
{
    if (n < 2)
        return 2;
    return kiss_fftr_next_fast_size_real(n);
}

wsjtx_fft_t *wsjtx_fft_alloc(int nfft)
{
    wsjtx_fft_t *plan;

    if (nfft < 2 || (nfft & 1) != 0)
        return NULL;
    plan = (wsjtx_fft_t *)malloc(sizeof(*plan));
    if (plan == NULL)
        return NULL;
    plan->cfg = kiss_fftr_alloc(nfft, 0, NULL, NULL);
    plan->icfg = kiss_fftr_alloc(nfft, 1, NULL, NULL);
    if (plan->cfg == NULL || plan->icfg == NULL) {
        if (plan->cfg != NULL)
            kiss_fftr_free(plan->cfg);
        if (plan->icfg != NULL)
            kiss_fftr_free(plan->icfg);
        free(plan);
        return NULL;
    }
    plan->scratch =
        (kiss_fft_cpx *)malloc((size_t)(nfft / 2 + 1) * sizeof(*plan->scratch));
    if (plan->scratch == NULL) {
        kiss_fftr_free(plan->cfg);
        free(plan);
        return NULL;
    }
    plan->nfft = nfft;
    return plan;
}

void wsjtx_fft_free(wsjtx_fft_t *plan)
{
    if (plan == NULL)
        return;
    kiss_fftr_free(plan->cfg);
    kiss_fftr_free(plan->icfg);
    free(plan->scratch);
    free(plan);
}

int wsjtx_fft_size(const wsjtx_fft_t *plan)
{
    return plan->nfft;
}

void wsjtx_fft_forward(const wsjtx_fft_t *plan, const float *in,
    wsjtx_complex_f *out)
{
    /* kiss_fft_cpx shares the wsjtx_complex_f layout; see complex.h. */
    kiss_fftr(plan->cfg, in, (kiss_fft_cpx *)out);
}

void wsjtx_fft_forward_mag2(const wsjtx_fft_t *plan, const float *in,
    float *mag2)
{
    int i, nbins = plan->nfft / 2 + 1;

    kiss_fftr(plan->cfg, in, plan->scratch);
    for (i = 0; i < nbins; i++)
        mag2[i] = plan->scratch[i].r * plan->scratch[i].r +
            plan->scratch[i].i * plan->scratch[i].i;
}

void wsjtx_fft_backward(const wsjtx_fft_t *plan,
    const wsjtx_complex_f *in, float *out)
{
    kiss_fftri(plan->icfg, (const kiss_fft_cpx *)in, out);
}

struct wsjtx_fft_cc {
    kiss_fft_cfg fwd;
    kiss_fft_cfg inv;
    int n;
};

wsjtx_fft_cc_t *wsjtx_fft_cc_alloc(int n)
{
    wsjtx_fft_cc_t *plan;

    if (n < 1)
        return NULL;
    plan = (wsjtx_fft_cc_t *)malloc(sizeof(*plan));
    if (plan == NULL)
        return NULL;
    plan->fwd = kiss_fft_alloc(n, 0, NULL, NULL);
    plan->inv = kiss_fft_alloc(n, 1, NULL, NULL);
    if (plan->fwd == NULL || plan->inv == NULL) {
        if (plan->fwd != NULL)
            kiss_fft_free(plan->fwd);
        if (plan->inv != NULL)
            kiss_fft_free(plan->inv);
        free(plan);
        return NULL;
    }
    plan->n = n;
    return plan;
}

void wsjtx_fft_cc_free(wsjtx_fft_cc_t *plan)
{
    if (plan == NULL)
        return;
    kiss_fft_free(plan->fwd);
    kiss_fft_free(plan->inv);
    free(plan);
}

int wsjtx_fft_cc_size(const wsjtx_fft_cc_t *plan)
{
    return plan->n;
}

void wsjtx_fft_cc_forward(const wsjtx_fft_cc_t *plan,
    const wsjtx_complex_f *in, wsjtx_complex_f *out)
{
    kiss_fft(plan->fwd, (const kiss_fft_cpx *)in, (kiss_fft_cpx *)out);
}

void wsjtx_fft_cc_backward(const wsjtx_fft_cc_t *plan,
    const wsjtx_complex_f *in, wsjtx_complex_f *out)
{
    kiss_fft(plan->inv, (const kiss_fft_cpx *)in, (kiss_fft_cpx *)out);
}
