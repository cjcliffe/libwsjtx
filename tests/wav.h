/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WAV_H
#define WSJTX_WAV_H

/* Test support: minimal WAV reader/writer for reference vectors.
 * Not part of the libwsjtx public API. */

typedef struct {
    int rate;
    int channels;
    int bits;
    int samples;
} wav_info_t;

/** Read a WAV file to mono float samples in [-1, 1]. Handles PCM
 *  8/16/24/32-bit and 32-bit float, any channel count (averaged to
 *  mono), unknown chunks, and WAVE_FORMAT_EXTENSIBLE. *samples is
 *  malloc'd (NULL when the file holds no frames); the caller frees
 *  it. Returns 0 on success, -1 on failure; see wav_last_error(). */
int wav_read_mono(const char *path, float **samples, wav_info_t *info);

/** Write mono float samples as 16-bit PCM. Clamps out-of-range input.
 *  Returns 0 on success, -1 on failure; see wav_last_error(). */
int wav_write_mono16(const char *path, const float *samples, int count,
    int rate);

/** Human-readable reason for the last failure. */
const char *wav_last_error(void);

#endif
