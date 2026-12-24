/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdlib.h>
#include <string.h>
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
