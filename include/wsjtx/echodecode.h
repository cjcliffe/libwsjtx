/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_ECHODECODE_H
#define WSJTX_ECHODECODE_H

#include <stdint.h>

/** EchoCall decode: analytic front end, per-character
 *  spectra with accumulation, callsign recovery, and
 *  the tone shift to the base frequency. */

/** Capture length in samples at 12000 Hz. */
#define WSJTX_ECHODECODE_N 24576

/** Opaque decoder holding the accumulated spectra. */
typedef struct wsjtx_echodecode wsjtx_echodecode_t;

/** Allocate a decoder. Returns NULL on failure. */
wsjtx_echodecode_t *wsjtx_echodecode_alloc(void);

/** Release a decoder. NULL-safe. */
void wsjtx_echodecode_free(wsjtx_echodecode_t *dec);

/** Clear the accumulated spectra. */
void wsjtx_echodecode_clear(wsjtx_echodecode_t *dec);

/** Decode one capture in place: id2 holds raw samples
 *  with the parameter block on entry and the
 *  parameter block with shifted samples on return.
 *  searching nonzero skips the accumulation and
 *  leaves rxcall blank. rxcall takes six characters
 *  plus the terminator. */
void wsjtx_echodecode_run(wsjtx_echodecode_t *dec,
    int16_t *id2, int searching, char rxcall[7]);

#endif
