/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_WINDOW_H
#define WSJTX_WINDOW_H

/** Fill w with an n-point Hann window. */
void wsjtx_window_hann(float *w, int n);

/** Fill w with an n-point Hamming window. */
void wsjtx_window_hamming(float *w, int n);

/** Fill w with an n-point Nuttal window. */
void wsjtx_window_nuttal(float *w, int n);

/** Multiply x by w in place, n points. */
void wsjtx_window_apply(const float *w, float *x, int n);

#endif
