/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <stddef.h>
#include <wsjtx/q65ap.h>

static const int q65ap_naptypes[6][4] = {
    { 1, 2, 0, 0 },
    { 2, 3, 0, 0 },
    { 2, 3, 0, 0 },
    { 3, 4, 5, 6 },
    { 3, 4, 5, 6 },
    { 3, 1, 2, 0 }
};

static const int q65ap_mcq[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 1, 0, 0
};

static const int q65ap_mcqru[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1,
    1, 1, 1, 0, 0, 1, 1, 0, 0
};

static const int q65ap_mcqfd[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0,
    1, 0, 0, 1, 0, 0, 0, 1, 0
};

static const int q65ap_mcqtest[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1,
    1, 1, 1, 1, 1, 0, 0, 1, 0
};

static const int q65ap_mcqww[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0,
    0, 1, 1, 0, 1, 1, 1, 1, 0
};

static const int q65ap_mrrr[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1
};

static const int q65ap_m73[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0, 1
};

static const int q65ap_mrr73[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1
};

int wsjtx_q65ap_masks(int progress, int ipass, int ncontest,
    int lapcqonly, const int apsym0[WSJTX_Q65AP_NAPSYM],
    const int aph10[10], int apmask[WSJTX_Q65AP_NPACK],
    int apsymbols[WSJTX_Q65AP_NPACK])
{
    int mask[WSJTX_Q65AP_NAP], sym[WSJTX_Q65AP_NAP];
    int iaptype, i, g;

    for (i = 0; i < WSJTX_Q65AP_NPACK; i++) {
        apmask[i] = 0;
        apsymbols[i] = 0;
    }
    if (progress < 0 || progress > 5 || ipass < 1 || ipass > 4)
        return 0;
    for (i = 0; i < WSJTX_Q65AP_NAP; i++) {
        mask[i] = 0;
        sym[i] = 0;
    }
    iaptype = q65ap_naptypes[progress][ipass - 1];
    if (lapcqonly)
        iaptype = 1;
    if (ncontest >= 6)
        return iaptype;
    if (iaptype >= 2 && apsym0[0] > 1)
        return iaptype;
    if (ncontest == 7 && iaptype >= 2 && aph10[0] > 1)
        return iaptype;
    if (iaptype >= 3 && apsym0[29] > 1)
        return iaptype;
    if (iaptype == 1) {
        const int *cq = NULL;
        if (ncontest == 0 || ncontest == 7)
            cq = q65ap_mcq;
        else if (ncontest == 1 || ncontest == 2)
            cq = q65ap_mcqtest;
        else if (ncontest == 3)
            cq = q65ap_mcqfd;
        else if (ncontest == 4)
            cq = q65ap_mcqru;
        else if (ncontest == 5)
            cq = q65ap_mcqww;
        for (i = 0; i < 29; i++) {
            mask[i] = 1;
            if (cq != NULL)
                sym[i] = cq[i];
        }
        mask[74] = 1;
        mask[75] = 1;
        mask[76] = 1;
        mask[77] = 1;
        sym[76] = 1;
    } else if (iaptype == 2) {
        if (ncontest == 0 || ncontest == 1 || ncontest == 5) {
            for (i = 0; i < 29; i++) {
                mask[i] = 1;
                sym[i] = apsym0[i];
            }
            mask[74] = 1;
            mask[75] = 1;
            mask[76] = 1;
            mask[77] = 1;
            sym[76] = 1;
        } else if (ncontest == 2) {
            for (i = 0; i < 28; i++) {
                mask[i] = 1;
                sym[i] = apsym0[i];
            }
            mask[71] = 1;
            mask[72] = 1;
            mask[73] = 1;
            sym[72] = 1;
            mask[74] = 1;
            mask[75] = 1;
            mask[76] = 1;
            mask[77] = 1;
        } else if (ncontest == 3) {
            for (i = 0; i < 28; i++) {
                mask[i] = 1;
                sym[i] = apsym0[i];
            }
            mask[74] = 1;
            mask[75] = 1;
            mask[76] = 1;
            mask[77] = 1;
        } else if (ncontest == 4) {
            for (i = 0; i < 28; i++) {
                mask[i + 1] = 1;
                sym[i + 1] = apsym0[i];
            }
            mask[74] = 1;
            mask[75] = 1;
            mask[76] = 1;
            mask[77] = 1;
            sym[76] = 1;
        } else if (ncontest == 7) {
            for (i = 0; i < 28; i++) {
                mask[i + 28] = 1;
                sym[i + 28] = apsym0[i];
            }
            for (i = 0; i < 10; i++) {
                mask[i + 56] = 1;
                sym[i + 56] = aph10[i];
            }
            for (i = 71; i < 78; i++)
                mask[i] = 1;
            sym[73] = 1;
        }
    } else if (iaptype == 3) {
        if (ncontest == 0 || ncontest == 1 || ncontest == 2 ||
            ncontest == 5 || ncontest == 7) {
            for (i = 0; i < 58; i++) {
                mask[i] = 1;
                sym[i] = apsym0[i];
            }
            mask[74] = 1;
            mask[75] = 1;
            mask[76] = 1;
            mask[77] = 1;
            sym[76] = 1;
        } else if (ncontest == 3) {
            for (i = 0; i < 28; i++) {
                mask[i] = 1;
                sym[i] = apsym0[i];
            }
            for (i = 0; i < 28; i++) {
                mask[i + 28] = 1;
                sym[i + 28] = apsym0[i + 29];
            }
            for (i = 71; i < 78; i++)
                mask[i] = 1;
        } else if (ncontest == 4) {
            for (i = 0; i < 28; i++) {
                mask[i + 1] = 1;
                sym[i + 1] = apsym0[i];
            }
            for (i = 0; i < 28; i++) {
                mask[i + 29] = 1;
                sym[i + 29] = apsym0[i + 29];
            }
            mask[74] = 1;
            mask[75] = 1;
            mask[76] = 1;
            mask[77] = 1;
            sym[76] = 1;
        }
    } else if (iaptype >= 4) {
        const int *tail = q65ap_mrrr;
        if (iaptype == 5) {
            if (ncontest == 7)
                return iaptype;
            tail = q65ap_m73;
        } else if (iaptype == 6) {
            tail = q65ap_mrr73;
        }
        if (ncontest <= 5 ||
            (ncontest == 7 && iaptype == 6)) {
            for (i = 0; i < WSJTX_Q65AP_NAP; i++)
                mask[i] = 1;
            mask[71] = 0;
            mask[72] = 0;
            mask[73] = 0;
            for (i = 0; i < 58; i++)
                sym[i] = apsym0[i];
            for (i = 0; i < 19; i++)
                sym[58 + i] = tail[i];
        } else if (ncontest == 7 && iaptype == 4) {
            for (i = 0; i < 28; i++) {
                mask[i] = 1;
                sym[i] = apsym0[i];
            }
            for (i = 0; i < 10; i++) {
                mask[i + 56] = 1;
                sym[i + 56] = aph10[i];
            }
            for (i = 71; i < 78; i++)
                mask[i] = 1;
            sym[73] = 1;
        }
    }
    for (g = 0; g < WSJTX_Q65AP_NPACK; g++) {
        int mv = 0, sv = 0;
        for (i = 0; i < 6; i++) {
            mv = mv * 2 + mask[g * 6 + i];
            sv = sv * 2 + sym[g * 6 + i];
        }
        apmask[g] = mv;
        apsymbols[g] = sv;
    }
    return iaptype;
}

static const int q65ap_isync[22] = {
    0, 8, 11, 12, 14, 21, 22, 25, 26, 32, 34, 37, 45, 49, 54,
    59, 61, 65, 68, 73, 75, 84
};

static const char q65ap_rr73[16] = "111111010010011";

static int q65ap_trim(const char *s, int max)
{
    int n = 0;
    while (n < max && s[n] != '\0')
        n++;
    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

static int q65ap_is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static int q65ap_is_letter(char c)
{
    return c >= 'A' && c <= 'Z';
}

static int q65ap_stdcall(const char *call, int n)
{
    int i, iarea, npdig, nplet, nslet;
    if (n < 2)
        return 0;
    iarea = 1;
    for (i = n; i >= 2; i--) {
        if (q65ap_is_digit(call[i - 1])) {
            iarea = i;
            break;
        }
    }
    npdig = 0;
    nplet = 0;
    for (i = 1; i < iarea; i++) {
        if (q65ap_is_digit(call[i - 1]))
            npdig++;
        if (q65ap_is_letter(call[i - 1]))
            nplet++;
    }
    nslet = 0;
    for (i = iarea + 1; i <= n; i++) {
        if (q65ap_is_letter(call[i - 1]))
            nslet++;
    }
    if (iarea < 2 || iarea > 3 || nplet == 0 ||
        npdig >= iarea - 1 || nslet > 3)
        return 0;
    return 1;
}

static int q65ap_isgrid4(const char *g)
{
    return g[0] >= 'A' && g[0] <= 'R' &&
        g[1] >= 'A' && g[1] <= 'R' &&
        g[2] >= '0' && g[2] <= '9' &&
        g[3] >= '0' && g[3] <= '9' &&
        !(g[0] == 'R' && g[1] == 'R' && g[2] == '7' &&
        g[3] == '3');
}

static int q65ap_assemble(const char *my, int n_my, const char *hi,
    int n_hi, int my_bracket, int hi_bracket, char *msg)
{
    int n = 0;
    if (my_bracket)
        msg[n++] = '<';
    while (n_my-- > 0)
        msg[n++] = *my++;
    if (my_bracket)
        msg[n++] = '>';
    msg[n++] = ' ';
    if (hi_bracket)
        msg[n++] = '<';
    while (n_hi-- > 0)
        msg[n++] = *hi++;
    if (hi_bracket)
        msg[n++] = '>';
    return n;
}

int wsjtx_q65ap_set_list(wsjtx_jt77code_t *c, wsjtx_q65code_t *q,
    const char *mycall, const char *hiscall, const char *hisgrid,
    int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN])
{
    char my[12], hi[12], grid[6];
    char msg[38];
    int n_my, n_hi, my_std, his_std;
    int i, j;
    for (i = 0; i < 12; i++) {
        my[i] = ' ';
        hi[i] = ' ';
    }
    for (i = 0; i < 12 && mycall[i] != '\0'; i++)
        my[i] = mycall[i];
    for (i = 0; i < 12 && hiscall[i] != '\0'; i++)
        hi[i] = hiscall[i];
    for (i = 0; i < 6; i++)
        grid[i] = ' ';
    for (i = 0; i < 6 && hisgrid[i] != '\0'; i++)
        grid[i] = hisgrid[i];
    if (hi[0] == ' ')
        return 0;
    n_my = q65ap_trim(my, 12);
    n_hi = q65ap_trim(hi, 12);
    my_std = q65ap_stdcall(my, n_my);
    his_std = q65ap_stdcall(hi, n_hi);
    for (i = 1; i <= WSJTX_Q65AP_MAXCW; i++) {
        char c77[77];
        int tones[85];
        int i3 = -1, n3 = -1;
        int j0, k, p, ng15;
        int n = q65ap_assemble(my, n_my, hi, n_hi, 0, 0, msg);
        if (!my_std) {
            if (i == 1 || i >= 6)
                n = q65ap_assemble(my, n_my, hi, n_hi, 1, 0,
                    msg);
            else if (i >= 2 && i <= 4)
                n = q65ap_assemble(my, n_my, hi, n_hi, 0, 1,
                    msg);
        } else if (!his_std) {
            if (i <= 4 || i == 6)
                n = q65ap_assemble(my, n_my, hi, n_hi, 1, 0,
                    msg);
            else if (i >= 7)
                n = q65ap_assemble(my, n_my, hi, n_hi, 0, 1,
                    msg);
        }
        for (j = n; j < 37; j++)
            msg[j] = ' ';
        msg[37] = '\0';
        j0 = q65ap_trim(msg, 37) + 1;
        if (i == 2) {
            msg[j0] = 'R';
            msg[j0 + 1] = 'R';
            msg[j0 + 2] = 'R';
        } else if (i == 3) {
            msg[j0] = 'R';
            msg[j0 + 1] = 'R';
            msg[j0 + 2] = '7';
            msg[j0 + 3] = '3';
        } else if (i == 4) {
            msg[j0] = '7';
            msg[j0 + 1] = '3';
        } else if (i == 5) {
            n = 3;
            msg[0] = 'C';
            msg[1] = 'Q';
            msg[2] = ' ';
            for (j = 0; j < n_hi; j++)
                msg[n++] = hi[j];
            if (his_std) {
                msg[n++] = ' ';
                for (j = 0; j < 4; j++)
                    msg[n++] = grid[j];
            }
            for (j = n; j < 37; j++)
                msg[j] = ' ';
        } else if (i == 6 && his_std) {
            for (j = 0; j < 4; j++)
                msg[j0 + j] = grid[j];
        } else if (i >= 7) {
            int isnr = -50 + (i - 7) / 2;
            int av = isnr < 0 ? -isnr : isnr;
            if (i % 2 == 1) {
                msg[j0] = isnr < 0 ? '-' : '+';
                msg[j0 + 1] = (char)('0' + av / 10);
                msg[j0 + 2] = (char)('0' + av % 10);
            } else {
                msg[j0] = 'R';
                msg[j0 + 1] = isnr < 0 ? '-' : '+';
                msg[j0 + 2] = (char)('0' + av / 10);
                msg[j0 + 3] = (char)('0' + av % 10);
            }
        }
        wsjtx_jt77code_pack77(c, msg, &i3, &n3, c77);
        ng15 = 0;
        for (j = 59; j < 74; j++)
            ng15 = ng15 * 2 + (c77[j] == '1');
        if (ng15 == 32373) {
            for (j = 0; j < 15; j++)
                c77[59 + j] = q65ap_rr73[j];
        }
        wsjtx_q65code_encode(q, c77, tones, NULL, NULL);
        p = 0;
        k = 0;
        for (j = 0; j < 85; j++) {
            if (k < 22 && j == q65ap_isync[k]) {
                k++;
                continue;
            }
            codewords[i - 1][p++] = tones[j] - 1;
        }
    }
    return WSJTX_Q65AP_MAXCW;
}

int wsjtx_q65ap_set_list2(wsjtx_jt77code_t *c, wsjtx_q65code_t *q,
    const char *mycall, const char *hiscall, const char *hisgrid,
    const wsjtx_q65ap_caller_t *callers, int ncallers,
    int codewords[WSJTX_Q65AP_MAXCW][WSJTX_Q65AP_CWLEN])
{
    char my[12], hi[12], grid[6];
    char c6[6], g4[4];
    char msg[38];
    int n_my, n_hi, his_std;
    int i, j, jmax, n;

    for (i = 0; i < 12; i++) {
        my[i] = ' ';
        hi[i] = ' ';
    }
    for (i = 0; i < 12 && mycall[i] != '\0'; i++)
        my[i] = mycall[i];
    for (i = 0; i < 12 && hiscall[i] != '\0'; i++)
        hi[i] = hiscall[i];
    for (i = 0; i < 6; i++)
        grid[i] = ' ';
    for (i = 0; i < 6 && hisgrid[i] != '\0'; i++)
        grid[i] = hisgrid[i];
    n_my = q65ap_trim(my, 12);
    n_hi = q65ap_trim(hi, 12);
    his_std = q65ap_stdcall(hi, n_hi);
    if (ncallers < 0)
        ncallers = 0;
    if (ncallers > WSJTX_Q65AP_MAXCALLERS)
        ncallers = WSJTX_Q65AP_MAXCALLERS;
    jmax = ncallers;
    if (his_std && q65ap_isgrid4(grid)) {
        jmax = ncallers + 1;
        if (jmax > WSJTX_Q65AP_MAXCALLERS)
            jmax = WSJTX_Q65AP_MAXCALLERS;
        for (j = 0; j < ncallers; j++) {
            char c6j[6];
            int k, same = 1;
            for (k = 0; k < 6; k++)
                c6j[k] = ' ';
            for (k = 0; k < 6 && callers[j].call[k] != '\0';
                k++)
                c6j[k] = callers[j].call[k];
            for (k = 0; k < 6; k++) {
                if (c6j[k] != hi[k]) {
                    same = 0;
                    break;
                }
            }
            if (same) {
                jmax = ncallers;
                break;
            }
        }
    }
    for (j = 0; j < WSJTX_Q65AP_CWLEN; j++)
        codewords[0][j] = 0;
    i = 1;
    for (j = 1; j <= jmax; j++) {
        int n_c6, k, t;
        if (j == ncallers + 1) {
            for (k = 0; k < 6; k++)
                c6[k] = hi[k];
            for (k = 0; k < 4; k++)
                g4[k] = grid[k];
        } else {
            for (k = 0; k < 6; k++)
                c6[k] = ' ';
            for (k = 0; k < 6 && callers[j - 1].call[k] != '\0';
                k++)
                c6[k] = callers[j - 1].call[k];
            for (k = 0; k < 4; k++)
                g4[k] = ' ';
            for (k = 0; k < 4 && callers[j - 1].grid[k] != '\0';
                k++)
                g4[k] = callers[j - 1].grid[k];
        }
        n_c6 = q65ap_trim(c6, 6);
        for (k = 1; k <= 5; k++) {
            char c77[77];
            int tones[85];
            int i3 = -1, n3 = -1;
            int m, p, ng15;
            t = 0;
            for (m = 0; m < n_my; m++)
                msg[t++] = my[m];
            msg[t++] = ' ';
            for (m = 0; m < n_c6; m++)
                msg[t++] = c6[m];
            for (m = t; m < 37; m++)
                msg[m] = ' ';
            msg[37] = '\0';
            t = q65ap_trim(msg, 37);
            if (k == 1) {
                for (m = 0; m < 4; m++)
                    msg[t + 1 + m] = g4[m];
            } else if (k == 2) {
                msg[t + 1] = 'R';
                msg[t + 2] = ' ';
                for (m = 0; m < 4; m++)
                    msg[t + 3 + m] = g4[m];
            } else if (k == 3) {
                msg[t + 1] = 'R';
                msg[t + 2] = 'R';
                msg[t + 3] = 'R';
            } else if (k == 4) {
                msg[t + 1] = 'R';
                msg[t + 2] = 'R';
                msg[t + 3] = '7';
                msg[t + 4] = '3';
            } else {
                msg[t + 1] = '7';
                msg[t + 2] = '3';
            }
            wsjtx_jt77code_pack77(c, msg, &i3, &n3, c77);
            ng15 = 0;
            for (m = 59; m < 74; m++)
                ng15 = ng15 * 2 + (c77[m] == '1');
            if (ng15 == 32373) {
                for (m = 0; m < 15; m++)
                    c77[59 + m] = q65ap_rr73[m];
            }
            wsjtx_q65code_encode(q, c77, tones, NULL, NULL);
            i++;
            p = 0;
            n = 0;
            for (m = 0; m < 85; m++) {
                if (n < 22 && m == q65ap_isync[n]) {
                    n++;
                    continue;
                }
                codewords[i - 1][p++] = tones[m] - 1;
            }
        }
    }
    return i;
}
