#import <stdio.h>
#import "../c/nqsv.h"
int main(void) {
    const char s[] = "id name score\n1 alice 95\n2 bob 88\n";
    size_t r = 0, c = 0;
    if (nqsv_validate((const uint8_t *)s, sizeof(s) - 1, &r, &c) != 0) return 1;
    printf("OBJC_NQSV_OK\n");
    return 0;
}
