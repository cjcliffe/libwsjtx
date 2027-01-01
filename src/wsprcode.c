/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/wsprcode.h>

/* Message layer absorbed from WSJT-X lib/wsprd/wsprsim_utils.c,
 * lib/wsprd/wsprd_utils.c, lib/wsprd/nhash.c, lib/wsprd/fano.c
 * (encode only), and lib/tab.c. The packing tokenizer is
 * reimplemented without static state, and inputs that fault
 * or read out of bounds upstream are rejected. */

const unsigned char wsjtx_wsprcode_partab[256] = {
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 0, 0, 1,
    0, 1, 1, 0, 1, 0, 0, 1,
    1, 0, 0, 1, 0, 1, 1, 0
};

#define WSPRPOLY1 0xf2d05351u
#define WSPRPOLY2 0xe4613c47u

#define WSPRENCODE(sym, encstate) { \
    unsigned long wtmp; \
    wtmp = (encstate) & WSPRPOLY1; \
    wtmp ^= wtmp >> 16; \
    (sym) = (int)(wsjtx_wsprcode_partab[ \
        (wtmp ^ (wtmp >> 8)) & 0xff] << 1); \
    wtmp = (encstate) & WSPRPOLY2; \
    wtmp ^= wtmp >> 16; \
    (sym) |= (int)wsjtx_wsprcode_partab[ \
        (wtmp ^ (wtmp >> 8)) & 0xff]; \
}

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

void wsjtx_wsprcode_encode(const int8_t data[11],
    uint8_t bits[162])
{
    uint8_t full[176];
    unsigned long encstate = 0;
    unsigned int nbytes = 11;
    unsigned int i = 0;
    unsigned int k = 0;

    while (nbytes-- != 0) {
        int j;

        for (j = 7; j >= 0; j--) {
            int sym;

            encstate = (encstate << 1) |
                (unsigned long)(((uint8_t)data[k] >> j) &
                1u);
            WSPRENCODE(sym, encstate);
            full[i++] = (uint8_t)(sym >> 1);
            full[i++] = (uint8_t)(sym & 1);
        }
        k++;
    }
    memcpy(bits, full, 162);
}

void wsjtx_wsprcode_interleave(uint8_t sym[162])
{
    uint8_t tmp[162];
    uint8_t p = 0;
    uint8_t i = 0;

    while (p < 162) {
        uint8_t j = (uint8_t)(((i * 0x80200802ULL) &
            0x0884422110ULL) * 0x0101010101ULL >> 32);

        if (j < 162) {
            tmp[j] = sym[p];
            p = (uint8_t)(p + 1);
        }
        i = (uint8_t)(i + 1);
    }
    for (i = 0; i < 162; i++)
        sym[i] = tmp[i];
}

void wsjtx_wsprcode_deinterleave(uint8_t sym[162])
{
    uint8_t tmp[162];
    uint8_t p = 0;
    uint8_t i = 0;

    while (p < 162) {
        uint8_t j = (uint8_t)(((i * 0x80200802ULL) &
            0x0884422110ULL) * 0x0101010101ULL >> 32);

        if (j < 162) {
            tmp[p] = sym[j];
            p = (uint8_t)(p + 1);
        }
        i = (uint8_t)(i + 1);
    }
    for (i = 0; i < 162; i++)
        sym[i] = tmp[i];
}

void wsjtx_wsprcode_tones(const uint8_t bits[162],
    int tones[162])
{
    int i;

    for (i = 0; i < 162; i++)
        tones[i] = 2 * bits[i] + wspr_pr3[i];
}

static int wspr_char_code(int ch)
{
    if (ch >= 48 && ch <= 57)
        return ch - 48;
    if (ch == 32)
        return 36;
    if (ch >= 65 && ch <= 90)
        return ch - 55;
    return -1;
}

static int wspr_loc_code(int ch)
{
    if (ch >= 48 && ch <= 57)
        return ch - 48;
    if (ch == 32)
        return 36;
    if (ch >= 65 && ch <= 82)
        return ch - 65;
    return -1;
}

static uint64_t wspr_pack_call(const char *callsign)
{
    unsigned int i;
    uint64_t n;
    int8_t call6[6];
    size_t call_len = strlen(callsign);

    memset(call6, ' ', sizeof(call6));
    if (call_len > 6)
        return 0;
    if (isdigit((unsigned char)callsign[2])) {
        for (i = 0; i < call_len; i++)
            call6[i] = (int8_t)callsign[i];
    } else if (isdigit((unsigned char)callsign[1])) {
        for (i = 1; i < call_len + 1; i++)
            call6[i] = (int8_t)callsign[i - 1];
    }
    for (i = 0; i < 6; i++)
        call6[i] = (int8_t)wspr_char_code(call6[i]);
    n = (uint64_t)call6[0];
    n = n * 36 + (uint64_t)call6[1];
    n = n * 10 + (uint64_t)call6[2];
    n = n * 27 + (uint64_t)call6[3] - 10;
    n = n * 27 + (uint64_t)call6[4] - 10;
    n = n * 27 + (uint64_t)call6[5] - 10;
    return n;
}

static uint64_t wspr_pack_grid4_power(const int grid4[4],
    int power)
{
    uint64_t m;
    int plain = (179 - 10 * grid4[0] - grid4[2]) * 180 +
        10 * grid4[1] + grid4[3];

    m = (uint64_t)(int64_t)plain;
    m = m * 128 + (uint64_t)(int64_t)power + 64;
    return m;
}

static int wspr_pack_prefix(const char *callsign, int32_t *n,
    int32_t *m, int32_t *nadd)
{
    size_t i;
    size_t len = strlen(callsign);
    size_t i1 = strcspn(callsign, "/");
    char call6[7];

    if (i1 >= len)
        return 0;
    memset(call6, 0, sizeof(call6));
    if (len == i1 + 2) {
        int nc;

        if (i1 > 6)
            *n = 0;
        else {
            for (i = 0; i < i1; i++)
                call6[i] = callsign[i];
            *n = (int32_t)(wspr_pack_call(call6) &
                0xFFFFFFFFull);
        }
        *nadd = 1;
        nc = callsign[i1 + 1];
        if (nc >= 48 && nc <= 57)
            *m = nc - 48;
        else if (nc >= 65 && nc <= 90)
            *m = nc - 65 + 10;
        else
            *m = 38;
        *m = 60000 - 32768 + *m;
        return 1;
    }
    if (len == i1 + 3) {
        if (i1 > 6)
            *n = 0;
        else {
            for (i = 0; i < i1; i++)
                call6[i] = callsign[i];
            *n = (int32_t)(wspr_pack_call(call6) &
                0xFFFFFFFFull);
        }
        *nadd = 1;
        *m = 10 * ((int)(int8_t)callsign[i1 + 1] - 48) +
            ((int)(int8_t)callsign[i1 + 2] - 48);
        *m = 60000 + 26 + *m;
        return 1;
    }
    if (len > i1 + 3) {
        const char *call = callsign + i1 + 1;
        uint32_t um = 0;
        size_t plen = i1;

        if (i1 == 0)
            return 0;
        *n = (int32_t)(wspr_pack_call(call) & 0xFFFFFFFFull);
        if (plen == 1) {
            um = 36;
            um = 37 * um + 36;
        } else if (plen == 2) {
            um = 36;
        }
        for (i = 0; i < plen; i++) {
            int nc = callsign[i];
            uint32_t nd;

            if (nc >= 48 && nc <= 57)
                nd = (uint32_t)(nc - 48);
            else if (nc >= 65 && nc <= 90)
                nd = (uint32_t)(nc - 65 + 10);
            else
                nd = 36;
            um = 37u * um + nd;
        }
        *m = (int32_t)um;
        *nadd = 0;
        if (*m > 32768) {
            *m = *m - 32768;
            *nadd = 1;
        }
        return 1;
    }
    return 0;
}

static size_t wspr_tokens(char *copy, const char *toks[5])
{
    size_t ntok = 0;
    char *p = copy;

    while (*p != '\0' && ntok < 5) {
        while (*p == ' ')
            p++;
        if (*p == '\0')
            break;
        toks[ntok++] = p;
        while (*p != '\0' && *p != ' ')
            p++;
        if (*p == ' ')
            *p++ = '\0';
    }
    return ntok;
}

static size_t wspr_tokens3(char *copy, const char *toks[5])
{
    size_t ntok = 0;
    char *p = copy;

    while (*p != '\0' && ntok < 5) {
        while (*p == ' ' || *p == '<' || *p == '>')
            p++;
        if (*p == '\0')
            break;
        toks[ntok++] = p;
        while (*p != '\0' && *p != ' ' && *p != '<' &&
            *p != '>')
            p++;
        if (*p != '\0')
            *p++ = '\0';
    }
    return ntok;
}

int wsjtx_wsprcode_pack(const char *msg, int8_t data[11])
{
    static const int nu[10] = { 0, -1, 1, 0, -1, 2, 1, 0,
        -1, 1 };
    char message[23];
    const char *toks[5];
    size_t ntok, mlen, i1, i2, i3, i4, i;
    uint64_t n = 0;
    int m = 0, ntype = 0;
    int type;

    if (msg == NULL)
        return 0;
    memset(message, 0, sizeof(message));
    for (i = 0; i < 22 && msg[i] != '\0'; i++)
        message[i] = msg[i];
    mlen = strlen(message);
    i1 = strcspn(message, " ");
    i2 = strcspn(message, "/");
    i3 = strcspn(message, "<");
    i4 = strcspn(message, ">");
    ntok = wspr_tokens(message, toks);
    if (i1 >= 3 && i1 < 7 && i2 == mlen && i3 == mlen) {
        const char *grid;
        int grid4[4];
        int power;

        type = 1;
        if (ntok < 3)
            return 0;
        power = atoi(toks[2]);
        grid = toks[1];
        for (i = 0; i < 4; i++) {
            int ch = grid[i];

            if (ch == '\0') {
                for (; i < 4; i++)
                    grid4[i] = wspr_loc_code(0);
                break;
            }
            grid4[i] = wspr_loc_code(ch);
        }
        n = wspr_pack_call(toks[0]);
        m = (int)(wspr_pack_grid4_power(grid4, power) &
            0xFFFFFFFFu);
    } else if (i3 == 0 && i4 < mlen) {
        const char *inner, *grid, *powstr;
        const char *t3[5];
        char message3[23];
        char grid6[7];
        int power, j;
        size_t n3;

        type = 3;
        memset(message3, 0, sizeof(message3));
        for (i = 0; i < 22 && msg[i] != '\0'; i++)
            message3[i] = msg[i];
        n3 = wspr_tokens3(message3, t3);
        if (n3 < 3)
            return 0;
        inner = t3[0];
        grid = t3[1];
        powstr = t3[2];
        if (strlen(grid) != 4 && strlen(grid) != 6)
            return 0;
        power = atoi(powstr);
        if (power < 0)
            power = 0;
        if (power > 60)
            power = 60;
        power = power + nu[power % 10];
        ntype = -(power + 1);
        m = 128 * (int)wsjtx_wsprcode_nhash(inner) + ntype +
            64;
        memset(grid6, 0, sizeof(grid6));
        j = (int)strlen(grid);
        for (i = 0; i < (size_t)(j - 1); i++)
            grid6[i] = grid[i + 1];
        grid6[5] = grid[0];
        n = wspr_pack_call(grid6);
    } else if (i2 < mlen) {
        const char *callsign;
        int32_t n1, ng, nadd;
        int power;

        type = 2;
        if (ntok < 2)
            return 0;
        callsign = toks[0];
        if (i2 == 0 || i2 > strlen(callsign))
            return 0;
        power = atoi(toks[1]);
        if (power < 0)
            power = 0;
        if (power > 60)
            power = 60;
        power = power + nu[power % 10];
        if (!wspr_pack_prefix(callsign, &n1, &ng, &nadd))
            return 0;
        ntype = power + 1 + nadd;
        m = (int)((128LL * ng + ntype + 64) & 0xFFFFFFFFLL);
        n = (uint64_t)(uint32_t)n1;
    } else {
        return 0;
    }
    data[0] = (int8_t)(0xFF & (n >> 20));
    data[1] = (int8_t)(0xFF & (n >> 12));
    data[2] = (int8_t)(0xFF & (n >> 4));
    data[3] = (int8_t)(((n & 0x0F) << 4) +
        (((uint32_t)m >> 18) & 0x0F));
    data[4] = (int8_t)(0xFF & ((uint32_t)m >> 10));
    data[5] = (int8_t)(0xFF & ((uint32_t)m >> 2));
    data[6] = (int8_t)(((uint32_t)m & 0x03) << 6);
    data[7] = 0;
    data[8] = 0;
    data[9] = 0;
    data[10] = 0;
    return type;
}

int wsjtx_wsprcode_channel_symbols(const char *msg,
    int tones[162])
{
    uint8_t bits[162];
    int8_t data[11];
    int type = wsjtx_wsprcode_pack(msg, data);

    if (type == 0)
        return 0;
    wsjtx_wsprcode_encode(data, bits);
    wsjtx_wsprcode_interleave(bits);
    wsjtx_wsprcode_tones(bits, tones);
    return type;
}

void wsjtx_wsprcode_unpack50(const int8_t data[11],
    int32_t *n1, int32_t *n2)
{
    int32_t i, i4;

    i = data[0];
    i4 = i & 255;
    *n1 = i4 << 20;
    i = data[1];
    i4 = i & 255;
    *n1 = *n1 + (i4 << 12);
    i = data[2];
    i4 = i & 255;
    *n1 = *n1 + (i4 << 4);
    i = data[3];
    i4 = i & 255;
    *n1 = *n1 + ((i4 >> 4) & 15);
    *n2 = (i4 & 15) << 18;
    i = data[4];
    i4 = i & 255;
    *n2 = *n2 + (i4 << 10);
    i = data[5];
    i4 = i & 255;
    *n2 = *n2 + (i4 << 2);
    i = data[6];
    i4 = i & 255;
    *n2 = *n2 + ((i4 >> 6) & 3);
}

static void wspr_append(char *dst, size_t cap, const char *src,
    size_t nmax)
{
    size_t dlen = strlen(dst);
    size_t slen = strlen(src);
    size_t avail;

    if (dlen >= cap) {
        if (cap > 0)
            dst[cap - 1] = '\0';
        return;
    }
    avail = cap - 1 - dlen;
    if (slen > nmax)
        slen = nmax;
    if (slen > avail)
        slen = avail;
    memcpy(dst + dlen, src, slen);
    dst[dlen + slen] = '\0';
}

static void wspr_copy(char *dst, size_t cap, const char *src)
{
    size_t i;

    for (i = 0; i + 1 < cap && src[i] != '\0'; i++)
        dst[i] = src[i];
    dst[i] = '\0';
}

int wspr_unpackcall(int32_t ncall, char *call)
{
    static const char c[] = "0123456789ABCDEFGHIJKLMNOP"
        "QRSTUVWXYZ ";
    int32_t n;
    int i;
    char tmp[7];

    n = ncall;
    memcpy(call, "......", 7);
    if (n < 262177560) {
        i = (int)(n % 27 + 10);
        tmp[5] = c[i];
        n = n / 27;
        i = (int)(n % 27 + 10);
        tmp[4] = c[i];
        n = n / 27;
        i = (int)(n % 27 + 10);
        tmp[3] = c[i];
        n = n / 27;
        i = (int)(n % 10);
        tmp[2] = c[i];
        n = n / 10;
        i = (int)(n % 36);
        tmp[1] = c[i];
        n = n / 36;
        i = (int)n;
        tmp[0] = c[i];
        tmp[6] = '\0';
        for (i = 0; i < 5; i++) {
            if (tmp[i] != c[36])
                break;
        }
        snprintf(call, 13, "%-6s", &tmp[i]);
        for (i = 0; i < 6; i++) {
            if (call[i] == c[36])
                call[i] = '\0';
        }
    } else {
        return 0;
    }
    return 1;
}

int wspr_unpackgrid(int32_t ngrid, char *grid)
{
    static const char c[] = "0123456789ABCDEFGHIJKLMNOP"
        "QRSTUVWXYZ ";
    int dlat, dlong;

    ngrid = ngrid >> 7;
    if (ngrid < 32400) {
        int nlong, n1, n2, nlat;

        dlat = (ngrid % 180) - 90;
        dlong = (ngrid / 180) * 2 - 180 + 2;
        if (dlong < -180)
            dlong = dlong + 360;
        if (dlong > 180)
            dlong = dlong + 360;
        nlong = (int)(60.0 * (180.0 - dlong) / 5.0);
        n1 = nlong / 240;
        n2 = (nlong - 240 * n1) / 24;
        grid[0] = c[10 + n1];
        grid[2] = c[n2];
        nlat = (int)(60.0 * (dlat + 90) / 2.5);
        n1 = nlat / 240;
        n2 = (nlat - 240 * n1) / 24;
        grid[1] = c[10 + n1];
        grid[3] = c[n2];
    } else {
        memcpy(grid, "XXXX", 5);
        return 0;
    }
    return 1;
}

int wspr_unpackpfx(int32_t nprefix, char *call)
{
    char pfx[4] = { '\0' }, tmpcall[7];
    int i;
    int32_t n;
    /* Explicitly signed: plain char is unsigned on ARM, which
     * turns the range checks below into tautologies. Narrowing
     * here matches upstream, whose vectors pin the wrapped
     * result for out-of-range add-on values. */
    signed char nc;

    wspr_copy(tmpcall, sizeof(tmpcall), call);
    if (nprefix < 60000) {
        char *p;

        n = nprefix;
        for (i = 2; i >= 0; i--) {
            nc = (signed char)(n % 37);
            if (nc >= 0 && nc <= 9)
                pfx[i] = (char)(nc + 48);
            else if (nc >= 10 && nc <= 35)
                pfx[i] = (char)(nc + 55);
            else
                pfx[i] = ' ';
            n = n / 37;
        }
        p = strrchr(pfx, ' ');
        wspr_copy(call, 13, p != NULL ? p + 1 : pfx);
        wspr_append(call, 13, "/", 1);
        wspr_append(call, 13, tmpcall, strlen(tmpcall));
    } else {
        nc = (signed char)(nprefix - 60000);
        if (nc >= 0 && nc <= 9) {
            pfx[0] = (char)(nc + 48);
            wspr_copy(call, 13, tmpcall);
            wspr_append(call, 13, "/", 1);
            wspr_append(call, 13, pfx, 1);
        } else if (nc >= 10 && nc <= 35) {
            pfx[0] = (char)(nc + 55);
            wspr_copy(call, 13, tmpcall);
            wspr_append(call, 13, "/", 1);
            wspr_append(call, 13, pfx, 1);
        } else if (nc >= 36 && nc <= 125) {
            pfx[0] = (char)((nc - 26) / 10 + 48);
            pfx[1] = (char)((nc - 26) % 10 + 48);
            wspr_copy(call, 13, tmpcall);
            wspr_append(call, 13, "/", 1);
            wspr_append(call, 13, pfx, 2);
        } else {
            return 0;
        }
    }
    return 1;
}

int wsjtx_wsprcode_unpack(const int8_t data[11],
    char *hashtab, char *loctab, char msg[23],
    char call[13])
{
    int32_t n1, n2;
    int n3, ndbm, ihash, nadd, noprint = 0;
    int ntype;
    char grid[5], grid6[7], cdbm[4];

    wsjtx_wsprcode_unpack50(data, &n1, &n2);
    if (!wspr_unpackcall(n1, call))
        return 0;
    if (!wspr_unpackgrid(n2, grid))
        return 0;
    ntype = (int)((n2 & 127) - 64);
    call[12] = '\0';
    grid[4] = '\0';
    if (ntype >= 0 && ntype <= 62) {
        int nu = ntype % 10;

        if (nu == 0 || nu == 3 || nu == 7) {
            ndbm = ntype;
            memset(msg, 0, 23);
            snprintf(cdbm, sizeof(cdbm), "%2d", ndbm);
            wspr_append(msg, 23, call, strlen(call));
            wspr_append(msg, 23, " ", 1);
            wspr_append(msg, 23, grid, 4);
            wspr_append(msg, 23, " ", 1);
            wspr_append(msg, 23, cdbm, 2);
            ihash = (int)wsjtx_wsprcode_nhash(call);
            wspr_copy(hashtab + ihash * 13, 13, call);
            wspr_copy(loctab + ihash * 5, 5, grid);
        } else {
            nadd = nu;
            if (nu > 3)
                nadd = nu - 3;
            if (nu > 7)
                nadd = nu - 7;
            n3 = (int)(n2 / 128 + 32768 * (nadd - 1));
            if (!wspr_unpackpfx(n3, call))
                return 0;
            ndbm = ntype - nadd;
            memset(msg, 0, 23);
            snprintf(cdbm, sizeof(cdbm), "%2d", ndbm);
            wspr_append(msg, 23, call, strlen(call));
            wspr_append(msg, 23, " ", 1);
            wspr_append(msg, 23, cdbm, 2);
            nu = ndbm % 10;
            if (nu == 0 || nu == 3 || nu == 7 || nu == 10) {
                ihash = (int)wsjtx_wsprcode_nhash(call);
                wspr_copy(hashtab + ihash * 13, 13, call);
            } else {
                noprint = 1;
            }
        }
    } else if (ntype < 0) {
        size_t len = 6;
        int nu;

        ndbm = -(ntype + 1);
        memset(grid6, 0, sizeof(grid6));
        wspr_append(grid6, sizeof(grid6), call + len - 1, 1);
        wspr_append(grid6, sizeof(grid6), call, len - 1);
        nu = ndbm % 10;
        if ((nu != 0 && nu != 3 && nu != 7 && nu != 10) ||
            !isalpha((unsigned char)grid6[0]) ||
            !isalpha((unsigned char)grid6[1]) ||
            !isdigit((unsigned char)grid6[2]) ||
            !isdigit((unsigned char)grid6[3]))
            noprint = 1;
        ihash = (int)((n2 - ntype - 64) / 128);
        if (hashtab[ihash * 13] != '\0')
            snprintf(call, 13, "<%s>", hashtab + ihash * 13);
        else
            memcpy(call, "<...>", 6);
        memset(msg, 0, 23);
        snprintf(cdbm, sizeof(cdbm), "%2d", ndbm);
        wspr_append(msg, 23, call, strlen(call));
        wspr_append(msg, 23, " ", 1);
        wspr_append(msg, 23, grid6, strlen(grid6));
        wspr_append(msg, 23, " ", 1);
        wspr_append(msg, 23, cdbm, 2);
        if (ntype == -64)
            noprint = 1;
    }
    return noprint == 0;
}

#define wspr_rot(x, k) (((x) << (k)) | ((x) >> (32 - (k))))

#define wspr_mix(a, b, c) { \
    (a) -= (c); (a) ^= wspr_rot((c), 4); (c) += (b); \
    (b) -= (a); (b) ^= wspr_rot((a), 6); (a) += (c); \
    (c) -= (b); (c) ^= wspr_rot((b), 8); (b) += (a); \
    (a) -= (c); (a) ^= wspr_rot((c), 16); (c) += (b); \
    (b) -= (a); (b) ^= wspr_rot((a), 19); (a) += (c); \
    (c) -= (b); (c) ^= wspr_rot((b), 4); (b) += (a); \
}

#define wspr_final(a, b, c) { \
    (c) ^= (b); (c) -= wspr_rot((b), 14); \
    (a) ^= (c); (a) -= wspr_rot((c), 11); \
    (b) ^= (a); (b) -= wspr_rot((a), 25); \
    (c) ^= (b); (c) -= wspr_rot((b), 16); \
    (a) ^= (c); (a) -= wspr_rot((c), 4); \
    (b) ^= (a); (b) -= wspr_rot((a), 14); \
    (c) ^= (b); (c) -= wspr_rot((b), 24); \
}

uint32_t wsjtx_wsprcode_nhash(const char *call)
{
    uint32_t a, b, c;
    size_t length = strlen(call);
    union {
        const void *ptr;
        size_t i;
    } u;

    a = b = c = 0xdeadbeef + (uint32_t)length + 146;
    u.ptr = call;
    if ((u.i & 0x3) == 0) {
        const uint32_t *k = (const uint32_t *)call;

        while (length > 12) {
            a += k[0];
            b += k[1];
            c += k[2];
            wspr_mix(a, b, c);
            length -= 12;
            k += 3;
        }
        switch (length) {
        case 12:
            c += k[2];
            b += k[1];
            a += k[0];
            break;
        case 11:
            c += (k[2] & 0xffffff);
            b += k[1];
            a += k[0];
            break;
        case 10:
            c += (k[2] & 0xffff);
            b += k[1];
            a += k[0];
            break;
        case 9:
            c += (k[2] & 0xff);
            b += k[1];
            a += k[0];
            break;
        case 8:
            b += k[1];
            a += k[0];
            break;
        case 7:
            b += (k[1] & 0xffffff);
            a += k[0];
            break;
        case 6:
            b += (k[1] & 0xffff);
            a += k[0];
            break;
        case 5:
            b += (k[1] & 0xff);
            a += k[0];
            break;
        case 4:
            a += k[0];
            break;
        case 3:
            a += (k[0] & 0xffffff);
            break;
        case 2:
            a += (k[0] & 0xffff);
            break;
        case 1:
            a += (k[0] & 0xff);
            break;
        case 0:
            return c;
        }
    } else if ((u.i & 0x1) == 0) {
        const uint16_t *k = (const uint16_t *)call;
        const uint8_t *k8;

        while (length > 12) {
            a += k[0] + (((uint32_t)k[1]) << 16);
            b += k[2] + (((uint32_t)k[3]) << 16);
            c += k[4] + (((uint32_t)k[5]) << 16);
            wspr_mix(a, b, c);
            length -= 12;
            k += 6;
        }
        k8 = (const uint8_t *)k;
        switch (length) {
        case 12:
            c += k[4] + (((uint32_t)k[5]) << 16);
            b += k[2] + (((uint32_t)k[3]) << 16);
            a += k[0] + (((uint32_t)k[1]) << 16);
            break;
        case 11:
            c += ((uint32_t)k8[10]) << 16;
            /* fall through */
        case 10:
            c += k[4];
            b += k[2] + (((uint32_t)k[3]) << 16);
            a += k[0] + (((uint32_t)k[1]) << 16);
            break;
        case 9:
            c += k8[8];
            /* fall through */
        case 8:
            b += k[2] + (((uint32_t)k[3]) << 16);
            a += k[0] + (((uint32_t)k[1]) << 16);
            break;
        case 7:
            b += ((uint32_t)k8[6]) << 16;
            /* fall through */
        case 6:
            b += k[2];
            a += k[0] + (((uint32_t)k[1]) << 16);
            break;
        case 5:
            b += k8[4];
            /* fall through */
        case 4:
            a += k[0] + (((uint32_t)k[1]) << 16);
            break;
        case 3:
            a += ((uint32_t)k8[2]) << 16;
            /* fall through */
        case 2:
            a += k[0];
            break;
        case 1:
            a += k8[0];
            break;
        case 0:
            return c;
        }
    } else {
        const uint8_t *k = (const uint8_t *)call;

        while (length > 12) {
            a += k[0];
            a += ((uint32_t)k[1]) << 8;
            a += ((uint32_t)k[2]) << 16;
            a += ((uint32_t)k[3]) << 24;
            b += k[4];
            b += ((uint32_t)k[5]) << 8;
            b += ((uint32_t)k[6]) << 16;
            b += ((uint32_t)k[7]) << 24;
            c += k[8];
            c += ((uint32_t)k[9]) << 8;
            c += ((uint32_t)k[10]) << 16;
            c += ((uint32_t)k[11]) << 24;
            wspr_mix(a, b, c);
            length -= 12;
            k += 12;
        }
        switch (length) {
        case 12:
            c += ((uint32_t)k[11]) << 24;
            /* fall through */
        case 11:
            c += ((uint32_t)k[10]) << 16;
            /* fall through */
        case 10:
            c += ((uint32_t)k[9]) << 8;
            /* fall through */
        case 9:
            c += k[8];
            /* fall through */
        case 8:
            b += ((uint32_t)k[7]) << 24;
            /* fall through */
        case 7:
            b += ((uint32_t)k[6]) << 16;
            /* fall through */
        case 6:
            b += ((uint32_t)k[5]) << 8;
            /* fall through */
        case 5:
            b += k[4];
            /* fall through */
        case 4:
            a += ((uint32_t)k[3]) << 24;
            /* fall through */
        case 3:
            a += ((uint32_t)k[2]) << 16;
            /* fall through */
        case 2:
            a += ((uint32_t)k[1]) << 8;
            /* fall through */
        case 1:
            a += k[0];
            break;
        case 0:
            return c;
        }
    }
    wspr_final(a, b, c);
    c = (32767 & c);
    return c;
}
