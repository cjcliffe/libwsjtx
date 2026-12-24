/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <string.h>
#include <wsjtx/jt77code.h>
#include <wsjtx/q65code.h>
#include "q65tone_vectors.inc"

/* Three battery messages crash the q65code oracle itself (star
 * fill and stale bits reach its bit reader), so they carry no
 * tone vectors. */

static int fails = 0;

int main(void)
{
    wsjtx_q65code_t *q = wsjtx_q65code_alloc();
    int k;

    if (q == NULL) {
        printf("FAIL q65code alloc\n");
        return 1;
    }
    for (k = 0; k < q65ntones; k++) {
        wsjtx_jt77code_t *c = wsjtx_jt77code_alloc();
        char c77[77];
        int tones[85], message[15], codeword[65];
        int i3 = -1, n3 = -1;

        wsjtx_jt77code_pack77(c, q65tones[k].msg, &i3, &n3, c77);
        wsjtx_jt77code_free(c);
        wsjtx_q65code_encode(q, c77, tones, message, codeword);
        if (memcmp(message, q65tones[k].message,
            sizeof(message)) != 0) {
            printf("FAIL tones[%d] message (%s)\n", k,
                q65tones[k].msg);
            fails++;
        }
        if (memcmp(codeword, q65tones[k].codeword,
            sizeof(codeword)) != 0) {
            printf("FAIL tones[%d] codeword (%s)\n", k,
                q65tones[k].msg);
            fails++;
        }
        if (memcmp(tones, q65tones[k].tones, sizeof(tones)) != 0) {
            printf("FAIL tones[%d] tones (%s)\n", k,
                q65tones[k].msg);
            fails++;
        }
    }
    wsjtx_q65code_free(q);
    if (fails == 0)
        printf("q65code: all ok\n");
    return fails != 0;
}
