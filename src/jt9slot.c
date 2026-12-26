/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt65sync.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9decode.h>
#include <wsjtx/jt9demod.h>
#include <wsjtx/jt9slot.h>
#include <wsjtx/jt9sync.h>

/* Slot driver ported from WSJT-X lib/jt9_decode.f90 and
 * the jt9.f90 disk path (wsjtx 967c85a). Counters, the
 * unused gated sync integer, and the unread schk limit
 * stay out; the npts8 block length rides the fixed
 * upstream value. The wideband path ports decode9w.f90,
 * sync9w.f90, smo.f90, lorentzian.f90, fchisq0.f90, and
 * softsym9w.f90. Upstream passes an expression for the
 * wideband time offset, so decoders report dt zero;
 * uninitialized smooth scratch reads fresh-stack zeros
 * in single-shot use and is zeroed here. */

struct wsjtx_jt9slot {
    wsjtx_jt65code_t *code;
    wsjtx_jt9sync_t *sync;
    wsjtx_jt9demod_t *demod;
    wsjtx_jt9decode_t *decode;
    wsjtx_fft_t *plan_w;
    float *ss;
    float *ccfred;
    float *red2;
    float *wx;
    wsjtx_complex_f *wcx;
};

/* Sync half-symbol locs and symbol flags, zero-based. */
static const int jt9_ii2[WSJTX_JT9SYNC_NSYNC] = {
    0, 2, 8, 18, 30, 44, 64, 68,
    100, 102, 108, 118, 130, 144, 164, 168
};
static const int jt9_ii[WSJTX_JT9SYNC_NSYNC] = {
    0, 1, 4, 9, 15, 22, 32, 34, 50, 51, 54, 59, 65, 72, 82, 84
};
static const int jt9_isync[WSJTX_JT9_NSYM] = {
    1, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 1,
    0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 1
};

wsjtx_jt9slot_t *wsjtx_jt9slot_alloc(void)
{
    wsjtx_jt9slot_t *s =
        (wsjtx_jt9slot_t *)malloc(sizeof(*s));

    if (s == NULL)
        return NULL;
    s->code = NULL;
    s->sync = NULL;
    s->demod = NULL;
    s->decode = NULL;
    s->plan_w = NULL;
    s->ss = NULL;
    s->ccfred = NULL;
    s->red2 = NULL;
    s->wx = NULL;
    s->wcx = NULL;
    s->code = wsjtx_jt65code_alloc();
    s->sync = wsjtx_jt9sync_alloc();
    s->demod = wsjtx_jt9demod_alloc();
    s->decode = wsjtx_jt9decode_alloc();
    s->plan_w = wsjtx_fft_alloc(6912);
    s->ss = (float *)malloc((size_t)WSJTX_JT9SYNC_NHSYM *
        WSJTX_JT9SYNC_NSMAX * sizeof(float));
    s->ccfred = (float *)malloc(
        (size_t)WSJTX_JT9SYNC_NSMAX * sizeof(float));
    s->red2 = (float *)malloc(
        (size_t)WSJTX_JT9SYNC_NSMAX * sizeof(float));
    s->wx = (float *)malloc((size_t)6912 * sizeof(float));
    s->wcx = (wsjtx_complex_f *)malloc(
        (size_t)3457 * sizeof(*s->wcx));
    if (s->code == NULL || s->sync == NULL ||
        s->demod == NULL || s->decode == NULL ||
        s->plan_w == NULL || s->ss == NULL ||
        s->ccfred == NULL || s->red2 == NULL ||
        s->wx == NULL || s->wcx == NULL) {
        wsjtx_jt9slot_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_jt9slot_free(wsjtx_jt9slot_t *s)
{
    if (s == NULL)
        return;
    wsjtx_jt65code_free(s->code);
    wsjtx_jt9sync_free(s->sync);
    wsjtx_jt9demod_free(s->demod);
    wsjtx_jt9decode_free(s->decode);
    wsjtx_fft_free(s->plan_w);
    free(s->ss);
    free(s->ccfred);
    free(s->red2);
    free(s->wx);
    free(s->wcx);
    free(s);
}

/* Boxcar smooth x into y, then copy back with zeroed
 * edges. */
static void jt9_smo(float *x, int npts, float *y, int nadd)
{
    int nh = nadd / 2;
    int i, j;

    for (i = nh; i < npts - nh; i++) {
        float sum = 0.0f;

        for (j = -nh; j <= nh; j++)
            sum += x[i + j];
        y[i] = sum;
    }
    for (i = 0; i < npts; i++)
        x[i] = y[i];
    for (i = 0; i < nh; i++)
        x[i] = 0.0f;
    for (i = npts - nh; i < npts; i++)
        x[i] = 0.0f;
}

/* Wideband sync search over one-based bins ia..ib.
 * Smooths the spectra in place. ccfblue takes 28
 * entries indexed by lag + 9. */
static void jt9_sync9w(float *ss, int nzhsym, int lag1,
    int lag2, int ia, int ib, float *ccfred, float *ccfblue,
    int *ipkbest, int *lagpk, int nadd)
{
    float sa[WSJTX_JT9SYNC_NSMAX];
    float sb[WSJTX_JT9SYNC_NSMAX];
    float ss1[WSJTX_JT9SYNC_NHSYM];
    float ss1save[WSJTX_JT9SYNC_NHSYM];
    float sbest = 0.0f;
    int ipk = 0;
    int j, i, lag;

    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++) {
        sa[i] = 0.0f;
        sb[i] = 0.0f;
    }
    for (j = 0; j < WSJTX_JT9SYNC_NHSYM; j++) {
        ss1[j] = 0.0f;
        ss1save[j] = 0.0f;
    }
    for (j = 0; j < nzhsym; j++) {
        for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
            sa[i] = ss[(size_t)j * WSJTX_JT9SYNC_NSMAX + i];
        jt9_smo(sa, WSJTX_JT9SYNC_NSMAX, sb, nadd);
        jt9_smo(sb, WSJTX_JT9SYNC_NSMAX, sa, nadd);
        for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
            ss[(size_t)j * WSJTX_JT9SYNC_NSMAX + i] = sa[i];
    }
    *ipkbest = 0;
    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
        ccfred[i] = 0.0f;
    for (i = ia; i <= ib; i++) {
        float xmed, smax = 0.0f;

        for (j = 0; j < WSJTX_JT9SYNC_NHSYM; j++)
            ss1[j] = ss[(size_t)j * WSJTX_JT9SYNC_NSMAX +
                i - 1];
        xmed = wsjtx_jt65sync_pctile(ss1, nzhsym, 50);
        for (j = 0; j < WSJTX_JT9SYNC_NHSYM; j++)
            ss1[j] = ss1[j] / xmed - 1.0f;
        for (lag = lag1; lag <= lag2; lag++) {
            float sum1 = 0.0f;

            for (j = 0; j < WSJTX_JT9SYNC_NSYNC; j++) {
                int k = jt9_ii2[j] + lag;

                if (k >= 0 && k < nzhsym)
                    sum1 += ss1[k];
            }
            if (sum1 > smax) {
                smax = sum1;
                ipk = i;
            }
        }
        ccfred[i - 1] = smax;
        if (smax > sbest) {
            int k;

            sbest = smax;
            *ipkbest = ipk;
            for (k = 0; k < WSJTX_JT9SYNC_NHSYM; k++)
                ss1save[k] = ss1[k];
        }
    }
    {
        float xmed = wsjtx_jt65sync_pctile(ccfred + ia - 1,
            ib - ia + 1, 50);

        if (xmed <= 0.0f)
            xmed = 1.0f;
        for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
            ccfred[i] /= xmed;
    }
    for (j = 0; j < WSJTX_JT9SYNC_NHSYM; j++)
        ss1[j] = ss1save[j];
    {
        float smax = 0.0f;

        *lagpk = lag1;
        for (lag = lag1; lag <= lag2; lag++) {
            float sum1 = 0.0f;

            for (j = 0; j < WSJTX_JT9SYNC_NSYNC; j++) {
                int k = jt9_ii2[j] + lag;

                if (k >= 0 && k < nzhsym)
                    sum1 += ss1[k];
            }
            ccfblue[lag + 9] = sum1;
            if (sum1 > smax) {
                smax = sum1;
                *lagpk = lag;
            }
        }
    }
    if (*lagpk == -9)
        *lagpk = -8;
    if (*lagpk == 18)
        *lagpk = 17;
}

/* Lorentzian fit residual over one-based x positions. */
static float jt9_fchisq0(const float *y, int npts,
    const float *a)
{
    float chisq = 0.0f;
    int i;

    for (i = 1; i <= npts; i++) {
        float x = (float)i;
        float z = (x - a[2]) / (0.5f * a[3]);
        float yfit = a[0];
        float d;

        if (fabsf(z) < 3.0f) {
            d = 1.0f + z * z;
            yfit = a[0] + a[1] * (1.0f / d - 0.1f);
        }
        d = y[i - 1] - yfit;
        chisq += d * d;
    }
    return chisq;
}

/* Fit baseline, amplitude, center, width, and residual. */
static void jt9_lorentzian(const float *y, int npts, float *a)
{
    float deltaa[4] = { 0.1f, 0.1f, 1.0f, 1.0f };
    float chisqr = 0.0f, chisqr0 = 1.0e6f;
    float ymax = -1.0e30f, base, stest, ssum, ww, width, t;
    int ipk = 0;
    int i, iter, j;

    for (i = 0; i < 5; i++)
        a[i] = 0.0f;
    for (i = 1; i <= npts; i++) {
        if (y[i - 1] > ymax) {
            ymax = y[i - 1];
            ipk = i;
        }
    }
    base = 0.0f;
    for (i = 0; i < 20; i++)
        base += y[i];
    for (i = npts - 20; i < npts; i++)
        base += y[i];
    base /= 40.0f;
    stest = ymax - 0.5f * (ymax - base);
    ssum = y[ipk - 1];
    for (i = 1; i <= 50; i++) {
        if (ipk + i > npts)
            break;
        if (y[ipk + i - 1] < stest)
            break;
        ssum += y[ipk + i - 1];
    }
    for (i = 1; i <= 50; i++) {
        if (ipk - i < 1)
            break;
        if (y[ipk - i - 1] < stest)
            break;
        ssum += y[ipk - i - 1];
    }
    ww = ssum / y[ipk - 1];
    width = 2.0f;
    t = ww * ww - 5.67f;
    if (t > 0.0f)
        width = sqrtf(t);
    a[0] = base;
    a[1] = ymax - base;
    a[2] = (float)ipk;
    a[3] = width;
    for (iter = 1; iter <= 5; iter++) {
        for (j = 0; j < 4; j++) {
            float chisq1, chisq2, chisq3, fn = 0.0f, delta, tmp;

            chisq1 = jt9_fchisq0(y, npts, a);
            delta = deltaa[j];
            for (;;) {
                a[j] += delta;
                chisq2 = jt9_fchisq0(y, npts, a);
                if (chisq2 != chisq1)
                    break;
            }
            if (chisq2 > chisq1) {
                delta = -delta;
                a[j] += delta;
                tmp = chisq1;
                chisq1 = chisq2;
                chisq2 = tmp;
            }
            for (;;) {
                fn += 1.0f;
                a[j] += delta;
                chisq3 = jt9_fchisq0(y, npts, a);
                if (chisq3 >= chisq2)
                    break;
                chisq1 = chisq2;
                chisq2 = chisq3;
            }
            delta = delta * (1.0f / (1.0f + (chisq1 - chisq2) /
                (chisq3 - chisq2)) + 0.5f);
            a[j] -= delta;
            deltaa[j] = deltaa[j] * fn / 3.0f;
        }
        chisqr = jt9_fchisq0(y, npts, a);
        if (chisqr / chisqr0 > 0.99f)
            break;
        chisqr0 = chisqr;
    }
    a[4] = chisqr;
}

/* Wideband soft symbols from per-symbol spectra. Reads
 * past npts zero-fill; upstream always feeds full
 * captures. sym takes 206 entries. */
static void jt9_softsym9w(wsjtx_jt9slot_t *s, const int16_t *id2,
    int npts, float xdt0, float f0, float width, int nsubmode,
    float *xdt1, float *snrdb, int8_t *sym)
{
    float df = 12000.0f / 6912.0f;
    float s2[9][85];
    float s3[8][69];
    float sv[1728];
    float ave, sig, ss, smax, xmed, dtone;
    int8_t scr[WSJTX_JT9_NSOFT];
    int i0a = (int)fmaxf(1.0f, (xdt0 - 1.0f) * 12000.0f);
    int i0b = (int)((xdt0 + 1.0f) * 12000.0f);
    int k1 = (int)roundf((f0 - 0.5f * width) / df);
    int k2 = (int)roundf((f0 + 0.5f * width) / df);
    int i0pk = 1;
    int m0 = 3;
    int i0, j, k, i, m, n;

    if (k1 < 1)
        k1 = 1;
    if (k2 > 1728)
        k2 = 1728;
    smax = 0.0f;
    for (i = 0; i < WSJTX_JT9DEMOD_NSOFT; i++)
        sym[i] = 0;
    for (i0 = i0a; i0 <= i0b; i0 += 432) {
        float ssum = 0.0f;

        for (k = 0; k < 1728; k++)
            sv[k] = 0.0f;
        for (j = 0; j < WSJTX_JT9SYNC_NSYNC; j++) {
            int ia = i0 + jt9_ii[j] * 6912;

            for (n = 0; n < 6912; n++) {
                int src = ia + n;

                s->wx[n] = 0.0f;
                if (src >= 1 && src <= npts)
                    s->wx[n] = 1.0e-6f * id2[src - 1];
            }
            wsjtx_fft_forward(s->plan_w, s->wx, s->wcx);
            for (k = 1; k <= 1728; k++)
                sv[k - 1] += wsjtx_cabs2(s->wcx[k]);
        }
        for (k = k1; k <= k2; k++)
            ssum += sv[k - 1];
        if (ssum > smax) {
            smax = ssum;
            i0pk = i0;
        } else if (ssum < 0.7f * smax) {
            break;
        }
    }
    *xdt1 = (i0pk - 1) / 12000.0f;
    m = 0;
    for (j = 1; j <= WSJTX_JT9_NSYM; j++) {
        int ia = i0pk + (j - 1) * 6912;

        for (n = 0; n < 6912; n++) {
            int src = ia + n;

            s->wx[n] = 0.0f;
            if (src >= 1 && src <= npts)
                s->wx[n] = 1.0e-6f * id2[src - 1];
        }
        wsjtx_fft_forward(s->plan_w, s->wx, s->wcx);
        for (k = 1; k <= 1728; k++)
            sv[k - 1] = wsjtx_cabs2(s->wcx[k]);
        dtone = df * (1 << nsubmode);
        for (i = 0; i <= 8; i++) {
            float f = f0 + i * dtone;
            float sk = 0.0f;

            k1 = (int)roundf((f - 0.5f * width) / df);
            if (k1 < 1)
                k1 = 1;
            k2 = (int)roundf((f + 0.5f * width) / df);
            if (k2 > 1728)
                k2 = 1728;
            for (k = k1; k <= k2; k++)
                sk += sv[k - 1];
            s2[i][j - 1] = sk;
        }
        if (jt9_isync[j - 1] == 0) {
            m++;
            for (i = 0; i < 8; i++)
                s3[i][m - 1] = s2[i + 1][j - 1];
        }
    }
    ss = 0.0f;
    sig = 0.0f;
    for (j = 0; j < WSJTX_JT9_NDATA; j++) {
        smax = 0.0f;
        for (i = 0; i < 8; i++) {
            if (s3[i][j] > smax)
                smax = s3[i][j];
            ss += s3[i][j];
        }
        sig += smax;
        ss -= smax;
    }
    ave = ss / (69.0f * 7.0f);
    xmed = wsjtx_jt65sync_pctile(&s2[0][0], 9 * 85, 35);
    for (j = 0; j < WSJTX_JT9_NDATA; j++) {
        for (i = 0; i < 8; i++)
            s3[i][j] /= ave;
    }
    sig /= 69.0f;
    *snrdb = wsjtx_jt65sync_db(sig / xmed) - 28.0f;
    k = 0;
    for (j = 0; j < WSJTX_JT9_NDATA; j++) {
        for (m = m0 - 1; m >= 0; m--) {
            float r1, r0;
            int i4;

            if (m == 2) {
                r1 = s3[4][j];
                if (s3[5][j] > r1)
                    r1 = s3[5][j];
                if (s3[6][j] > r1)
                    r1 = s3[6][j];
                if (s3[7][j] > r1)
                    r1 = s3[7][j];
                r0 = s3[0][j];
                if (s3[1][j] > r0)
                    r0 = s3[1][j];
                if (s3[2][j] > r0)
                    r0 = s3[2][j];
                if (s3[3][j] > r0)
                    r0 = s3[3][j];
            } else if (m == 1) {
                r1 = s3[2][j];
                if (s3[3][j] > r1)
                    r1 = s3[3][j];
                if (s3[4][j] > r1)
                    r1 = s3[4][j];
                if (s3[5][j] > r1)
                    r1 = s3[5][j];
                r0 = s3[0][j];
                if (s3[1][j] > r0)
                    r0 = s3[1][j];
                if (s3[6][j] > r0)
                    r0 = s3[6][j];
                if (s3[7][j] > r0)
                    r0 = s3[7][j];
            } else {
                r1 = s3[1][j];
                if (s3[2][j] > r1)
                    r1 = s3[2][j];
                if (s3[4][j] > r1)
                    r1 = s3[4][j];
                if (s3[7][j] > r1)
                    r1 = s3[7][j];
                r0 = s3[0][j];
                if (s3[3][j] > r0)
                    r0 = s3[3][j];
                if (s3[5][j] > r0)
                    r0 = s3[5][j];
                if (s3[6][j] > r0)
                    r0 = s3[6][j];
            }
            i4 = (int)roundf(10.0f * (r1 - r0));
            if (i4 < -127)
                i4 = -127;
            if (i4 > 127)
                i4 = 127;
            scr[k] = (int8_t)i4;
            k++;
        }
    }
    wsjtx_jt9code_interleave9(scr, 0, sym);
}

/* Wideband single decode. Fires the callback exactly
 * once, even on erasure. */
static void jt9_decode9w(wsjtx_jt9slot_t *s, const int16_t *id2,
    int npts, int nfqso, int ntol, int nsubmode, float *ccfred,
    wsjtx_jt9slot_cb cb, void *ctx)
{
    float df = 12000.0f / 16384.0f;
    float ccfblue[28];
    float a[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float tstep = 6912.0f * 0.5f / 12000.0f;
    float sync = 0.0f, xdt0 = 0.0f, f0 = 0.0f, snrdb;
    float xdt1;
    int8_t sym[WSJTX_JT9DEMOD_NSOFT];
    char msg[23];
    int ia = (int)roundf((nfqso - ntol) / df);
    int ib = (int)roundf((nfqso + ntol) / df);
    int lag1 = -(int)(2.5f / tstep + 0.9999f);
    int lag2 = (int)(5.0f / tstep + 0.9999f);
    int limit = 10000, nlim, nsnr, ipk, lagpk, iter, i;

    if (ia < 1)
        ia = 1;
    if (ib > WSJTX_JT9SYNC_NSMAX)
        ib = WSJTX_JT9SYNC_NSMAX;
    for (iter = 1; iter <= 2; iter++) {
        float base, rms, tot = 0.0f, sq = 0.0f;
        int nadd = 3, ns = 0;

        if (iter == 2)
            nadd = 2 * (int)roundf(0.375f * a[3]) + 1;
        jt9_sync9w(s->ss, WSJTX_JT9SYNC_NHSYM, lag1, lag2, ia,
            ib, ccfred, ccfblue, &ipk, &lagpk, nadd);
        for (i = -9; i <= 18; i++) {
            if (abs(i - lagpk) > 3) {
                tot += ccfblue[i + 9];
                sq += ccfblue[i + 9] * ccfblue[i + 9];
                ns++;
            }
        }
        base = tot / ns;
        rms = sqrtf(sq / ns - base * base);
        sync = (ccfblue[lagpk + 9] - base) / rms;
        xdt0 = lagpk * tstep;
        jt9_lorentzian(ccfred + ia - 1, ib - ia + 1, a);
        f0 = (ia + a[2]) * df;
    }
    jt9_softsym9w(s, id2, npts, xdt0, f0, a[3] * df, nsubmode,
        &xdt1, &snrdb, sym);
    (void)xdt1;
    nsnr = (int)roundf(snrdb);
    wsjtx_jt9decode_jt9fano(s->decode, s->code, sym, limit,
        &nlim, msg);
    (void)nlim;
    if (cb != NULL)
        cb(ctx, sync, nsnr, 0.0f, f0, 0, msg);
}

int wsjtx_jt9slot_decode(wsjtx_jt9slot_t *s, const int16_t *id2,
    int npts, const wsjtx_jt9slot_opts_t *opts,
    wsjtx_jt9slot_cb cb, void *ctx)
{
    static const int nsps = 6912;
    float df3 = 1500.0f / 2048.0f;
    float tstep = 0.5f * nsps / 12000.0f;
    int done[WSJTX_JT9SYNC_NSMAX];
    int ccfok[WSJTX_JT9SYNC_NSMAX];
    int nf0 = 0, nf1, ia, ib, lag1, lag2, ipk, nhsym;
    int nsps8 = nsps / 8;
    float df8 = 1500.0f / nsps8;
    float dblim = wsjtx_jt65sync_db(864.0f / nsps8) - 26.2f;
    int ia1 = 1, ib1 = 1, nqd, newdat = 1, i;

    if (npts < 8 * WSJTX_JT9SLOT_NPTS8)
        return -1;
    if (opts->nmode != 9 && opts->nmode != 65 + 9)
        return -1;
    for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
        done[i] = 0;
    nf1 = opts->nfa;
    if (opts->nmode == 65 + 9)
        nf1 = opts->nfsplit;
    ia = (int)roundf((nf1 - nf0) / df3);
    if (ia < 1)
        ia = 1;
    ib = (int)roundf((opts->nfb - nf0) / df3);
    if (ib > WSJTX_JT9SYNC_NSMAX)
        ib = WSJTX_JT9SYNC_NSMAX;
    lag1 = -(int)(2.5f / tstep + 0.9999f);
    lag2 = (int)(5.0f / tstep + 0.9999f);
    nhsym = wsjtx_jt9sync_spectra(s->sync, id2, npts, nsps, 0,
        s->ss);
    for (i = nhsym * WSJTX_JT9SYNC_NSMAX;
        i < WSJTX_JT9SYNC_NHSYM * WSJTX_JT9SYNC_NSMAX; i++)
        s->ss[i] = 0.0f;
    if (opts->nmode == 9 && opts->nsubmode >= 1) {
        jt9_decode9w(s, id2, npts, opts->nfqso, opts->ntol,
            opts->nsubmode, s->ccfred, cb, ctx);
        return 0;
    }
    wsjtx_jt9sync_search(s->ss, nhsym, lag1, lag2, ia, ib,
        s->ccfred, s->red2, &ipk);
    for (nqd = 1; nqd >= 0; nqd--) {
        int limit = 5000;
        float ccflim = 3.0f, red2lim = 1.6f;
        float fgood = 0.0f;
        int nfa1, nfb1;

        if ((opts->ndepth & 7) == 2) {
            limit = 10000;
            ccflim = 2.7f;
        }
        if ((opts->ndepth & 7) == 3 || nqd == 1) {
            limit = 30000;
            ccflim = 2.5f;
        }
        if (opts->nagain != 0) {
            limit = 100000;
            ccflim = 2.4f;
        }
        for (i = 0; i < WSJTX_JT9SYNC_NSMAX; i++)
            ccfok[i] = 0;
        if (nqd == 1) {
            nfa1 = opts->nfqso - opts->ntol;
            nfb1 = opts->nfqso + opts->ntol;
            ia = (int)roundf((nfa1 - nf0) / df3);
            if (ia < 1)
                ia = 1;
            ib = (int)roundf((nfb1 - nf0) / df3);
            if (ib > WSJTX_JT9SYNC_NSMAX)
                ib = WSJTX_JT9SYNC_NSMAX;
            for (i = ia; i <= ib; i++) {
                ccfok[i - 1] = s->ccfred[i - 1] > ccflim - 2.0f &&
                    s->red2[i - 1] > red2lim - 1.0f;
            }
            ia1 = ia;
            ib1 = ib;
        } else {
            nfa1 = nf1;
            nfb1 = opts->nfb;
            ia = (int)roundf((nfa1 - nf0) / df3);
            if (ia < 1)
                ia = 1;
            ib = (int)roundf((nfb1 - nf0) / df3);
            if (ib > WSJTX_JT9SYNC_NSMAX)
                ib = WSJTX_JT9SYNC_NSMAX;
            for (i = ia; i <= ib; i++) {
                ccfok[i - 1] = s->ccfred[i - 1] > ccflim &&
                    s->red2[i - 1] > red2lim;
            }
            for (i = ia1; i <= ib1; i++)
                ccfok[i - 1] = 0;
        }
        for (i = ia; i <= ib; i++) {
            float f = (i - 1) * df3;

            if (done[i - 1] || !ccfok[i - 1])
                continue;
            if (nqd != 1 &&
                (s->ccfred[i - 1] < ccflim ||
                    fabsf(f - fgood) <= 10.0f * df8))
                continue;
            {
                float fpk = nf0 + df3 * (i - 1);
                float syncpk, snrdb, xdt, freq, drift, a3, schk;
                float sync;
                int8_t sym[WSJTX_JT9DEMOD_NSOFT];
                char msg[23];
                int nlim, rc, nsnr, ndrift, iaa, ibb, k;

                rc = wsjtx_jt9demod_softsym(s->demod, id2,
                    WSJTX_JT9SLOT_NPTS8, nsps8, &newdat, fpk,
                    &syncpk, &snrdb, &xdt, &freq, &drift, &a3,
                    &schk, sym);
                if (rc != 0)
                    continue;
                sync = (syncpk + 1.0f) / 4.0f;
                if (nqd == 1 && (sync < 0.5f || schk < 1.0f))
                    continue;
                if (nqd != 1 && (sync < 1.0f || schk < 1.5f))
                    continue;
                wsjtx_jt9decode_jt9fano(s->decode, s->code,
                    sym, limit, &nlim, msg);
                if (sync < 0.0f || snrdb < dblim - 2.0f)
                    sync = 0.0f;
                nsnr = (int)roundf(snrdb);
                ndrift = (int)roundf(drift / df3);
                for (k = 0; k < 22; k++) {
                    if (msg[k] != ' ')
                        break;
                }
                if (k == 22)
                    continue;
                if (cb != NULL) {
                    cb(ctx, sync, nsnr, xdt, freq, ndrift,
                        msg);
                }
                iaa = i - 1 < 1 ? 1 : i - 1;
                ibb = i + 22 > WSJTX_JT9SYNC_NSMAX ?
                    WSJTX_JT9SYNC_NSMAX : i + 22;
                fgood = f;
                for (k = iaa; k <= ibb; k++) {
                    ccfok[k - 1] = 0;
                    done[k - 1] = 1;
                }
            }
        }
        if (opts->nagain != 0)
            break;
    }
    return 0;
}
