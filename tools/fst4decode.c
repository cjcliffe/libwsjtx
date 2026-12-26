/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/fst4slot.h>
#include <wsjtx/resample.h>
#include "wav.h"

static void print_cb(void *ctx, int nutc, float sync, int nsnr,
    float xdt, float f1, const char msg[38], int nap,
    float qual, int ntrperiod, float fmid, float w50)
{
    (void)ctx;
    (void)nutc;
    (void)fmid;
    (void)w50;
    printf("%8.2f %5d %+8.3f %9.2f %.37s %3d %5.2f %4d\n",
        sync, nsnr, xdt, f1, msg, nap, qual, ntrperiod);
}

static int parse_range(const char *s, int *lo, int *hi)
{
    const char *comma = strchr(s, ',');

    if (comma == NULL)
        return -1;
    *lo = atoi(s);
    *hi = atoi(comma + 1);
    return *lo > 0 && *hi > *lo ? 0 : -1;
}

static void usage(void)
{
    fprintf(stderr,
        "usage: fst4decode [-d depth] [-f fqso] [-r fa,fb] "
        "[-e emedelay] [-m mycall] [-h hiscall] [-Q qso] "
        "[-c] [-t ntol] [-T period] [-E nexp] <file.wav>\n");
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *mycall = NULL, *hiscall = NULL;
    float *samples = NULL;
    int16_t *iwave = NULL;
    wsjtx_fst4slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int fqso = 1500, fa = 100, fb = 3000;
    int depth = 2, nqso = 0, ntol = 10, period = 15;
    int nexp = 768, lapcq = 0, need, i, rc = 1;
    float emedelay = 0.0f;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            depth = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            fqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) {
            if (parse_range(argv[++i], &fa, &fb) != 0) {
                fprintf(stderr, "fst4decode: bad range '%s'\n",
                    argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            emedelay = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            mycall = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 && i + 1 < argc) {
            hiscall = argv[++i];
        } else if (strcmp(argv[i], "-Q") == 0 && i + 1 < argc) {
            nqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-c") == 0) {
            lapcq = 1;
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            ntol = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-T") == 0 && i + 1 < argc) {
            period = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-E") == 0 && i + 1 < argc) {
            nexp = atoi(argv[++i]);
        } else if (argv[i][0] != '-' && path == NULL) {
            path = argv[i];
        } else {
            usage();
            return 1;
        }
    }
    if (path == NULL) {
        usage();
        return 1;
    }
    if (depth < 1 || depth > 3) {
        fprintf(stderr, "fst4decode: bad depth\n");
        return 1;
    }
    need = wsjtx_fst4slot_nmax(period);
    if (need < 0) {
        fprintf(stderr, "fst4decode: bad period\n");
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "fst4decode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "fst4decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout * sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "fst4decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples, info.samples,
            rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "fst4decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    if (info.samples < need) {
        fprintf(stderr, "fst4decode: %s holds %.1f s, need %d s\n",
            path, (double)info.samples / 12000.0, period);
        goto done;
    }
    if (info.samples > need)
        fprintf(stderr, "fst4decode: decoding the first %d s\n",
            period);
    iwave = (int16_t *)malloc((size_t)need * sizeof(int16_t));
    slot = wsjtx_fst4slot_alloc();
    if (iwave == NULL || slot == NULL) {
        fprintf(stderr, "fst4decode: out of memory\n");
        goto done;
    }
    for (i = 0; i < need; i++) {
        float v = samples[i] * 32768.0f;

        if (v > 32767.0f)
            v = 32767.0f;
        else if (v < -32768.0f)
            v = -32768.0f;
        iwave[i] = (int16_t)(v > 0.0f ? v + 0.5f : v - 0.5f);
    }
    {
        wsjtx_fst4slot_opts_t opts;

        opts.nutc = 0;
        opts.nqso = nqso;
        opts.nfa = fa;
        opts.nfb = fb;
        opts.nfqso = fqso;
        opts.ndepth = depth;
        opts.ntrperiod = period;
        opts.nexp = nexp;
        opts.ntol = ntol;
        opts.lapcqonly = lapcq;
        opts.emedelay = emedelay;
        opts.mycall = mycall;
        opts.hiscall = hiscall;
        if (wsjtx_fst4slot_decode(slot, iwave, &opts, print_cb,
            NULL, NULL) != 0) {
            fprintf(stderr, "fst4decode: decode failed\n");
            goto done;
        }
    }
    rc = 0;
done:
    wsjtx_fst4slot_free(slot);
    wsjtx_resample_free(rs);
    free(iwave);
    free(samples);
    return rc;
}
