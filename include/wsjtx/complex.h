/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WSJTX_COMPLEX_H
#define WSJTX_COMPLEX_H

#include <math.h>

/** Single-precision complex value. Header-defined because MSVC C mode
 *  provides no <complex.h>. Layout matches kiss_fft_cpx. */
typedef struct {
    float re;
    float im;
} wsjtx_complex_f;

/** Component-wise addition. */
static inline wsjtx_complex_f wsjtx_cadd(wsjtx_complex_f a, wsjtx_complex_f b)
{
    wsjtx_complex_f c = { a.re + b.re, a.im + b.im };
    return c;
}

/** Component-wise subtraction. */
static inline wsjtx_complex_f wsjtx_csub(wsjtx_complex_f a, wsjtx_complex_f b)
{
    wsjtx_complex_f c = { a.re - b.re, a.im - b.im };
    return c;
}

/** Complex multiplication. */
static inline wsjtx_complex_f wsjtx_cmul(wsjtx_complex_f a, wsjtx_complex_f b)
{
    wsjtx_complex_f c =
        { a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re };
    return c;
}

/** Complex conjugate. */
static inline wsjtx_complex_f wsjtx_cconj(wsjtx_complex_f a)
{
    wsjtx_complex_f c = { a.re, -a.im };
    return c;
}

/** Scale by a real factor. */
static inline wsjtx_complex_f wsjtx_cscale(wsjtx_complex_f a, float s)
{
    wsjtx_complex_f c = { a.re * s, a.im * s };
    return c;
}

/** Squared magnitude. */
static inline float wsjtx_cabs2(wsjtx_complex_f a)
{
    return a.re * a.re + a.im * a.im;
}

/** Magnitude. */
static inline float wsjtx_cabs(wsjtx_complex_f a)
{
    return sqrtf(wsjtx_cabs2(a));
}

#endif
