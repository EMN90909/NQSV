/* SPDX-License-Identifier: 0BSD */
#ifndef NQSV_H
#define NQSV_H
int nqsv_validate_file(const char *compiler, const char *path);
int nqsv_convert_file(const char *compiler, const char *from, const char *to, const char *input, const char *output);
#endif
