/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/echoslot.h>
#include <wsjtx/resample.h>

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s [-a navg] [-d ndop] [-r nfrit] "
        "[-f f1] [-w width] [-s fspread] [-x fspread] "
        "[-t txcall] [-e] file.wav\n",
        prog);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    float *samples = NULL;
    int16_t *cap = NULL;
    float *blue = NULL;
    float *red = NULL;
    wsjtx_echoslot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wsjtx_echoreq_t req;
    wav_info_t info;
    const char *txcall = "      ";
    int i, nblocks;
    int rc = 1;

    memset(&req, 0, sizeof(req));
    req.navg = 1;
    req.clear = 1;
    req.f1 = 1500.0f;
    req.width = 4.0f;
    req.fspread_self = 4.0f;
    req.fspread_dx = 4.0f;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-a") == 0 && i + 1 < argc)
            req.navg = atoi(argv[++i]);
        else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc)
            req.ndop = atoi(argv[++i]);
        else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc)
            req.nfrit = atoi(argv[++i]);
        else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc)
            req.f1 = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "-w") == 0 && i + 1 < argc)
            req.width = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            req.fspread_self = (float)atof(argv[++i]);
            req.nauto = 1;
        } else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc)
            req.fspread_dx = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc)
            txcall = argv[++i];
        else if (strcmp(argv[i], "-e") == 0)
            req.echocall = 1;
        else if (argv[i][0] != '-' && path == NULL)
            path = argv[i];
        else {
            usage(argv[0]);
            return 1;
        }
    }
    if (path == NULL) {
        usage(argv[0]);
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "echodecode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "echodecode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout *
            sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "echodecode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples,
            info.samples, rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "echodecode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    cap = (int16_t *)malloc(
        (size_t)WSJTX_ECHOSLOT_N * sizeof(int16_t));
    blue = (float *)malloc(
        (size_t)WSJTX_ECHOSLOT_NZ * sizeof(float));
    red = (float *)malloc(
        (size_t)WSJTX_ECHOSLOT_NZ * sizeof(float));
    slot = wsjtx_echoslot_alloc();
    if (cap == NULL || blue == NULL || red == NULL ||
        slot == NULL) {
        fprintf(stderr, "echodecode: out of memory\n");
        goto done;
    }
    memset(req.txcall, ' ', 6);
    req.txcall[6] = '\0';
    for (i = 0; i < 6 && txcall[i] != '\0'; i++)
        req.txcall[i] = txcall[i];
    nblocks = (info.samples + WSJTX_ECHOSLOT_N - 1) /
        WSJTX_ECHOSLOT_N;
    if (nblocks < 1)
        nblocks = 1;
    for (i = 0; i < nblocks; i++) {
        wsjtx_echores_t res;
        int n, m;

        n = info.samples - i * WSJTX_ECHOSLOT_N;
        if (n > WSJTX_ECHOSLOT_N)
            n = WSJTX_ECHOSLOT_N;
        if (n < 0)
            n = 0;
        for (m = 0; m < n; m++)
            cap[m] = (int16_t)(samples[i * WSJTX_ECHOSLOT_N +
                m] * 32768.0f);
        for (m = n; m < WSJTX_ECHOSLOT_N; m++)
            cap[m] = 0;
        memset(&res, 0, sizeof(res));
        req.clear = i == 0 ? req.clear : 0;
        wsjtx_echoslot_run(slot, cap, &req, &res, blue, red);
        printf("%d %.1f %.1f %+.1f %.1f %.6s\n", res.nqual,
            res.snrdb, res.db_err, res.dfreq, res.width,
            res.rxcall);
    }
    rc = 0;
done:
    free(cap);
    free(blue);
    free(red);
    free(samples);
    wsjtx_echoslot_free(slot);
    wsjtx_resample_free(rs);
    return rc;
}
