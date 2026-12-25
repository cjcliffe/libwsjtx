/* Copyright (c) Charles J. Cliffe
 * SPDX-License-Identifier: GPL-2.0+ */
#include <string.h>
#include <wsjtx/ft4ap.h>

static const int ft4_rvec[77] = {
    0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0,
    1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0,
    1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 1, 1, 0, 0, 1, 0, 1, 0, 1,
    0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1
};

static int ft4ap_trim_len(const char *s, int n)
{
    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

void wsjtx_ft4ap_encode(wsjtx_jt77code_t *jc, wsjtx_ft4code_t *fc,
    const char mycall12[12], const char hiscall12[12],
    int apbits[174], int apmy_ru[28], int aphis_fd[28])
{
    char h12[12], msg[38], msgchk[37], c77[77];
    int message77[77], cw[174], tones[103];
    int i, i3, n3, nohiscall, ok, p;

    for (i = 0; i < 174; i++)
        apbits[i] = 0;
    apbits[0] = 99;
    apbits[29] = 99;
    for (i = 0; i < 28; i++) {
        apmy_ru[i] = 0;
        aphis_fd[i] = 0;
    }
    if (ft4ap_trim_len(mycall12, 12) < 3)
        return;
    nohiscall = ft4ap_trim_len(hiscall12, 12) < 3;
    if (nohiscall)
        memcpy(h12, mycall12, 12);
    else
        memcpy(h12, hiscall12, 12);
    memset(msg, ' ', 37);
    msg[37] = '\0';
    p = 0;
    i = ft4ap_trim_len(mycall12, 12);
    memcpy(msg + p, mycall12, (size_t)i);
    p += i;
    msg[p++] = ' ';
    i = ft4ap_trim_len(h12, 12);
    memcpy(msg + p, h12, (size_t)i);
    p += i;
    memcpy(msg + p, " RR73", 5);
    i3 = -1;
    n3 = -1;
    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    ok = wsjtx_jt77code_unpack77(jc, c77, 1, msgchk);
    if (i3 != 1 || memcmp(msg, msgchk, 37) != 0 || !ok)
        return;
    for (i = 0; i < 77; i++)
        message77[i] = c77[i] == '1';
    for (i = 0; i < 28; i++) {
        apmy_ru[i] =
            2 * ((message77[i] + ft4_rvec[i + 1]) & 1) - 1;
        aphis_fd[i] =
            2 * ((message77[29 + i] + ft4_rvec[28 + i]) & 1) - 1;
    }
    wsjtx_ft4code_encode(fc, c77, tones, cw);
    for (i = 0; i < 174; i++)
        apbits[i] = 2 * cw[i] - 1;
    if (nohiscall)
        apbits[29] = 99;
}
