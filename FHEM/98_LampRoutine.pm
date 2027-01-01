# $Id: 98_LampRoutine.pm $
# SPDX-License-Identifier: GPL-2.0-or-later
#
# LampRoutine - sleep light and wake-up light for one lamp of any brand
#
# FHEM sends every step itself, the lamp only has to know brightness and, if possible, white tones.
# How a lamp is switched is known by 98_WallDisplay.pm. A display is not necessary, but shows and starts the routines.
package main;

use strict;
use warnings;
use POSIX qw(mktime strftime);

our (%defs, %attr, $init_done, $readingFnAttributes);

my $LampRoutine_Version = "1.0.0";
my $LampRoutine_Tick    = 15;       # seconds between two steps. Some lamps can only fade one value at a time
my $LampRoutine_Warm    = 8;        # mired, smaller changes of the white are not worth a command
my $LampRoutine_Recent  = 90;       # so long a lamp may still report older steps

sub LampRoutine_Initialize {
  my ($hash) = @_;
  $hash->{DefFn}    = "LampRoutine_Define";
  $hash->{UndefFn}  = "LampRoutine_Undef";
  $hash->{SetFn}    = "LampRoutine_Set";
  $hash->{AttrFn}   = "LampRoutine_Attr";
  $hash->{NotifyFn} = "LampRoutine_Notify";
  $hash->{AttrList} = "disable:0,1 sleepMinutes wakeMinutes wakeTime wakePct wakeWhite " . $readingFnAttributes;
  return;
}

sub LampRoutine_Define {
  my ($hash, $def) = @_;
  my ($name, $type, $lamp, @rest) = split(/\s+/, $def);
  return "Usage: define <name> LampRoutine <lamp>" if !defined($lamp) || @rest;
  return "$lamp is not a valid device name" if $lamp !~ /^[A-Za-z0-9_.]+$/;
  LoadModule("WallDisplay");
  return "98_WallDisplay.pm is missing or older than 1.9.0" if !defined(&WallDisplay_OwnFade);
  my ($twice) = grep { $_ ne $name && ($defs{$_}{TYPE} // "") eq "LampRoutine" && ($defs{$_}{LAMP} // "") eq $lamp } sort keys %defs;
  return "$lamp already has the routine $twice" if defined($twice);
  $hash->{LAMP}    = $lamp;
  $hash->{VERSION} = $LampRoutine_Version;
  notifyRegexpChanged($hash, "global|$lamp", 0);
  return if !$init_done;
  my (undef, $err) = LampRoutine_Lamp($hash);
  return $err if $err;
  LampRoutine_Start($hash);
  return;
}

sub LampRoutine_Undef {
  my ($hash) = @_;
  RemoveInternalTimer($hash);
  return;
}

# After the definition and after a start of FHEM
sub LampRoutine_Start {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  delete $hash->{helper}{run};
  my ($e, $err) = LampRoutine_Lamp($hash);
  Log3($name, 2, "$name: $err") if $err;
  notifyRegexpChanged($hash, join("|", "global", $hash->{LAMP}, $e ? grep { $_ ne $hash->{LAMP} } @{$e->{members}} : ()), 0);
  readingsBeginUpdate($hash);
  readingsBulkUpdateIfChanged($hash, "wake", "on") if ReadingsVal($name, "wake", "") !~ /^(?:on|off)$/;
  LampRoutine_Show($hash);
  readingsEndUpdate($hash, 1);
  LampRoutine_Plan($hash);
  return;
}

# The lamp as 98_WallDisplay.pm describes it: (element, undef) or (undef, reason)
sub LampRoutine_Lamp {
  my ($hash) = @_;
  my $n = $hash->{LAMP};
  return (undef, "$n does not exist") if !defined($defs{$n});
  my ($e, $err) = WallDisplay_Element($n);
  return (undef, "$n: $err") if $err;
  return (undef, "$n is not a lamp with brightness") if $e->{type} ne "light";
  foreach my $d (grep { ($defs{$_}{TYPE} // "") eq "WallDisplay" } sort keys %defs) {
    my $never = AttrVal($d, "neverControl", "");
    my ($bad) = $never eq "" ? () : grep { /^(?:$never)$/ } $n, @{$e->{members}}, grep { defined($_) } $e->{opt}{power};
    return (undef, "$bad must never be controlled (neverControl of $d)") if defined($bad);
  }
  @$e{qw(fade fadeSet)} = (3, 1);                             # every step is small, so it may take its time
  return ($e, undef);
}

# ---------------------------------------------------------------- Attributes

sub LampRoutine_Attr {
  my ($cmd, $name, $a, $v) = @_;
  my $hash = $defs{$name};
  if ($cmd eq "set") {
    return "$a: minutes from 1 to 180" if $a =~ /^(?:sleep|wake)Minutes$/ && ($v !~ /^[1-9]\d{0,2}\z/a || $v > 180);
    return "wakePct: percent from 1 to 100" if $a eq "wakePct" && ($v !~ /^[1-9]\d{0,2}\z/a || $v > 100);
    return "wakeWhite: kelvin from 1000 to 10000" if $a eq "wakeWhite" && ($v !~ /^\d{4,5}\z/a || $v < 1000 || $v > 10000);
    return "wakeTime: <hh:mm> for every day or <hh:mm> <hh:mm> for weekdays and weekend, - for none" if $a eq "wakeTime" && !LampRoutine_Times($v);
  }
  return if !$init_done || $a !~ /^(?:disable|wakeMinutes|wakeTime)$/;
  RemoveInternalTimer($hash, "LampRoutine_Later");
  InternalTimer(gettimeofday() + 1, "LampRoutine_Later", $hash, 0);   # the new value is valid only after this function
  return;
}

sub LampRoutine_Later {
  my ($hash) = @_;
  LampRoutine_End($hash, "disabled") if IsDisabled($hash->{NAME});
  LampRoutine_Plan($hash);
  return;
}

# "06:30 08:00" => [weekday, weekend] in minutes, undef = none
sub LampRoutine_Times {
  my ($v) = @_;
  my @t = split(/[\s,]+/, $v // "");
  return undef if !@t || @t > 2;
  my @m;
  foreach (@t) {
    if ($_ eq "-") { push @m, undef; next; }
    return undef if !/^([01]?\d|2[0-3]):([0-5]\d)\z/a;
    push @m, $1 * 60 + $2;
  }
  $m[1] = $m[0] if @t == 1;
  return \@m;
}

# The next wake-up time after $after, undef if there is none. Weekend also means the days of global holiday2we
sub LampRoutine_Next {
  my ($name, $after) = @_;
  my $t = LampRoutine_Times(AttrVal($name, "wakeTime", ""));
  return undef if !$t;
  my @now = localtime($after);
  foreach my $d (0 .. 8) {
    my @day = localtime(mktime(0, 0, 12, $now[3] + $d, $now[4], $now[5], 0, 0, -1));
    my $m = $t->[IsWe(sprintf("%02d-%02d", $day[4] + 1, $day[3]), $day[6]) ? 1 : 0];
    next if !defined($m);
    my $at = mktime(0, $m % 60, int($m / 60), $day[3], $day[4], $day[5], 0, 0, -1);
    return $at if $at > $after;
  }
  return undef;
}

# Shows the next time and waits for it. Asks again every night, because holidays may have changed
sub LampRoutine_Plan {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  RemoveInternalTimer($hash, "LampRoutine_Plan");
  my $now  = gettimeofday();
  my $wake = IsDisabled($name) ? undef : LampRoutine_Next($name, $now);
  readingsSingleUpdate($hash, "next", defined($wake) ? strftime("%Y-%m-%d %H:%M", localtime($wake)) : "none", 1)
    if ReadingsVal($name, "next", "") ne (defined($wake) ? strftime("%Y-%m-%d %H:%M", localtime($wake)) : "none");
  return if IsDisabled($name);
  my @l = localtime($now);
  my $again = mktime(5, 0, 0, $l[3] + 1, $l[4], $l[5], 0, 0, -1);
  if (defined($wake)) {
    my $start = $wake - 60 * AttrVal($name, "wakeMinutes", 30);
    if ($now >= $start) {                                     # also after a restart of FHEM: then the rest of the time
      if (ReadingsVal($name, "wake", "on") eq "on" && ReadingsVal($name, ".wakeDone", 0) != $wake) {
        readingsSingleUpdate($hash, ".wakeDone", $wake, 0);   # only once, even if somebody stops it
        LampRoutine_Run($hash, "wake", $wake);
      }
      $start = $wake + 1;
    }
    $again = $start if $start < $again;
  }
  InternalTimer($again, "LampRoutine_Plan", $hash, 0);
  return;
}

# ---------------------------------------------------------------- Running

# (state, percent, color state) of the lamp or of several lamps together. Nothing while a command is on its way
sub LampRoutine_Now {
  my ($e) = @_;
  my ($s, $p, $on) = ("offline", -1);
  foreach my $n (@{$e->{members}}) {
    my ($s1, $p1) = WallDisplay_Light($e, $n);
    return if $s1 eq "wait";
    if ($s1 eq "on") { $p = $p1 if $s ne "on" || $p1 > $p; $s = "on"; $on //= $n; }
    elsif ($s ne "on" && $s1 eq "off") { ($s, $p) = ("off", 0); }
  }
  return ($s, $p, defined($on) ? WallDisplay_LampState($e, $on) : ());
}

sub LampRoutine_Send {
  my ($hash, $e, $what, $v) = @_;
  my $name = $hash->{NAME};
  my $l = WallDisplay_Commands($e, { $what => $v });
  if (!$l) { Log3($name, 2, "$name: $what $v is not possible"); return; }
  foreach my $x (@$l) {
    Log3($name, 4, "$name: $x");
    my $r = AnalyzeCommandChain(undef, $x);
    Log3($name, 2, "$name: $x: $r") if $r;
  }
  return;
}

# Starts a routine that ends at $until. Returns a reason if that is not possible
sub LampRoutine_Run {
  my ($hash, $what, $until) = @_;
  my $name = $hash->{NAME};
  my ($e, $err) = LampRoutine_Lamp($hash);
  my ($s, $p, %l) = $e ? LampRoutine_Now($e) : ();
  $s //= "";
  $err //= $what eq "sleep" && $s ne "on" ? "the lamp is not on" : $what eq "wake" && $s eq "on" ? "the lamp is already on" : undef;
  if ($err) {
    readingsSingleUpdate($hash, "lastEnd", "$what: $err", 1);
    Log3($name, 3, "$name: $what: $err");
    return $err;
  }
  LampRoutine_End($hash, "replaced by $what");
  my $now = gettimeofday();
  my %r = (what => $what, e => $e, start => $now, until => $until, seen => $s eq "on" ? $now : 0, sent => [], warm => [], old => [$p, \%l]);
  if ($what eq "sleep") {
    $p = 1 if $p < 1;
    @r{qw(from to last)} = ($p, 1, $p);
    push @{$r{sent}}, [$now, $p];
    if ($e->{white} && $l{ct}) {
      $r{white} = [1e6 / $l{ct}, 1e6 / $e->{white}[0]];
      push @{$r{warm}}, [$now, $r{white}[0]];
    }
    readingsSingleUpdate($hash, ".restore", join(" ", $p, $l{ct} // 0, $p), 0);
  } else {
    @r{qw(from to last)} = (1, AttrVal($name, "wakePct", 100), 0);
    if ($e->{white}) {
      my ($min, $max) = @{$e->{white}};
      my $k = AttrVal($name, "wakeWhite", 4000);
      $r{white} = [1e6 / $min, 1e6 / ($k < $min ? $min : $k > $max ? $max : $k)];
    }
    readingsSingleUpdate($hash, ".restore", "", 0);
  }
  $hash->{helper}{run} = \%r;
  LampRoutine_Update($hash);
  if ($what eq "wake") { $r{last} = 1; push @{$r{sent}}, [$now, 1]; LampRoutine_Send($hash, $e, "pct", 1); }
  InternalTimer($now + $LampRoutine_Tick, "LampRoutine_Step", $hash, 0) if $hash->{helper}{run};
  return undef;
}

# One step: the value that was not sent last time goes first, so both get their turn
sub LampRoutine_Step {
  my ($hash) = @_;
  RemoveInternalTimer($hash, "LampRoutine_Step");
  my $r = $hash->{helper}{run};
  return if !$r;
  LampRoutine_Check($hash);
  return if !$hash->{helper}{run};
  my $now = gettimeofday();                                   # alone, in a list it would be seconds and microseconds
  my $e = $r->{e};
  if (!$r->{seen}) {                                          # wake: the lamp has not answered yet
    if ($now > $r->{start} + 60 + (defined($e->{opt}{power}) ? $e->{opt}{powerDelay} // 20 : 0)) { LampRoutine_End($hash, "the lamp did not answer"); return; }
    InternalTimer($now + $LampRoutine_Tick, "LampRoutine_Step", $hash, 0);
    return;
  }
  my $f = $r->{until} > $r->{start} ? ($now - $r->{start}) / ($r->{until} - $r->{start}) : 1;
  $f = 1 if $f > 1;
  if ($f >= 1 && $r->{what} eq "sleep") {
    LampRoutine_End($hash, "done");
    LampRoutine_Send($hash, $e, "set", "off");
    return;
  }
  my $p = int($r->{from} + ($r->{to} - $r->{from}) * $f + 0.5);
  my $w = $r->{white} ? $r->{white}[0] + ($r->{white}[1] - $r->{white}[0]) * $f : undef;
  my $newP = $p != $r->{last};
  my $newW = defined($w) && (!@{$r->{warm}} || abs($w - $r->{warm}[-1][1]) >= ($f >= 1 ? 1 : $LampRoutine_Warm));
  if (!$newP && !$newW && $f >= 1) { LampRoutine_End($hash, "done"); return; }
  if ($newW && (!$newP || ($r->{turn} // "pct") eq "pct")) {
    $r->{turn} = "ct";
    push @{$r->{warm}}, [$now, $w];
    my $k = int(1e6 / $w / 10 + 0.5) * 10;
    my ($min, $max) = @{$e->{white}};
    LampRoutine_Send($hash, $e, "ct", $k < $min ? $min : $k > $max ? $max : $k);
  } elsif ($newP) {
    $r->{turn} = "pct"; $r->{last} = $p;
    push @{$r->{sent}}, [$now, $p];
    LampRoutine_Restore($hash, $p) if $r->{what} eq "sleep";
    LampRoutine_Send($hash, $e, "pct", $p);
  }
  return if !$hash->{helper}{run};
  LampRoutine_Update($hash);
  InternalTimer($now + $LampRoutine_Tick, "LampRoutine_Step", $hash, 0);
  return;
}

# Did somebody else operate the lamp? Only a value that has changed and does not belong to the last steps says so,
# a lamp that reports late or never does not end a routine.
sub LampRoutine_Check {
  my ($hash) = @_;
  my $r = $hash->{helper}{run};
  return if !$r;
  my ($s, $p, %l) = LampRoutine_Now($r->{e});
  return if !defined($s) || $s !~ /^(?:on|off)$/;
  my $now = gettimeofday();
  if ($s eq "off") { LampRoutine_End($hash, "the lamp was switched off") if $r->{seen}; return; }
  $r->{seen} ||= $now;
  my ($old, $was) = @{$r->{old}};
  $r->{old} = [$p, \%l];
  return if $r->{what} eq "wake" && $now < $r->{seen} + 30;   # it may still report what it showed before
  my $near = sub {
    my ($list, $v, $more) = @_;
    shift @$list while @$list > 1 && $list->[1][0] < $now - $LampRoutine_Recent;
    my @v = sort { $a <=> $b } map { $_->[1] } @$list;
    return !@v || ($v >= $v[0] - $more && $v <= $v[-1] + $more);
  };
  my $why;
  $why = "the brightness was changed" if $p != $old && !$near->($r->{sent}, $p, 3);
  if ($was->{ct} && !$l{ct} && (defined($l{rgb}) || defined($l{effect}))) { $why //= "another color was chosen"; }
  elsif (defined($was->{rgb}) && !defined($was->{effect}) && ($l{ct} || defined($l{effect})) && !$r->{white}) { $why //= "another color was chosen"; }
  elsif ($r->{white} && $was->{ct} && $l{ct} && $l{ct} != $was->{ct} && !$near->($r->{warm}, 1e6 / $l{ct}, 40)) { $why //= "another white was chosen"; }
  LampRoutine_End($hash, $why) if $why;
  return;
}

sub LampRoutine_End {
  my ($hash, $why) = @_;
  my $r = delete $hash->{helper}{run};
  return if !$r;
  my $name = $hash->{NAME};
  RemoveInternalTimer($hash, "LampRoutine_Step");
  readingsSingleUpdate($hash, ".restore", "", 0) if $r->{what} eq "sleep" && $why !~ /^(?:done|the lamp was switched off)$/;
  Log3($name, 4, "$name: $r->{what} ends: $why");
  readingsBeginUpdate($hash);
  readingsBulkUpdate($hash, "lastEnd", "$r->{what}: $why");
  LampRoutine_Show($hash);
  readingsEndUpdate($hash, 1);
  return;
}

# After a sleep light most lamps would come back with 1 %. So they get their old values the next time they are switched on.
# The reading holds the old brightness, the old white and the last step
sub LampRoutine_Restore {
  my ($hash, $last) = @_;
  my ($p, $k) = split(/ /, ReadingsVal($hash->{NAME}, ".restore", ""));
  readingsSingleUpdate($hash, ".restore", "$p $k $last", 0) if defined($k);
  return;
}
sub LampRoutine_Back {
  my ($hash) = @_;
  my $v = ReadingsVal($hash->{NAME}, ".restore", "");
  return if $hash->{helper}{run} || $v eq "";
  my ($e) = LampRoutine_Lamp($hash);
  my ($s, $p, %l) = $e ? LampRoutine_Now($e) : ();
  return if ($s // "") ne "on";
  readingsSingleUpdate($hash, ".restore", "", 0);
  my ($old, $k, $last) = split(/ /, $v);
  return if abs($p - $last) > 3 || $old <= $last;             # somebody has already chosen something else
  LampRoutine_Send($hash, $e, "pct", $old);
  return if !$k || !$l{ct} || !$e->{white} || $k < $e->{white}[0] || $k > $e->{white}[1];
  $hash->{helper}{back} = [$e, $k];
  InternalTimer(gettimeofday() + 5, "LampRoutine_BackWhite", $hash, 0);
  return;
}
sub LampRoutine_BackWhite {
  my ($hash) = @_;
  my $b = delete $hash->{helper}{back};
  return if !$b || $hash->{helper}{run};
  my ($s, undef, %l) = LampRoutine_Now($b->[0]);
  LampRoutine_Send($hash, $b->[0], "ct", $b->[1]) if ($s // "") eq "on" && $l{ct};
  return;
}

# ---------------------------------------------------------------- Readings

sub LampRoutine_Left {
  my ($hash) = @_;
  my $r = $hash->{helper}{run};
  my $m = $r ? int(($r->{until} - gettimeofday()) / 60 + 0.99) : 0;
  return $r && $m < 1 ? 1 : $m;
}
sub LampRoutine_Show {                                        # between readingsBeginUpdate and readingsEndUpdate
  my ($hash) = @_;
  my $r = $hash->{helper}{run};
  my $m = LampRoutine_Left($hash);
  readingsBulkUpdateIfChanged($hash, "running", $r ? $r->{what} : "none");
  readingsBulkUpdateIfChanged($hash, "minutesLeft", $m);
  readingsBulkUpdateIfChanged($hash, "state", $r ? "$r->{what}, $m min" : "idle");
  return;
}
sub LampRoutine_Update {
  my ($hash) = @_;
  readingsBeginUpdate($hash);
  LampRoutine_Show($hash);
  readingsEndUpdate($hash, 1);
  return;
}

sub LampRoutine_Notify {
  my ($hash, $dev) = @_;
  my $events = deviceEvents($dev, 1);
  return if !$events;
  if ($dev->{NAME} eq "global") {
    LampRoutine_Start($hash) if grep { defined($_) && /^(?:INITIALIZED|REREADCFG)$/ } @$events;
    return;
  }
  return if !$init_done || IsDisabled($hash->{NAME});
  if ($hash->{helper}{run}) { LampRoutine_Check($hash); return; }
  return if ReadingsVal($hash->{NAME}, ".restore", "") eq "";
  RemoveInternalTimer($hash, "LampRoutine_Back");             # brightness may follow a moment after "on"
  InternalTimer(gettimeofday() + 1, "LampRoutine_Back", $hash, 0);
  return;
}

# ---------------------------------------------------------------- Commands

sub LampRoutine_Set {
  my ($hash, $name, $cmd, @a) = @_;
  $cmd //= "?";
  my $usage = "sleep wake:on,off,now stop:noArg";
  return "Unknown argument $cmd, choose one of $usage" if $cmd !~ /^(?:sleep|wake|stop)$/;
  if ($cmd eq "stop") { LampRoutine_End($hash, "stopped"); return; }
  return "$name is disabled" if IsDisabled($name);
  if ($cmd eq "wake" && ($a[0] // "") =~ /^(?:on|off)$/ && @a == 1) {
    LampRoutine_End($hash, "stopped") if $a[0] eq "off" && $hash->{helper}{run} && $hash->{helper}{run}{what} eq "wake";
    readingsSingleUpdate($hash, "wake", $a[0], 1);
    LampRoutine_Plan($hash);
    return;
  }
  return "Usage: set $name wake on|off|now [minutes]" if $cmd eq "wake" && (shift(@a) // "") ne "now";
  my $m = @a ? shift(@a) : AttrVal($name, "${cmd}Minutes", 30);
  return "minutes from 1 to 180" if @a || $m !~ /^[1-9]\d{0,2}\z/a || $m > 180;
  return LampRoutine_Run($hash, $cmd, gettimeofday() + 60 * $m);
}

1;

=pod
=item helper
=item summary    sleep light and wake-up light for a lamp of any brand
=item summary_DE Einschlaflicht und Aufwachlicht f&uuml;r eine Lampe jeder Marke
=begin html

<a id="LampRoutine"></a>
<h3>LampRoutine</h3>
<ul>
  Dims a lamp slowly until it is off, or makes it slowly brighter in the morning. Works with every lamp 98_WallDisplay.pm recognises as a light with brightness
  (Hue, zigbee2mqtt, WLED, Tasmota, Nanoleaf and others). A display is not necessary. If the lamp is on one, its page gets keys for both.<br><br>
  <a id="LampRoutine-define"></a>
  <b>Define</b>
  <ul><code>define &lt;name&gt; LampRoutine &lt;lamp&gt;</code><br>Example:
  <pre>
define Bedside_Routine LampRoutine Bedside_Lamp
attr Bedside_Routine wakeTime 06:30 08:30</pre></ul><br>
  <b>How it works</b>
  <ul>
    <li>Sleep light: from the present brightness to off. If the lamp shows a white, it gets warmer. The next time it is switched on, it gets its old brightness and white back.</li>
    <li>Wake-up light: starts before the wake-up time with 1 % and the warmest white. A lamp that is already on is left alone.</li>
    <li>Whoever switches the lamp, changes its brightness or chooses another color ends the routine.</li>
  </ul><br>
  <a id="LampRoutine-set"></a>
  <b>Set</b>
  <ul>
    <li><a id="LampRoutine-set-sleep"></a>sleep [&lt;minutes&gt;]<br>Starts the sleep light. The lamp must be on.</li>
    <li><a id="LampRoutine-set-wake"></a>wake on|off|now [&lt;minutes&gt;]<br>Switches the wake-up light on or off for all following days. now starts it at once, for a test.</li>
    <li><a id="LampRoutine-set-stop"></a>stop<br>Ends what is running, the lamp stays as it is.</li>
  </ul><br>
  <a id="LampRoutine-attr"></a>
  <b>Attributes</b>
  <ul>
    <li><a id="LampRoutine-attr-wakeTime"></a>wakeTime &lt;hh:mm&gt; [&lt;hh:mm&gt;]<br>When the light has reached its full brightness. One time for every day, or the first for weekdays and the second for the weekend, <code>-</code> for none:
        <code>06:30 -</code>. The days of <code>global holiday2we</code> count as weekend.</li>
    <li><a id="LampRoutine-attr-wakeMinutes"></a><a id="LampRoutine-attr-sleepMinutes"></a>wakeMinutes, sleepMinutes<br>How long it takes, 1 to 180. Default: 30.</li>
    <li><a id="LampRoutine-attr-wakePct"></a>wakePct<br>Brightness at the end of the wake-up light. Default: 100.</li>
    <li><a id="LampRoutine-attr-wakeWhite"></a>wakeWhite<br>White tone at the end of the wake-up light in kelvin. Default: 4000.</li>
    <li><a id="LampRoutine-attr-disable"></a>disable<br>Ends what is running and starts nothing.</li>
  </ul><br>
  <b>Readings</b>
  <ul>running (none, sleep, wake), minutesLeft, wake (on, off), next (next wake-up time), lastEnd (why the last routine ended)</ul>
</ul>

=end html
=begin html_DE

<a id="LampRoutine"></a>
<h3>LampRoutine</h3>
<ul>
  Dimmt eine Lampe langsam bis aus oder macht sie morgens langsam heller. Geht mit jeder Lampe, die 98_WallDisplay.pm als Licht mit Helligkeit erkennt
  (Hue, zigbee2mqtt, WLED, Tasmota, Nanoleaf und andere). Ein Display ist nicht n&ouml;tig. Steht die Lampe auf einem, bekommt ihre Seite Tasten f&uuml;r beides.<br><br>
  <a id="LampRoutine-define"></a>
  <b>Define</b>
  <ul><code>define &lt;Name&gt; LampRoutine &lt;Lampe&gt;</code><br>Beispiel:
  <pre>
define Nachttisch_Ablauf LampRoutine Nachttisch_Lampe
attr Nachttisch_Ablauf wakeTime 06:30 08:30</pre></ul><br>
  <b>So arbeitet es</b>
  <ul>
    <li>Einschlaflicht: von der jetzigen Helligkeit bis aus. Zeigt die Lampe Wei&szlig;, wird es dabei w&auml;rmer. Beim n&auml;chsten Einschalten bekommt sie ihre alte Helligkeit und den alten Wei&szlig;ton zur&uuml;ck.</li>
    <li>Aufwachlicht: beginnt vor der Weckzeit mit 1 % und dem w&auml;rmsten Wei&szlig;. Eine Lampe, die schon an ist, bleibt wie sie ist.</li>
    <li>Wer die Lampe schaltet, ihre Helligkeit &auml;ndert oder eine andere Farbe w&auml;hlt, beendet den Ablauf.</li>
  </ul><br>
  <a id="LampRoutine-set"></a>
  <b>Set</b>
  <ul>
    <li><a id="LampRoutine-set-sleep"></a>sleep [&lt;Minuten&gt;]<br>Startet das Einschlaflicht. Die Lampe muss an sein.</li>
    <li><a id="LampRoutine-set-wake"></a>wake on|off|now [&lt;Minuten&gt;]<br>Schaltet das Aufwachlicht f&uuml;r alle folgenden Tage an oder aus. now startet es sofort, zum Ausprobieren.</li>
    <li><a id="LampRoutine-set-stop"></a>stop<br>Beendet, was gerade l&auml;uft, die Lampe bleibt wie sie ist.</li>
  </ul><br>
  <a id="LampRoutine-attr"></a>
  <b>Attribute</b>
  <ul>
    <li><a id="LampRoutine-attr-wakeTime"></a>wakeTime &lt;hh:mm&gt; [&lt;hh:mm&gt;]<br>Wann das Licht seine volle Helligkeit erreicht hat. Eine Zeit f&uuml;r jeden Tag, oder die erste f&uuml;r Wochentage und die zweite f&uuml;rs Wochenende, <code>-</code> f&uuml;r keine:
        <code>06:30 -</code>. Die Tage aus <code>global holiday2we</code> z&auml;hlen als Wochenende.</li>
    <li><a id="LampRoutine-attr-wakeMinutes"></a><a id="LampRoutine-attr-sleepMinutes"></a>wakeMinutes, sleepMinutes<br>Wie lange es dauert, 1 bis 180. Vorgabe: 30.</li>
    <li><a id="LampRoutine-attr-wakePct"></a>wakePct<br>Helligkeit am Ende des Aufwachlichts. Vorgabe: 100.</li>
    <li><a id="LampRoutine-attr-wakeWhite"></a>wakeWhite<br>Wei&szlig;ton am Ende des Aufwachlichts in Kelvin. Vorgabe: 4000.</li>
    <li><a id="LampRoutine-attr-disable"></a>disable<br>Beendet, was gerade l&auml;uft, und startet nichts.</li>
  </ul><br>
  <b>Readings</b>
  <ul>running (none, sleep, wake), minutesLeft, wake (on, off), next (n&auml;chste Weckzeit), lastEnd (warum der letzte Ablauf endete)</ul>
</ul>

=end html_DE
=cut
