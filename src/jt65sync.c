/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fft.h>
#include <wsjtx/jt65sync.h>

/* Synchronizing pattern from setup65. */
static const int nprc[WSJTX_JT65_NSYM] = {
    1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0,
    0, 1, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 1,
    0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1,
    0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1,
    0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1,
    1, 1, 1, 1, 1, 1
};

void wsjtx_jt65sync_setup(wsjtx_jt65sync_pattern_t *pat)
{
    int i, k, m, n, mr1, mr2, nsig;

    memset(pat, 0, sizeof(*pat));
    for (i = 0; i < WSJTX_JT65_NSYM; i++)
        pat->pr[i] = nprc[i] ? 1.0f : -1.0f;

    k = 0;
    mr1 = 0;
    mr2 = 0;
    for (i = 0; i < WSJTX_JT65_NSYM; i++) {
        if (pat->pr[i] < 0.0f) {
            pat->mdat[k] = i + 1;
            k++;
        } else {
            mr2 = i + 1;
            if (mr1 == 0)
                mr1 = i + 1;
        }
    }
    nsig = k;
    for (k = 0; k < nsig; k++) {
        m = pat->mdat[k] - 1;
        pat->mref[k][0] = mr1;
        for (n = 1; n <= 10; n++) {
            if (m >= n && pat->pr[m - n] > 0.0f) {
                pat->mref[k][0] = m - n + 1;
                break;
            }
        }
        pat->mref[k][1] = mr2;
        for (n = 1; n <= 10; n++) {
            if (m + n < WSJTX_JT65_NSYM && pat->pr[m + n] > 0.0f) {
                pat->mref[k][1] = m + n + 1;
                break;
            }
        }
    }

    k = 0;
    mr1 = 0;
    mr2 = 0;
    for (i = 0; i < WSJTX_JT65_NSYM; i++) {
        if (pat->pr[i] > 0.0f) {
            pat->mdat2[k] = i + 1;
            k++;
        } else {
            mr2 = i + 1;
            if (mr1 == 0)
                mr1 = i + 1;
        }
    }
    nsig = k;
    for (k = 0; k < nsig; k++) {
        m = pat->mdat2[k] - 1;
        pat->mref2[k][0] = mr1;
        for (n = 1; n <= 10; n++) {
            if (m >= n && pat->pr[m - n] < 0.0f) {
                pat->mref2[k][0] = m - n + 1;
                break;
            }
        }
        pat->mref2[k][1] = mr2;
        for (n = 1; n <= 10; n++) {
            if (m + n < WSJTX_JT65_NSYM && pat->pr[m + n] < 0.0f) {
                pat->mref2[k][1] = m + n + 1;
                break;
            }
        }
    }
}

void wsjtx_jt65sync_move(const float *x, float *y, int n)
{
    int i;

    for (i = 0; i < n; i++)
        y[i] = x[i];
}

float wsjtx_jt65sync_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

void wsjtx_jt65sync_peakup(float ym, float y0, float yp, float *dx)
{
    float b = (yp - ym) / 2.0f;
    float c = (yp + ym - 2.0f * y0) / 2.0f;

    *dx = -b / (2.0f * c);
}

void wsjtx_jt65sync_slope(float *y, int npts, float xpk)
{
    float sumw = 0.0f, sumx = 0.0f, sumy = 0.0f;
    float sumx2 = 0.0f, sumxy = 0.0f;
    float delta, a, b, sq, rms, x;
    int i;

    for (i = 0; i < npts; i++) {
        if (fabsf((i + 1) - xpk) > 4.0f) {
            sumw += 1.0f;
            x = (float)(i + 1);
            sumx += x;
            sumy += y[i];
            sumx2 += x * x;
            sumxy += x * y[i];
        }
    }
    delta = sumw * sumx2 - sumx * sumx;
    a = (sumx2 * sumy - sumx * sumxy) / delta;
    b = (sumw * sumxy - sumx * sumy) / delta;
    sq = 0.0f;
    for (i = 0; i < npts; i++) {
        y[i] -= a + b * (i + 1);
        if (fabsf((i + 1) - xpk) > 4.0f)
            sq += y[i] * y[i];
    }
    rms = sqrtf(sq / (sumw - 4.0f));
    for (i = 0; i < npts; i++)
        y[i] /= rms;
}

void wsjtx_jt65sync_shell(int n, float *a)
{
    int inc = 1, i, j;
    float v;

    while (inc <= n)
        inc = 3 * inc + 1;
    for (;;) {
        inc /= 3;
        for (i = inc; i < n; i++) {
            v = a[i];
            j = i;
            for (;;) {
                if (a[j - inc] > v) {
                    a[j] = a[j - inc];
                    j -= inc;
                    if (j < inc)
                        break;
                } else {
                    break;
                }
            }
            a[j] = v;
        }
        if (inc <= 1)
            break;
    }
}

float wsjtx_jt65sync_pctile(const float *x, int npts, int npct)
{
    float *tmp;
    float xpct;
    int j;

    if (npts <= 0 || npct < 0 || npct > 100)
        return 1.0f;
    tmp = (float *)malloc((size_t)npts * sizeof(float));
    if (tmp == NULL)
        return 1.0f;
    for (j = 0; j < npts; j++)
        tmp[j] = x[j];
    wsjtx_jt65sync_shell(npts, tmp);
    j = (int)(npts * 0.01f * npct + 0.5f);
    if (j < 1)
        j = 1;
    if (j > npts)
        j = npts;
    xpct = tmp[j - 1];
    free(tmp);
    return xpct;
}

struct wsjtx_jt65sync {
    wsjtx_fft_t *plan;
    /* Column-major spectra: column i holds MAXQSYM time rows. */
    float *ss;
    float *savg;
    float *ref;
    float *x;
    float *mag;
    float *stmp;
    float *ccfblue;
    float *ccfred;
    int nqsym;
    float dfref;
};

wsjtx_jt65sync_t *wsjtx_jt65sync_alloc(void)
{
    wsjtx_jt65sync_t *s = (wsjtx_jt65sync_t *)calloc(1, sizeof(*s));

    if (s == NULL)
        return NULL;
    s->plan = wsjtx_fft_alloc(WSJTX_JT65SYNC_NFFT);
    s->ss = (float *)malloc(
        (size_t)WSJTX_JT65SYNC_NSZ * WSJTX_JT65SYNC_MAXQSYM * sizeof(float));
    s->savg = (float *)malloc((size_t)WSJTX_JT65SYNC_NSZ * sizeof(float));
    s->ref = (float *)malloc((size_t)WSJTX_JT65SYNC_NSZ * sizeof(float));
    s->x = (float *)malloc((size_t)WSJTX_JT65SYNC_NFFT * sizeof(float));
    s->mag = (float *)malloc(
        (size_t)(WSJTX_JT65SYNC_NFFT / 2 + 1) * sizeof(float));
    s->stmp = (float *)malloc((size_t)WSJTX_JT65SYNC_NSZ * sizeof(float));
    s->ccfblue = (float *)malloc((size_t)WSJTX_JT65SYNC_NLAG * sizeof(float));
    s->ccfred = (float *)malloc((size_t)WSJTX_JT65SYNC_NSZ * sizeof(float));
    if (s->plan == NULL || s->ss == NULL || s->savg == NULL ||
        s->ref == NULL || s->x == NULL || s->mag == NULL ||
        s->stmp == NULL || s->ccfblue == NULL || s->ccfred == NULL) {
        wsjtx_jt65sync_free(s);
        return NULL;
    }
    return s;
}

void wsjtx_jt65sync_free(wsjtx_jt65sync_t *s)
{
    if (s == NULL)
        return;
    wsjtx_fft_free(s->plan);
    free(s->ss);
    free(s->savg);
    free(s->ref);
    free(s->x);
    free(s->mag);
    free(s->stmp);
    free(s->ccfblue);
    free(s->ccfred);
    free(s);
}

int wsjtx_jt65sync_nqsym(const wsjtx_jt65sync_t *s)
{
    return s->nqsym;
}

const float *wsjtx_jt65sync_savg(const wsjtx_jt65sync_t *s)
{
    return s->savg;
}

float wsjtx_jt65sync_dfref(const wsjtx_jt65sync_t *s)
{
    return s->dfref;
}

const float *wsjtx_jt65sync_ref(const wsjtx_jt65sync_t *s)
{
    return s->ref;
}

float wsjtx_jt65sync_ss(const wsjtx_jt65sync_t *s, int j, int i)
{
    return s->ss[(size_t)i * WSJTX_JT65SYNC_MAXQSYM + j];
}

/* Flattening reference from flat65. ss is column-major with nrows
 * live rows per column; ref needs NSZ entries. */
static void jt65sync_flat(const float *ss, int nrows, float *stmp, float *ref)
{
    int i;

    for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++)
        stmp[i] = wsjtx_jt65sync_pctile(
            ss + (size_t)i * WSJTX_JT65SYNC_MAXQSYM, nrows, 28);
    for (i = 16; i <= 3395; i++)
        ref[i] = wsjtx_jt65sync_pctile(stmp + i - 16, 33, 28);
    for (i = 0; i < 16; i++)
        ref[i] = ref[16];
    for (i = 3396; i < WSJTX_JT65SYNC_NSZ; i++)
        ref[i] = ref[3395];
    for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++)
        ref[i] *= 4.0f;
}

int wsjtx_jt65sync_symspec(wsjtx_jt65sync_t *s, const float *dd, int npts)
{
    double hstep = 2048.0 * 12000.0 / 11025.0;
    float qstep = (float)(hstep / 2.0);
    int nqsym = (int)((npts - WSJTX_JT65SYNC_NFFT) / qstep);
    int nhsym = (int)((npts - WSJTX_JT65SYNC_NFFT) / hstep);
    int i, j;

    if (nqsym > WSJTX_JT65SYNC_MAXQSYM)
        nqsym = WSJTX_JT65SYNC_MAXQSYM;
    s->nqsym = nqsym;
    s->dfref = 12000.0f / WSJTX_JT65SYNC_NFFT;
    memset(s->savg, 0, (size_t)WSJTX_JT65SYNC_NSZ * sizeof(float));
    for (j = 0; j < nqsym; j++) {
        int i0 = (int)(j * qstep);

        for (i = 0; i < WSJTX_JT65SYNC_NFFT; i++) {
            float w = i < 4458 ? 1.0f : 0.0f;

            s->x[i] = 1.0e-3f * w * dd[i0 + i];
        }
        wsjtx_fft_forward_mag2(s->plan, s->x, s->mag);
        for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++) {
            float p = s->mag[i + 1];

            s->ss[(size_t)i * WSJTX_JT65SYNC_MAXQSYM + j] = p;
            s->savg[i] += p;
        }
    }
    for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++)
        s->savg[i] /= nhsym;
    jt65sync_flat(s->ss, nqsym, s->stmp, s->ref);
    for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++)
        s->savg[i] /= s->ref[i];
    for (j = 0; j < nqsym; j++) {
        for (i = 0; i < WSJTX_JT65SYNC_NSZ; i++)
            s->ss[(size_t)i * WSJTX_JT65SYNC_MAXQSYM + j] /= s->ref[i];
    }
    return nqsym;
}

void wsjtx_jt65sync_xcor(wsjtx_jt65sync_t *s,
    const wsjtx_jt65sync_pattern_t *pat, int ipk, float *ccf,
    float *ccf0, int *lagpk, float *flip, float fdot, int nrobust)
{
    /* Zeroed: upstream leaves out-of-range cells uninitialized. */
    float a[WSJTX_JT65SYNC_MAXQSYM] = { 0.0f };
    float df = 12000.0f / 8192.0f;
    float dtstep = 0.25f / df;
    float fac = dtstep / (60.0f * df);
    float ccfmax = 0.0f;
    float ccfmin = 0.0f;
    int nsteps = s->nqsym;
    int lagmin = 0;
    int lag, i, j;

    for (j = 1; j <= nsteps; j++) {
        float drift = (j - nsteps / 2) * fdot * fac;
        int ii = (int)(drift >= 0.0f ? drift + 0.5f : drift - 0.5f) + ipk;

        if (ii >= 1 && ii <= WSJTX_JT65SYNC_NSZ)
            a[j - 1] = s->ss[(size_t)(ii - 1) * WSJTX_JT65SYNC_MAXQSYM +
                j - 1];
    }
    if (nrobust == 1) {
        float xmed = wsjtx_jt65sync_pctile(a, nsteps, 50);

        for (j = 0; j < nsteps; j++)
            a[j] = a[j] >= xmed ? 1.0f : -1.0f;
    }
    *lagpk = WSJTX_JT65SYNC_LAG1;
    for (lag = WSJTX_JT65SYNC_LAG1; lag <= WSJTX_JT65SYNC_LAG2; lag++) {
        float x = 0.0f;

        for (i = 0; i < WSJTX_JT65_NSYM; i++) {
            j = 4 * i + lag;
            if (j >= 0 && j < nsteps)
                x += a[j] * pat->pr[i];
        }
        ccf[lag - WSJTX_JT65SYNC_LAG1] = 2.0f * x;
        if (ccf[lag - WSJTX_JT65SYNC_LAG1] > ccfmax) {
            ccfmax = ccf[lag - WSJTX_JT65SYNC_LAG1];
            *lagpk = lag;
        }
        if (ccf[lag - WSJTX_JT65SYNC_LAG1] < ccfmin) {
            ccfmin = ccf[lag - WSJTX_JT65SYNC_LAG1];
            lagmin = lag;
        }
    }
    *ccf0 = ccfmax;
    *flip = 1.0f;
    if (-ccfmin > ccfmax) {
        for (lag = WSJTX_JT65SYNC_LAG1; lag <= WSJTX_JT65SYNC_LAG2; lag++)
            ccf[lag - WSJTX_JT65SYNC_LAG1] = -ccf[lag - WSJTX_JT65SYNC_LAG1];
        *lagpk = lagmin;
        *ccf0 = -ccfmin;
        *flip = -1.0f;
    }
}

int wsjtx_jt65sync_search(wsjtx_jt65sync_t *s,
    const wsjtx_jt65sync_pattern_t *pat, int nfa, int nfb,
    float thresh, int nrobust, int bvhf, wsjtx_jt65sync_cand_t *ca,
    int maxcand)
{
    float df = 12000.0f / 8192.0f;
    int ia = (int)(nfa / df + 0.5f);
    int ib = (int)(nfb / df + 0.5f);
    int lim = maxcand < WSJTX_JT65SYNC_MAXCAND ?
        maxcand : WSJTX_JT65SYNC_MAXCAND;
    float ccfmax = 0.0f;
    float xmed;
    int ncand = 0;
    int ipk = 0;
    int i1;

    if (lim <= 0)
        return 0;
    if (ia < 2)
        ia = 2;
    if (ib > WSJTX_JT65SYNC_NSZ - 1)
        ib = WSJTX_JT65SYNC_NSZ - 1;
    memset(s->ccfblue, 0, (size_t)WSJTX_JT65SYNC_NLAG * sizeof(float));
    memset(s->ccfred, 0, (size_t)WSJTX_JT65SYNC_NSZ * sizeof(float));
    for (i1 = ia; i1 <= ib; i1++) {
        float ccf0, flip;
        int lagpk0;

        wsjtx_jt65sync_xcor(s, pat, i1, s->ccfblue, &ccf0, &lagpk0,
            &flip, 0.0f, nrobust);
        if (!bvhf) {
            wsjtx_jt65sync_slope(s->ccfblue, WSJTX_JT65SYNC_NLAG,
                (float)lagpk0 - WSJTX_JT65SYNC_LAG1 + 1.0f);
        }
        s->ccfred[i1 - 1] = s->ccfblue[lagpk0 - WSJTX_JT65SYNC_LAG1];
        if (s->ccfred[i1 - 1] > ccfmax) {
            ccfmax = s->ccfred[i1 - 1];
            ipk = i1;
        }
    }
    xmed = wsjtx_jt65sync_pctile(s->ccfred + ia - 1, ib - ia + 1, 35);
    for (i1 = ia; i1 <= ib; i1++)
        s->ccfred[i1 - 1] -= xmed;
    s->ccfred[ia - 2] = s->ccfred[ia - 1];
    s->ccfred[ib] = s->ccfred[ib - 1];
    for (i1 = ia; i1 <= ib; i1++) {
        int itry = 0;

        if (bvhf) {
            if (i1 == ipk && ccfmax >= thresh)
                itry = 1;
        } else if (s->ccfred[i1 - 1] >= thresh &&
            s->ccfred[i1 - 1] > s->ccfred[i1 - 2] &&
            s->ccfred[i1 - 1] > s->ccfred[i1]) {
            itry = 1;
        }
        if (itry) {
            float ccf0, flip, xlag, dx2;
            int lagpk;

            wsjtx_jt65sync_xcor(s, pat, i1, s->ccfblue, &ccf0, &lagpk,
                &flip, 0.0f, nrobust);
            if (!bvhf) {
                wsjtx_jt65sync_slope(s->ccfblue, WSJTX_JT65SYNC_NLAG,
                    (float)lagpk - WSJTX_JT65SYNC_LAG1 + 1.0f);
            }
            xlag = (float)lagpk;
            /* Upstream feeds the pass-one global peak as the
             * parabola center rather than this bin's peak. */
            if (lagpk > WSJTX_JT65SYNC_LAG1 &&
                lagpk < WSJTX_JT65SYNC_LAG2) {
                wsjtx_jt65sync_peakup(
                    s->ccfblue[lagpk - 1 - WSJTX_JT65SYNC_LAG1], ccfmax,
                    s->ccfblue[lagpk + 1 - WSJTX_JT65SYNC_LAG1], &dx2);
                xlag = lagpk + dx2;
            }
            ca[ncand].freq = i1 * df;
            ca[ncand].dt = xlag * 1024.0f / 11025.0f;
            if (bvhf)
                ca[ncand].sync = wsjtx_jt65sync_db(s->ccfred[i1 - 1]) -
                    16.0f;
            else
                ca[ncand].sync = s->ccfred[i1 - 1];
            ca[ncand].flip = flip;
            ncand++;
        }
        if (ncand == lim)
            break;
    }
    return ncand;
}

/* Lorentzian line chisqr from fchisq0. */
static float sync_fchisq0(const float *y, int npts, const float *a)
{
    float chisq = 0.0f;
    int i;

    for (i = 0; i < npts; i++) {
        float x = (float)(i + 1);
        float z = (x - a[2]) / (0.5f * a[3]);
        float yfit = a[0];

        if (fabsf(z) < 3.0f) {
            float d = 1.0f + z * z;

            yfit = a[0] + a[1] * (1.0f / d - 0.1f);
        }
        {
            float r = y[i] - yfit;

            chisq += r * r;
        }
    }
    return chisq;
}

void wsjtx_jt65sync_lorentzian(const float *y, int npts, float *a)
{
    float deltaa[4] = { 0.1f, 0.1f, 1.0f, 1.0f };
    float base, stest, ssum, ww, t, width;
    float ymax = -1.0e30f, chisqr = 0.0f, chisqr0 = 1.0e6f;
    int ipk = 0, i, j, iter;

    for (i = 0; i < npts; i++) {
        if (y[i] > ymax) {
            ymax = y[i];
            ipk = i + 1;
        }
    }
    {
        float s1 = 0.0f, s2 = 0.0f;

        for (i = 0; i < 20; i++)
            s1 += y[i];
        for (i = npts - 20; i < npts; i++)
            s2 += y[i];
        base = (s1 + s2) / 40.0f;
    }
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
    for (iter = 0; iter < 5; iter++) {
        for (j = 0; j < 4; j++) {
            float chisq1 = sync_fchisq0(y, npts, a);
            float chisq2, chisq3, fn = 0.0f, delta = deltaa[j];

            a[j] += delta;
            chisq2 = sync_fchisq0(y, npts, a);
            while (chisq2 == chisq1) {
                a[j] += delta;
                chisq2 = sync_fchisq0(y, npts, a);
            }
            if (chisq2 > chisq1) {
                float tmp;

                delta = -delta;
                a[j] += delta;
                tmp = chisq1;
                chisq1 = chisq2;
                chisq2 = tmp;
            }
            for (;;) {
                fn += 1.0f;
                a[j] += delta;
                chisq3 = sync_fchisq0(y, npts, a);
                if (chisq3 < chisq2) {
                    chisq1 = chisq2;
                    chisq2 = chisq3;
                } else {
                    break;
                }
            }
            delta = delta * (1.0f / (1.0f +
                (chisq1 - chisq2) / (chisq3 - chisq2)) + 0.5f);
            a[j] -= delta;
            deltaa[j] = deltaa[j] * fn / 3.0f;
        }
        chisqr = sync_fchisq0(y, npts, a);
        if (chisqr / chisqr0 > 0.99f)
            break;
        chisqr0 = chisqr;
    }
    a[4] = chisqr;
}
