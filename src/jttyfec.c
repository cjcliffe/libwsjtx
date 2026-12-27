/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wsjtx/complex.h>
#include <wsjtx/jttyfec.h>

/* Error control ported from WSJT-X lib/jtty/tbcc.f90,
 * lib/jtty/jtty_tbcc_decoder.f90,
 * lib/jtty/jtty_tbcc_list_decoder.f90, and
 * lib/jtty/jtty_fec_mod.f90. The single production
 * code profile is fixed; the standalone research
 * decoder, the reference decoder, and the simulator
 * helpers stay out, as does the unreachable closure
 * stop. */

#define JTTY_NU 9
#define JTTY_NSTATES 512
#define JTTY_G0 01167
#define JTTY_G1 01545
#define JTTY_STATE_MASK 0777
#define JTTY_REG_MASK 01777
#define JTTY_CRC_POLY 0x80F
#define JTTY_CRC_TOP 0x800
#define JTTY_CRC_MASK 0xFFF
#define JTTY_WIDTH 4
#define JTTY_WRAPS 2
#define JTTY_MAXHYP 4
#define JTTY_RESERVED 33
#define JTTY_ORIGIN_BITS 11
#define JTTY_VALID_BIT \
    (WSJTX_JTTY_INFO_BITS + JTTY_ORIGIN_BITS)
#define JTTY_NEG_METRIC (-DBL_MAX)

static const int jtty_sync13[13] = {
    0, 2, 2, 3, 0, 0, 3, 2, 1, 3, 1, 2, 0
};

static int jtty_parity(int v)
{
    int p = 0;

    while (v > 0) {
        if (v & 1)
            p ^= 1;
        v >>= 1;
    }
    return p;
}

static void jtty_encode_crc(const int *payload, int *info)
{
    int crc = 0;
    int i;

    for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
        info[i] = payload[i];
    for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++) {
        crc ^= info[i] << (WSJTX_JTTY_CRC_BITS - 1);
        if (crc & JTTY_CRC_TOP)
            crc = (crc << 1) ^ JTTY_CRC_POLY;
        else
            crc <<= 1;
        crc &= JTTY_CRC_MASK;
    }
    for (i = 0; i < WSJTX_JTTY_CRC_BITS; i++)
        info[WSJTX_JTTY_PAYLOAD_BITS + i] =
            (crc >> (WSJTX_JTTY_CRC_BITS - 1 - i)) & 1;
}

static int jtty_crc_valid(const int *bits)
{
    int crc = 0;
    int i;

    for (i = 0; i < WSJTX_JTTY_INFO_BITS; i++) {
        crc ^= bits[i] << (WSJTX_JTTY_CRC_BITS - 1);
        if (crc & JTTY_CRC_TOP)
            crc = (crc << 1) ^ JTTY_CRC_POLY;
        else
            crc <<= 1;
        crc &= JTTY_CRC_MASK;
    }
    return crc == 0;
}

void wsjtx_jttyfec_encode(const int *payload,
    int tones[WSJTX_JTTY_INFO_BITS],
    int *bits)
{
    int info[WSJTX_JTTY_INFO_BITS];
    int state = 0;
    int t;

    jtty_encode_crc(payload, info);
    for (t = 0; t < JTTY_NU; t++) {
        int bit = info[WSJTX_JTTY_INFO_BITS - JTTY_NU + t];

        state = ((state << 1) | bit) & (JTTY_NSTATES - 1);
    }
    for (t = 0; t < WSJTX_JTTY_INFO_BITS; t++) {
        int bit = info[t];
        int reg = ((state << 1) | bit) & JTTY_REG_MASK;
        int b0 = jtty_parity(reg & JTTY_G0);
        int b1 = jtty_parity(reg & JTTY_G1);

        state = ((state << 1) | bit) & (JTTY_NSTATES - 1);
        if (bits != NULL) {
            bits[2 * t] = b0;
            bits[2 * t + 1] = b1;
        }
        tones[t] = b0 == 0 ? b1 : (b1 == 0 ? 3 : 2);
    }
}

void wsjtx_jttyfec_frame(const int *payload,
    int tones[WSJTX_JTTY_FRAME_TONES])
{
    int i;

    for (i = 0; i < 13; i++)
        tones[i] = jtty_sync13[i];
    wsjtx_jttyfec_encode(payload, tones + 13, NULL);
}

typedef struct {
    double metric;
    int64_t key;
} jtty_packed_t;

typedef struct {
    int bits[WSJTX_JTTY_INFO_BITS];
    int start_state;
    int64_t identity;
    double clean_metric;
    double wava_metric;
    int crc_valid;
} jtty_pool_t;

typedef struct {
    int coherent_length;
    int block_count;
    int max_branch_count;
    int pool_capacity;
    int hash_capacity;
    int energy_count;
    int next_state[JTTY_NSTATES][2];
    int tone[JTTY_NSTATES][2];
    int *block_starts;
    int *block_lengths;
    int *branch_counts;
    int *energy_offsets;
    int64_t *branch_identities;
    int *branch_end_states;
    int *branch_seq_indices;
} jtty_plan_t;

typedef struct {
    jtty_packed_t *previous;
    jtty_packed_t *current;
    jtty_pool_t *pool;
    int *order;
    int *sort_scratch;
    int *hash_indices;
    int64_t *hash_keys;
    int *hash_used;
    double *sequence_energies;
} jtty_workspace_t;

struct wsjtx_jttyfec {
    int ok;
    jtty_plan_t plans[3];
    jtty_workspace_t workspaces[3];
};

static void jtty_transition(int state, int input_bit,
    int *next_state, int *tone)
{
    int reg = ((state << 1) | input_bit) & JTTY_REG_MASK;
    int b0 = jtty_parity(reg & JTTY_G0);
    int b1 = jtty_parity(reg & JTTY_G1);

    *tone = 2 * b0 + (b0 ^ b1);
    *next_state = reg & JTTY_STATE_MASK;
}

static void jtty_free_plan(jtty_plan_t *plan)
{
    free(plan->block_starts);
    free(plan->block_lengths);
    free(plan->branch_counts);
    free(plan->energy_offsets);
    free(plan->branch_identities);
    free(plan->branch_end_states);
    free(plan->branch_seq_indices);
    memset(plan, 0, sizeof(*plan));
}

static void jtty_free_workspace(jtty_workspace_t *ws)
{
    free(ws->previous);
    free(ws->current);
    free(ws->pool);
    free(ws->order);
    free(ws->sort_scratch);
    free(ws->hash_indices);
    free(ws->hash_keys);
    free(ws->hash_used);
    free(ws->sequence_energies);
    memset(ws, 0, sizeof(*ws));
}

static int jtty_init_plan(jtty_plan_t *plan,
    int coherent_length)
{
    int nblocks = (WSJTX_JTTY_INFO_BITS + coherent_length -
        1) / coherent_length;
    int max_branch = 1 << coherent_length;
    int pool_cap = JTTY_NSTATES * JTTY_WIDTH;
    int hash_cap = 1;
    int b, s, bit;

    memset(plan, 0, sizeof(*plan));
    plan->coherent_length = coherent_length;
    plan->block_count = nblocks;
    plan->max_branch_count = max_branch;
    plan->pool_capacity = pool_cap;
    while (hash_cap < 2 * pool_cap)
        hash_cap *= 2;
    plan->hash_capacity = hash_cap;
    for (bit = 0; bit < 2; bit++) {
        for (s = 0; s < JTTY_NSTATES; s++)
            jtty_transition(s, bit,
                &plan->next_state[s][bit],
                &plan->tone[s][bit]);
    }
    plan->block_starts = malloc((size_t)nblocks *
        sizeof(int));
    plan->block_lengths = malloc((size_t)nblocks *
        sizeof(int));
    plan->branch_counts = malloc((size_t)nblocks *
        sizeof(int));
    plan->energy_offsets = malloc((size_t)nblocks *
        sizeof(int));
    plan->branch_identities = malloc((size_t)max_branch *
        (size_t)nblocks * sizeof(int64_t));
    plan->branch_end_states = malloc((size_t)JTTY_NSTATES *
        (size_t)max_branch * (size_t)nblocks * sizeof(int));
    plan->branch_seq_indices = malloc((size_t)JTTY_NSTATES *
        (size_t)max_branch * (size_t)nblocks * sizeof(int));
    if (plan->block_starts == NULL ||
        plan->block_lengths == NULL ||
        plan->branch_counts == NULL ||
        plan->energy_offsets == NULL ||
        plan->branch_identities == NULL ||
        plan->branch_end_states == NULL ||
        plan->branch_seq_indices == NULL) {
        jtty_free_plan(plan);
        return 0;
    }
    memset(plan->branch_identities, 0, (size_t)max_branch *
        (size_t)nblocks * sizeof(int64_t));
    memset(plan->branch_end_states, 0,
        (size_t)JTTY_NSTATES * (size_t)max_branch *
        (size_t)nblocks * sizeof(int));
    memset(plan->branch_seq_indices, 0,
        (size_t)JTTY_NSTATES * (size_t)max_branch *
        (size_t)nblocks * sizeof(int));
    plan->energy_count = 0;
    for (b = 0; b < nblocks; b++) {
        int start = 1 + b * coherent_length;
        int len = coherent_length;
        int nb, w;

        if (len > WSJTX_JTTY_INFO_BITS - start + 1)
            len = WSJTX_JTTY_INFO_BITS - start + 1;
        plan->block_starts[b] = start;
        plan->block_lengths[b] = len;
        nb = 1 << len;
        plan->branch_counts[b] = nb;
        plan->energy_offsets[b] = plan->energy_count + 1;
        plan->energy_count += 1 << (2 * len);
        for (w = 0; w < nb; w++) {
            int64_t identity = 0;
            int input_bits[4];
            int off;

            for (off = 0; off < len; off++)
                input_bits[off] =
                    (w >> (len - 1 - off)) & 1;
            for (off = 0; off < len; off++) {
                if (input_bits[off] != 0)
                    identity |= (int64_t)1
                        << (WSJTX_JTTY_INFO_BITS - start -
                            off);
            }
            plan->branch_identities[(size_t)b * max_branch +
                w] = identity;
            for (s = 0; s < JTTY_NSTATES; s++) {
                int state = s;
                int tone_word = 0;

                for (off = 0; off < len; off++) {
                    int tone = plan->tone[state]
                        [input_bits[off]];

                    tone_word = 4 * tone_word + tone;
                    state = plan->next_state[state]
                        [input_bits[off]];
                }
                plan->branch_end_states
                    [((size_t)b * max_branch + w) *
                        JTTY_NSTATES + s] = state;
                plan->branch_seq_indices
                    [((size_t)b * max_branch + w) *
                        JTTY_NSTATES + s] =
                    plan->energy_offsets[b] + tone_word;
            }
        }
    }
    return 1;
}

static int jtty_init_workspace(jtty_workspace_t *ws,
    const jtty_plan_t *plan)
{
    memset(ws, 0, sizeof(*ws));
    ws->previous = malloc((size_t)JTTY_NSTATES *
        JTTY_WIDTH * sizeof(jtty_packed_t));
    ws->current = malloc((size_t)JTTY_NSTATES * JTTY_WIDTH *
        sizeof(jtty_packed_t));
    ws->pool = malloc((size_t)plan->pool_capacity *
        sizeof(jtty_pool_t));
    ws->order = malloc((size_t)plan->pool_capacity *
        sizeof(int));
    ws->sort_scratch = malloc((size_t)plan->pool_capacity *
        sizeof(int));
    ws->hash_keys = malloc((size_t)plan->hash_capacity *
        sizeof(int64_t));
    ws->hash_indices = malloc((size_t)plan->hash_capacity *
        sizeof(int));
    ws->hash_used = malloc((size_t)plan->hash_capacity *
        sizeof(int));
    ws->sequence_energies = malloc((size_t)plan->energy_count *
        sizeof(double));
    if (ws->previous == NULL || ws->current == NULL ||
        ws->pool == NULL || ws->order == NULL ||
        ws->sort_scratch == NULL || ws->hash_keys == NULL ||
        ws->hash_indices == NULL || ws->hash_used == NULL ||
        ws->sequence_energies == NULL) {
        jtty_free_workspace(ws);
        return 0;
    }
    return 1;
}

wsjtx_jttyfec_t *wsjtx_jttyfec_alloc(void)
{
    static const int lengths[3] = { 1, 2, 4 };
    wsjtx_jttyfec_t *fec;
    int i;

    fec = calloc(1, sizeof(*fec));
    if (fec == NULL)
        return NULL;
    for (i = 0; i < 3; i++) {
        if (!jtty_init_plan(&fec->plans[i], lengths[i]) ||
            !jtty_init_workspace(&fec->workspaces[i],
                &fec->plans[i])) {
            wsjtx_jttyfec_free(fec);
            return NULL;
        }
    }
    fec->ok = 1;
    return fec;
}

void wsjtx_jttyfec_free(wsjtx_jttyfec_t *fec)
{
    int i;

    if (fec == NULL)
        return;
    for (i = 0; i < 3; i++) {
        jtty_free_plan(&fec->plans[i]);
        jtty_free_workspace(&fec->workspaces[i]);
    }
    free(fec);
}

static void jtty_precompute(const jtty_plan_t *plan,
    const wsjtx_complex_f corr[WSJTX_JTTY_INFO_BITS][4],
    double *energies)
{
    int b;

    for (b = 0; b < plan->block_count; b++) {
        int start = plan->block_starts[b];
        int len = plan->block_lengths[b];
        int energy_offset = plan->energy_offsets[b];
        double normalization = 1.0 / (double)len;
        int prefix_count = 1 << (2 * (len - 1));
        int pw;

        for (pw = 0; pw < prefix_count; pw++) {
            float psum_re = 0.0f;
            float psum_im = 0.0f;
            float rs[4], is[4];
            int off, t;

            for (off = 0; off < len - 1; off++) {
                int tone = (pw >> (2 * (len - 2 - off))) & 3;

                psum_re += corr[start - 1 + off][tone].re;
                psum_im += corr[start - 1 + off][tone].im;
            }
            for (t = 0; t < 4; t++) {
                rs[t] = psum_re +
                    corr[start + len - 2][t].re;
                is[t] = psum_im +
                    corr[start + len - 2][t].im;
                energies[energy_offset - 1 + 4 * pw + t] =
                    (double)(rs[t] * rs[t] + is[t] * is[t]) *
                    normalization;
            }
        }
    }
}

static int jtty_precedes(double lmet, int64_t lkey,
    double rmet, int64_t rkey)
{
    if (lmet > rmet)
        return 1;
    if (lmet < rmet)
        return 0;
    return lkey < rkey;
}

static void jtty_insert_packed(jtty_packed_t *survivors,
    int width, const jtty_packed_t *candidate, int dedup)
{
    int slot, insertion_slot;

    if (dedup) {
        for (slot = 0; slot < width; slot++) {
            if (!(survivors[slot].key &
                    ((int64_t)1 << JTTY_VALID_BIT)))
                continue;
            if (survivors[slot].key == candidate->key) {
                int i;

                if (candidate->metric <=
                    survivors[slot].metric)
                    return;
                for (i = 0; i < 3; i++) {
                    if (i >= slot && i < width - 1)
                        survivors[i] = survivors[i + 1];
                }
                survivors[width - 1].key = 0;
                break;
            }
        }
    }
    insertion_slot = width;
    for (slot = 0; slot < width; slot++) {
        if (!(survivors[slot].key &
                ((int64_t)1 << JTTY_VALID_BIT)) ||
            jtty_precedes(candidate->metric, candidate->key,
                survivors[slot].metric,
                survivors[slot].key)) {
            insertion_slot = slot;
            break;
        }
    }
    if (insertion_slot >= width)
        return;
    for (slot = 3; slot >= 1; slot--) {
        if (slot < width && slot > insertion_slot)
            survivors[slot] = survivors[slot - 1];
    }
    survivors[insertion_slot] = *candidate;
}

static int jtty_block_has_reserved(int start, int len)
{
    return start <= JTTY_RESERVED &&
        start + len > JTTY_RESERVED;
}

static void jtty_merge_two(const jtty_plan_t *plan, int b,
    int end_state, const double *energies,
    const jtty_packed_t *previous, jtty_packed_t *selected,
    int *merged)
{
    jtty_packed_t left[4], right[4];
    int left_state = end_state / 2;
    int right_state = left_state + JTTY_NSTATES / 2;
    int branch_word = end_state & 1;
    int64_t branch_identity =
        plan->branch_identities[(size_t)b *
            plan->max_branch_count + branch_word];
    double left_metric = energies[plan->branch_seq_indices
        [((size_t)b * plan->max_branch_count + branch_word) *
            JTTY_NSTATES + left_state] - 1];
    double right_metric = energies[plan->branch_seq_indices
        [((size_t)b * plan->max_branch_count + branch_word) *
            JTTY_NSTATES + right_state] - 1];
    int left_head = 0;
    int right_head = 0;
    int rank;

    *merged = 0;
    for (rank = 0; rank < JTTY_WIDTH; rank++) {
        if (!(previous[(size_t)left_state * JTTY_WIDTH +
                rank].key &
                ((int64_t)1 << JTTY_VALID_BIT)))
            return;
        if (!(previous[(size_t)right_state * JTTY_WIDTH +
                rank].key &
                ((int64_t)1 << JTTY_VALID_BIT)))
            return;
        left[rank].metric = previous[(size_t)left_state *
                JTTY_WIDTH + rank].metric + left_metric;
        right[rank].metric = previous[(size_t)right_state *
                JTTY_WIDTH + rank].metric + right_metric;
        left[rank].key = previous[(size_t)left_state *
                JTTY_WIDTH + rank].key |
            branch_identity;
        right[rank].key = previous[(size_t)right_state *
                JTTY_WIDTH + rank].key |
            branch_identity;
        if (!isfinite(left[rank].metric) ||
            !isfinite(right[rank].metric))
            return;
        if (rank > 0) {
            if (jtty_precedes(left[rank].metric,
                    left[rank].key, left[rank - 1].metric,
                    left[rank - 1].key))
                return;
            if (jtty_precedes(right[rank].metric,
                    right[rank].key, right[rank - 1].metric,
                    right[rank - 1].key))
                return;
        }
    }
    for (rank = 0; rank < JTTY_WIDTH; rank++) {
        if (jtty_precedes(right[right_head].metric,
                right[right_head].key, left[left_head].metric,
                left[left_head].key)) {
            selected[rank] = right[right_head];
            right_head++;
        } else {
            selected[rank] = left[left_head];
            left_head++;
        }
    }
    *merged = 1;
}

static void jtty_advance(const jtty_plan_t *plan, int b,
    int prune, const double *energies,
    const jtty_packed_t *previous, jtty_packed_t *current,
    int ordered)
{
    int branch_count = plan->branch_counts[b];
    int state_stride = JTTY_NSTATES / branch_count;
    int prune_block = prune &&
        jtty_block_has_reserved(plan->block_starts[b],
            plan->block_lengths[b]);
    int end_state;

    for (end_state = 0; end_state < JTTY_NSTATES;
        end_state++) {
        jtty_packed_t selected[4];
        int branch_word = end_state & (branch_count - 1);
        int64_t branch_identity =
            plan->branch_identities[(size_t)b *
                plan->max_branch_count + branch_word];
        int merged = 0;
        int rank;

        for (rank = 0; rank < 4; rank++) {
            selected[rank].key = 0;
            selected[rank].metric = JTTY_NEG_METRIC;
        }
        if (!(prune_block &&
                (branch_identity &
                    ((int64_t)1 <<
                        (WSJTX_JTTY_INFO_BITS -
                            JTTY_RESERVED))))) {
            if (b > 0 && JTTY_WIDTH > 1 && branch_count == 2 &&
                ordered)
                jtty_merge_two(plan, b, end_state, energies,
                    previous, selected, &merged);
            if (!merged) {
                int state;

                for (state = end_state / branch_count;
                    state < JTTY_NSTATES;
                    state += state_stride) {
                    double branch_metric = energies
                        [plan->branch_seq_indices
                            [((size_t)b *
                                plan->max_branch_count +
                                branch_word) * JTTY_NSTATES +
                                state] - 1];

                    for (rank = 0; rank < JTTY_WIDTH;
                        rank++) {
                        const jtty_packed_t *prev =
                            &previous[(size_t)state *
                                JTTY_WIDTH + rank];
                        double metric;
                        jtty_packed_t extension;

                        if (!(prev->key &
                                ((int64_t)1 <<
                                    JTTY_VALID_BIT)))
                            continue;
                        metric = prev->metric + branch_metric;
                        if (selected[JTTY_WIDTH - 1].key &
                            ((int64_t)1 << JTTY_VALID_BIT)) {
                            if (metric <
                                selected[JTTY_WIDTH - 1]
                                    .metric) {
                                if (ordered)
                                    break;
                                continue;
                            }
                        }
                        extension = *prev;
                        extension.metric = metric;
                        extension.key |= branch_identity;
                        jtty_insert_packed(selected,
                            JTTY_WIDTH, &extension, b == 0);
                    }
                }
            }
        }
        for (rank = 0; rank < JTTY_WIDTH; rank++)
            current[(size_t)end_state * JTTY_WIDTH + rank] =
                selected[rank];
    }
}

static int64_t jtty_reverse_identity(int64_t key)
{
    int64_t identity = 0;
    int i;

    for (i = 0; i < WSJTX_JTTY_INFO_BITS; i++) {
        if (key & ((int64_t)1 << i))
            identity |= (int64_t)1
                << (WSJTX_JTTY_INFO_BITS - 1 - i);
    }
    return identity;
}

static void jtty_unpack_identity(int64_t identity,
    int *bits)
{
    int i;

    for (i = 0; i < WSJTX_JTTY_INFO_BITS; i++)
        bits[i] = (identity & ((int64_t)1 << i)) != 0;
}

static void jtty_locate_identity(int64_t identity,
    const int64_t *keys, const int *indices,
    const int *used, int capacity, int *slot, int *pool,
    int *found)
{
    int s = (int)(identity % capacity);

    for (;;) {
        if (!used[s]) {
            *slot = s;
            *pool = 0;
            *found = 0;
            return;
        }
        if (keys[s] == identity) {
            *slot = s;
            *pool = indices[s];
            *found = 1;
            return;
        }
        s++;
        if (s >= capacity)
            s = 0;
    }
}

static void jtty_score_identity(const jtty_plan_t *plan,
    const double *energies, int64_t identity,
    double *metric, int *closed)
{
    int start_state = 0;
    int state;
    int bi, b;

    for (bi = WSJTX_JTTY_INFO_BITS - JTTY_NU;
        bi < WSJTX_JTTY_INFO_BITS; bi++)
        start_state = ((start_state << 1) |
            ((identity & ((int64_t)1 << bi)) != 0)) &
            (JTTY_NSTATES - 1);
    state = start_state;
    *metric = 0.0;
    for (b = 0; b < plan->block_count; b++) {
        int branch_word = 0;
        int off;

        for (off = 0; off < plan->block_lengths[b]; off++) {
            branch_word = 2 * branch_word +
                ((identity &
                    ((int64_t)1 <<
                        (plan->block_starts[b] - 1 +
                            off))) != 0);
        }
        *metric += energies[plan->branch_seq_indices
            [((size_t)b * plan->max_branch_count +
                branch_word) * JTTY_NSTATES + state] - 1];
        state = plan->branch_end_states[((size_t)b *
                plan->max_branch_count + branch_word) *
                JTTY_NSTATES + state];
    }
    *closed = state == start_state;
}

static int jtty_candidate_precedes(const jtty_pool_t *pool,
    int left, int right)
{
    if (pool[left].clean_metric > pool[right].clean_metric)
        return 1;
    if (pool[left].clean_metric < pool[right].clean_metric)
        return 0;
    if (pool[left].identity != pool[right].identity)
        return pool[left].identity < pool[right].identity;
    if (pool[left].start_state != pool[right].start_state)
        return pool[left].start_state <
            pool[right].start_state;
    return pool[left].wava_metric > pool[right].wava_metric;
}

static void jtty_merge_order(const jtty_pool_t *pool,
    const int *order, int *scratch, int left, int middle,
    int right)
{
    int lc = left;
    int rc = middle;
    int out;

    for (out = left; out < right; out++) {
        if (lc >= middle) {
            scratch[out] = order[rc];
            rc++;
        } else if (rc >= right) {
            scratch[out] = order[lc];
            lc++;
        } else if (jtty_candidate_precedes(pool, order[lc],
                order[rc])) {
            scratch[out] = order[lc];
            lc++;
        } else {
            scratch[out] = order[rc];
            rc++;
        }
    }
}

static void jtty_sort_order(const jtty_pool_t *pool,
    int *order, int *scratch, int count)
{
    int width = 1;

    if (count <= 1)
        return;
    while (width < count) {
        int left = 0;

        while (left < count) {
            int middle = left + width;
            int right = left + 2 * width;

            if (middle > count)
                middle = count;
            if (right > count)
                right = count;
            jtty_merge_order(pool, order, scratch, left,
                middle, right);
            left += 2 * width;
        }
        memcpy(order, scratch, (size_t)count * sizeof(int));
        width *= 2;
    }
}

typedef struct {
    int bits[JTTY_MAXHYP][WSJTX_JTTY_INFO_BITS];
    int64_t identities[JTTY_MAXHYP];
    double clean_metrics[JTTY_MAXHYP];
    int crc_valid[JTTY_MAXHYP];
    int candidate_count;
    int pool_count;
} jtty_rung_t;

static void jtty_decode_rung(jtty_plan_t *plan,
    jtty_workspace_t *ws,
    const wsjtx_complex_f corr[WSJTX_JTTY_INFO_BITS][4],
    jtty_rung_t *rung)
{
    int ordered = 1;
    int state, rank, wrap, b, i;

    jtty_precompute(plan, corr, ws->sequence_energies);
    for (i = 0; i < plan->energy_count; i++) {
        if (!isfinite(ws->sequence_energies[i])) {
            ordered = 0;
            break;
        }
    }
    for (state = 0; state < JTTY_NSTATES; state++) {
        for (rank = 0; rank < JTTY_WIDTH; rank++) {
            ws->previous[(size_t)state * JTTY_WIDTH + rank]
                .key = 0;
            ws->previous[(size_t)state * JTTY_WIDTH + rank]
                .metric = JTTY_NEG_METRIC;
        }
    }
    for (state = 0; state < JTTY_NSTATES; state++) {
        ws->previous[(size_t)state * JTTY_WIDTH].key =
            ((int64_t)state << WSJTX_JTTY_INFO_BITS) |
            ((int64_t)1 << JTTY_VALID_BIT);
        ws->previous[(size_t)state * JTTY_WIDTH].metric = 0.0;
    }
    for (wrap = 0; wrap < JTTY_WRAPS; wrap++) {
        jtty_packed_t *swap;

        for (state = 0; state < JTTY_NSTATES; state++) {
            for (rank = 0; rank < JTTY_WIDTH; rank++) {
                jtty_packed_t *p =
                    &ws->previous[(size_t)state *
                        JTTY_WIDTH + rank];

                if (!(p->key &
                        ((int64_t)1 << JTTY_VALID_BIT)))
                    continue;
                p->key = ((int64_t)state
                    << WSJTX_JTTY_INFO_BITS) |
                    ((int64_t)1 << JTTY_VALID_BIT);
            }
        }
        for (b = 0; b < plan->block_count; b++) {
            jtty_advance(plan, b, 1, ws->sequence_energies,
                ws->previous, ws->current, ordered);
            swap = ws->previous;
            ws->previous = ws->current;
            ws->current = swap;
        }
    }
    rung->pool_count = 0;
    memset(ws->hash_used, 0, (size_t)plan->hash_capacity *
        sizeof(int));
    for (state = 0; state < JTTY_NSTATES; state++) {
        for (rank = 0; rank < JTTY_WIDTH; rank++) {
            const jtty_packed_t *p =
                &ws->previous[(size_t)state * JTTY_WIDTH +
                    rank];
            int64_t identity;
            int slot, pool_index, found;

            if (!(p->key & ((int64_t)1 << JTTY_VALID_BIT)))
                continue;
            if ((int)((p->key >> WSJTX_JTTY_INFO_BITS) &
                    ((1 << JTTY_ORIGIN_BITS) - 1)) != state)
                continue;
            identity = jtty_reverse_identity(p->key);
            jtty_locate_identity(identity, ws->hash_keys,
                ws->hash_indices, ws->hash_used,
                plan->hash_capacity, &slot, &pool_index,
                &found);
            if (found) {
                jtty_pool_t *e = &ws->pool[pool_index];

                if (p->metric > e->wava_metric ||
                    (!(p->metric < e->wava_metric) &&
                        state < e->start_state)) {
                    e->wava_metric = p->metric;
                    e->start_state = state;
                }
                continue;
            }
            pool_index = rung->pool_count;
            rung->pool_count++;
            ws->hash_used[slot] = 1;
            ws->hash_keys[slot] = identity;
            ws->hash_indices[slot] = pool_index;
            ws->pool[pool_index].identity = identity;
            ws->pool[pool_index].start_state = state;
            ws->pool[pool_index].wava_metric = p->metric;
            jtty_unpack_identity(identity,
                ws->pool[pool_index].bits);
            {
                double clean_metric;
                int closed;

                jtty_score_identity(plan,
                    ws->sequence_energies, identity,
                    &clean_metric, &closed);
                (void)closed;
                ws->pool[pool_index].clean_metric =
                    clean_metric;
            }
            ws->pool[pool_index].crc_valid = jtty_crc_valid(
                ws->pool[pool_index].bits);
        }
    }
    for (i = 0; i < rung->pool_count; i++)
        ws->order[i] = i;
    jtty_sort_order(ws->pool, ws->order, ws->sort_scratch,
        rung->pool_count);
    memset(rung->bits, 0, sizeof(rung->bits));
    memset(rung->identities, 0, sizeof(rung->identities));
    for (i = 0; i < JTTY_MAXHYP; i++) {
        rung->clean_metrics[i] = JTTY_NEG_METRIC;
        rung->crc_valid[i] = 0;
    }
    rung->candidate_count = rung->pool_count < JTTY_MAXHYP ?
        rung->pool_count :
        JTTY_MAXHYP;
    for (i = 0; i < rung->candidate_count; i++) {
        int pool_index = ws->order[i];

        memcpy(rung->bits[i], ws->pool[pool_index].bits,
            sizeof(rung->bits[i]));
        rung->identities[i] =
            ws->pool[pool_index].identity;
        rung->clean_metrics[i] =
            ws->pool[pool_index].clean_metric;
        rung->crc_valid[i] = ws->pool[pool_index].crc_valid;
    }
}

int wsjtx_jttyfec_decode(wsjtx_jttyfec_t *fec,
    const wsjtx_complex_f corr[WSJTX_JTTY_INFO_BITS][4],
    const wsjtx_complex_f half[WSJTX_JTTY_INFO_BITS][4],
    int *payload, wsjtx_jttyfecres_t *res)
{
    static const int lengths[3] = { 1, 2, 4 };
    jtty_rung_t rung;
    int r, i;

    for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
        payload[i] = 0;
    res->accepted_rank = 0;
    res->exported_count = 0;
    res->circular_count = 0;
    res->block_length = 0;
    res->evals = 0;
    res->accepted_identity = 0;
    res->accepted_metric = JTTY_NEG_METRIC;
    res->used_half = 0;
    for (r = 0; r < 3; r++) {
        int rank;

        jtty_decode_rung(&fec->plans[r], &fec->workspaces[r],
            corr, &rung);
        for (rank = 0; rank < rung.candidate_count; rank++) {
            int allzero = 1;

            if (!rung.crc_valid[rank])
                continue;
            for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++) {
                if (rung.bits[rank][i] != 0) {
                    allzero = 0;
                    break;
                }
            }
            if (allzero)
                break;
            for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
                payload[i] = rung.bits[rank][i];
            res->accepted_rank = rank + 1;
            res->exported_count = rung.candidate_count;
            res->circular_count = rung.pool_count;
            res->block_length = lengths[r];
            res->evals = r + 1;
            res->accepted_identity = rung.identities[rank];
            res->accepted_metric = rung.clean_metrics[rank];
            return 1;
        }
    }
    jtty_decode_rung(&fec->plans[0], &fec->workspaces[0],
        half, &rung);
    {
        int rank;

        for (rank = 0; rank < rung.candidate_count; rank++) {
            int allzero = 1;

            if (!rung.crc_valid[rank])
                continue;
            for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++) {
                if (rung.bits[rank][i] != 0) {
                    allzero = 0;
                    break;
                }
            }
            if (allzero)
                break;
            for (i = 0; i < WSJTX_JTTY_PAYLOAD_BITS; i++)
                payload[i] = rung.bits[rank][i];
            res->accepted_rank = rank + 1;
            res->exported_count = rung.candidate_count;
            res->circular_count = rung.pool_count;
            res->block_length = lengths[0];
            res->evals = 4;
            res->accepted_identity = rung.identities[rank];
            res->accepted_metric = rung.clean_metrics[rank];
            res->used_half = 1;
            return 1;
        }
    }
    res->evals = 4;
    return 0;
}
