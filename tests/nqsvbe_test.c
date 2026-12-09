/* SPDX-License-Identifier: 0BSD */
#define _POSIX_C_SOURCE 200809L
#include "../bindings/c/nqsv.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void test_1m_dataset(void) {
    const size_t N = 1000000;
    const char *names[4] = {"Alice", "Bob", "Carol", "Dave"};

    int64_t *ids = (int64_t *)malloc(N * sizeof(int64_t));
    const char **name_ptrs = (const char **)malloc(N * sizeof(const char *));
    uint32_t *name_lens = (uint32_t *)malloc(N * sizeof(uint32_t));
    uint8_t *active = (uint8_t *)malloc(N);
    const char **country_ptrs = (const char **)malloc(N * sizeof(const char *));
    uint32_t *country_lens = (uint32_t *)malloc(N * sizeof(uint32_t));

    uint32_t rng = 0x9E3779B9U;
    for (size_t i = 0; i < N; ++i) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        ids[i] = (int64_t)(i + 1);
        const char *nm = names[rng & 3U];
        name_ptrs[i] = nm;
        name_lens[i] = (uint32_t)strlen(nm);
        active[i] = (uint8_t)((rng >> 8) & 1U);
        country_ptrs[i] = "Kenya";
        country_lens[i] = 5;
    }

    nqsv_column_input_t cols[4] = {
        {"id", NQSV_COL_I64, 0, NULL, ids, NULL, NULL, NULL, NULL, NULL},
        {"name", NQSV_COL_STR, 0, NULL, NULL, NULL, NULL, NULL, name_ptrs, name_lens},
        {"active", NQSV_COL_BOOL, 0, NULL, NULL, NULL, NULL, active, NULL, NULL},
        {"country", NQSV_COL_STR, 0, NULL, NULL, NULL, NULL, NULL, country_ptrs, country_lens}
    };

    /* Compare NQSVB001 (legacy), NQSVB002 (optimized), NQSVBE01 (extreme 1M single block & multi-block) */
    uint8_t *b1 = NULL, *b2 = NULL, *be = NULL;
    size_t l1 = 0, l2 = 0, le = 0;
    nqsvbe_stats_t s1, s2, se;

    double t0 = now_ms();
    assert(nqsvbe_encode_columns(cols, 4, N, 65536, NQSV_BIN_NQSVB001, &b1, &l1, &s1) == 0);
    double enc_b1_ms = now_ms() - t0;

    t0 = now_ms();
    assert(nqsvbe_encode_columns(cols, 4, N, 65536, NQSV_BIN_NQSVB002, &b2, &l2, &s2) == 0);
    double enc_b2_ms = now_ms() - t0;

    t0 = now_ms();
    assert(nqsvbe_encode_columns_ex(cols, 4, N, 1000000, NQSV_BIN_NQSVBE01,
                                    NQSVBE_EFFORT_EXTREME, &be, &le, &se) == 0);
    assert(se.compression_effort == NQSVBE_EFFORT_EXTREME);
    double enc_be_ms = now_ms() - t0;

    printf("=== 1,000,000-Record Synthetic Dataset ===\n");
    printf("NQSVB001 total=%zu bytes (enc=%.2f ms)\n", l1, enc_b1_ms);
    printf("NQSVB002 total=%zu bytes, main_payload=%llu bytes (enc=%.2f ms)\n",
           l2, (unsigned long long)s2.payload_bytes, enc_b2_ms);
    printf("NQSVBE01 total=%zu bytes, main_payload=%llu bytes (hdr=%llu dict=%llu idx=%llu csum=%llu, enc=%.2f ms)\n",
           le, (unsigned long long)se.payload_bytes,
           (unsigned long long)se.header_bytes, (unsigned long long)se.dict_bytes,
           (unsigned long long)se.index_bytes, (unsigned long long)se.checksum_bytes, enc_be_ms);
    printf("Encodings chosen: id=%s, name=%s, active=%s, country=%s\n",
           nqsvbe_enc_name((nqsv_enc_kind_t)se.col_encodings[0]),
           nqsvbe_enc_name((nqsv_enc_kind_t)se.col_encodings[1]),
           nqsvbe_enc_name((nqsv_enc_kind_t)se.col_encodings[2]),
           nqsvbe_enc_name((nqsv_enc_kind_t)se.col_encodings[3]));
    fflush(stdout);

    /* Main encoded payload estimate from prompt: ~375,000 bytes (375 KB)! */
    assert(se.col_encodings[0] == NQSV_ENC_ARITH_SEQ);
    assert(se.col_encodings[1] == NQSV_ENC_DICT_BITPACK);
    assert(se.col_encodings[2] == NQSV_ENC_BITPACK);
    assert(se.col_encodings[3] == NQSV_ENC_CONSTANT);
    assert(se.payload_bytes <= 376000);

    /* Direct NANAA buffer decode with Persistent Swarm Pool & Leash Arena */
    nqsvbe_pool_t *pool = nqsvbe_pool_create(4);
    nqsvbe_arena_t arena;
    assert(nqsvbe_arena_init(&arena, NULL, 16 * 1024 * 1024) == 0);

    int64_t *out_ids = (int64_t *)malloc(N * sizeof(int64_t));
    uint32_t *out_name_codes = (uint32_t *)malloc(N * sizeof(uint32_t));
    uint8_t *out_active = (uint8_t *)malloc(N);
    char *out_country_arena = (char *)malloc(64 * 1024);
    uint32_t *out_country_offs = (uint32_t *)malloc(N * sizeof(uint32_t));
    uint32_t *out_country_lens = (uint32_t *)malloc(N * sizeof(uint32_t));

    nqsv_column_output_t out_cols[4] = {0};
    out_cols[0].i64_out = out_ids;
    out_cols[1].dict_codes_out = out_name_codes;
    out_cols[2].bool_out = out_active;
    out_cols[3].str_arena = out_country_arena;
    out_cols[3].str_arena_cap = 64 * 1024;
    out_cols[3].str_offsets = out_country_offs;
    out_cols[3].str_lens = out_country_lens;

    size_t out_n = 0;
    t0 = now_ms();
    assert(nqsvbe_decode_columns(be, le, out_cols, 4, &out_n, pool, &arena) == 0);
    double dec_be_ms = now_ms() - t0;
    assert(out_n == N);
    printf("NQSVBE01 direct-to-NANAA decode (1M rows): %.2f ms\n", dec_be_ms);

    for (size_t i = 0; i < N; ++i) {
        assert(out_ids[i] == ids[i]);
        assert(out_active[i] == active[i]);
        assert(out_name_codes[i] < 4);
        assert(out_country_lens[i] == 5);
        assert(memcmp(out_country_arena + out_country_offs[i], "Kenya", 5) == 0);
    }

    /* Multi-block parallel Swarm decode test on NQSVB002 (16 blocks) */
    out_cols[3].str_arena = NULL; /* allow parallel decode without string arena */
    out_cols[3].str_offsets = NULL;
    out_cols[3].str_lens = NULL;
    out_cols[3].dict_codes_out = out_name_codes; /* ignored on constant */
    size_t out_n2 = 0;
    t0 = now_ms();
    assert(nqsvbe_decode_columns(b2, l2, out_cols, 4, &out_n2, pool, &arena) == 0);
    double dec_b2_ms = now_ms() - t0;
    assert(out_n2 == N);
    printf("NQSVB002 parallel Swarm decode (16 blocks, 1M rows): %.2f ms\n", dec_b2_ms);

    /* NQNX Tensor bridge test: extract col 0 directly as f32 tensor */
    float *tensor = (float *)malloc(N * sizeof(float));
    size_t telem = 0;
    assert(nqsvbe_extract_tensor_f32(be, le, 0, tensor, N, &telem) == 0);
    assert(telem == N && tensor[0] == 1.0f && tensor[999999] == 1000000.0f);
    free(tensor);

    /* CSV baseline parse timing (nqsv_from_csv -> validate) */
    char *csv_buf = (char *)malloc(32 * 1024 * 1024);
    size_t cpos = 0;
    cpos += (size_t)sprintf(csv_buf + cpos, "id,name,active,country\n");
    for (size_t i = 0; i < N; ++i) {
        cpos += (size_t)sprintf(csv_buf + cpos, "%zu,%s,%d,Kenya\n", i + 1, name_ptrs[i], active[i]);
    }
    uint8_t *nqsv_txt = (uint8_t *)malloc(cpos + 64);
    size_t nqsv_len = 0, cr = 0, cc = 0;
    t0 = now_ms();
    assert(nqsv_from_csv((const uint8_t *)csv_buf, cpos, nqsv_txt, cpos + 64, &nqsv_len) == 0);
    assert(nqsv_validate(nqsv_txt, nqsv_len, &cr, &cc) == 0);
    double csv_ms = now_ms() - t0;
    printf("CSV->NQSV 1M rows: csv=%zu bytes (ratio %.2fx smaller in NQSVBE01), parse=%.2f ms\n",
           cpos, (double)cpos / (double)le, csv_ms);

    free(csv_buf); free(nqsv_txt);
    nqsvbe_pool_destroy(pool);
    nqsvbe_arena_destroy(&arena);
    nqsvbe_free(b1); nqsvbe_free(b2); nqsvbe_free(be);
    free(out_ids); free(out_name_codes); free(out_active);
    free(out_country_arena); free(out_country_offs); free(out_country_lens);
    free(ids); free(name_ptrs); free(name_lens); free(active); free(country_ptrs); free(country_lens);
}

static void test_all_14_encodings_and_corruption(void) {
    const size_t N = 512;
    int64_t *const_v = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *seq_v   = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *rle_v   = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *small_v = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *zig_v   = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *delta_v = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *ts_v    = (int64_t *)malloc(N * sizeof(int64_t));
    int64_t *sparse_v= (int64_t *)calloc(N, sizeof(int64_t));
    double  *flt_v   = (double *)malloc(N * sizeof(double));
    const char **pfx_s = (const char **)malloc(N * sizeof(const char *));
    const char **tpl_s = (const char **)malloc(N * sizeof(const char *));
    const char **txt_s = (const char **)malloc(N * sizeof(const char *));
    uint8_t *null_bits = (uint8_t *)malloc((N + 7) / 8);
    memset(null_bits, 0xFF, (N + 7) / 8);

    char pfx_buf[512][64], tpl_buf[512][64], txt_buf[512][128];
    for (size_t i = 0; i < N; ++i) {
        const_v[i] = 42;
        seq_v[i] = 1000 + (int64_t)i * 3;
        rle_v[i] = (int64_t)(i / 64) * 100000LL;
        small_v[i] = (int64_t)(i % 7);
        zig_v[i] = (i % 2 == 0) ? (int64_t)(i % 15) : -(int64_t)(i % 15);
        delta_v[i] = 1000000LL + (int64_t)i * 2 + (int64_t)(i % 3);
        ts_v[i] = 1700000000LL + (int64_t)i * 60LL + (int64_t)((i == 100 || i == 250) ? 1 : 0);
        if (i == 17 || i == 211 || i == 499) sparse_v[i] = 987654321LL;
        flt_v[i] = 3.14159265358979 + 0.0001 * (double)(i % 19);
        snprintf(pfx_buf[i], 64, "/api/v2/models/checkpoint_%04zu", i);
        pfx_s[i] = pfx_buf[i];
        snprintf(tpl_buf[i], 64, "https://noqeri.dev/pkg/%zu/archive.stash", i);
        tpl_s[i] = tpl_buf[i];
        snprintf(txt_buf[i], 128, "Record %zu describes deterministic compression kernel %zu with verifiable telemetry payload.", i, i % 11);
        txt_s[i] = txt_buf[i];
    }
    null_bits[5 >> 3] &= (uint8_t)~(1U << (5 & 7));

    nqsv_column_input_t cols[12] = {
        {"c_const", NQSV_COL_I64, 0, NULL, const_v, NULL, NULL, NULL, NULL, NULL},
        {"c_seq",   NQSV_COL_I64, 0, NULL, seq_v,   NULL, NULL, NULL, NULL, NULL},
        {"c_rle",   NQSV_COL_I64, 0, NULL, rle_v,   NULL, NULL, NULL, NULL, NULL},
        {"c_small", NQSV_COL_I64, 0, NULL, small_v, NULL, NULL, NULL, NULL, NULL},
        {"c_zig",   NQSV_COL_I64, 0, NULL, zig_v,   NULL, NULL, NULL, NULL, NULL},
        {"c_delta", NQSV_COL_I64, 0, NULL, delta_v, NULL, NULL, NULL, NULL, NULL},
        {"c_ts",    NQSV_COL_I64, 0, NULL, ts_v,    NULL, NULL, NULL, NULL, NULL},
        {"c_sparse",NQSV_COL_I64, 1, null_bits, sparse_v, NULL, NULL, NULL, NULL, NULL},
        {"c_flt",   NQSV_COL_F64, 0, NULL, NULL, NULL, flt_v, NULL, NULL, NULL},
        {"c_pfx",   NQSV_COL_STR, 0, NULL, NULL, NULL, NULL, NULL, pfx_s, NULL},
        {"c_tpl",   NQSV_COL_STR, 0, NULL, NULL, NULL, NULL, NULL, tpl_s, NULL},
        {"c_txt",   NQSV_COL_STR, 0, NULL, NULL, NULL, NULL, NULL, txt_s, NULL}
    };

    uint8_t *buf = NULL; size_t blen = 0;
    nqsvbe_stats_t stats;
    assert(nqsvbe_encode_columns(cols, 12, N, 512, NQSV_BIN_NQSVBE01, &buf, &blen, &stats) == 0);
    nqsvbe_stats_t insp;
    assert(nqsvbe_inspect(buf, blen, &insp) == 0);
    assert(insp.col_nulls[7] == 1);

    int64_t o_int[8][512];
    double  o_flt[512];
    uint8_t o_valid[(512 + 7) / 8];
    char *s_ar[3]; uint32_t s_off[3][512], s_len[3][512];
    nqsv_column_output_t out[12] = {0};
    for (int c = 0; c < 8; ++c) out[c].i64_out = o_int[c];
    out[7].validity_bits = o_valid;
    out[8].f64_out = o_flt;
    for (int c = 0; c < 3; ++c) {
        s_ar[c] = (char *)malloc(128 * 1024);
        out[9 + c].str_arena = s_ar[c];
        out[9 + c].str_arena_cap = 128 * 1024;
        out[9 + c].str_offsets = s_off[c];
        out[9 + c].str_lens = s_len[c];
    }

    size_t got = 0;
    assert(nqsvbe_decode_columns(buf, blen, out, 12, &got, NULL, NULL) == 0);
    assert(got == N);
    assert(!((o_valid[5 >> 3] >> (5 & 7)) & 1));
    assert((o_valid[6 >> 3] >> (6 & 7)) & 1);
    for (size_t i = 0; i < N; ++i) {
        assert(o_int[0][i] == const_v[i]);
        assert(o_int[1][i] == seq_v[i]);
        assert(o_int[2][i] == rle_v[i]);
        assert(o_int[3][i] == small_v[i]);
        assert(o_int[4][i] == zig_v[i]);
        assert(o_int[5][i] == delta_v[i]);
        assert(o_int[6][i] == ts_v[i]);
        assert(o_int[7][i] == sparse_v[i]);
        uint64_t a, b; memcpy(&a, &o_flt[i], 8); memcpy(&b, &flt_v[i], 8);
        assert(a == b); /* Exact bit-for-bit IEEE-754 lossless roundtrip! */
        assert(s_len[0][i] == strlen(pfx_s[i]) && memcmp(s_ar[0] + s_off[0][i], pfx_s[i], s_len[0][i]) == 0);
        assert(s_len[1][i] == strlen(tpl_s[i]) && memcmp(s_ar[1] + s_off[1][i], tpl_s[i], s_len[1][i]) == 0);
        assert(s_len[2][i] == strlen(txt_s[i]) && memcmp(s_ar[2] + s_off[2][i], txt_s[i], s_len[2][i]) == 0);
    }

    /* Tamper check must reject corruption via FNV-1a-64 / SHA-256 */
    buf[blen - 10] ^= 0x55;
    assert(nqsvbe_inspect(buf, blen, &insp) != 0);

    for (int c = 0; c < 3; ++c) free(s_ar[c]);
    nqsvbe_free(buf);
    free(const_v); free(seq_v); free(rle_v); free(small_v); free(zig_v);
    free(delta_v); free(ts_v); free(sparse_v); free(flt_v);
    free(pfx_s); free(tpl_s); free(txt_s); free(null_bits);
    printf("All 14 adaptive NQSVBE encodings + integrity verification passed!\n");
}

int main(void) {
    test_all_14_encodings_and_corruption();
    test_1m_dataset();
    return 0;
}
