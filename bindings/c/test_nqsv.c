#include "nqsv.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *sample = "id name score\n1 alice 95\n2 bob 88\n";
    size_t rows = 0, cols = 0;
    assert(nqsv_validate((const uint8_t *)sample, strlen(sample), &rows, &cols) == 0);
    assert(rows == 3 && cols == 3);
    uint8_t csv[256];
    size_t out_len = 0;
    assert(nqsv_to_csv((const uint8_t *)sample, strlen(sample), csv, sizeof(csv), &out_len) == 0);
    int64_t sum = 0;
    assert(nqsv_sum_col_i64((const uint8_t *)sample, strlen(sample), 2, &sum) == 0);
    assert(sum == 183);
    printf("C11_NQSV_OK\n");
    return 0;
}
