/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT4SUB_H
#define WSJTX_FT4SUB_H

/** FT4 signal subtraction: rebuilds one decoded signal from
 *  its tones and removes it from the slot buffer. */

/** Slot sample count. */
#define WSJTX_FT4SUB_NMAX 72576

/** Subtractor workspace. */
typedef struct wsjtx_ft4sub wsjtx_ft4sub_t;

/** Allocate a workspace. NULL on failure. */
wsjtx_ft4sub_t *wsjtx_ft4sub_alloc(void);

/** Release a workspace. NULL-safe. */
void wsjtx_ft4sub_free(wsjtx_ft4sub_t *s);

/** Subtract the signal with the given tones (0-3) at f0 Hz
 *  starting at dt seconds from dd0 in place. */
void wsjtx_ft4sub_subtract(wsjtx_ft4sub_t *s, float *dd0,
    const int itone[103], float f0, float dt);

#endif
