/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/jt77code.h>
#include <wsjtx/msk144slot.h>
#include <wsjtx/resample.h>

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s [-n nrxfreq] [-t ntol] [-d ndepth] "
        "[-m mycall] [-h hiscall] [-s] [-w] file.wav\n",
        prog);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    float *samples = NULL;
    int16_t *id2 = NULL;
    wsjtx_jt77code_t *code = NULL;
    wsjtx_msk144slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int nrxfreq = 1500, ntol = 100, ndepth = 2;
    const char *mycall = "";
    const char *hiscall = "";
    int bshmsg = 0, bswl = 0;
    int i, k, nblocks;
    int rc = 1;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0 && i + 1 < argc)
            nrxfreq = atoi(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc)
            ntol = atoi(argv[++i]);
        else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc)
            ndepth = atoi(argv[++i]);
        else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc)
            mycall = argv[++i];
        else if (strcmp(argv[i], "-h") == 0 && i + 1 < argc)
            hiscall = argv[++i];
        else if (strcmp(argv[i], "-s") == 0)
            bshmsg = 1;
        else if (strcmp(argv[i], "-w") == 0)
            bswl = 1;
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
        fprintf(stderr, "msk144decode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "msk144decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout *
            sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "msk144decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples,
            info.samples, rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "msk144decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    id2 = (int16_t *)malloc((size_t)info.samples *
        sizeof(int16_t));
    slot = wsjtx_msk144slot_alloc();
    code = wsjtx_jt77code_alloc();
    if ((info.samples > 0 && id2 == NULL) || slot == NULL ||
        code == NULL) {
        fprintf(stderr, "msk144decode: out of memory\n");
        goto done;
    }
    for (i = 0; i < info.samples; i++)
        id2[i] = (int16_t)(samples[i] * 32768.0f);
    nblocks = (info.samples - WSJTX_MSK144SLOT_NZ) / 3584 + 1;
    if (nblocks < 0)
        nblocks = 0;
    for (k = 0; k < nblocks; k++) {
        float tsec = (float)(k * 3584) / 12000.0f;
        char line[WSJTX_MSK144SLOT_LINE_LEN];

        wsjtx_msk144slot_decode(slot, code, id2 + k * 3584, 0,
            tsec, ntol, nrxfreq, ndepth, mycall, hiscall,
            bshmsg, 0, bswl, line);
        if (line[0] != '\0')
            printf("%s\n", line);
    }
    rc = 0;
done:
    free(id2);
    free(samples);
    wsjtx_msk144slot_free(slot);
    wsjtx_jt77code_free(code);
    wsjtx_resample_free(rs);
    return rc;
}
