#!/usr/bin/perl
# Strips // comment lines and #[test] functions from a golden T2 main.nr
# for structural comparison against `langc t2` output (S13, Q-S13-2 (a)).
use strict;
use warnings;

my $in_test = 0;
my @out;
while (my $line = <>) {
    if ($in_test) {
        $in_test = 0 if $line =~ /^\}\s*$/;
        next;
    }
    if ($line =~ /^\s*#\[test\]\s*$/) {
        $in_test = 1;
        next;
    }
    next if $line =~ /^\s*\/\//;
    push @out, $line;
}
die "t2-strip: unclosed #[test] block\n" if $in_test;
pop @out while @out && $out[-1] =~ /^\s*$/;
print @out;
