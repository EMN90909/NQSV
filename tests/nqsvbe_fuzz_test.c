/* SPDX-License-Identifier: 0BSD */
#define _POSIX_C_SOURCE 200809L
#include "../bindings/c/nqsv.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void run_fuzz_for_container(const uint8_t *valid, size_t vlen, const char *label) {
    nqsvbe_stats_t st;
    assert(nqsvbe_inspect(valid, vlen, &st) == 0);

    int64_t o_id[64];
    uint8_t o_bool[64];
    char o_arena[4096];
    uint32_t o_offs[64], o_lens[64];
    nqsv_column_output_t out[4] = {0};
    out[0].i64_out = o_id;
    out[1].str_arena = o_arena; out[1].str_arena_cap = sizeof(o_arena);
    out[1].str_offsets = o_offs; out[1].str_lens = o_lens;
    out[2].bool_out = o_bool;
    out[3].i64_out = o_id;

    size_t got = 0;

    /* 1. Every prefix truncation 0 .. vlen-1 must fail cleanly */
    for (size_t trunc = 0; trunc < vlen; ++trunc) {
        assert(nqsvbe_inspect(valid, trunc, &st) != 0);
        out[1].str_arena_used = 0;
        assert(nqsvbe_decode_columns(valid, trunc, out, 4, &got, NULL, NULL) != 0);
    }

    /* 2. Deterministic byte-flip fuzzing across header, directory, schema, dict, index, payload, checksum */
    uint8_t *mut = (uint8_t *)malloc(vlen);
    uint32_t rng = 0xCAFEBABEU;
    for (int iter = 0; iter < 256; ++iter) {
        memcpy(mut, valid, vlen);
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        size_t pos = rng % vlen;
        mut[pos] ^= (uint8_t)((rng >> 8) | 1U);
        (void)nqsvbe_inspect(mut, vlen, &st);
        out[1].str_arena_used = 0;
        (void)nqsvbe_decode_columns(mut, vlen, out, 4, &got, NULL, NULL);
    }

    /* 3. Malformed NQNX G1 header / directory / uvarint overflow checks */
    memcpy(mut, valid, vlen);
    if (vlen >= 64 && memcmp(mut, "NQNX", 4) == 0) {
        /* Corrupt sec_cnt to huge value */
        mut[20] = 0xFF; mut[21] = 0xFF;
        assert(nqsvbe_inspect(mut, vlen, &st) != 0);
        /* Corrupt pay_off < dir_off + dir_bytes */
        memcpy(mut, valid, vlen);
        mut[40] = 32; mut[41] = 0;
        assert(nqsvbe_inspect(mut, vlen, &st) != 0);
    }

    free(mut);
    printf("Fuzz & truncation suite passed for %s (%zu bytes, %zu mutations)\n", label, vlen, vlen + 256);
}

int main(void) {
    const size_t N = 32;
    int64_t ids[32], vals[32];
    const char *strs[32];
    uint8_t bools[32];
    char sbuf[32][32];
    for (size_t i = 0; i < N; ++i) {
        ids[i] = (int64_t)(i + 1);
        snprintf(sbuf[i], 32, "item_%zu_val", i % 5);
        strs[i] = sbuf[i];
        bools[i] = (uint8_t)(i & 1);
        vals[i] = (int64_t)(i * 17 - 100);
    }
    nqsv_column_input_t cols[4] = {
        {"id", NQSV_COL_I64, 0, NULL, ids, NULL, NULL, NULL, NULL, NULL},
        {"s",  NQSV_COL_STR, 0, NULL, NULL, NULL, NULL, NULL, strs, NULL},
        {"b",  NQSV_COL_BOOL,0, NULL, NULL, NULL, NULL, bools, NULL, NULL},
        {"v",  NQSV_COL_I64, 0, NULL, vals, NULL, NULL, NULL, NULL, NULL},
    };

    uint8_t *b2 = NULL, *be = NULL;
    size_t l2 = 0, le = 0;
    assert(nqsvbe_encode_columns(cols, 4, N, 16, NQSV_BIN_NQSVB002, &b2, &l2, NULL) == 0);
    assert(nqsvbe_encode_columns(cols, 4, N, 16, NQSV_BIN_NQSVBE01, &be, &le, NULL) == 0);

    run_fuzz_for_container(b2, l2, "NQSVB002");
    run_fuzz_for_container(be, le, "NQSVBE01");

    nqsvbe_free(b2);
    nqsvbe_free(be);
    return 0;
}
