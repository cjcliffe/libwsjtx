/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/resample.h>
#include <wsjtx/wsprslot.h>
#include <wsjtx/wsprsync.h>

static void print_cb(void *ctx, float sync, float snr, float dt,
    double freq, const char *message, float drift, int ipass,
    int blocksize, int jitter, int decodetype, int nhardmin,
    unsigned int cycles, unsigned int metric)
{
    (void)sync;
    (void)ipass;
    (void)blocksize;
    (void)jitter;
    (void)decodetype;
    (void)nhardmin;
    (void)cycles;
    (void)metric;
    printf("%4s %3.0f %4.1f %10.6f %2d  %s \n", (char *)ctx,
        snr, dt, freq, (int)drift, message);
}

static const char *usage_str =
    "usage: wsprdecode [-B] [-C maxcycles] [-d] [-e dialerr] "
    "[-f dialfreq] [-J] [-m] [-o ndepth] [-q] [-s] [-v] [-w] "
    "[-z bias] <file.wav>\n";

int main(int argc, char **argv)
{
    const char *path = NULL;
    float *samples = NULL, *rsout = NULL;
    int16_t *pcm = NULL;
    float *idat = NULL, *qdat = NULL;
    wsjtx_resample_t *rs = NULL;
    wsjtx_wsprsync_t *sync = NULL;
    wsjtx_wsprslot_t *slot = NULL;
    wav_info_t info;
    wsjtx_wsprslot_opts_t opts;
    char wtime[5];
    const char *suffix;
    int nwav, i, rc = 1;

    memset(&opts, 0, sizeof(opts));
    opts.fmin = -110.0f;
    opts.fmax = 110.0f;
    opts.npasses = 3;
    opts.subtraction = 1;
    opts.ndepth = -1;
    opts.maxcycles = 10000;
    opts.bias = 0.45f;
    opts.pass_cb = NULL;
    opts.hash_calls = NULL;
    opts.hash_grids = NULL;
    opts.hash_n = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-B") == 0) {
            opts.npasses = 2;
        } else if (strcmp(argv[i], "-C") == 0 && i + 1 < argc) {
            opts.maxcycles = (unsigned int)atoi(argv[++i]);
        } else if (strcmp(argv[i], "-d") == 0) {
            opts.more = 1;
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            opts.dialerr = atof(argv[++i]);
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            opts.dialfreq = atof(argv[++i]);
        } else if (strcmp(argv[i], "-J") == 0) {
            opts.stack = 1;
        } else if (strcmp(argv[i], "-m") == 0) {
            opts.wspr15 = 1;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            opts.ndepth = atoi(argv[++i]);
        } else if (strcmp(argv[i], "-q") == 0) {
            opts.quick = 1;
        } else if (strcmp(argv[i], "-s") == 0) {
            opts.subtraction = 0;
            opts.npasses = 1;
        } else if (strcmp(argv[i], "-v") == 0) {
            opts.verbose = 1;
        } else if (strcmp(argv[i], "-w") == 0) {
            opts.fmin = -150.0f;
            opts.fmax = 150.0f;
        } else if (strcmp(argv[i], "-z") == 0 && i + 1 < argc) {
            opts.bias = (float)atof(argv[++i]);
        } else if (argv[i][0] != '-' && path == NULL) {
            path = argv[i];
        } else {
            fprintf(stderr, "%s", usage_str);
            return 1;
        }
    }
    if (path == NULL) {
        fprintf(stderr, "%s", usage_str);
        return 1;
    }
    if (wav_read_mono(path, &samples, &info) != 0) {
        fprintf(stderr, "wsprdecode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "wsprdecode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout *
            sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "wsprdecode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples,
            info.samples, rsout, maxout);
        free(samples);
        samples = NULL;
        if (nout < 0) {
            fprintf(stderr, "wsprdecode: resample failed\n");
            goto done;
        }
        samples = rsout;
        rsout = NULL;
        info.samples = nout;
        info.rate = 12000;
    }
    nwav = opts.wspr15 ? WSJTX_WSPR_WAVN15 : WSJTX_WSPR_WAVN;
    pcm = (int16_t *)calloc((size_t)nwav, sizeof(*pcm));
    idat = (float *)malloc(
        sizeof(float) * WSJTX_WSPR_NFFT2);
    qdat = (float *)malloc(
        sizeof(float) * WSJTX_WSPR_NFFT2);
    sync = opts.wspr15 ? wsjtx_wsprsync_alloc15() :
        wsjtx_wsprsync_alloc();
    slot = opts.wspr15 ? wsjtx_wsprslot_alloc15() :
        wsjtx_wsprslot_alloc();
    if (pcm == NULL || idat == NULL || qdat == NULL ||
        sync == NULL || slot == NULL) {
        fprintf(stderr, "wsprdecode: out of memory\n");
        goto done;
    }
    for (i = 0; i < nwav && i < info.samples; i++) {
        float x = samples[i];
        int v = (int)(x * 32768.0f +
            (x >= 0.0f ? 0.5f : -0.5f));

        if (v > 32767)
            v = 32767;
        else if (v < -32768)
            v = -32768;
        pcm[i] = (int16_t)v;
    }
    memcpy(wtime, "0000", 5);
    suffix = strstr(path, ".wav");
    if (suffix != NULL && suffix - path >= 11) {
        memcpy(wtime, suffix - 4, 4);
        wtime[4] = 0;
    }
    if (opts.wspr15)
        wsjtx_wsprsync_condition15(sync, pcm, idat, qdat);
    else
        wsjtx_wsprsync_condition(sync, pcm, idat, qdat);
    wsjtx_wsprslot_decode(slot, idat, qdat,
        WSJTX_WSPR_NFFT2, &opts, print_cb, wtime);
    printf("<DecodeFinished>\n");
    rc = 0;
done:
    wsjtx_wsprslot_free(slot);
    wsjtx_wsprsync_free(sync);
    wsjtx_resample_free(rs);
    free(idat);
    free(qdat);
    free(pcm);
    free(rsout);
    free(samples);
    return rc;
}
