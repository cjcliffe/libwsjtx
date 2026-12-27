/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jttyfec.h>
#include "jttyfec_vectors.inc"

static int fails = 0;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        fails++;
    }
}

int main(void)
{
    wsjtx_jttyfec_t *fec;
    size_t v, n;
    char label[64];

    fec = wsjtx_jttyfec_alloc();
    if (fec == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(jttyenc_cases) / sizeof(jttyenc_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttyenc_case *t = &jttyenc_cases[v];
        int payload[WSJTX_JTTY_PAYLOAD_BITS];
        int tones[WSJTX_JTTY_INFO_BITS];
        int bits[2 * WSJTX_JTTY_INFO_BITS];
        int i, ok;

        for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
            payload[i] = t->payload[i] - '0';
        wsjtx_jttyfec_encode(payload, tones, bits);
        snprintf(label, sizeof(label), "e%u tones",
            (unsigned)v);
        ok = 1;
        for (i = 0; i < WSJTX_JTTY_INFO_BITS; i++)
            ok = ok && tones[i] == t->tones[i];
        check(label, ok);
        snprintf(label, sizeof(label), "e%u bits",
            (unsigned)v);
        ok = 1;
        for (i = 0; i < 2 * WSJTX_JTTY_INFO_BITS; i++)
            ok = ok && bits[i] == t->bits[i];
        check(label, ok);
    }
    n = sizeof(jttydec_cases) / sizeof(jttydec_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttydec_case *t = &jttydec_cases[v];
        wsjtx_complex_f corr[WSJTX_JTTY_INFO_BITS][4];
        wsjtx_complex_f half[WSJTX_JTTY_INFO_BITS][4];
        wsjtx_jttyfecres_t res;
        int payload[WSJTX_JTTY_PAYLOAD_BITS];
        int ok, i, k;

        for (k = 0; k < WSJTX_JTTY_INFO_BITS; k++) {
            for (i = 0; i < 4; i++) {
                corr[k][i].re = t->corr[k][i][0];
                corr[k][i].im = t->corr[k][i][1];
                half[k][i].re = t->half[k][i][0];
                half[k][i].im = t->half[k][i][1];
            }
        }
        ok = wsjtx_jttyfec_decode(fec, corr, half, payload,
            &res);
        snprintf(label, sizeof(label), "d%u ok",
            (unsigned)v);
        check(label, ok == t->success);
        snprintf(label, sizeof(label), "d%u payload",
            (unsigned)v);
        {
            int good = 1;

            for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
                good = good &&
                    payload[i] == t->payload[i] - '0';
            check(label, good);
        }
        snprintf(label, sizeof(label), "d%u res",
            (unsigned)v);
        check(label, res.accepted_rank == t->rank &&
            res.exported_count == t->cand &&
            res.circular_count == t->pool &&
            res.block_length == t->blocklen &&
            res.evals == t->evals &&
            res.used_half == t->halfused &&
            res.accepted_identity == t->identity);
        snprintf(label, sizeof(label), "d%u metric",
            (unsigned)v);
        {
            double d = res.accepted_metric - t->metric;
            double m = t->metric < 0.0 ? -t->metric :
                t->metric;

            if (d < 0.0)
                d = -d;
            check(label, m == 0.0 ? d == 0.0 :
                d <= 1e-8 * m);
        }
    }
    wsjtx_jttyfec_free(fec);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
