bool validateNqsv(String s) {
  final lines = s.trimRight().split('\n');
  int cols = -1;
  for (final l in lines) {
    final f = l.trim().split(RegExp(r' +'));
    if (f.isEmpty || f[0].isEmpty) return false;
    if (cols < 0) cols = f.length;
    else if (f.length != cols) return false;
  }
  return cols > 0;
}
void main() {
  if (!validateNqsv('id name score\n1 alice 95\n2 bob 88\n')) throw StateError('fail');
  print('DART_NQSV_OK');
}
