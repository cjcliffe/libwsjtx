/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <wsjtx/wsprdemod.h>

/* Demodulation absorbed from WSJT-X lib/wsprd/wsprd.c.
 * Modes below are the sync search shapes; the uncalled
 * soft-symbol mode of the original stays out. */

static const unsigned char wspr_pr3[162] = {
    1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0,
    1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0,
    0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1,
    0, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 0,
    1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1,
    1, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1,
    0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1,
    1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0,
    0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0
};

static void wspr_sync_pass(const float *id, const float *qd,
    long np, float *f1, int ifmin, int ifmax, float fstep,
    int *shift1, int lagmin, int lagmax, int lagstep,
    float *drift1, float *sync, int mode)
{
    float fplast = -10000.0f;
    const float dt = (float)(1.0 / 375.0);
    const float df = (float)(375.0 / 256.0);
    const float pi = (float)3.14159265358979323846;
    float twopidt;
    float df15 = (float)(df * 1.5);
    float df05 = (float)(df * 0.5);
    int i, j, k, lag;
    float i0[162], q0[162], i1[162], q1[162];
    float i2[162], q2[162], i3[162], q3[162];
    float p0, p1, p2, p3, cmet, totp, syncmax;
    float c0[256], s0[256], c1[256], s1[256];
    float c2[256], s2[256], c3[256], s3[256];
    float dphi0, cdphi0, sdphi0, dphi1, cdphi1, sdphi1;
    float dphi2, cdphi2, sdphi2, dphi3, cdphi3, sdphi3;
    float f0 = 0.0f, fp, ss, fbest = 0.0f;
    int best_shift = 0, ifreq;

    syncmax = -1e30f;
    if (mode == 0) {
        ifmin = 0;
        ifmax = 0;
        fstep = 0.0f;
        f0 = *f1;
    }
    if (mode == 1) {
        lagmin = *shift1;
        lagmax = *shift1;
        f0 = *f1;
    }
    twopidt = 2 * pi * dt;
    for (ifreq = ifmin; ifreq <= ifmax; ifreq++) {
        f0 = *f1 + ifreq * fstep;
        for (lag = lagmin; lag <= lagmax; lag = lag + lagstep) {
            ss = 0.0f;
            totp = 0.0f;
            for (i = 0; i < 162; i++) {
                fp = (float)(f0 + (*drift1 / 2.0) *
                    ((float)i - 81.0) / 81.0);
                if (i == 0 || (fp != fplast)) {
                    dphi0 = twopidt * (fp - df15);
                    cdphi0 = (float)cos(dphi0);
                    sdphi0 = (float)sin(dphi0);
                    dphi1 = twopidt * (fp - df05);
                    cdphi1 = (float)cos(dphi1);
                    sdphi1 = (float)sin(dphi1);
                    dphi2 = twopidt * (fp + df05);
                    cdphi2 = (float)cos(dphi2);
                    sdphi2 = (float)sin(dphi2);
                    dphi3 = twopidt * (fp + df15);
                    cdphi3 = (float)cos(dphi3);
                    sdphi3 = (float)sin(dphi3);
                    c0[0] = 1;
                    s0[0] = 0;
                    c1[0] = 1;
                    s1[0] = 0;
                    c2[0] = 1;
                    s2[0] = 0;
                    c3[0] = 1;
                    s3[0] = 0;
                    for (j = 1; j < 256; j++) {
                        c0[j] = c0[j - 1] * cdphi0 -
                            s0[j - 1] * sdphi0;
                        s0[j] = c0[j - 1] * sdphi0 +
                            s0[j - 1] * cdphi0;
                        c1[j] = c1[j - 1] * cdphi1 -
                            s1[j - 1] * sdphi1;
                        s1[j] = c1[j - 1] * sdphi1 +
                            s1[j - 1] * cdphi1;
                        c2[j] = c2[j - 1] * cdphi2 -
                            s2[j - 1] * sdphi2;
                        s2[j] = c2[j - 1] * sdphi2 +
                            s2[j - 1] * cdphi2;
                        c3[j] = c3[j - 1] * cdphi3 -
                            s3[j - 1] * sdphi3;
                        s3[j] = c3[j - 1] * sdphi3 +
                            s3[j - 1] * cdphi3;
                    }
                    fplast = fp;
                }
                i0[i] = 0.0f;
                q0[i] = 0.0f;
                i1[i] = 0.0f;
                q1[i] = 0.0f;
                i2[i] = 0.0f;
                q2[i] = 0.0f;
                i3[i] = 0.0f;
                q3[i] = 0.0f;
                for (j = 0; j < 256; j++) {
                    k = lag + i * 256 + j;
                    if ((k > 0) && (k < np)) {
                        i0[i] = i0[i] + id[k] * c0[j] +
                            qd[k] * s0[j];
                        q0[i] = q0[i] - id[k] * s0[j] +
                            qd[k] * c0[j];
                        i1[i] = i1[i] + id[k] * c1[j] +
                            qd[k] * s1[j];
                        q1[i] = q1[i] - id[k] * s1[j] +
                            qd[k] * c1[j];
                        i2[i] = i2[i] + id[k] * c2[j] +
                            qd[k] * s2[j];
                        q2[i] = q2[i] - id[k] * s2[j] +
                            qd[k] * c2[j];
                        i3[i] = i3[i] + id[k] * c3[j] +
                            qd[k] * s3[j];
                        q3[i] = q3[i] - id[k] * s3[j] +
                            qd[k] * c3[j];
                    }
                }
                p0 = i0[i] * i0[i] + q0[i] * q0[i];
                p1 = i1[i] * i1[i] + q1[i] * q1[i];
                p2 = i2[i] * i2[i] + q2[i] * q2[i];
                p3 = i3[i] * i3[i] + q3[i] * q3[i];
                p0 = (float)sqrt(p0);
                p1 = (float)sqrt(p1);
                p2 = (float)sqrt(p2);
                p3 = (float)sqrt(p3);
                totp = totp + p0 + p1 + p2 + p3;
                cmet = (p1 + p3) - (p0 + p2);
                ss = (wspr_pr3[i] == 1) ? ss + cmet :
                    ss - cmet;
            }
            ss = ss / totp;
            if (ss > syncmax) {
                syncmax = ss;
                best_shift = lag;
                fbest = f0;
            }
        }
    }
    *sync = syncmax;
    *shift1 = best_shift;
    *f1 = fbest;
}

void wsjtx_wsprdemod_refine(const float *id, const float *qd,
    long np, float *f, int *shift, float *drift,
    float *sync, int ipass)
{
    float f1 = *f;
    int shift1 = *shift;
    float drift1 = *drift;
    float sync1 = *sync;
    float fstep;
    int ifmin, ifmax, lagmin, lagmax, lagstep;

    fstep = 0.0f;
    ifmin = 0;
    ifmax = 0;
    lagmin = shift1 - 128;
    lagmax = shift1 + 128;
    lagstep = 64;
    wspr_sync_pass(id, qd, np, &f1, ifmin, ifmax, fstep,
        &shift1, lagmin, lagmax, lagstep, &drift1, &sync1,
        0);
    fstep = 0.25f;
    ifmin = -2;
    ifmax = 2;
    wspr_sync_pass(id, qd, np, &f1, ifmin, ifmax, fstep,
        &shift1, lagmin, lagmax, lagstep, &drift1, &sync1,
        1);
    if (ipass < 2) {
        float driftp = (float)(drift1 + 0.5);
        float driftm = (float)(drift1 - 0.5);
        float syncp, syncm;

        fstep = 0.0f;
        ifmin = 0;
        ifmax = 0;
        wspr_sync_pass(id, qd, np, &f1, ifmin, ifmax, fstep,
            &shift1, lagmin, lagmax, lagstep, &driftp,
            &syncp, 1);
        wspr_sync_pass(id, qd, np, &f1, ifmin, ifmax, fstep,
            &shift1, lagmin, lagmax, lagstep, &driftm,
            &syncm, 1);
        if (syncp > sync1) {
            drift1 = driftp;
            sync1 = syncp;
        } else if (syncm > sync1) {
            drift1 = driftm;
            sync1 = syncm;
        }
    }
    if (sync1 > 0.10f) {
        lagmin = shift1 - 32;
        lagmax = shift1 + 32;
        lagstep = 16;
        wspr_sync_pass(id, qd, np, &f1, ifmin, ifmax, fstep,
            &shift1, lagmin, lagmax, lagstep, &drift1,
            &sync1, 0);
        fstep = 0.05f;
        ifmin = -2;
        ifmax = 2;
        wspr_sync_pass(id, qd, np, &f1, ifmin, ifmax, fstep,
            &shift1, lagmin, lagmax, lagstep, &drift1,
            &sync1, 1);
        *f = f1;
        *shift = shift1;
        *drift = drift1;
        *sync = sync1;
    }
}

void wsjtx_wsprdemod_detect(const float *id, const float *qd,
    long np, unsigned char *symbols, float f, int shift,
    float drift, int symfac, int blocksize, int bitmetric)
{
    float fplast = -10000.0f;
    const float dt = (float)(1.0 / 375.0);
    const float df = (float)(375.0 / 256.0);
    const float pi = (float)3.14159265358979323846;
    float twopidt;
    float df15 = (float)(df * 1.5);
    float df05 = (float)(df * 0.5);
    int i, j, k, lag, itone, ib, b, nblock, nseq, imask;
    float xi[512], xq[512];
    float is[4][162], qs[4][162], cf[4][162], sf[4][162];
    float cm, sm, cmp, smp;
    float p[512], fac, xm1, xm0;
    float c0[257], s0[257], c1[257], s1[257];
    float c2[257], s2[257], c3[257], s3[257];
    float dphi0, cdphi0, sdphi0, dphi1, cdphi1, sdphi1;
    float dphi2, cdphi2, sdphi2, dphi3, cdphi3, sdphi3;
    float f0, fp, fsum = 0.0f, f2sum = 0.0f, fsymb[162];
    int bitbybit = bitmetric;

    twopidt = 2 * pi * dt;
    f0 = f;
    lag = shift;
    nblock = blocksize;
    nseq = 1 << nblock;
    for (i = 0; i < 162; i++) {
        fp = (float)(f0 + (drift / 2.0) * ((float)i - 81.0) /
            81.0);
        if (i == 0 || (fp != fplast)) {
            dphi0 = twopidt * (fp - df15);
            cdphi0 = (float)cos(dphi0);
            sdphi0 = (float)sin(dphi0);
            dphi1 = twopidt * (fp - df05);
            cdphi1 = (float)cos(dphi1);
            sdphi1 = (float)sin(dphi1);
            dphi2 = twopidt * (fp + df05);
            cdphi2 = (float)cos(dphi2);
            sdphi2 = (float)sin(dphi2);
            dphi3 = twopidt * (fp + df15);
            cdphi3 = (float)cos(dphi3);
            sdphi3 = (float)sin(dphi3);
            c0[0] = 1;
            s0[0] = 0;
            c1[0] = 1;
            s1[0] = 0;
            c2[0] = 1;
            s2[0] = 0;
            c3[0] = 1;
            s3[0] = 0;
            for (j = 1; j < 257; j++) {
                c0[j] = c0[j - 1] * cdphi0 - s0[j - 1] *
                    sdphi0;
                s0[j] = c0[j - 1] * sdphi0 + s0[j - 1] *
                    cdphi0;
                c1[j] = c1[j - 1] * cdphi1 - s1[j - 1] *
                    sdphi1;
                s1[j] = c1[j - 1] * sdphi1 + s1[j - 1] *
                    cdphi1;
                c2[j] = c2[j - 1] * cdphi2 - s2[j - 1] *
                    sdphi2;
                s2[j] = c2[j - 1] * sdphi2 + s2[j - 1] *
                    cdphi2;
                c3[j] = c3[j - 1] * cdphi3 - s3[j - 1] *
                    sdphi3;
                s3[j] = c3[j - 1] * sdphi3 + s3[j - 1] *
                    cdphi3;
            }
            fplast = fp;
        }
        cf[0][i] = c0[256];
        sf[0][i] = s0[256];
        cf[1][i] = c1[256];
        sf[1][i] = s1[256];
        cf[2][i] = c2[256];
        sf[2][i] = s2[256];
        cf[3][i] = c3[256];
        sf[3][i] = s3[256];
        is[0][i] = 0.0f;
        qs[0][i] = 0.0f;
        is[1][i] = 0.0f;
        qs[1][i] = 0.0f;
        is[2][i] = 0.0f;
        qs[2][i] = 0.0f;
        is[3][i] = 0.0f;
        qs[3][i] = 0.0f;
        for (j = 0; j < 256; j++) {
            k = lag + i * 256 + j;
            if ((k > 0) && (k < np)) {
                is[0][i] = is[0][i] + id[k] * c0[j] +
                    qd[k] * s0[j];
                qs[0][i] = qs[0][i] - id[k] * s0[j] +
                    qd[k] * c0[j];
                is[1][i] = is[1][i] + id[k] * c1[j] +
                    qd[k] * s1[j];
                qs[1][i] = qs[1][i] - id[k] * s1[j] +
                    qd[k] * c1[j];
                is[2][i] = is[2][i] + id[k] * c2[j] +
                    qd[k] * s2[j];
                qs[2][i] = qs[2][i] - id[k] * s2[j] +
                    qd[k] * c2[j];
                is[3][i] = is[3][i] + id[k] * c3[j] +
                    qd[k] * s3[j];
                qs[3][i] = qs[3][i] - id[k] * s3[j] +
                    qd[k] * c3[j];
            }
        }
    }
    for (i = 0; i < 162; i = i + nblock) {
        for (j = 0; j < nseq; j++) {
            xi[j] = 0.0f;
            xq[j] = 0.0f;
            cm = 1;
            sm = 0;
            for (ib = 0; ib < nblock; ib++) {
                b = (j & (1 << (nblock - 1 - ib))) >>
                    (nblock - 1 - ib);
                itone = wspr_pr3[i + ib] + 2 * b;
                xi[j] = xi[j] + is[itone][i + ib] * cm +
                    qs[itone][i + ib] * sm;
                xq[j] = xq[j] + qs[itone][i + ib] * cm -
                    is[itone][i + ib] * sm;
                cmp = cf[itone][i + ib] * cm -
                    sf[itone][i + ib] * sm;
                smp = sf[itone][i + ib] * cm +
                    cf[itone][i + ib] * sm;
                cm = cmp;
                sm = smp;
            }
            p[j] = xi[j] * xi[j] + xq[j] * xq[j];
            p[j] = (float)sqrt(p[j]);
        }
        for (ib = 0; ib < nblock; ib++) {
            imask = 1 << (nblock - 1 - ib);
            xm1 = 0.0f;
            xm0 = 0.0f;
            for (j = 0; j < nseq; j++) {
                if ((j & imask) != 0) {
                    if (p[j] > xm1)
                        xm1 = p[j];
                }
                if ((j & imask) == 0) {
                    if (p[j] > xm0)
                        xm0 = p[j];
                }
            }
            fsymb[i + ib] = xm1 - xm0;
            if (bitbybit == 1) {
                fsymb[i + ib] = fsymb[i + ib] /
                    (xm1 > xm0 ? xm1 : xm0);
            }
        }
    }
    for (i = 0; i < 162; i++) {
        fsum = (float)(fsum + fsymb[i] / 162.0);
        f2sum = (float)(f2sum + fsymb[i] * fsymb[i] / 162.0);
    }
    fac = (float)sqrt(f2sum - fsum * fsum);
    for (i = 0; i < 162; i++) {
        fsymb[i] = symfac * fsymb[i] / fac;
        if (fsymb[i] > 127)
            fsymb[i] = 127.0f;
        if (fsymb[i] < -128)
            fsymb[i] = -128.0f;
        symbols[i] = (unsigned char)(fsymb[i] + 128);
    }
}

float wsjtx_wsprdemod_rms(const unsigned char *symbols)
{
    float sq = 0.0f;
    float y;
    int i;

    for (i = 0; i < 162; i++) {
        y = (float)symbols[i] - 128.0f;
        sq += y * y;
    }
    return (float)sqrt(sq / 162.0);
}
