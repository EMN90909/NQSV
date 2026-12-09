/* SPDX-License-Identifier: 0BSD */
#ifndef NQSV_H
#define NQSV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* High-speed in-process NQSV C11 ABI (v0.3.0: NQSV, NQSVB001, NQSVB002, NQSVBE01) */
uint32_t nqsv_abi_version(void);
int nqsv_validate(const uint8_t *buf, size_t len, size_t *out_rows, size_t *out_cols);
int nqsv_to_csv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len);
int nqsv_from_csv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len);
int nqsv_to_tsv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len);
int nqsv_from_tsv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len);
int nqsv_sum_col_i64(const uint8_t *buf, size_t len, size_t col_idx, int64_t *out_sum);

/* File-level API (supports in-process when compiler == NULL or "native") */
int nqsv_validate_file(const char *compiler, const char *path);
int nqsv_convert_file(const char *compiler, const char *from, const char *to, const char *input, const char *output);

/* Binary container modes */
#define NQSV_BIN_NQSVB001 1
#define NQSV_BIN_NQSVB002 2
#define NQSV_BIN_NQSVBE01 3

/* Column types */
typedef enum {
    NQSV_COL_STR  = 0,
    NQSV_COL_BOOL = 1,
    NQSV_COL_I64  = 2,
    NQSV_COL_U64  = 3,
    NQSV_COL_F64  = 4,
    NQSV_COL_F32  = 5,
    NQSV_COL_I32  = 6,
    NQSV_COL_U32  = 7
} nqsv_col_type_t;

/* Adaptive encodings selected per column per block */
typedef enum {
    NQSV_ENC_RAW             = 0,  /* Random incompressible data */
    NQSV_ENC_CONSTANT        = 1,  /* Identical values -> 1 value per block */
    NQSV_ENC_ARITH_SEQ       = 2,  /* Sequential IDs -> start, step, count */
    NQSV_ENC_RLE             = 3,  /* Repeated values -> run-length encoding */
    NQSV_ENC_BITPACK         = 4,  /* Small integers & booleans -> adaptive bit packing */
    NQSV_ENC_ZIGZAG_BITPACK  = 5,  /* Signed integers -> ZigZag + bit packing */
    NQSV_ENC_DELTA_BITPACK   = 6,  /* Slowly changing integers -> Delta + bit packing */
    NQSV_ENC_DOD_BITPACK     = 7,  /* Regular timestamps -> Delta-of-Delta + bit packing */
    NQSV_ENC_DICT_BITPACK    = 8,  /* Repeated strings -> dictionary + N-bit index */
    NQSV_ENC_PREFIX_STR      = 9,  /* Similar strings -> prefix compression */
    NQSV_ENC_FLOAT_XOR       = 10, /* Floating point -> lossless XOR / Byte-Stream Split */
    NQSV_ENC_SPARSE_IDX      = 11, /* Sparse data -> default + non-default indices */
    NQSV_ENC_TEXT_COMPRESSED = 12, /* Natural-language text -> Zstandard / Brotli */
    NQSV_ENC_TEMPLATE_ROW    = 13  /* Highly repetitive records -> template extraction */
} nqsv_enc_kind_t;

/* Lossless compression search effort. The requested ratio is a search target,
 * not a promise: incompressible input always uses the smallest valid fallback. */
typedef enum {
    NQSVBE_EFFORT_FAST = 1,      /* target 2x */
    NQSVBE_EFFORT_BALANCED = 2,  /* target 4x */
    NQSVBE_EFFORT_HIGH = 3,      /* target 8x */
    NQSVBE_EFFORT_ULTRA = 4,     /* target 12x */
    NQSVBE_EFFORT_EXTREME = 5    /* target 20x */
} nqsvbe_effort_t;

/* Hardware & runtime capability bitmask (Core Compute / Swarm / Spark integration) */
#define NQSV_HW_SSE2   (1u << 0)
#define NQSV_HW_AVX2   (1u << 1)
#define NQSV_HW_NEON   (1u << 2)
#define NQSV_HW_ZSTD   (1u << 3)
#define NQSV_HW_BROTLI (1u << 4)
#define NQSV_HW_SPARK  (1u << 5)

/* Leash bounded decoder arena */
typedef struct {
    uint8_t *base;
    size_t capacity;
    size_t offset;
    int owns_memory;
} nqsvbe_arena_t;

/* Swarm persistent worker pool */
typedef struct nqsvbe_pool nqsvbe_pool_t;

/* Columnar input descriptor */
typedef struct {
    const char *name;
    nqsv_col_type_t type;
    uint8_t nullable;
    const uint8_t *validity_bits; /* Optional: 1 bit per row LSB-first, NULL = all valid */
    const int64_t *i64_data;      /* Used for I64/I32 */
    const uint64_t *u64_data;     /* Used for U64/U32 */
    const double *f64_data;       /* Used for F64/F32 */
    const uint8_t *bool_data;     /* Used for BOOL (0/1 per element) */
    const char *const *str_data;  /* Used for STR */
    const uint32_t *str_lens;     /* Optional strlen array; NULL -> strlen(str_data[i]) */
} nqsv_column_input_t;

/* Direct zero-intermediate NANAA output buffer descriptor */
typedef struct {
    uint8_t *validity_bits;       /* Optional caller buffer (nrows+7)/8 bytes */
    int64_t *i64_out;             /* Direct int64 destination */
    uint64_t *u64_out;            /* Direct uint64 destination */
    double *f64_out;              /* Direct float64 destination */
    float *f32_out;               /* Direct float32 / NANAA weight buffer destination */
    uint8_t *bool_out;            /* Direct 1-byte bool buffer (or bit-packed if bool_bitpacked=1) */
    uint8_t bool_bitpacked;       /* 1 -> write 1-bit packed bools into bool_out */
    /* Zero-copy/arena string views (decoded into str_arena without per-string malloc): */
    char *str_arena;
    size_t str_arena_cap;
    size_t str_arena_used;
    uint32_t *str_offsets;        /* Offset into str_arena (nrows entries) */
    uint32_t *str_lens;           /* Byte length per row (nrows entries) */
    /* Optional dictionary direct decode (skips string expansion completely!): */
    uint32_t *dict_codes_out;     /* Optional: NANAA categorical / token IDs directly */
    uint32_t dict_count;
} nqsv_column_output_t;

typedef struct {
    uint32_t format_version;      /* 1=NQSVB001, 2=NQSVB002, 3=NQSVBE01 */
    uint32_t container_kind;      /* NQNX G1 kind (256) */
    uint32_t schema_id;           /* 0x4E515345 ("NQSE") */
    uint64_t row_count;
    uint32_t col_count;
    uint32_t block_count;
    uint64_t total_bytes;
    uint64_t header_bytes;
    uint64_t schema_bytes;
    uint64_t dict_bytes;
    uint64_t index_bytes;
    uint64_t checksum_bytes;
    uint64_t payload_bytes;       /* Pure encoded column payload (excl. headers, dicts, index, checksums) */
    uint8_t  col_encodings[64];   /* Chosen nqsv_enc_kind_t for first 64 columns */
    int64_t  col_min_i64[64];     /* Column Anchor statistics */
    int64_t  col_max_i64[64];
    uint64_t col_nulls[64];
    uint32_t hw_caps;
    uint8_t compression_effort;
} nqsvbe_stats_t;

/* Core Compute hardware detection & worker pool */
uint32_t nqsvbe_detect_hw(void);
int nqsvbe_arena_init(nqsvbe_arena_t *arena, uint8_t *external_buf, size_t capacity);
void nqsvbe_arena_reset(nqsvbe_arena_t *arena);
void nqsvbe_arena_destroy(nqsvbe_arena_t *arena);

nqsvbe_pool_t *nqsvbe_pool_create(uint32_t num_threads);
void nqsvbe_pool_destroy(nqsvbe_pool_t *pool);

/* Adaptive encoder (mode = NQSV_BIN_NQSVB001 | NQSV_BIN_NQSVB002 | NQSV_BIN_NQSVBE01) */
int nqsvbe_encode_columns(
    const nqsv_column_input_t *cols,
    size_t ncols,
    size_t nrows,
    size_t block_rows,
    int mode,
    uint8_t **out_buf,
    size_t *out_len,
    nqsvbe_stats_t *out_stats);

/* Explicit effort variant. Existing nqsvbe_encode_columns remains the
 * balanced-compatible entry point. */
int nqsvbe_encode_columns_ex(
    const nqsv_column_input_t *cols,
    size_t ncols,
    size_t nrows,
    size_t block_rows,
    int mode,
    nqsvbe_effort_t effort,
    uint8_t **out_buf,
    size_t *out_len,
    nqsvbe_stats_t *out_stats);

/* Direct zero-intermediate decoder into NANAA-ready caller buffers */
int nqsvbe_decode_columns(
    const uint8_t *buf,
    size_t len,
    nqsv_column_output_t *cols_out,
    size_t ncols,
    size_t *out_nrows,
    nqsvbe_pool_t *pool,
    nqsvbe_arena_t *arena);

/* Anchor indexed range & column-pruned decode (col_mask bit i = 1 -> decode col i, 0 -> skip!) */
int nqsvbe_decode_range(
    const uint8_t *buf,
    size_t len,
    size_t start_row,
    size_t max_rows,
    uint64_t col_mask,
    nqsv_column_output_t *cols_out,
    size_t ncols,
    size_t *out_nrows,
    nqsvbe_pool_t *pool,
    nqsvbe_arena_t *arena);

/* Inspect header, section directory, FNV-1a-64 + SHA-256 integrity, and column statistics */
int nqsvbe_inspect(const uint8_t *buf, size_t len, nqsvbe_stats_t *out_stats);

/* Direct NQNX G1 weight/tensor column extraction for NANAA neural inference */
int nqsvbe_extract_tensor_f32(
    const uint8_t *buf,
    size_t len,
    size_t col_idx,
    float *out_tensor,
    size_t max_elements,
    size_t *out_elements);

void nqsvbe_free(void *ptr);

const char *nqsvbe_enc_name(nqsv_enc_kind_t enc);

#ifdef __cplusplus
}
#endif

#endif
