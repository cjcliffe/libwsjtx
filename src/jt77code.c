/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt77code.h>

#define JT77_MAXHASH 1000
#define JT77_MAXRECENT 10

struct wsjtx_jt77code {
    char calls10[1024][13];
    char calls12[4096][13];
    char calls22[JT77_MAXHASH][13];
    char recent_calls[JT77_MAXRECENT][13];
    char mycall13[13];
    char dxcall13[13];
    char dxbase[6];
    int ihash22[JT77_MAXHASH];
    int nzhash;
    int n28a;
    int n28b;
    char mycall13_0[13];
    char dxcall13_0[13];
    int mycall13_set;
    int dxcall13_set;
    int hashmy10;
    int hashmy12;
    int hashmy22;
    int hashdx10;
    int hashdx12;
    int hashdx22;
};

wsjtx_jt77code_t *wsjtx_jt77code_alloc(void)
{
    wsjtx_jt77code_t *c =
        (wsjtx_jt77code_t *)calloc(1, sizeof(*c));
    int i;

    if (c == NULL)
        return NULL;
    memset(c->calls10, ' ', sizeof(c->calls10));
    memset(c->calls12, ' ', sizeof(c->calls12));
    memset(c->calls22, ' ', sizeof(c->calls22));
    memset(c->recent_calls, ' ', sizeof(c->recent_calls));
    memset(c->mycall13, ' ', sizeof(c->mycall13));
    memset(c->dxcall13, ' ', sizeof(c->dxcall13));
    memset(c->dxbase, ' ', sizeof(c->dxbase));
    memset(c->mycall13_0, ' ', sizeof(c->mycall13_0));
    memset(c->dxcall13_0, ' ', sizeof(c->dxcall13_0));
    for (i = 0; i < JT77_MAXHASH; i++)
        c->ihash22[i] = -1;
    return c;
}

void wsjtx_jt77code_free(wsjtx_jt77code_t *c)
{
    free(c);
}

void wsjtx_jt77code_set_mycall(wsjtx_jt77code_t *c, const char *call)
{
    size_t n = strlen(call);

    memset(c->mycall13, ' ', 13);
    if (n > 13)
        n = 13;
    memcpy(c->mycall13, call, n);
}

void wsjtx_jt77code_set_dxcall(wsjtx_jt77code_t *c, const char *call)
{
    size_t n = strlen(call);

    memset(c->dxcall13, ' ', 13);
    if (n > 13)
        n = 13;
    memcpy(c->dxcall13, call, n);
}

void wsjtx_jt77code_set_dxbase(wsjtx_jt77code_t *c, const char *base)
{
    size_t n = strlen(base);

    memset(c->dxbase, ' ', 6);
    if (n > 6)
        n = 6;
    memcpy(c->dxbase, base, n);
}

/* 1-based index of ch in s, or 0. */
static int jt77_index(const char *s, int n, char ch)
{
    int i;

    for (i = 0; i < n; i++) {
        if (s[i] == ch)
            return i + 1;
    }
    return 0;
}

static int jt77_trim_len(const char *s, int n)
{
    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

/* Blank-padded equality of different-length fields. */
static int jt77_field_eq(const char *a, int na, const char *b, int nb)
{
    int i, n = na > nb ? na : nb;

    for (i = 0; i < n; i++) {
        char ca = i < na ? a[i] : ' ';
        char cb = i < nb ? b[i] : ' ';

        if (ca != cb)
            return 0;
    }
    return 1;
}

/* Write value as width binary digits, MSB first. Values outside
 * range fill with stars like the Fortran B edit descriptor. */
static void jt77_put_bits(char *dst, int pos, int width, int64_t value)
{
    int64_t limit = width >= 63 ? INT64_MAX : ((int64_t)1 << width);
    int i;

    if (value < 0 || value >= limit) {
        for (i = 0; i < width; i++)
            dst[pos + i] = '*';
        return;
    }
    for (i = 0; i < width; i++)
        dst[pos + i] = (value >> (width - 1 - i)) & 1 ? '1' : '0';
}

static int64_t jt77_get_bits(const char *src, int pos, int width)
{
    int64_t v = 0;
    int i;

    for (i = 0; i < width; i++)
        v = 2 * v + (src[pos + i] == '1');
    return v;
}

static int jt77_ihashcall(const char *c0, int m)
{
    static const char *c =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/";
    uint64_t n8 = 0;
    int i;

    for (i = 0; i < 11; i++) {
        int j = jt77_index(c, 38, c0[i]) - 1;

        n8 = 38 * n8 + (uint64_t)j;
    }
    return (int)((47055833459ULL * n8) >> (64 - m));
}

/* Wrap a cached call in brackets, truncating like the
 * Fortran assignment when the call fills the field. */
static void jt77_wrap_call(const char *call, char c13[13])
{
    int n = jt77_trim_len(call, 13);
    int k = n > 12 ? 12 : n;

    c13[0] = '<';
    memcpy(c13 + 1, call, (size_t)k);
    if (1 + k < 13) {
        c13[1 + k] = '>';
        memset(c13 + 2 + k, ' ', (size_t)(11 - k));
    }
}

static void jt77_hash10(wsjtx_jt77code_t *c, int n10, char c13[13])
{
    memcpy(c13, "<...>        ", 13);
    if (n10 < 0 || n10 > 1023)
        return;
    if (jt77_trim_len(c->calls10[n10], 13) > 0)
        jt77_wrap_call(c->calls10[n10], c13);
}

static void jt77_hash12(wsjtx_jt77code_t *c, int n12, char c13[13])
{
    memcpy(c13, "<...>        ", 13);
    if (n12 < 0 || n12 > 4095)
        return;
    if (jt77_trim_len(c->calls12[n12], 13) > 0)
        jt77_wrap_call(c->calls12[n12], c13);
}

static void jt77_hash22(wsjtx_jt77code_t *c, int n22, char c13[13])
{
    int i;

    memcpy(c13, "<...>        ", 13);
    for (i = 0; i < c->nzhash; i++) {
        if (c->ihash22[i] == n22) {
            jt77_wrap_call(c->calls22[i], c13);
            return;
        }
    }
}

int wsjtx_jt77code_is_standard_call(const char callsign12[12])
{
    int n = jt77_trim_len(callsign12, 12);
    int i, iarea, npdig, nplet, nslet;

    iarea = 1;
    for (i = n; i >= 2; i--) {
        if (callsign12[i - 1] >= '0' && callsign12[i - 1] <= '9') {
            iarea = i;
            break;
        }
    }
    npdig = 0;
    nplet = 0;
    for (i = 1; i <= iarea - 1; i++) {
        if (callsign12[i - 1] >= '0' && callsign12[i - 1] <= '9')
            npdig++;
        if (callsign12[i - 1] >= 'A' && callsign12[i - 1] <= 'Z')
            nplet++;
    }
    nslet = 0;
    for (i = iarea + 1; i <= n; i++) {
        if (callsign12[i - 1] >= 'A' && callsign12[i - 1] <= 'Z')
            nslet++;
    }
    if (iarea < 2 || iarea > 3 || nplet == 0 ||
        npdig >= iarea - 1 || nslet > 3)
        return 0;
    return 1;
}

void wsjtx_jt77code_save_hash_call(wsjtx_jt77code_t *c,
    const char c13[13], int *n10, int *n12, int *n22)
{
    char cw[13];
    int i, found;

    memcpy(cw, c13, 13);
    if (cw[0] == ' ' || memcmp(cw, "<...>", 5) == 0)
        return;
    if (cw[0] == '<') {
        memmove(cw, cw + 1, 12);
        cw[12] = ' ';
    }
    i = jt77_index(cw, 13, '>');
    if (i > 0)
        memset(cw + i - 1, ' ', (size_t)(14 - i));
    if (jt77_trim_len(cw, 13) < 3)
        return;
    *n10 = jt77_ihashcall(cw, 10);
    if (*n10 >= 0 && *n10 <= 1023 && memcmp(cw, c->mycall13, 13) != 0)
        memcpy(c->calls10[*n10], cw, 13);
    *n12 = jt77_ihashcall(cw, 12);
    if (*n12 >= 0 && *n12 <= 4095 && memcmp(cw, c->mycall13, 13) != 0)
        memcpy(c->calls12[*n12], cw, 13);
    *n22 = jt77_ihashcall(cw, 22);
    found = 0;
    for (i = 0; i < JT77_MAXHASH; i++) {
        if (c->ihash22[i] == *n22) {
            memcpy(c->calls22[i], cw, 13);
            found = 1;
        }
    }
    if (found)
        return;
    memmove(&c->ihash22[1], &c->ihash22[0],
        (JT77_MAXHASH - 1) * sizeof(int));
    memmove(&c->calls22[1], &c->calls22[0],
        (JT77_MAXHASH - 1) * 13);
    c->ihash22[0] = *n22;
    memcpy(c->calls22[0], cw, 13);
    if (c->nzhash < JT77_MAXHASH)
        c->nzhash++;
}

void wsjtx_jt77code_recent_call(wsjtx_jt77code_t *c, int index,
    char out[13])
{
    memcpy(out, c->recent_calls[index], 13);
}

static void jt77_add_recent(wsjtx_jt77code_t *c, const char *callsign)
{
    int i, ladd = 1;

    for (i = 0; i < JT77_MAXRECENT - 1; i++) {
        if (memcmp(c->recent_calls[i], callsign, 13) == 0)
            ladd = 0;
    }
    if (ladd) {
        for (i = JT77_MAXRECENT - 1; i > 0; i--)
            memcpy(c->recent_calls[i], c->recent_calls[i - 1], 13);
        memcpy(c->recent_calls[0], callsign, 13);
    }
}

/* Check a putative callsign; bc is the tentative base call. */
static void jt77_chkcall(const char *w, char bc[6], int *cok)
{
    int n1, i0, i, nbc, i1, n;

    *cok = 1;
    memcpy(bc, w, 6);
    n1 = jt77_trim_len(w, 13);
    if (n1 > 11)
        goto fail;
    if (jt77_index(w, n1, '.') >= 1)
        goto fail;
    if (jt77_index(w, n1, '+') >= 1)
        goto fail;
    if (jt77_index(w, n1, '-') >= 1)
        goto fail;
    if (jt77_index(w, n1, '?') >= 1)
        goto fail;
    if (n1 > 6 && jt77_index(w, n1, '/') <= 0)
        goto fail;
    i0 = jt77_index(w, n1, '/');
    {
        int a = i0 - 1, b = n1 - i0;

        if ((a > b ? a : b) > 6)
            goto fail;
    }
    if (i0 >= 2 && i0 <= n1 - 1) {
        if (i0 - 1 <= n1 - i0) {
            int m = n1 - i0;

            if (m > 6)
                m = 6;
            memcpy(bc, w + i0, (size_t)m);
            memset(bc + m, ' ', (size_t)(6 - m));
        } else {
            int m = i0 - 1;

            if (m > 6)
                m = 6;
            memcpy(bc, w, (size_t)m);
            memset(bc + m, ' ', (size_t)(6 - m));
        }
    }
    nbc = jt77_trim_len(bc, 6);
    if (nbc > 6)
        goto fail;
    if (!((bc[0] >= 'A' && bc[0] <= 'Z') ||
            (bc[1] >= 'A' && bc[1] <= 'Z')))
        goto fail;
    if (bc[0] == 'Q' && memcmp(bc, "QU1RK", 5) != 0)
        goto fail;
    i1 = 0;
    if (bc[1] >= '0' && bc[1] <= '9')
        i1 = 2;
    if (bc[2] >= '0' && bc[2] <= '9')
        i1 = 3;
    if (i1 == 0)
        goto fail;
    if (i1 == nbc)
        goto fail;
    n = 0;
    for (i = i1; i < nbc; i++) {
        if (bc[i] < 'A' || bc[i] > 'Z')
            goto fail;
        n++;
    }
    if (n >= 1 && n <= 3)
        return;
fail:
    *cok = 0;
}

int wsjtx_jt77code_pack28(wsjtx_jt77code_t *c, const char c13in[13])
{
    static const char *a1 =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const char *a2 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const char *a3 = "0123456789";
    static const char *a4 = " ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    char c13[13];
    int n28 = -1;
    int n10, n12, n22;
    int i, n, iarea, npdig, nplet, nslet;

    memcpy(c13, c13in, 13);
    if (memcmp(c13, "DE ", 3) == 0) {
        n28 = 0;
        goto done;
    }
    if (memcmp(c13, "QRZ ", 4) == 0) {
        n28 = 1;
        goto done;
    }
    if (memcmp(c13, "CQ ", 3) == 0) {
        n28 = 2;
        goto done;
    }
    if (memcmp(c13, "CQ_", 3) == 0) {
        n = jt77_trim_len(c13, 13);
        if (n >= 4 && n <= 7) {
            int nlet = 0, nnum = 0;

            for (i = 3; i < n; i++) {
                if (c13[i] >= 'A' && c13[i] <= 'Z')
                    nlet++;
                if (c13[i] >= '0' && c13[i] <= '9')
                    nnum++;
            }
            if (nnum == 3 && nlet == 0) {
                int nqsy = (c13[3] - '0') * 100 +
                    (c13[4] - '0') * 10 + (c13[5] - '0');

                n28 = 3 + nqsy;
                goto done;
            }
            if (nlet >= 1 && nlet <= 4 && nnum == 0) {
                char c4[4];
                int m = 0;

                memset(c4, ' ', 4);
                memcpy(c4 + 4 - (n - 3), c13 + 3, (size_t)(n - 3));
                for (i = 0; i < 4; i++) {
                    int j = 0;

                    if (c4[i] >= 'A' && c4[i] <= 'Z')
                        j = c4[i] - 'A' + 1;
                    m = 27 * m + j;
                }
                n28 = 3 + 1000 + m;
                goto done;
            }
        }
    }
    if (c13[0] == '<') {
        char cw[13];
        int i2;

        wsjtx_jt77code_save_hash_call(c, c13, &n10, &n12, &n22);
        memcpy(cw, c13, 13);
        i2 = jt77_index(cw, 13, '>');
        n = i2 > 0 ? i2 - 2 : 11;
        memset(cw, ' ', 13);
        if (n > 0)
            memcpy(cw, c13 + 1, (size_t)(n > 12 ? 12 : n));
        n22 = jt77_ihashcall(cw, 22);
        n28 = 2063592 + n22;
        goto done;
    }
    iarea = -1;
    n = jt77_trim_len(c13, 13);
    for (i = n; i >= 2; i--) {
        if (c13[i - 1] >= '0' && c13[i - 1] <= '9')
            break;
    }
    iarea = i;
    npdig = 0;
    nplet = 0;
    for (i = 1; i < iarea; i++) {
        if (c13[i - 1] >= '0' && c13[i - 1] <= '9')
            npdig++;
        if (c13[i - 1] >= 'A' && c13[i - 1] <= 'Z')
            nplet++;
    }
    nslet = 0;
    for (i = iarea + 1; i <= n; i++) {
        if (c13[i - 1] >= 'A' && c13[i - 1] <= 'Z')
            nslet++;
    }
    if (iarea < 2 || iarea > 3 || nplet == 0 ||
        npdig >= iarea - 1 || nslet > 3) {
        wsjtx_jt77code_save_hash_call(c, c13, &n10, &n12, &n22);
        n22 = jt77_ihashcall(c13, 22);
        n28 = 2063592 + n22;
        goto done;
    }
    {
        char callsign[6];
        int i1, i2, i3, i4, i5, i6;

        wsjtx_jt77code_save_hash_call(c, c13, &n10, &n12, &n22);
        if (iarea == 2) {
            callsign[0] = ' ';
            memcpy(callsign + 1, c13, 5);
        } else {
            memcpy(callsign, c13, 6);
        }
        i1 = jt77_index(a1, 37, callsign[0]) - 1;
        i2 = jt77_index(a2, 36, callsign[1]) - 1;
        i3 = jt77_index(a3, 10, callsign[2]) - 1;
        i4 = jt77_index(a4, 27, callsign[3]) - 1;
        i5 = jt77_index(a4, 27, callsign[4]) - 1;
        i6 = jt77_index(a4, 27, callsign[5]) - 1;
        n28 = 36 * 10 * 27 * 27 * 27 * i1 + 10 * 27 * 27 * 27 * i2 +
            27 * 27 * 27 * i3 + 27 * 27 * i4 + 27 * i5 + i6;
        n28 = n28 + 2063592 + 4194304;
    }
done:
    return n28 & 0xfffffff;
}

int wsjtx_jt77code_unpack28(wsjtx_jt77code_t *c, int n28in, char c13[13])
{
    static const char *c1 =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const char *c2 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const char *c3 = "0123456789";
    static const char *c4 = " ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    int n28 = n28in;
    int ok = 1;
    int i0;

    memset(c13, ' ', 13);
    if (n28 < 2063592) {
        if (n28 == 0)
            memcpy(c13, "DE", 2);
        if (n28 == 1)
            memcpy(c13, "QRZ", 3);
        if (n28 == 2)
            memcpy(c13, "CQ", 2);
        if (n28 <= 2)
            goto check;
        if (n28 <= 1002) {
            int q = n28 - 3;

            c13[0] = 'C';
            c13[1] = 'Q';
            c13[2] = '_';
            c13[3] = (char)('0' + q / 100);
            c13[4] = (char)('0' + (q / 10) % 10);
            c13[5] = (char)('0' + q % 10);
            goto check;
        }
        if (n28 <= 532443) {
            char tmp[4];
            int m = n28 - 1003;
            int i1 = m / (27 * 27 * 27);
            int i2, i3, i4, k;

            m -= 27 * 27 * 27 * i1;
            i2 = m / (27 * 27);
            m -= 27 * 27 * i2;
            i3 = m / 27;
            i4 = m - 27 * i3;
            tmp[0] = c4[i1];
            tmp[1] = c4[i2];
            tmp[2] = c4[i3];
            tmp[3] = c4[i4];
            k = 0;
            while (k < 4 && tmp[k] == ' ')
                k++;
            memcpy(c13, "CQ_", 3);
            memcpy(c13 + 3, tmp + k, (size_t)(4 - k));
            goto check;
        }
    }
    n28 -= 2063592;
    if (n28 < 4194304) {
        jt77_hash22(c, n28, c13);
        goto check;
    }
    {
        int n = n28 - 4194304;
        int i1 = n / (36 * 10 * 27 * 27 * 27);
        int i2, i3, i4, i5, i6, k;
        char tmp[6];

        n -= 36 * 10 * 27 * 27 * 27 * i1;
        i2 = n / (10 * 27 * 27 * 27);
        n -= 10 * 27 * 27 * 27 * i2;
        i3 = n / (27 * 27 * 27);
        n -= 27 * 27 * 27 * i3;
        i4 = n / (27 * 27);
        n -= 27 * 27 * i4;
        i5 = n / 27;
        i6 = n - 27 * i5;
        tmp[0] = c1[i1];
        tmp[1] = c2[i2];
        tmp[2] = c3[i3];
        tmp[3] = c4[i4];
        tmp[4] = c4[i5];
        tmp[5] = c4[i6];
        k = 0;
        while (k < 6 && tmp[k] == ' ')
            k++;
        memcpy(c13, tmp + k, (size_t)(6 - k));
    }
check:
    i0 = jt77_index(c13, 13, ' ');
    if (i0 != 0 && i0 < jt77_trim_len(c13, 13)) {
        memcpy(c13, "QU1RK", 5);
        memset(c13 + 5, ' ', 8);
        ok = 0;
    }
    return ok;
}

/* Split msg into words: upper-case, collapse blanks in msg,
 * truncate words to 13 chars. */
static void jt77_split77(wsjtx_jt77code_t *c, char *msg,
    char w[19][13], int *nwords)
{
    int iz, i, j, k, n;
    char c0, bcall[6];
    int ok;

    (void)c;
    memset(w, ' ', 19 * 13);
    iz = jt77_trim_len(msg, 37);
    j = 0;
    k = 0;
    n = 0;
    c0 = ' ';
    for (i = 0; i < iz; i++) {
        char ch = msg[i];

        if (ch == ' ' && c0 == ' ')
            continue;
        if (ch != ' ' && c0 == ' ') {
            k++;
            n = 0;
        }
        n++;
        if (ch >= 'a' && ch <= 'z')
            ch = (char)(ch - 'a' + 'A');
        msg[j] = ch;
        j++;
        if (k <= 19 && n <= 13)
            w[k - 1][n - 1] = ch;
        c0 = ch;
    }
    memset(msg + j, ' ', (size_t)(37 - j));
    *nwords = k;
    if (*nwords < 3)
        return;
    jt77_chkcall(w[2], bcall, &ok);
    if (ok && memcmp(w[0], "CQ ", 3) == 0) {
        memcpy(w[0], "CQ_", 3);
        memcpy(w[0] + 3, w[1], 10);
        memmove(w[1], w[2], 11 * 13);
        (*nwords)--;
    }
}

/* List-directed integer read of a blank-padded field. */
static int jt77_read_int(const char *s, int n, int *v)
{
    int i = 0, neg = 0, ndig = 0;
    int64_t val = 0;

    while (i < n && s[i] == ' ')
        i++;
    if (i < n && (s[i] == '-' || s[i] == '+')) {
        neg = s[i] == '-';
        i++;
    }
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        val = 10 * val + (s[i] - '0');
        ndig++;
        i++;
    }
    if (ndig == 0)
        return 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t'))
        i++;
    if (i < n && s[i] != '/' && s[i] != ',')
        return 0;
    if (neg)
        val = -val;
    if (val < INT32_MIN || val > INT32_MAX)
        return 0;
    *v = (int)val;
    return 1;
}

static void jt77_mp_add(unsigned char *w, const unsigned char *u,
    int n, int iv)
{
    int carry = iv;
    int j;

    for (j = n - 1; j >= 0; j--) {
        int t = u[j] + carry;

        w[j + 1] = (unsigned char)(t & 0xff);
        carry = t >> 8;
    }
    w[0] = (unsigned char)(carry & 0xff);
}

static void jt77_mp_mult(unsigned char *w, const unsigned char *u,
    int n, int iv)
{
    int carry = 0;
    int j;

    for (j = n - 1; j >= 0; j--) {
        int t = u[j] * iv + carry;

        w[j + 1] = (unsigned char)(t & 0xff);
        carry = t >> 8;
    }
    w[0] = (unsigned char)(carry & 0xff);
}

static void jt77_mp_div(unsigned char *w, const unsigned char *u,
    int n, int iv, int *ir)
{
    int r = 0;
    int j;

    for (j = 0; j < n; j++) {
        int t = 256 * r + u[j];

        w[j] = (unsigned char)(t / iv);
        r = t % iv;
    }
    *ir = r;
}

static void jt77_packtext77(const char *c13, char *c71)
{
    static const char *c =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
    unsigned char qa[10], qb[10];
    char w[13];
    int i, k;

    memset(qa, 0, sizeof(qa));
    k = jt77_trim_len(c13, 13);
    memset(w, ' ', 13);
    memcpy(w + 13 - k, c13, (size_t)k);
    for (i = 0; i < 13; i++) {
        int j = jt77_index(c, 42, w[i]) - 1;

        if (j < 0)
            j = 0;
        jt77_mp_mult(qb, qa + 1, 9, 42);
        jt77_mp_add(qa, qb + 1, 9, j);
    }
    jt77_put_bits(c71, 0, 7, qa[1]);
    for (i = 0; i < 8; i++)
        jt77_put_bits(c71, 7 + 8 * i, 8, qa[2 + i]);
}

static void jt77_unpacktext77(const char *c71, char *c13)
{
    static const char *c =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
    unsigned char qa[10], qb[10];
    int i, ir;

    qa[0] = 0;
    qa[1] = (unsigned char)jt77_get_bits(c71, 0, 7);
    for (i = 0; i < 8; i++)
        qa[2 + i] = (unsigned char)jt77_get_bits(c71, 7 + 8 * i, 8);
    for (i = 12; i >= 0; i--) {
        jt77_mp_div(qb, qa + 1, 9, 42, &ir);
        c13[i] = c[ir];
        memcpy(qa + 1, qb, 9);
    }
}

static void jt77_to_grid4(int n, char *grid4, int *ok)
{
    int j1, j2, j3, j4;

    *ok = 0;
    j1 = n / 1800;
    if (j1 < 0 || j1 > 17)
        return;
    n -= j1 * 1800;
    j2 = n / 100;
    if (j2 < 0 || j2 > 17)
        return;
    n -= j2 * 100;
    j3 = n / 10;
    if (j3 < 0 || j3 > 9)
        return;
    j4 = n - j3 * 10;
    if (j4 < 0 || j4 > 9)
        return;
    grid4[0] = (char)(j1 + 'A');
    grid4[1] = (char)(j2 + 'A');
    grid4[2] = (char)(j3 + '0');
    grid4[3] = (char)(j4 + '0');
    *ok = 1;
}

static void jt77_to_grid6(int n, char *grid6, int *ok)
{
    int j1, j2, j3, j4, j5, j6;

    *ok = 0;
    j1 = n / 1036800;
    if (j1 < 0 || j1 > 17)
        return;
    n -= j1 * 1036800;
    j2 = n / 57600;
    if (j2 < 0 || j2 > 17)
        return;
    n -= j2 * 57600;
    j3 = n / 5760;
    if (j3 < 0 || j3 > 9)
        return;
    n -= j3 * 5760;
    j4 = n / 576;
    if (j4 < 0 || j4 > 9)
        return;
    n -= j4 * 576;
    j5 = n / 24;
    if (j5 < 0 || j5 > 23)
        return;
    j6 = n - j5 * 24;
    if (j6 < 0 || j6 > 23)
        return;
    grid6[0] = (char)(j1 + 'A');
    grid6[1] = (char)(j2 + 'A');
    grid6[2] = (char)(j3 + '0');
    grid6[3] = (char)(j4 + '0');
    grid6[4] = (char)(j5 + 'A');
    grid6[5] = (char)(j6 + 'A');
    *ok = 1;
}

static void jt77_to_grid(int n, char *grid6, int *ok)
{
    int j1, j2, j3, j4, j5, j6;

    *ok = 0;
    j1 = n / 1125000;
    if (j1 < 0 || j1 > 17)
        return;
    n -= j1 * 1125000;
    j2 = n / 62500;
    if (j2 < 0 || j2 > 17)
        return;
    n -= j2 * 62500;
    j3 = n / 6250;
    if (j3 < 0 || j3 > 9)
        return;
    n -= j3 * 6250;
    j4 = n / 625;
    if (j4 < 0 || j4 > 9)
        return;
    n -= j4 * 625;
    j5 = n / 25;
    if (j5 < 0 || j5 > 24)
        return;
    j6 = n - j5 * 25;
    if (j6 < 0 || j6 > 24)
        return;
    memset(grid6, ' ', 6);
    grid6[0] = (char)(j1 + 'A');
    grid6[1] = (char)(j2 + 'A');
    grid6[2] = (char)(j3 + '0');
    grid6[3] = (char)(j4 + '0');
    if (j5 != 24 || j6 != 24) {
        grid6[4] = (char)(j5 + 'A');
        grid6[5] = (char)(j6 + 'A');
    }
    *ok = 1;
}

static int jt77_is_grid4(const char *g)
{
    return jt77_trim_len(g, 4) == 4 &&
        g[0] >= 'A' && g[0] <= 'R' &&
        g[1] >= 'A' && g[1] <= 'R' &&
        g[2] >= '0' && g[2] <= '9' &&
        g[3] >= '0' && g[3] <= '9';
}

static int jt77_is_grid6(const char *g)
{
    int n = jt77_trim_len(g, 6);

    return n == 6 &&
        g[0] >= 'A' && g[0] <= 'R' &&
        g[1] >= 'A' && g[1] <= 'R' &&
        g[2] >= '0' && g[2] <= '9' &&
        g[3] >= '0' && g[3] <= '9' &&
        g[4] >= 'A' && g[4] <= 'X' &&
        g[5] >= 'A' && g[5] <= 'X';
}

/* Type 0.1: DXpedition. */
static void jt77_pack77_01(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77)
{
    char bcall1[6], bcall2[6], c13[13];
    int ok1, ok2, n, i2, n5, n10, n12, n22;

    if (nwords != 5)
        return;
    if (!jt77_field_eq(w[1], 13, "RR73;", 5))
        return;
    if (w[3][0] != '<')
        return;
    if (jt77_index(w[3], 13, '>') < 1)
        return;
    n = -99;
    jt77_read_int(w[4], 13, &n);
    if (n == -99)
        return;
    n5 = (n + 30) / 2;
    if (n5 < 0)
        n5 = 0;
    if (n5 > 31)
        n5 = 31;
    jt77_chkcall(w[0], bcall1, &ok1);
    if (!ok1)
        return;
    jt77_chkcall(w[2], bcall2, &ok2);
    if (!ok2)
        return;
    *i3 = 0;
    *n3 = 1;
    c->n28a = wsjtx_jt77code_pack28(c, w[0]);
    c->n28b = wsjtx_jt77code_pack28(c, w[2]);
    wsjtx_jt77code_save_hash_call(c, w[3], &n10, &n12, &n22);
    i2 = jt77_index(w[3], 13, '>');
    memset(c13, ' ', 13);
    if (i2 > 2)
        memcpy(c13, w[3] + 1, (size_t)(i2 - 2));
    n10 = jt77_ihashcall(c13, 10);
    jt77_put_bits(c77, 0, 28, c->n28a);
    jt77_put_bits(c77, 28, 28, c->n28b);
    jt77_put_bits(c77, 56, 10, n10);
    jt77_put_bits(c77, 66, 5, n5);
    jt77_put_bits(c77, 71, 3, *n3);
    jt77_put_bits(c77, 74, 3, *i3);
}

static const char *jt77_csec[86] = {
    "AB ", "AK ", "AL ", "AR ", "AZ ", "BC ", "CO ", "CT ", "DE ", "EB ",
    "EMA", "ENY", "EPA", "EWA", "GA ", "GH ", "IA ", "ID ", "IL ", "IN ",
    "KS ", "KY ", "LA ", "LAX", "NS ", "MB ", "MDC", "ME ", "MI ", "MN ",
    "MO ", "MS ", "MT ", "NC ", "ND ", "NE ", "NFL", "NH ", "NL ", "NLI",
    "NM ", "NNJ", "NNY", "TER", "NTX", "NV ", "OH ", "OK ", "ONE", "ONN",
    "ONS", "OR ", "ORG", "PAC", "PR ", "QC ", "RI ", "SB ", "SC ", "SCV",
    "SD ", "SDG", "SF ", "SFL", "SJV", "SK ", "SNJ", "STX", "SV ", "TN ",
    "UT ", "VA ", "VI ", "VT ", "WCF", "WI ", "WMA", "WNY", "WPA", "WTX",
    "WV ", "WWA", "WY ", "DX ", "PE ", "NB "
};

/* Types 0.3 and 0.4: ARRL Field Day. */
static void jt77_pack77_03(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77)
{
    char bcall1[6], bcall2[6];
    int ok1, ok2, i, isec, ntx, nclass, m, ir, intx, j;

    if (nwords < 4 || nwords > 5)
        return;
    jt77_chkcall(w[0], bcall1, &ok1);
    jt77_chkcall(w[1], bcall2, &ok2);
    if (!ok1 || !ok2)
        return;
    isec = -1;
    for (i = 0; i < 86; i++) {
        if (memcmp(jt77_csec[i], w[nwords - 1], 3) == 0) {
            isec = i + 1;
            break;
        }
    }
    if (isec == -1)
        return;
    if (nwords == 5 && !jt77_field_eq(w[2], 13, "R", 1))
        return;
    ntx = -1;
    j = jt77_trim_len(w[nwords - 2], 13) - 1;
    if (j > 0)
        jt77_read_int(w[nwords - 2], j, &ntx);
    if (ntx < 1 || ntx > 32)
        return;
    nclass = w[nwords - 2][j] - 'A';
    m = jt77_trim_len(w[nwords - 1], 13);
    if (m < 2 || m > 3)
        return;
    *i3 = 0;
    *n3 = 3;
    intx = ntx - 1;
    if (intx >= 16) {
        *n3 = 4;
        intx = ntx - 17;
    }
    c->n28a = wsjtx_jt77code_pack28(c, w[0]);
    c->n28b = wsjtx_jt77code_pack28(c, w[1]);
    ir = jt77_field_eq(w[2], 13, "R", 1) ? 1 : 0;
    jt77_put_bits(c77, 0, 28, c->n28a);
    jt77_put_bits(c77, 28, 28, c->n28b);
    jt77_put_bits(c77, 56, 1, ir);
    jt77_put_bits(c77, 57, 4, intx);
    jt77_put_bits(c77, 61, 3, nclass);
    jt77_put_bits(c77, 64, 7, isec);
    jt77_put_bits(c77, 71, 3, *n3);
    jt77_put_bits(c77, 74, 3, *i3);
}

/* Type 0.6: WSPR. */
static void jt77_pack77_06(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77,
    int i3_hint, int n3_hint)
{
    static const char *a2 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    char bcall[6], grid6[6];
    int ok, m1, m2, m3;

    m1 = jt77_trim_len(w[0], 13);
    m2 = jt77_trim_len(w[1], 13);
    m3 = jt77_trim_len(w[2], 13);
    if (nwords == 3 && m1 >= 3 && m1 <= 6 && m2 == 4 && m3 <= 2) {
        char grid4[4];
        int idbm, igrid4;

        if (!jt77_is_grid4(w[1]))
            return;
        if (w[2][0] < '0' || w[2][0] > '9')
            return;
        if (m3 == 2 && (w[2][1] < '0' || w[2][1] > '9'))
            return;
        *i3 = 0;
        *n3 = 6;
        c->n28a = wsjtx_jt77code_pack28(c, w[0]);
        memcpy(grid4, w[1], 4);
        igrid4 = (grid4[0] - 'A') * 1800 + (grid4[1] - 'A') * 100 +
            (grid4[2] - '0') * 10 + (grid4[3] - '0');
        jt77_read_int(w[2], m3, &idbm);
        if (idbm < 0)
            idbm = 0;
        if (idbm > 60)
            idbm = 60;
        idbm = (int)(0.3f * idbm + 0.5f);
        jt77_put_bits(c77, 0, 28, c->n28a);
        jt77_put_bits(c77, 28, 15, igrid4);
        jt77_put_bits(c77, 43, 5, idbm);
        jt77_put_bits(c77, 48, 1, 0);
        jt77_put_bits(c77, 49, 1, 0);
        jt77_put_bits(c77, 50, 21, 0);
        jt77_put_bits(c77, 71, 3, *n3);
        jt77_put_bits(c77, 74, 3, *i3);
        return;
    }
    if (nwords == 2 && m1 >= 5 && m1 <= 10 && m2 <= 2) {
        char cw[13];
        int i1, idbm, npfx, n28;

        i1 = jt77_index(w[0], 13, '/');
        if (i1 < 2 || i1 == m1)
            return;
        if (w[1][0] < '0' || w[1][0] > '9')
            return;
        if (i1 == m1 - 3 && (w[0][m1 - 1] < '0' || w[0][m1 - 1] > '9'))
            return;
        if (m2 == 2 && (w[1][1] < '0' || w[1][1] > '9'))
            return;
        jt77_chkcall(w[0], bcall, &ok);
        if (!ok)
            return;
        if (i1 <= 4) {
            npfx = jt77_index(a2, 36, w[0][0]) - 1;
            if (i1 >= 3)
                npfx = 36 * npfx + jt77_index(a2, 36, w[0][1]) - 1;
            if (i1 == 4)
                npfx = 36 * npfx + jt77_index(a2, 36, w[0][2]) - 1;
        } else {
            if (m1 - i1 == 1)
                npfx = jt77_index(a2, 36, w[0][i1]) - 1;
            else if (m1 - i1 == 2)
                npfx = 36 * (jt77_index(a2, 36, w[0][i1]) - 1) +
                    jt77_index(a2, 36, w[0][i1 + 1]) - 1;
            else if (m1 - i1 == 3) {
                if (w[0][i1 + 2] < '0' || w[0][i1 + 2] > '9')
                    return;
                npfx = 360 * (jt77_index(a2, 36, w[0][i1]) - 1) +
                    10 * (jt77_index(a2, 36, w[0][i1 + 1]) - 1) +
                    (w[0][i1 + 2] - '0');
            } else {
                return;
            }
            npfx = npfx + 46656;
        }
        *i3 = 0;
        *n3 = 6;
        memset(cw, ' ', 13);
        memcpy(cw, bcall, 6);
        n28 = wsjtx_jt77code_pack28(c, cw);
        jt77_read_int(w[1], m2, &idbm);
        if (idbm < 0)
            idbm = 0;
        if (idbm > 60)
            idbm = 60;
        idbm = (int)(0.3f * idbm + 0.5f);
        jt77_put_bits(c77, 0, 28, n28);
        jt77_put_bits(c77, 28, 16, npfx);
        jt77_put_bits(c77, 44, 5, idbm);
        jt77_put_bits(c77, 49, 1, 1);
        jt77_put_bits(c77, 50, 21, 0);
        jt77_put_bits(c77, 71, 3, *n3);
        jt77_put_bits(c77, 74, 3, *i3);
        return;
    }
    if (i3_hint == 0 && n3_hint == 6 && nwords == 2 && m1 >= 5 &&
        m1 <= 12 && m2 <= 6) {
        int n28, n22, igrid6, n;

        if (jt77_index(w[0], 13, '<') < 1 ||
            jt77_index(w[0], 13, '>') < 1)
            return;
        n = jt77_trim_len(w[1], 13);
        if (n != 6 && n != 4)
            return;
        memcpy(grid6, w[1], 6);
        if (grid6[0] < 'A' || grid6[0] > 'R' ||
            grid6[1] < 'A' || grid6[1] > 'R' ||
            grid6[2] < '0' || grid6[2] > '9' ||
            grid6[3] < '0' || grid6[3] > '9')
            return;
        if (n == 6 && (grid6[4] < 'A' || grid6[4] > 'X' ||
            grid6[5] < 'A' || grid6[5] > 'X'))
            return;
        *i3 = 0;
        *n3 = 6;
        n28 = wsjtx_jt77code_pack28(c, w[0]);
        n22 = n28 - 2063592;
        igrid6 = (grid6[0] - 'A') * 1125000 +
            (grid6[1] - 'A') * 62500 +
            (grid6[2] - '0') * 6250 + (grid6[3] - '0') * 625;
        if (grid6[4] == ' ' && grid6[5] == ' ')
            igrid6 += 24 * 25 + 24;
        else
            igrid6 += (grid6[4] - 'A') * 25 + (grid6[5] - 'A');
        jt77_put_bits(c77, 0, 22, n22);
        jt77_put_bits(c77, 22, 25, igrid6);
        jt77_put_bits(c77, 47, 3, 2);
        jt77_put_bits(c77, 50, 21, 0);
        jt77_put_bits(c77, 71, 3, *n3);
        jt77_put_bits(c77, 74, 3, *i3);
    }
}

/* Types 1 and 2: standard message, with /R or /P. */
static void jt77_pack77_1(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77)
{
    char bcall1[6], bcall2[6], c13[13], grid4[4];
    int ok1, ok2, ir = 0, irpt = 1, igrid4, ipa, ipb;
    int i1p, i2p;

    if (nwords < 2 || nwords > 4)
        return;
    jt77_chkcall(w[0], bcall1, &ok1);
    jt77_chkcall(w[1], bcall2, &ok2);
    if (memcmp(w[0], "DE ", 3) == 0 || memcmp(w[0], "CQ_", 3) == 0 ||
        memcmp(w[0], "CQ ", 3) == 0 || memcmp(w[0], "QRZ ", 4) == 0)
        ok1 = 1;
    if (w[0][0] == '<' && jt77_index(w[0], 13, '>') >= 5)
        ok1 = 1;
    if (w[1][0] == '<' && jt77_index(w[1], 13, '>') >= 5)
        ok2 = 1;
    if (!ok1 || !ok2)
        return;
    if (w[0][0] == '<' && jt77_index(w[1], 13, '/') > 0)
        return;
    if (w[1][0] == '<' && jt77_index(w[0], 13, '/') > 0)
        return;
    if (nwords == 2 && (!ok2 || jt77_index(w[1], 13, '/') >= 2))
        return;
    if (nwords != 2) {
        char c1 = w[nwords - 1][0];

        if (!jt77_is_grid4(w[nwords - 1]) && c1 != '+' && c1 != '-' &&
            memcmp(w[nwords - 1], "R+", 2) != 0 &&
            memcmp(w[nwords - 1], "R-", 2) != 0 &&
            !jt77_field_eq(w[nwords - 1], 13, "RRR", 3) &&
            !jt77_field_eq(w[nwords - 1], 13, "RR73", 4) &&
            !jt77_field_eq(w[nwords - 1], 13, "73", 2))
            return;
        if (c1 == '+' || c1 == '-') {
            ir = 0;
            if (!jt77_read_int(w[nwords - 1], 13, &irpt))
                return;
            if (irpt >= -50 && irpt <= -31)
                irpt = irpt + 101;
            irpt = irpt + 35;
        } else if (memcmp(w[nwords - 1], "R+", 2) == 0 ||
            memcmp(w[nwords - 1], "R-", 2) == 0) {
            char tmp[12];

            ir = 1;
            memcpy(tmp, w[nwords - 1] + 1, 12);
            if (!jt77_read_int(tmp, 12, &irpt))
                return;
            if (irpt >= -50 && irpt <= -31)
                irpt = irpt + 101;
            irpt = irpt + 35;
        } else if (jt77_field_eq(w[nwords - 1], 13, "RRR", 3)) {
            ir = 0;
            irpt = 2;
        } else if (jt77_field_eq(w[nwords - 1], 13, "RR73", 4)) {
            ir = 0;
            irpt = 3;
        } else if (jt77_field_eq(w[nwords - 1], 13, "73", 2)) {
            ir = 0;
            irpt = 4;
        }
    }
    i1p = jt77_trim_len(w[0], 13) >= 5 &&
        memcmp(w[0] + jt77_trim_len(w[0], 13) - 2, "/P", 2) == 0;
    i2p = jt77_trim_len(w[1], 13) >= 5 &&
        memcmp(w[1] + jt77_trim_len(w[1], 13) - 2, "/P", 2) == 0;
    if (nwords == 2 || nwords == 3 ||
        (nwords == 4 && jt77_field_eq(w[2], 13, "R", 1))) {
        *n3 = 0;
        *i3 = 1;
        if (i1p || i2p)
            *i3 = 2;
    }
    memset(c13, ' ', 13);
    memcpy(c13, bcall1, 6);
    if (memcmp(c13, "CQ_", 3) == 0 || w[0][0] == '<')
        memcpy(c13, w[0], 13);
    c->n28a = wsjtx_jt77code_pack28(c, c13);
    memset(c13, ' ', 13);
    memcpy(c13, bcall2, 6);
    if (w[1][0] == '<')
        memcpy(c13, w[1], 13);
    c->n28b = wsjtx_jt77code_pack28(c, c13);
    ipa = 0;
    ipb = 0;
    {
        int t1 = jt77_trim_len(w[0], 13);
        int t2 = jt77_trim_len(w[1], 13);

        if (t1 >= 5 && (memcmp(w[0] + t1 - 2, "/P", 2) == 0 ||
            memcmp(w[0] + t1 - 2, "/R", 2) == 0))
            ipa = 1;
        if (t2 >= 5 && (memcmp(w[1] + t2 - 2, "/P", 2) == 0 ||
            memcmp(w[1] + t2 - 2, "/R", 2) == 0))
            ipb = 1;
    }
    memcpy(grid4, w[nwords - 1], 4);
    if (jt77_is_grid4(grid4)) {
        ir = 0;
        if (jt77_field_eq(w[2], 13, "R", 1))
            ir = 1;
        igrid4 = (grid4[0] - 'A') * 1800 + (grid4[1] - 'A') * 100 +
            (grid4[2] - '0') * 10 + (grid4[3] - '0');
    } else {
        igrid4 = 32400 + irpt;
    }
    if (nwords == 2) {
        ir = 0;
        irpt = 1;
        igrid4 = 32400 + irpt;
    }
    jt77_put_bits(c77, 0, 28, c->n28a);
    jt77_put_bits(c77, 28, 1, ipa);
    jt77_put_bits(c77, 29, 28, c->n28b);
    jt77_put_bits(c77, 57, 1, ipb);
    jt77_put_bits(c77, 58, 1, ir);
    jt77_put_bits(c77, 59, 15, igrid4);
    jt77_put_bits(c77, 74, 3, *i3);
}

static const char *jt77_cmult[171] = {
    "AL ", "AK ", "AZ ", "AR ", "CA ", "CO ", "CT ", "DE ", "FL ", "GA ",
    "HI ", "ID ", "IL ", "IN ", "IA ", "KS ", "KY ", "LA ", "ME ", "MD ",
    "MA ", "MI ", "MN ", "MS ", "MO ", "MT ", "NE ", "NV ", "NH ", "NJ ",
    "NM ", "NY ", "NC ", "ND ", "OH ", "OK ", "OR ", "PA ", "RI ", "SC ",
    "SD ", "TN ", "TX ", "UT ", "VT ", "VA ", "WA ", "WV ", "WI ", "WY ",
    "NB ", "NS ", "QC ", "ON ", "MB ", "SK ", "AB ", "BC ", "NWT", "NF ",
    "LB ", "NU ", "YT ", "PEI", "DC ", "DR ", "FR ", "GD ", "GR ", "OV ",
    "ZH ", "ZL ", "X01", "X02", "X03", "X04", "X05", "X06", "X07", "X08",
    "X09", "X10", "X11", "X12", "X13", "X14", "X15", "X16", "X17", "X18",
    "X19", "X20", "X21", "X22", "X23", "X24", "X25", "X26", "X27", "X28",
    "X29", "X30", "X31", "X32", "X33", "X34", "X35", "X36", "X37", "X38",
    "X39", "X40", "X41", "X42", "X43", "X44", "X45", "X46", "X47", "X48",
    "X49", "X50", "X51", "X52", "X53", "X54", "X55", "X56", "X57", "X58",
    "X59", "X60", "X61", "X62", "X63", "X64", "X65", "X66", "X67", "X68",
    "X69", "X70", "X71", "X72", "X73", "X74", "X75", "X76", "X77", "X78",
    "X79", "X80", "X81", "X82", "X83", "X84", "X85", "X86", "X87", "X88",
    "X89", "X90", "X91", "X92", "X93", "X94", "X95", "X96", "X97", "X98",
    "X99"
};

/* Type 3: ARRL RTTY contest. */
static void jt77_pack77_3(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77)
{
    char bcall1[6], bcall2[6], crpt[3];
    int ok1, ok2, i, i1, itu, ir, irpt, nserial = 0, nexch;
    int imult, n28a, n28b;

    if (w[0][0] == '<' && w[1][0] == '<')
        return;
    if (nwords != 4 && nwords != 5 && nwords != 6)
        return;
    i1 = 0;
    if (jt77_field_eq(w[0], 13, "TU;", 3))
        i1 = 1;
    jt77_chkcall(w[i1], bcall1, &ok1);
    jt77_chkcall(w[i1 + 1], bcall2, &ok2);
    if (!ok1 || !ok2)
        return;
    memcpy(crpt, w[nwords - 2], 3);
    if (jt77_index(crpt, 3, '-') >= 1 || jt77_index(crpt, 3, '+') >= 1)
        return;
    if (crpt[0] == '5' && crpt[1] >= '2' && crpt[1] <= '9' &&
        crpt[2] == '9') {
        nserial = 0;
        jt77_read_int(w[nwords - 1], 13, &nserial);
    }
    imult = -1;
    for (i = 0; i < 171; i++) {
        if (jt77_field_eq(jt77_cmult[i], 3, w[nwords - 1], 13)) {
            imult = i + 1;
            break;
        }
    }
    nexch = 0;
    if (nserial > 0)
        nexch = nserial;
    if (imult > 0)
        nexch = 8000 + imult;
    if (imult <= 0 && nserial <= 0)
        return;
    *i3 = 3;
    *n3 = 0;
    itu = jt77_field_eq(w[0], 13, "TU;", 3) ? 1 : 0;
    n28a = wsjtx_jt77code_pack28(c, w[itu]);
    n28b = wsjtx_jt77code_pack28(c, w[1 + itu]);
    c->n28a = n28a;
    c->n28b = n28b;
    ir = jt77_field_eq(w[2 + itu], 13, "R", 1) ? 1 : 0;
    if (!jt77_read_int(w[2 + itu + ir], 13, &irpt))
        return;
    irpt = (irpt - 509) / 10 - 2;
    if (irpt < 0)
        irpt = 0;
    if (irpt > 7)
        irpt = 7;
    jt77_put_bits(c77, 0, 1, itu);
    jt77_put_bits(c77, 1, 28, n28a);
    jt77_put_bits(c77, 29, 28, n28b);
    jt77_put_bits(c77, 57, 1, ir);
    jt77_put_bits(c77, 58, 3, irpt);
    jt77_put_bits(c77, 61, 13, nexch);
    jt77_put_bits(c77, 74, 3, *i3);
}

/* Type 4: one nonstandard call and one hashed call. */
static void jt77_pack77_4(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77)
{
    static const char *cc =
        " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/";
    char call1[13], call2[13], bcall1[6], bcall2[6], c11[11];
    int ok1, ok2, iflip = 0, icq = 0, i, n12, n10, n22;
    int64_t n58;
    int nrpt;

    if (nwords != 2 && nwords != 3)
        return;
    memcpy(call1, w[0], 13);
    if (call1[0] == '<') {
        int m = jt77_trim_len(w[0], 13) - 1;

        memset(call1, ' ', 13);
        if (m > 1)
            memcpy(call1, w[0] + 1, (size_t)(m - 1));
    }
    memcpy(call2, w[1], 13);
    if (call2[0] == '<') {
        int m = jt77_trim_len(w[1], 13) - 1;

        memset(call2, ' ', 13);
        if (m > 1)
            memcpy(call2, w[1] + 1, (size_t)(m - 1));
    }
    jt77_chkcall(call1, bcall1, &ok1);
    jt77_chkcall(call2, bcall2, &ok2);
    if (jt77_field_eq(call1, 13, bcall1, 6) &&
        jt77_field_eq(call2, 13, bcall2, 6) && ok1 && ok2)
        return;
    if (jt77_field_eq(w[0], 13, "CQ", 2) || (ok1 && ok2)) {
        if (jt77_field_eq(w[0], 13, "CQ", 2) &&
            jt77_trim_len(w[1], 13) <= 4)
            return;
        *i3 = 4;
        *n3 = 0;
        if (jt77_field_eq(w[0], 13, "CQ", 2))
            icq = 1;
    }
    if (icq == 1) {
        iflip = 0;
        n12 = 0;
        memset(c11, ' ', 11);
        {
            int m = jt77_trim_len(call2, 11);

            memcpy(c11 + 11 - m, call2, (size_t)m);
        }
        wsjtx_jt77code_save_hash_call(c, w[1], &n10, &n12, &n22);
    } else if (w[0][0] == '<') {
        iflip = 0;
        *i3 = 4;
        wsjtx_jt77code_save_hash_call(c, w[0], &n10, &n12, &n22);
        memset(c11, ' ', 11);
        {
            int m = jt77_trim_len(call2, 11) > 11 ? 11 :
                jt77_trim_len(call2, 11);

            memcpy(c11 + 11 - m, call2, (size_t)m);
        }
    } else if (w[1][0] == '<') {
        iflip = 1;
        *i3 = 4;
        wsjtx_jt77code_save_hash_call(c, w[1], &n10, &n12, &n22);
        memset(c11, ' ', 11);
        {
            int m = jt77_trim_len(call1, 11) > 11 ? 11 :
                jt77_trim_len(call1, 11);

            memcpy(c11 + 11 - m, call1, (size_t)m);
        }
    } else {
        return;
    }
    n58 = 0;
    for (i = 0; i < 11; i++)
        n58 = 38 * n58 + (jt77_index(cc, 38, c11[i]) - 1);
    nrpt = 0;
    if (nwords == 3) {
        if (jt77_field_eq(w[2], 13, "RRR", 3))
            nrpt = 1;
        if (jt77_field_eq(w[2], 13, "RR73", 4))
            nrpt = 2;
        if (jt77_field_eq(w[2], 13, "73", 2))
            nrpt = 3;
    }
    if (icq == 1) {
        iflip = 0;
        nrpt = 0;
    }
    jt77_put_bits(c77, 0, 12, n12);
    jt77_put_bits(c77, 12, 58, n58);
    jt77_put_bits(c77, 70, 1, iflip);
    jt77_put_bits(c77, 71, 2, nrpt);
    jt77_put_bits(c77, 73, 1, icq);
    jt77_put_bits(c77, 74, 3, *i3);
    for (i = 0; i < 77; i++) {
        if (c77[i] == '*')
            c77[i] = '0';
    }
}

/* Type 5: EU VHF contest. */
static void jt77_pack77_5(wsjtx_jt77code_t *c, int nwords,
    char w[19][13], int *i3, int *n3, char *c77)
{
    char c13[13], grid6[6];
    int nx, ir, irpt, iserial, igrid6, i2, n10, n12, n22, n10a, n12a;

    if (nwords < 4 || nwords > 5)
        return;
    if (w[0][0] != '<' || w[1][0] != '<')
        return;
    nx = -1;
    jt77_read_int(w[nwords - 2], 13, &nx);
    if (nx < 520001 || nx > 594095)
        return;
    if (!jt77_is_grid6(w[nwords - 1]))
        return;
    *i3 = 5;
    *n3 = 0;
    wsjtx_jt77code_save_hash_call(c, w[0], &n10, &n12, &n22);
    i2 = jt77_index(w[0], 13, '>');
    memset(c13, ' ', 13);
    if (i2 > 2)
        memcpy(c13, w[0] + 1, (size_t)(i2 - 2));
    n12 = jt77_ihashcall(c13, 12);
    wsjtx_jt77code_save_hash_call(c, w[1], &n10a, &n12a, &n22);
    i2 = jt77_index(w[1], 13, '>');
    memset(c13, ' ', 13);
    if (i2 > 2)
        memcpy(c13, w[1] + 1, (size_t)(i2 - 2));
    n22 = jt77_ihashcall(c13, 22);
    ir = jt77_field_eq(w[2], 13, "R", 1) ? 1 : 0;
    irpt = nx / 10000 - 52;
    iserial = nx % 10000;
    if (iserial > 2047)
        iserial = 2047;
    memcpy(grid6, w[nwords - 1], 6);
    igrid6 = (grid6[0] - 'A') * 1036800 + (grid6[1] - 'A') * 57600 +
        (grid6[2] - '0') * 5760 + (grid6[3] - '0') * 576 +
        (grid6[4] - 'A') * 24 + (grid6[5] - 'A');
    jt77_put_bits(c77, 0, 12, n12);
    jt77_put_bits(c77, 12, 22, n22);
    jt77_put_bits(c77, 34, 1, ir);
    jt77_put_bits(c77, 35, 3, irpt);
    jt77_put_bits(c77, 38, 11, iserial);
    jt77_put_bits(c77, 49, 25, igrid6);
    jt77_put_bits(c77, 74, 3, *i3);
}

/* Append n chars; returns the new cursor. */
static int jt77_emit(char *buf, int pos, const char *s, int n)
{
    memcpy(buf + pos, s, (size_t)n);
    return pos + n;
}

/* Finish a message: truncate or blank-pad to 37 chars. */
static void jt77_msg_finish(char *msg, const char *buf, int n)
{
    memset(msg, ' ', 37);
    if (n > 37)
        n = 37;
    memcpy(msg, buf, (size_t)n);
}

/* Fortran I3.2 edit: width 3, at least 2 digits. Scratch fits
 *  any int so the format cannot truncate. */
static void jt77_i3_2(char *dst, int v)
{
    char tmp[12];

    snprintf(tmp, sizeof(tmp), "%3.2d", v);
    memcpy(dst, tmp, 3);
}

int wsjtx_jt77code_unpack77(wsjtx_jt77code_t *c, const char c77[77],
    int nrx, char msg[37])
{
    char call1[13], call2[13], call3[13], call1a[13];
    char grid4[4], grid6[6], crpt[3], cntx[3], cpfx[3], cexch[6];
    char cserial[4];
    int i, i3, n3, ok = 1, ok28, ok4;

    if (memcmp(c->mycall13, c->mycall13_0, 13) != 0) {
        if (jt77_trim_len(c->mycall13, 13) > 2) {
            c->mycall13_set = 1;
            memcpy(c->mycall13_0, c->mycall13, 13);
            wsjtx_jt77code_save_hash_call(c, c->mycall13, &c->hashmy10,
                &c->hashmy12, &c->hashmy22);
        } else {
            c->mycall13_set = 0;
        }
    }
    if (memcmp(c->dxcall13, c->dxcall13_0, 13) != 0) {
        if (jt77_trim_len(c->dxcall13, 13) > 2) {
            c->dxcall13_set = 1;
            memcpy(c->dxcall13_0, c->dxcall13, 13);
            wsjtx_jt77code_save_hash_call(c, c->dxcall13, &c->hashdx10,
                &c->hashdx12, &c->hashdx22);
        } else {
            c->dxcall13_set = 0;
        }
    }
    for (i = 0; i < 77; i++) {
        if (c77[i] != '0' && c77[i] != '1') {
            memset(msg, ' ', 37);
            memcpy(msg, "failed unpack", 13);
            return 0;
        }
    }
    n3 = (int)jt77_get_bits(c77, 71, 3);
    i3 = (int)jt77_get_bits(c77, 74, 3);
    memset(msg, ' ', 37);
    if (i3 == 0 && n3 == 0) {
        char c13[13];

        jt77_unpacktext77(c77, c13);
        memcpy(msg, c13, 13);
        {
            int k = 0;

            while (k < 37 && msg[k] == ' ')
                k++;
            memmove(msg, msg + k, (size_t)(37 - k));
            memset(msg + 37 - k, ' ', (size_t)k);
        }
        if (msg[0] == ' ')
            ok = 0;
    } else if (i3 == 0 && n3 == 1) {
        char buf[80];
        int p, n5, irpt, n28a, n28b, n10, t1, t2, t3;

        n28a = (int)jt77_get_bits(c77, 0, 28);
        n28b = (int)jt77_get_bits(c77, 28, 28);
        n10 = (int)jt77_get_bits(c77, 56, 10);
        n5 = (int)jt77_get_bits(c77, 66, 5);
        c->n28a = n28a;
        c->n28b = n28b;
        irpt = 2 * n5 - 30;
        jt77_i3_2(crpt, irpt);
        if (irpt >= 0)
            crpt[0] = '+';
        ok28 = wsjtx_jt77code_unpack28(c, n28a, call1);
        if (!ok28 || n28a <= 2)
            ok = 0;
        ok28 = wsjtx_jt77code_unpack28(c, n28b, call2);
        if (!ok28 || n28b <= 2)
            ok = 0;
        jt77_hash10(c, n10, call3);
        if (nrx == 1 && c->dxcall13_set && c->hashdx10 == n10)
            jt77_wrap_call(c->dxcall13, call3);
        if (nrx == 0 && c->mycall13_set && n10 == c->hashmy10)
            jt77_wrap_call(c->mycall13, call3);
        t1 = jt77_trim_len(call1, 13);
        t2 = jt77_trim_len(call2, 13);
        t3 = jt77_trim_len(call3, 13);
        p = 0;
        p = jt77_emit(buf, p, call1, t1);
        p = jt77_emit(buf, p, " RR73; ", 7);
        p = jt77_emit(buf, p, call2, t2);
        p = jt77_emit(buf, p, " ", 1);
        p = jt77_emit(buf, p, call3, t3);
        p = jt77_emit(buf, p, " ", 1);
        p = jt77_emit(buf, p, crpt, 3);
        jt77_msg_finish(msg, buf, p);
    } else if (i3 == 0 && n3 == 2) {
        ok = 0;
    } else if (i3 == 0 && (n3 == 3 || n3 == 4)) {
        char buf[80];
        int p, n28a, n28b, ir, intx, nclass, isec, ntx, t1, t2;

        n28a = (int)jt77_get_bits(c77, 0, 28);
        n28b = (int)jt77_get_bits(c77, 28, 28);
        ir = (int)jt77_get_bits(c77, 56, 1);
        intx = (int)jt77_get_bits(c77, 57, 4);
        nclass = (int)jt77_get_bits(c77, 61, 3);
        isec = (int)jt77_get_bits(c77, 64, 7);
        c->n28a = n28a;
        c->n28b = n28b;
        if (isec > 86 || isec < 1) {
            ok = 0;
            isec = 1;
        }
        ok28 = wsjtx_jt77code_unpack28(c, n28a, call1);
        if (!ok28 || n28a <= 2)
            ok = 0;
        ok28 = wsjtx_jt77code_unpack28(c, n28b, call2);
        if (!ok28 || n28b <= 2)
            ok = 0;
        ntx = intx + 1;
        if (n3 == 4)
            ntx = ntx + 16;
        cntx[0] = (char)('0' + (ntx / 10) % 10);
        cntx[1] = (char)('0' + ntx % 10);
        if (ntx < 10)
            cntx[0] = ' ';
        cntx[2] = (char)('A' + nclass);
        t1 = jt77_trim_len(call1, 13);
        t2 = jt77_trim_len(call2, 13);
        p = 0;
        p = jt77_emit(buf, p, call1, t1);
        p = jt77_emit(buf, p, " ", 1);
        p = jt77_emit(buf, p, call2, t2);
        if (ir == 0 && ntx < 10) {
            p = jt77_emit(buf, p, cntx, 3);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, jt77_csec[isec - 1],
                jt77_trim_len(jt77_csec[isec - 1], 3));
        } else if (ir == 1 && ntx < 10) {
            p = jt77_emit(buf, p, " R", 2);
            p = jt77_emit(buf, p, cntx, 3);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, jt77_csec[isec - 1],
                jt77_trim_len(jt77_csec[isec - 1], 3));
        } else if (ir == 0) {
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, cntx, 3);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, jt77_csec[isec - 1],
                jt77_trim_len(jt77_csec[isec - 1], 3));
        } else {
            p = jt77_emit(buf, p, " R ", 3);
            p = jt77_emit(buf, p, cntx, 3);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, jt77_csec[isec - 1],
                jt77_trim_len(jt77_csec[isec - 1], 3));
        }
        jt77_msg_finish(msg, buf, p);
    } else if (i3 == 0 && n3 == 5) {
        static const char *hexd = "0123456789ABCDEF";
        int ntel[3];
        char hmsg[18];

        ntel[0] = (int)jt77_get_bits(c77, 0, 23);
        ntel[1] = (int)jt77_get_bits(c77, 23, 24);
        ntel[2] = (int)jt77_get_bits(c77, 47, 24);
        for (i = 0; i < 6; i++) {
            hmsg[i] = hexd[(ntel[0] >> (20 - 4 * i)) & 15];
            hmsg[6 + i] = hexd[(ntel[1] >> (20 - 4 * i)) & 15];
            hmsg[12 + i] = hexd[(ntel[2] >> (20 - 4 * i)) & 15];
        }
        memcpy(msg, hmsg, 18);
        for (i = 0; i < 18; i++) {
            if (msg[i] != '0')
                break;
            msg[i] = ' ';
        }
        {
            int k = 0;

            while (k < 37 && msg[k] == ' ')
                k++;
            memmove(msg, msg + k, (size_t)(37 - k));
            memset(msg + 37 - k, ' ', (size_t)k);
        }
    } else if (i3 == 0 && n3 == 6) {
        int j48 = c77[47] == '1';
        int j49 = c77[48] == '1';
        int j50 = c77[49] == '1';
        int itype;

        if (j50 == 1)
            itype = 2;
        else if (j49 == 0)
            itype = 1;
        else if (j48 == 0)
            itype = 3;
        else {
            itype = -1;
            ok = 0;
        }
        if (itype == 1) {
            char buf[80];
            int p, n28, igrid4, idbm, t1;

            n28 = (int)jt77_get_bits(c77, 0, 28);
            igrid4 = (int)jt77_get_bits(c77, 28, 15);
            idbm = (int)jt77_get_bits(c77, 43, 5);
            idbm = (int)(idbm * 10.0f / 3.0f + 0.5f);
            if (idbm < 0 || idbm > 60)
                ok = 0;
            ok28 = wsjtx_jt77code_unpack28(c, n28, call1);
            if (!ok28)
                ok = 0;
            memset(grid4, ' ', 4);
            jt77_to_grid4(igrid4, grid4, &ok4);
            if (!ok4)
                ok = 0;
            if (idbm < 10) {
                crpt[0] = ' ';
                crpt[1] = ' ';
                crpt[2] = (char)('0' + idbm);
            } else if (idbm < 100) {
                crpt[0] = ' ';
                crpt[1] = (char)('0' + idbm / 10);
                crpt[2] = (char)('0' + idbm % 10);
            } else {
                crpt[0] = (char)('0' + (idbm / 100) % 10);
                crpt[1] = (char)('0' + (idbm / 10) % 10);
                crpt[2] = (char)('0' + idbm % 10);
            }
            t1 = jt77_trim_len(call1, 13);
            p = 0;
            p = jt77_emit(buf, p, call1, t1);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, grid4, 4);
            p = jt77_emit(buf, p, " ", 1);
            {
                int d0 = 0;

                while (d0 < 3 && crpt[d0] == ' ')
                    d0++;
                p = jt77_emit(buf, p, crpt + d0, 3 - d0);
            }
            jt77_msg_finish(msg, buf, p);
            if (ok) {
                int d10, d12, d22;

                wsjtx_jt77code_save_hash_call(c, call1, &d10, &d12, &d22);
            }
        } else if (itype == 2) {
            static const char *a2 =
                "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
            char buf[80];
            int p, t1, n28, npfx, idbm;

            n28 = (int)jt77_get_bits(c77, 0, 28);
            npfx = (int)jt77_get_bits(c77, 28, 16);
            idbm = (int)jt77_get_bits(c77, 44, 5);
            idbm = (int)(idbm * 10.0f / 3.0f + 0.5f);
            if (idbm < 0 || idbm > 60)
                ok = 0;
            ok28 = wsjtx_jt77code_unpack28(c, n28, call1);
            if (!ok28)
                ok = 0;
            if (idbm < 10) {
                crpt[0] = ' ';
                crpt[1] = ' ';
                crpt[2] = (char)('0' + idbm);
            } else if (idbm < 100) {
                crpt[0] = ' ';
                crpt[1] = (char)('0' + idbm / 10);
                crpt[2] = (char)('0' + idbm % 10);
            } else {
                crpt[0] = (char)('0' + (idbm / 100) % 10);
                crpt[1] = (char)('0' + (idbm / 10) % 10);
                crpt[2] = (char)('0' + idbm % 10);
            }
            memset(cpfx, ' ', 3);
            if (npfx < 46656) {
                int v = npfx;

                for (i = 2; i >= 0; i--) {
                    cpfx[i] = a2[v % 36];
                    v = v / 36;
                    if (v == 0)
                        break;
                }
                t1 = jt77_trim_len(call1, 13);
                p = 0;
                {
                    int f0 = 0;

                    while (f0 < 3 && cpfx[f0] == ' ')
                        f0++;
                    p = jt77_emit(buf, p, cpfx + f0,
                        jt77_trim_len(cpfx + f0, 3 - f0));
                }
                p = jt77_emit(buf, p, "/", 1);
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, " ", 1);
                {
                    int d0 = 0;

                    while (d0 < 3 && crpt[d0] == ' ')
                        d0++;
                    p = jt77_emit(buf, p, crpt + d0, 3 - d0);
                }
                jt77_msg_finish(msg, buf, p);
                {
                    int d10, d12, d22, q = 0;

                    memset(call1a, ' ', 13);
                    {
                        int f0 = 0;

                        while (f0 < 3 && cpfx[f0] == ' ')
                            f0++;
                        q = jt77_emit(call1a, q, cpfx + f0,
                            jt77_trim_len(cpfx + f0, 3 - f0));
                    }
                    q = jt77_emit(call1a, q, "/", 1);
                    q = jt77_emit(call1a, q, call1, t1 > 13 - q ?
                        13 - q : t1);
                    wsjtx_jt77code_save_hash_call(c, call1a, &d10, &d12, &d22);
                }
            } else {
                npfx = npfx - 46656;
                if (npfx <= 35) {
                    cpfx[0] = a2[npfx];
                } else if (npfx > 35 && npfx <= 1295) {
                    cpfx[0] = a2[npfx / 36];
                    cpfx[1] = a2[npfx % 36];
                } else if (npfx > 1295 && npfx <= 12959) {
                    cpfx[0] = a2[npfx / 360];
                    cpfx[1] = a2[(npfx / 10) % 36];
                    cpfx[2] = a2[npfx % 10];
                } else {
                    ok = 0;
                    goto cqcheck;
                }
                t1 = jt77_trim_len(call1, 13);
                p = 0;
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, "/", 1);
                {
                    int f0 = 0;

                    while (f0 < 3 && cpfx[f0] == ' ')
                        f0++;
                    p = jt77_emit(buf, p, cpfx + f0,
                        jt77_trim_len(cpfx + f0, 3 - f0));
                }
                p = jt77_emit(buf, p, " ", 1);
                {
                    int d0 = 0;

                    while (d0 < 3 && crpt[d0] == ' ')
                        d0++;
                    p = jt77_emit(buf, p, crpt + d0, 3 - d0);
                }
                jt77_msg_finish(msg, buf, p);
                {
                    int d10, d12, d22, q = 0;

                    memset(call1a, ' ', 13);
                    q = jt77_emit(call1a, q, call1, t1 > 13 ?
                        13 : t1);
                    if (q < 13)
                        q = jt77_emit(call1a, q, "/", 1);
                    if (q < 13) {
                        int f0 = 0;

                        while (f0 < 3 && cpfx[f0] == ' ')
                            f0++;
                        {
                            int fl = jt77_trim_len(cpfx + f0,
                                3 - f0);

                            if (fl > 13 - q)
                                fl = 13 - q;
                            q = jt77_emit(call1a, q, cpfx + f0,
                                fl);
                        }
                    }
                    wsjtx_jt77code_save_hash_call(c, call1a, &d10, &d12, &d22);
                }
            }
        } else if (itype == 3) {
            char buf[80];
            int p, n22, n28, igrid6, t1;

            n22 = (int)jt77_get_bits(c77, 0, 22);
            igrid6 = (int)jt77_get_bits(c77, 22, 25);
            n28 = n22 + 2063592;
            ok28 = wsjtx_jt77code_unpack28(c, n28, call1);
            if (!ok28)
                ok = 0;
            memset(grid6, ' ', 6);
            jt77_to_grid(igrid6, grid6, &ok4);
            if (!ok4)
                ok = 0;
            t1 = jt77_trim_len(call1, 13);
            p = 0;
            p = jt77_emit(buf, p, call1, t1);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, grid6, 6);
            jt77_msg_finish(msg, buf, p);
        }
    } else if (i3 == 0 && n3 > 6) {
        ok = 0;
    } else if (i3 == 1 || i3 == 2) {
        char buf[80];
        int p, n28a, n28b, ipa, ipb, ir, igrid4, t1, t2, i3r;

        n28a = (int)jt77_get_bits(c77, 0, 28);
        ipa = (int)jt77_get_bits(c77, 28, 1);
        n28b = (int)jt77_get_bits(c77, 29, 28);
        ipb = (int)jt77_get_bits(c77, 57, 1);
        ir = (int)jt77_get_bits(c77, 58, 1);
        igrid4 = (int)jt77_get_bits(c77, 59, 15);
        i3r = (int)jt77_get_bits(c77, 74, 3);
        i3 = i3r;
        c->n28a = n28a;
        c->n28b = n28b;
        ok28 = wsjtx_jt77code_unpack28(c, n28a, call1);
        if (nrx == 1 && c->mycall13_set &&
            c->hashmy22 == n28a - 2063592) {
            jt77_wrap_call(c->mycall13, call1);
            ok28 = 1;
        }
        if (!ok28)
            ok = 0;
        ok28 = wsjtx_jt77code_unpack28(c, n28b, call2);
        if (!ok28)
            ok = 0;
        if (memcmp(call1, "CQ_", 3) == 0)
            call1[2] = ' ';
        if (jt77_index(call1, 13, '<') <= 0) {
            i = jt77_index(call1, 13, ' ');
            if (i >= 4 && ipa == 1 && i3 == 1 && i + 1 < 13) {
                call1[i - 1] = '/';
                call1[i] = 'R';
            }
            if (i >= 4 && ipa == 1 && i3 == 2 && i + 1 < 13) {
                call1[i - 1] = '/';
                call1[i] = 'P';
            }
            if (i >= 4)
                jt77_add_recent(c, call1);
        }
        if (jt77_index(call2, 13, '<') <= 0) {
            i = jt77_index(call2, 13, ' ');
            if (i >= 4 && ipb == 1 && i3 == 1 && i + 1 < 13) {
                call2[i - 1] = '/';
                call2[i] = 'R';
            }
            if (i >= 4 && ipb == 1 && i3 == 2 && i + 1 < 13) {
                call2[i - 1] = '/';
                call2[i] = 'P';
            }
            if (i >= 4) {
                int d10, d12, d22;

                jt77_add_recent(c, call2);
                wsjtx_jt77code_save_hash_call(c, call2, &d10, &d12, &d22);
            }
        }
        t1 = jt77_trim_len(call1, 13);
        t2 = jt77_trim_len(call2, 13);
        if (igrid4 <= 32400) {
            memset(grid4, ' ', 4);
            jt77_to_grid4(igrid4, grid4, &ok4);
            if (!ok4)
                ok = 0;
            p = 0;
            p = jt77_emit(buf, p, call1, t1);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, call2, t2);
            if (ir == 0) {
                p = jt77_emit(buf, p, " ", 1);
                p = jt77_emit(buf, p, grid4, 4);
            } else {
                p = jt77_emit(buf, p, " R ", 3);
                p = jt77_emit(buf, p, grid4, 4);
            }
            jt77_msg_finish(msg, buf, p);
            if (memcmp(msg, "CQ ", 3) == 0 && ir == 1)
                ok = 0;
        } else {
            int irpt = igrid4 - 32400;

            if (irpt == 1) {
                p = 0;
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, " ", 1);
                p = jt77_emit(buf, p, call2, t2);
                jt77_msg_finish(msg, buf, p);
            } else if (irpt == 2) {
                p = 0;
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, " ", 1);
                p = jt77_emit(buf, p, call2, t2);
                p = jt77_emit(buf, p, " RRR", 4);
                jt77_msg_finish(msg, buf, p);
            } else if (irpt == 3) {
                p = 0;
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, " ", 1);
                p = jt77_emit(buf, p, call2, t2);
                p = jt77_emit(buf, p, " RR73", 5);
                jt77_msg_finish(msg, buf, p);
            } else if (irpt == 4) {
                p = 0;
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, " ", 1);
                p = jt77_emit(buf, p, call2, t2);
                p = jt77_emit(buf, p, " 73", 3);
                jt77_msg_finish(msg, buf, p);
            } else if (irpt >= 5) {
                int isnr = irpt - 35;

                if (isnr > 50)
                    isnr = isnr - 101;
                jt77_i3_2(crpt, isnr);
                if (crpt[0] == ' ')
                    crpt[0] = '+';
                p = 0;
                p = jt77_emit(buf, p, call1, t1);
                p = jt77_emit(buf, p, " ", 1);
                p = jt77_emit(buf, p, call2, t2);
                if (ir == 0) {
                    p = jt77_emit(buf, p, " ", 1);
                    p = jt77_emit(buf, p, crpt, 3);
                } else {
                    p = jt77_emit(buf, p, " R", 2);
                    p = jt77_emit(buf, p, crpt, 3);
                }
                jt77_msg_finish(msg, buf, p);
            }
            if (memcmp(msg, "CQ ", 3) == 0 && irpt >= 2)
                ok = 0;
        }
    } else if (i3 == 3) {
        char buf[80];
        int p, itu, n28a, n28b, ir, irpt, nexch, i3r;
        int imult, nserial, t1, t2;

        itu = (int)jt77_get_bits(c77, 0, 1);
        n28a = (int)jt77_get_bits(c77, 1, 28);
        n28b = (int)jt77_get_bits(c77, 29, 28);
        ir = (int)jt77_get_bits(c77, 57, 1);
        irpt = (int)jt77_get_bits(c77, 58, 3);
        nexch = (int)jt77_get_bits(c77, 61, 13);
        i3r = (int)jt77_get_bits(c77, 74, 3);
        i3 = i3r;
        c->n28a = n28a;
        c->n28b = n28b;
        crpt[0] = '5';
        crpt[1] = (char)('0' + irpt + 2);
        crpt[2] = '9';
        ok28 = wsjtx_jt77code_unpack28(c, n28a, call1);
        if (!ok28)
            ok = 0;
        ok28 = wsjtx_jt77code_unpack28(c, n28b, call2);
        if (!ok28)
            ok = 0;
        imult = 0;
        nserial = 0;
        if (nexch > 8000)
            imult = nexch - 8000;
        if (nexch < 8000)
            nserial = nexch;
        t1 = jt77_trim_len(call1, 13);
        t2 = jt77_trim_len(call2, 13);
        if (imult >= 1 && imult <= 171) {
            p = 0;
            if (itu == 1)
                p = jt77_emit(buf, p, "TU; ", 4);
            p = jt77_emit(buf, p, call1, t1);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, call2, t2);
            if (ir == 1)
                p = jt77_emit(buf, p, " R ", 3);
            else
                p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, crpt, 3);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, jt77_cmult[imult - 1],
                jt77_trim_len(jt77_cmult[imult - 1], 3));
            jt77_msg_finish(msg, buf, p);
        } else if (nserial >= 1 && nserial <= 7999) {
            cserial[0] = (char)('0' + (nserial / 1000) % 10);
            cserial[1] = (char)('0' + (nserial / 100) % 10);
            cserial[2] = (char)('0' + (nserial / 10) % 10);
            cserial[3] = (char)('0' + nserial % 10);
            p = 0;
            if (itu == 1)
                p = jt77_emit(buf, p, "TU; ", 4);
            p = jt77_emit(buf, p, call1, t1);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, call2, t2);
            if (ir == 1)
                p = jt77_emit(buf, p, " R ", 3);
            else
                p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, crpt, 3);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, cserial, 4);
            jt77_msg_finish(msg, buf, p);
        }
    } else if (i3 == 4) {
        char buf[80];
        int p, n12, iflip, nrpt, icq, t1, t2;
        int64_t n58;

        n12 = (int)jt77_get_bits(c77, 0, 12);
        n58 = jt77_get_bits(c77, 12, 58);
        iflip = (int)jt77_get_bits(c77, 70, 1);
        nrpt = (int)jt77_get_bits(c77, 71, 2);
        icq = (int)jt77_get_bits(c77, 73, 1);
        {
            static const char *cc =
                " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/";
            char c11[11];

            for (i = 10; i >= 0; i--) {
                c11[i] = cc[n58 % 38];
                n58 = n58 / 38;
            }
            jt77_hash12(c, n12, call3);
            if (iflip == 0) {
                int d10, d12, d22, k = 0;

                memcpy(call1, call3, 13);
                while (k < 11 && c11[k] == ' ')
                    k++;
                memset(call2, ' ', 13);
                memcpy(call2, c11 + k, (size_t)(11 - k));
                jt77_add_recent(c, call2);
                wsjtx_jt77code_save_hash_call(c, call2, &d10, &d12, &d22);
                if (nrx == 1 && c->dxcall13_set && c->mycall13_set &&
                    memcmp(call2, c->dxcall13, 13) == 0 &&
                    n12 == c->hashmy12)
                    jt77_wrap_call(c->mycall13, call1);
                if (nrx == 1 && c->mycall13_set &&
                    n12 == c->hashmy12) {
                    int q;

                    for (q = 0; q + 5 <= 13; q++) {
                        if (memcmp(call1 + q, "<...>", 5) == 0) {
                            jt77_wrap_call(c->mycall13, call1);
                            break;
                        }
                    }
                }
            } else {
                int k = 0;

                while (k < 11 && c11[k] == ' ')
                    k++;
                memset(call1, ' ', 13);
                memcpy(call1, c11 + k, (size_t)(11 - k));
                memcpy(call2, call3, 13);
                jt77_add_recent(c, call1);
                if (nrx == 0 && c->mycall13_set &&
                    n12 == c->hashmy12)
                    jt77_wrap_call(c->mycall13, call2);
            }
        }
        t1 = jt77_trim_len(call1, 13);
        t2 = jt77_trim_len(call2, 13);
        if (icq == 0) {
            p = 0;
            p = jt77_emit(buf, p, call1, t1);
            p = jt77_emit(buf, p, " ", 1);
            p = jt77_emit(buf, p, call2, t2);
            if (nrpt == 1)
                p = jt77_emit(buf, p, " RRR", 4);
            else if (nrpt == 2)
                p = jt77_emit(buf, p, " RR73", 5);
            else if (nrpt == 3)
                p = jt77_emit(buf, p, " 73", 3);
            jt77_msg_finish(msg, buf, p);
        } else {
            p = 0;
            p = jt77_emit(buf, p, "CQ ", 3);
            p = jt77_emit(buf, p, call2, t2);
            jt77_msg_finish(msg, buf, p);
        }
    } else if (i3 == 5) {
        char buf[80];
        int p, n12, n22, ir, irpt, iserial, igrid6, t1, t2, nrs;

        n12 = (int)jt77_get_bits(c77, 0, 12);
        n22 = (int)jt77_get_bits(c77, 12, 22);
        ir = (int)jt77_get_bits(c77, 34, 1);
        irpt = (int)jt77_get_bits(c77, 35, 3);
        iserial = (int)jt77_get_bits(c77, 38, 11);
        igrid6 = (int)jt77_get_bits(c77, 49, 25);
        if (igrid6 < 0 || igrid6 > 18662399) {
            ok = 0;
            goto cqcheck;
        }
        jt77_hash12(c, n12, call1);
        if (n12 == c->hashmy12)
            jt77_wrap_call(c->mycall13, call1);
        jt77_hash22(c, n22, call2);
        nrs = 52 + irpt;
        cexch[0] = (char)('0' + (nrs / 10) % 10);
        cexch[1] = (char)('0' + nrs % 10);
        cexch[2] = (char)('0' + (iserial / 1000) % 10);
        cexch[3] = (char)('0' + (iserial / 100) % 10);
        cexch[4] = (char)('0' + (iserial / 10) % 10);
        cexch[5] = (char)('0' + iserial % 10);
        memset(grid6, ' ', 6);
        jt77_to_grid6(igrid6, grid6, &ok);
        t1 = jt77_trim_len(call1, 13);
        t2 = jt77_trim_len(call2, 13);
        p = 0;
        p = jt77_emit(buf, p, call1, t1);
        p = jt77_emit(buf, p, " ", 1);
        p = jt77_emit(buf, p, call2, t2);
        if (ir == 0)
            p = jt77_emit(buf, p, " ", 1);
        else
            p = jt77_emit(buf, p, " R ", 3);
        p = jt77_emit(buf, p, cexch, 6);
        p = jt77_emit(buf, p, " ", 1);
        p = jt77_emit(buf, p, grid6, 6);
        jt77_msg_finish(msg, buf, p);
    } else if (i3 >= 6) {
        ok = 0;
    }
cqcheck:
    if (memcmp(msg, "CQ <", 4) == 0)
        ok = 0;
    return ok;
}

/* Fortran Z6 edit: blanks ignored, hex digits, no sign. */
static int jt77_read_z6(const char *s, int *v)
{
    int i, ndig = 0, val = 0;

    for (i = 0; i < 6; i++) {
        char ch = s[i];

        if (ch == ' ' || ch == '\t')
            continue;
        if (ch >= '0' && ch <= '9')
            val = 16 * val + (ch - '0');
        else if (ch >= 'A' && ch <= 'F')
            val = 16 * val + (ch - 'A' + 10);
        else if (ch >= 'a' && ch <= 'f')
            val = 16 * val + (ch - 'A' + 10);
        else
            return 0;
        ndig++;
    }
    *v = val;
    return 1;
}

/* Try telemetry: 1 packed, 0 free text, -1 fall through. */
static int jt77_try_telemetry(const char *msg, int *i3, int *n3,
    char *c77)
{
    char c18[18];
    int i0, k, m, ntel[3];

    i0 = jt77_index(msg, 37, ' ');
    m = i0 - 1;
    if (m < 0)
        m = 0;
    if (m > 18)
        m = 18;
    memset(c18, ' ', 18);
    memcpy(c18 + 18 - m, msg, (size_t)m);
    for (k = 0; k < 3; k++)
        ntel[k] = -99;
    if (jt77_read_z6(c18, &ntel[0]) &&
        jt77_read_z6(c18 + 6, &ntel[1]) &&
        jt77_read_z6(c18 + 12, &ntel[2])) {
        if (ntel[0] >= 8388608)
            return 0;
    }
    if (ntel[0] >= 0 && ntel[1] >= 0 && ntel[2] >= 0) {
        *i3 = 0;
        *n3 = 5;
        jt77_put_bits(c77, 0, 23, ntel[0]);
        jt77_put_bits(c77, 23, 24, ntel[1]);
        jt77_put_bits(c77, 47, 24, ntel[2]);
        jt77_put_bits(c77, 71, 3, *n3);
        jt77_put_bits(c77, 74, 3, *i3);
        return 1;
    }
    return -1;
}

void wsjtx_jt77code_pack77(wsjtx_jt77code_t *c, const char *msgin,
    int *i3, int *n3, char c77[77])
{
    char msg[37], w[19][13];
    int nwords, i1, i3_hint, n3_hint, t;
    size_t n;

    n = strlen(msgin);
    if (n > 37)
        n = 37;
    memset(msg, ' ', 37);
    memcpy(msg, msgin, n);
    if (memcmp(msg, "$DX", 3) == 0) {
        char orig[37];

        i1 = jt77_index(msg, 37, ' ');
        t = jt77_trim_len(c->dxbase, 6);
        memcpy(orig, msg, 37);
        memset(msg, ' ', 37);
        memcpy(msg, c->dxbase, (size_t)t);
        msg[t] = ' ';
        if (i1 < 37) {
            int k = 37 - t - 1;

            if (k > 37 - i1)
                k = 37 - i1;
            if (k > 0)
                memcpy(msg + t + 1, orig + i1, (size_t)k);
        }
    }
    i3_hint = *i3;
    n3_hint = *n3;
    *i3 = -1;
    *n3 = -1;
    memset(w, ' ', sizeof(w));
    nwords = 0;
    if (i3_hint == 0 && n3_hint == 5) {
        int r = jt77_try_telemetry(msg, i3, n3, c77);

        if (r == 1)
            return;
        if (r == 0)
            goto freetext;
    } else {
        int iscq;

        jt77_split77(c, msg, w, &nwords);
        iscq = memcmp(msg, "CQ ", 3) == 0 ||
            memcmp(msg, "DE ", 3) == 0 || memcmp(msg, "QRZ ", 4) == 0;
        if (!iscq) {
            int r;

            jt77_pack77_01(c, nwords, w, i3, n3, c77);
            if (*i3 >= 0 || *n3 >= 1)
                return;
            jt77_pack77_03(c, nwords, w, i3, n3, c77);
            if (*i3 >= 0)
                return;
            if (nwords < 2) {
                r = jt77_try_telemetry(msg, i3, n3, c77);
                if (r == 1)
                    return;
                if (r == 0)
                    goto freetext;
            }
        }
    }
    jt77_pack77_06(c, nwords, w, i3, n3, c77, i3_hint, n3_hint);
    if (*i3 >= 0)
        return;
    jt77_pack77_1(c, nwords, w, i3, n3, c77);
    if (*i3 >= 0)
        return;
    jt77_pack77_3(c, nwords, w, i3, n3, c77);
    if (*i3 >= 0)
        return;
    jt77_pack77_4(c, nwords, w, i3, n3, c77);
    if (*i3 >= 0)
        return;
    jt77_pack77_5(c, nwords, w, i3, n3, c77);
    if (*i3 >= 0)
        return;
freetext:
    *i3 = 0;
    *n3 = 0;
    memset(msg + 13, ' ', 24);
    jt77_packtext77(msg, c77);
    jt77_put_bits(c77, 71, 3, *n3);
    jt77_put_bits(c77, 74, 3, *i3);
}
