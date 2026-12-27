/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/mod.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/ft8code.h>
#include <wsjtx/ft4code.h>
#include <wsjtx/fst4code.h>
#include "mod_vectors.inc"

/* Waveform tolerances. GCC measures bit-exact
 * against the oracle and MSVC within 4.1e-9; the
 * slack is libm headroom. */
#define MOD_SAMP_TOL 1e-6f
#define MOD_STAT_TOL 1e-6f
#define MOD_PULSE_TOL 1e-6f

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

static int closef(float a, float b, float tol)
{
    float d = a - b;

    if (d < 0.0f)
        d = -d;
    return d <= tol;
}

static int encode_tones(wsjtx_jt77code_t *jc,
    wsjtx_ft8code_t *c8, wsjtx_ft4code_t *c4,
    wsjtx_fst4code_t *f4, const struct mod_case *t,
    int *tones)
{
    static const int fskpat[8] =
        { 0, 1, 2, 3, 2, 1, 0, 3 };
    char c77[77];
    int i3, n3;
    int i;

    if (t->mode == 3 || t->mode == 4) {
        for (i = 0; i < t->nsym; i++)
            tones[i] = fskpat[i];
        return 0;
    }
    wsjtx_jt77code_pack77(jc, t->msg, &i3, &n3, c77);
    if (t->mode == 0) {
        int codeword[174];

        wsjtx_ft8code_encode(c8, c77, tones, codeword);
    } else if (t->mode == 1) {
        int codeword[174];

        wsjtx_ft4code_encode(c4, c77, tones, codeword);
    } else if (t->mode == 2) {
        int codeword[240];
        int8_t msgbits[101];
        int iwspr = 0;

        wsjtx_fst4code_encode(f4, c77, i3, n3, tones,
            codeword, msgbits, &iwspr);
    } else {
        return -1;
    }
    return 0;
}

int main(void)
{
    wsjtx_mod_t *m = wsjtx_mod_alloc();
    wsjtx_jt77code_t *jc = wsjtx_jt77code_alloc();
    wsjtx_ft8code_t *c8 = wsjtx_ft8code_alloc();
    wsjtx_ft4code_t *c4 = wsjtx_ft4code_alloc();
    wsjtx_fst4code_t *f4 = wsjtx_fst4code_alloc();
    size_t v, n;
    char label[64];
    int tones[160];

    if (m == NULL || jc == NULL || c8 == NULL ||
        c4 == NULL || f4 == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(mod_cases) / sizeof(mod_cases[0]);
    for (v = 0; v < n; v++) {
        const struct mod_case *t = &mod_cases[v];
        float *buf;
        double se = 0.0;
        float peak = 0.0f;
        int count;
        int i, ok;

        if (encode_tones(jc, c8, c4, f4, t, tones) != 0) {
            snprintf(label, sizeof(label), "%s encode",
                t->name);
            check(label, 0);
            continue;
        }
        count = t->cmplx ? 2 * t->n : t->n;
        buf = malloc((size_t)count * sizeof(float));
        if (buf == NULL) {
            printf("FAIL alloc\n");
            return 1;
        }
        if (t->mode == 0) {
            wsjtx_mod_ft8wave(m, tones, t->nsym, t->nsps,
                t->fsample, t->f0,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf, t->n);
        } else if (t->mode == 1) {
            wsjtx_mod_ft4wave(m, tones, t->nsym, t->nsps,
                t->fsample, t->f0,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf);
        } else if (t->mode == 2) {
            wsjtx_mod_fst4wave(m, tones, t->nsym,
                t->nsps, t->fsample, t->hmod, t->f0,
                t->shape,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf);
        } else if (t->mode == 3) {
            wsjtx_mod_fsk(tones, t->nsym, t->nsps,
                12000.0, t->spacing, (double)t->f0,
                t->cmplx ? (wsjtx_complex_f *)buf : NULL,
                t->cmplx ? NULL : buf);
        } else {
            wsjtx_mod_fsk_tx(tones, t->nsym, t->nsps,
                12000.0, t->spacing, (double)t->f0,
                (wsjtx_complex_f *)buf);
        }
        if (t->cmplx) {
            for (i = 0; i < t->n; i++) {
                double mag = sqrt((double)buf[2 * i] *
                    (double)buf[2 * i] +
                    (double)buf[2 * i + 1] *
                    (double)buf[2 * i + 1]);

                se += mag * mag;
                if (mag > peak)
                    peak = (float)mag;
            }
        } else {
            for (i = 0; i < t->n; i++) {
                float a = buf[i] < 0.0f ? -buf[i] :
                    buf[i];

                se += (double)buf[i] * (double)buf[i];
                if (a > peak)
                    peak = a;
            }
        }
        snprintf(label, sizeof(label), "%s rms", t->name);
        check(label, closef((float)sqrt(se / (double)t->n),
            t->rms, MOD_STAT_TOL));
        snprintf(label, sizeof(label), "%s peak",
            t->name);
        check(label, closef(peak, t->peak, MOD_STAT_TOL));
        ok = 1;
        {
            float worst = 0.0f;

            for (i = 0; i < 8; i++) {
                float dh = buf[i] - t->head[i];
                float dtl = buf[count - 8 + i] -
                    t->tail[i];

                if (dh < 0.0f)
                    dh = -dh;
                if (dtl < 0.0f)
                    dtl = -dtl;
                if (dh > worst)
                    worst = dh;
                if (dtl > worst)
                    worst = dtl;
                if (!closef(buf[i], t->head[i],
                    MOD_SAMP_TOL))
                    ok = 0;
                if (!closef(buf[count - 8 + i],
                    t->tail[i], MOD_SAMP_TOL))
                    ok = 0;
            }
            snprintf(label, sizeof(label), "%s ends",
                t->name);
            if (!ok) {
                printf("  %s worst end diff %.3g\n",
                    t->name, worst);
            }
        }
        check(label, ok);
        free(buf);
    }
    n = sizeof(mod_pulses) / sizeof(mod_pulses[0]);
    for (v = 0; v < n; v++) {
        float got = wsjtx_mod_gfsk_pulse(mod_pulses[v].bt,
            mod_pulses[v].t);

        snprintf(label, sizeof(label), "pulse %d",
            (int)v);
        check(label, closef(got, mod_pulses[v].v,
            MOD_PULSE_TOL));
    }
    wsjtx_mod_free(m);
    wsjtx_jt77code_free(jc);
    wsjtx_ft8code_free(c8);
    wsjtx_ft4code_free(c4);
    wsjtx_fst4code_free(f4);
    if (fails != 0)
        return 1;
    printf("mod: all ok\n");
    return 0;
}
