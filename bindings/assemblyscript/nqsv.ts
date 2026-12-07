export function nqsv_validate_wasm(ptr: usize, len: i32): i32 {
  let cols = 0, header = -1, inTok = false;
  for (let i: i32 = 0; i < len; i++) {
    const b = load<u8>(ptr + <usize>i);
    if (b == 10) {
      if (inTok) { cols++; inTok = false; }
      if (cols == 0) return -2;
      if (header < 0) header = cols; else if (cols != header) return -3;
      cols = 0;
    } else if (b == 32) {
      if (inTok) { cols++; inTok = false; }
    } else if (b != 13) {
      inTok = true;
    }
  }
  if (inTok) cols++;
  if (cols > 0 && header >= 0 && cols != header) return -3;
  return 0;
}
