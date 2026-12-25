/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/ft8slot.h>
#include <wsjtx/resample.h>
#include "wav.h"

static void print_cb(void *ctx, float sync, int nsnr, float xdt,
    float f1, const char msg[38], int nap, float qual)
{
    (void)ctx;
    printf("%8.2f %5d %+8.3f %9.2f %.37s %3d %5.2f\n", sync,
        nsnr, xdt, f1, msg, nap, qual);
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
        "usage: ft8decode [-d depth] [-f fqso] [-x nftx] "
        "[-r fa,fb] [-e emedelay] [-m mycall] [-h hiscall] "
        "[-C contest] [-Q qso] [-A] [-c] [-w apwid] [-n] "
        "<file.wav>\n");
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *mycall = NULL, *hiscall = NULL;
    float *samples = NULL;
    int16_t *iwave = NULL;
    wsjtx_ft8slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int fqso = 1500, nftx = 1500, fa = 100, fb = 3000;
    int depth = 3, ncontest = 0, nqso = 0, apwid = 20;
    int lft8ap = 0, lapcq = 0, nagain = 0, need, i, rc = 1;
    float emedelay = 0.0f;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            depth = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            fqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc) {
            nftx = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) {
            if (parse_range(argv[++i], &fa, &fb) != 0) {
                fprintf(stderr, "ft8decode: bad range '%s'\n",
                    argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            emedelay = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            mycall = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 && i + 1 < argc) {
            hiscall = argv[++i];
        } else if (strcmp(argv[i], "-C") == 0 && i + 1 < argc) {
            ncontest = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-Q") == 0 && i + 1 < argc) {
            nqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-A") == 0) {
            lft8ap = 1;
        } else if (strcmp(argv[i], "-c") == 0) {
            lapcq = 1;
        } else if (strcmp(argv[i], "-w") == 0 && i + 1 < argc) {
            apwid = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-n") == 0) {
            nagain = 1;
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
        fprintf(stderr, "ft8decode: bad depth\n");
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "ft8decode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "ft8decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout * sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "ft8decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples, info.samples,
            rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "ft8decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    need = WSJTX_FT8SLOT_NMAX;
    if (info.samples < need) {
        fprintf(stderr, "ft8decode: %s holds %.1f s, need 15 s\n",
            path, (double)info.samples / 12000.0);
        goto done;
    }
    if (info.samples > need)
        fprintf(stderr, "ft8decode: decoding the first 15 s\n");
    iwave = (int16_t *)malloc((size_t)need * sizeof(int16_t));
    slot = wsjtx_ft8slot_alloc();
    if (iwave == NULL || slot == NULL) {
        fprintf(stderr, "ft8decode: out of memory\n");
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
        wsjtx_ft8slot_opts_t opts;

        opts.nqso = nqso;
        opts.nfqso = fqso;
        opts.nftx = nftx;
        opts.ndepth = depth;
        opts.nfa = fa;
        opts.nfb = fb;
        opts.ncontest = ncontest;
        opts.nagain = nagain;
        opts.lft8ap = lft8ap;
        opts.lapcqonly = lapcq;
        opts.napwid = apwid;
        opts.emedelay = emedelay;
        opts.mycall = mycall;
        opts.hiscall = hiscall;
        if (wsjtx_ft8slot_decode(slot, iwave, &opts, print_cb,
            NULL, NULL) != 0) {
            fprintf(stderr, "ft8decode: decode failed\n");
            goto done;
        }
    }
    rc = 0;
done:
    wsjtx_ft8slot_free(slot);
    wsjtx_resample_free(rs);
    free(iwave);
    free(samples);
    return rc;
}
