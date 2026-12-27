/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jttycode.h>
#include <wsjtx/jttydemod.h>
#include <wsjtx/jttydecode.h>
#include <wsjtx/jttyfec.h>

/* Candidate decode tail ported from WSJT-X
 * lib/jtty/jtty_mdecode.f90 decode_and_merge:
 * payload mixing, symbol correlation, TBCC
 * decode, unpack, and the re-encoded SNR.
 * Alias and dupe checks with subtraction and
 * message assembly belong to the slot. */

struct wsjtx_jttydecode {
    int nss;
    int nchunk6;
    float dt;
    float baud;
    wsjtx_complex_f *c1;
    wsjtx_jttydemod_t *demod;
    wsjtx_jttyfec_t *fec;
};

static int jtty_nint(float x)
{
    return x >= 0.0f ? (int)(x + 0.5f) : (int)(x - 0.5f);
}

static float jtty_db(float x)
{
    if (x > 1.259e-10f)
        return 10.0f * log10f(x);
    return -99.0f;
}

wsjtx_jttydecode_t *wsjtx_jttydecode_alloc(int nss,
    int nchunk6)
{
    wsjtx_jttydecode_t *d;

    if (nss <= 0 || nss % 2 != 0 || nchunk6 <= 0)
        return NULL;
    d = calloc(1, sizeof(*d));
    if (d == NULL)
        return NULL;
    d->nss = nss;
    d->nchunk6 = nchunk6;
    d->dt = 1.0f / 6000.0f;
    d->baud = 6000.0f / (float)nss;
    d->c1 = malloc(sizeof(*d->c1) * (size_t)nchunk6);
    d->demod = wsjtx_jttydemod_alloc(nss);
    d->fec = wsjtx_jttyfec_alloc();
    if (d->c1 == NULL || d->demod == NULL || d->fec == NULL) {
        wsjtx_jttydecode_free(d);
        return NULL;
    }
    return d;
}

void wsjtx_jttydecode_free(wsjtx_jttydecode_t *d)
{
    if (d == NULL)
        return;
    wsjtx_jttydemod_free(d->demod);
    wsjtx_jttyfec_free(d->fec);
    free(d->c1);
    free(d);
}

int wsjtx_jttydecode_decode(wsjtx_jttydecode_t *d,
    wsjtx_jttycode_t *code, const wsjtx_complex_f *c0,
    float f1, float xdt, int nsync, float pt, float pa,
    float gate_snrdb, wsjtx_jttyframe_t *frame)
{
    int payload_start;
    wsjtx_complex_f zsym[WSJTX_JTTY_INFO_BITS][4];
    wsjtx_complex_f zhalf[WSJTX_JTTY_INFO_BITS][4];
    int payload[WSJTX_JTTY_PAYLOAD_BITS];
    wsjtx_jttyfecres_t res;
    float pow[4][WSJTX_JTTY_INFO_BITS];
    int irxchan[WSJTX_JTTY_INFO_BITS];
    int ok;
    int j;
    int tone;

    memset(frame, 0, sizeof(*frame));
    frame->snrdb = gate_snrdb;
    payload_start = jtty_nint(xdt / d->dt) +
        13 * d->nss;
    if (payload_start < 0)
        return 0;
    if (payload_start < d->nchunk6) {
        int available = WSJTX_JTTY_INFO_BITS;
        int room = (d->nchunk6 - payload_start) / d->nss;
        int last;
        float step_re;
        float step_im;
        float osc_re = 1.0f;
        float osc_im = 0.0f;
        int i;

        if (room < available)
            available = room;
        last = payload_start + available * d->nss;
        {
            float phase = -f1 * 6.283185307f / 6000.0f;

            step_re = cosf(phase);
            step_im = sinf(phase);
        }
        for (i = 0; i < payload_start; i++) {
            float nre = osc_re * step_re - osc_im * step_im;
            float nim = osc_re * step_im + osc_im * step_re;

            osc_re = nre;
            osc_im = nim;
        }
        for (i = payload_start; i < last; i++) {
            float nre = osc_re * step_re - osc_im * step_im;
            float nim = osc_re * step_im + osc_im * step_re;

            osc_re = nre;
            osc_im = nim;
            d->c1[i].re =
                osc_re * c0[i].re - osc_im * c0[i].im;
            d->c1[i].im =
                osc_re * c0[i].im + osc_im * c0[i].re;
        }
    }
    wsjtx_jttydemod_correlate(d->demod, d->c1, d->nchunk6,
        payload_start, &zsym[0][0], &zhalf[0][0],
        WSJTX_JTTY_INFO_BITS);
    ok = wsjtx_jttyfec_decode(d->fec, zsym, zhalf, payload,
        &res);
    for (j = 0; j < WSJTX_JTTY_INFO_BITS; j++) {
        for (tone = 0; tone < 4; tone++)
            pow[tone][j] = zsym[j][tone].re *
                zsym[j][tone].re +
                zsym[j][tone].im * zsym[j][tone].im;
        irxchan[j] = 0;
        for (tone = 1; tone < 4; tone++) {
            if (pow[tone][j] > pow[irxchan[j]][j])
                irxchan[j] = tone;
        }
    }
    if (!ok)
        return 0;
    {
        char frames[WSJTX_JTTY_MAX_FRAMES]
            [WSJTX_JTTY_FRAME_BITS + 1];
        char msg[WSJTX_JTTY_MSG_LEN + 1];
        int trailing;
        int is_last;
        int valid;
        int unpacked;
        int i;

        for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
            frames[0][i] = payload[i] ? '1' : '0';
        frames[0][WSJTX_JTTY_FRAME_BITS] = '\0';
        msg[0] = '\0';
        unpacked = wsjtx_jttycode_unpack(code, frames,
            1, msg, &trailing, &is_last, &valid);
        if (!unpacked || !valid)
            return 0;
        snprintf(frame->decoded, sizeof(frame->decoded), "%s",
            msg);
        frame->trailing_sep = trailing;
        frame->is_last_frame = is_last;
    }
    wsjtx_jttyfec_encode(payload, frame->tones, NULL);
    frame->nsymerrs = 13 - nsync;
    for (j = 0; j < WSJTX_JTTY_INFO_BITS; j++) {
        int want = frame->tones[j];

        if (want != irxchan[j])
            frame->nsymerrs++;
        pt += pow[want][j];
        for (tone = 0; tone < 4; tone++)
            pa += pow[tone][j];
        frame->rx[j] = irxchan[j];
    }
    {
        float pn = (pa - pt) / 3.0f;

        if (pn > 0.0f) {
            float snr = jtty_db((pt - pn) / pn) -
                jtty_db(2500.0f / d->baud);

            frame->snrdb = snr > -17.0f ? snr : -17.0f;
        }
    }
    for (j = 0; j < WSJTX_JTTY_PAYLOAD_BITS; j++)
        frame->payload[j] = payload[j];
    return 1;
}
