/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_RESAMPLE_H
#define WSJTX_RESAMPLE_H

/** Opaque rational resampler: exact input-rate/output-rate conversion
 *  through a polyphase FIR filter. */
typedef struct wsjtx_resample wsjtx_resample_t;

/** Allocate a resampler from in_rate to out_rate Hz. Rates must be
 *  positive. Returns NULL on failure. */
wsjtx_resample_t *wsjtx_resample_alloc(int in_rate, int out_rate);

/** Release a resampler. NULL-safe. */
void wsjtx_resample_free(wsjtx_resample_t *rs);

/** Clear filter history and stream position. */
void wsjtx_resample_reset(wsjtx_resample_t *rs);

/** Group delay in output samples. Steady state begins after this many
 *  outputs; earlier ones still carry the startup transient. */
double wsjtx_resample_latency(const wsjtx_resample_t *rs);

/** Upper bound on outputs produced from n_in fresh input samples. */
int wsjtx_resample_max_out(const wsjtx_resample_t *rs, int n_in);

/** Convert n_in samples, appending to the stream. Returns outputs
 *  written, or -1 when max_out is too small or n_in is negative;
 *  -1 leaves the stream untouched. */
int wsjtx_resample_process(wsjtx_resample_t *rs, const float *in, int n_in,
    float *out, int max_out);

#endif
