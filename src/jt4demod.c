/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt4demod.h>

/* Coherent demodulator ported from WSJT-X lib/decode4.f90
 * (the per-width mixing loop). */

void wsjtx_jt4demod_demod(const float *dat, int npts,
    float dtx, int nfqso, float flip, int mode4, int ich,
    float *sym)
{
    static const int nch[7] = { 1, 2, 4, 9, 18, 36, 72 };
    double twopi = 8.0 * atan(1.0);
    double dt = 2.0 / 11025.0;
    double df = 11025.0 / 2520.0;
    float fac2 = 1.0e-8f * sqrtf((float)mode4);
    float amp = 15.0f;
    int nchips, nspchip, istart, k, j, nc, i;

    if (ich < 1)
        ich = 1;
    if (ich > 7)
        ich = 7;
    {
        float t = dtx + 0.8f;

        istart = (int)round((double)t / dt);
    }
    if (istart < 0)
        istart = 0;
    nchips = nch[ich - 1];
    if (nchips > 70)
        nchips = 70;
    nspchip = 1260 / nchips;
    k = istart;
    for (j = 1; j <= WSJTX_JT4DEMOD_NSYM; j++) {
        double f0, dphi, dphi1, phi, phi1;
        /* f1 is implicit-real upstream while f0 is
         * double; the rounding is load-bearing. */
        float f1;
        float sq0 = 0.0f, sq1 = 0.0f;
        int np = wsjtx_jt4code_npr[j - 1];

        if (flip > 0.0f) {
            f0 = (double)nfqso + (double)(np * mode4) * df;
            f1 = (float)((double)nfqso +
                (double)((2 + np) * mode4) * df);
        } else {
            f0 = (double)nfqso +
                (double)((1 - np) * mode4) * df;
            f1 = (float)((double)nfqso +
                (double)((3 - np) * mode4) * df);
        }
        dphi = twopi * dt * f0;
        dphi1 = twopi * dt * (double)f1;
        for (nc = 1; nc <= nchips; nc++) {
            double c0re = 0.0, c0im = 0.0;
            double c1re = 0.0, c1im = 0.0;

            phi = 0.0;
            phi1 = 0.0;
            for (i = 1; i <= nspchip; i++) {
                double czre, czim, c1zre, c1zim;

                k++;
                phi += dphi;
                phi1 += dphi1;
                czre = cos(phi);
                czim = -sin(phi);
                c1zre = cos(phi1);
                c1zim = -sin(phi1);
                if (k <= npts) {
                    double dk = (double)dat[k - 1];

                    c0re += dk * czre;
                    c0im += dk * czim;
                    c1re += dk * c1zre;
                    c1im += dk * c1zim;
                }
            }
            {
                float r0 = (float)c0re, q0 = (float)c0im;
                float r1 = (float)c1re, q1 = (float)c1im;

                sq0 += r0 * r0 + q0 * q0;
                sq1 += r1 * r1 + q1 * q1;
            }
        }
        sq0 = fac2 * sq0;
        sq1 = fac2 * sq1;
        sym[j - 1] = amp * (sq1 - sq0);
    }
}
