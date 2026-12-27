/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <rs2.h>

/* Message codec ported from WSJT-X lib/packjt.f90, interleave63.f90,
 * graycode65.f90, igray.c, chkmsg.f90, fmtmsg.f90, grid2deg.f90,
 * deg2grid.f90, pfx.f90, and wrapkarn.c (wsjtx b4f9a43). Fixed-size
 * images mirror the Fortran strings: blank-padded, 0-based here. */

struct wsjtx_jt65code {
    void *rs;
    char addpfx[9];
};

wsjtx_jt65code_t *wsjtx_jt65code_alloc(void)
{
    wsjtx_jt65code_t *code = (wsjtx_jt65code_t *)malloc(sizeof(*code));

    if (code == NULL)
        return NULL;
    code->rs = init_rs_int(6, 0x43, 3, 1, 51, 0);
    if (code->rs == NULL) {
        free(code);
        return NULL;
    }
    memset(code->addpfx, ' ', 8);
    code->addpfx[8] = '\0';
    return code;
}

void wsjtx_jt65code_free(wsjtx_jt65code_t *code)
{
    if (code == NULL)
        return;
    free_rs_int(code->rs);
    free(code);
}

void wsjtx_jt65code_set_prefix(wsjtx_jt65code_t *code, const char *prefix)
{
    size_t i;

    memset(code->addpfx, ' ', 8);
    if (prefix != NULL) {
        for (i = 0; i < 8 && prefix[i] != '\0'; i++)
            code->addpfx[i] = prefix[i];
    }
}

void wsjtx_jt65code_rs_encode(wsjtx_jt65code_t *code, const int *dat,
    int *sent)
{
    int dat1[12], b[51], i;

    /* The Karn codec wants data reversed. */
    for (i = 0; i < 12; i++)
        dat1[i] = dat[11 - i];
    encode_rs_int(code->rs, dat1, b);
    for (i = 0; i < 51; i++)
        sent[50 - i] = b[i];
    for (i = 0; i < 12; i++)
        sent[i + 51] = dat1[11 - i];
}

int wsjtx_jt65code_rs_decode(wsjtx_jt65code_t *code, const int *rec,
    const int *era, int nera, int *dat, int *fixed)
{
    int recd[63], era_pos[51], nerr, i;

    if (era == NULL)
        nera = 0;
    if (nera < 0)
        nera = 0;
    if (nera > 51)
        nera = 51;
    for (i = 0; i < 12; i++)
        recd[i] = rec[62 - i];
    for (i = 0; i < 51; i++)
        recd[12 + i] = rec[50 - i];
    /* Wire order runs opposite to the Karn codec; positions outside
     * the codeword are ignored. */
    {
        int kept = 0;

        for (i = 0; i < nera; i++) {
            if (era[i] >= 0 && era[i] < 63)
                era_pos[kept++] = 62 - era[i];
        }
        nera = kept;
    }
    /* Pass calc_syn explicitly; upstream's 4-arg call leaves it undefined. */
    nerr = decode_rs_int(code->rs, recd, era_pos, nera, 1);
    for (i = 0; i < 12; i++)
        dat[i] = recd[11 - i];
    if (fixed != NULL) {
        for (i = 0; i < 12; i++)
            fixed[62 - i] = recd[i];
        for (i = 0; i < 51; i++)
            fixed[50 - i] = recd[12 + i];
    }
    return nerr;
}

void wsjtx_jt65code_interleave(int *d, int idir)
{
    int tmp[63], i, j;

    /* 7x9 transpose over the column-major 63-vector. */
    if (idir >= 0) {
        for (i = 0; i < 7; i++) {
            for (j = 0; j < 9; j++)
                tmp[j + 9 * i] = d[i + 7 * j];
        }
        memcpy(d, tmp, sizeof(tmp));
    } else {
        memcpy(tmp, d, sizeof(tmp));
        for (i = 0; i < 7; i++) {
            for (j = 0; j < 9; j++)
                d[i + 7 * j] = tmp[j + 9 * i];
        }
    }
}

static int wsjtx_igray(int n, int idir)
{
    unsigned long sh, nn;

    if (idir > 0)
        return n ^ (n >> 1);
    sh = 1;
    nn = (unsigned long)(n >> sh);
    while (nn > 0) {
        n ^= (int)nn;
        sh <<= 1;
        nn = (unsigned long)(n >> sh);
    }
    return n;
}

void wsjtx_jt65code_gray(int *d, int n, int idir)
{
    int i;

    for (i = 0; i < n; i++)
        d[i] = wsjtx_igray(d[i], idir);
}

void wsjtx_jt65code_format(char *msg)
{
    int i, iz = 22, ib, iter;

    for (i = 0; i < 22; i++) {
        if (msg[i] >= 'a' && msg[i] <= 'z')
            msg[i] += (char)('A' - 'a');
        if (msg[i] != ' ')
            iz = i + 1;
    }
    for (iter = 0; iter < 37; iter++) {
        for (ib = 0; ib + 1 < iz; ib++) {
            if (msg[ib] == ' ' && msg[ib + 1] == ' ')
                break;
        }
        if (ib + 1 >= iz)
            break;
        memmove(msg + ib, msg + ib + 1, (size_t)(22 - ib - 1));
        msg[21] = ' ';
        iz--;
    }
}

static int wsjtx_rest_blank(const char *msg, int from)
{
    int i;

    for (i = from; i < 22; i++) {
        if (msg[i] != ' ')
            return 0;
    }
    return 1;
}

void wsjtx_jt65code_check(char *msg, char *cok, int *nspecial, float *flip)
{
    int i, last = 21;

    *nspecial = 0;
    *flip = 1.0f;
    cok[0] = cok[1] = cok[2] = ' ';
    cok[3] = '\0';
    for (i = 21; i >= 0; i--) {
        if (msg[i] != ' ') {
            last = i;
            break;
        }
    }
    if (last >= 10) {
        int ooo_tail = msg[last - 3] == ' ' && msg[last - 2] == 'O' &&
            msg[last - 1] == 'O' && msg[last] == 'O';
        int ooo_end = msg[19] == ' ' && msg[20] == 'O' && msg[21] == 'O';

        if (ooo_tail || ooo_end) {
            cok[0] = cok[1] = cok[2] = 'O';
            *flip = -1.0f;
            if (ooo_end) {
                msg[19] = msg[20] = msg[21] = ' ';
            } else {
                for (i = last - 3; i < 22; i++)
                    msg[i] = ' ';
            }
        }
    }
    if (msg[0] == 'R' && msg[1] == 'O' && wsjtx_rest_blank(msg, 2))
        *nspecial = 2;
    else if (msg[0] == 'R' && msg[1] == 'R' && msg[2] == 'R' &&
        wsjtx_rest_blank(msg, 3))
        *nspecial = 3;
    else if (msg[0] == '7' && msg[1] == '3' && wsjtx_rest_blank(msg, 2))
        *nspecial = 4;
}

static int wsjtx_nchar(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    /* Upstream stops on control characters; decoding maps them to space. */
    return 36;
}

static void wsjtx_packcall(const char *callsign, int *ncall, int *text)
{
    /* Upstream edits its argument in place; the edits die with the
     * diagnostics, so a local image is equivalent. */
    char tmp[6];
    int n1, n2, n3, n4, n5, n6, i;

    *text = 0;
    memcpy(tmp, callsign, 6);
    if (tmp[0] == '3' && tmp[1] == 'D' && tmp[2] == 'A' && tmp[3] == '0') {
        tmp[0] = '3';
        tmp[1] = 'D';
        tmp[2] = '0';
        tmp[3] = tmp[4];
        tmp[4] = tmp[5];
        tmp[5] = ' ';
    }
    if (tmp[0] == '3' && tmp[1] == 'X' && tmp[2] >= 'A' && tmp[2] <= 'Z') {
        tmp[0] = 'Q';
        tmp[1] = tmp[2];
        tmp[2] = tmp[3];
        tmp[3] = tmp[4];
        tmp[4] = tmp[5];
        tmp[5] = ' ';
    }
    if (tmp[0] == 'C' && tmp[1] == 'Q' && tmp[2] == ' ') {
        *ncall = 37 * 36 * 10 * 27 * 27 * 27 + 1;
        if (tmp[3] >= '0' && tmp[3] <= '9' && tmp[4] >= '0' &&
            tmp[4] <= '9' && tmp[5] >= '0' && tmp[5] <= '9')
            *ncall += 2 + (tmp[3] - '0') * 100 + (tmp[4] - '0') * 10 +
                (tmp[5] - '0');
        return;
    }
    if (tmp[0] == 'Q' && tmp[1] == 'R' && tmp[2] == 'Z' && tmp[3] == ' ') {
        *ncall = 37 * 36 * 10 * 27 * 27 * 27 + 2;
        return;
    }
    if (tmp[0] == 'D' && tmp[1] == 'E' && tmp[2] == ' ') {
        *ncall = 267796945;
        return;
    }
    if (tmp[2] >= '0' && tmp[2] <= '9') {
    } else if (tmp[1] >= '0' && tmp[1] <= '9') {
        if (tmp[5] != ' ') {
            *text = 1;
            return;
        }
        for (i = 5; i > 0; i--)
            tmp[i] = tmp[i - 1];
        tmp[0] = ' ';
    } else {
        *text = 1;
        return;
    }
    for (i = 0; i < 6; i++) {
        if (tmp[i] >= 'a' && tmp[i] <= 'z')
            tmp[i] += (char)('A' - 'a');
    }
    n1 = (tmp[0] >= 'A' && tmp[0] <= 'Z') || tmp[0] == ' ' ||
        (tmp[0] >= '0' && tmp[0] <= '9');
    n2 = (tmp[1] >= 'A' && tmp[1] <= 'Z') ||
        (tmp[1] >= '0' && tmp[1] <= '9');
    n3 = tmp[2] >= '0' && tmp[2] <= '9';
    n4 = (tmp[3] >= 'A' && tmp[3] <= 'Z') || tmp[3] == ' ';
    n5 = (tmp[4] >= 'A' && tmp[4] <= 'Z') || tmp[4] == ' ';
    n6 = (tmp[5] >= 'A' && tmp[5] <= 'Z') || tmp[5] == ' ';
    if (n1 + n2 + n3 + n4 + n5 + n6 != 6) {
        *text = 1;
        return;
    }
    *ncall = wsjtx_nchar(tmp[0]);
    *ncall = 36 * *ncall + wsjtx_nchar(tmp[1]);
    *ncall = 10 * *ncall + wsjtx_nchar(tmp[2]);
    *ncall = 27 * *ncall + wsjtx_nchar(tmp[3]) - 10;
    *ncall = 27 * *ncall + wsjtx_nchar(tmp[4]) - 10;
    *ncall = 27 * *ncall + wsjtx_nchar(tmp[5]) - 10;
}

static void wsjtx_unpackcall(int ncall, char *word, int *iv2, char *psfx)
{
    static const char c37[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
    int n = ncall, i;

    memset(word, ' ', 12);
    memset(word, '.', 6);
    memset(psfx, ' ', 4);
    *iv2 = 0;
    if (n < 262177560) {
        word[5] = c37[n % 27 + 10];
        n /= 27;
        word[4] = c37[n % 27 + 10];
        n /= 27;
        word[3] = c37[n % 27 + 10];
        n /= 27;
        word[2] = c37[n % 10];
        n /= 10;
        word[1] = c37[n % 36];
        n /= 36;
        word[0] = c37[n];
        for (i = 0; i < 4; i++) {
            if (word[i] != ' ')
                break;
        }
        if (i < 4 && i > 0) {
            memmove(word, word + i, (size_t)(12 - i));
            memset(word + 12 - i, ' ', (size_t)i);
        }
    } else if (n < 267796946) {
        if (n >= 262178563 && n <= 264002071) {
            *iv2 = 1;
            n -= 262178563;
        } else if (n >= 264002072 && n <= 265825580) {
            *iv2 = 2;
            n -= 264002072;
        } else if (n >= 265825581 && n <= 267649089) {
            *iv2 = 3;
            n -= 265825581;
        } else if (n >= 267649090 && n <= 267698374) {
            *iv2 = 4;
            n -= 267649090;
        } else if (n >= 267698375 && n <= 267747659) {
            *iv2 = 5;
            n -= 267698375;
        } else if (n >= 267747660 && n <= 267796944) {
            *iv2 = 6;
            n -= 267747660;
        } else if (n == 267796945) {
            *iv2 = 7;
        }
        if (*iv2 >= 1 && *iv2 <= 3) {
            psfx[3] = c37[n % 37];
            n /= 37;
            psfx[2] = c37[n % 37];
            n /= 37;
            psfx[1] = c37[n % 37];
            n /= 37;
            psfx[0] = c37[n];
        } else if (*iv2 >= 4 && *iv2 <= 6) {
            psfx[2] = c37[n % 37];
            n /= 37;
            psfx[1] = c37[n % 37];
            n /= 37;
            psfx[0] = c37[n];
        }
    }
    if (word[0] == '3' && word[1] == 'D' && word[2] == '0') {
        memmove(word + 4, word + 3, 8);
        memcpy(word, "3DA0", 4);
    }
    if (word[0] == 'Q' && word[1] >= 'A' && word[1] <= 'Z') {
        memmove(word + 2, word + 1, 10);
        word[0] = '3';
        word[1] = 'X';
    }
}

/* Single precision throughout: upstream grid math is REAL. */
static void wsjtx_grid2deg(const char *grid0, float *dlong, float *dlat)
{
    char grid[6];
    unsigned char g5;
    int nlong, n20d, nlat;
    float xminlong, xminlat;

    memcpy(grid, grid0, 6);
    g5 = (unsigned char)grid[4];
    if (g5 == ' ' || g5 <= 64 || g5 >= 128) {
        grid[4] = 'm';
        grid[5] = 'm';
    }
    if (grid[0] >= 'a' && grid[0] <= 'z')
        grid[0] += (char)('A' - 'a');
    if (grid[1] >= 'a' && grid[1] <= 'z')
        grid[1] += (char)('A' - 'a');
    if (grid[4] >= 'A' && grid[4] <= 'Z')
        grid[4] += (char)('a' - 'A');
    if (grid[5] >= 'A' && grid[5] <= 'Z')
        grid[5] += (char)('a' - 'A');
    nlong = 180 - 20 * (grid[0] - 'A');
    n20d = 2 * (grid[2] - '0');
    xminlong = 5.0f * (grid[4] - 'a' + 0.5f);
    *dlong = nlong - n20d - xminlong / 60.0f;
    nlat = -90 + 10 * (grid[1] - 'A') + grid[3] - '0';
    xminlat = 2.5f * (grid[5] - 'a' + 0.5f);
    *dlat = nlat + xminlat / 60.0f;
}

static void wsjtx_deg2grid(float dlong0, float dlat, char *grid)
{
    float dlong = dlong0;
    int nlong, nlat, n1, n2, n3;

    if (dlong < -180.0f)
        dlong += 360.0f;
    if (dlong > 180.0f)
        dlong -= 360.0f;
    nlong = (int)(60.0f * (180.0f - dlong) / 5.0f);
    n1 = nlong / 240;
    n2 = (nlong - 240 * n1) / 24;
    n3 = nlong - 240 * n1 - 24 * n2;
    grid[0] = (char)('A' + n1);
    grid[2] = (char)('0' + n2);
    grid[4] = (char)('a' + n3);
    nlat = (int)(60.0f * (dlat + 90.0f) / 2.5f);
    n1 = nlat / 240;
    n2 = (nlat - 240 * n1) / 24;
    n3 = nlat - 240 * n1 - 24 * n2;
    grid[1] = (char)('A' + n1);
    grid[3] = (char)('0' + n2);
    grid[5] = (char)('a' + n3);
}

/* List-directed integer read: blanks, optional sign, digits, then a
 * separator or end. Anything else fails without touching *v. */
static int wsjtx_parse_int(const char *s, int n, int *v)
{
    int i = 0, neg = 0, digits = 0;
    long val = 0;

    while (i < n && s[i] == ' ')
        i++;
    if (i < n && (s[i] == '+' || s[i] == '-')) {
        neg = s[i] == '-';
        i++;
    }
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        val = val * 10 + (s[i] - '0');
        digits++;
        i++;
    }
    if (digits == 0)
        return 0;
    if (i < n && s[i] != ' ' && s[i] != ',' && s[i] != '/')
        return 0;
    *v = neg ? -(int)val : (int)val;
    return 1;
}

static void wsjtx_packgrid(const char *grid_in, int *ng, int *text)
{
    /* Upstream rewrites its argument on the KA/LA path; callers only
     * keep diagnostics from it, so a local image is equivalent. */
    char grid[4];
    char grid6[6];
    float dlong, dlat;
    int n = 99, lon, lat;

    *text = 0;
    memcpy(grid, grid_in, 4);
    if (grid[0] == ' ' && grid[1] == ' ' && grid[2] == ' ' && grid[3] == ' ') {
        *ng = 32401;
        return;
    }
    if (grid[0] == '-') {
        if (wsjtx_parse_int(grid + 1, 2, &n) && n >= 1 && n <= 30) {
            *ng = 32401 + n;
            return;
        }
    } else if (grid[0] == 'R' && grid[1] == '-') {
        if (wsjtx_parse_int(grid + 2, 2, &n) && n >= 1 && n <= 30) {
            *ng = 32431 + n;
            return;
        }
    } else if (grid[0] == 'R' && grid[1] == 'O' && grid[2] == ' ' &&
        grid[3] == ' ') {
        *ng = 32462;
        return;
    } else if (grid[0] == 'R' && grid[1] == 'R' && grid[2] == 'R' &&
        grid[3] == ' ') {
        *ng = 32463;
        return;
    } else if (grid[0] == '7' && grid[1] == '3' && grid[2] == ' ' &&
        grid[3] == ' ') {
        *ng = 32464;
        return;
    }
    if (!wsjtx_parse_int(grid, 4, &n)) {
        if (!wsjtx_parse_int(grid + 1, 3, &n))
            n = 99;
    }
    if (n >= -50 && n <= 49) {
        int v = n + 50;

        grid[0] = grid[0] == 'R' ? 'L' : 'K';
        grid[1] = 'A';
        grid[2] = (char)('0' + v / 10);
        grid[3] = (char)('0' + v % 10);
    } else {
        if (grid[0] < 'A' || grid[0] > 'R')
            *text = 1;
        if (grid[1] < 'A' || grid[1] > 'R')
            *text = 1;
        if (grid[2] < '0' || grid[2] > '9')
            *text = 1;
        if (grid[3] < '0' || grid[3] > '9')
            *text = 1;
        if (*text)
            return;
    }
    memcpy(grid6, grid, 4);
    grid6[4] = 'm';
    grid6[5] = 'm';
    wsjtx_grid2deg(grid6, &dlong, &dlat);
    lon = (int)dlong;
    lat = (int)(dlat + 90.0);
    *ng = ((lon + 180) / 2) * 180 + lat;
}

static void wsjtx_unpackgrid(int ng, char *grid)
{
    char grid6[6];
    float dlat, dlong;
    int n;

    memset(grid, ' ', 4);
    if (ng < 32400) {
        dlat = (float)(ng % 180) - 90.0f;
        dlong = (float)((ng / 180) * 2 - 180 + 2);
        wsjtx_deg2grid(dlong, dlat, grid6);
        memcpy(grid, grid6, 4);
        if (grid[0] == 'K' && grid[1] == 'A') {
            char tmp[16];

            n = (grid[2] - '0') * 10 + (grid[3] - '0') - 50;
            snprintf(tmp, sizeof(tmp), "%3.2d", n);
            memcpy(grid, tmp, 3);
            grid[3] = ' ';
            if (grid[0] == ' ')
                grid[0] = '+';
        } else if (grid[0] == 'L' && grid[1] == 'A') {
            char tmp[16];

            n = (grid[2] - '0') * 10 + (grid[3] - '0') - 50;
            snprintf(tmp, sizeof(tmp), "R%3.2d", n);
            memcpy(grid, tmp, 4);
            if (grid[1] == ' ')
                grid[1] = '+';
        }
        return;
    }
    n = ng - 32400 - 1;
    if (n >= 1 && n <= 30) {
        char tmp[16];

        snprintf(tmp, sizeof(tmp), "%3.2d", -n);
        memcpy(grid, tmp, 3);
        grid[3] = ' ';
    } else if (n >= 31 && n <= 60) {
        char tmp[16];

        snprintf(tmp, sizeof(tmp), "R%3.2d", -(n - 30));
        memcpy(grid, tmp, 4);
    } else if (n == 61) {
        memcpy(grid, "RO  ", 4);
    } else if (n == 62) {
        memcpy(grid, "RRR ", 4);
    } else if (n == 63) {
        memcpy(grid, "73  ", 4);
    }
}

static void wsjtx_packtext(const char *msg, int *nc1, int *nc2, int *nc3)
{
    static const char c42[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +-./?";
    int i, j;

    *nc1 = 0;
    *nc2 = 0;
    *nc3 = 0;
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 42; j++) {
            if (msg[i] == c42[j])
                break;
        }
        if (j == 42)
            j = 36;
        *nc1 = 42 * *nc1 + j;
    }
    for (i = 5; i < 10; i++) {
        for (j = 0; j < 42; j++) {
            if (msg[i] == c42[j])
                break;
        }
        if (j == 42)
            j = 36;
        *nc2 = 42 * *nc2 + j;
    }
    for (i = 10; i < 13; i++) {
        for (j = 0; j < 42; j++) {
            if (msg[i] == c42[j])
                break;
        }
        if (j == 42)
            j = 36;
        *nc3 = 42 * *nc3 + j;
    }
    *nc1 = 2 * *nc1 + ((*nc3 & 32768) != 0);
    *nc2 = 2 * *nc2 + ((*nc3 & 65536) != 0);
    *nc3 &= 32767;
}

static void wsjtx_unpacktext(int nc1a, int nc2a, int nc3a, char *msg)
{
    static const char c42[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +-./?";
    int nc1 = nc1a, nc2 = nc2a, i;
    int nc3 = nc3a & 32767;

    if (nc1 & 1)
        nc3 += 32768;
    nc1 /= 2;
    if (nc2 & 1)
        nc3 += 65536;
    nc2 /= 2;
    for (i = 4; i >= 0; i--) {
        msg[i] = c42[nc1 % 42];
        nc1 /= 42;
    }
    for (i = 9; i >= 5; i--) {
        msg[i] = c42[nc2 % 42];
        nc2 /= 42;
    }
    for (i = 12; i >= 10; i--) {
        msg[i] = c42[nc3 % 42];
        nc3 /= 42;
    }
    memset(msg + 13, ' ', 9);
}

#define WSJTX_PFX_N 339
#define WSJTX_SFX_N 12

static const char wsjtx_pfx[WSJTX_PFX_N][6] = {
    "1A   ", "1S   ", "3A   ", "3B6  ", "3B8  ", "3B9  ", "3C   ", "3C0  ",
    "3D2  ", "3D2C ", "3D2R ", "3DA  ", "3V   ", "3W   ", "3X   ", "3Y   ",
    "3YB  ", "3YP  ", "4J   ", "4L   ", "4S   ", "4U1I ", "4U1U ", "4W   ",
    "4X   ", "5A   ", "5B   ", "5H   ", "5N   ", "5R   ", "5T   ", "5U   ",
    "5V   ", "5W   ", "5X   ", "5Z   ", "6W   ", "6Y   ", "7O   ", "7P   ",
    "7Q   ", "7X   ", "8P   ", "8Q   ", "8R   ", "9A   ", "9G   ", "9H   ",
    "9J   ", "9K   ", "9L   ", "9M2  ", "9M6  ", "9N   ", "9Q   ", "9U   ",
    "9V   ", "9X   ", "9Y   ", "A2   ", "A3   ", "A4   ", "A5   ", "A6   ",
    "A7   ", "A9   ", "AP   ", "BS7  ", "BV   ", "BV9  ", "BY   ", "C2   ",
    "C3   ", "C5   ", "C6   ", "C9   ", "CE   ", "CE0X ", "CE0Y ", "CE0Z ",
    "CE9  ", "CM   ", "CN   ", "CP   ", "CT   ", "CT3  ", "CU   ", "CX   ",
    "CY0  ", "CY9  ", "D2   ", "D4   ", "D6   ", "DL   ", "DU   ", "E3   ",
    "E4   ", "EA   ", "EA6  ", "EA8  ", "EA9  ", "EI   ", "EK   ", "EL   ",
    "EP   ", "ER   ", "ES   ", "ET   ", "EU   ", "EX   ", "EY   ", "EZ   ",
    "F    ", "FG   ", "FH   ", "FJ   ", "FK   ", "FKC  ", "FM   ", "FO   ",
    "FOA  ", "FOC  ", "FOM  ", "FP   ", "FR   ", "FRG  ", "FRJ  ", "FRT  ",
    "FT5W ", "FT5X ", "FT5Z ", "FW   ", "FY   ", "M    ", "MD   ", "MI   ",
    "MJ   ", "MM   ", "MU   ", "MW   ", "H4   ", "H40  ", "HA   ", "HB   ",
    "HB0  ", "HC   ", "HC8  ", "HH   ", "HI   ", "HK   ", "HK0  ", "HK0M ",
    "HL   ", "HM   ", "HP   ", "HR   ", "HS   ", "HV   ", "HZ   ", "I    ",
    "IS   ", "IS0  ", "J2   ", "J3   ", "J5   ", "J6   ", "J7   ", "J8   ",
    "JA   ", "JDM  ", "JDO  ", "JT   ", "JW   ", "JX   ", "JY   ", "K    ",
    "KG4  ", "KH0  ", "KH1  ", "KH2  ", "KH3  ", "KH4  ", "KH5  ", "KH5K ",
    "KH6  ", "KH7  ", "KH8  ", "KH9  ", "KL   ", "KP1  ", "KP2  ", "KP4  ",
    "KP5  ", "LA   ", "LU   ", "LX   ", "LY   ", "LZ   ", "OA   ", "OD   ",
    "OE   ", "OH   ", "OH0  ", "OJ0  ", "OK   ", "OM   ", "ON   ", "OX   ",
    "OY   ", "OZ   ", "P2   ", "P4   ", "PA   ", "PJ2  ", "PJ7  ", "PY   ",
    "PY0F ", "PT0S ", "PY0T ", "PZ   ", "R1F  ", "R1M  ", "S0   ", "S2   ",
    "S5   ", "S7   ", "S9   ", "SM   ", "SP   ", "ST   ", "SU   ", "SV   ",
    "SVA  ", "SV5  ", "SV9  ", "T2   ", "T30  ", "T31  ", "T32  ", "T33  ",
    "T5   ", "T7   ", "T8   ", "T9   ", "TA   ", "TF   ", "TG   ", "TI   ",
    "TI9  ", "TJ   ", "TK   ", "TL   ", "TN   ", "TR   ", "TT   ", "TU   ",
    "TY   ", "TZ   ", "UA   ", "UA2  ", "UA9  ", "UK   ", "UN   ", "UR   ",
    "V2   ", "V3   ", "V4   ", "V5   ", "V6   ", "V7   ", "V8   ", "VE   ",
    "VK   ", "VK0H ", "VK0M ", "VK9C ", "VK9L ", "VK9M ", "VK9N ", "VK9W ",
    "VK9X ", "VP2E ", "VP2M ", "VP2V ", "VP5  ", "VP6  ", "VP6D ", "VP8  ",
    "VP8G ", "VP8H ", "VP8O ", "VP8S ", "VP9  ", "VQ9  ", "VR   ", "VU   ",
    "VU4  ", "VU7  ", "XE   ", "XF4  ", "XT   ", "XU   ", "XW   ", "XX9  ",
    "XZ   ", "YA   ", "YB   ", "YI   ", "YJ   ", "YK   ", "YL   ", "YN   ",
    "YO   ", "YS   ", "YU   ", "YV   ", "YV0  ", "Z2   ", "Z3   ", "ZA   ",
    "ZB   ", "ZC4  ", "ZD7  ", "ZD8  ", "ZD9  ", "ZF   ", "ZK1N ", "ZK1S ",
    "ZK2  ", "ZK3  ", "ZL   ", "ZL7  ", "ZL8  ", "ZL9  ", "ZP   ", "ZS   ",
    "ZS8  ", "KC4  ", "E5   "
};

static const char wsjtx_sfx[WSJTX_SFX_N] = {
    'P', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A'
};

static void wsjtx_getpfx1(wsjtx_jt65code_t *code, char *callsign, int *k,
    int *nv2)
{
    char callsign0[12], lof[12], rof[12];
    int iz, islash, i, llof, lrof, ispfx, issfx, invalid;

    *k = 0;
    *nv2 = 1;
    memcpy(callsign0, callsign, 12);
    for (iz = 0; iz < 12; iz++) {
        if (callsign[iz] == ' ')
            break;
    }
    islash = -1;
    for (i = 0; i < iz; i++) {
        if (callsign[i] == '/') {
            islash = i;
            break;
        }
    }
    if (islash >= 0 && islash <= iz - 5) {
        char c[8];

        memcpy(c, callsign, (size_t)islash);
        memset(c + islash, ' ', (size_t)(8 - islash));
        memmove(callsign, callsign + islash + 1, (size_t)(iz - islash - 1));
        memset(callsign + iz - islash - 1, ' ',
            (size_t)(12 - iz + islash + 1));
        /* Table names run 4 wide; longer input cannot match. */
        if (islash <= 4) {
            for (i = 0; i < WSJTX_PFX_N; i++) {
                if (strncmp(wsjtx_pfx[i], c, 4) == 0) {
                    *k = i + 1;
                    *nv2 = 2;
                    return;
                }
            }
        }
        if (strncmp(code->addpfx, c, 8) == 0) {
            *k = 449;
            *nv2 = 2;
            return;
        }
    } else if (islash == iz - 2) {
        char c = callsign[iz - 1];

        memset(callsign + islash, ' ', (size_t)(12 - islash));
        for (i = 0; i < WSJTX_SFX_N; i++) {
            if (wsjtx_sfx[i] == c) {
                *k = 401 + i;
                *nv2 = 3;
                return;
            }
        }
    }
    if (islash < 0 || *k != 0)
        return;
    memcpy(lof, callsign0, (size_t)islash);
    memset(lof + islash, ' ', (size_t)(12 - islash));
    memcpy(rof, callsign0 + islash + 1, (size_t)(11 - islash));
    memset(rof + 11 - islash, ' ', (size_t)(islash + 1));
    llof = 12;
    while (llof > 0 && lof[llof - 1] == ' ')
        llof--;
    lrof = 12;
    while (lrof > 0 && rof[lrof - 1] == ' ')
        lrof--;
    ispfx = llof > 0 && llof <= 4;
    issfx = lrof > 0 && lrof <= 3;
    invalid = !ispfx && !issfx;
    if (ispfx && issfx) {
        if (llof < 3)
            issfx = 0;
        if (lrof < 3)
            ispfx = 0;
        if (ispfx && issfx) {
            int ch = callsign0[islash - 1];

            if (ch >= '0' && ch <= '9')
                issfx = 0;
            else
                ispfx = 0;
        }
    }
    if (invalid) {
        *k = -1;
        return;
    }
    if (ispfx) {
        /* Upstream assigns callsign twice here; only the second survives. */
        *k = wsjtx_nchar(lof[0]);
        *k = 37 * *k + wsjtx_nchar(lof[1]);
        *k = 37 * *k + wsjtx_nchar(lof[2]);
        *k = 37 * *k + wsjtx_nchar(lof[3]);
        *nv2 = 4;
        memmove(callsign, callsign0 + islash + 1, (size_t)(11 - islash));
        memset(callsign + 11 - islash, ' ', (size_t)(islash + 1));
        return;
    }
    if (issfx) {
        *k = wsjtx_nchar(rof[0]);
        *k = 37 * *k + wsjtx_nchar(rof[1]);
        *k = 37 * *k + wsjtx_nchar(rof[2]);
        *nv2 = 5;
        memcpy(callsign, callsign0, (size_t)islash);
        memset(callsign + islash, ' ', (size_t)(12 - islash));
    }
}

/* Two-piece concatenation truncated to 12 blank-padded characters. */
static void wsjtx_cat12(char *dst, const char *a, int na, const char *b,
    int nb)
{
    int i = 0, j;

    for (j = 0; j < na && i < 12; j++)
        dst[i++] = a[j];
    for (j = 0; j < nb && i < 12; j++)
        dst[i++] = b[j];
    while (i < 12)
        dst[i++] = ' ';
}

static void wsjtx_getpfx2(wsjtx_jt65code_t *code, int k0, char *callsign)
{
    char old[12], head[10];
    int k = k0, n1;

    memcpy(old, callsign, 12);
    if (k > 450)
        k -= 450;
    if (k >= 1 && k <= WSJTX_PFX_N) {
        for (n1 = 0; n1 < 5 && wsjtx_pfx[k - 1][n1] != ' '; n1++) {
        }
        memcpy(head, wsjtx_pfx[k - 1], (size_t)n1);
        head[n1] = '/';
        wsjtx_cat12(callsign, head, n1 + 1, old, 12);
    } else if (k >= 401 && k <= 400 + WSJTX_SFX_N) {
        for (n1 = 0; n1 < 12 && old[n1] != ' '; n1++) {
        }
        head[0] = '/';
        head[1] = wsjtx_sfx[k - 401];
        wsjtx_cat12(callsign, old, n1, head, 2);
    } else if (k == 449) {
        for (n1 = 0; n1 < 8 && code->addpfx[n1] != ' '; n1++) {
        }
        if (n1 < 1)
            n1 = 8;
        memcpy(head, code->addpfx, (size_t)n1);
        head[n1] = '/';
        wsjtx_cat12(callsign, head, n1 + 1, old, 12);
    }
}

static int wsjtx_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

static void wsjtx_grid2k(const char *grid, int *k)
{
    float xlong, xlat;
    int nlong, nlat;

    wsjtx_grid2deg(grid, &xlong, &xlat);
    nlong = wsjtx_nint(xlong);
    nlat = wsjtx_nint(xlat);
    *k = 0;
    if (nlat >= 85)
        *k = 5 * (nlong + 179) / 2 + nlat - 84;
}

static void wsjtx_k2grid(int k, char *grid)
{
    int nlong = 2 * (((k - 1) / 5) % 90) - 179;
    int nlat = (k - 1) % 5 + 85;

    if (k > 450)
        nlong += 180;
    wsjtx_deg2grid((float)nlong, (float)nlat, grid);
}

/* Labels mirror the Fortran: l10 takes plain text, l20 encodes. */
void wsjtx_jt65code_pack(wsjtx_jt65code_t *code, const char *msg0, int *dat,
    int *itype)
{
    char msg[22], c1[12], c2[12], c3[4], grid6[6];
    int ia0, b0, c0, i, k1 = 0, k2 = 0, nv2a = 1, nv2b = 1;
    int nc1 = 0, nc2 = 0, ng = 0, text1, text2, text3, k, len;

    *itype = 1;
    memset(msg, ' ', 22);
    for (i = 0; i < 22 && msg0[i] != '\0'; i++)
        msg[i] = msg0[i];
    wsjtx_jt65code_format(msg);
    if (msg[0] == 'C' && msg[1] == 'Q' && msg[2] == ' ' && msg[3] >= '0' &&
        msg[3] <= '9' && msg[4] == ' ') {
        memmove(msg + 5, msg + 3, 17);
        memcpy(msg, "CQ 00", 5);
    }
    if (memcmp(msg, "CQ DX ", 6) == 0)
        msg[2] = '9';
    if (msg[0] == 'C' && msg[1] == 'Q' && msg[2] == ' ' && msg[3] >= 'A' &&
        msg[3] <= 'Z' && msg[4] >= 'A' && msg[4] <= 'Z' && msg[5] == ' ') {
        memmove(msg + 2, msg + 3, 19);
        msg[0] = 'E';
        msg[1] = '9';
        msg[21] = ' ';
    }
    if (msg[0] == 'C' && msg[1] == 'Q' && msg[2] == ' ') {
        ia0 = 2;
        if (msg[3] >= '0' && msg[3] <= '9' && msg[4] >= '0' &&
            msg[4] <= '9' && msg[5] >= '0' && msg[5] <= '9')
            ia0 = 6;
    } else {
        for (ia0 = 0; ia0 < 22; ia0++) {
            if (msg[ia0] == ' ')
                break;
        }
        if (ia0 == 22)
            goto l10;
    }
    memset(c1, ' ', 12);
    len = ia0 < 12 ? ia0 : 12;
    memcpy(c1, msg, (size_t)len);
    for (b0 = ia0 + 1; b0 < 22; b0++) {
        if (msg[b0] == ' ')
            break;
    }
    if (b0 == 22)
        goto l10;
    memset(c2, ' ', 12);
    len = b0 - ia0 - 1 < 12 ? b0 - ia0 - 1 : 12;
    memcpy(c2, msg + ia0 + 1, (size_t)len);
    for (c0 = b0 + 1; c0 < 22; c0++) {
        if (msg[c0] == ' ')
            break;
    }
    if (c0 == 22)
        goto l10;
    memset(c3, ' ', 4);
    len = c0 - b0;
    if (len > 4)
        len = 4;
    memcpy(c3, msg + b0 + 1, (size_t)len);
    if (c3[0] == 'O' && c3[1] == 'O' && c3[2] == 'O' && c3[3] == ' ')
        memset(c3, ' ', 4);
    wsjtx_getpfx1(code, c1, &k1, &nv2a);
    if (nv2a >= 4)
        goto l10;
    wsjtx_packcall(c1, &nc1, &text1);
    if (text1)
        goto l10;
    wsjtx_getpfx1(code, c2, &k2, &nv2b);
    wsjtx_packcall(c2, &nc2, &text2);
    if (text2)
        goto l10;
    if (nv2a == 2 || nv2a == 3 || nv2b == 2 || nv2b == 3) {
        if (k1 < 0 || k2 < 0 || k1 * k2 != 0)
            goto l10;
        if (k2 > 0)
            k2 += 450;
        k = k1 > k2 ? k1 : k2;
        if (k > 0) {
            wsjtx_k2grid(k, grid6);
            memcpy(c3, grid6, 4);
        }
    }
    wsjtx_packgrid(c3, &ng, &text3);
    if (nv2a < 4 && nv2b < 4 && !text1 && !text2 && !text3)
        goto l20;
    nc1 = 0;
    if (nv2b == 4) {
        if (c1[0] == 'C' && c1[1] == 'Q' && c1[2] == ' ' && !text3)
            nc1 = 262178563 + k2;
        if (c1[0] == 'Q' && c1[1] == 'R' && c1[2] == 'Z' && c1[3] == ' ' &&
            !text3)
            nc1 = 264002072 + k2;
        if (c1[0] == 'D' && c1[1] == 'E' && c1[2] == ' ' && !text3)
            nc1 = 265825581 + k2;
    } else if (nv2b == 5) {
        if (c1[0] == 'C' && c1[1] == 'Q' && c1[2] == ' ' && !text3)
            nc1 = 267649090 + k2;
        if (c1[0] == 'Q' && c1[1] == 'R' && c1[2] == 'Z' && c1[3] == ' ' &&
            !text3)
            nc1 = 267698375 + k2;
        if (c1[0] == 'D' && c1[1] == 'E' && c1[2] == ' ' && !text3)
            nc1 = 267747660 + k2;
    }
    if (nc1 != 0)
        goto l20;
l10:
    *itype = 6;
    wsjtx_packtext(msg, &nc1, &nc2, &ng);
    ng += 32768;
l20:
    if (*itype != 6)
        *itype = nv2a > nv2b ? nv2a : nv2b;
    dat[0] = (nc1 >> 22) & 63;
    dat[1] = (nc1 >> 16) & 63;
    dat[2] = (nc1 >> 10) & 63;
    dat[3] = (nc1 >> 4) & 63;
    dat[4] = 4 * (nc1 & 15) + ((nc2 >> 26) & 3);
    dat[5] = (nc2 >> 20) & 63;
    dat[6] = (nc2 >> 14) & 63;
    dat[7] = (nc2 >> 8) & 63;
    dat[8] = (nc2 >> 2) & 63;
    dat[9] = 16 * (nc2 & 3) + ((ng >> 12) & 15);
    dat[10] = (ng >> 6) & 63;
    dat[11] = ng & 63;
}

static void wsjtx_putmsg(char *msg, int *j, const char *s, int len)
{
    int i;

    for (i = 0; i < len; i++) {
        if (*j < 22)
            msg[*j] = s[i];
        (*j)++;
    }
}

void wsjtx_jt65code_unpack(wsjtx_jt65code_t *code, const int *dat, char *msg)
{
    char c1[12], c2[12], grid[4], grid6[6], psfx[4], junk[4];
    int nc1, nc2, ng, iv2, junkv, k, nfreq, i, j, j1, n1, n2, cqnnn = 0;

    nc1 = (dat[0] << 22) + (dat[1] << 16) + (dat[2] << 10) + (dat[3] << 4) +
        ((dat[4] >> 2) & 15);
    nc2 = ((dat[4] & 3) << 26) + (dat[5] << 20) + (dat[6] << 14) +
        (dat[7] << 8) + (dat[8] << 2) + ((dat[9] >> 4) & 3);
    ng = ((dat[9] & 15) << 12) + (dat[10] << 6) + dat[11];
    memset(msg, ' ', 22);
    msg[22] = '\0';
    if (ng >= 32768) {
        wsjtx_unpacktext(nc1, nc2, ng, msg);
        goto fixup;
    }
    wsjtx_unpackcall(nc1, c1, &iv2, psfx);
    if (iv2 == 0) {
        if (nc1 == 37 * 36 * 10 * 27 * 27 * 27 + 1) {
            memcpy(c1, "CQ    ", 6);
            memset(c1 + 6, ' ', 6);
        }
        if (nc1 == 37 * 36 * 10 * 27 * 27 * 27 + 2) {
            memcpy(c1, "QRZ   ", 6);
            memset(c1 + 6, ' ', 6);
        }
        nfreq = nc1 - (37 * 36 * 10 * 27 * 27 * 27 + 3);
        if (nfreq >= 0 && nfreq <= 999) {
            snprintf(c1, 7, "CQ %03d", nfreq);
            memset(c1 + 6, ' ', 6);
            cqnnn = 1;
        }
    }
    wsjtx_unpackcall(nc2, c2, &junkv, junk);
    wsjtx_unpackgrid(ng, grid);
    if (iv2 > 0) {
        for (i = 0; i < 4; i++) {
            if (psfx[i] == '\0')
                psfx[i] = ' ';
        }
        n1 = 4;
        while (n1 > 0 && psfx[n1 - 1] == ' ')
            n1--;
        n2 = 12;
        while (n2 > 0 && c2[n2 - 1] == ' ')
            n2--;
        j = 0;
        if (iv2 == 1) {
            wsjtx_putmsg(msg, &j, "CQ ", 3);
            wsjtx_putmsg(msg, &j, psfx, n1);
            wsjtx_putmsg(msg, &j, "/", 1);
            wsjtx_putmsg(msg, &j, c2, n2);
            wsjtx_putmsg(msg, &j, " ", 1);
            wsjtx_putmsg(msg, &j, grid, 4);
        } else if (iv2 == 2) {
            wsjtx_putmsg(msg, &j, "QRZ ", 4);
            wsjtx_putmsg(msg, &j, psfx, n1);
            wsjtx_putmsg(msg, &j, "/", 1);
            wsjtx_putmsg(msg, &j, c2, n2);
            wsjtx_putmsg(msg, &j, " ", 1);
            wsjtx_putmsg(msg, &j, grid, 4);
        } else if (iv2 == 3) {
            wsjtx_putmsg(msg, &j, "DE ", 3);
            wsjtx_putmsg(msg, &j, psfx, n1);
            wsjtx_putmsg(msg, &j, "/", 1);
            wsjtx_putmsg(msg, &j, c2, n2);
            wsjtx_putmsg(msg, &j, " ", 1);
            wsjtx_putmsg(msg, &j, grid, 4);
        } else if (iv2 == 4) {
            wsjtx_putmsg(msg, &j, "CQ ", 3);
            wsjtx_putmsg(msg, &j, c2, n2);
            wsjtx_putmsg(msg, &j, "/", 1);
            wsjtx_putmsg(msg, &j, psfx, n1);
            wsjtx_putmsg(msg, &j, " ", 1);
            wsjtx_putmsg(msg, &j, grid, 4);
        } else if (iv2 == 5) {
            wsjtx_putmsg(msg, &j, "QRZ ", 4);
            wsjtx_putmsg(msg, &j, c2, n2);
            wsjtx_putmsg(msg, &j, "/", 1);
            wsjtx_putmsg(msg, &j, psfx, n1);
            wsjtx_putmsg(msg, &j, " ", 1);
            wsjtx_putmsg(msg, &j, grid, 4);
        } else if (iv2 == 6) {
            wsjtx_putmsg(msg, &j, "DE ", 3);
            wsjtx_putmsg(msg, &j, c2, n2);
            wsjtx_putmsg(msg, &j, "/", 1);
            wsjtx_putmsg(msg, &j, psfx, n1);
            wsjtx_putmsg(msg, &j, " ", 1);
            wsjtx_putmsg(msg, &j, grid, 4);
        } else if (iv2 == 7) {
            memcpy(grid6, grid, 4);
            grid6[4] = 'm';
            grid6[5] = 'a';
            wsjtx_grid2k(grid6, &k);
            if (k >= 451 && k <= 900) {
                wsjtx_getpfx2(code, k, c2);
                n2 = 12;
                while (n2 > 0 && c2[n2 - 1] == ' ')
                    n2--;
                wsjtx_putmsg(msg, &j, "DE ", 3);
                wsjtx_putmsg(msg, &j, c2, n2);
            } else {
                wsjtx_putmsg(msg, &j, "DE ", 3);
                wsjtx_putmsg(msg, &j, c2, n2);
                wsjtx_putmsg(msg, &j, " ", 1);
                wsjtx_putmsg(msg, &j, grid, 4);
            }
        } else if (iv2 == 8) {
            memset(msg, ' ', 22);
        }
        goto fixup;
    }
    memcpy(grid6, grid, 4);
    grid6[4] = 'm';
    grid6[5] = 'a';
    wsjtx_grid2k(grid6, &k);
    if (k >= 1 && k <= 450)
        wsjtx_getpfx2(code, k, c1);
    if (k >= 451 && k <= 900)
        wsjtx_getpfx2(code, k, c2);
    for (i = 0; i < 12; i++) {
        if (c1[i] == '\0')
            break;
    }
    if (i < 12 && i >= 2)
        memset(c1 + i, ' ', (size_t)(12 - i));
    for (i = 0; i < 12; i++) {
        if (c2[i] == '\0')
            break;
    }
    if (i < 12 && i >= 2)
        memset(c2 + i, ' ', (size_t)(12 - i));
    if (cqnnn) {
        memcpy(msg, c1, 12);
        memset(msg + 12, ' ', 10);
        j1 = 7;
        goto c2loop;
    }
    j = 0;
    for (i = 0; i < 12; i++) {
        msg[j++] = c1[i];
        if (c1[i] == ' ')
            break;
    }
    if (i == 12) {
        msg[j++] = ' ';
    }
    j1 = j;
c2loop:
    for (i = 0; i < 12; i++) {
        if (j1 <= 21)
            j1++;
        msg[j1 - 1] = c2[i];
        if (c2[i] == ' ')
            break;
    }
    if (i == 12) {
        if (j1 <= 21)
            j1++;
        msg[j1 - 1] = ' ';
    }
    if (k == 0) {
        for (i = 0; i < 4; i++) {
            if (j1 <= 21)
                j1++;
            msg[j1 - 1] = grid[i];
        }
        if (j1 <= 21)
            j1++;
        msg[j1 - 1] = ' ';
    }
fixup:
    if (memcmp(msg, "CQ9DX ", 6) == 0)
        msg[2] = ' ';
    if (msg[0] == 'E' && msg[1] == '9' && msg[2] >= 'A' && msg[2] <= 'Z' &&
        msg[3] >= 'A' && msg[3] <= 'Z' && msg[4] == ' ') {
        memmove(msg + 3, msg + 2, 19);
        memcpy(msg, "CQ ", 3);
    }
    if (memcmp(msg, "CQ 00", 5) == 0 && msg[5] >= '0' && msg[5] <= '9') {
        memmove(msg + 3, msg + 5, 17);
        memcpy(msg, "CQ ", 3);
        memset(msg + 20, ' ', 2);
    }
}

/* Message to channel tones, ported from gen65.f90. The '@'
 * branch parses a list-directed integer over the four
 * characters past it; the shorthand branch alternates
 * groups of four between 0 and 10*nspecial and runs out
 * mid-group at tone 126. */

static const int jt65_nprc[126] = {
    1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0,
    0, 1, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 1,
    0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1,
    0, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1,
    0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1,
    1, 1, 1, 1, 1, 1
};

static int jt65_atfreq(const char *s, int *nfreq)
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

void wsjtx_jt65code_gen(wsjtx_jt65code_t *code, const char *msg0,
    int ichk, char *msgsent, int *itone, int *itype)
{
    char msg[23], cok[4];
    int dgen[12], sent[63];
    int nspecial, ntest, i, j, k;
    float flip;

    if (msg0[0] == '@') {
        int nfreq = 1000;

        jt65_atfreq(msg0 + 1, &nfreq);
        itone[0] = nfreq;
        return;
    }
    for (i = 0; i < 22 && msg0[i] != '\0'; i++)
        msg[i] = msg0[i];
    for (; i < 22; i++)
        msg[i] = ' ';
    msg[22] = '\0';
    for (i = 0; i < 22; i++) {
        if (msg[0] != ' ')
            break;
        memmove(msg, msg + i + 1, (size_t)(22 - i - 1));
        memset(msg + 22 - i - 1, ' ', (size_t)(i + 1));
    }
    wsjtx_jt65code_check(msg, cok, &nspecial, &flip);
    ntest = flip < 0.0f ? 1 : 0;
    if (nspecial == 0) {
        wsjtx_jt65code_pack(code, msg, dgen, itype);
        wsjtx_jt65code_unpack(code, dgen, msgsent);
        memcpy(msgsent + 19, cok, 3);
        wsjtx_jt65code_format(msgsent);
        if (ichk != 0)
            return;
        wsjtx_jt65code_rs_encode(code, dgen, sent);
        wsjtx_jt65code_interleave(sent, 1);
        wsjtx_jt65code_gray(sent, 63, 1);
        k = 0;
        for (j = 0; j < 126; j++) {
            if (jt65_nprc[j] == ntest) {
                itone[j] = sent[k] + 2;
                k++;
            } else {
                itone[j] = 0;
            }
        }
    } else {
        k = 0;
        for (j = 0; j < 32; j++) {
            int n;

            for (n = 0; n < 4; n++) {
                if ((j & 1) == 0)
                    itone[k] = 0;
                else
                    itone[k] = 10 * nspecial;
                k++;
                if (k == 126)
                    break;
            }
            if (k == 126)
                break;
        }
        memcpy(msgsent, msg, 22);
        msgsent[22] = '\0';
        *itype = 7;
    }
}
