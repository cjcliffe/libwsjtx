/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/q65decode.h>
#include <wsjtx/q65slot.h>
#include <wsjtx/resample.h>

static void print_cb(void *ctx, int nutc, float snr1, int nsnr,
    float dt, float freq, float snr2,
    const char decoded[WSJTX_Q65DECODE_MSG + 1], int idec,
    int nused, int ntrperiod)
{
    (void)ctx;
    (void)nused;
    (void)ntrperiod;
    printf("%6d %10.1f %+5d %+8.3f %9.2f %+7.2f %.37s %3d\n",
        nutc, snr1, nsnr, dt, freq, snr2, decoded, idec);
}

static int parse_range(const char *s, int *lo, int *hi)
{
    char *comma = strchr(s, ',');

    if (comma == NULL)
        return -1;
    *lo = atoi(s);
    *hi = atoi(comma + 1);
    return *lo > 0 && *hi > *lo ? 0 : -1;
}

static void usage(void)
{
    fprintf(stderr,
        "usage: q65decode [-T period] [-M submode] [-f fqso] "
        "[-t ntol] [-r fa,fb] [-d depth] [-D maxdrift] "
        "[-u nutc] [-e emedelay] [-c] [-m mycall] [-h hiscall] "
        "<file.wav>\n");
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *mycall = NULL, *hiscall = NULL;
    float *samples = NULL;
    int16_t *iwave = NULL;
    wsjtx_q65slot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wav_info_t info;
    int period = 30, submode = 0, fqso = 1500, ntol = 100;
    int fa = 200, fb = 4000, depth = 1, maxdrift = 0, nutc = 0;
    int clearave = 0, need, i, rc = 1;
    float emedelay = 0.0f;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-T") == 0 && i + 1 < argc) {
            period = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-M") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "A") == 0 ||
                strcmp(argv[i], "a") == 0 ||
                strcmp(argv[i], "0") == 0)
                submode = 0;
            else if (strcmp(argv[i], "B") == 0 ||
                strcmp(argv[i], "b") == 0 ||
                strcmp(argv[i], "1") == 0)
                submode = 1;
            else if (strcmp(argv[i], "C") == 0 ||
                strcmp(argv[i], "c") == 0 ||
                strcmp(argv[i], "2") == 0)
                submode = 2;
            else if (strcmp(argv[i], "D") == 0 ||
                strcmp(argv[i], "d") == 0 ||
                strcmp(argv[i], "3") == 0)
                submode = 3;
            else {
                fprintf(stderr, "q65decode: bad submode '%s'\n",
                    argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            fqso = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            ntol = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) {
            if (parse_range(argv[++i], &fa, &fb) != 0) {
                fprintf(stderr, "q65decode: bad range '%s'\n",
                    argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            depth = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-D") == 0 && i + 1 < argc) {
            maxdrift = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-u") == 0 && i + 1 < argc) {
            nutc = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            emedelay = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "-c") == 0) {
            clearave = 1;
        } else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            mycall = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 && i + 1 < argc) {
            hiscall = argv[++i];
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
    if (period != 15 && period != 30 && period != 60 &&
        period != 120 && period != 300) {
        fprintf(stderr, "q65decode: bad period '%d'\n", period);
        return 1;
    }
    if (depth < 1 || depth > 3 || maxdrift < 0 ||
        maxdrift > 49) {
        fprintf(stderr, "q65decode: bad depth or drift\n");
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "q65decode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "q65decode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout * sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "q65decode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples, info.samples,
            rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "q65decode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    need = period * 12000;
    if (info.samples < need) {
        fprintf(stderr, "q65decode: %s holds %.1f s, need %d s\n",
            path, (double)info.samples / 12000.0, period);
        goto done;
    }
    if (info.samples > need)
        fprintf(stderr, "q65decode: decoding the first %d s\n",
            period);
    iwave = (int16_t *)malloc((size_t)need * sizeof(int16_t));
    slot = wsjtx_q65slot_alloc();
    if (iwave == NULL || slot == NULL) {
        fprintf(stderr, "q65decode: out of memory\n");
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
        wsjtx_q65slot_opts_t opts;

        memset(&opts, 0, sizeof(opts));
        opts.ntrperiod = period;
        opts.nsubmode = submode;
        opts.nfqso = fqso;
        opts.ntol = ntol;
        opts.ndepth = depth;
        opts.nfa = fa;
        opts.nfb = fb;
        opts.nutc = nutc;
        opts.max_drift = maxdrift;
        opts.clearave = clearave;
        opts.emedelay = emedelay;
        opts.mycall = mycall;
        opts.hiscall = hiscall;
        if (wsjtx_q65slot_decode(slot, iwave, need, &opts,
            print_cb, NULL, NULL) != 0) {
            fprintf(stderr, "q65decode: decode failed\n");
            goto done;
        }
    }
    rc = 0;
done:
    wsjtx_q65slot_free(slot);
    wsjtx_resample_free(rs);
    free(iwave);
    free(samples);
    return rc;
}
