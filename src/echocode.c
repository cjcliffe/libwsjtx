/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <string.h>
#include <wsjtx/echocode.h>

/* Message layer ported from WSJT-X lib/gen_echocall.f90
 * and lib/save_echo_params.f90. */

void wsjtx_echocode_gen(const char *callsign,
    int itone[WSJTX_ECHO_NTONES])
{
    size_t len = strlen(callsign);
    size_t i;

    if (len > WSJTX_ECHO_CALL_LEN)
        len = WSJTX_ECHO_CALL_LEN;
    while (len > 0 && callsign[len - 1] == ' ')
        len--;
    for (i = 0; i < WSJTX_ECHO_NTONES; i++)
        itone[i] = 0;
    for (i = 0; i < len; i++) {
        unsigned char m = (unsigned char)callsign[i];

        if (m >= 48 && m <= 57)
            itone[i] = (int)m - 47;
        if (m >= 65 && m <= 90)
            itone[i] = (int)m - 54;
        if (m >= 97 && m <= 122)
            itone[i] = (int)m - 86;
    }
}

void wsjtx_echocode_save(const wsjtx_echoparam_t *p,
    int16_t *id2)
{
    int i;

    memcpy(id2, &p->ndop, 4);
    memcpy(id2 + 2, &p->ndopaudio, 4);
    memcpy(id2 + 4, &p->nfrit, 4);
    memcpy(id2 + 6, &p->f1, 4);
    memcpy(id2 + 8, &p->fspread, 4);
    memcpy(id2 + 10, &p->ndf, 4);
    for (i = 0; i < WSJTX_ECHO_NTONES; i++)
        ((uint8_t *)id2)[24 + i] = (uint8_t)p->itone[i];
}

void wsjtx_echocode_restore(wsjtx_echoparam_t *p,
    const int16_t *id2)
{
    int8_t itone0[WSJTX_ECHO_NTONES];
    int i;

    memcpy(&p->ndop, id2, 4);
    memcpy(&p->ndopaudio, id2 + 2, 4);
    memcpy(&p->nfrit, id2 + 4, 4);
    memcpy(&p->f1, id2 + 6, 4);
    memcpy(&p->fspread, id2 + 8, 4);
    memcpy(&p->ndf, id2 + 10, 4);
    for (i = 0; i < WSJTX_ECHO_NTONES; i++)
        itone0[i] = (int8_t)((const uint8_t *)id2)[24 + i];
    for (i = 0; i < WSJTX_ECHO_NTONES; i++) {
        if (itone0[i] < 0 || itone0[i] > 36) {
            for (i = 0; i < WSJTX_ECHO_NTONES; i++)
                itone0[i] = 0;
            break;
        }
    }
    for (i = 0; i < WSJTX_ECHO_NTONES; i++)
        p->itone[i] = itone0[i];
}
