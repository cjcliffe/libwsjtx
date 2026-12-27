/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <string.h>
#include <wsjtx/jt4code.h>
#include <wsjtx/jt9code.h>

/* Message encoder ported from WSJT-X lib/gen4.f90,
 * encode4.f90, getmet4.f90, and jt4.f90 (npr). */

const int wsjtx_jt4code_npr[207] = {
    0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0,
    0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 0, 0,
    1, 0, 0, 1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0,
    1, 1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 0,
    1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1,
    0, 1, 1, 1, 0, 0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1,
    1, 0, 1, 1, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 0,
    1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 1, 1,
    1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 1, 1, 0, 1,
    1, 1, 1, 0, 1, 0, 1
};

/* Raw metric samples; the table below derives from these. */
static const float jt4_xx0[256] = {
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
    -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f, -9.966f
};

void wsjtx_jt4code_getmet(int mettab[256][2], int *ndelta)
{
    int i;

    *ndelta = (int)roundf(3.4f * 50.0f);
    for (i = 0; i <= 255; i++) {
        float xx = jt4_xx0[i];

        if (i >= 160)
            xx = jt4_xx0[160] - (i - 160) * 6.822f / 65.3f;
        mettab[i][0] = (int)roundf(50.0f * (xx - 0.5f));
        if (i >= 1)
            mettab[256 - i][1] = mettab[i][0];
    }
    mettab[0][1] = mettab[1][1];
}

/* List-directed integer over the four characters past '@':
 * blanks, an optional sign, and digits; anything else is
 * not a number. */
static int jt4_atfreq(const char *s, int *nfreq)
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

void wsjtx_jt4code_encode4(wsjtx_jt65code_t *code,
    const char *message, int *ncode)
{
    char chk[23];
    char cok[4];
    int dgen[12];
    int8_t data0[13];
    int8_t sym[206];
    int8_t scr[206];
    int i, nspecial, itype0;
    float flip;

    memcpy(chk, message, 22);
    chk[22] = '\0';
    wsjtx_jt65code_check(chk, cok, &nspecial, &flip);
    wsjtx_jt65code_pack(code, chk, dgen, &itype0);
    wsjtx_jt9code_entail(dgen, data0);
    wsjtx_jt9code_encode232(data0, 206, sym);
    wsjtx_jt9code_interleave9(sym, 1, scr);
    for (i = 0; i < 206; i++)
        ncode[i] = scr[i];
}

void wsjtx_jt4code_gen4(wsjtx_jt65code_t *code, const char *msg0,
    int ichk, char *msgsent, int *itone, int *itype)
{
    char msg[23];
    int dgen[12];
    int ncode[206];
    int i, i1;

    if (msg0[0] == '@') {
        int nfreq = 1000;

        jt4_atfreq(msg0 + 1, &nfreq);
        for (i = 0; i < 22 && msg0[i] != '\0'; i++)
            msgsent[i] = msg0[i];
        for (; i < 22; i++)
            msgsent[i] = ' ';
        msgsent[22] = '\0';
        itone[0] = nfreq;
        *itype = 0;
        return;
    }
    for (i = 0; i < 22 && msg0[i] != '\0'; i++)
        msg[i] = msg0[i];
    for (; i < 22; i++)
        msg[i] = ' ';
    msg[22] = '\0';
    wsjtx_jt65code_format(msg);
    wsjtx_jt65code_pack(code, msg, dgen, itype);
    wsjtx_jt65code_unpack(code, dgen, msgsent);
    if (ichk != 0)
        return;
    wsjtx_jt4code_encode4(code, msg, ncode);
    i1 = -1;
    for (i = 0; i < 22; i++) {
        if (msg[i] == '-') {
            i1 = i;
            break;
        }
    }
    for (i = 0; i < 206; i++) {
        int sync = wsjtx_jt4code_npr[i + 1];

        if (i1 >= 8 && i1 + 1 < 22 && msg[i1 + 1] >= '0' &&
            msg[i1 + 1] <= '3')
            sync = 1 - sync;
        itone[i] = 2 * ncode[i] + sync;
    }
}
