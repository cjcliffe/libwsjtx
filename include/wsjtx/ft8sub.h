/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_FT8SUB_H
#define WSJTX_FT8SUB_H

/** FT8 signal subtraction: rebuilds one decoded signal from
 *  its tones and removes it from the slot buffer. */

/** Slot sample count: 15 s at 12 kHz. */
#define WSJTX_FT8SUB_NMAX 180000

/** Subtractor workspace. */
typedef struct wsjtx_ft8sub wsjtx_ft8sub_t;

/** Allocate a workspace. NULL on failure. */
wsjtx_ft8sub_t *wsjtx_ft8sub_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_ft8sub_free(wsjtx_ft8sub_t *s);

/** Subtract the signal with the given tones (0-7) at f0 Hz
 *  starting at dt seconds from dd0 in place. When refine is
 *  nonzero the start is peaked up first and dd0 is left
 *  untouched when no peak is found. */
void wsjtx_ft8sub_subtract(wsjtx_ft8sub_t *s, float *dd0,
    const int itone[79], float f0, float dt, int refine);

/** Report the last refine peak search: fractional offset dx
 *  and integer correction i2. Both zero when refine was off;
 *  i2 is meaningless when the search bailed. */
void wsjtx_ft8sub_last_peak(const wsjtx_ft8sub_t *s, float *dx,
    int *i2);

#endif
