/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JT65SUB_H
#define WSJTX_JT65SUB_H

/** JT65 signal subtraction: reconstruct a decoded signal and
 *  remove it from the input so later passes see past it. */

/** Subtraction workspace. Holds the smoothing filter and scratch. */
typedef struct wsjtx_jt65sub wsjtx_jt65sub_t;

/** Allocate a workspace. Returns NULL on failure. */
wsjtx_jt65sub_t *wsjtx_jt65sub_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_jt65sub_free(wsjtx_jt65sub_t *s);

/** Subtract the signal at f0 Hz starting near dt. mdat holds the
 *  63 ascending one-based data rows; chansym the 63 decoded
 *  channel symbols. dd is updated in place over npts samples. */
void wsjtx_jt65sub_subtract(wsjtx_jt65sub_t *s, float *dd, int npts,
    float f0, float dt, const int *mdat, const int *chansym);

#endif
