/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include <wsjtx/fst4ap.h>
#include <wsjtx/fst4code.h>

static const int fst4ap_nappasses[6] = { 2, 2, 2, 2, 2, 3 };

static const int fst4ap_naptypes[6][4] = {
    { 1, 2, 0, 0 },
    { 2, 3, 0, 0 },
    { 2, 3, 0, 0 },
    { 3, 6, 0, 0 },
    { 3, 6, 0, 0 },
    { 3, 1, 2, 0 },
};

static const int fst4ap_mcq[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0
};

static const int fst4ap_mrrr[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0,
    0, 0, 1
};

static const int fst4ap_m73[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0,
    0, 0, 1
};

static const int fst4ap_mrr73[19] = {
    0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 1,
    0, 0, 1
};

static int fst4ap_trim_len(const char *s, int n)
{
    while (n > 0 && s[n - 1] == ' ')
        n--;
    return n;
}

static void fst4ap_blank_nul(char *s, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        if (s[i] == '\0')
            break;
    }
    for (; i < n; i++)
        s[i] = ' ';
}

void wsjtx_fst4ap_encode(wsjtx_jt77code_t *jc,
    const char mycall12[12], const char hiscall12[12],
    int apbits[WSJTX_FST4AP_NAP])
{
    char my[13], hi[13], h0[13], msg[38], chk[37], c77[77];
    int bits[77];
    int i, i3, n3, ml, hl, h0l, nohi, ok;

    for (i = 0; i < 77; i++)
        apbits[i] = 0;
    apbits[0] = 99;
    apbits[29] = 99;
    memcpy(my, mycall12, 12);
    memcpy(hi, hiscall12, 12);
    fst4ap_blank_nul(my, 12);
    fst4ap_blank_nul(hi, 12);
    ml = fst4ap_trim_len(my, 12);
    hl = fst4ap_trim_len(hi, 12);
    my[ml] = '\0';
    hi[hl] = '\0';
    wsjtx_jt77code_set_mycall(jc, my);
    wsjtx_jt77code_set_dxcall(jc, hi);
    if (ml < 3)
        return;
    memcpy(h0, hi, (size_t)hl + 1);
    h0l = hl;
    nohi = 0;
    if (h0l < 3) {
        memcpy(h0, my, (size_t)ml + 1);
        h0l = ml;
        nohi = 1;
    }
    memset(msg, ' ', 37);
    msg[37] = '\0';
    memcpy(msg, my, (size_t)ml);
    msg[ml] = ' ';
    memcpy(msg + ml + 1, h0, (size_t)h0l);
    memcpy(msg + ml + 1 + h0l, " RR73", 5);
    i3 = -1;
    n3 = -1;
    wsjtx_jt77code_pack77(jc, msg, &i3, &n3, c77);
    ok = wsjtx_jt77code_unpack77(jc, c77, 1, chk);
    if (i3 != 1 || memcmp(msg, chk, 37) != 0 || !ok)
        return;
    for (i = 0; i < 77; i++)
        bits[i] = (c77[i] == '1') ? 1 : 0;
    wsjtx_fst4code_whiten(bits, 0, 77, apbits);
    if (nohi)
        apbits[29] = 99;
}

int wsjtx_fst4ap_npasses(int nqso)
{
    if (nqso < 0 || nqso > 5)
        return 0;
    return fst4ap_nappasses[nqso];
}

int wsjtx_fst4ap_iaptype(int nqso, int ipass,
    int lapcqonly)
{
    if (lapcqonly)
        return 1;
    if (nqso < 0 || nqso > 5 || ipass < 1 || ipass > 4)
        return 0;
    return fst4ap_naptypes[nqso][ipass - 1];
}

int wsjtx_fst4ap_apply(const int apbits[WSJTX_FST4AP_NAP],
    int iaptype, float apmag, float llr[240],
    int8_t apmask[240])
{
    int pm[29];
    const int *tail;
    int i, n;

    if (iaptype == 0) {
        for (i = 0; i < 240; i++)
            apmask[i] = 0;
        return 1;
    }
    if (iaptype < 0 || iaptype > 6)
        return 0;
    if (iaptype >= 2 && apbits[0] > 1)
        return 0;
    if (iaptype >= 3 && apbits[29] > 1)
        return 0;
    for (i = 0; i < 240; i++)
        apmask[i] = 0;
    if (iaptype == 1) {
        wsjtx_fst4code_whiten(fst4ap_mcq, 0, 29, pm);
        for (i = 0; i < 29; i++) {
            apmask[i] = 1;
            llr[i] = apmag * (float)pm[i];
        }
        return 1;
    }
    n = (iaptype == 2) ? 29 : 58;
    for (i = 0; i < n; i++) {
        apmask[i] = 1;
        llr[i] = apmag * (float)apbits[i];
    }
    if (iaptype >= 4) {
        if (iaptype == 4)
            tail = fst4ap_mrrr;
        else if (iaptype == 5)
            tail = fst4ap_m73;
        else
            tail = fst4ap_mrr73;
        wsjtx_fst4code_whiten(tail, 58, 19, pm);
        for (i = 0; i < 19; i++) {
            apmask[58 + i] = 1;
            llr[58 + i] = apmag * (float)pm[i];
        }
    }
    return 1;
}
