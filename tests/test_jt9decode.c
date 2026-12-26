/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt65code.h>
#include <wsjtx/jt9code.h>
#include <wsjtx/jt9decode.h>
#include <wsjtx/jt9demod.h>
#include "synth.h"
#include "jt9decode_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int16_t pcm[WSJTX_SYNTH_N];

static void decode_case(const char *name,
    const jt9decode_vec_t *v)
{
    static const int limits[2] = { 5000, 30000 };
    wsjtx_jt65code_t *code = wsjtx_jt65code_alloc();
    wsjtx_jt9demod_t *dem = wsjtx_jt9demod_alloc();
    wsjtx_jt9decode_t *dec = wsjtx_jt9decode_alloc();
    char msgsent[23];
    int itone[85], itone2[85], itype, k, newdat;
    char label[64];

    wsjtx_jt9code_gen9(code, v->msg, 0, msgsent, itone, &itype);
    if (v->msg2 == NULL) {
        wsjtx_synth_jt9(itone, v->f0, v->snr, v->xdt, 0.0f,
            v->seed, pcm);
    } else {
        wsjtx_jt9code_gen9(code, v->msg2, 0, msgsent, itone2,
            &itype);
        wsjtx_synth_jt9mix(itone, v->f0, v->snr, itone2,
            v->f02, v->snr2, v->seed, pcm);
    }
    newdat = 1;
    for (k = 0; k < 2; k++) {
        float syncpk, snrdb, xdt, freq, drift, a3, schk;
        int8_t sym[206];
        char msg[23];
        int nlim, rc, t;

        rc = wsjtx_jt9demod_softsym(dem, pcm,
            WSJTX_SYNTH_N / 8, 864, &newdat, v->row[k].fpk,
            &syncpk, &snrdb, &xdt, &freq, &drift, &a3, &schk,
            sym);
        snprintf(label, sizeof(label), "%s row%d demod", name,
            k);
        check(label, rc == 0);
        for (t = 0; t < 2; t++) {
            wsjtx_jt9decode_jt9fano(dec, code, sym, limits[t],
                &nlim, msg);
            snprintf(label, sizeof(label), "%s row%d lim%d "
                "nlim", name, k, limits[t]);
            check(label, nlim == v->row[k].nlim[t]);
            snprintf(label, sizeof(label), "%s row%d lim%d "
                "msg", name, k, limits[t]);
            check(label,
                memcmp(msg, v->row[k].msg[t], 22) == 0 &&
                msg[22] == '\0');
        }
    }
    wsjtx_jt9decode_free(dec);
    wsjtx_jt9demod_free(dem);
    wsjtx_jt65code_free(code);
}

int main(void)
{
    wsjtx_jt9decode_t *d = wsjtx_jt9decode_alloc();
    int8_t sym[206], dat[13];
    int ncycles, metric, ierr, i;

    decode_case("strong", &jt9decode_v_strong);
    decode_case("weak", &jt9decode_v_weak);
    decode_case("noisy", &jt9decode_v_noisy);
    decode_case("xdt", &jt9decode_v_xdt);
    decode_case("dual", &jt9decode_v_dual);
    for (i = 0; i < 206; i++)
        sym[i] = 0;
    wsjtx_jt9decode_fano232(d, sym, 0, 5000, dat, &ncycles,
        &metric, &ierr);
    check("fano nbits low", ierr == -1 && ncycles == 0 &&
        metric == 0);
    wsjtx_jt9decode_fano232(d, sym, 104, 5000, dat, &ncycles,
        &metric, &ierr);
    check("fano nbits high", ierr == -1 && ncycles == 0 &&
        metric == 0);
    wsjtx_jt9decode_free(d);
    if (fails == 0)
        printf("jt9decode: all ok\n");
    return fails ? 1 : 0;
}
