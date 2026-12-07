// SPDX-License-Identifier: 0BSD
pragma solidity ^0.8.0;
contract NqsvValidator {
    function validate(bytes memory s) public pure returns (bool) {
        uint256 cols = 0; uint256 header = 0; bool inTok = false;
        for (uint256 i = 0; i < s.length; i++) {
            bytes1 b = s[i];
            if (b == 0x0a) {
                if (inTok) { cols++; inTok = false; }
                if (cols == 0) return false;
                if (header == 0) header = cols; else if (cols != header) return false;
                cols = 0;
            } else if (b == 0x20) {
                if (inTok) { cols++; inTok = false; }
            } else if (b != 0x0d) { inTok = true; }
        }
        return header > 0;
    }
}
