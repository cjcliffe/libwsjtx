/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jttycode.h>
#include "jttycode_vectors.inc"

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
    wsjtx_jttycode_t *c;
    size_t v, n;
    char label[64];

    c = wsjtx_jttycode_alloc();
    if (c == NULL) {
        printf("FAIL alloc\n");
        return 1;
    }
    n = sizeof(jttypack_cases) / sizeof(jttypack_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttypack_case *t = &jttypack_cases[v];
        char msg[WSJTX_JTTY_MSG_LEN + 1];
        char frames[WSJTX_JTTY_MAX_FRAMES]
            [WSJTX_JTTY_FRAME_BITS + 1];
        char rendered[WSJTX_JTTY_MSG_LEN + 1];
        int starts[WSJTX_JTTY_MAX_FRAMES];
        int tsep, last, valid;
        int nf, i, ok;

        memcpy(msg, t->msg, strlen(t->msg) + 1);
        nf = wsjtx_jttycode_pack(c, msg, t->profile,
            t->is_final, frames, starts);
        snprintf(label, sizeof(label), "p%u nframes",
            (unsigned)v);
        check(label, nf == t->nframes);
        snprintf(label, sizeof(label), "p%u norm",
            (unsigned)v);
        check(label, strcmp(msg, t->norm) == 0);
        snprintf(label, sizeof(label), "p%u frames",
            (unsigned)v);
        ok = 1;
        for (i = 0; i < nf; i++)
            ok = ok && strcmp(frames[i], t->frames[i]) == 0;
        check(label, ok);
        snprintf(label, sizeof(label), "p%u starts",
            (unsigned)v);
        ok = 1;
        for (i = 0; i < nf; i++)
            ok = ok && starts[i] == t->starts[i];
        check(label, ok);
        if (nf > 0) {
            wsjtx_jttycode_unpack(c, frames, nf, rendered,
                &tsep, &last, &valid);
            snprintf(label, sizeof(label), "p%u unp",
                (unsigned)v);
            check(label, tsep == t->tsep &&
                last == t->last && valid == t->valid &&
                strcmp(rendered, t->rendered) == 0);
        }
    }
    n = sizeof(jttyatom_cases) / sizeof(jttyatom_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttyatom_case *t = &jttyatom_cases[v];
        wsjtx_jttyatom_t atom, back;
        char frame[WSJTX_JTTY_FRAME_BITS + 1];
        char rendered[WSJTX_JTTY_MSG_LEN + 1];
        int ok, uok, ueom, rok;

        atom.kind = t->kind;
        atom.subtype = t->subtype;
        atom.role = t->role;
        atom.value = t->value;
        atom.value2 = t->value2;
        memcpy(atom.text, t->text, strlen(t->text) + 1);
        ok = wsjtx_jttycode_pack_atom(c, &atom, t->eom,
            frame);
        snprintf(label, sizeof(label), "a%u pack",
            (unsigned)v);
        check(label, ok == t->ok &&
            (ok == 0 || strcmp(frame, t->frame) == 0));
        if (ok) {
            uok = wsjtx_jttycode_unpack_atom(c, frame,
                &back, &ueom);
            snprintf(label, sizeof(label), "a%u unp",
                (unsigned)v);
            check(label, uok == t->uok && ueom == t->ueom &&
                back.kind == t->uk &&
                back.subtype == t->ust &&
                back.role == t->ur && back.value == t->uv &&
                back.value2 == t->uv2 &&
                strcmp(back.text, t->utext) == 0);
            rok = wsjtx_jttycode_render_atom(c, &back,
                rendered);
            snprintf(label, sizeof(label), "a%u rnd",
                (unsigned)v);
            check(label, rok == t->rok &&
                strcmp(rendered, t->rendered) == 0);
        }
    }
    n = sizeof(jttyunpack_cases) /
        sizeof(jttyunpack_cases[0]);
    for (v = 0; v < n; v++) {
        const struct jttyunpack_case *t =
            &jttyunpack_cases[v];
        char frames[WSJTX_JTTY_MAX_FRAMES]
            [WSJTX_JTTY_FRAME_BITS + 1];
        char rendered[WSJTX_JTTY_MSG_LEN + 1];
        int tsep, last, valid, i;

        for (i = 0; i < t->nframes; i++)
            memcpy(frames[i], t->frames[i],
                strlen(t->frames[i]) + 1);
        wsjtx_jttycode_unpack(c, frames, t->nframes,
            rendered, &tsep, &last, &valid);
        snprintf(label, sizeof(label), "u%u", (unsigned)v);
        check(label, tsep == t->tsep && last == t->last &&
            valid == t->valid &&
            strcmp(rendered, t->rendered) == 0);
    }
    wsjtx_jttycode_free(c);
    if (fails == 0)
        printf("all ok\n");
    return fails != 0;
}
