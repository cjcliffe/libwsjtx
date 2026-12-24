/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <math.h>
#include <wsjtx/complex.h>

static int fails = 0;

static void check(const char *name, float got, float want)
{
    if (fabsf(got - want) > 1e-6f) {
        printf("FAIL %s: got %f want %f\n", name, got, want);
        fails++;
    }
}

int main(void)
{
    wsjtx_complex_f a = { 1.0f, 2.0f };
    wsjtx_complex_f b = { 3.0f, 4.0f };
    wsjtx_complex_f c;

    c = wsjtx_cadd(a, b);
    check("add.re", c.re, 4.0f);
    check("add.im", c.im, 6.0f);
    c = wsjtx_csub(b, a);
    check("sub.re", c.re, 2.0f);
    check("sub.im", c.im, 2.0f);
    c = wsjtx_cmul(a, b);
    check("mul.re", c.re, -5.0f);
    check("mul.im", c.im, 10.0f);
    c = wsjtx_cconj(b);
    check("conj.re", c.re, 3.0f);
    check("conj.im", c.im, -4.0f);
    c = wsjtx_cscale(a, 2.0f);
    check("scale.re", c.re, 2.0f);
    check("scale.im", c.im, 4.0f);
    check("abs2", wsjtx_cabs2(b), 25.0f);
    check("abs", wsjtx_cabs(b), 5.0f);

    if (fails == 0)
        printf("complex: all checks passed\n");
    return fails != 0;
}
