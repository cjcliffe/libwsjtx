/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#ifndef WSJTX_FT8DECODE_H
#define WSJTX_FT8DECODE_H

/** FT8 hybrid BP/OSD decoder for the (174,91) LDPC code
 *  cascaded with CRC14. Mirrors decode174_91 plus the
 *  bpdecode and osd174_91 helpers. */

/** Set to the decode result: 1 for a BP decode, 2 for an
 *  OSD decode, 0 when no codeword passed the CRC. */
typedef struct wsjtx_ft8decode wsjtx_ft8decode_t;

wsjtx_ft8decode_t *wsjtx_ft8decode_alloc(void);
void wsjtx_ft8decode_free(wsjtx_ft8decode_t *d);

/** Decode 174 LLRs (positive favors bit 1). keff selects
 *  the OSD generator rows (77, 84, or 91); other values
 *  return -1. maxosd below zero runs BP only, zero runs
 *  one OSD pass on the channel LLRs, and above zero runs
 *  up to three OSD passes on saved BP outputs. norder
 *  sets the OSD depth (0-3). apmask marks pinned bits and
 *  may be NULL for none. On success message91 holds the 91
 *  message bits, cw the 174 codeword bits, nhard the hard
 *  error count, and dmin the flip distance. On failure cw
 *  holds the last candidate, nhard is -1, dmin keeps its
 *  entry value, and message91 holds the last OSD message
 *  (or its entry value when BP ran alone). Returns the
 *  decode type (0, 1, or 2), or -1 on bad parameters. */
int wsjtx_ft8decode_decode(wsjtx_ft8decode_t *d,
    const float llr[174], int keff, int maxosd, int norder,
    const signed char apmask[174], int message91[91],
    int cw[174], int *nhard, float *dmin);

/** BP trajectory length, one entry per checked iteration. */
int wsjtx_ft8decode_traj_len(const wsjtx_ft8decode_t *d);

/** Unsatisfied parity checks at trajectory entry i. */
int wsjtx_ft8decode_traj_ncheck(const wsjtx_ft8decode_t *d,
    int i);

/** Early-stop counter at trajectory entry i. */
int wsjtx_ft8decode_traj_ncnt(const wsjtx_ft8decode_t *d, int i);

#endif
