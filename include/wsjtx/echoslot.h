/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_ECHOSLOT_H
#define WSJTX_ECHOSLOT_H

#include <stdint.h>

/** Echo slot: capture averaging, SNR estimate with
 *  error bars and peak pick, quality score, and the
 *  scaled plot spectra. */

/** Capture length in samples and plot length. */
#define WSJTX_ECHOSLOT_N 28672
#define WSJTX_ECHOSLOT_NZ 4096

/** Opaque slot holding the average buffers. */
typedef struct wsjtx_echoslot wsjtx_echoslot_t;

/** Decode request. width seeds the spread for disk
 *  data; txcall seeds the tones for realtime
 *  EchoCall. */
typedef struct {
    int ndop;
    int nfrit;
    int nauto;
    int navg;
    int clear;
    float f1;
    float width;
    int diskdata;
    int echocall;
    char txcall[7];
    float fspread_self;
    float fspread_dx;
} wsjtx_echoreq_t;

/** Decode result. nqual and rxcall keep their entry
 *  values when the geometry aborts. */
typedef struct {
    int nqual;
    float xlevel;
    float snrdb;
    float db_err;
    float dfreq;
    float width;
    char rxcall[7];
} wsjtx_echores_t;

/** Allocate a slot. Returns NULL on failure. */
wsjtx_echoslot_t *wsjtx_echoslot_alloc(void);

/** Release a slot. NULL-safe. */
void wsjtx_echoslot_free(wsjtx_echoslot_t *slot);

/** Decode one capture: id2 takes raw samples with
 *  the parameter block and gains realtime tones for
 *  realtime EchoCall. blue and red take the scaled
 *  plot spectra and keep their entry values when
 *  the geometry aborts. */
void wsjtx_echoslot_run(wsjtx_echoslot_t *slot,
    int16_t *id2, const wsjtx_echoreq_t *req,
    wsjtx_echores_t *res, float *blue, float *red);

#endif
