#!/usr/bin/perl
# Rewrites the x and width arguments of Oasis's layout calls for a narrower screen (D175):
# each integer literal in such an argument at or above a threshold becomes (N - WD), WD being
# 480 - SCREEN_W, so on a 480-wide screen nothing changes.
# Usage: widen.pl FILE [MARKER]   (stops at the first MARKER, if given)
use strict; use warnings;
my ($file, $marker) = @ARGV;
open my $fh, '<', $file or die "$file: $!"; local $/; my $text = <$fh>; close $fh;
my $limit_of = sub { my $at = defined $marker ? index($text, $marker) : -1; $at < 0 ? length $text : $at };
# name => [ [arg index, threshold], ... ]
my %calls = (
  box => [[1,240],[3,230]], button => [[2,240],[4,230]], label => [[2,240],[4,230]],
  small_icon => [[2,240]], icon_at => [[2,240]], switch_at => [[1,240]],
  icon_button => [[2,240],[4,230]], header_button => [[3,240]], sound_slider => [[1,240],[3,230]],
  scan_bar => [[1,240],[3,230]], pins_tip => [[1,240],[2,230]], nav_row => [[1,230]],
  cover => [[2,240]], now_cover => [[2,240]], book_pill => [[1,240],[3,230]], clock_wheel => [[3,240],[4,230]],
  lv_obj_set_size => [[1,230]], lv_obj_set_width => [[1,230]], lv_obj_set_pos => [[1,240]], lv_obj_set_x => [[1,240]],
  lv_text_get_size => [[5,230]], title_height => [[1,230]],
);
my $names = join '|', sort keys %calls;
my $count = 0; my %per;
my $bs = chr(92); my $dq = chr(34); my $sq = chr(39);
while ($text =~ /(?<![\w.>])($names)\(/g) {
  my ($name, $start) = ($1, $+[0]);   # $start: just after the opening parenthesis
  last if $start > $limit_of->();
  my $depth = 1; my $i = $start; my @cuts = ($start); my $instr = 0;
  while ($i < length $text && $depth > 0) {
    my $c = substr($text, $i, 1);
    if ($instr) {
      if ($c eq $bs) { $i += 2; next }
      $instr = 0 if $c eq $dq;
    } elsif ($c eq $dq) { $instr = 1 }
    elsif ($c eq $sq) { $i += (substr($text, $i + 1, 1) eq $bs) ? 4 : 3; next }
    elsif ($c eq '(' || $c eq '[' || $c eq '{') { $depth++ }
    elsif ($c eq ')' || $c eq ']' || $c eq '}') { $depth--; if ($depth == 0) { push @cuts, $i + 1; last } }
    elsif ($c eq ',' && $depth == 1) { push @cuts, $i + 1 }
    $i++;
  }
  # argument k runs from cuts[k] to cuts[k+1] - 1, the comma or closing parenthesis excluded
  my @edits;
  for my $spec (@{ $calls{$name} }) {
    my ($k, $th) = @$spec;
    next if $k + 1 >= @cuts;
    my ($a0, $a1) = ($cuts[$k], $cuts[$k + 1] - 1);
    my $arg = substr($text, $a0, $a1 - $a0);
    next if index($arg, $dq) >= 0;
    (my $new = $arg) =~ s/(?<![\w.])(\d+)(?![\w.])/($1 >= $th && $1 <= 480) ? "($1 - WD)" : $1/ge;
    push @edits, [$a0, $a1, $new] if $new ne $arg;
  }
  for my $e (sort { $b->[0] <=> $a->[0] } @edits) {
    substr($text, $e->[0], $e->[1] - $e->[0]) = $e->[2];
    $count++; $per{$name}++;
  }
  pos($text) = $start;
}
open $fh, '>', $file or die; print $fh $text; close $fh;
print STDERR "$file: $count arguments rewritten\n";
print STDERR "  $_: $per{$_}\n" for sort keys %per;
