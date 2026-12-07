#include "nqsv.hpp"
#include <cassert>
#include <iostream>
int main() {
    size_t r = 0, c = 0;
    std::string s = "id name score\n1 alice 95\n2 bob 88\n";
    assert(nqsv::validate(s, r, c) && r == 3 && c == 3);
    assert(nqsv::to_csv(s) == "id,name,score\n1,alice,95\n2,bob,88\n");
    std::cout << "CPP_NQSV_OK\n";
    return 0;
}
