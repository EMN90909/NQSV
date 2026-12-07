export function validateNqsv(s) {
  const lines = s.replace(/\r/g, '').trimEnd().split('\n')
  let cols = -1
  for (const l of lines) {
    const f = l.trim().split(/ +/)
    if (!f[0]) return false
    if (cols < 0) cols = f.length
    else if (f.length !== cols) return false
  }
  return cols > 0
}
