/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9decode.h>

/* Fano decoder ported from WSJT-X lib/jt9fano.f90,
 * fano232.f90, conv232.f90, and packjt.f90 (unpackmsg)
 * (wsjtx 967c85a). The seven tail entries past the 256
 * used metric samples are never read upstream and stay
 * out. */

/* Raw metric samples; the table below derives from these. */
static const float jt9_xx0[256] = {
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    0.988f, 1.0f, 0.991f, 0.993f, 1.0f, 0.995f, 1.0f, 0.991f,
    1.0f, 0.991f, 0.992f, 0.991f, 0.99f, 0.99f, 0.992f, 0.996f,
    0.99f, 0.994f, 0.993f, 0.991f, 0.992f, 0.989f, 0.991f, 0.987f,
    0.985f, 0.989f, 0.984f, 0.983f, 0.979f, 0.977f, 0.971f, 0.975f,
    0.974f, 0.97f, 0.97f, 0.97f, 0.967f, 0.962f, 0.96f, 0.957f,
    0.956f, 0.953f, 0.942f, 0.946f, 0.937f, 0.933f, 0.929f, 0.92f,
    0.917f, 0.911f, 0.903f, 0.895f, 0.884f, 0.877f, 0.869f, 0.858f,
    0.846f, 0.834f, 0.821f, 0.806f, 0.79f, 0.775f, 0.755f, 0.737f,
    0.713f, 0.691f, 0.667f, 0.64f, 0.612f, 0.581f, 0.548f, 0.51f,
    0.472f, 0.425f, 0.378f, 0.328f, 0.274f, 0.212f, 0.146f, 0.075f,
    0.0f, -0.079f, -0.163f, -0.249f, -0.338f, -0.425f, -0.514f, -0.606f,
    -0.706f, -0.796f, -0.895f, -0.987f, -1.084f, -1.181f, -1.28f, -1.376f,
    -1.473f, -1.587f, -1.678f, -1.79f, -1.882f, -1.992f, -2.096f, -2.201f,
    -2.301f, -2.411f, -2.531f, -2.608f, -2.69f, -2.829f, -2.939f, -3.058f,
    -3.164f, -3.212f, -3.377f, -3.463f, -3.55f, -3.768f, -3.677f, -3.975f,
    -4.062f, -4.098f, -4.186f, -4.261f, -4.472f, -4.621f, -4.623f, -4.608f,
    -4.822f, -4.87f, -4.652f, -4.954f, -5.108f, -5.377f, -5.544f, -5.995f,
    -5.632f, -5.826f, -6.304f, -6.002f, -6.559f, -6.369f, -6.658f, -7.016f,
    -6.184f, -7.332f, -6.534f, -6.152f, -6.113f, -6.288f, -6.426f, -6.313f,
    -9.966f, -6.371f, -9.966f, -7.055f, -9.966f, -6.629f, -6.313f, -9.966f,
    -5.858f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f,
    -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f,
    -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f,
    -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f,
    -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f,
    -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f,
};

struct wsjtx_jt9decode {
    int mettab[256][2];
    int ndelta;
};

wsjtx_jt9decode_t *wsjtx_jt9decode_alloc(void)
{
    wsjtx_jt9decode_t *d =
        (wsjtx_jt9decode_t *)malloc(sizeof(*d));
    int i;

    if (d == NULL)
        return NULL;
    d->ndelta = (int)roundf(3.4f * 50.0f);
    for (i = 0; i <= 255; i++) {
        d->mettab[i][0] =
            (int)roundf(50.0f * (jt9_xx0[i] - 0.5f));
        if (i > 160)
            d->mettab[i][0] = d->mettab[160][0] - 2 * (i - 160);
        if (i >= 1)
            d->mettab[256 - i][1] = d->mettab[i][0];
    }
    d->mettab[0][1] = d->mettab[1][1];
    return d;
}

void wsjtx_jt9decode_free(wsjtx_jt9decode_t *d)
{
    free(d);
}

static int jt9_parity(unsigned n)
{
    n &= 0xffu;
    n ^= n >> 4;
    n ^= n >> 2;
    n ^= n >> 1;
    return (int)(n & 1u);
}

static void jt9_fano232_core(const int mettab[256][2], int ndelta,
    const int8_t *sym, int nbits, int maxcycles, int8_t *dat,
    int *ncycles, int *metric, int *ierr)
{
    static const uint32_t poly1 = 0xf2d05351u;
    static const uint32_t poly2 = 0xe4613c47u;
    uint32_t nstate[WSJTX_JT9DECODE_MAXBITS + 1];
    int gamma[WSJTX_JT9DECODE_MAXBITS + 1];
    int metrics[WSJTX_JT9DECODE_MAXBITS][4];
    int tm[WSJTX_JT9DECODE_MAXBITS + 1][2];
    int ii[WSJTX_JT9DECODE_MAXBITS + 1];
    int ntail, np, nt, i, nbytes;

    /* The tail scan reads nodes the failed search never
     * visited; zeroed beats upstream garbage there. */
    memset(nstate, 0, sizeof(nstate));
    if (nbits < 1 || nbits > WSJTX_JT9DECODE_MAXBITS) {
        for (i = 0; i < WSJTX_JT9DECODE_MAXBYTES; i++)
            dat[i] = 0;
        *ncycles = 0;
        *metric = 0;
        *ierr = -1;
        return;
    }
    ntail = nbits - 31;
    for (np = 0; np < nbits; np++) {
        int i4a = sym[2 * np];
        int i4b = sym[2 * np + 1];

        metrics[np][0] = mettab[i4a + 128][0] +
            mettab[i4b + 128][0];
        metrics[np][1] = mettab[i4a + 128][0] +
            mettab[i4b + 128][1];
        metrics[np][2] = mettab[i4a + 128][1] +
            mettab[i4b + 128][0];
        metrics[np][3] = mettab[i4a + 128][1] +
            mettab[i4b + 128][1];
    }
    np = 0;
    nstate[np] = 0;
    {
        uint32_t n = nstate[np] & poly1;
        int lsym, m0, m1;

        n ^= n >> 16;
        lsym = jt9_parity(n ^ (n >> 8));
        n = nstate[np] & poly2;
        n ^= n >> 16;
        lsym += lsym + jt9_parity(n ^ (n >> 8));
        m0 = metrics[np][lsym];
        m1 = metrics[np][3 ^ lsym];
        if (m0 > m1) {
            tm[np][0] = m0;
            tm[np][1] = m1;
        } else {
            tm[np][0] = m1;
            tm[np][1] = m0;
            nstate[np] += 1u;
        }
    }
    ii[np] = 0;
    gamma[np] = 0;
    nt = 0;
    i = 1;
    for (; i <= nbits * maxcycles; i++) {
        int ngamma = gamma[np] + tm[np][ii[np]];

        if (ngamma >= nt) {
            uint32_t n;
            int lsym;

            if (gamma[np] < nt + ndelta)
                nt += ndelta * ((ngamma - nt) / ndelta);
            gamma[np + 1] = ngamma;
            nstate[np + 1] = nstate[np] << 1;
            np++;
            if (np == nbits)
                break;
            n = nstate[np] & poly1;
            n ^= n >> 16;
            lsym = jt9_parity(n ^ (n >> 8));
            n = nstate[np] & poly2;
            n ^= n >> 16;
            lsym += lsym + jt9_parity(n ^ (n >> 8));
            if (np >= ntail) {
                tm[np][0] = metrics[np][lsym];
            } else {
                int m0 = metrics[np][lsym];
                int m1 = metrics[np][3 ^ lsym];

                if (m0 > m1) {
                    tm[np][0] = m0;
                    tm[np][1] = m1;
                } else {
                    tm[np][0] = m1;
                    tm[np][1] = m0;
                    nstate[np] += 1u;
                }
            }
            ii[np] = 0;
        } else {
            for (;;) {
                int noback = 0;

                if (np == 0)
                    noback = 1;
                if (np > 0 && gamma[np - 1] < nt)
                    noback = 1;
                if (noback) {
                    nt -= ndelta;
                    if (ii[np] != 0) {
                        ii[np] = 0;
                        nstate[np] ^= 1u;
                    }
                    break;
                }
                np--;
                if (np < ntail && ii[np] != 1) {
                    ii[np]++;
                    nstate[np] ^= 1u;
                    break;
                }
            }
        }
    }
    if (i > nbits * maxcycles)
        i = nbits * maxcycles;
    {
        int iter = i;
        int j;

        *metric = gamma[np];
        nbytes = (nbits + 7) / 8;
        np = 7;
        for (j = 0; j < nbytes - 1; j++) {
            dat[j] = (int8_t)(nstate[np] & 0xffu);
            np += 8;
        }
        dat[nbytes - 1] = 0;
        *ncycles = iter + 1;
        *ierr = 0;
        if (iter >= maxcycles * nbits)
            *ierr = -1;
    }
}

void wsjtx_jt9decode_fano232(wsjtx_jt9decode_t *d,
    const int8_t *sym, int nbits, int maxcycles, int8_t *dat,
    int *ncycles, int *metric, int *ierr)
{
    jt9_fano232_core(d->mettab, d->ndelta, sym, nbits,
        maxcycles, dat, ncycles, metric, ierr);
}

void wsjtx_jt9decode_fano232_table(const int mettab[256][2],
    int ndelta, const int8_t *sym, int nbits, int maxcycles,
    int8_t *dat, int *ncycles, int *metric, int *ierr)
{
    jt9_fano232_core(mettab, ndelta, sym, nbits, maxcycles,
        dat, ncycles, metric, ierr);
}

void wsjtx_jt9decode_jt9fano(wsjtx_jt9decode_t *d,
    wsjtx_jt65code_t *code, const int8_t *sym, int limit,
    int *nlim, char *msg)
{
    int8_t decoded[WSJTX_JT9DECODE_MAXBYTES];
    int8_t bits[72];
    int words[12];
    int nbytes = 9;
    int ncycles, metric, ierr, i;

    for (i = 0; i < WSJTX_JT65_MSG_LEN; i++)
        msg[i] = ' ';
    msg[WSJTX_JT65_MSG_LEN] = '\0';
    wsjtx_jt9decode_fano232(d, sym, 72 + 31, limit, decoded,
        &ncycles, &metric, &ierr);
    (void)metric;
    (void)ierr;
    *nlim = ncycles / (72 + 31);
    if (ncycles < (72 + 31) * limit) {
        int bytes[9];

        for (i = 0; i < nbytes; i++)
            bytes[i] = decoded[i] & 0xff;
        wsjtx_jt9code_unpackbits(bytes, nbytes, 8, bits);
        wsjtx_jt9code_packbits(bits, 12, 6, words);
        wsjtx_jt65code_unpack(code, words, msg);
        if (strstr(msg, "000AAA ") != NULL) {
            for (i = 0; i < WSJTX_JT65_MSG_LEN; i++)
                msg[i] = ' ';
        }
    }
}
