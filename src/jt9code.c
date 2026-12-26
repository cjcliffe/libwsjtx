/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>

/* Message codec ported from WSJT-X lib/gen9.f90, entail.f90,
 * encode232.f90, conv232.f90, interleave9.f90, graycode.f90,
 * jt9sync.f90, and packjt.f90 (packbits, unpackbits)
 * (wsjtx 967c85a). Fixed-size images mirror the Fortran
 * strings: blank-padded, 0-based here. */

void wsjtx_jt9code_entail(const int *dgen, int8_t *data0)
{
    int i, j, i4 = 0, k = 0, m = 0;

    for (i = 0; i < 12; i++) {
        int n = dgen[i];

        for (j = 0; j < 6; j++) {
            k++;
            i4 += i4 + ((n >> (5 - j)) & 1);
            i4 &= 255;
            if (k == 8) {
                if (i4 > 127)
                    i4 -= 256;
                data0[m] = (int8_t)i4;
                m++;
                k = 0;
            }
        }
    }
    for (m = 9; m < 13; m++)
        data0[m] = 0;
}

static int jt9_parity(unsigned n)
{
    n ^= n >> 4;
    n ^= n >> 2;
    n ^= n >> 1;
    return (int)(n & 1u);
}

void wsjtx_jt9code_encode232(const int8_t *dat, int nsym,
    int8_t *symbol)
{
    /* Two's-complement images of npoly1 and npoly2; all
     * shifts below are logical, matching ISHFT. */
    static const uint32_t poly1 = 0xf2d05351u;
    static const uint32_t poly2 = 0xe4613c47u;
    uint32_t nstate = 0;
    int j, k = 0;

    for (j = 0; j < nsym; j++) {
        unsigned i4 = (unsigned)(dat[j] & 0xff);
        int i;

        for (i = 7; i >= 0; i--) {
            unsigned n;

            nstate = (nstate << 1) | ((i4 >> i) & 1u);
            n = nstate & poly1;
            n ^= n >> 16;
            symbol[k] = (int8_t)jt9_parity((n ^ (n >> 8)) &
                0xffu);
            k++;
            n = nstate & poly2;
            n ^= n >> 16;
            symbol[k] = (int8_t)jt9_parity((n ^ (n >> 8)) &
                0xffu);
            k++;
            if (k >= nsym)
                return;
        }
    }
}

void wsjtx_jt9code_interleave9(const int8_t *ia, int ndir,
    int8_t *ib)
{
    /* Upstream rebuilds this permutation on every call;
     * the saved flag is never cleared. */
    int j0[206];
    int i, k = -1, m;

    for (m = 0; m <= 255; m++) {
        int n = m & 1;

        n = 2 * n + ((m / 2) & 1);
        n = 2 * n + ((m / 4) & 1);
        n = 2 * n + ((m / 8) & 1);
        n = 2 * n + ((m / 16) & 1);
        n = 2 * n + ((m / 32) & 1);
        n = 2 * n + ((m / 64) & 1);
        n = 2 * n + ((m / 128) & 1);
        if (n <= 205) {
            k++;
            j0[k] = n;
        }
    }
    if (ndir > 0) {
        for (i = 0; i <= 205; i++)
            ib[j0[i]] = ia[i];
    } else {
        for (i = 0; i <= 205; i++)
            ib[i] = ia[j0[i]];
    }
}

void wsjtx_jt9code_packbits(const int8_t *dbits, int nsymd,
    int m0, int *sym)
{
    int i, j, k = 0;

    for (i = 0; i < nsymd; i++) {
        int n = 0;

        for (j = 0; j < m0; j++) {
            n = (n << 1) | dbits[k];
            k++;
        }
        sym[i] = n;
    }
}

void wsjtx_jt9code_unpackbits(const int *sym, int nsymd,
    int m0, int8_t *dbits)
{
    int i, j, k = 0;

    for (i = 0; i < nsymd; i++) {
        int mask = 1 << (m0 - 1);

        for (j = 0; j < m0; j++) {
            dbits[k] = 0;
            if ((mask & sym[i]) != 0)
                dbits[k] = 1;
            k++;
            mask >>= 1;
        }
    }
}

/* Sync positions from jt9sync.f90: 1 at sync, else 0. */
static const int jt9_isync[85] = {
    1, 1, 0, 0, 1, 0, 0, 0, 0, 1,
    0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 1, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 1, 0, 0, 1, 0, 0, 0, 0, 1,
    0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
    0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 1, 0, 1
};

/* List-directed integer over the four characters past '@':
 * blanks, an optional sign, and digits; anything else is
 * not a number. */
static int jt9_atfreq(const char *s, int *nfreq)
{
    int i = 0, neg = 0, n = 0, ndig = 0;

    while (i < 4 && s[i] == ' ')
        i++;
    if (i < 4 && (s[i] == '+' || s[i] == '-')) {
        neg = s[i] == '-';
        i++;
    }
    while (i < 4 && s[i] >= '0' && s[i] <= '9') {
        n = n * 10 + (s[i] - '0');
        ndig++;
        i++;
    }
    if (ndig == 0)
        return 0;
    if (i < 4 && s[i] != ' ' && s[i] != ',' && s[i] != '/' &&
        s[i] != '\0')
        return 0;
    *nfreq = neg ? -n : n;
    return 1;
}

void wsjtx_jt9code_gen9(wsjtx_jt65code_t *code, const char *msg0,
    int ichk, char *msgsent, int *itone, int *itype)
{
    char msg[23];
    int dgen[12];
    int8_t data0[13];
    int8_t enc[207];
    int8_t scr[207];
    int data[69], gray[69];
    int i, j;

    if (msg0[0] == '@') {
        int nfreq = 1000;

        jt9_atfreq(msg0 + 1, &nfreq);
        itone[0] = nfreq;
        return;
    }
    for (i = 0; i < 22 && msg0[i] != '\0'; i++)
        msg[i] = msg0[i];
    for (; i < 22; i++)
        msg[i] = ' ';
    msg[22] = '\0';
    /* Upstream drops i+1 characters per blank found; with
     * formatted input at most one blank is present. */
    for (i = 0; i < 22; i++) {
        if (msg[0] != ' ')
            break;
        memmove(msg, msg + i + 1, (size_t)(22 - i - 1));
        memset(msg + 22 - i - 1, ' ', (size_t)(i + 1));
    }
    wsjtx_jt65code_pack(code, msg, dgen, itype);
    wsjtx_jt65code_unpack(code, dgen, msgsent);
    if (ichk != 0)
        return;
    wsjtx_jt9code_entail(dgen, data0);
    wsjtx_jt9code_encode232(data0, 206, enc);
    enc[206] = 0;
    wsjtx_jt9code_interleave9(enc, 1, scr);
    scr[206] = 0;
    wsjtx_jt9code_packbits(scr, 69, 3, data);
    memcpy(gray, data, sizeof(data));
    wsjtx_jt65code_gray(gray, 69, 1);
    j = 0;
    for (i = 0; i < 85; i++) {
        if (jt9_isync[i] == 1) {
            itone[i] = 0;
        } else {
            itone[i] = gray[j] + 1;
            j++;
        }
    }
}
