export function validateNqsv(s: string): boolean {
  const lines = s.replace(/\r/g, '').trimEnd().split('\n');
  let cols = -1;
  for (const l of lines) {
    const f = l.trim().split(/ +/);
    if (!f[0]) return false;
    if (cols < 0) cols = f.length;
    else if (f.length !== cols) return false;
  }
  return cols > 0;
}
if (!validateNqsv('id name score\n1 alice 95\n2 bob 88\n')) throw new Error('fail');
console.log('TS_NQSV_OK');
