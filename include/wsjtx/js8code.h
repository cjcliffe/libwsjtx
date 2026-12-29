/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_JS8CODE_H
#define WSJTX_JS8CODE_H

/** JS8 message layer: 12-character packing, CRC-12, LDPC(174,87)
 *  encode, 79-tone assembly, and submode parameters. Ported from
 *  the js8call v2.3.1 sources by Jordan Sherer, KN4CRD (lib/js8
 *  and lib/ft8) derived from WSJT-X by K1JT, G4WJS, K9AN, and
 *  the WSJT development team. */

typedef struct wsjtx_js8code wsjtx_js8code_t;

wsjtx_js8code_t *wsjtx_js8code_alloc(void);
void wsjtx_js8code_free(wsjtx_js8code_t *f);

/** Encode 12 wire-alphabet characters into 79 channel tones
 *  (0-7, Costas sync in positions 1-7, 37-43, and 73-79).
 *  icos selects the Costas set (1 original, anything else the
 *  three symmetrical arrays); i3bit carries the 3 frame-type
 *  bits. codeword receives the 174 LDPC bits (75 message and
 *  CRC inputs permuted with 87 parity bits per the upstream
 *  column order) and msgbits the 87 pre-code bits; either may
 *  be NULL. Characters outside the 64-character wire alphabet
 *  read as '0'. */
void wsjtx_js8code_encode(wsjtx_js8code_t *f, const char msg[12],
    int icos, int i3bit, int tones[79], int codeword[174],
    int msgbits[87]);

/** Encode 87 message bits into 174 LDPC bits without the
 *  packing and CRC steps; the caller supplies all 87 bits.
 *  Input bits other than 1 read as zero. */
void wsjtx_js8code_encode_nocrc(wsjtx_js8code_t *f,
    const int message87[87], int codeword[174]);

/** 12-bit CRC of a 12-character message plus i3bit, XORed
 *  with 42 per the upstream encoder. */
int wsjtx_js8code_crc12(wsjtx_js8code_t *f, const char msg[12],
    int i3bit);

/** Check 87 decoded bits (75 message plus 12 CRC); returns
 *  nonzero when the CRC is consistent. */
int wsjtx_js8code_check(wsjtx_js8code_t *f,
    const int decoded87[87]);

/** Unpack 87 decoded bits into 12 characters plus NUL when the
 *  CRC passes; returns nonzero on success and leaves msg
 *  untouched otherwise. */
int wsjtx_js8code_unpack(wsjtx_js8code_t *f,
    const int decoded87[87], char msg[13]);

/** JS8 submode parameters shared by the codec, sync search,
 *  and slot driver. */
typedef struct wsjtx_js8sub {
    int nsubmode;
    char id;
    int costas;
    int nsps;
    int ntxdur;
    int ndownsps;
    int ndd;
    int jz;
    double astart;
    double asyncmin;
    double az;
} wsjtx_js8sub_t;

/** Fill the parameters for submode 0, 1, 2, 4, or 8 (A, B, C,
 *  E, I); returns nonzero on success and leaves out
 *  untouched otherwise. */
int wsjtx_js8_submode(int nsubmode, wsjtx_js8sub_t *out);

#endif
