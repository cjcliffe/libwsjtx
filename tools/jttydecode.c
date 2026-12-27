/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include <wsjtx/jttyslot.h>
#include <wsjtx/resample.h>

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s [-b nsps] [-a nfa] [-B nfb] [-f f0] "
        "[-t ftol] [-m snrmin] file.wav\n",
        prog);
}

static void on_update(void *ctx, int64_t message_id,
    float f1, float start_tsync, int snr, int complete,
    int terminal, const char decoded[81])
{
    static const char *tag[3] = { "GROW", "DONE", "EXPR" };
    FILE *out = (FILE *)ctx;

    fprintf(out, "%s %3d %6.1f %6.1f %3d %d %d %s\n",
        tag[terminal], (int)message_id, start_tsync, f1,
        snr, complete, terminal, decoded);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    float *samples = NULL;
    int16_t *pcm = NULL;
    wsjtx_jttyslot_t *slot = NULL;
    wsjtx_resample_t *rs = NULL;
    wsjtx_jttyslot_opts_t opts;
    wav_info_t info;
    int i;
    int rc = 1;

    memset(&opts, 0, sizeof(opts));
    opts.nsps = 320;
    opts.nfa = 0;
    opts.nfb = 0;
    opts.f0 = 1500.0f;
    opts.ftol = 100.0f;
    opts.smin = 2.0f;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-b") == 0 && i + 1 < argc)
            opts.nsps = atoi(argv[++i]);
        else if (strcmp(argv[i], "-a") == 0 && i + 1 < argc)
            opts.nfa = atoi(argv[++i]);
        else if (strcmp(argv[i], "-B") == 0 && i + 1 < argc)
            opts.nfb = atoi(argv[++i]);
        else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc)
            opts.f0 = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc)
            opts.ftol = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc)
            opts.smin = (float)atof(argv[++i]);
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
        fprintf(stderr, "jttydecode: %s: %s\n", path,
            wav_last_error());
        return 1;
    }
    if (info.rate != 12000) {
        float *rsout;
        int maxout, nout;

        rs = wsjtx_resample_alloc(info.rate, 12000);
        if (rs == NULL) {
            fprintf(stderr, "jttydecode: out of memory\n");
            goto done;
        }
        maxout = wsjtx_resample_max_out(rs, info.samples);
        rsout = (float *)malloc((size_t)maxout *
            sizeof(float));
        if (rsout == NULL) {
            fprintf(stderr, "jttydecode: out of memory\n");
            goto done;
        }
        nout = wsjtx_resample_process(rs, samples,
            info.samples, rsout, maxout);
        free(samples);
        if (nout < 0) {
            fprintf(stderr, "jttydecode: resample failed\n");
            free(rsout);
            goto done;
        }
        samples = rsout;
        info.samples = nout;
        info.rate = 12000;
    }
    pcm = (int16_t *)malloc((size_t)info.samples *
        sizeof(int16_t));
    slot = wsjtx_jttyslot_alloc();
    if (pcm == NULL || slot == NULL) {
        fprintf(stderr, "jttydecode: out of memory\n");
        goto done;
    }
    for (i = 0; i < info.samples; i++)
        pcm[i] = (int16_t)(samples[i] * 32768.0f);
    if (wsjtx_jttyslot_decode(slot, pcm, info.samples, &opts,
        on_update, stdout) != 0) {
        fprintf(stderr,
            "jttydecode: decode failed (input too short "
            "or bad nsps?)\n");
        goto done;
    }
    rc = 0;

done:
    wsjtx_resample_free(rs);
    wsjtx_jttyslot_free(slot);
    free(pcm);
    free(samples);
    return rc;
}
