/* SPDX-License-Identifier: 0BSD */
#include "nqsv.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

uint32_t nqsv_abi_version(void) { return 2; }

static inline const uint8_t *find_nl(const uint8_t *p, const uint8_t *end) {
    const uint8_t *nl = (const uint8_t *)memchr(p, '\n', (size_t)(end - p));
    return nl ? nl : end;
}

int nqsv_validate(const uint8_t *buf, size_t len, size_t *out_rows, size_t *out_cols) {
    if (!buf && len > 0) return -1;
    if (len == 0) {
        if (out_rows) *out_rows = 0;
        if (out_cols) *out_cols = 0;
        return 0;
    }
    const uint8_t *p = buf;
    const uint8_t *end = buf + len;
    size_t header_cols = 0;
    size_t rows = 0;
    int first_row = 1;

    while (p < end) {
        const uint8_t *line_end = find_nl(p, end);
        const uint8_t *r_end = line_end;
        if (r_end > p && r_end[-1] == '\r') --r_end;
        if (r_end == p) {
            /* Trailing final newline only is allowed */
            if (line_end == end - 1 && *line_end == '\n') break;
            return -2; /* Blank record */
        }
        size_t cols = 0;
        const uint8_t *c = p;
        while (c < r_end) {
            while (c < r_end && *c == ' ') ++c;
            if (c >= r_end) break;
            ++cols;
            while (c < r_end && *c != ' ') ++c;
        }
        if (cols == 0) return -2;
        if (first_row) {
            header_cols = cols;
            first_row = 0;
        } else {
            if (cols != header_cols) return -3;
        }
        ++rows;
        p = (line_end < end) ? (line_end + 1) : end;
    }
    if (out_rows) *out_rows = rows;
    if (out_cols) *out_cols = header_cols;
    return 0;
}

static int nqsv_to_delim(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len, char delim) {
    if ((!buf && len > 0) || (!out && cap > 0)) return -1;
    const uint8_t *p = buf;
    const uint8_t *end = buf + len;
    size_t pos = 0;
    size_t header_cols = 0;
    int first_row = 1;

    while (p < end) {
        const uint8_t *line_end = find_nl(p, end);
        const uint8_t *r_end = line_end;
        if (r_end > p && r_end[-1] == '\r') --r_end;
        if (r_end == p) {
            if (line_end == end - 1 && *line_end == '\n') break;
            return -2;
        }
        size_t cols = 0;
        const uint8_t *c = p;
        while (c < r_end) {
            while (c < r_end && *c == ' ') ++c;
            if (c >= r_end) break;
            const uint8_t *tok_start = c;
            while (c < r_end && *c != ' ') ++c;
            size_t tok_len = (size_t)(c - tok_start);
            if (cols > 0) {
                if (pos < cap) out[pos] = (uint8_t)delim;
                ++pos;
            }
            if (pos + tok_len <= cap) memcpy(out + pos, tok_start, tok_len);
            pos += tok_len;
            ++cols;
        }
        if (cols == 0) return -2;
        if (first_row) { header_cols = cols; first_row = 0; }
        else if (cols != header_cols) return -3;
        if (pos < cap) out[pos] = '\n';
        ++pos;
        p = (line_end < end) ? (line_end + 1) : end;
    }
    if (out_len) *out_len = pos;
    return (pos <= cap) ? 0 : -4;
}

static int delim_to_nqsv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len, char delim) {
    if ((!buf && len > 0) || (!out && cap > 0)) return -1;
    const uint8_t *p = buf;
    const uint8_t *end = buf + len;
    size_t pos = 0;

    while (p < end) {
        const uint8_t *line_end = find_nl(p, end);
        const uint8_t *r_end = line_end;
        if (r_end > p && r_end[-1] == '\r') --r_end;
        if (r_end == p) {
            if (line_end == end - 1 && *line_end == '\n') break;
            return -2;
        }
        const uint8_t *c = p;
        int col = 0;
        while (c <= r_end) {
            const uint8_t *sep = (const uint8_t *)memchr(c, delim, (size_t)(r_end - c));
            const uint8_t *cell_end = sep ? sep : r_end;
            size_t cell_len = (size_t)(cell_end - c);
            if (col > 0) {
                if (pos < cap) out[pos] = ' ';
                ++pos;
            }
            if (pos + cell_len <= cap) memcpy(out + pos, c, cell_len);
            pos += cell_len;
            ++col;
            if (!sep) break;
            c = sep + 1;
        }
        if (pos < cap) out[pos] = '\n';
        ++pos;
        p = (line_end < end) ? (line_end + 1) : end;
    }
    if (out_len) *out_len = pos;
    return (pos <= cap) ? 0 : -4;
}

int nqsv_to_csv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len) {
    return nqsv_to_delim(buf, len, out, cap, out_len, ',');
}
int nqsv_from_csv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len) {
    return delim_to_nqsv(buf, len, out, cap, out_len, ',');
}
int nqsv_to_tsv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len) {
    return nqsv_to_delim(buf, len, out, cap, out_len, '\t');
}
int nqsv_from_tsv(const uint8_t *buf, size_t len, uint8_t *out, size_t cap, size_t *out_len) {
    return delim_to_nqsv(buf, len, out, cap, out_len, '\t');
}

int nqsv_sum_col_i64(const uint8_t *buf, size_t len, size_t col_idx, int64_t *out_sum) {
    if (!buf || !out_sum) return -1;
    const uint8_t *p = buf;
    const uint8_t *end = buf + len;
    int64_t sum = 0;
    int first_row = 1;
    while (p < end) {
        const uint8_t *line_end = find_nl(p, end);
        const uint8_t *r_end = line_end;
        if (r_end > p && r_end[-1] == '\r') --r_end;
        if (r_end > p && !first_row) {
            const uint8_t *c = p;
            size_t col = 0;
            while (c < r_end) {
                while (c < r_end && *c == ' ') ++c;
                if (c >= r_end) break;
                if (col == col_idx) {
                    int64_t sign = 1;
                    if (*c == '-') { sign = -1; ++c; }
                    int64_t val = 0;
                    while (c < r_end && *c >= '0' && *c <= '9') {
                        val = val * 10 + (*c - '0');
                        ++c;
                    }
                    sum += sign * val;
                    break;
                }
                while (c < r_end && *c != ' ') ++c;
                ++col;
            }
        }
        first_row = 0;
        p = (line_end < end) ? (line_end + 1) : end;
    }
    *out_sum = sum;
    return 0;
}

static int call_proc(const char *compiler, char *const args[]) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) { execvp(compiler, args); _exit(127); }
    int status; pid_t result;
    do { result = waitpid(pid, &status, 0); } while (result < 0 && errno == EINTR);
    return result < 0 || !WIFEXITED(status) ? -1 : WEXITSTATUS(status);
}

static uint8_t *read_all_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;
    *out_len = got;
    return buf;
}

int nqsv_validate_file(const char *compiler, const char *path) {
    if (!compiler || strcmp(compiler, "native") == 0) {
        size_t len = 0;
        uint8_t *buf = read_all_file(path, &len);
        if (!buf) return -1;
        int rc = nqsv_validate(buf, len, NULL, NULL);
        free(buf);
        return rc;
    }
    char *const args[] = {(char *)compiler, "nqsv-check", (char *)path, 0};
    return call_proc(compiler, args);
}

int nqsv_convert_file(const char *compiler, const char *from, const char *to, const char *input, const char *output) {
    if (!compiler || strcmp(compiler, "native") == 0) {
        size_t len = 0;
        uint8_t *buf = read_all_file(input, &len);
        if (!buf) return -1;
        size_t cap = len * 2 + 16;
        uint8_t *out = (uint8_t *)malloc(cap);
        if (!out) { free(buf); return -1; }
        size_t out_len = 0;
        int rc = -1;
        if (strcmp(from, "nqsv") == 0 && strcmp(to, "csv") == 0) rc = nqsv_to_csv(buf, len, out, cap, &out_len);
        else if (strcmp(from, "csv") == 0 && strcmp(to, "nqsv") == 0) rc = nqsv_from_csv(buf, len, out, cap, &out_len);
        else if (strcmp(from, "nqsv") == 0 && strcmp(to, "tsv") == 0) rc = nqsv_to_tsv(buf, len, out, cap, &out_len);
        else if (strcmp(from, "tsv") == 0 && strcmp(to, "nqsv") == 0) rc = nqsv_from_tsv(buf, len, out, cap, &out_len);
        if (rc == 0) {
            FILE *fout = fopen(output, "wb");
            if (!fout) rc = -1;
            else { fwrite(out, 1, out_len, fout); fclose(fout); }
        }
        free(out);
        free(buf);
        return rc;
    }
    char *const args[] = {(char *)compiler, "nqsv-convert", (char *)from, (char *)to, (char *)input, (char *)output, 0};
    return call_proc(compiler, args);
}
