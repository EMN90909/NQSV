/* SPDX-License-Identifier: 0BSD */
#ifndef NQSV_H
#define NQSV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* High-speed in-process NQSV C11 ABI (v0.2.0) */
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

#ifdef __cplusplus
}
#endif

#endif
