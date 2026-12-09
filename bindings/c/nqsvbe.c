/* SPDX-License-Identifier: 0BSD */
#define _POSIX_C_SOURCE 200809L
#include "nqsv.h"

#include <brotli/decode.h>
#include <brotli/encode.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif

/* =========================================================================
 * Low-level Endian / Varint / Hash Helpers
 * ========================================================================= */
static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static inline uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t rd64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (i * 8);
    return v;
}
static inline void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline void wr64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = (uint8_t)(v >> (i * 8));
}

static uint64_t fnv1a_64(const uint8_t *data, size_t len) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void sha256_bytes(const uint8_t *data, size_t len, uint8_t out[32]) {
    static const uint32_t k[64] = {
        0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
        0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
        0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
        0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
        0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
        0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
        0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
        0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
    };
    uint32_t st[8] = {
        0x6a09e667U,0xbb67ae85U,0x3c6ef372U,0xa54ff53aU,
        0x510e527fU,0x9b05688cU,0x1f83d9abU,0x5be0cd19U
    };
    uint8_t buf[64];
    size_t bl = 0;
    uint64_t bitlen = 0;
    #define ROTR(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
    #define XF() do { \
        uint32_t m[64]; \
        for (int _i = 0; _i < 16; ++_i) \
            m[_i] = ((uint32_t)buf[_i*4]<<24)|((uint32_t)buf[_i*4+1]<<16)|((uint32_t)buf[_i*4+2]<<8)|buf[_i*4+3]; \
        for (int _i = 16; _i < 64; ++_i) { \
            uint32_t s0 = ROTR(m[_i-15],7)^ROTR(m[_i-15],18)^(m[_i-15]>>3); \
            uint32_t s1 = ROTR(m[_i-2],17)^ROTR(m[_i-2],19)^(m[_i-2]>>10); \
            m[_i] = m[_i-16]+s0+m[_i-7]+s1; \
        } \
        uint32_t a=st[0],b=st[1],c=st[2],d=st[3],e=st[4],f=st[5],g=st[6],h=st[7]; \
        for (int _i = 0; _i < 64; ++_i) { \
            uint32_t S1=ROTR(e,6)^ROTR(e,11)^ROTR(e,25), ch=(e&f)^((~e)&g), t1=h+S1+ch+k[_i]+m[_i]; \
            uint32_t S0=ROTR(a,2)^ROTR(a,13)^ROTR(a,22), maj=(a&b)^(a&c)^(b&c), t2=S0+maj; \
            h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2; \
        } \
        st[0]+=a; st[1]+=b; st[2]+=c; st[3]+=d; st[4]+=e; st[5]+=f; st[6]+=g; st[7]+=h; \
    } while(0)
    for (size_t i = 0; i < len; ++i) {
        buf[bl++] = data[i];
        if (bl == 64) { XF(); bitlen += 512; bl = 0; }
    }
    size_t i = bl;
    if (bl < 56) { buf[i++] = 0x80; while (i < 56) buf[i++] = 0; }
    else { buf[i++] = 0x80; while (i < 64) buf[i++] = 0; XF(); memset(buf, 0, 56); }
    bitlen += (uint64_t)bl * 8ULL;
    for (int j = 0; j < 8; ++j) buf[63 - j] = (uint8_t)((bitlen >> (j * 8)) & 0xffU);
    XF();
    #undef ROTR
    #undef XF
    for (int j = 0; j < 8; ++j) {
        out[j*4+0] = (uint8_t)(st[j] >> 24);
        out[j*4+1] = (uint8_t)(st[j] >> 16);
        out[j*4+2] = (uint8_t)(st[j] >> 8);
        out[j*4+3] = (uint8_t)(st[j]);
    }
}

/* =========================================================================
 * Dynamic Byte Buffer & Varint / ZigZag / Bitpack Codecs
 * ========================================================================= */
typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} BBuf;

static void bb_init(BBuf *b, size_t init_cap) {
    b->len = 0;
    b->cap = init_cap ? init_cap : 256;
    b->data = (uint8_t *)malloc(b->cap);
}
static void bb_free(BBuf *b) { free(b->data); b->data = NULL; b->len = b->cap = 0; }
static int bb_grow(BBuf *b, size_t need) {
    if (b->len + need <= b->cap) return 0;
    size_t nc = b->cap ? b->cap : 256;
    while (nc < b->len + need) nc *= 2;
    uint8_t *p = (uint8_t *)realloc(b->data, nc);
    if (!p) return -1;
    b->data = p; b->cap = nc;
    return 0;
}
static inline void bb_push_u8(BBuf *b, uint8_t v) { if (bb_grow(b, 1) == 0) b->data[b->len++] = v; }
static inline void bb_push_u16(BBuf *b, uint16_t v) { if (bb_grow(b, 2) == 0) { wr16(b->data + b->len, v); b->len += 2; } }
static inline void bb_push_u32(BBuf *b, uint32_t v) { if (bb_grow(b, 4) == 0) { wr32(b->data + b->len, v); b->len += 4; } }
static inline void bb_push_u64(BBuf *b, uint64_t v) { if (bb_grow(b, 8) == 0) { wr64(b->data + b->len, v); b->len += 8; } }
static inline void bb_push_bytes(BBuf *b, const void *p, size_t n) {
    if (n && bb_grow(b, n) == 0) { memcpy(b->data + b->len, p, n); b->len += n; }
}
static inline void bb_push_uvarint(BBuf *b, uint64_t v) {
    while (v >= 0x80ULL) { bb_push_u8(b, (uint8_t)((v & 0x7FULL) | 0x80ULL)); v >>= 7; }
    bb_push_u8(b, (uint8_t)v);
}
static inline uint64_t zigzag_enc(int64_t v) { return ((uint64_t)v << 1) ^ (uint64_t)(v >> 63); }
static inline int64_t zigzag_dec(uint64_t u) { return (int64_t)((u >> 1) ^ (~(u & 1ULL) + 1ULL)); }
static inline void bb_push_svarint(BBuf *b, int64_t v) { bb_push_uvarint(b, zigzag_enc(v)); }

static int rd_uvarint(const uint8_t **p, const uint8_t *end, uint64_t *out) {
    uint64_t v = 0;
    int shift = 0;
    const uint8_t *c = *p;
    while (c < end && shift < 64) {
        uint8_t byte = *c++;
        v |= (uint64_t)(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0) { *p = c; *out = v; return 0; }
        shift += 7;
    }
    return -1;
}
static inline int rd_svarint(const uint8_t **p, const uint8_t *end, int64_t *out) {
    uint64_t u = 0;
    if (rd_uvarint(p, end, &u) != 0) return -1;
    *out = zigzag_dec(u);
    return 0;
}

static uint8_t bits_required(uint64_t max_val) {
    if (max_val == 0) return 0;
#if defined(__GNUC__) || defined(__clang__)
    return (uint8_t)(64 - __builtin_clzll(max_val));
#else
    uint8_t b = 0;
    while (max_val) { ++b; max_val >>= 1; }
    return b;
#endif
}

/* =========================================================================
 * Zstandard (dlopen libzstd.so.1) & Brotli Wrappers (Codec tag: 0=Brotli, 1=Zstd)
 * ========================================================================= */
typedef size_t (*zstd_compress_fn)(void *, size_t, const void *, size_t, int);
typedef size_t (*zstd_decompress_fn)(void *, size_t, const void *, size_t);
typedef unsigned (*zstd_is_error_fn)(size_t);

static pthread_once_t g_zstd_once = PTHREAD_ONCE_INIT;
static zstd_compress_fn g_zstd_comp = NULL;
static zstd_decompress_fn g_zstd_decomp = NULL;
static zstd_is_error_fn g_zstd_iserr = NULL;

static void init_zstd_dl(void) {
    void *h = dlopen("libzstd.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!h) return;
    g_zstd_comp = (zstd_compress_fn)dlsym(h, "ZSTD_compress");
    g_zstd_decomp = (zstd_decompress_fn)dlsym(h, "ZSTD_decompress");
    g_zstd_iserr = (zstd_is_error_fn)dlsym(h, "ZSTD_isError");
}

/* Compresses src using best of Brotli / Zstd. Stores [codec:1B][uvarint raw_len][uvarint comp_len][compressed]. */
static int compress_best(const uint8_t *src, size_t src_len, int quality, BBuf *out) {
    pthread_once(&g_zstd_once, init_zstd_dl);
    size_t b_cap = BrotliEncoderMaxCompressedSize(src_len) + 64;
    if (b_cap < src_len + 128) b_cap = src_len + 128;
    uint8_t *b_buf = (uint8_t *)malloc(b_cap);
    size_t b_len = b_cap;
    if (quality < 1) quality = 1;
    if (quality > 11) quality = 11;
    int b_ok = BrotliEncoderCompress(quality, BROTLI_DEFAULT_WINDOW, BROTLI_MODE_GENERIC, src_len, src, &b_len, b_buf);

    uint8_t *z_buf = NULL;
    size_t z_len = 0;
    int z_ok = 0;
    if (g_zstd_comp && g_zstd_iserr && src_len > 0) {
        size_t z_cap = src_len + (src_len >> 7) + 128;
        z_buf = (uint8_t *)malloc(z_cap);
        size_t r = g_zstd_comp(z_buf, z_cap, src, src_len, quality);
        if (!g_zstd_iserr(r)) { z_len = r; z_ok = 1; }
    }

    if (b_ok && (!z_ok || b_len <= z_len) && b_len <= src_len) {
        bb_push_u8(out, 0); /* Brotli */
        bb_push_uvarint(out, src_len);
        bb_push_uvarint(out, b_len);
        bb_push_bytes(out, b_buf, b_len);
    } else if (z_ok && z_len <= src_len) {
        bb_push_u8(out, 1); /* Zstd */
        bb_push_uvarint(out, src_len);
        bb_push_uvarint(out, z_len);
        bb_push_bytes(out, z_buf, z_len);
    } else {
        bb_push_u8(out, 2); /* Raw fallback */
        bb_push_uvarint(out, src_len);
        bb_push_uvarint(out, src_len);
        bb_push_bytes(out, src, src_len);
    }
    free(b_buf);
    free(z_buf);
    return 0;
}

static int decompress_best(const uint8_t **p, const uint8_t *end, uint8_t *dst, size_t dst_cap, size_t *out_len) {
    if (*p >= end) return -1;
    uint8_t codec = *(*p)++;
    uint64_t raw_len = 0, comp_len = 0;
    if (rd_uvarint(p, end, &raw_len) != 0 || rd_uvarint(p, end, &comp_len) != 0) return -1;
    if (raw_len > dst_cap || comp_len > (uint64_t)(end - *p)) return -1;
    if (codec == 0) {
        size_t dec = (size_t)raw_len;
        if (BrotliDecoderDecompress((size_t)comp_len, *p, &dec, dst) != BROTLI_DECODER_RESULT_SUCCESS || dec != raw_len)
            return -1;
        *p += comp_len;
        *out_len = dec;
        return 0;
    } else if (codec == 1) {
        pthread_once(&g_zstd_once, init_zstd_dl);
        if (!g_zstd_decomp || !g_zstd_iserr) return -1;
        size_t r = g_zstd_decomp(dst, (size_t)raw_len, *p, (size_t)comp_len);
        if (g_zstd_iserr(r) || r != raw_len) return -1;
        *p += comp_len;
        *out_len = r;
        return 0;
    } else if (codec == 2) {
        memcpy(dst, *p, (size_t)raw_len);
        *p += comp_len;
        *out_len = (size_t)raw_len;
        return 0;
    }
    return -1;
}

static uint8_t *decompress_best_alloc(const uint8_t **p, const uint8_t *end, size_t *out_len) {
    if (*p >= end) return NULL;
    const uint8_t *save = *p;
    (*p)++; /* codec */
    uint64_t raw_len = 0;
    if (rd_uvarint(p, end, &raw_len) != 0 || raw_len > (256ULL * 1024ULL * 1024ULL)) return NULL;
    *p = save;
    uint8_t *dst = (uint8_t *)malloc((size_t)(raw_len ? raw_len : 1));
    if (!dst) return NULL;
    if (decompress_best(p, end, dst, (size_t)(raw_len ? raw_len : 1), out_len) != 0) {
        free(dst);
        return NULL;
    }
    return dst;
}

/* =========================================================================
 * Core Compute Hardware Detection, Leash Arena & Swarm Worker Pool
 * ========================================================================= */
uint32_t nqsvbe_detect_hw(void) {
    uint32_t caps = NQSV_HW_BROTLI;
    pthread_once(&g_zstd_once, init_zstd_dl);
    if (g_zstd_comp) caps |= NQSV_HW_ZSTD;
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
    __builtin_cpu_init();
    if (__builtin_cpu_supports("sse2")) caps |= NQSV_HW_SSE2;
    if (__builtin_cpu_supports("avx2")) caps |= NQSV_HW_AVX2;
#elif defined(__aarch64__)
    caps |= NQSV_HW_NEON;
#endif
    return caps;
}

int nqsvbe_arena_init(nqsvbe_arena_t *arena, uint8_t *external_buf, size_t capacity) {
    if (!arena || capacity == 0) return -1;
    if (external_buf) {
        arena->base = external_buf;
        arena->owns_memory = 0;
    } else {
        arena->base = (uint8_t *)malloc(capacity);
        if (!arena->base) return -1;
        arena->owns_memory = 1;
    }
    arena->capacity = capacity;
    arena->offset = 0;
    return 0;
}
void nqsvbe_arena_reset(nqsvbe_arena_t *arena) { if (arena) arena->offset = 0; }
void nqsvbe_arena_destroy(nqsvbe_arena_t *arena) {
    if (!arena) return;
    if (arena->owns_memory) free(arena->base);
    arena->base = NULL; arena->capacity = arena->offset = 0; arena->owns_memory = 0;
}
static uint8_t *arena_alloc(nqsvbe_arena_t *arena, size_t n) {
    if (!arena || n > arena->capacity - arena->offset) return NULL;
    size_t aligned = (arena->offset + 7) & ~(size_t)7;
    if (aligned + n > arena->capacity) return NULL;
    uint8_t *p = arena->base + aligned;
    arena->offset = aligned + n;
    return p;
}

typedef void (*swarm_job_fn)(void *ctx, size_t task_idx);

struct nqsvbe_pool {
    pthread_t *threads;
    uint32_t nthreads;
    pthread_mutex_t mu;
    pthread_cond_t cv_work;
    pthread_cond_t cv_done;
    int shutdown;
    swarm_job_fn fn;
    void *ctx;
    size_t next_idx;
    size_t total_tasks;
    size_t finished_tasks;
    uint64_t generation;
};

static void *swarm_worker_main(void *arg) {
    nqsvbe_pool_t *pool = (nqsvbe_pool_t *)arg;
    uint64_t seen_gen = 0;
    for (;;) {
        pthread_mutex_lock(&pool->mu);
        while (!pool->shutdown && pool->generation == seen_gen) {
            pthread_cond_wait(&pool->cv_work, &pool->mu);
        }
        if (pool->shutdown) { pthread_mutex_unlock(&pool->mu); break; }
        uint64_t my_gen = pool->generation;
        for (;;) {
            size_t idx = pool->next_idx++;
            if (idx >= pool->total_tasks) break;
            swarm_job_fn fn = pool->fn;
            void *ctx = pool->ctx;
            pthread_mutex_unlock(&pool->mu);
            fn(ctx, idx);
            pthread_mutex_lock(&pool->mu);
            pool->finished_tasks++;
            if (pool->finished_tasks == pool->total_tasks) pthread_cond_signal(&pool->cv_done);
        }
        seen_gen = my_gen;
        pthread_mutex_unlock(&pool->mu);
    }
    return NULL;
}

nqsvbe_pool_t *nqsvbe_pool_create(uint32_t num_threads) {
    if (num_threads == 0) num_threads = 4;
    if (num_threads > 32) num_threads = 32;
    nqsvbe_pool_t *p = (nqsvbe_pool_t *)calloc(1, sizeof(nqsvbe_pool_t));
    if (!p) return NULL;
    p->nthreads = num_threads;
    pthread_mutex_init(&p->mu, NULL);
    pthread_cond_init(&p->cv_work, NULL);
    pthread_cond_init(&p->cv_done, NULL);
    p->threads = (pthread_t *)calloc(num_threads, sizeof(pthread_t));
    for (uint32_t i = 0; i < num_threads; ++i) {
        pthread_create(&p->threads[i], NULL, swarm_worker_main, p);
    }
    return p;
}

void nqsvbe_pool_destroy(nqsvbe_pool_t *pool) {
    if (!pool) return;
    pthread_mutex_lock(&pool->mu);
    pool->shutdown = 1;
    pthread_cond_broadcast(&pool->cv_work);
    pthread_mutex_unlock(&pool->mu);
    for (uint32_t i = 0; i < pool->nthreads; ++i) pthread_join(pool->threads[i], NULL);
    free(pool->threads);
    pthread_mutex_destroy(&pool->mu);
    pthread_cond_destroy(&pool->cv_work);
    pthread_cond_destroy(&pool->cv_done);
    free(pool);
}

static void swarm_parallel_for(nqsvbe_pool_t *pool, size_t ntasks, swarm_job_fn fn, void *ctx) {
    if (!pool || ntasks <= 1) {
        for (size_t i = 0; i < ntasks; ++i) fn(ctx, i);
        return;
    }
    pthread_mutex_lock(&pool->mu);
    pool->fn = fn;
    pool->ctx = ctx;
    pool->next_idx = 0;
    pool->total_tasks = ntasks;
    pool->finished_tasks = 0;
    pool->generation++;
    pthread_cond_broadcast(&pool->cv_work);
    while (pool->finished_tasks < pool->total_tasks) {
        pthread_cond_wait(&pool->cv_done, &pool->mu);
    }
    pthread_mutex_unlock(&pool->mu);
}

/* =========================================================================
 * Swarm / Etch Specialized Bit-Packing & Unpacking
 * ========================================================================= */
static void bitpack_u64(const uint64_t *vals, size_t n, uint8_t bw, BBuf *out) {
    if (bw == 0 || n == 0) return;
    size_t total_bits = n * (size_t)bw;
    size_t bytes = (total_bits + 7) / 8;
    size_t start = out->len;
    if (bb_grow(out, bytes) != 0) return;
    memset(out->data + start, 0, bytes);
    out->len += bytes;
    uint8_t *dst = out->data + start;

    if (bw == 1) {
        for (size_t i = 0; i < n; ++i) dst[i >> 3] |= (uint8_t)((vals[i] & 1ULL) << (i & 7));
        return;
    }
    if (bw == 2) {
        for (size_t i = 0; i < n; ++i) dst[i >> 2] |= (uint8_t)((vals[i] & 3ULL) << ((i & 3) * 2));
        return;
    }
    if (bw == 4) {
        for (size_t i = 0; i < n; ++i) dst[i >> 1] |= (uint8_t)((vals[i] & 15ULL) << ((i & 1) * 4));
        return;
    }
    if (bw == 8) {
        for (size_t i = 0; i < n; ++i) dst[i] = (uint8_t)vals[i];
        return;
    }
    if (bw == 16) {
        for (size_t i = 0; i < n; ++i) wr16(dst + i * 2, (uint16_t)vals[i]);
        return;
    }
    if (bw == 32) {
        for (size_t i = 0; i < n; ++i) wr32(dst + i * 4, (uint32_t)vals[i]);
        return;
    }
    uint64_t acc = 0;
    int bits = 0;
    size_t byte_pos = 0;
    uint64_t mask = (bw == 64) ? ~0ULL : ((1ULL << bw) - 1ULL);
    for (size_t i = 0; i < n; ++i) {
        uint64_t v = vals[i] & mask;
        acc |= (v << bits);
        bits += bw;
        while (bits >= 8) {
            dst[byte_pos++] = (uint8_t)(acc & 0xFFU);
            acc >>= 8;
            bits -= 8;
        }
    }
    if (bits > 0) dst[byte_pos++] = (uint8_t)(acc & 0xFFU);
}

/* Etch specialized fast unpacker to u64 array */
static int bitunpack_u64(const uint8_t *src, size_t src_len, size_t n, uint8_t bw, uint64_t *out) {
    if (bw > 64) return -1;
    if (bw == 0) { memset(out, 0, n * sizeof(uint64_t)); return 0; }
    size_t need = (n * (size_t)bw + 7) / 8;
    if (src_len < need) return -1;
    if (bw == 1) {
        size_t i = 0;
        for (; i + 8 <= n; i += 8) {
            uint8_t byte = src[i >> 3];
            out[i+0] = (byte >> 0) & 1U; out[i+1] = (byte >> 1) & 1U;
            out[i+2] = (byte >> 2) & 1U; out[i+3] = (byte >> 3) & 1U;
            out[i+4] = (byte >> 4) & 1U; out[i+5] = (byte >> 5) & 1U;
            out[i+6] = (byte >> 6) & 1U; out[i+7] = (byte >> 7) & 1U;
        }
        for (; i < n; ++i) out[i] = (src[i >> 3] >> (i & 7)) & 1U;
        return 0;
    }
    if (bw == 2) {
        size_t i = 0;
        for (; i + 4 <= n; i += 4) {
            uint8_t byte = src[i >> 2];
            out[i+0] = byte & 3U; out[i+1] = (byte >> 2) & 3U;
            out[i+2] = (byte >> 4) & 3U; out[i+3] = (byte >> 6) & 3U;
        }
        for (; i < n; ++i) out[i] = (src[i >> 2] >> ((i & 3) * 2)) & 3U;
        return 0;
    }
    if (bw == 8) { for (size_t i = 0; i < n; ++i) out[i] = src[i]; return 0; }
    if (bw == 16) { for (size_t i = 0; i < n; ++i) out[i] = rd16(src + i * 2); return 0; }
    if (bw == 32) { for (size_t i = 0; i < n; ++i) out[i] = rd32(src + i * 4); return 0; }
    if (bw == 64) { for (size_t i = 0; i < n; ++i) out[i] = rd64(src + i * 8); return 0; }
    uint64_t mask = (1ULL << bw) - 1ULL;
    size_t bit_pos = 0;
    for (size_t i = 0; i < n; ++i) {
        size_t bp = bit_pos >> 3;
        unsigned bo = (unsigned)(bit_pos & 7U);
        uint64_t lo = 0;
        size_t avail = src_len - bp;
        if (avail >= 8) lo = rd64(src + bp);
        else for (size_t k = 0; k < avail; ++k) lo |= (uint64_t)src[bp + k] << (k * 8);
        uint64_t v = lo >> bo;
        if (bo + bw > 64 && bp + 8 < src_len) v |= ((uint64_t)src[bp + 8] << (64 - bo));
        out[i] = v & mask;
        bit_pos += bw;
    }
    return 0;
}

/* Direct u32 / u8 Swarm unpack specializations (zero intermediate 64-bit expansion) */
static int bitunpack_u32(const uint8_t *src, size_t src_len, size_t n, uint8_t bw, uint32_t *out) {
    if (bw > 32) return -1;
    if (bw == 0) { memset(out, 0, n * sizeof(uint32_t)); return 0; }
    size_t need = (n * (size_t)bw + 7) / 8;
    if (src_len < need) return -1;
    if (bw == 2) {
        size_t i = 0;
        for (; i + 4 <= n; i += 4) {
            uint8_t byte = src[i >> 2];
            out[i+0] = byte & 3U; out[i+1] = (byte >> 2) & 3U;
            out[i+2] = (byte >> 4) & 3U; out[i+3] = (byte >> 6) & 3U;
        }
        for (; i < n; ++i) out[i] = (src[i >> 2] >> ((i & 3) * 2)) & 3U;
        return 0;
    }
    if (bw == 8) { for (size_t i = 0; i < n; ++i) out[i] = src[i]; return 0; }
    uint64_t *tmp = (uint64_t *)malloc(n * sizeof(uint64_t));
    int rc = bitunpack_u64(src, src_len, n, bw, tmp);
    if (rc == 0) for (size_t i = 0; i < n; ++i) out[i] = (uint32_t)tmp[i];
    free(tmp);
    return rc;
}

/* =========================================================================
 * Adaptive Validity / Null Stream Codec
 * Flags: 0 = NULL_NONE (all present), 1 = NULL_ALL, 2 = NULL_SPARSE, 3 = NULL_BITMAP, 4 = NULL_RLE
 * ========================================================================= */
static void encode_validity(const uint8_t *valid_bits, size_t n, BBuf *out, uint64_t *out_null_count) {
    if (!valid_bits) {
        *out_null_count = 0;
        bb_push_u8(out, 0);
        return;
    }
    size_t nulls = 0;
    for (size_t i = 0; i < n; ++i) if (!((valid_bits[i >> 3] >> (i & 7)) & 1)) ++nulls;
    *out_null_count = nulls;
    if (nulls == 0) { bb_push_u8(out, 0); return; }
    if (nulls == n) { bb_push_u8(out, 1); return; }

    size_t raw_bytes = (n + 7) / 8;
    BBuf sparse; bb_init(&sparse, 64);
    bb_push_uvarint(&sparse, nulls);
    size_t prev = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!((valid_bits[i >> 3] >> (i & 7)) & 1)) {
            bb_push_uvarint(&sparse, i - prev);
            prev = i;
        }
    }
    if (sparse.len < raw_bytes) {
        bb_push_u8(out, 2);
        bb_push_bytes(out, sparse.data, sparse.len);
        bb_free(&sparse);
        return;
    }
    bb_free(&sparse);
    bb_push_u8(out, 3);
    bb_push_bytes(out, valid_bits, raw_bytes);
}

static int decode_validity(const uint8_t **p, const uint8_t *end, size_t n, uint8_t *out_bits, int *all_valid) {
    if (*p >= end) return -1;
    uint8_t mode = *(*p)++;
    size_t bytes = (n + 7) / 8;
    if (mode == 0) {
        *all_valid = 1;
        if (out_bits) memset(out_bits, 0xFF, bytes);
        return 0;
    }
    *all_valid = 0;
    if (mode == 1) {
        if (out_bits) memset(out_bits, 0, bytes);
        return 0;
    }
    if (mode == 2) {
        uint64_t nulls = 0;
        if (rd_uvarint(p, end, &nulls) != 0) return -1;
        if (out_bits) memset(out_bits, 0xFF, bytes);
        size_t pos = 0;
        for (uint64_t k = 0; k < nulls; ++k) {
            uint64_t d = 0;
            if (rd_uvarint(p, end, &d) != 0) return -1;
            pos += (size_t)d;
            if (pos >= n) return -1;
            if (out_bits) out_bits[pos >> 3] &= (uint8_t)~(1U << (pos & 7));
        }
        return 0;
    }
    if (mode == 3) {
        if ((size_t)(end - *p) < bytes) return -1;
        if (out_bits) memcpy(out_bits, *p, bytes);
        *p += bytes;
        return 0;
    }
    return -1;
}

/* =========================================================================
 * Column Dictionary Helpers (for STR columns + DICT_BITPACK)
 * ========================================================================= */
typedef struct {
    char **items;
    uint32_t *lens;
    uint32_t count;
    uint32_t cap;
    /* Open-addressing hash map */
    uint32_t *ht_idx; /* stored idx + 1 (0 = empty) */
    size_t ht_cap;
} StrDict;

static uint64_t str_hash(const char *s, uint32_t len) {
    uint64_t h = 1469598103934665603ULL;
    for (uint32_t i = 0; i < len; ++i) { h ^= (uint8_t)s[i]; h *= 1099511628211ULL; }
    return h;
}
static void sdict_init(StrDict *d) {
    memset(d, 0, sizeof(*d));
    d->cap = 64;
    d->items = (char **)calloc(d->cap, sizeof(char *));
    d->lens = (uint32_t *)calloc(d->cap, sizeof(uint32_t));
    d->ht_cap = 128;
    d->ht_idx = (uint32_t *)calloc(d->ht_cap, sizeof(uint32_t));
}
static void sdict_free(StrDict *d) {
    for (uint32_t i = 0; i < d->count; ++i) free(d->items[i]);
    free(d->items); free(d->lens); free(d->ht_idx);
}
static void sdict_rehash(StrDict *d, size_t new_cap) {
    uint32_t *nht = (uint32_t *)calloc(new_cap, sizeof(uint32_t));
    for (uint32_t i = 0; i < d->count; ++i) {
        uint64_t h = str_hash(d->items[i], d->lens[i]) & (new_cap - 1);
        while (nht[h] != 0) h = (h + 1) & (new_cap - 1);
        nht[h] = i + 1;
    }
    free(d->ht_idx); d->ht_idx = nht; d->ht_cap = new_cap;
}
static int sdict_intern(StrDict *d, const char *s, uint32_t len, uint32_t max_entries, uint32_t *out_id) {
    if ((size_t)(d->count + 1) * 2 >= d->ht_cap) sdict_rehash(d, d->ht_cap * 2);
    uint64_t h = str_hash(s, len) & (d->ht_cap - 1);
    while (d->ht_idx[h] != 0) {
        uint32_t idx = d->ht_idx[h] - 1;
        if (d->lens[idx] == len && (len == 0 || memcmp(d->items[idx], s, len) == 0)) {
            *out_id = idx;
            return 0;
        }
        h = (h + 1) & (d->ht_cap - 1);
    }
    if (d->count >= max_entries) return -1;
    if (d->count == d->cap) {
        d->cap *= 2;
        d->items = (char **)realloc(d->items, d->cap * sizeof(char *));
        d->lens = (uint32_t *)realloc(d->lens, d->cap * sizeof(uint32_t));
    }
    char *cp = (char *)malloc(len + 1);
    if (len) memcpy(cp, s, len);
    cp[len] = '\0';
    d->items[d->count] = cp;
    d->lens[d->count] = len;
    d->ht_idx[h] = d->count + 1;
    *out_id = d->count++;
    return 0;
}

/* =========================================================================
 * Adaptive Per-Column Encoders (Pick Minimum Byte Representation)
 * ========================================================================= */
static void encode_bool_col(const uint8_t *vals, size_t n, BBuf *out, uint8_t *chosen_enc) {
    /* Candidate 1: CONSTANT */
    uint8_t first = vals[0] ? 1 : 0;
    int all_same = 1;
    for (size_t i = 1; i < n; ++i) if ((vals[i] ? 1 : 0) != first) { all_same = 0; break; }
    if (all_same) {
        *chosen_enc = NQSV_ENC_CONSTANT;
        bb_push_u8(out, NQSV_ENC_CONSTANT);
        bb_push_u8(out, first);
        return;
    }

    /* Candidate 2: 1-bit packed */
    BBuf c_bp; bb_init(&c_bp, (n + 7) / 8 + 8);
    bb_push_u8(&c_bp, NQSV_ENC_BITPACK);
    bb_push_u8(&c_bp, 1); /* bit width = 1 */
    size_t start = c_bp.len;
    size_t bp_bytes = (n + 7) / 8;
    bb_grow(&c_bp, bp_bytes);
    memset(c_bp.data + start, 0, bp_bytes);
    c_bp.len += bp_bytes;
    for (size_t i = 0; i < n; ++i) {
        if (vals[i]) c_bp.data[start + (i >> 3)] |= (uint8_t)(1U << (i & 7));
    }

    /* Candidate 3: RLE (initial value + run lengths as uvarints) */
    BBuf c_rle; bb_init(&c_rle, 128);
    bb_push_u8(&c_rle, NQSV_ENC_RLE);
    bb_push_u8(&c_rle, first);
    uint64_t run = 1;
    uint8_t cur = first;
    for (size_t i = 1; i < n; ++i) {
        uint8_t v = vals[i] ? 1 : 0;
        if (v == cur) { ++run; }
        else { bb_push_uvarint(&c_rle, run); cur = v; run = 1; }
    }
    bb_push_uvarint(&c_rle, run);

    /* Candidate 4: Sparse Index */
    size_t ones = 0;
    for (size_t i = 0; i < n; ++i) if (vals[i]) ++ones;
    uint8_t minority = (ones * 2 <= n) ? 1 : 0;
    size_t minor_cnt = minority ? ones : (n - ones);
    BBuf c_sp; bb_init(&c_sp, 128);
    if (minor_cnt * 4 < bp_bytes) {
        bb_push_u8(&c_sp, NQSV_ENC_SPARSE_IDX);
        bb_push_u8(&c_sp, minority ? 0 : 1); /* mode value */
        bb_push_uvarint(&c_sp, minor_cnt);
        size_t prev = 0;
        for (size_t i = 0; i < n; ++i) {
            if ((vals[i] ? 1 : 0) == minority) {
                bb_push_uvarint(&c_sp, i - prev);
                prev = i;
            }
        }
    }

    BBuf *best = &c_bp;
    *chosen_enc = NQSV_ENC_BITPACK;
    if (c_rle.len < best->len) { best = &c_rle; *chosen_enc = NQSV_ENC_RLE; }
    if (c_sp.len > 0 && c_sp.len < best->len) { best = &c_sp; *chosen_enc = NQSV_ENC_SPARSE_IDX; }
    bb_push_bytes(out, best->data, best->len);
    bb_free(&c_bp); bb_free(&c_rle); bb_free(&c_sp);
}

static void encode_i64_col(const int64_t *vals, size_t n, int is_unsigned, BBuf *out, uint8_t *chosen_enc, int64_t *out_min, int64_t *out_max) {
    int64_t mn = vals[0], mx = vals[0];
    int all_same = 1;
    int arith_ok = (n >= 1);
    int64_t step = (n >= 2) ? (vals[1] - vals[0]) : 0;
    int64_t dmax_delta = 0, dmax_dod = 0;
    uint64_t zz_max = 0;

    for (size_t i = 0; i < n; ++i) {
        int64_t v = vals[i];
        if (v < mn) mn = v;
        if (v > mx) mx = v;
        if (v != vals[0]) all_same = 0;
        if (i > 0) {
            int64_t d = v - vals[i - 1];
            if (d != step) arith_ok = 0;
            uint64_t zd = zigzag_enc(d);
            if (zd > (uint64_t)dmax_delta) dmax_delta = (int64_t)zd;
            if (i > 1) {
                int64_t prev_d = vals[i - 1] - vals[i - 2];
                uint64_t zdd = zigzag_enc(d - prev_d);
                if (zdd > (uint64_t)dmax_dod) dmax_dod = (int64_t)zdd;
            }
        }
        uint64_t zv = zigzag_enc(v);
        if (zv > zz_max) zz_max = zv;
    }
    *out_min = mn; *out_max = mx;

    /* Candidate 1: CONSTANT */
    if (all_same) {
        *chosen_enc = NQSV_ENC_CONSTANT;
        bb_push_u8(out, NQSV_ENC_CONSTANT);
        bb_push_svarint(out, vals[0]);
        return;
    }
    /* Candidate 2: ARITH_SEQ */
    if (arith_ok) {
        *chosen_enc = NQSV_ENC_ARITH_SEQ;
        bb_push_u8(out, NQSV_ENC_ARITH_SEQ);
        bb_push_svarint(out, vals[0]);
        bb_push_svarint(out, step);
        return;
    }

    uint64_t *tmp = (uint64_t *)malloc(n * sizeof(uint64_t));

    /* Candidate 3: BITPACK (frame-of-reference min + bw) */
    BBuf c_bp; bb_init(&c_bp, n + 32);
    uint64_t range = (uint64_t)mx - (uint64_t)mn;
    uint8_t bw_for = bits_required(range);
    bb_push_u8(&c_bp, NQSV_ENC_BITPACK);
    bb_push_svarint(&c_bp, mn);
    bb_push_u8(&c_bp, bw_for);
    for (size_t i = 0; i < n; ++i) tmp[i] = (uint64_t)(vals[i] - mn);
    bitpack_u64(tmp, n, bw_for, &c_bp);

    /* Candidate 4: ZIGZAG_BITPACK (signed ints around 0) */
    BBuf c_zz; bb_init(&c_zz, n + 32);
    uint8_t bw_zz = bits_required(zz_max);
    bb_push_u8(&c_zz, NQSV_ENC_ZIGZAG_BITPACK);
    bb_push_u8(&c_zz, bw_zz);
    for (size_t i = 0; i < n; ++i) tmp[i] = zigzag_enc(vals[i]);
    bitpack_u64(tmp, n, bw_zz, &c_zz);

    /* Candidate 5: DELTA_BITPACK */
    BBuf c_dl; bb_init(&c_dl, n + 32);
    uint8_t bw_dl = bits_required((uint64_t)dmax_delta);
    bb_push_u8(&c_dl, NQSV_ENC_DELTA_BITPACK);
    bb_push_svarint(&c_dl, vals[0]);
    bb_push_u8(&c_dl, bw_dl);
    for (size_t i = 1; i < n; ++i) tmp[i - 1] = zigzag_enc(vals[i] - vals[i - 1]);
    bitpack_u64(tmp, n - 1, bw_dl, &c_dl);

    /* Candidate 6: DOD_BITPACK */
    BBuf c_dod; bb_init(&c_dod, n + 32);
    if (n >= 3) {
        uint8_t bw_dod = bits_required((uint64_t)dmax_dod);
        bb_push_u8(&c_dod, NQSV_ENC_DOD_BITPACK);
        bb_push_svarint(&c_dod, vals[0]);
        bb_push_svarint(&c_dod, vals[1] - vals[0]);
        bb_push_u8(&c_dod, bw_dod);
        for (size_t i = 2; i < n; ++i) tmp[i - 2] = zigzag_enc((vals[i] - vals[i - 1]) - (vals[i - 1] - vals[i - 2]));
        bitpack_u64(tmp, n - 2, bw_dod, &c_dod);
    }

    /* Candidate 7: RLE */
    BBuf c_rle; bb_init(&c_rle, 128);
    bb_push_u8(&c_rle, NQSV_ENC_RLE);
    size_t runs = 1;
    int64_t cur = vals[0];
    uint64_t rlen = 1;
    BBuf rle_body; bb_init(&rle_body, 128);
    for (size_t i = 1; i < n; ++i) {
        if (vals[i] == cur) { ++rlen; }
        else { bb_push_svarint(&rle_body, cur); bb_push_uvarint(&rle_body, rlen); cur = vals[i]; rlen = 1; ++runs; }
        if (rle_body.len > c_bp.len) break;
    }
    bb_push_svarint(&rle_body, cur);
    bb_push_uvarint(&rle_body, rlen);
    bb_push_uvarint(&c_rle, runs);
    bb_push_bytes(&c_rle, rle_body.data, rle_body.len);
    bb_free(&rle_body);

    /* Candidate 8: SPARSE_IDX (check mode candidate vals[0] or 0) */
    BBuf c_sp; bb_init(&c_sp, 128);
    int64_t mode_v = vals[0];
    size_t zc = 0, fc = 0;
    for (size_t i = 0; i < (n < 256 ? n : 256); ++i) { if (vals[i] == 0) ++zc; if (vals[i] == vals[0]) ++fc; }
    if (zc > fc) mode_v = 0;
    size_t non_mode = 0;
    for (size_t i = 0; i < n; ++i) if (vals[i] != mode_v) ++non_mode;
    if (non_mode * 3 < n) {
        bb_push_u8(&c_sp, NQSV_ENC_SPARSE_IDX);
        bb_push_svarint(&c_sp, mode_v);
        bb_push_uvarint(&c_sp, non_mode);
        size_t prev = 0;
        for (size_t i = 0; i < n; ++i) {
            if (vals[i] != mode_v) {
                bb_push_uvarint(&c_sp, i - prev);
                bb_push_svarint(&c_sp, vals[i]);
                prev = i;
            }
        }
    }

    /* Candidate 9: RAW */
    BBuf c_raw; bb_init(&c_raw, 16);
    if (n * 8 < c_bp.len) {
        bb_push_u8(&c_raw, NQSV_ENC_RAW);
        bb_push_bytes(&c_raw, vals, n * 8);
    }

    (void)is_unsigned;
    BBuf *best = &c_bp; *chosen_enc = NQSV_ENC_BITPACK;
    if (c_zz.len < best->len) { best = &c_zz; *chosen_enc = NQSV_ENC_ZIGZAG_BITPACK; }
    if (c_dl.len < best->len) { best = &c_dl; *chosen_enc = NQSV_ENC_DELTA_BITPACK; }
    if (c_dod.len > 0 && c_dod.len < best->len) { best = &c_dod; *chosen_enc = NQSV_ENC_DOD_BITPACK; }
    if (c_rle.len < best->len) { best = &c_rle; *chosen_enc = NQSV_ENC_RLE; }
    if (c_sp.len > 0 && c_sp.len < best->len) { best = &c_sp; *chosen_enc = NQSV_ENC_SPARSE_IDX; }
    if (c_raw.len > 0 && c_raw.len < best->len) { best = &c_raw; *chosen_enc = NQSV_ENC_RAW; }

    bb_push_bytes(out, best->data, best->len);
    free(tmp);
    bb_free(&c_bp); bb_free(&c_zz); bb_free(&c_dl); bb_free(&c_dod);
    bb_free(&c_rle); bb_free(&c_sp); bb_free(&c_raw);
}

static void encode_f64_col(const double *vals, size_t n, int quality, BBuf *out, uint8_t *chosen_enc) {
    /* Candidate 1: CONSTANT */
    uint64_t u0; memcpy(&u0, &vals[0], 8);
    int all_same = 1;
    for (size_t i = 1; i < n; ++i) {
        uint64_t ui; memcpy(&ui, &vals[i], 8);
        if (ui != u0) { all_same = 0; break; }
    }
    if (all_same) {
        *chosen_enc = NQSV_ENC_CONSTANT;
        bb_push_u8(out, NQSV_ENC_CONSTANT);
        bb_push_u64(out, u0);
        return;
    }

    /* Candidate 2: Gorilla-style XOR lossless (submode = 0) */
    BBuf c_xor; bb_init(&c_xor, n * 4 + 32);
    bb_push_u8(&c_xor, NQSV_ENC_FLOAT_XOR);
    bb_push_u8(&c_xor, 0); /* XOR */
    bb_push_u64(&c_xor, u0);
    uint64_t prev = u0;
    for (size_t i = 1; i < n; ++i) {
        uint64_t ui; memcpy(&ui, &vals[i], 8);
        uint64_t x = ui ^ prev;
        if (x == 0) {
            bb_push_u8(&c_xor, 0);
        } else {
            uint8_t lead = 0, trail = 0;
            for (int b = 7; b >= 0; --b) if (((x >> (b * 8)) & 0xFFU) == 0) lead++; else break;
            for (int b = 0; b < 8; ++b) if (((x >> (b * 8)) & 0xFFU) == 0) trail++; else break;
            if (lead + trail >= 8) trail = 0;
            uint8_t k = (uint8_t)(8 - lead - trail);
            uint8_t tag = (uint8_t)((trail << 4) | k);
            bb_push_u8(&c_xor, tag);
            for (uint8_t b = 0; b < k; ++b) bb_push_u8(&c_xor, (uint8_t)((x >> ((trail + b) * 8)) & 0xFFU));
        }
        prev = ui;
    }

    /* Candidate 3: Byte-Stream Split + Brotli/Zstd (submode = 1) */
    BBuf c_bss; bb_init(&c_bss, n * 4 + 64);
    uint8_t *split = (uint8_t *)malloc(n * 8);
    for (size_t i = 0; i < n; ++i) {
        uint64_t ui; memcpy(&ui, &vals[i], 8);
        for (size_t b = 0; b < 8; ++b) split[b * n + i] = (uint8_t)((ui >> (b * 8)) & 0xFFU);
    }
    bb_push_u8(&c_bss, NQSV_ENC_FLOAT_XOR);
    bb_push_u8(&c_bss, 1); /* BSS + compressed */
    compress_best(split, n * 8, quality, &c_bss);
    free(split);

    /* Candidate 4: RAW */
    size_t raw_sz = 1 + n * 8;
    if (c_bss.len <= c_xor.len && c_bss.len < raw_sz) {
        *chosen_enc = NQSV_ENC_FLOAT_XOR;
        bb_push_bytes(out, c_bss.data, c_bss.len);
    } else if (c_xor.len < raw_sz) {
        *chosen_enc = NQSV_ENC_FLOAT_XOR;
        bb_push_bytes(out, c_xor.data, c_xor.len);
    } else {
        *chosen_enc = NQSV_ENC_RAW;
        bb_push_u8(out, NQSV_ENC_RAW);
        bb_push_bytes(out, vals, n * 8);
    }
    bb_free(&c_xor); bb_free(&c_bss);
}

static size_t common_prefix_len(const char *a, uint32_t al, const char *b, uint32_t bl) {
    uint32_t m = al < bl ? al : bl;
    uint32_t i = 0;
    while (i < m && a[i] == b[i]) ++i;
    return i;
}

static void encode_str_col(const char *const *strs, const uint32_t *opt_lens, size_t n,
                           int quality, BBuf *dict_section, BBuf *payload_out, uint8_t *chosen_enc) {
    uint32_t *lens = (uint32_t *)malloc(n * sizeof(uint32_t));
    size_t total_raw_chars = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t l = opt_lens ? opt_lens[i] : (strs[i] ? (uint32_t)strlen(strs[i]) : 0);
        lens[i] = l;
        total_raw_chars += l;
    }

    /* Candidate 1: CONSTANT */
    int all_same = 1;
    const char *s0 = strs[0] ? strs[0] : "";
    for (size_t i = 1; i < n; ++i) {
        const char *si = strs[i] ? strs[i] : "";
        if (lens[i] != lens[0] || (lens[0] > 0 && memcmp(si, s0, lens[0]) != 0)) { all_same = 0; break; }
    }
    if (all_same) {
        *chosen_enc = NQSV_ENC_CONSTANT;
        bb_push_u8(payload_out, NQSV_ENC_CONSTANT);
        bb_push_uvarint(payload_out, lens[0]);
        bb_push_bytes(payload_out, s0, lens[0]);
        free(lens);
        return;
    }

    /* Candidate 2: DICT_BITPACK (try dictionary up to 65536 unique items) */
    StrDict dict; sdict_init(&dict);
    uint32_t *ids = (uint32_t *)malloc(n * sizeof(uint32_t));
    int dict_ok = 1;
    uint32_t max_d = (n <= 65536) ? (uint32_t)n : 65536U;
    if (max_d > 16384 && n > 32768) max_d = (uint32_t)(n / 2);
    for (size_t i = 0; i < n; ++i) {
        if (sdict_intern(&dict, strs[i] ? strs[i] : "", lens[i], max_d, &ids[i]) != 0) {
            dict_ok = 0; break;
        }
    }

    BBuf c_dict_pay; bb_init(&c_dict_pay, 256);
    BBuf c_dict_meta; bb_init(&c_dict_meta, 256);
    if (dict_ok && dict.count > 0) {
        uint8_t bw = bits_required(dict.count - 1);
        /* Dictionary bytes go into 0x201 section; main payload carries only bit-packed indices! */
        uint64_t dict_off = (uint64_t)dict_section->len;
        bb_push_uvarint(&c_dict_meta, dict.count);
        for (uint32_t k = 0; k < dict.count; ++k) {
            bb_push_uvarint(&c_dict_meta, dict.lens[k]);
            bb_push_bytes(&c_dict_meta, dict.items[k], dict.lens[k]);
        }
        bb_push_u8(&c_dict_pay, NQSV_ENC_DICT_BITPACK);
        bb_push_uvarint(&c_dict_pay, dict_off);
        bb_push_u8(&c_dict_pay, bw);
        uint64_t *id64 = (uint64_t *)malloc(n * sizeof(uint64_t));
        for (size_t i = 0; i < n; ++i) id64[i] = ids[i];
        bitpack_u64(id64, n, bw, &c_dict_pay);
        free(id64);
    }
    free(ids);

    /* Candidate 3: PREFIX_STR (helpful for sorted URLs/paths/codes) */
    BBuf c_pref; bb_init(&c_pref, total_raw_chars / 2 + 64);
    if (n <= 262144 && total_raw_chars <= 32 * 1024 * 1024) {
        BBuf raw_pref; bb_init(&raw_pref, total_raw_chars / 2 + 64);
        const char *prev_s = ""; uint32_t prev_l = 0;
        for (size_t i = 0; i < n; ++i) {
            const char *si = strs[i] ? strs[i] : "";
            size_t cp = common_prefix_len(prev_s, prev_l, si, lens[i]);
            bb_push_uvarint(&raw_pref, cp);
            bb_push_uvarint(&raw_pref, lens[i] - cp);
            bb_push_bytes(&raw_pref, si + cp, lens[i] - cp);
            prev_s = si; prev_l = lens[i];
        }
        bb_push_u8(&c_pref, NQSV_ENC_PREFIX_STR);
        if (raw_pref.len > 128) {
            bb_push_u8(&c_pref, 1); /* compressed prefix stream */
            compress_best(raw_pref.data, raw_pref.len, quality, &c_pref);
        } else {
            bb_push_u8(&c_pref, 0);
            bb_push_bytes(&c_pref, raw_pref.data, raw_pref.len);
        }
        bb_free(&raw_pref);
    }

    /* Candidate 4: TEXT_COMPRESSED (Zstd/Brotli over framed strings) */
    BBuf c_txt; bb_init(&c_txt, total_raw_chars + 64);
    {
        BBuf raw_txt; bb_init(&raw_txt, total_raw_chars + n * 2);
        for (size_t i = 0; i < n; ++i) {
            bb_push_uvarint(&raw_txt, lens[i]);
            bb_push_bytes(&raw_txt, strs[i] ? strs[i] : "", lens[i]);
        }
        bb_push_u8(&c_txt, NQSV_ENC_TEXT_COMPRESSED);
        compress_best(raw_txt.data, raw_txt.len, quality, &c_txt);
        bb_free(&raw_txt);
    }

    /* Candidate 5: TEMPLATE_ROW (common prefix+suffix wrapping variable middle) */
    BBuf c_tpl; bb_init(&c_tpl, 256);
    if (n >= 4 && lens[0] >= 6) {
        size_t cp = lens[0];
        for (size_t i = 1; i < n && cp > 0; ++i) {
            size_t c = common_prefix_len(s0, (uint32_t)cp, strs[i] ? strs[i] : "", lens[i]);
            if (c < cp) cp = c;
        }
        size_t cs = lens[0] - cp;
        for (size_t i = 1; i < n && cs > 0; ++i) {
            const char *si = strs[i] ? strs[i] : "";
            size_t k = 0;
            while (k < cs && lens[i] > cp + k && si[lens[i] - 1 - k] == s0[lens[0] - 1 - k]) ++k;
            cs = k;
        }
        if (cp + cs >= 4) {
            BBuf slots; bb_init(&slots, total_raw_chars / 2 + 64);
            for (size_t i = 0; i < n; ++i) {
                const char *si = strs[i] ? strs[i] : "";
                size_t mid = lens[i] - cp - cs;
                bb_push_uvarint(&slots, mid);
                bb_push_bytes(&slots, si + cp, mid);
            }
            bb_push_u8(&c_tpl, NQSV_ENC_TEMPLATE_ROW);
            bb_push_uvarint(&c_tpl, cp);
            bb_push_bytes(&c_tpl, s0, cp);
            bb_push_uvarint(&c_tpl, cs);
            bb_push_bytes(&c_tpl, s0 + lens[0] - cs, cs);
            compress_best(slots.data, slots.len, quality, &c_tpl);
            bb_free(&slots);
        }
    }

    /* Pick smallest candidate! Note: if DICT_BITPACK has very small cardinality (<= 256)
       always compare total cost vs TEXT_COMPRESSED, giving preference to DICT_BITPACK when dict<=256
       so payload stays sub-byte (e.g. 2 bits/row for 4 names)! */
    size_t dict_total = (dict_ok && dict.count > 0) ? (c_dict_pay.len + c_dict_meta.len) : SIZE_MAX;
    size_t txt_sz = c_txt.len;
    size_t pref_sz = c_pref.len ? c_pref.len : SIZE_MAX;
    size_t tpl_sz = c_tpl.len ? c_tpl.len : SIZE_MAX;

    if (dict_ok && dict.count <= 256 && c_dict_pay.len > 0 && c_dict_pay.len <= txt_sz * 2 + 64) {
        *chosen_enc = NQSV_ENC_DICT_BITPACK;
        bb_push_bytes(dict_section, c_dict_meta.data, c_dict_meta.len);
        bb_push_bytes(payload_out, c_dict_pay.data, c_dict_pay.len);
    } else if (dict_total <= txt_sz && dict_total <= pref_sz && dict_total <= tpl_sz) {
        *chosen_enc = NQSV_ENC_DICT_BITPACK;
        bb_push_bytes(dict_section, c_dict_meta.data, c_dict_meta.len);
        bb_push_bytes(payload_out, c_dict_pay.data, c_dict_pay.len);
    } else if (tpl_sz < txt_sz && tpl_sz <= pref_sz) {
        *chosen_enc = NQSV_ENC_TEMPLATE_ROW;
        bb_push_bytes(payload_out, c_tpl.data, c_tpl.len);
    } else if (pref_sz < txt_sz) {
        *chosen_enc = NQSV_ENC_PREFIX_STR;
        bb_push_bytes(payload_out, c_pref.data, c_pref.len);
    } else {
        *chosen_enc = NQSV_ENC_TEXT_COMPRESSED;
        bb_push_bytes(payload_out, c_txt.data, c_txt.len);
    }

    sdict_free(&dict);
    bb_free(&c_dict_pay); bb_free(&c_dict_meta); bb_free(&c_pref); bb_free(&c_txt); bb_free(&c_tpl);
    free(lens);
}

/* =========================================================================
 * NQSVB001 / NQSVB002 / NQSVBE01 Top-Level Encoder
 * ========================================================================= */
static const char *col_type_str(nqsv_col_type_t t) {
    switch (t) {
        case NQSV_COL_STR: return "str"; case NQSV_COL_BOOL: return "bool";
        case NQSV_COL_I64: return "i64"; case NQSV_COL_U64: return "u64";
        case NQSV_COL_F64: return "f64"; case NQSV_COL_F32: return "f32";
        case NQSV_COL_I32: return "i32"; case NQSV_COL_U32: return "u32";
    }
    return "str";
}

static int effort_quality(nqsvbe_effort_t effort) {
    switch (effort) {
        case NQSVBE_EFFORT_FAST: return 1;
        case NQSVBE_EFFORT_BALANCED: return 6;
        case NQSVBE_EFFORT_HIGH: return 8;
        case NQSVBE_EFFORT_ULTRA: return 10;
        case NQSVBE_EFFORT_EXTREME: return 11;
        default: return 6;
    }
}

int nqsvbe_encode_columns_ex(
    const nqsv_column_input_t *cols,
    size_t ncols,
    size_t nrows,
    size_t block_rows,
    int mode,
    nqsvbe_effort_t effort,
    uint8_t **out_buf,
    size_t *out_len,
    nqsvbe_stats_t *out_stats)
{
    if (!cols || ncols == 0 || !out_buf || !out_len) return -1;
    if (effort < NQSVBE_EFFORT_FAST || effort > NQSVBE_EFFORT_EXTREME)
        effort = NQSVBE_EFFORT_BALANCED;
    int quality = effort_quality(effort);
    if (block_rows == 0) block_rows = 65536;
    if (block_rows > 1000000 && mode == NQSV_BIN_NQSVBE01) block_rows = 1000000;

    if (mode == NQSV_BIN_NQSVB001) {
        /* Legacy fixed-width NQSVB001 compat (compatible with NQONL/native/nqsv.cpp) */
        BBuf schema; bb_init(&schema, 256);
        bb_push_bytes(&schema, "[", 1);
        for (size_t c = 0; c < ncols; ++c) {
            if (c) bb_push_bytes(&schema, ",", 1);
            const char *tname = col_type_str(cols[c].type);
            if (cols[c].type == NQSV_COL_I64 || cols[c].type == NQSV_COL_U64) tname = "u32";
            char tmp[256];
            int k = snprintf(tmp, sizeof(tmp), "{\"name\":\"%s\",\"type\":\"%s\",\"nullable\":%s}",
                             cols[c].name, tname, cols[c].nullable ? "true" : "false");
            bb_push_bytes(&schema, tmp, (size_t)k);
        }
        bb_push_bytes(&schema, "]", 1);

        BBuf out; bb_init(&out, nrows * ncols * 4 + schema.len + 64);
        bb_push_bytes(&out, "NQSVB001", 8);
        bb_push_u32(&out, (uint32_t)schema.len);
        bb_push_bytes(&out, schema.data, schema.len);
        size_t payload_bytes = 0;

        size_t br = block_rows > 65536 ? 65536 : block_rows;
        for (size_t off = 0; off < nrows; off += br) {
            size_t cnt = (nrows - off < br) ? (nrows - off) : br;
            BBuf fr; bb_init(&fr, cnt * ncols * 4 + 64);
            bb_push_u32(&fr, (uint32_t)cnt);
            size_t bits = (cnt + 7) / 8;
            for (size_t c = 0; c < ncols; ++c) {
                if (cols[c].nullable) {
                    size_t at = fr.len; bb_grow(&fr, bits); fr.len += bits;
                    if (cols[c].validity_bits) {
                        memset(fr.data + at, 0, bits);
                        for (size_t i = 0; i < cnt; ++i) {
                            size_t r = off + i;
                            if ((cols[c].validity_bits[r >> 3] >> (r & 7)) & 1)
                                fr.data[at + (i >> 3)] |= (uint8_t)(1U << (i & 7));
                        }
                    } else memset(fr.data + at, 0xFF, bits);
                }
                if (cols[c].type == NQSV_COL_BOOL) {
                    size_t at = fr.len; bb_grow(&fr, bits); fr.len += bits;
                    memset(fr.data + at, 0, bits);
                    for (size_t i = 0; i < cnt; ++i)
                        if (cols[c].bool_data[off + i]) fr.data[at + (i >> 3)] |= (uint8_t)(1U << (i & 7));
                } else if (cols[c].type == NQSV_COL_STR) {
                    for (size_t i = 0; i < cnt; ++i) {
                        const char *s = cols[c].str_data[off + i];
                        uint32_t sl = cols[c].str_lens ? cols[c].str_lens[off + i] : (s ? (uint32_t)strlen(s) : 0);
                        bb_push_u32(&fr, sl);
                        bb_push_bytes(&fr, s, sl);
                    }
                } else if (cols[c].type == NQSV_COL_F64) {
                    for (size_t i = 0; i < cnt; ++i) {
                        uint64_t x; memcpy(&x, &cols[c].f64_data[off + i], 8); bb_push_u64(&fr, x);
                    }
                } else if (cols[c].type == NQSV_COL_F32) {
                    for (size_t i = 0; i < cnt; ++i) {
                        float f = (float)cols[c].f64_data[off + i];
                        uint32_t x; memcpy(&x, &f, 4); bb_push_u32(&fr, x);
                    }
                } else {
                    for (size_t i = 0; i < cnt; ++i) {
                        int64_t iv = cols[c].i64_data ? cols[c].i64_data[off + i] : (int64_t)cols[c].u64_data[off + i];
                        bb_push_u32(&fr, (uint32_t)iv);
                    }
                }
            }
            bb_push_u32(&out, (uint32_t)fr.len);
            bb_push_bytes(&out, fr.data, fr.len);
            payload_bytes += fr.len;
            bb_free(&fr);
        }
        if (out_stats) {
            memset(out_stats, 0, sizeof(*out_stats));
            out_stats->format_version = 1; out_stats->row_count = nrows; out_stats->col_count = (uint32_t)ncols;
            out_stats->total_bytes = out.len; out_stats->payload_bytes = payload_bytes;
            out_stats->header_bytes = 12; out_stats->schema_bytes = schema.len;
            out_stats->hw_caps = nqsvbe_detect_hw();
        }
        bb_free(&schema);
        *out_buf = out.data; *out_len = out.len;
        return 0;
    }

    /* Build Schema section (0x200), Dictionary section (0x201), Block Index (0x202), Payload (0x203), SHA-256 (0x204) */
    BBuf sec_dict; bb_init(&sec_dict, 4096);
    BBuf sec_index; bb_init(&sec_index, 1024);
    BBuf sec_payload; bb_init(&sec_payload, nrows * 2 + 1024);

    size_t num_blocks = (nrows == 0) ? 0 : (nrows + block_rows - 1) / block_rows;
    bb_push_u32(&sec_index, (uint32_t)num_blocks);

    uint8_t chosen_col_enc[64];
    int64_t g_min[64], g_max[64];
    uint64_t g_nulls[64];
    for (size_t c = 0; c < ncols && c < 64; ++c) {
        chosen_col_enc[c] = 0; g_min[c] = INT64_MAX; g_max[c] = INT64_MIN; g_nulls[c] = 0;
    }

    int64_t *scratch_i64 = (int64_t *)malloc((block_rows < nrows ? block_rows : nrows ? nrows : 1) * sizeof(int64_t));
    uint8_t *scratch_valid = (uint8_t *)malloc((block_rows + 7) / 8 + 8);

    for (size_t bi = 0; bi < num_blocks; ++bi) {
        size_t off = bi * block_rows;
        size_t cnt = (nrows - off < block_rows) ? (nrows - off) : block_rows;
        uint64_t blk_pay_off = (uint64_t)sec_payload.len;
        BBuf blk; bb_init(&blk, cnt + 256);

        for (size_t c = 0; c < ncols; ++c) {
            uint64_t ncnt = 0;
            if (cols[c].nullable && cols[c].validity_bits) {
                size_t nb = (cnt + 7) / 8;
                memset(scratch_valid, 0, nb);
                for (size_t i = 0; i < cnt; ++i) {
                    size_t r = off + i;
                    if ((cols[c].validity_bits[r >> 3] >> (r & 7)) & 1)
                        scratch_valid[i >> 3] |= (uint8_t)(1U << (i & 7));
                }
                encode_validity(scratch_valid, cnt, &blk, &ncnt);
            } else {
                bb_push_u8(&blk, 0); /* NULL_NONE */
            }
            if (c < 64) g_nulls[c] += ncnt;

            uint8_t enc = 0;
            if (cols[c].type == NQSV_COL_BOOL) {
                encode_bool_col(cols[c].bool_data + off, cnt, &blk, &enc);
            } else if (cols[c].type == NQSV_COL_STR) {
                const uint32_t *sl = cols[c].str_lens ? (cols[c].str_lens + off) : NULL;
                encode_str_col(cols[c].str_data + off, sl, cnt, quality, &sec_dict, &blk, &enc);
            } else if (cols[c].type == NQSV_COL_F64 || cols[c].type == NQSV_COL_F32) {
                encode_f64_col(cols[c].f64_data + off, cnt, quality, &blk, &enc);
            } else {
                const int64_t *src = cols[c].i64_data ? (cols[c].i64_data + off) : NULL;
                if (!src) {
                    for (size_t i = 0; i < cnt; ++i) scratch_i64[i] = (int64_t)cols[c].u64_data[off + i];
                    src = scratch_i64;
                }
                int64_t bmn = 0, bmx = 0;
                encode_i64_col(src, cnt, cols[c].type == NQSV_COL_U64 || cols[c].type == NQSV_COL_U32, &blk, &enc, &bmn, &bmx);
                if (c < 64) { if (bmn < g_min[c]) g_min[c] = bmn; if (bmx > g_max[c]) g_max[c] = bmx; }
            }
            if (c < 64) chosen_col_enc[c] = enc;
        }

        uint64_t blk_hash = fnv1a_64(blk.data, blk.len);
        bb_push_u64(&sec_index, (uint64_t)off);
        bb_push_u32(&sec_index, (uint32_t)cnt);
        bb_push_u64(&sec_index, blk_pay_off);
        bb_push_u32(&sec_index, (uint32_t)blk.len);
        bb_push_u64(&sec_index, blk_hash);
        for (size_t c = 0; c < ncols; ++c) bb_push_u8(&sec_index, c < 64 ? chosen_col_enc[c] : 0);

        bb_push_bytes(&sec_payload, blk.data, blk.len);
        bb_free(&blk);
    }
    free(scratch_i64);
    free(scratch_valid);

    BBuf sec_schema; bb_init(&sec_schema, 512);
    bb_push_bytes(&sec_schema, mode == NQSV_BIN_NQSVB002 ? "NQSVB002" : "NQSVBE01", 8);
    bb_push_u64(&sec_schema, (uint64_t)nrows);
    bb_push_u32(&sec_schema, (uint32_t)block_rows);
    bb_push_u16(&sec_schema, (uint16_t)ncols);
    bb_push_u16(&sec_schema, (uint16_t)mode);
    for (size_t c = 0; c < ncols; ++c) {
        size_t nl = strlen(cols[c].name);
        bb_push_u16(&sec_schema, (uint16_t)nl);
        bb_push_bytes(&sec_schema, cols[c].name, nl);
        bb_push_u8(&sec_schema, (uint8_t)cols[c].type);
        bb_push_u8(&sec_schema, cols[c].nullable);
        bb_push_u8(&sec_schema, c < 64 ? chosen_col_enc[c] : 0);
        bb_push_u64(&sec_schema, c < 64 ? (uint64_t)g_min[c] : 0);
        bb_push_u64(&sec_schema, c < 64 ? (uint64_t)g_max[c] : 0);
        bb_push_u64(&sec_schema, c < 64 ? g_nulls[c] : 0);
    }

    if (mode == NQSV_BIN_NQSVB002) {
        /* Compact NQSVB002 container: "NQSVB002" + schema_len + dict_len + idx_len + sections */
        BBuf out; bb_init(&out, 64 + sec_schema.len + sec_dict.len + sec_index.len + sec_payload.len);
        bb_push_bytes(&out, "NQSVB002", 8);
        bb_push_u32(&out, (uint32_t)sec_schema.len);
        bb_push_u32(&out, (uint32_t)sec_dict.len);
        bb_push_u32(&out, (uint32_t)sec_index.len);
        bb_push_u64(&out, (uint64_t)sec_payload.len);
        bb_push_bytes(&out, sec_schema.data, sec_schema.len);
        bb_push_bytes(&out, sec_dict.data, sec_dict.len);
        bb_push_bytes(&out, sec_index.data, sec_index.len);
        bb_push_bytes(&out, sec_payload.data, sec_payload.len);
        if (out_stats) {
            memset(out_stats, 0, sizeof(*out_stats));
            out_stats->format_version = 2; out_stats->row_count = nrows; out_stats->col_count = (uint32_t)ncols;
            out_stats->block_count = (uint32_t)num_blocks; out_stats->total_bytes = out.len;
            out_stats->header_bytes = 28; out_stats->schema_bytes = sec_schema.len;
            out_stats->dict_bytes = sec_dict.len; out_stats->index_bytes = sec_index.len;
            out_stats->payload_bytes = sec_payload.len; out_stats->hw_caps = nqsvbe_detect_hw();
            memcpy(out_stats->col_encodings, chosen_col_enc, ncols < 64 ? ncols : 64);
        }
        bb_free(&sec_schema); bb_free(&sec_dict); bb_free(&sec_index); bb_free(&sec_payload);
        *out_buf = out.data; *out_len = out.len;
        return 0;
    }

    /* NQSVBE01 wrapped in canonical 64-byte NQNX G1 binary container! */
    const uint32_t sec_cnt = 5;
    const uint64_t dir_off = 64;
    const uint64_t dir_bytes = sec_cnt * 32;
    const uint64_t pay_off = dir_off + dir_bytes; /* 64 + 160 = 224 (already 8-byte aligned) */

    uint64_t o0 = pay_off;
    uint64_t o1 = (o0 + sec_schema.len + 7) & ~(uint64_t)7;
    uint64_t o2 = (o1 + sec_dict.len + 7) & ~(uint64_t)7;
    uint64_t o3 = (o2 + sec_index.len + 7) & ~(uint64_t)7;
    uint64_t o4 = (o3 + sec_payload.len + 7) & ~(uint64_t)7;
    uint64_t total_len = o4 + 32;

    uint8_t *out = (uint8_t *)calloc(1, (size_t)total_len);
    if (!out) {
        bb_free(&sec_schema); bb_free(&sec_dict); bb_free(&sec_index); bb_free(&sec_payload);
        return -1;
    }
    /* NQNX G1 64-byte header */
    memcpy(out, "NQNX", 4);
    wr16(out + 4, 1);              /* version = 1 */
    wr16(out + 6, 64);             /* header size = 64 */
    wr32(out + 8, 1);              /* flags: bit 0 = SHA-256 section present */
    wr16(out + 12, 256);           /* container_kind = 256 */
    wr16(out + 14, 1);             /* abi_version = 1 */
    wr32(out + 16, 0x4E515345U);   /* schema_id = "NQSE" */
    wr32(out + 20, sec_cnt);
    wr64(out + 24, dir_off);
    wr64(out + 32, dir_bytes);
    wr64(out + 40, pay_off);
    wr64(out + 48, total_len - pay_off);

    /* Directory entries: kind(u16), flags(u16), align(u32), offset(u64), size(u64), raw_size(u64) */
    uint8_t *d = out + dir_off;
    wr16(d+0,  0x200); wr32(d+4,  8); wr64(d+8,  o0); wr64(d+16, sec_schema.len);  wr64(d+24, sec_schema.len);
    wr16(d+32, 0x201); wr32(d+36, 8); wr64(d+40, o1); wr64(d+48, sec_dict.len);    wr64(d+56, sec_dict.len);
    wr16(d+64, 0x202); wr32(d+68, 8); wr64(d+72, o2); wr64(d+80, sec_index.len);   wr64(d+88, sec_index.len);
    wr16(d+96, 0x203); wr32(d+100,8); wr64(d+104,o3); wr64(d+112,sec_payload.len); wr64(d+120,sec_payload.len);
    wr16(d+128,0x204); wr32(d+132,8); wr64(d+136,o4); wr64(d+144,32);              wr64(d+152,32);

    if (sec_schema.len)  memcpy(out + o0, sec_schema.data, sec_schema.len);
    if (sec_dict.len)    memcpy(out + o1, sec_dict.data, sec_dict.len);
    if (sec_index.len)   memcpy(out + o2, sec_index.data, sec_index.len);
    if (sec_payload.len) memcpy(out + o3, sec_payload.data, sec_payload.len);

    sha256_bytes(out + pay_off, (size_t)(o4 - pay_off), out + o4);
    wr64(out + 56, fnv1a_64(out + pay_off, (size_t)(total_len - pay_off)));

    if (out_stats) {
        memset(out_stats, 0, sizeof(*out_stats));
        out_stats->format_version = 3;
        out_stats->container_kind = 256;
        out_stats->schema_id = 0x4E515345U;
        out_stats->row_count = nrows;
        out_stats->col_count = (uint32_t)ncols;
        out_stats->block_count = (uint32_t)num_blocks;
        out_stats->total_bytes = total_len;
        out_stats->header_bytes = 64 + dir_bytes;
        out_stats->schema_bytes = sec_schema.len;
        out_stats->dict_bytes = sec_dict.len;
        out_stats->index_bytes = sec_index.len;
        out_stats->checksum_bytes = 32;
        out_stats->payload_bytes = sec_payload.len;
        out_stats->hw_caps = nqsvbe_detect_hw();
            out_stats->compression_effort = (uint8_t)effort;
        for (size_t c = 0; c < ncols && c < 64; ++c) {
            out_stats->col_encodings[c] = chosen_col_enc[c];
            out_stats->col_min_i64[c] = g_min[c];
            out_stats->col_max_i64[c] = g_max[c];
            out_stats->col_nulls[c] = g_nulls[c];
        }
    }

    bb_free(&sec_schema); bb_free(&sec_dict); bb_free(&sec_index); bb_free(&sec_payload);
    *out_buf = out; *out_len = (size_t)total_len;
    return 0;
}

int nqsvbe_encode_columns(
    const nqsv_column_input_t *cols,
    size_t ncols,
    size_t nrows,
    size_t block_rows,
    int mode,
    uint8_t **out_buf,
    size_t *out_len,
    nqsvbe_stats_t *out_stats)
{
    return nqsvbe_encode_columns_ex(cols, ncols, nrows, block_rows, mode,
                                    NQSVBE_EFFORT_BALANCED, out_buf, out_len, out_stats);
}

/* =========================================================================
 * NQSVB002 & NQSVBE01 Container Parsing & Direct NANAA Decoding
 * ========================================================================= */
typedef struct {
    nqsv_col_type_t type;
    uint8_t nullable;
    uint8_t enc;
    int64_t mn, mx;
    uint64_t nulls;
} DecColSchema;

typedef struct {
    uint64_t first_row;
    uint32_t row_count;
    uint64_t pay_off;
    uint32_t pay_len;
    uint64_t hash;
} DecBlockEntry;

typedef struct {
    uint32_t format_version;
    uint64_t row_count;
    uint32_t block_rows;
    uint32_t ncols;
    DecColSchema *cols;
    const uint8_t *dict_ptr;
    size_t dict_len;
    const uint8_t *pay_ptr;
    size_t pay_len;
    DecBlockEntry *blocks;
    uint32_t num_blocks;
} DecView;

static int parse_container_view(const uint8_t *buf, size_t len, DecView *v) {
    memset(v, 0, sizeof(*v));
    const uint8_t *sch_p = NULL; size_t sch_l = 0;
    const uint8_t *idx_p = NULL; size_t idx_l = 0;

    if (len >= 64 && memcmp(buf, "NQNX", 4) == 0 && rd32(buf + 16) == 0x4E515345U) {
        uint16_t ver = rd16(buf + 4), hdr_sz = rd16(buf + 6);
        uint32_t sec_cnt = rd32(buf + 20);
        uint64_t dir_off = rd64(buf + 24), dir_bytes = rd64(buf + 32);
        uint64_t pay_off = rd64(buf + 40), pay_bytes = rd64(buf + 48);
        uint64_t exp_fnv = rd64(buf + 56);
        if (ver != 1 || hdr_sz != 64 || dir_off != 64 || dir_bytes != (uint64_t)sec_cnt * 32) return -1;
        if (pay_off + pay_bytes > len) return -1;
        if (fnv1a_64(buf + pay_off, (size_t)pay_bytes) != exp_fnv) return -1;

        const uint8_t *sha_p = NULL; uint64_t sha_off = 0;
        for (uint32_t i = 0; i < sec_cnt; ++i) {
            const uint8_t *e = buf + dir_off + i * 32;
            uint16_t kind = rd16(e);
            uint64_t off = rd64(e + 8), sz = rd64(e + 16);
            if (off + sz > len) return -1;
            if (kind == 0x200) { sch_p = buf + off; sch_l = (size_t)sz; }
            else if (kind == 0x201) { v->dict_ptr = buf + off; v->dict_len = (size_t)sz; }
            else if (kind == 0x202) { idx_p = buf + off; idx_l = (size_t)sz; }
            else if (kind == 0x203) { v->pay_ptr = buf + off; v->pay_len = (size_t)sz; }
            else if (kind == 0x204 && sz == 32) { sha_p = buf + off; sha_off = off; }
        }
        if (sha_p && sha_off >= pay_off) {
            uint8_t digest[32];
            sha256_bytes(buf + pay_off, (size_t)(sha_off - pay_off), digest);
            if (memcmp(digest, sha_p, 32) != 0) return -1;
        }
        v->format_version = 3;
    } else if (len >= 28 && memcmp(buf, "NQSVB002", 8) == 0) {
        uint32_t sl = rd32(buf + 8), dl = rd32(buf + 12), il = rd32(buf + 16);
        uint64_t pl = rd64(buf + 20);
        if (28ULL + sl + dl + il + pl > len) return -1;
        sch_p = buf + 28; sch_l = sl;
        v->dict_ptr = sch_p + sl; v->dict_len = dl;
        idx_p = v->dict_ptr + dl; idx_l = il;
        v->pay_ptr = idx_p + il; v->pay_len = (size_t)pl;
        v->format_version = 2;
    } else {
        return -1;
    }

    if (!sch_p || sch_l < 24 || memcmp(sch_p, v->format_version == 2 ? "NQSVB002" : "NQSVBE01", 8) != 0) return -1;
    const uint8_t *p = sch_p + 8, *end = sch_p + sch_l;
    v->row_count = rd64(p); p += 8;
    v->block_rows = rd32(p); p += 4;
    v->ncols = rd16(p); p += 2;
    p += 2; /* flags */
    v->cols = (DecColSchema *)calloc(v->ncols, sizeof(DecColSchema));
    for (uint32_t c = 0; c < v->ncols; ++c) {
        if (p + 2 > end) { free(v->cols); v->cols = NULL; return -1; }
        uint16_t nl = rd16(p); p += 2;
        if (p + nl + 27 > end) { free(v->cols); v->cols = NULL; return -1; }
        p += nl;
        v->cols[c].type = (nqsv_col_type_t)*p++;
        v->cols[c].nullable = *p++;
        v->cols[c].enc = *p++;
        v->cols[c].mn = (int64_t)rd64(p); p += 8;
        v->cols[c].mx = (int64_t)rd64(p); p += 8;
        v->cols[c].nulls = rd64(p); p += 8;
    }

    if (!idx_p || idx_l < 4) { free(v->cols); v->cols = NULL; return -1; }
    const uint8_t *ip = idx_p, *iend = idx_p + idx_l;
    v->num_blocks = rd32(ip); ip += 4;
    if ((uint64_t)v->num_blocks * (32ULL + v->ncols) > (uint64_t)(iend - ip)) { free(v->cols); v->cols = NULL; return -1; }
    v->blocks = (DecBlockEntry *)calloc(v->num_blocks ? v->num_blocks : 1, sizeof(DecBlockEntry));
    uint64_t sum_rows = 0;
    for (uint32_t b = 0; b < v->num_blocks; ++b) {
        size_t need = 8 + 4 + 8 + 4 + 8 + v->ncols;
        if ((size_t)(iend - ip) < need) { free(v->cols); free(v->blocks); return -1; }
        v->blocks[b].first_row = rd64(ip); ip += 8;
        v->blocks[b].row_count = rd32(ip); ip += 4;
        v->blocks[b].pay_off = rd64(ip); ip += 8;
        v->blocks[b].pay_len = rd32(ip); ip += 4;
        v->blocks[b].hash = rd64(ip); ip += 8;
        ip += v->ncols;
        if (v->blocks[b].row_count == 0 ||
            v->blocks[b].first_row != sum_rows ||
            v->blocks[b].row_count > v->row_count - sum_rows ||
            v->blocks[b].pay_off + v->blocks[b].pay_len > v->pay_len) {
            free(v->cols); v->cols = NULL;
            free(v->blocks); v->blocks = NULL;
            return -1;
        }
        sum_rows += v->blocks[b].row_count;
    }
    return 0;
}

/* Parse Block Decoder directly into NANAA output buffers! */
static int decode_bool_stream(const uint8_t **p, const uint8_t *end, size_t n, uint8_t *bool_out, uint8_t bitpacked) {
    if (*p >= end) return -1;
    uint8_t enc = *(*p)++;
    if (enc == NQSV_ENC_CONSTANT) {
        if (*p >= end) return -1;
        uint8_t v = *(*p)++ ? 1 : 0;
        if (bool_out) memset(bool_out, bitpacked ? (v ? 0xFF : 0x00) : v, bitpacked ? (n + 7) / 8 : n);
        return 0;
    }
    if (enc == NQSV_ENC_BITPACK) {
        if (*p >= end) return -1;
        uint8_t bw = *(*p)++;
        if (bw != 1) return -1;
        size_t bytes = (n + 7) / 8;
        if ((size_t)(end - *p) < bytes) return -1;
        if (bool_out) {
            if (bitpacked) memcpy(bool_out, *p, bytes);
            else {
                size_t i = 0;
                const uint8_t *src = *p;
                for (; i + 8 <= n; i += 8) {
                    uint8_t byte = src[i >> 3];
                    bool_out[i+0] = (byte >> 0) & 1U; bool_out[i+1] = (byte >> 1) & 1U;
                    bool_out[i+2] = (byte >> 2) & 1U; bool_out[i+3] = (byte >> 3) & 1U;
                    bool_out[i+4] = (byte >> 4) & 1U; bool_out[i+5] = (byte >> 5) & 1U;
                    bool_out[i+6] = (byte >> 6) & 1U; bool_out[i+7] = (byte >> 7) & 1U;
                }
                for (; i < n; ++i) bool_out[i] = (src[i >> 3] >> (i & 7)) & 1U;
            }
        }
        *p += bytes;
        return 0;
    }
    if (enc == NQSV_ENC_RLE) {
        if (*p >= end) return -1;
        uint8_t cur = *(*p)++ ? 1 : 0;
        size_t pos = 0;
        if (bool_out && bitpacked) memset(bool_out, 0, (n + 7) / 8);
        while (pos < n) {
            uint64_t rlen = 0;
            if (rd_uvarint(p, end, &rlen) != 0 || pos + rlen > n) return -1;
            if (bool_out) {
                if (!bitpacked) memset(bool_out + pos, cur, (size_t)rlen);
                else if (cur) for (size_t k = 0; k < rlen; ++k) bool_out[(pos + k) >> 3] |= (uint8_t)(1U << ((pos + k) & 7));
            }
            pos += (size_t)rlen;
            cur ^= 1U;
        }
        return 0;
    }
    if (enc == NQSV_ENC_SPARSE_IDX) {
        if (*p >= end) return -1;
        uint8_t mode = *(*p)++ ? 1 : 0;
        uint8_t minor = mode ^ 1U;
        uint64_t mcnt = 0;
        if (rd_uvarint(p, end, &mcnt) != 0) return -1;
        if (bool_out) memset(bool_out, bitpacked ? (mode ? 0xFF : 0x00) : mode, bitpacked ? (n + 7) / 8 : n);
        size_t pos = 0;
        for (uint64_t k = 0; k < mcnt; ++k) {
            uint64_t d = 0;
            if (rd_uvarint(p, end, &d) != 0) return -1;
            pos += (size_t)d;
            if (pos >= n) return -1;
            if (bool_out) {
                if (!bitpacked) bool_out[pos] = minor;
                else if (minor) bool_out[pos >> 3] |= (uint8_t)(1U << (pos & 7));
                else bool_out[pos >> 3] &= (uint8_t)~(1U << (pos & 7));
            }
        }
        return 0;
    }
    return -1;
}

static int decode_i64_stream(const uint8_t **p, const uint8_t *end, size_t n, int64_t *i64_out, uint64_t *u64_out, nqsvbe_arena_t *arena) {
    if (*p >= end) return -1;
    uint8_t enc = *(*p)++;
    if (enc == NQSV_ENC_CONSTANT) {
        int64_t v = 0;
        if (rd_svarint(p, end, &v) != 0) return -1;
        if (i64_out) for (size_t i = 0; i < n; ++i) i64_out[i] = v;
        if (u64_out) for (size_t i = 0; i < n; ++i) u64_out[i] = (uint64_t)v;
        return 0;
    }
    if (enc == NQSV_ENC_ARITH_SEQ) {
        int64_t start = 0, step = 0;
        if (rd_svarint(p, end, &start) != 0 || rd_svarint(p, end, &step) != 0) return -1;
        if (i64_out) for (size_t i = 0; i < n; ++i) i64_out[i] = start + (int64_t)i * step;
        if (u64_out) for (size_t i = 0; i < n; ++i) u64_out[i] = (uint64_t)(start + (int64_t)i * step);
        return 0;
    }
    if (enc == NQSV_ENC_BITPACK) {
        int64_t mn = 0;
        if (rd_svarint(p, end, &mn) != 0 || *p >= end) return -1;
        uint8_t bw = *(*p)++;
        size_t need = (n * (size_t)bw + 7) / 8;
        if ((size_t)(end - *p) < need) return -1;
        if (i64_out || u64_out) {
            uint64_t *dst = u64_out ? u64_out : (uint64_t *)i64_out;
            if (bitunpack_u64(*p, need, n, bw, dst) != 0) return -1;
            if (mn != 0) for (size_t i = 0; i < n; ++i) dst[i] += (uint64_t)mn;
            if (i64_out && u64_out) memcpy(i64_out, u64_out, n * sizeof(int64_t));
        }
        *p += need;
        return 0;
    }
    if (enc == NQSV_ENC_ZIGZAG_BITPACK) {
        if (*p >= end) return -1;
        uint8_t bw = *(*p)++;
        size_t need = (n * (size_t)bw + 7) / 8;
        if ((size_t)(end - *p) < need) return -1;
        if (i64_out || u64_out) {
            uint64_t *dst = u64_out ? u64_out : (uint64_t *)i64_out;
            if (bitunpack_u64(*p, need, n, bw, dst) != 0) return -1;
            for (size_t i = 0; i < n; ++i) {
                int64_t v = zigzag_dec(dst[i]);
                if (i64_out) i64_out[i] = v;
                if (u64_out) u64_out[i] = (uint64_t)v;
            }
        }
        *p += need;
        return 0;
    }
    if (enc == NQSV_ENC_DELTA_BITPACK) {
        int64_t cur = 0;
        if (rd_svarint(p, end, &cur) != 0 || *p >= end) return -1;
        uint8_t bw = *(*p)++;
        size_t need = ((n > 1 ? n - 1 : 0) * (size_t)bw + 7) / 8;
        if ((size_t)(end - *p) < need) return -1;
        if (i64_out || u64_out) {
            if (i64_out) i64_out[0] = cur;
            if (u64_out) u64_out[0] = (uint64_t)cur;
            if (n > 1) {
                uint64_t *tmp = arena ? (uint64_t *)arena_alloc(arena, (n - 1) * sizeof(uint64_t)) : NULL;
                int own = 0;
                if (!tmp) { tmp = (uint64_t *)malloc((n - 1) * sizeof(uint64_t)); own = 1; }
                bitunpack_u64(*p, need, n - 1, bw, tmp);
                for (size_t i = 1; i < n; ++i) {
                    cur += zigzag_dec(tmp[i - 1]);
                    if (i64_out) i64_out[i] = cur;
                    if (u64_out) u64_out[i] = (uint64_t)cur;
                }
                if (own) free(tmp);
            }
        }
        *p += need;
        return 0;
    }
    if (enc == NQSV_ENC_DOD_BITPACK) {
        int64_t v0 = 0, d1 = 0;
        if (rd_svarint(p, end, &v0) != 0 || rd_svarint(p, end, &d1) != 0 || *p >= end) return -1;
        uint8_t bw = *(*p)++;
        size_t need = ((n > 2 ? n - 2 : 0) * (size_t)bw + 7) / 8;
        if ((size_t)(end - *p) < need) return -1;
        if (i64_out || u64_out) {
            if (i64_out) i64_out[0] = v0;
            if (u64_out) u64_out[0] = (uint64_t)v0;
            if (n > 1) { int64_t v1 = v0 + d1; if (i64_out) i64_out[1] = v1; if (u64_out) u64_out[1] = (uint64_t)v1; }
            if (n > 2) {
                uint64_t *tmp = (uint64_t *)malloc((n - 2) * sizeof(uint64_t));
                bitunpack_u64(*p, need, n - 2, bw, tmp);
                int64_t cur = v0 + d1, prev_d = d1;
                for (size_t i = 2; i < n; ++i) {
                    int64_t d = prev_d + zigzag_dec(tmp[i - 2]);
                    cur += d; prev_d = d;
                    if (i64_out) i64_out[i] = cur;
                    if (u64_out) u64_out[i] = (uint64_t)cur;
                }
                free(tmp);
            }
        }
        *p += need;
        return 0;
    }
    if (enc == NQSV_ENC_RLE) {
        uint64_t runs = 0;
        if (rd_uvarint(p, end, &runs) != 0) return -1;
        size_t pos = 0;
        for (uint64_t r = 0; r < runs; ++r) {
            int64_t val = 0; uint64_t rlen = 0;
            if (rd_svarint(p, end, &val) != 0 || rd_uvarint(p, end, &rlen) != 0 || pos + rlen > n) return -1;
            if (i64_out) for (size_t k = 0; k < rlen; ++k) i64_out[pos + k] = val;
            if (u64_out) for (size_t k = 0; k < rlen; ++k) u64_out[pos + k] = (uint64_t)val;
            pos += (size_t)rlen;
        }
        return (pos == n) ? 0 : -1;
    }
    if (enc == NQSV_ENC_SPARSE_IDX) {
        int64_t mode_v = 0; uint64_t mcnt = 0;
        if (rd_svarint(p, end, &mode_v) != 0 || rd_uvarint(p, end, &mcnt) != 0) return -1;
        if (i64_out) for (size_t i = 0; i < n; ++i) i64_out[i] = mode_v;
        if (u64_out) for (size_t i = 0; i < n; ++i) u64_out[i] = (uint64_t)mode_v;
        size_t pos = 0;
        for (uint64_t k = 0; k < mcnt; ++k) {
            uint64_t d = 0; int64_t v = 0;
            if (rd_uvarint(p, end, &d) != 0 || rd_svarint(p, end, &v) != 0) return -1;
            pos += (size_t)d;
            if (pos >= n) return -1;
            if (i64_out) i64_out[pos] = v;
            if (u64_out) u64_out[pos] = (uint64_t)v;
        }
        return 0;
    }
    if (enc == NQSV_ENC_RAW) {
        size_t bytes = n * 8;
        if ((size_t)(end - *p) < bytes) return -1;
        if (i64_out) memcpy(i64_out, *p, bytes);
        if (u64_out) memcpy(u64_out, *p, bytes);
        *p += bytes;
        return 0;
    }
    return -1;
}

static int decode_f64_stream(const uint8_t **p, const uint8_t *end, size_t n, double *f64_out, float *f32_out) {
    if (*p >= end) return -1;
    uint8_t enc = *(*p)++;
    if (enc == NQSV_ENC_CONSTANT) {
        if ((size_t)(end - *p) < 8) return -1;
        uint64_t u = rd64(*p); *p += 8;
        double d; memcpy(&d, &u, 8);
        if (f64_out) for (size_t i = 0; i < n; ++i) f64_out[i] = d;
        if (f32_out) { float f = (float)d; for (size_t i = 0; i < n; ++i) f32_out[i] = f; }
        return 0;
    }
    if (enc == NQSV_ENC_FLOAT_XOR) {
        if (*p >= end) return -1;
        uint8_t sub = *(*p)++;
        if (sub == 0) {
            if ((size_t)(end - *p) < 8) return -1;
            uint64_t prev = rd64(*p); *p += 8;
            double d; memcpy(&d, &prev, 8);
            if (f64_out) f64_out[0] = d;
            if (f32_out) f32_out[0] = (float)d;
            for (size_t i = 1; i < n; ++i) {
                if (*p >= end) return -1;
                uint8_t tag = *(*p)++;
                uint64_t x = 0;
                if (tag != 0) {
                    uint8_t trail = tag >> 4, k = tag & 0x0FU;
                    if (k > 8 || trail + k > 8 || (size_t)(end - *p) < k) return -1;
                    for (uint8_t b = 0; b < k; ++b) x |= ((uint64_t)(*p)[b]) << ((trail + b) * 8);
                    *p += k;
                }
                prev ^= x;
                memcpy(&d, &prev, 8);
                if (f64_out) f64_out[i] = d;
                if (f32_out) f32_out[i] = (float)d;
            }
            return 0;
        } else if (sub == 1) {
            uint8_t *split = (uint8_t *)malloc(n * 8);
            size_t got = 0;
            int rc = decompress_best(p, end, split, n * 8, &got);
            if (rc != 0 || got != n * 8) { free(split); return -1; }
            for (size_t i = 0; i < n; ++i) {
                uint64_t ui = 0;
                for (size_t b = 0; b < 8; ++b) ui |= ((uint64_t)split[b * n + i]) << (b * 8);
                double d; memcpy(&d, &ui, 8);
                if (f64_out) f64_out[i] = d;
                if (f32_out) f32_out[i] = (float)d;
            }
            free(split);
            return 0;
        }
        return -1;
    }
    if (enc == NQSV_ENC_RAW) {
        size_t bytes = n * 8;
        if ((size_t)(end - *p) < bytes) return -1;
        if (f64_out) memcpy(f64_out, *p, bytes);
        if (f32_out) {
            for (size_t i = 0; i < n; ++i) {
                double d; memcpy(&d, *p + i * 8, 8); f32_out[i] = (float)d;
            }
        }
        *p += bytes;
        return 0;
    }
    return -1;
}

static inline int push_str_slot(nqsv_column_output_t *out, size_t r, const char *s, size_t l) {
    if (out->str_lens) out->str_lens[r] = (uint32_t)l;
    if (out->str_offsets) out->str_offsets[r] = (uint32_t)out->str_arena_used;
    if (out->str_arena) {
        if (out->str_arena_used + l > out->str_arena_cap) return -1;
        if (l) memcpy(out->str_arena + out->str_arena_used, s, l);
        out->str_arena_used += l;
    }
    return 0;
}

static int decode_str_stream(const uint8_t **p, const uint8_t *end, size_t n,
                             const uint8_t *dict_sec, size_t dict_sec_len,
                             nqsv_column_output_t *out, size_t row_off)
{
    if (*p >= end) return -1;
    uint8_t enc = *(*p)++;

    if (enc == NQSV_ENC_CONSTANT) {
        uint64_t sl = 0;
        if (rd_uvarint(p, end, &sl) != 0 || (size_t)(end - *p) < sl) return -1;
        const char *s = (const char *)*p;
        *p += sl;
        /* Store string once in arena if desired, or fill offsets pointing to same constant */
        uint32_t base_off = (uint32_t)out->str_arena_used;
        if (out->str_arena) {
            if (out->str_arena_used + sl > out->str_arena_cap) return -1;
            if (sl) memcpy(out->str_arena + base_off, s, (size_t)sl);
            out->str_arena_used += (size_t)sl;
        }
        for (size_t i = 0; i < n; ++i) {
            if (out->str_lens) out->str_lens[row_off + i] = (uint32_t)sl;
            if (out->str_offsets) out->str_offsets[row_off + i] = base_off;
            if (out->dict_codes_out) out->dict_codes_out[row_off + i] = 0;
        }
        return 0;
    }
    if (enc == NQSV_ENC_DICT_BITPACK) {
        uint64_t doff = 0;
        if (rd_uvarint(p, end, &doff) != 0 || *p >= end || doff >= dict_sec_len) return -1;
        uint8_t bw = *(*p)++;
        size_t need = (n * (size_t)bw + 7) / 8;
        if ((size_t)(end - *p) < need) return -1;

        const uint8_t *dp = dict_sec + doff, *dend = dict_sec + dict_sec_len;
        uint64_t dcnt = 0;
        if (rd_uvarint(&dp, dend, &dcnt) != 0 || dcnt == 0) return -1;
        out->dict_count = (uint32_t)dcnt;

        uint32_t *doffs = (uint32_t *)malloc((size_t)dcnt * sizeof(uint32_t));
        uint32_t *dlens = (uint32_t *)malloc((size_t)dcnt * sizeof(uint32_t));
        const char **dptrs = (const char **)malloc((size_t)dcnt * sizeof(const char *));
        for (uint64_t k = 0; k < dcnt; ++k) {
            uint64_t l = 0;
            if (rd_uvarint(&dp, dend, &l) != 0 || (size_t)(dend - dp) < l) {
                free(doffs); free(dlens); free(dptrs); return -1;
            }
            dptrs[k] = (const char *)dp;
            dlens[k] = (uint32_t)l;
            doffs[k] = (uint32_t)out->str_arena_used;
            if (out->str_arena) {
                if (out->str_arena_used + l > out->str_arena_cap) {
                    free(doffs); free(dlens); free(dptrs); return -1;
                }
                if (l) memcpy(out->str_arena + doffs[k], dptrs[k], (size_t)l);
                out->str_arena_used += (size_t)l;
            }
            dp += l;
        }

        uint32_t *codes = out->dict_codes_out ? (out->dict_codes_out + row_off) : (uint32_t *)malloc(n * sizeof(uint32_t));
        int rc = bitunpack_u32(*p, need, n, bw, codes);
        if (rc == 0 && (out->str_offsets || out->str_lens)) {
            for (size_t i = 0; i < n; ++i) {
                uint32_t id = codes[i];
                if (id >= dcnt) { rc = -1; break; }
                if (out->str_offsets) out->str_offsets[row_off + i] = doffs[id];
                if (out->str_lens) out->str_lens[row_off + i] = dlens[id];
            }
        }
        if (!out->dict_codes_out) free(codes);
        free(doffs); free(dlens); free(dptrs);
        *p += need;
        return rc;
    }
    if (enc == NQSV_ENC_PREFIX_STR) {
        if (*p >= end) return -1;
        uint8_t comp = *(*p)++;
        const uint8_t *sp = *p, *send = end;
        uint8_t *tmp = NULL;
        if (comp == 1) {
            size_t got = 0;
            tmp = decompress_best_alloc(p, end, &got);
            if (!tmp) return -1;
            sp = tmp; send = tmp + got;
        }
        char *prev = (char *)malloc(65536);
        size_t prev_len = 0, prev_cap = 65536;
        for (size_t i = 0; i < n; ++i) {
            uint64_t cp = 0, sl = 0;
            if (rd_uvarint(&sp, send, &cp) != 0 || rd_uvarint(&sp, send, &sl) != 0 || (size_t)(send - sp) < sl) {
                free(prev); free(tmp); return -1;
            }
            if (cp + sl > prev_cap) { prev_cap = (size_t)(cp + sl) * 2; prev = (char *)realloc(prev, prev_cap); }
            if (sl) memcpy(prev + cp, sp, (size_t)sl);
            prev_len = (size_t)(cp + sl);
            sp += sl;
            if (push_str_slot(out, row_off + i, prev, prev_len) != 0) { free(prev); free(tmp); return -1; }
        }
        free(prev);
        if (comp == 0) *p = sp;
        free(tmp);
        return 0;
    }
    if (enc == NQSV_ENC_TEXT_COMPRESSED) {
        size_t got = 0;
        uint8_t *raw = decompress_best_alloc(p, end, &got);
        if (!raw) return -1;
        const uint8_t *rp = raw, *rend = raw + got;
        for (size_t i = 0; i < n; ++i) {
            uint64_t sl = 0;
            if (rd_uvarint(&rp, rend, &sl) != 0 || (size_t)(rend - rp) < sl) { free(raw); return -1; }
            if (push_str_slot(out, row_off + i, (const char *)rp, (size_t)sl) != 0) { free(raw); return -1; }
            rp += sl;
        }
        free(raw);
        return 0;
    }
    if (enc == NQSV_ENC_TEMPLATE_ROW) {
        uint64_t cp = 0, cs = 0;
        if (rd_uvarint(p, end, &cp) != 0 || (size_t)(end - *p) < cp) return -1;
        const char *pfx = (const char *)*p; *p += cp;
        if (rd_uvarint(p, end, &cs) != 0 || (size_t)(end - *p) < cs) return -1;
        const char *sfx = (const char *)*p; *p += cs;
        size_t got = 0;
        uint8_t *raw = decompress_best_alloc(p, end, &got);
        if (!raw) return -1;
        const uint8_t *rp = raw, *rend = raw + got;
        char *tmp = (char *)malloc(cp + cs + 4096);
        size_t tmp_cap = (size_t)(cp + cs + 4096);
        for (size_t i = 0; i < n; ++i) {
            uint64_t ml = 0;
            if (rd_uvarint(&rp, rend, &ml) != 0 || (size_t)(rend - rp) < ml) { free(tmp); free(raw); return -1; }
            if (cp + ml + cs > tmp_cap) { tmp_cap = (size_t)(cp + ml + cs) * 2; tmp = (char *)realloc(tmp, tmp_cap); }
            if (cp) memcpy(tmp, pfx, (size_t)cp);
            if (ml) memcpy(tmp + cp, rp, (size_t)ml);
            if (cs) memcpy(tmp + cp + ml, sfx, (size_t)cs);
            rp += ml;
            if (push_str_slot(out, row_off + i, tmp, (size_t)(cp + ml + cs)) != 0) { free(tmp); free(raw); return -1; }
        }
        free(tmp); free(raw);
        return 0;
    }
    return -1;
}

/* Skip any encoded column stream cleanly (for Anchor column pruning when col_mask bit is 0) */
static int decode_single_block(const DecView *v, uint32_t bi, uint64_t col_mask,
                               nqsv_column_output_t *cols_out, size_t out_row_off, nqsvbe_arena_t *arena)
{
    const DecBlockEntry *be = &v->blocks[bi];
    const uint8_t *p = v->pay_ptr + be->pay_off;
    const uint8_t *end = p + be->pay_len;
    if (fnv1a_64(p, be->pay_len) != be->hash) return -1;
    size_t n = be->row_count;

    for (uint32_t c = 0; c < v->ncols; ++c) {
        int want = (c < 64) ? (int)((col_mask >> c) & 1ULL) : 1;
        int all_valid = 1;
        nqsv_column_output_t dummy = {0};
        nqsv_column_output_t *co = want ? &cols_out[c] : &dummy;
        uint8_t *vbits = co->validity_bits ? (co->validity_bits + (out_row_off + 7) / 8) : NULL;
        if (decode_validity(&p, end, n, vbits, &all_valid) != 0) return -1;

        nqsv_col_type_t ct = v->cols[c].type;
        if (ct == NQSV_COL_BOOL) {
            uint8_t *bo = co->bool_out ? (co->bool_out + (co->bool_bitpacked ? (out_row_off / 8) : out_row_off)) : NULL;
            if (decode_bool_stream(&p, end, n, bo, co->bool_bitpacked) != 0) return -1;
        } else if (ct == NQSV_COL_STR) {
            if (decode_str_stream(&p, end, n, v->dict_ptr, v->dict_len, co, out_row_off) != 0) return -1;
        } else if (ct == NQSV_COL_F64 || ct == NQSV_COL_F32) {
            double *d64 = co->f64_out ? (co->f64_out + out_row_off) : NULL;
            float *d32 = co->f32_out ? (co->f32_out + out_row_off) : NULL;
            if (decode_f64_stream(&p, end, n, d64, d32) != 0) return -1;
        } else {
            int64_t *di = co->i64_out ? (co->i64_out + out_row_off) : NULL;
            uint64_t *du = co->u64_out ? (co->u64_out + out_row_off) : NULL;
            if (decode_i64_stream(&p, end, n, di, du, arena) != 0) return -1;
        }
    }
    return 0;
}

typedef struct {
    const DecView *v;
    uint32_t first_block;
    uint64_t col_mask;
    nqsv_column_output_t *cols_out;
    int err;
} SwarmDecCtx;

static void swarm_dec_task(void *raw, size_t idx) {
    SwarmDecCtx *ctx = (SwarmDecCtx *)raw;
    uint32_t bi = ctx->first_block + (uint32_t)idx;
    size_t row_off = (size_t)(ctx->v->blocks[bi].first_row - ctx->v->blocks[ctx->first_block].first_row);
    if (decode_single_block(ctx->v, bi, ctx->col_mask, ctx->cols_out, row_off, NULL) != 0) {
        ctx->err = -1;
    }
}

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
    nqsvbe_arena_t *arena)
{
    if (!buf || !cols_out || !out_nrows) return -1;
    DecView v;
    if (parse_container_view(buf, len, &v) != 0 || ncols < v.ncols) {
        free(v.cols); free(v.blocks);
        return -1;
    }
    if (v.num_blocks == 0) {
        *out_nrows = 0;
        free(v.cols); free(v.blocks);
        return 0;
    }

    uint32_t fb = 0, lb = v.num_blocks - 1;
    while (fb < v.num_blocks && v.blocks[fb].first_row + v.blocks[fb].row_count <= start_row) ++fb;
    if (fb >= v.num_blocks) {
        *out_nrows = 0;
        free(v.cols); free(v.blocks);
        return 0;
    }
    size_t limit_row = (max_rows == 0 || start_row + max_rows < start_row) ? v.row_count : (start_row + max_rows);
    while (lb > fb && v.blocks[lb].first_row >= limit_row) --lb;

    /* Check if any string column writes sequentially to shared arena -> sequential decode if STR requested */
    uint64_t str_mask = 0;
    for (uint32_t c = 0; c < v.ncols && c < 64; ++c) {
        if (v.cols[c].type == NQSV_COL_STR && (col_mask & (1ULL << c)) && cols_out[c].str_arena) str_mask |= (1ULL << c);
    }

    size_t total_dec_rows = 0;
    uint32_t nb = lb - fb + 1;
    if (pool && nb > 1 && str_mask == 0) {
        SwarmDecCtx ctx = {&v, fb, col_mask, cols_out, 0};
        swarm_parallel_for(pool, nb, swarm_dec_task, &ctx);
        if (ctx.err != 0) { free(v.cols); free(v.blocks); return -1; }
        for (uint32_t b = fb; b <= lb; ++b) total_dec_rows += v.blocks[b].row_count;
    } else {
        for (uint32_t b = fb; b <= lb; ++b) {
            if (arena) nqsvbe_arena_reset(arena);
            if (decode_single_block(&v, b, col_mask, cols_out, total_dec_rows, arena) != 0) {
                free(v.cols); free(v.blocks);
                return -1;
            }
            total_dec_rows += v.blocks[b].row_count;
        }
    }

    *out_nrows = total_dec_rows;
    free(v.cols);
    free(v.blocks);
    return 0;
}

int nqsvbe_decode_columns(
    const uint8_t *buf,
    size_t len,
    nqsv_column_output_t *cols_out,
    size_t ncols,
    size_t *out_nrows,
    nqsvbe_pool_t *pool,
    nqsvbe_arena_t *arena)
{
    return nqsvbe_decode_range(buf, len, 0, 0, ~0ULL, cols_out, ncols, out_nrows, pool, arena);
}

int nqsvbe_inspect(const uint8_t *buf, size_t len, nqsvbe_stats_t *out_stats) {
    if (!buf || !out_stats) return -1;
    memset(out_stats, 0, sizeof(*out_stats));
    DecView v;
    if (parse_container_view(buf, len, &v) != 0) { free(v.cols); free(v.blocks); return -1; }
    out_stats->format_version = v.format_version;
    out_stats->container_kind = (v.format_version == 3) ? 256 : 0;
    out_stats->schema_id = (v.format_version == 3) ? 0x4E515345U : 0;
    out_stats->row_count = v.row_count;
    out_stats->col_count = v.ncols;
    out_stats->block_count = v.num_blocks;
    out_stats->total_bytes = len;
    out_stats->dict_bytes = v.dict_len;
    out_stats->payload_bytes = v.pay_len;
    out_stats->checksum_bytes = (v.format_version == 3) ? 32 : 0;
    out_stats->hw_caps = nqsvbe_detect_hw();
    for (uint32_t c = 0; c < v.ncols && c < 64; ++c) {
        out_stats->col_encodings[c] = v.cols[c].enc;
        out_stats->col_min_i64[c] = v.cols[c].mn;
        out_stats->col_max_i64[c] = v.cols[c].mx;
        out_stats->col_nulls[c] = v.cols[c].nulls;
    }
    free(v.cols); free(v.blocks);
    return 0;
}

int nqsvbe_extract_tensor_f32(
    const uint8_t *buf,
    size_t len,
    size_t col_idx,
    float *out_tensor,
    size_t max_elements,
    size_t *out_elements)
{
    if (!buf || !out_tensor || !out_elements) return -1;
    DecView v;
    if (parse_container_view(buf, len, &v) != 0 || col_idx >= v.ncols || v.row_count > max_elements) {
        free(v.cols); free(v.blocks);
        return -1;
    }
    nqsv_column_output_t *co = (nqsv_column_output_t *)calloc(v.ncols, sizeof(nqsv_column_output_t));
    int64_t *tmp_i = NULL; uint8_t *tmp_b = NULL;
    nqsv_col_type_t ct = v.cols[col_idx].type;
    if (ct == NQSV_COL_F32 || ct == NQSV_COL_F64) {
        co[col_idx].f32_out = out_tensor;
    } else if (ct == NQSV_COL_BOOL) {
        tmp_b = (uint8_t *)malloc((size_t)v.row_count);
        co[col_idx].bool_out = tmp_b;
    } else {
        tmp_i = (int64_t *)malloc((size_t)v.row_count * sizeof(int64_t));
        co[col_idx].i64_out = tmp_i;
    }
    uint64_t mask = (col_idx < 64) ? (1ULL << col_idx) : ~0ULL;
    size_t nrows = 0;
    int rc = nqsvbe_decode_range(buf, len, 0, 0, mask, co, v.ncols, &nrows, NULL, NULL);
    if (rc == 0) {
        if (tmp_b) for (size_t i = 0; i < nrows; ++i) out_tensor[i] = (float)tmp_b[i];
        else if (tmp_i) for (size_t i = 0; i < nrows; ++i) out_tensor[i] = (float)tmp_i[i];
        *out_elements = nrows;
    }
    free(tmp_b); free(tmp_i); free(co);
    free(v.cols); free(v.blocks);
    return rc;
}

void nqsvbe_free(void *ptr) { free(ptr); }

const char *nqsvbe_enc_name(nqsv_enc_kind_t enc) {
    switch (enc) {
        case NQSV_ENC_RAW: return "raw";
        case NQSV_ENC_CONSTANT: return "constant";
        case NQSV_ENC_ARITH_SEQ: return "arith_seq";
        case NQSV_ENC_RLE: return "rle";
        case NQSV_ENC_BITPACK: return "bitpack";
        case NQSV_ENC_ZIGZAG_BITPACK: return "zigzag_bitpack";
        case NQSV_ENC_DELTA_BITPACK: return "delta_bitpack";
        case NQSV_ENC_DOD_BITPACK: return "dod_bitpack";
        case NQSV_ENC_DICT_BITPACK: return "dict_bitpack";
        case NQSV_ENC_PREFIX_STR: return "prefix_str";
        case NQSV_ENC_FLOAT_XOR: return "float_xor";
        case NQSV_ENC_SPARSE_IDX: return "sparse_idx";
        case NQSV_ENC_TEXT_COMPRESSED: return "text_compressed";
        case NQSV_ENC_TEMPLATE_ROW: return "template_row";
    }
    return "unknown";
}
