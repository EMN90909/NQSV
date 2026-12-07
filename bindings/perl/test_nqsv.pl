use strict; use warnings;
my $s = "id name score\n1 alice 95\n2 bob 88\n";
my $cols = -1;
for my $l (split /\n/, $s) {
    next unless length $l;
    my @f = split / +/, $l;
    if ($cols < 0) { $cols = scalar @f; }
    elsif (scalar @f != $cols) { die "mismatch"; }
}
print "PERL_NQSV_OK\n";
