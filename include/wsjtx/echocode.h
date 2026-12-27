/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_ECHOCODE_H
#define WSJTX_ECHOCODE_H

#include <stdint.h>

/** Echo message layer: callsign to tone mapping and
 *  the transmit parameter save/restore pair. */

/** Callsign length, tone count, and parameter block
 *  length in samples. */
#define WSJTX_ECHO_CALL_LEN 6
#define WSJTX_ECHO_NTONES 6
#define WSJTX_ECHO_NPARAMS 15

/** Transmit parameters riding in the first samples. */
typedef struct {
    int32_t ndop;
    int32_t ndopaudio;
    int32_t nfrit;
    float f1;
    float fspread;
    int32_t ndf;
    int itone[WSJTX_ECHO_NTONES];
} wsjtx_echoparam_t;

/** Map a NUL-terminated callsign to channel tones,
 *  values 0-36. */
void wsjtx_echocode_gen(const char *callsign,
    int itone[WSJTX_ECHO_NTONES]);

/** Store parameters in the first samples. */
void wsjtx_echocode_save(const wsjtx_echoparam_t *p,
    int16_t *id2);

/** Restore parameters from the first samples,
 *  zeroing out-of-range tones. */
void wsjtx_echocode_restore(wsjtx_echoparam_t *p,
    const int16_t *id2);

#endif
