/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/js8code.h>
#include <wsjtx/js8slot.h>
#include <wsjtx/js8tx.h>
#include "js8tx_vectors.inc"

#define LOOP_FREQ 1500.0
#define LOOP_NCASE 7

static const int loop_idx[LOOP_NCASE] = { 0, 3, 5, 26, 27,
    28, 29 };

/* Transmit start delays in seconds per submode. */
static float loop_astart(int submode)
{
    switch (submode) {
    case 0:
        return 0.5f;
    case 1:
        return 0.2f;
    case 2:
        return 0.1f;
    case 4:
        return 0.5f;
    default:
        return 0.1f;
    }
}

typedef struct {
    int ndec;
    int nsnr[8];
    float xdt[8], f1[8];
    char msg[8][38];
} cap_t;

static void loop_cb(void *ctx, int nsnr, float xdt,
    float f1, const char msg[38], int nap, float qual)
{
    cap_t *c = (cap_t *)ctx;

    (void)nap;
    (void)qual;
    if (c->ndec >= 8)
        return;
    c->nsnr[c->ndec] = nsnr;
    c->xdt[c->ndec] = xdt;
    c->f1[c->ndec] = f1;
    memcpy(c->msg[c->ndec], msg, 38);
    c->ndec++;
}

static int fails = 0;

static void one_case(int t)
{
    const js8tx_tone_t *v = &js8tx_tone_vec[loop_idx[t]];
    wsjtx_js8slot_t *slot = wsjtx_js8slot_alloc();
    wsjtx_js8sub_t sub;
    wsjtx_js8slot_opts_t opts;
    int tones[79];
    int16_t *wave48 = NULL, *iwave = NULL;
    int n48, nmax, off, i;
    cap_t got;

    if (!slot) {
        printf("FAIL loop-%d alloc\n", t);
        fails++;
        return;
    }
    if (wsjtx_js8tx_encode(v->frame, v->i3, v->submode,
        tones) != 0) {
        printf("FAIL loop-%d encode\n", t);
        fails++;
        wsjtx_js8slot_free(slot);
        return;
    }
    if (!wsjtx_js8_submode(v->submode, &sub)) {
        printf("FAIL loop-%d submode\n", t);
        fails++;
        wsjtx_js8slot_free(slot);
        return;
    }
    n48 = wsjtx_js8tx_nsamples(v->submode);
    wave48 = (int16_t *)malloc((size_t)n48 * sizeof(*wave48));
    if (!wave48) {
        printf("FAIL loop-%d alloc48\n", t);
        fails++;
        wsjtx_js8slot_free(slot);
        return;
    }
    if (wsjtx_js8tx_modulate(v->submode, tones, LOOP_FREQ,
        wave48, (size_t)n48) != 0) {
        printf("FAIL loop-%d modulate\n", t);
        fails++;
        goto done;
    }
    if (!wsjtx_js8slot_setup(slot, v->submode)) {
        printf("FAIL loop-%d setup\n", t);
        fails++;
        goto done;
    }
    nmax = wsjtx_js8slot_nmax(slot);
    iwave = (int16_t *)malloc((size_t)nmax * sizeof(*iwave));
    if (!iwave) {
        printf("FAIL loop-%d alloc12\n", t);
        fails++;
        goto done;
    }
    memset(iwave, 0, (size_t)nmax * sizeof(*iwave));
    off = (int)(loop_astart(v->submode) * 12000.0f);
    if (off + n48 / 4 > nmax) {
        printf("FAIL loop-%d fit %d+%d > %d\n", t, off,
            n48 / 4, nmax);
        fails++;
        goto done;
    }
    for (i = 0; i < n48 / 4; i++)
        iwave[off + i] = wave48[i * 4];
    opts.nsubmode = v->submode;
    opts.nfqso = 1500;
    opts.ndepth = 3;
    opts.nfa = 200;
    opts.nfb = 3000;
    opts.nagain = 0;
    opts.napwid = 500;
    got.ndec = 0;
    if (wsjtx_js8slot_decode(slot, iwave, &opts, loop_cb,
        NULL, &got) != 0) {
        printf("FAIL loop-%d decode rc\n", t);
        fails++;
        goto done;
    }
    {
        int found = 0;

        for (i = 0; i < got.ndec; i++) {
            if (memcmp(got.msg[i], v->frame, 12) == 0 &&
                got.msg[i][21] == (char)('0' + v->i3)) {
                float dx = got.xdt[i] < 0.0f ?
                    -got.xdt[i] : got.xdt[i];
                float df = got.f1[i] - 1500.0f;

                if (df < 0.0f)
                    df = -df;
                if (dx > 0.05f ||
                    df > 12000.0f / (float)sub.nsps) {
                    printf("FAIL loop-%d pos %g/%g\n", t,
                        got.xdt[i], got.f1[i]);
                    fails++;
                }
                found = 1;
            }
        }
        if (!found) {
            printf("FAIL loop-%d nomatch ndec=%d\n", t,
                got.ndec);
            for (i = 0; i < got.ndec; i++)
                printf("  got %.37s @ %g/%g\n",
                    got.msg[i], got.xdt[i], got.f1[i]);
            fails++;
        }
    }
done:
    free(wave48);
    free(iwave);
    wsjtx_js8slot_free(slot);
}

int main(void)
{
    int t;

    for (t = 0; t < LOOP_NCASE; t++)
        one_case(t);
    if (fails == 0)
        printf("js8loop: all ok\n");
    return fails != 0;
}
