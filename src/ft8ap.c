/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include <wsjtx/ft8ap.h>

static int ft8ap_trim_len(const char *s, int n)
{
    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

void wsjtx_ft8ap_encode(wsjtx_jt77code_t *jc, const char mycall12[12],
    const char hiscall12[12], int ncontest, int apsym[58],
    int aph10[10])
{
    char h12[12], hc13[13], msg[38], msgchk[37], c77[77];
    int i, i3, n3, n10, n12, n22, nohiscall, ok, p, std;

    for (i = 0; i < 58; i++)
        apsym[i] = 0;
    apsym[0] = 99;
    apsym[29] = 99;
    for (i = 0; i < 10; i++)
        aph10[i] = 0;
    aph10[0] = 99;
    if (ft8ap_trim_len(mycall12, 12) < 3)
        return;
    nohiscall = ft8ap_trim_len(hiscall12, 12) < 3;
    memcpy(h12, hiscall12, 12);
    n10 = 0;
    n12 = 0;
    n22 = 0;
    if (!nohiscall) {
        memcpy(hc13, h12, 12);
        hc13[12] = ' ';
        wsjtx_jt77code_save_hash_call(jc, hc13, &n10, &n12, &n22);
        n10 &= 0x3FF;
        for (i = 0; i < 10; i++)
            aph10[i] = (n10 & (1 << (9 - i))) != 0 ? 1 : -1;
    } else {
        memset(h12, ' ', 12);
        memcpy(h12, "KA1ABC", 6);
    }
    memset(msg, ' ', 37);
    msg[37] = '\0';
    p = 0;
    std = wsjtx_jt77code_is_standard_call(mycall12);
    if (!std)
        msg[p++] = '<';
    i = ft8ap_trim_len(mycall12, 12);
    memcpy(msg + p, mycall12, (size_t)i);
    p += i;
    if (!std)
        msg[p++] = '>';
    msg[p++] = ' ';
    i = ft8ap_trim_len(h12, 12);
    memcpy(msg + p, h12, (size_t)i);
    p += i;
    memcpy(msg + p, " RRR", 4);
    i3 = 0;
    n3 = 0;
    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    ok = wsjtx_jt77code_unpack77(jc, c77, 1, msgchk);
    if (ncontest == 7 && (i3 != 1 || !ok))
        return;
    if (ncontest <= 5 &&
        (i3 != 1 || memcmp(msg, msgchk, 37) != 0 || !ok))
        return;
    for (i = 0; i < 58; i++)
        apsym[i] = c77[i] == '1' ? 1 : -1;
    if (nohiscall) {
        apsym[29] = 99;
        aph10[0] = 99;
    }
}
