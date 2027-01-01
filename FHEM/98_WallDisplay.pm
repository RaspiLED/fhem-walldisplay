##############################################
# 98_WallDisplay.pm
# Home side of a touch wall display that speaks the protocol described in docs/en/protocol.md (version 3).
# Rooms and floors are attributes of this device, everything else is configured at the shown devices:
#   displayRoom, displayName, displayOptions, displayMonitor
# Messages travel through an MQTT2_DEVICE with the readings hello, command, info_*, status and test_report.
#
# Copyright (C) 2026 RaspiLED, written with the help of Claude (AI)
# https://github.com/RaspiLED/fhem-walldisplay
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
# Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
# option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
# without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
# See the GNU General Public License for more details.
package main;

use strict;
use warnings;
use POSIX ();
use Digest::MD5 qw(md5_hex);
use Digest::SHA qw(sha256_hex);
use IO::Socket::INET;
use JSON::PP ();
use Encode ();
use Blocking;
use HttpUtils;

our (%defs, %attr, %modules, $init_done, $unicodeEncoding, $readingFnAttributes);

my $WallDisplay_Version  = "1.10.0";
my $WallDisplay_Protocol = 3;
my $WallDisplay_MaxBytes = 2048;
my $WallDisplay_MaxEffects = 12;
our ($WallDisplay_Lang, $WallDisplay_Fade) = ("de", 1);        # language and fade of the display whose plan is being built
my %WallDisplay_LastPct;                                      # brightness of a lamp before it was switched off
my $WallDisplay_Repo     = "RaspiLED/fhem-walldisplay";   # the only source of set ota
# What a theme gives a colour to, the same names as in firmware/parts/themes.h
my @WallDisplay_ThemeColors   = qw(background text dim key key_text lamp lamp_text on on_text nav nav_text accent good bad);
my @WallDisplay_DevAttr  = ("displayRoom", "displayName", "displayOptions:textField-long", "displayMonitor:textField-long");

# class: order on the display. dim: brightness is shown and can be set.
my %WallDisplay_Types = (
  hue      => { class => 0, dim => 1 },   # HUEDevice
  zigbee   => { class => 0, dim => 1 },   # MQTT2_DEVICE of zigbee2mqtt, brightness 0..254
  wled     => { class => 0, dim => 1 },   # MQTT2_DEVICE of WLED, brightness 0..255
  dimmer   => { class => 0, dim => 1 },   # state on/off, pct 0..100
  nanoleaf => { class => 0, dim => 1 },   # state on/off, pct 0..100, offline if state is something else
  tasmota  => { class => 0, dim => 0 },   # MQTT2_DEVICE with LWT, option channel for one relay of several
  tasmotalight => { class => 0, dim => 1 },   # MQTT2_DEVICE of a Tasmota lamp, pct 0..100
  tplink   => { class => 0, dim => 0 },   # TPLinkHS110, polled
  switch   => { class => 0, dim => 0 },   # anything with state on/off
  wfrac    => { class => 1, dim => 0 },   # WFRAC air conditioner
  shutter  => { class => 2, dim => 0 },   # state open/closed/opening/closing/stopped, pct 100 = open
  somfy    => { class => 2, dim => 0 },   # SOMFY, calculated position
);

sub WallDisplay_Initialize {
  my ($hash) = @_;
  $hash->{DefFn}    = "WallDisplay_Define";
  $hash->{UndefFn}  = "WallDisplay_Undef";
  $hash->{DeleteFn} = "WallDisplay_Delete";
  $hash->{RenameFn} = "WallDisplay_Rename";
  $hash->{SetFn}    = "WallDisplay_Set";
  $hash->{GetFn}    = "WallDisplay_Get";
  $hash->{AttrFn}   = "WallDisplay_Attr";
  $hash->{NotifyFn} = "WallDisplay_Notify";
  $hash->{AttrList} = "disable:0,1 floors:textField-long rooms:textField-long language:de,en dim colors:textField-long lampControl:keys,sliders fade theme:dark,light,night,navy themeColors:textField-long weatherDevice outdoorTemp neverControl "
                    . $readingFnAttributes;
  return;
}

sub WallDisplay_Define {
  my ($hash, $def) = @_;
  my ($name, $type, $io, $prefix, @rest) = split(/\s+/, $def);
  return "Usage: define <name> WallDisplay <MQTT2_DEVICE of the display> [<topic prefix>]" if !defined($io) || @rest;
  return "$io is not a valid device name" if $io !~ /^[A-Za-z0-9_.]+$/;
  return "$prefix is not a valid topic prefix" if defined($prefix) && $prefix !~ m{^[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*$};
  $hash->{TRANSPORT} = $io;
  $hash->{VERSION}   = $WallDisplay_Version;
  if (defined($prefix)) { $hash->{PREFIX} = $prefix; } else { delete $hash->{PREFIX}; }
  addToAttrList($_, "WallDisplay") foreach @WallDisplay_DevAttr;
  notifyRegexpChanged($hash, "global|$io", 0);
  WallDisplay_Later($hash) if $init_done;
  return;
}

sub WallDisplay_Undef {
  my ($hash) = @_;
  RemoveInternalTimer($hash);
  RemoveInternalTimer("$hash->{NAME}:ota");
  BlockingKill($hash->{helper}{ota}) if $hash->{helper}{ota};
  return;
}

sub WallDisplay_Delete {
  my ($hash, $name) = @_;
  setKeyValue("WallDisplay_ota_$name", undef);
  return;
}

# The message if the display says that its backlight cannot be changed, otherwise undef
sub WallDisplay_NoDim {
  my ($hash) = @_;
  return undef if ReadingsVal($hash->{TRANSPORT} // "", "info_dimmable", "") !~ /^(?:false|0)$/;
  return "dim: the backlight of this display is not connected and always on. LOLIN TFT-2.4: solder TFT_LED to D1 on the back, then restart the display";
}

sub WallDisplay_Rename {
  my ($new, $old) = @_;
  my (undef, $pw) = getKeyValue("WallDisplay_ota_$old");
  setKeyValue("WallDisplay_ota_$new", $pw);
  setKeyValue("WallDisplay_ota_$old", undef);
  return;
}

sub WallDisplay_Attr {
  my ($cmd, $name, $a, $v) = @_;
  my $hash = $defs{$name};
  if ($cmd eq "set") {
    if ($a eq "floors" || $a eq "rooms") {
      my (undef, $err) = WallDisplay_Lines($a, $v);
      # rooms may come before floors, get check tells whether both fit
      (undef, $err) = WallDisplay_Lines($a, $v, 1) if $err && $a eq "rooms";
      return $err if $err;
    } elsif ($a eq "dim") {
      return "dim: <seconds 5-86400, 0 = never> [<percent 0-100>]" if !(() = WallDisplay_Dim($v));   # counts the values, 0 percent is fine
      return WallDisplay_NoDim($hash) if $init_done && (WallDisplay_Dim($v))[0];
    } elsif ($a eq "colors") {
      my (undef, $err) = WallDisplay_Colors($v);
      return "colors: $err" if $err;
    } elsif ($a eq "lampControl") {
      return "lampControl: keys or sliders" if $v !~ /^(?:keys|sliders)$/;
    } elsif ($a eq "fade") {
      return "fade: seconds from 0 to 10, e.g. 1 or 0.5" if !WallDisplay_IsFade($v);
    } elsif ($a eq "theme") {
      return "theme: name of a theme (a-z, 0-9, _, at most 16 characters)" if $v !~ /^[a-z0-9_]{1,16}\z/;
    } elsif ($a eq "themeColors") {
      my (undef, $err) = WallDisplay_ThemeColors($v);
      return $err if $err;
    } elsif ($a eq "neverControl") {
      return "neverControl: invalid regular expression" if !defined(eval { qr/^(?:$v)$/ });
    }
  }
  WallDisplay_Later($hash) if $init_done && $a =~ /^(?:disable|floors|rooms|language|dim|colors|lampControl|fade|theme|themeColors|weatherDevice|outdoorTemp|neverControl)$/;
  return;
}

# Builds the plan again in a moment, so several changed attributes cause one new plan.
sub WallDisplay_Later {
  my ($hash) = @_;
  RemoveInternalTimer($hash, "WallDisplay_Rebuild");
  InternalTimer(gettimeofday() + 1, "WallDisplay_Rebuild", $hash, 0);
  return;
}

# ---------------------------------------------------------------- Configuration

# "id name" for floors, "id floor name" for rooms, one per line. $flat: a house without floors, rooms are "id name", too.
# Name: text or german|english
sub WallDisplay_Lines {
  my ($what, $text, $flat) = @_;
  my (@l, %seen);
  foreach my $line (split(/\n/, $text // "")) {
    $line =~ s/^\s+|[\s\\]+$//g;
    next if $line eq "" || $line =~ /^#/;
    my ($id, $floor, $label);
    if ($what eq "floors" || $flat) { ($id, $label) = split(/\s+/, $line, 2); }
    else                   { ($id, $floor, $label) = split(/\s+/, $line, 3); }
    return (undef, "$what: line \"$line\" is incomplete") if !defined($label);
    return (undef, "$what: \"$id\" is not a valid id (a-z, 0-9, _, at most 12 characters)") if $id !~ /^[a-z0-9_]{1,12}$/;
    return (undef, "$what: \"$id\" is reserved") if $what eq "rooms" && $id =~ /^(?:monitor|weather)$/;
    return (undef, "$what: \"$id\" is there twice") if $seen{$id}++;
    my ($n, $err) = WallDisplay_Label($label);
    return (undef, "$what: $id: $err") if $err;
    push @l, { id => $id, floor => $floor, name => $n };
  }
  return (undef, "$what: too many lines") if @l > ($what eq "floors" ? 10 : 24);
  return (\@l, undef);
}

# "seconds [percent]" => (seconds, percent) or nothing if it is wrong
sub WallDisplay_Dim {
  my ($v) = @_;
  return if $v !~ /^\s*(\d{1,5})(?:\s+(\d{1,3}))?\s*$/;
  my ($s, $p) = ($1, $2 // 10);
  return if $s > 86400 || ($s > 0 && $s < 5) || $p > 100;
  return ($s + 0, $p + 0);
}

sub WallDisplay_IsFade { my ($v) = @_; return $v =~ /^(?:\d(?:\.\d)?|10)\z/a ? 1 : 0; }

# ---------------------------------------------------------------- Color lamps

my @WallDisplay_Colors = qw(FF0000 FF7000 FFD800 00C800 00D8B0 40B0FF 0028FF 9000FF FF40A0);   # keys without the attribute colors

# "FF0000 2700K ..." => { colors => [...], whites => [...] } or (undef, reason)
sub WallDisplay_Colors {
  my ($v) = @_;
  my %l = (colors => [], whites => []);
  foreach my $x (grep { $_ ne "" } split(/[\s,\\]+/, $v // "")) {
    if    ($x =~ /^#?([0-9A-Fa-f]{6})\z/) { push @{$l{colors}}, uc($1); }
    elsif ($x =~ /^(\d{4,5})[Kk]\z/ && $1 >= 1000 && $1 <= 10000) { push @{$l{whites}}, $1 + 0; }
    else  { return (undef, "\"$x\" is neither a color like FF7000 nor a white like 2700K (1000K to 10000K)"); }
  }
  return (undef, "at most 9 colors and 4 whites") if @{$l{colors}} > 9 || @{$l{whites}} > 4;
  return (\%l, undef);
}
sub WallDisplay_ColorText { my ($l) = @_; return join(" ", @{$l->{colors}}, map { "${_}K" } @{$l->{whites}}); }

# What one lamp can do besides brightness: { ct => { cmd, min, max (kelvin), mired }, rgb => { cmd } }
sub WallDisplay_Caps {
  my ($n, $k) = @_;
  my %c;
  if ($k eq "hue") {
    my $t = AttrVal($n, "subType", "");
    $c{ct}  = { cmd => "ct", min => 2200, max => 6500, mired => 1 } if $t =~ /^(?:extcolordimmer|ctdimmer)$/;
    $c{rgb} = { cmd => "rgb" } if $t =~ /^(?:ext)?colordimmer$/;
  } elsif ($k =~ /^(?:zigbee|dimmer|tasmotalight)$/) {
    my $list = AttrVal($n, "setList", "");
    if ($list =~ /(?:^|\s)((?i:ct|color_temp))(?::(?:colorpicker,CT|slider),(\d+),\d+,(\d+)\S*)?(?=\s|$)/) {
      my ($cmd, $min, $max) = ($1, $2 // 154, $3 // 454);
      my $mired = $max < 1000;
      ($min, $max) = map { int(10000 / $_ + 0.5) * 100 } $max, $min || 1 if $mired;
      $c{ct} = { cmd => $cmd, min => $min, max => $max, mired => $mired } if $min >= 1000 && $max <= 10000 && $min < $max;
    }
    $c{rgb} = { cmd => $1 } if $list =~ /(?:^|\s)(\w+):colorpicker,(?:RGB|HEX)\b/ || $list =~ /(?:^|\s)(rgb)(?=\s|$)/;
  }
  if ($k eq "wled" && WallDisplay_Raw($n)) {                  # also RGB strips show whites, mixed from the colors
    $c{ct}  = { cmd => "", min => 2200, max => 6500 };
    $c{rgb} = { cmd => "rgb" };
  }
  if ($k eq "nanoleaf") {
    $c{ct}  = { cmd => "ct", min => 1200, max => 6500 };
    $c{rgb} = { cmd => "rgb" };
  }
  my $effects = WallDisplay_Effects($n, $k, $c{rgb} ? 1 : 0);
  $c{effect} = $effects if @{$effects->{names}};
  return \%c;
}

# WLED through its JSON interface: one command for everything, also while it is off
sub WallDisplay_Raw { my ($n) = @_; return AttrVal($n, "setList", "") =~ /(?:^|\s)apiraw(?=\s|:|$)/ ? 1 : 0; }
sub WallDisplay_Wled {
  my ($n, $json, $fade) = @_;
  return "set $n apiraw {\"on\":true,$json" . (defined($fade) ? sprintf(',"tt":%d', $fade * 10) : "") . "}";
}

# Effects with the same name everywhere. All others are shown as the lamp names them
my %WallDisplay_EffectNames = (
  colorloop => ["Farbkreis", "Color cycle"], random => ["Zufallsfarben", "Random colors"], candle => ["Kerze", "Candle"], fire => ["Kaminfeuer", "Fireplace"],
  fireplace => ["Kaminfeuer", "Fireplace"], prism => ["Prisma", "Prism"], sparkle => ["Funkeln", "Sparkle"], opal => ["Opal", "Opal"], glisten => ["Glitzern", "Glisten"],
  underwater => ["Unter Wasser", "Underwater"], cosmos => ["Kosmos", "Cosmos"], sunbeam => ["Sonnenstrahl", "Sunbeam"], enchant => ["Zauber", "Enchant"],
  sunrise => ["Sonnenaufgang", "Sunrise"], sunset => ["Sonnenuntergang", "Sunset"]);
# WLED has more than 200. These are offered without displayOptions effects, as far as the lamp has them
my @WallDisplay_WledEffects = ("Colorloop", "Rainbow", "Breathe", "Candle", "Fire 2012", "Pacifica", "Aurora", "Sunrise", "Twinklefox", "Colorwaves", "Fireworks", "Meteor");

# The effects of a lamp: { names => [as shown], set => { name => command }, now => { value of the reading => name }, other => { other name => name },
# first => [offered without displayOptions effects], stop => command }. Without set the name itself is the command.
# Nanoleaf lists them after its first answer, others in setList with # for a space.
# Names that would mean something else inside a FHEM command are left out
sub WallDisplay_Effects {
  my ($n, $k, $color) = @_;
  my ($list, @l, %f) = (AttrVal($n, "setList", ""));
  my $add = sub {                                             # value, name of the lamp, command
    my ($v, $x, $cmd) = @_;
    my $s = $WallDisplay_EffectNames{$x} ? $WallDisplay_EffectNames{$x}[$WallDisplay_Lang eq "en" ? 1 : 0] : $x;
    return if $f{set}{$s};
    push @l, $s;
    $f{set}{$s} = $cmd; $f{now}{$v} = $s;
    $f{other}{WallDisplay_EffectText($x)} = $s;
  };
  if ($k eq "nanoleaf") {
    my $x = $defs{$n}{helper}{effects};
    @l = grep { defined($_) && !ref($_) } @$x if ref($x) eq "ARRAY";
  } elsif ($k eq "wled" && WallDisplay_Raw($n)) {
    my $i = 0;
    foreach my $x (split(/,/, ReadingsVal($n, ".effects", ""))) {
      my $id = $i++;                                          # 0 = Solid, the color itself
      next if !$id || $x =~ /^(?:RSVD|-|\s*)$/;
      my $s = $x =~ tr/_/ /r;                                 # FHEM writes Fire_2012, WLED itself Fire 2012
      $add->($id, $WallDisplay_EffectNames{lc($s)} ? lc($s) : $s, WallDisplay_Wled($n, "\"seg\":{\"fx\":$id}"));
      $f{other}{WallDisplay_EffectText($_)} //= $f{now}{$id} foreach grep { defined($f{now}{$id}) } $x, $s;
    }
    $f{first} = [map { $f{other}{$_} // () } @WallDisplay_WledEffects];
  } elsif ($k eq "tasmotalight" && $color) {
    my $cmd = WallDisplay_Scheme($n);
    if (defined($cmd)) { $add->(2, "colorloop", "$cmd 2"); $add->(4, "random", "$cmd 4"); $f{stop} = "$cmd 0"; }
  } elsif ($k eq "hue") {
    if ($color) { $add->("colorloop", "colorloop", "set $n effect colorloop"); $f{stop} = "set $n effect none"; }
    foreach my $x (WallDisplay_HueEffects($n)) { $add->($x, $x, "set $n v2effect $x"); }
  } elsif ($k =~ /^(?:dimmer|zigbee)$/ && $list =~ /(?:^|\s)effect:(\S+)/) {
    my @x = map { s/#/ /gr } split(/,/, $1);
    shift @x if @x && $x[0] eq "select";
    my ($stop) = grep { my $s = $_; grep { $_ eq $s } @x } qw(stop_hue_effect stop_effect finish_effect none);
    $f{stop} = "set $n effect $stop" if $stop;
    # signals and not effects
    foreach my $x (grep { !/^(?:blink|breathe|okay|channel_change|finish_effect|stop_effect|stop_hue_effect|none|noArg|textField\S*|slider|selectnumbers|[{].*)$/ } @x) { $add->($x, $x, "set $n effect $x") if WallDisplay_EffectOk($x); }
  }
  $f{names} = [grep { WallDisplay_EffectOk($_) } @l];
  return \%f;
}
sub WallDisplay_EffectOk { my ($s) = @_; return length($s) <= 40 && $s =~ /^[^ ]+(?: [^ ]+)*\z/ && $s !~ /[^ !#&'()*+,.\/0-9?A-Z_a-z\x{80}-\x{10FFFF}-]/; }

# Effects of newer Hue lamps, known after the bridge has reported them
sub WallDisplay_HueEffects {
  my ($n) = @_;
  my $io = $defs{$n}{IODev};
  return if ref($io) ne "HASH" || !$io->{has_v2_api} || !defined(&HUEBridge_V2IdOfV1Id) || ($defs{$n}{helper}{devtype} // "") ne "";
  my $id = eval { HUEBridge_V2IdOfV1Id($io, "light", "/lights/$defs{$n}{ID}") };
  my $l  = eval { $io->{helper}{resource}{by_id}{$id}{effects}{effect_values} } if $id;
  return if ref($l) ne "ARRAY";
  return grep { !ref($_) && /^[a-z_]{1,30}\z/ && $_ ne "no_effect" } @$l;
}

# FHEM command for the color cycles of Tasmota (Scheme): from setList, otherwise next to the topic of the color. undef if there is none
sub WallDisplay_Scheme {
  my ($n) = @_;
  my $list = AttrVal($n, "setList", "");
  return "set $n $1" if $list =~ m{^\s*(\w+)(?::\S+)?\s+[^\s\{]+/SCHEME\s*$}im;
  my ($topic) = $list =~ m{^\s*\w+(?::\S+)?\s+([\w./-]+)/COLOR1?(?:\s|$)}im;
  my $io = $defs{$n}{IODev};
  $io = ref($io) eq "HASH" ? $io->{NAME} : AttrVal($n, "IODev", "");
  return undef if !defined($topic) || ($io // "") !~ /^[\w.]+\z/;
  return "set $io publish $topic/Scheme";
}
# For the plan, like all other texts there
sub WallDisplay_EffectLabel { my ($s) = @_; return $unicodeEncoding ? $s : WallDisplay_EffectText($s); }
# The same text from two sources, one may hold characters and the other bytes
sub WallDisplay_EffectText { my ($s) = @_; utf8::encode($s) if utf8::is_utf8($s); return $s; }
# 98_AuroraEvents reports the effect of a Nanoleaf at once, 31_Aurora itself only every few minutes
sub WallDisplay_AuroraEvents {
  my ($n) = @_;
  my ($v) = grep { ($defs{$_}{TYPE} // "") eq "AuroraEvents" && ($defs{$_}{AURORA} // "") eq $n } sort keys %defs;
  return $v;
}
# Place of the running effect in the list, undef = no effect, -1 = one that is not in the list
sub WallDisplay_EffectState {
  my ($e, $n) = @_;
  my $c = $e->{caps}{$n}{effect};
  my $now = ReadingsVal($n, $e->{kind} eq "tasmotalight" ? "Scheme" : "effect", "");
  if ($e->{kind} eq "nanoleaf") {
    return undef if ReadingsVal($n, "colormode", "") ne "effect";
    my $v = WallDisplay_AuroraEvents($n);
    $now = ReadingsVal($v, "effect", $now) if defined($v) && ReadingsVal($v, "state", "") eq "connected";
  } elsif ($e->{kind} =~ /^(?:wled|tasmotalight)$/) {
    return undef if $now !~ /^[1-9]\d*\z/a;                    # 0 = the color itself
  } elsif ($e->{kind} eq "hue") {
    my $v2 = ReadingsVal($n, "v2effect", "no_effect");
    $now = $v2 if $v2 !~ /^(?:no_effect|)\z/;
    return undef if $now =~ /^(?:none|)\z/;
  } elsif ($e->{kind} eq "zigbee") {                          # reports everything together, so the times say nothing
    return undef if $now =~ /^(?:|none|null|set .*|blink|breathe|okay|channel_change|finish_effect|stop_effect|stop_hue_effect)\z/;
  } else {
    my $m = ReadingsVal($n, "colormode", ReadingsVal($n, "color_mode", ""));
    return undef if $now eq "" || ($m ne "" && $m !~ /^effect/);
    my $at = ReadingsTimestamp($n, "effect", "");             # the last command counts
    foreach (qw(ct rgb)) { my $x = $e->{caps}{$n}{$_}; return undef if $x && ReadingsTimestamp($n, $x->{cmd}, "") ge $at; }
  }
  return -1 if !$e->{effects};
  $now = $c->{now}{$now} // $now;
  $now = WallDisplay_EffectText($now);
  my ($i) = grep { WallDisplay_EffectText($e->{effects}[$_]) eq $now } 0 .. $#{$e->{effects}};
  return $i // -1;
}

# Four whites spread evenly between warmest and coldest. Even steps for the eye are steps in mired, not in kelvin
sub WallDisplay_Spread {
  my ($min, $max) = @_;
  my ($a, $b) = (1e6 / $min, 1e6 / $max);
  my %seen;
  return grep { !$seen{$_}++ } $min, (map { int(1e4 / ($a + ($b - $a) * $_ / 3) + 0.5) * 100 } 1, 2), $max;
}

# Adds white and color to a light. Several lamps: only what all of them can do
sub WallDisplay_Lamp {
  my ($e) = @_;
  my $o = $e->{opt};
  foreach (qw(color white colors effects fade)) { return "displayOptions: $_ only fits lamps with brightness" if defined($o->{$_}) && !$e->{dim}; }
  return undef if !$e->{dim};
  return "displayOptions: color is 0 or 1" if defined($o->{color}) && $o->{color} !~ /^[01]$/;
  return "displayOptions: fade is a time from 0 to 10 seconds" if defined($o->{fade}) && !WallDisplay_IsFade($o->{fade});
  $e->{fade} = $o->{fade} // $WallDisplay_Fade;
  return "displayOptions: white is 0 or a range like 2200-6500" if defined($o->{white}) && ($o->{white} !~ /^(?:0|(\d{4,5})-(\d{4,5}))$/ || (defined($1) && ($1 < 1000 || $2 > 10000 || $1 >= $2)));
  my %c = map { $_ => WallDisplay_Caps($_, $e->{kind}) } @{$e->{members}};
  if ($e->{kind} eq "hue") {                                  # groups and unknown lamps have no subType
    foreach (values %c) {
      $_->{rgb} //= { cmd => "rgb" } if $o->{color};
      $_->{ct}  //= { cmd => "ct", min => 2200, max => 6500, mired => 1 } if $o->{white};
    }
  }
  my $all = sub { my ($w) = @_; return !grep { !$_->{$w} } values %c; };
  return "displayOptions: no command for colors found, setList needs e.g. rgb:colorpicker,RGB" if $o->{color} && !$all->("rgb");
  return "displayOptions: no command for the white found, setList needs e.g. ct:colorpicker,CT,154,1,500" if $o->{white} && !$all->("ct");
  $e->{caps} = \%c;
  $e->{color} = 1 if $all->("rgb") && ($o->{color} // 1);
  if ($all->("ct") && ($o->{white} // 1)) {
    my ($min, $max) = $o->{white} ? split(/-/, $o->{white}) : (0, 99999);
    if (!$o->{white}) { foreach (values %c) { $min = $_->{ct}{min} if $_->{ct}{min} > $min; $max = $_->{ct}{max} if $_->{ct}{max} < $max; } }
    $e->{white} = [$min + 0, $max + 0] if $min < $max;
  }
  if (($o->{effects} // "") ne "0" && $all->("effect") && @{$e->{members}} == 1) {
    my $f = $c{$e->{members}[0]}{effect};
    my @l = @{$f->{names}};
    if (defined($o->{effects})) {                             # only these, in this order
      my %has = (%{$f->{other} // {}}, map { WallDisplay_EffectText($_) => $_ } @l);
      my @want = map { s/^\s+|\s+$//gr } split(/,/, $o->{effects});
      my @no = grep { !defined($has{WallDisplay_EffectText($_)}) } @want;
      $e->{note} = "displayOptions: effects: the lamp has no effect \"" . join("\", \"", @no) . "\"" if @no;   # deleted in the app: not a reason to lose the lamp
      @l = grep { defined($_) } map { $has{WallDisplay_EffectText($_)} } @want;
    }
    elsif ($f->{first}) { my %has = map { $_ => 1 } @l; @l = grep { $has{$_} } @{$f->{first}}; }
    splice(@l, $WallDisplay_MaxEffects) if @l > $WallDisplay_MaxEffects;
    $e->{effects} = \@l if @l;
  }
  my $err;
  ($e->{own}, $err) = WallDisplay_Colors($o->{colors});
  return $err ? "displayOptions: colors: $err" : undef;
}

# Which white keys a lamp gets: its own, those of the display or four spread evenly
sub WallDisplay_Whites {
  my ($e, $all) = @_;
  my ($min, $max) = @{$e->{white}};
  my ($l) = grep { @$_ } $e->{own}{whites}, $all->{whites};
  return [WallDisplay_Spread($min, $max)] if !$l;
  return [map { $_ < $min ? $min : $_ > $max ? $max : $_ } @$l];
}

# The color of a lamp as (red, green, blue) from the reading of its command or rgb. Empty if there is none: after a command FHEM
# writes "set hex FF7000" into the reading hex, and most zigbee2mqtt lamps never report a color there
sub WallDisplay_Rgb {
  my ($n, $cmd) = @_;
  foreach ($cmd, "rgb") { return map { hex($_) } $1, $2, $3 if ReadingsVal($n, $_, "") =~ /^#?([0-9A-Fa-f]{2})([0-9A-Fa-f]{2})([0-9A-Fa-f]{2})\b/; }
  return;
}
# zigbee2mqtt also reports hue and saturation, calculated without gamma
sub WallDisplay_HueSat {
  my ($e, $n) = @_;
  my $k = $e->{kind};
  return if $k !~ /^(?:zigbee|nanoleaf)$/;
  my ($h, $s) = map { ReadingsVal($n, $_, "") } "hue", $k eq "nanoleaf" ? "sat" : "saturation";
  return if $h !~ /^\d+(?:\.\d+)?\z/ || $s !~ /^\d+(?:\.\d+)?\z/ || $h > 360 || $s > 100;
  return ($h, $s);
}
sub WallDisplay_FromHueSat {
  my ($h, $s, $plain) = @_;
  return map {
    my $k = $_ + $h / 60; $k -= 6 while $k >= 6;
    my ($m) = sort { $a <=> $b } $k, 4 - $k, 1;
    my $v = 1 - $s / 100 * ($m > 0 ? $m : 0);
    255 * ($plain ? $v : $v <= 0.0031308 ? 12.92 * $v : 1.055 * $v ** (1 / 2.4) - 0.055);
  } 5, 3, 1;
}
# Hue and saturation of white light in mired. If a lamp reports something else, it shows a color
my @WallDisplay_White = ([154, 50, 9], [180, 50, 10], [200, 46, 24], [250, 40, 49], [300, 36, 67], [366, 30, 86], [455, 27, 92], [500, 25, 95]);
sub WallDisplay_IsWhite {
  my ($ct, $h, $s) = @_;
  $ct = 1e6 / $ct if $ct > 1000;
  my ($a, $b) = @WallDisplay_White[0, 0];
  foreach (@WallDisplay_White) { ($a, $b) = ($b, $_); last if $ct <= $_->[0]; }
  my $p = $b->[0] > $a->[0] ? ($ct - $a->[0]) / ($b->[0] - $a->[0]) : 0;
  $p = $p < 0 ? 0 : $p > 1 ? 1 : $p;
  my ($wh, $ws) = map { $a->[$_] + ($b->[$_] - $a->[$_]) * $p } 1, 2;
  return abs($s - $ws) <= 8 && ($ws <= 25 || abs($h - $wh) <= 5) ? 1 : 0;
}

# Tasmota reports all channels in one value, RRGGBB and then up to two whites: (red, green, blue, 1 if only the white is on)
sub WallDisplay_Channels {
  my ($n, $cmd) = @_;
  foreach ($cmd, "rgb", "Color") {
    next if ReadingsVal($n, $_, "") !~ /^#?([0-9A-Fa-f]{2})([0-9A-Fa-f]{2})([0-9A-Fa-f]{2})((?:[0-9A-Fa-f]{2}){0,2})\z/;
    my ($r, $g, $b, $w) = (hex($1), hex($2), hex($3), $4);
    return ($r, $g, $b, !$r && !$g && !$b && $w =~ /[^0]/ ? 1 : 0);
  }
  return;
}

# White mixed from red, green and blue, after Tanner Helland as WLED does it: kelvin => (red, green, blue)
sub WallDisplay_FromKelvin {
  my ($k) = @_;
  my $t = $k / 100;
  my @v = $t <= 66 ? (255, 99.4708025861 * log($t) - 161.1195681661, $t <= 19 ? 0 : 138.5177312231 * log($t - 10) - 305.0447927307)
                   : (329.698727446 * ($t - 60) ** -0.1332047592, 288.1221695283 * ($t - 60) ** -0.0755148492, 255);
  return map { $_ < 0 ? 0 : $_ > 255 ? 255 : int($_ + 0.5) } @v;
}
# The other way round: kelvin if the color is such a white between min and max, undef if it is another color
sub WallDisplay_ToKelvin {
  my ($min, $max, @rgb) = @_;
  my ($best, $diff);
  for (my $k = $min; $k <= $max; $k += 50) {
    my @v = WallDisplay_FromKelvin($k);
    my ($d) = sort { $b <=> $a } map { abs($v[$_] - $rgb[$_]) } 0 .. 2;
    ($best, $diff) = ($k, $d) if !defined($diff) || $d < $diff;
  }
  return defined($diff) && $diff <= 5 ? $best : undef;
}

# The device of 98_LampRoutine.pm for sleep and wake-up light of a lamp, undef if there is none
sub WallDisplay_Routine {
  my ($e) = @_;
  return undef if !$e->{dim};
  my ($n) = grep { ($defs{$_}{TYPE} // "") eq "LampRoutine" && ($defs{$_}{LAMP} // "") eq $e->{dev} && !AttrVal($_, "disable", 0) } sort keys %defs;
  return $n;
}
sub WallDisplay_Wakes { my ($e) = @_; return AttrVal($e->{routine}, "wakeTime", "") =~ /\d/ ? 1 : 0; }
# sleep: minutes left, only while it runs. wake: next time, wake_on: 0 off, 1 on, 2 running
sub WallDisplay_RoutineState {
  my ($e, $lang) = @_;
  my $n = $e->{routine};
  my $run = ReadingsVal($n, "running", "none");
  my %s;
  $s{sleep} = ReadingsNum($n, "minutesLeft", 1) if $run eq "sleep";
  return \%s if !WallDisplay_Wakes($e);
  $s{wake_on} = $run eq "wake" ? 2 : ReadingsVal($n, "wake", "on") eq "on" ? 1 : 0;
  if (ReadingsVal($n, "next", "") =~ /^(\d{4})-(\d\d)-(\d\d) (\d\d:\d\d)\z/) {
    my $day = (localtime(POSIX::mktime(0, 0, 12, $3, $2 - 1, $1 - 1900, 0, 0, -1)))[6];
    $s{wake} = ($lang eq "en" ? qw(Sun Mon Tue Wed Thu Fri Sat) : qw(So Mo Di Mi Do Fr Sa))[$day] . " $4";
  }
  return \%s;
}

# State of a color lamp: (effect => place in the list), (ct => kelvin) or (rgb => RRGGBB with full brightness), nothing if unknown
sub WallDisplay_LampState {
  my ($e, $n) = @_;
  my $c = $e->{caps}{$n};
  if ($c->{effect}) {                                         # while an effect runs, color and white are old values
    my $i = WallDisplay_EffectState($e, $n);
    return $i < 0 ? () : (effect => $i) if defined($i);
  }
  my ($white, $color) = ($e->{white} && $c->{ct}, $e->{color} && $c->{rgb});
  if ($e->{kind} eq "wled") {                                 # knows only colors
    my @v = WallDisplay_Rgb($n, "rgb");
    my $k = @v && $white ? WallDisplay_ToKelvin(@{$e->{white}}, @v) : undef;
    return (ct => $k) if defined($k);
    $white = undef;
  } elsif ($e->{kind} eq "tasmotalight" && $color) {
    my @v = WallDisplay_Channels($n, $color->{cmd});
    return if !@v;
    if ($v[3]) { $color = undef; return (rgb => "FFFFFF") if !$white; }
    else { return WallDisplay_Full(@v[0 .. 2]); }
  } elsif ($white && $color) {
    my $m = ReadingsVal($n, "colormode", ReadingsVal($n, "color_mode", ""));
    my @hs = WallDisplay_Rgb($n, $c->{rgb}{cmd}) ? () : WallDisplay_HueSat($e, $n);
    my $pale = @hs && ReadingsVal($n, $c->{ct}{cmd}, "") =~ /^([1-9]\d*)/ ? WallDisplay_IsWhite($1, @hs) : undef;   # without color_mode
    my $later = $pale // ReadingsTimestamp($n, $c->{ct}{cmd}, "") ge ReadingsTimestamp($n, $c->{rgb}{cmd}, ReadingsTimestamp($n, "rgb", ""));
    if ($m ne "" ? $m =~ /^(?:ct|color_temp)$/ : $later) { $color = undef; } else { $white = undef; }
  }
  if ($white) {
    my ($v) = map { ReadingsVal($n, $_, "") =~ /^(\d+)/ ? $1 : () } $white->{cmd}, $e->{kind} eq "tasmotalight" ? ("CT", "ct") : ();
    return if !$v;
    $v = 1e6 / $v if $v < 1000;                               # mired
    $v = int($v / 10 + 0.5) * 10;
    return (ct => $v) if $v >= 1000 && $v <= 10000;
  } elsif ($color) {
    my @v = $e->{kind} eq "nanoleaf" ? () : WallDisplay_Rgb($n, $color->{cmd});   # there it contains the brightness
    if (!@v) { my @hs = WallDisplay_HueSat($e, $n); @v = WallDisplay_FromHueSat(@hs, $e->{kind} eq "nanoleaf") if @hs; }
    return if !@v;
    return WallDisplay_Full(@v);
  }
  return;
}
# The color at full brightness
sub WallDisplay_Full {
  my @v = @_;
  my ($top) = sort { $b <=> $a } @v;
  return $top ? (rgb => sprintf("%02X%02X%02X", map { int($_ * 255 / $top + 0.5) } @v)) : ();
}

# Commands for a new white or color, one per lamp, because the names of the commands may differ
sub WallDisplay_LampCommands {
  my ($e, $what, $v) = @_;
  my @l;
  my ($k, $fade) = ($e->{kind}, $e->{fade});
  foreach my $n (@{$e->{members}}) {
    my $c = $e->{caps}{$n}{$what};
    if ($what eq "effect") {
      my $name = $e->{effects}[$v];
      push @l, $c->{set}{$name} // "set $n effect $name";
      next;
    }
    if ($k eq "wled") {                                       # a color alone neither ends an effect nor switches on
      my @rgb = $what eq "ct" ? WallDisplay_FromKelvin($v) : map { hex($_) } unpack("(A2)3", $v);
      push @l, WallDisplay_Wled($n, sprintf('"seg":{"fx":0,"col":[[%d,%d,%d]]}', @rgb), WallDisplay_OwnFade($e));
      next;
    }
    my $x = $what eq "ct" && $c->{mired} ? int(1e6 / $v + 0.5) : $v;
    my $f = $e->{caps}{$n}{effect};
    my (undef, $p) = WallDisplay_Light($e, $n);
    $p = $WallDisplay_LastPct{$n} // 0 if $p <= 0;            # off: as bright as before, otherwise it would be 100 %
    if ($f && $f->{stop} && defined(WallDisplay_EffectState($e, $n))) {
      push @l, $k eq "hue" && ReadingsVal($n, "v2effect", "no_effect") !~ /^(?:no_effect|)\z/ ? "set $n v2effect no_effect" : $f->{stop};
    }
    my $more = "";
    if ($k eq "tasmotalight") {
      if ($what eq "rgb") { $x = join("", map { sprintf("%02X", int(hex($_) * ($p || 100) / 100 + 0.99)) } unpack("(A2)3", $v)); }   # the color contains the brightness
      else { push @l, "set $n $c->{cmd} $x"; push @l, "set $n pct $p" if $p > 0; next; }   # the white has its own
    } elsif ($k eq "hue") {
      $more = " : pct $p" if $what eq "rgb" && $p > 0;        # there a color contains the brightness, so it is sent along
      $more .= sprintf(" : transitiontime %d", $fade * 10);
    } elsif ($k eq "nanoleaf" && $what eq "rgb") {
      $more = " : pct $p" if $p > 0;
    }
    push @l, "set $n $c->{cmd} $x$more";
  }
  return @l;
}

# WLED fades by itself. A time of its own is only sent if somebody asks for one
sub WallDisplay_OwnFade { my ($e) = @_; return defined($e->{opt}{fade}) || $e->{fadeSet} ? $e->{fade} : undef; }

# A long press on a color key puts the present color there. It goes where the list came from: the lamp or the display.
# Other displays with the same list get the new one, too.
sub WallDisplay_SaveColor {
  my ($hash, $e, $w) = @_;
  my ($what) = grep { defined($w->{$_}) } qw(rgb ct);
  return undef if keys(%$w) != 2 || !$what || $w->{save} !~ /^[0-8]\z/a || !WallDisplay_LampValue($e, $what, $w->{$what});
  my $kind = $what eq "ct" ? "whites" : "colors";
  my $name = $hash->{NAME};
  my $all  = $hash->{helper}{c}{palette};
  my $own  = @{$e->{own}{$kind}} ? 1 : 0;
  my @keys = $what eq "ct" ? @{WallDisplay_Whites($e, $all)} : @{$own ? $e->{own}{colors} : $all->{colors}};
  return undef if $w->{save} > $#keys;
  $keys[$w->{save}] = $w->{$what};
  if ($own) {
    my $t = join(",", split(/ /, WallDisplay_ColorText({ %{$e->{own}}, $kind => \@keys })));
    my $o = AttrVal($e->{dev}, "displayOptions", "");
    return undef if $o !~ s/(^|\s)colors=(?:"[^"]*"|'[^']*'|\S+)/$1colors=$t/;
    return ["attr $e->{dev} displayOptions " . $o =~ s/;/;;/gr];
  }
  my $t   = WallDisplay_ColorText({ %$all, $kind => \@keys });
  my $old = AttrVal($name, "colors", "");
  return [map { "attr $_ colors $t" } $name, grep { $_ ne $name && $defs{$_}{TYPE} eq "WallDisplay" && AttrVal($_, "colors", "") eq $old } sort keys %defs];
}

sub WallDisplay_LampValue {
  my ($e, $what, $v) = @_;
  return $e->{color} && $v =~ /^[0-9A-F]{6}\z/a if $what eq "rgb";
  return $e->{effects} && $v =~ /^[0-9]{1,2}\z/a && $v < @{$e->{effects}} if $what eq "effect";
  return $e->{white} && $v =~ /^[0-9]{4,5}\z/a && $v >= $e->{white}[0] && $v <= $e->{white}[1];
}

# "lamp=#FF8800 background=#101010" => ({lamp => "#FF8800", ...}, undef) or (undef, reason)
sub WallDisplay_ThemeColors {
  my ($v) = @_;
  my %c;
  foreach my $x (grep { $_ ne "" && $_ ne "\\" } split(/[\s,]+/, $v // "")) {
    return (undef, "themeColors: \"$x\" is not <name>=#RRGGBB") if $x !~ /^([a-z_]+)=#?([0-9A-Fa-f]{6})\z/;
    my ($n, $rgb) = ($1, "#" . uc($2));
    return (undef, "themeColors: unknown name $n, possible are @WallDisplay_ThemeColors") if !grep { $_ eq $n } @WallDisplay_ThemeColors;
    $c{$n} = $rgb;
  }
  return (\%c, undef);
}

# Message with the colours of the display
sub WallDisplay_Theme {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  my ($c) = WallDisplay_ThemeColors(AttrVal($name, "themeColors", ""));
  $c //= {};
  return sprintf('{"name":"%s","colors":{%s}}', AttrVal($name, "theme", "dark"), join(",", map { qq("$_":"$c->{$_}") } sort keys %$c));
}

# Text as characters, independent of the encoding FHEM uses internally
sub WallDisplay_Chars { my ($s) = @_; return $unicodeEncoding ? $s : Encode::decode("UTF-8", $s); }

# "Decke|Ceiling" => JSON text or object
sub WallDisplay_Label {
  my ($text) = @_;
  my ($de, $en, @rest) = map { my $s = $_; $s =~ s/^\s+|\s+$//g; $s } split(/\|/, $text);
  return (undef, "more than two languages") if @rest;
  $de = $en if !defined($de) || $de eq "";
  $en = $de if !defined($en) || $en eq "";
  foreach my $s ($de, $en) {
    return (undef, "label is empty") if !defined($s) || $s eq "";
    return (undef, "label \"$s\" is longer than 20 characters") if length(WallDisplay_Chars($s)) > 20;
    return (undef, "label contains control characters") if $s =~ /[\x00-\x1f]/;
  }
  my ($d, $e) = map { my $s = $_; $s =~ s/(["\\])/\\$1/g; $s } ($de, $en);
  return ($d eq $e ? qq("$d") : qq({"de":"$d","en":"$e"}), undef);
}

# Label of a device: displayName or option name, else alias, else the device name, shortened if necessary
sub WallDisplay_DeviceLabel {
  my ($n, $own) = @_;
  return WallDisplay_Label($own) if defined($own);
  my $s = WallDisplay_Chars(AttrVal($n, "alias", $n));
  $s =~ s/[\x00-\x1f|]/ /g;
  $s = substr($s, 0, 20);
  $s = Encode::encode("UTF-8", $s) if !$unicodeEncoding;
  return WallDisplay_Label($s);
}

sub WallDisplay_Field {
  my ($n) = @_;
  my $f = lc($n);
  $f =~ s/[^a-z0-9]+/_/g;
  return substr($f, 0, 16);
}

# Recognises the type of a device, "" if unknown
sub WallDisplay_Detect {
  my ($n) = @_;
  my $t = $defs{$n}{TYPE} // "";
  return "hue"      if $t eq "HUEDevice";
  return "wfrac"    if $t eq "WFRAC";
  return "somfy"    if $t eq "SOMFY";
  return "tplink"   if $t eq "TPLinkHS110";
  return "nanoleaf" if $t eq "Aurora";
  my $m    = lc(AttrVal($n, "model", ""));
  my $list = AttrVal($n, "setList", "");
  if ($t eq "MQTT2_DEVICE") {
    return "wled"    if $m =~ /wled/;
    return "zigbee"  if $m =~ /^zigbee2mqtt_light/;
    return $list =~ /(?:^|\s)pct\b/ ? "tasmotalight" : "tasmota" if $m =~ /^tasmota/;
  }
  return "shutter" if $list =~ /(?:^|\s)open\b/  && $list =~ /(?:^|\s)close\b/;
  return "dimmer"  if $list =~ /(?:^|\s)pct\b/   && $list =~ /(?:^|\s)on\b/;
  return "switch"  if $list =~ /(?:^|\s)on\b/    && $list =~ /(?:^|\s)off\b/;
  return "";
}

my %WallDisplay_Options = map { $_ => 1 }
  qw(type field id order members source channel mirror guarded dimmable power powerDelay before min max step modes fans light color white colors effects fade);
my %WallDisplay_MonitorOptions = map { $_ => 1 } qw(display field order name reading timeReading maxAge closed open);
my %WallDisplay_MonitorKinds = (
  contact => { type => "contact", reading => "contact" },   motion => { type => "motion", reading => "occupancy" },
  power   => { type => "power",   reading => "power" },     gate   => { type => "contact", reading => "" },
);

# One element of a room from the attributes of a device: (element, undef) or (undef, reason)
sub WallDisplay_Element {
  my ($n) = @_;
  my ($rest, $o) = parseParams(AttrVal($n, "displayOptions", ""));
  return (undef, "displayOptions: \"$rest->[0]\" is not name=value") if @$rest;
  foreach (keys %$o) { return (undef, "displayOptions: unknown option $_") if !$WallDisplay_Options{$_}; }
  my @g = split(/,/, $o->{members} // $o->{source} // $n);
  return (undef, "displayOptions: members and source exclude each other") if defined($o->{members}) && defined($o->{source});
  return (undef, "displayOptions: members is empty") if !@g;
  foreach (@g, defined($o->{power}) ? $o->{power} : ()) { return (undef, "displayOptions: device $_ does not exist") if !defined($defs{$_}); }
  my $k = $o->{type} // WallDisplay_Detect($g[0]);
  return (undef, "type not recognised, please set displayOptions type=...") if $k eq "";
  my $t = $WallDisplay_Types{$k};
  return (undef, "displayOptions: unknown type $k") if !$t;
  return (undef, "displayOptions: channel only fits type=tasmota") if defined($o->{channel}) && $k ne "tasmota";
  return (undef, "displayOptions: channel is invalid") if defined($o->{channel}) && $o->{channel} !~ /^[A-Za-z0-9_]+$/;
  return (undef, "displayOptions: powerDelay is not a number") if ($o->{powerDelay} // 0) !~ /^\d{1,3}$/;
  return (undef, "displayOptions: order is not a number") if ($o->{order} // 0) !~ /^\d{1,4}$/;
  return (undef, "displayOptions: only one device is possible for type=$k") if @g > 1 && $t->{class} > 0;
  my %e = (dev => $n, id => $o->{id} // $n, field => $o->{field} // WallDisplay_Field($n), kind => $k, class => $t->{class},
           members => \@g, order => $o->{order} // 50, dim => $t->{dim} && ($o->{dimmable} // 1), opt => $o);
  return (undef, "field \"$e{field}\" is invalid (a-z, 0-9, _, at most 16 characters)") if $e{field} !~ /^[a-z0-9_]{1,16}$/;
  return (undef, "id \"$e{id}\" is invalid (at most 40 characters)") if $e{id} !~ /^[A-Za-z0-9_.-]{1,40}$/;
  my $err;
  ($e{name}, $err) = WallDisplay_DeviceLabel($n, AttrVal($n, "displayName", undef));
  return (undef, "displayName: $err") if $err;
  $e{type} = $k eq "wfrac" ? "climate" : $k eq "somfy" ? "shutter_estimated" : $k eq "shutter" ? "shutter"
           : $e{dim} ? "light" : $o->{guarded} ? "guarded_switch" : "switch";
  return (undef, "displayOptions: guarded only fits switches") if $o->{guarded} && $e{type} ne "guarded_switch";
  # The home page counts lamps and other devices separately. Only a word for the display, it changes nothing about switching
  return (undef, "displayOptions: light is 0 or 1") if defined($o->{light}) && $o->{light} !~ /^[01]$/;
  return (undef, "displayOptions: light only fits switches") if defined($o->{light}) && $e{type} !~ /switch$/;
  $e{lamp} = $o->{light} // ($k =~ /^(?:wled|nanoleaf)$/ || ("$n $e{name} " . AttrVal($n, "alias", "")) =~ /licht|lampe|leuchte|light|lamp/i ? 1 : 0) if $e{type} =~ /switch$/;
  $err = WallDisplay_Lamp(\%e);
  return (undef, $err) if $err;
  if ($e{class} == 1) {
    my %l = (min => $o->{min} // 18, max => $o->{max} // 30, step => $o->{step} // 0.5,
             modes => [split(/,/, $o->{modes} // "auto,cool,heat,dry,fan")], fans => [split(/,/, $o->{fans} // "auto,1,2,3,4")]);
    foreach (qw(min max step)) { return (undef, "displayOptions: $_ is not a number") if $l{$_} !~ /^\d{1,2}(?:\.\d)?$/; }
    return (undef, "displayOptions: min, max or step do not fit") if $l{min} >= $l{max} || $l{step} <= 0;
    foreach (@{$l{modes}}) { return (undef, "displayOptions: unknown mode $_") if !/^(?:auto|cool|heat|dry|fan)$/; }
    foreach (@{$l{fans}})  { return (undef, "displayOptions: fan \"$_\" is invalid") if !/^[a-z0-9_]{1,8}$/; }
    $e{limits} = \%l;
  }
  return (\%e, undef);
}

sub WallDisplay_MonitorElement {
  my ($n) = @_;
  my ($rest, $o) = parseParams(AttrVal($n, "displayMonitor", ""));
  my $k = @$rest == 1 ? $WallDisplay_MonitorKinds{$rest->[0]} : undef;
  return (undef, "displayMonitor: starts with contact, motion, power or gate") if !$k;
  foreach (keys %$o) { return (undef, "displayMonitor: unknown option $_") if !$WallDisplay_MonitorOptions{$_}; }
  my %e = (dev => $n, kind => $rest->[0], type => $k->{type}, field => $o->{field} // WallDisplay_Field($n), order => $o->{order} // 50,
           reading => $o->{reading} // $k->{reading}, maxAge => $o->{maxAge} // 0, closed => $o->{closed} // "closed", open => $o->{open} // "open");
  $e{timeReading} = $o->{timeReading} // $e{reading};
  return (undef, "displayMonitor: maxAge is not a number") if $e{maxAge} !~ /^\d{1,8}$/;
  return (undef, "displayMonitor: order is not a number") if $e{order} !~ /^\d{1,4}$/;
  return (undef, "displayMonitor: field \"$e{field}\" is invalid") if $e{field} !~ /^[a-z0-9_]{1,16}$/;
  my $err;
  ($e{name}, $err) = WallDisplay_DeviceLabel($n, $o->{name});
  return (undef, "displayMonitor: $err") if $err;
  return (\%e, undef);
}

# Reads all attributes and returns the complete configuration with the messages of the plan
sub WallDisplay_Build {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  my (%c, @p);
  local $WallDisplay_Lang = AttrVal($name, "language", "de") eq "en" ? "en" : "de";
  local $WallDisplay_Fade = AttrVal($name, "fade", 1);
  my ($floors, $e1) = WallDisplay_Lines("floors", AttrVal($name, "floors", ""));
  my $flat = AttrVal($name, "floors", "") !~ /^\s*[^#\s\\]/m;       # no floors: the display shows the rooms at once
  my ($rooms,  $e2) = WallDisplay_Lines("rooms",  AttrVal($name, "rooms", ""), $flat);
  push @p, grep { $_ } ($e1, $e2);
  $floors //= []; $rooms //= [];
  my %floor = map { $_->{id} => 1 } @$floors;
  push @p, map { "rooms: floor $_->{floor} of $_->{id} is missing in floors" } grep { !$flat && !$floor{$_->{floor}} } @$rooms;
  push @p, "rooms without floors need firmware 0.10.0 on the display" if $flat && @$rooms && WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 10);
  push @p, grep { $_ } WallDisplay_NoDim($hash) if (WallDisplay_Dim(AttrVal($name, "dim", "0")))[0];
  if (AttrVal($name, "theme", "") ne "" || AttrVal($name, "themeColors", "") ne "") {
    my $theme = AttrVal($name, "theme", "dark");
    my @has   = split(/,/, ReadingsVal($hash->{TRANSPORT}, "info_themes", ""));
    if (WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 14)) { push @p, "theme and themeColors need firmware 0.14.0 on the display"; }
    elsif (@has && !grep { $_ eq $theme } @has) { push @p, "theme $theme is not in the firmware of the display, it has " . join(", ", @has) . ". It shows dark"; }
  }
  $c{rooms} = [grep { $flat || $floor{$_->{floor}} } @$rooms];
  my %room  = map { $_->{id} => [] } @{$c{rooms}};
  my $never = AttrVal($name, "neverControl", "");
  my (%id, @monitor);

  foreach my $n (sort keys %defs) {
    my $r = AttrVal($n, "displayRoom", "");
    if ($r =~ /^([^:]+):(.*)$/) { $r = $1 eq $name ? $2 : ""; }     # only for one of several displays
    if ($r ne "") {
      my ($e, $err) = $room{$r} ? WallDisplay_Element($n) : (undef, "displayRoom: room $r is missing in rooms");
      if ($never ne "") {
        my ($bad) = grep { /^(?:$never)$/ } $n, $e ? ($e->{id}, @{$e->{members}}, grep { defined($_) } $e->{opt}{power}) : ();
        $err = "$bad must never be controlled (neverControl)" if defined($bad);
      }
      $err //= "id $e->{id} is used twice" if $e && $id{$e->{id}};
      if ($e && !defined($e->{opt}{field})) {                 # shortened names must stay different
        my ($f, $i) = ($e->{field}, 1);
        while (grep { $_->{field} eq $e->{field} } @{$room{$r}}) { $e->{field} = substr($f, 0, 13) . "_" . ++$i; }
      }
      $err //= "field $e->{field} is there twice in $r" if $e && grep { $_->{field} eq $e->{field} } @{$room{$r}};
      if ($err) { push @p, "$n: $err"; }
      else      { push @p, "$n: $e->{note}" if $e->{note}; $e->{room} = $r; $e->{routine} = WallDisplay_Routine($e); $e->{fadeSet} = 1 if defined(AttrVal($name, "fade", undef)); $id{$e->{id}} = $e; push @{$room{$r}}, $e; }
    }
    my $m = AttrVal($n, "displayMonitor", "");
    if ($m ne "" && ($m !~ /\bdisplay=(\S+)/ || $1 eq $name)) {
      my ($e, $err) = WallDisplay_MonitorElement($n);
      $err //= "displayMonitor: field $e->{field} is there twice" if $e && grep { $_->{field} eq $e->{field} } @monitor;
      if ($err) { push @p, "$n: $err"; } else { push @monitor, $e; }
    }
  }
  foreach my $l (values %room) { @$l = sort { $a->{class} <=> $b->{class} || $a->{order} <=> $b->{order} || $a->{dev} cmp $b->{dev} } @$l; }
  @monitor = sort { $a->{order} <=> $b->{order} || $a->{dev} cmp $b->{dev} } @monitor;
  my $sum = @monitor;
  foreach my $r (@{$c{rooms}}) {
    push @p, "room $r->{id} has more than 16 elements" if @{$room{$r->{id}}} > 16;
    $sum += @{$room{$r->{id}}};
  }
  push @p, "more than 16 elements in displayMonitor" if @monitor > 16;
  push @p, "more than 128 elements" if $sum > 128;
  $c{elements} = \%room; $c{monitor} = \@monitor; $c{id} = \%id;

  # Which device concerns which rooms
  foreach my $r (keys %room) {
    foreach my $e (@{$room{$r}}) { $c{watch}{$_}{$r} = 1 foreach @{$e->{members}}, grep { defined($_) } $e->{routine}, $e->{opt}{power}, map { $e->{kind} eq "nanoleaf" ? WallDisplay_AuroraEvents($_) : undef } @{$e->{members}}; }
  }
  $c{watch}{$_->{dev}}{monitor} = 1 foreach @monitor;

  # Colors of the keys
  my ($palette, $e3) = WallDisplay_Colors(AttrVal($name, "colors", ""));
  push @p, "colors: $e3" if $e3;
  $palette //= { colors => [], whites => [] };
  $palette->{colors} = [@WallDisplay_Colors] if !@{$palette->{colors}};
  $c{palette} = $palette;
  my @lamps = grep { $_->{color} || $_->{white} || $_->{effects} } values %id;

  # Messages of the plan
  my $lang = AttrVal($name, "language", "de") eq "en" ? "en" : "de";
  my %el;
  foreach my $r (keys %room) {
    my $elements = sub { join(",", map {
      my $e = $_; my $l = $e->{limits};
      my $more = $l ? sprintf(',"min":%s,"max":%s,"step":%s,"modes":[%s],"fans":[%s]', $l->{min}, $l->{max}, $l->{step},
                              map { my $x = $_; join(",", map { qq("$_") } @$x) } $l->{modes}, $l->{fans}) : $e->{lamp} ? ',"lamp":true' : "";
      $more .= sprintf(',"ct":[%d,%d],"whites":[%s]', @{$e->{white}}, join(",", @{WallDisplay_Whites($e, $palette)})) if $e->{white};
      $more .= ',"color":true' . (@{$e->{own}{colors}} ? sprintf(',"colors":[%s]', join(",", map { qq("$_") } @{$e->{own}{colors}})) : "") if $e->{color};
      $more .= sprintf(',"effects":[%s]', join(",", map { '"' . WallDisplay_EffectLabel($_) . '"' } @{$e->{effects}})) if $e->{effects};
      $more .= sprintf(',"sleep":%d', AttrVal($e->{routine}, "sleepMinutes", 30)) . (WallDisplay_Wakes($e) ? ',"wake":true' : "") if $e->{routine};
      sprintf('{"type":"%s","name":%s,"field":"%s","device":"%s"%s}', $e->{type}, $e->{name}, $e->{field}, $e->{id}, $more);
    } @{$room{$r}}); };
    $el{$r} = $elements->();
    my $cut;
    while (length(WallDisplay_Bytes($el{$r})) > $WallDisplay_MaxBytes - 50) {   # better fewer effects than no plan
      my ($e) = sort { @{$b->{effects}} <=> @{$a->{effects}} } grep { $_->{effects} } @{$room{$r}};
      last if !$e;
      pop @{$e->{effects}}; delete $e->{effects} if !@{$e->{effects}};
      $cut = $e->{dev}; $el{$r} = $elements->();
    }
    push @p, "$cut: not all effects fit on the display, choose some with displayOptions effects=" if $cut;
  }
  $el{monitor} = join(",", map { sprintf('{"type":"%s","name":%s,"field":"%s","max_age":%d}', $_->{type}, $_->{name}, $_->{field}, $_->{maxAge}) } @monitor)
    if @monitor;
  my ($after, $to) = WallDisplay_Dim(AttrVal($name, "dim", "0"));
  my $keys = (grep { $_->{color} } @lamps) ? sprintf('"colors":[%s],', join(",", map { qq("$_") } @{$palette->{colors}})) : "";
  $keys .= '"control":"sliders",' if @lamps && AttrVal($name, "lampControl", "keys") eq "sliders";
  my $head = sprintf('"lang":"%s",%s%s%s"floors":[%s],"rooms":[%s]', $lang, @monitor ? '"monitor":true,' : "", $after ? qq("dim":{"after":$after,"to":$to},) : "", $keys,
    join(",", map { sprintf('{"id":"%s","name":%s}', $_->{id}, $_->{name}) } @$floors),
    join(",", map { sprintf('{"id":"%s","name":%s%s}', $_->{id}, $_->{name}, $flat ? "" : qq(,"floor":"$_->{floor}")) } @{$c{rooms}}));
  $c{rev}  = substr(md5_hex(WallDisplay_Bytes(join("|", $WallDisplay_Protocol, $head, map { "$_=$el{$_}" } sort keys %el))), 0, 8);
  $c{plan} = [["plan", qq({"v":$WallDisplay_Protocol,"rev":"$c{rev}",$head})],
              map { ["plan/$_", qq({"v":$WallDisplay_Protocol,"rev":"$c{rev}","elements":[$el{$_}]})] }
                (map { $_->{id} } @{$c{rooms}}), @monitor ? "monitor" : ()];
  foreach my $m (@{$c{plan}}) {
    my $l = length(WallDisplay_Bytes($m->[1]));
    push @p, "$m->[0] is too long ($l of $WallDisplay_MaxBytes bytes)" if $l > $WallDisplay_MaxBytes;
  }
  # With these problems the display would reject the plan, so it is not sent at all
  $c{unusable} = !@{$c{rooms}} || grep { /too long|more than/ } @p;
  $c{problems} = \@p;
  $c{allEffects} = WallDisplay_AllEffects(\%c);
  return \%c;
}

# Is version "a.b.c" older than $major.$minor? Unknown versions are not
sub WallDisplay_Older {
  my ($v, $major, $minor) = @_;
  return $v =~ /^(\d+)\.(\d+)/ && ($1 < $major || ($1 == $major && $2 < $minor)) ? 1 : 0;
}

sub WallDisplay_Bytes { my ($s) = @_; return $unicodeEncoding ? Encode::encode("UTF-8", $s) : $s; }

# ---------------------------------------------------------------- States

# State of one light or switch: (on|off|offline|"", percent). "wait" = a command is still running
sub WallDisplay_Light {
  my ($e, $n) = @_;
  my ($k, $o) = ($e->{kind}, $e->{opt});
  return ("offline", -1) if !defined($defs{$n});
  my ($s, $p);
  if (defined($o->{power}) && ReadingsVal($o->{power}, "state", "on") =~ /off$/i) {
    return ("off", 0);                                        # switching on also switches the socket on
  } elsif ($k eq "hue") {
    return ("offline", -1) if !ReadingsNum($n, "reachable", 0);
    $s = ReadingsNum($n, "onoff", 0) ? "on" : "off";
    $p = ReadingsNum($n, "pct", 0);
  } elsif ($k eq "nanoleaf") {
    $s = ReadingsVal($n, "state", "");
    return ("offline", -1) if $s !~ /^(?:on|off)$/;
    $p = ReadingsNum($n, "pct", 0);
  } else {
    $s = ReadingsVal($n, $o->{channel} // "state", "");
    return ("offline", -1) if $k =~ /^(?:wled|tasmota|tasmotalight)$/ && lc(ReadingsVal($n, "LWT", "")) ne "online";
    return ("wait", 0) if $s =~ /^set/i;
    $s = lc($s);
    return ("offline", -1) if $k eq "tplink" && ($s !~ /^(?:on|off)$/ || ReadingsAge($n, "time", 9999) > 900);   # polled every few minutes
    $s = "" if $s !~ /^(?:on|off)$/;
    my $pct = $k =~ /^(?:dimmer|tasmotalight)$/;
    my $b = ReadingsVal($n, $pct ? "pct" : "brightness", $k eq "tasmotalight" ? ReadingsVal($n, "Dimmer", 0) : 0);
    return ("wait", 0) if $e->{dim} && $b =~ /^set/i;
    $b = $b =~ /^(\d+)/ ? $1 : 0;
    $p = $pct ? $b : int($b * 100 / ($k eq "wled" ? 255 : 254) + 0.5);
    $p = 1 if $b > 0 && $p < 1;
  }
  $p = int($p + 0.5);
  $p = 100 if $p > 100;
  return ($s, $p);
}

sub WallDisplay_Shutter {
  my ($e) = @_;
  my $n = $e->{members}[0];
  return (-1, "offline") if !defined($defs{$n});
  if ($e->{kind} eq "somfy") {
    my $p = ReadingsVal($n, "position", "");
    $p = $p =~ /^(\d+)/ ? $1 : -1;
    my $m = $defs{$n}{move} // "";
    return ($p, defined($defs{$n}{updateState}) ? ($m eq "on" ? "closing" : $m eq "off" ? "opening" : "")
              : $p >= 100 ? "open" : $p == 0 ? "closed" : $p > 0 ? "stopped" : "");
  }
  my $p = ReadingsVal($n, "pct", "");
  my $s = ReadingsVal($n, "state", "");
  $s = "" if $s !~ /^(?:open|closed|opening|closing|stopped)$/;
  $s = "offline" if ReadingsVal($n, "online", "true") eq "false";
  return ($p =~ /^\d+$/ ? $p : -1, $s);
}

# Number for JSON or null
sub WallDisplay_Number { my ($v) = @_; return defined($v) && $v =~ /^-?\d+(?:\.\d+)?\z/ ? 0 + $v : "null"; }

sub WallDisplay_Climate {
  my ($e) = @_;
  my ($f, $n) = ($e->{field}, $e->{members}[0]);
  my $s = ReadingsVal($n, "power", "");
  $s = "" if $s !~ /^(?:on|off)$/;
  $s = "offline" if !defined($defs{$n}) || ReadingsVal($n, "presence", "") ne "present";
  my $m = ReadingsVal($n, "mode", ""); $m = "" if $m !~ /^(?:auto|cool|heat|dry|fan)$/;
  my $l = ReadingsVal($n, "fan", "");  $l = "" if !grep { $_ eq $l } @{$e->{limits}{fans}};
  return sprintf('"%s":"%s","%s_mode":"%s","%s_target":%s,"%s_temp":%s,"%s_fan":"%s"', $f, $s, $f, $m,
    $f, WallDisplay_Number(ReadingsVal($n, "desired-temp", undef)), $f, WallDisplay_Number(ReadingsVal($n, "temperature", undef)), $f, $l);
}

sub WallDisplay_Time { my ($n, $r) = @_; my $t = ReadingsTimestamp($n, $r, undef); return $t ? int(time_str2num($t)) : 0; }

# Gate with two end switches: (state, time). Empty means unknown: contradiction, no report for 3 hours,
# or longer than 2 minutes at neither end (stands in between or a report got lost).
sub WallDisplay_Gate {
  my ($e) = @_;
  my $n = $e->{dev};
  my ($c, $o)   = map { lc(ReadingsVal($n, $_, "")) } $e->{closed}, $e->{open};
  my ($tc, $to) = map { WallDisplay_Time($n, $_) } $e->{closed}, $e->{open};
  my $last = $tc > $to ? $tc : $to;
  return ("", $last) if ReadingsVal($n, "presence", "present") eq "absent";
  my ($s, $t) = $c eq "on" && $o eq "off" ? ("closed", $tc) : $o eq "on" && $c eq "off" ? ("open", $to)
              : $c eq "off" && $o eq "off" && time() - $last < 120 ? ("moving", $last) : ("", $last);
  $s = "" if time() - $t > 3 * 3600;
  return ($s, $t);
}

sub WallDisplay_MonitorState {
  my ($c) = @_;
  my @f;
  foreach my $e (@{$c->{monitor}}) {
    my ($v, $t);
    if ($e->{kind} eq "gate") {
      ($v, $t) = WallDisplay_Gate($e);
      $v = qq("$v");
    } else {
      $v = ReadingsVal($e->{dev}, $e->{reading}, "");
      $t = WallDisplay_Time($e->{dev}, $e->{timeReading});
      $v = $e->{kind} eq "power"  ? WallDisplay_Number($v)
         : $e->{kind} eq "motion" ? ($v =~ /^(?:true|on|motion)$/i ? '"on"' : $v =~ /^(?:false|off|nomotion)$/i ? '"off"' : '""')
         : $v =~ /^(?:open|closed)$/i ? '"' . lc($v) . '"' : '""';
    }
    push @f, sprintf('"%s":%s,"%s_ts":%s', $e->{field}, $v, $e->{field}, $t || "null");
  }
  return "{" . join(",", @f) . "}";
}

sub WallDisplay_RoomState {
  my ($hash, $r) = @_;
  my $c = $hash->{helper}{c};
  return WallDisplay_MonitorState($c) if $r eq "monitor";
  my $last = $hash->{helper}{last} //= {};
  my @f;
  foreach my $e (@{$c->{elements}{$r}}) {
    my $f = $e->{field};
    if ($e->{class} == 1) { push @f, WallDisplay_Climate($e); next; }
    if ($e->{class} == 2) { my ($p, $s) = WallDisplay_Shutter($e); push @f, sprintf('"%s":"%s","%s_pct":%d', $f, $s, $f, $p); next; }
    my ($s, $p, %more) = ("offline", -1);
    foreach my $n (@{$e->{members}}) {                        # several lights: on as soon as one is on
      my ($s1, $p1) = WallDisplay_Light($e, $n);
      $WallDisplay_LastPct{$n} = $p1 if $s1 eq "on" && $p1 > 0;
      if ($s1 eq "wait")  { ($s, $p) = ("wait", 0); last; }
      if ($s1 eq "on")    { $p = $p1 if $s ne "on" || $p1 > $p; $s = "on"; }
      elsif ($s ne "on" && $s1 ne "offline") { $s = $s1; $p = $p1 if $p1 > $p; }
    }
    if ($s eq "wait") { ($s, $p) = @{$last->{$e->{id}} // ["", -1]}; }    # keep the last confirmed state
    else              { $last->{$e->{id}} = [$s, $p]; }
    push @f, sprintf('"%s":"%s"', $f, $s);
    push @f, sprintf('"%s_pct":%d', $f, $p) if $e->{dim};
    if ($e->{color} || $e->{white} || $e->{effects}) {        # the first lamp that is on, otherwise the first one
      my ($n) = ((grep { (WallDisplay_Light($e, $_))[0] eq "on" } @{$e->{members}}), $e->{members}[0]);
      my %l = $s =~ /^(?:on|off)$/ ? WallDisplay_LampState($e, $n) : ();
      push @f, sprintf('"%s_ct":%d', $f, $l{ct}) if $l{ct};
      push @f, sprintf('"%s_rgb":"%s"', $f, $l{rgb}) if $l{rgb};
      push @f, sprintf('"%s_effect":%d', $f, $l{effect}) if defined($l{effect});
    }
    if ($e->{routine}) {
      my $x = WallDisplay_RoutineState($e, AttrVal($hash->{NAME}, "language", "de"));
      push @f, map { sprintf($_ eq "wake" ? '"%s_%s":"%s"' : '"%s_%s":%d', $f, $_, $x->{$_}) } sort keys %$x;
    }
  }
  return "{" . join(",", @f) . "}";
}

# Word for the weather from the code (WMO 4680) and the clouds in percent, undef = unknown
sub WallDisplay_WeatherWord {
  my ($ww, $clouds, $day) = @_;
  if (defined($ww) && $ww =~ /^\d+(?:\.0*)?$/) {
    return "thunderstorm" if $ww >= 95;
    return "snow"         if ($ww >= 68 && $ww <= 79) || ($ww >= 83 && $ww <= 88);
    return "rain"         if ($ww >= 50 && $ww <= 67) || ($ww >= 80 && $ww <= 82);
    return "fog"          if $ww >= 40 && $ww <= 49;
  }
  return undef if !defined($clouds) || $clouds !~ /^\d+(?:\.\d+)?$/;
  return $clouds >= 75 ? "cloudy" : $clouds >= 25 ? "partly_cloudy" : $day ? "sunny" : "clear_night";
}

# Outdoor temperature from the sensors in outdoorTemp, weather from a DWD_OpenData device (forecast for the nearest hour)
sub WallDisplay_Weather {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  my ($temp, $word, $forecast);
  foreach my $x (split(/[\s,]+/, AttrVal($name, "outdoorTemp", ""))) {
    my ($n, $r) = split(/:/, $x, 2);
    $r //= "outdoorTemp";
    next if !defined($defs{$n});
    my $ok  = $defs{$n}{LAST_OK};                             # some modules only write changed values, but note the last contact
    my $age = $ok ? time() - time_str2num($ok) : ReadingsAge($n, $r, 999999);
    next if $age > 1800;
    my $t = WallDisplay_Number(ReadingsVal($n, $r, undef));
    next if $t eq "null";
    $temp = $t if !defined($temp) || ReadingsVal($n, "power", "") eq "off";   # the sensor of a resting air conditioner is better
  }
  my $w = AttrVal($name, "weatherDevice", "");
  if ($w ne "" && defined($defs{$w}) && ReadingsAge($w, "fc_time", 999999) < 18 * 3600) {
    my @now = localtime(time());
    my @l = localtime(time() + 1800);
    my $f = sprintf("fc%d_%d", $l[3] == $now[3] ? 0 : 1, $l[2]);
    if (ReadingsVal($w, "fc0_date", "") eq sprintf("%04d-%02d-%02d", $now[5] + 1900, $now[4] + 1, $now[3])
        && ReadingsVal($w, "${f}_time", "") eq sprintf("%02d:00", $l[2])) {
      $word     = WallDisplay_WeatherWord(ReadingsVal($w, "${f}_ww", undef), ReadingsVal($w, "${f}_Neff", undef), ReadingsNum($w, "${f}_SunUp", 1));
      $forecast = WallDisplay_Number(ReadingsVal($w, "${f}_TTT", undef));
    }
  }
  $temp //= $forecast // "null";
  return "{" . (defined($word) ? qq("weather":"$word",) : "") . qq("outdoor_temp":$temp});
}

# ---------------------------------------------------------------- Sending

sub WallDisplay_Prefix {
  my ($hash) = @_;
  return $hash->{PREFIX} if defined($hash->{PREFIX});
  return AttrVal($hash->{TRANSPORT}, "readingList", "") =~ m{(?:^|\s)(?:[^\s:]+:)?([A-Za-z0-9_./-]+)/command:} ? $1 : undef;
}

sub WallDisplay_Send {
  my ($hash, $topic, $text) = @_;
  my $io = $defs{$hash->{TRANSPORT}};
  my $p  = WallDisplay_Prefix($hash);
  if (!$io || !defined($p)) {
    Log3($hash->{NAME}, 2, "$hash->{NAME}: cannot send, " . ($io ? "no topic prefix" : "$hash->{TRANSPORT} does not exist"));
    return;
  }
  Log3($hash->{NAME}, 5, "$hash->{NAME}: $p/$topic $text");
  IOWrite($io, "publish", "$p/$topic $text");
  return;
}

sub WallDisplay_SendState {
  my ($hash, $what, $always) = @_;
  my $j = $what eq "weather" ? WallDisplay_Weather($hash) : WallDisplay_RoomState($hash, $what);
  return if !$always && $j eq ($hash->{helper}{sent}{$what} // "");
  if ($j ne ($hash->{helper}{sent}{$what} // "")) { $hash->{helper}{sentBefore}{$what} = $hash->{helper}{sent}{$what}; $hash->{helper}{sentAt}{$what} = time(); }
  $hash->{helper}{sent}{$what} = $j;
  WallDisplay_Send($hash, "state/$what", $j);
  return;
}

sub WallDisplay_SendAll {
  my ($hash, $plan) = @_;
  my $c = $hash->{helper}{c};
  my $theme = WallDisplay_Theme($hash);
  if ($plan || $theme ne ($hash->{helper}{sentTheme} // "")) {
    WallDisplay_Send($hash, "theme", $theme);
    $hash->{helper}{sentTheme} = $theme;
  }
  return if !$c || $c->{unusable};
  if ($plan || $c->{rev} ne ($hash->{helper}{sentRev} // "")) {
    WallDisplay_Send($hash, @$_) foreach @{$c->{plan}};
    $hash->{helper}{sentRev} = $c->{rev};
  }
  WallDisplay_SendState($hash, $_, 1) foreach (map { $_->{id} } @{$c->{rooms}}), @{$c->{monitor}} ? "monitor" : (), "weather";
  WallDisplay_Send($hash, "alive", 1);
  return;
}

sub WallDisplay_Rebuild {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  RemoveInternalTimer($hash);
  my $c = $hash->{helper}{c} = WallDisplay_Build($hash);
  my $n = 0;
  $n += @{$_} foreach values %{$c->{elements}};
  notifyRegexpChanged($hash, join("|", "global", $hash->{TRANSPORT}, sort keys %{$c->{watch} // {}}), 0);
  my $old = ReadingsVal($name, "problems", "");
  my $p   = join("; ", @{$c->{problems}}) || "none";
  readingsBeginUpdate($hash);
  readingsBulkUpdateIfChanged($hash, "rev", $c->{rev});
  readingsBulkUpdateIfChanged($hash, "rooms", scalar(@{$c->{rooms}}));
  readingsBulkUpdateIfChanged($hash, "elements", $n);
  readingsBulkUpdateIfChanged($hash, "problems", $p);
  readingsEndUpdate($hash, 1);
  if ($p ne $old) { Log3($name, 2, "$name: $_") foreach @{$c->{problems}}; }
  WallDisplay_State($hash);
  return if IsDisabled($name);
  WallDisplay_SendAll($hash);
  InternalTimer(gettimeofday() + 60, "WallDisplay_Minute", $hash, 0);
  return;
}

sub WallDisplay_AllEffects {
  my ($c) = @_;
  return join("|", map { "$_=" . join(",", map { WallDisplay_EffectText($_) } @{WallDisplay_Effects($_, "nanoleaf")->{names}}) } grep { ($defs{$_}{TYPE} // "") eq "Aurora" } sort keys %{$c->{watch} // {}});
}

# Every minute: sign of life, and what changes without an event (weather, age of the gate)
sub WallDisplay_Minute {
  my ($hash) = @_;
  RemoveInternalTimer($hash, "WallDisplay_Minute");
  return if IsDisabled($hash->{NAME});
  InternalTimer(gettimeofday() + 60, "WallDisplay_Minute", $hash, 0);
  my $c = $hash->{helper}{c};
  return if !$c;
  my $all = WallDisplay_AllEffects($c);                       # a Nanoleaf tells its effects without an event
  if ($all ne ($c->{allEffects} // "")) { WallDisplay_Later($hash); return; }
  return if $c->{unusable};
  WallDisplay_Send($hash, "alive", 1);
  WallDisplay_SendState($hash, "weather");
  WallDisplay_SendState($hash, "monitor") if @{$c->{monitor}};
  return;
}

# state and the values reported by the display
sub WallDisplay_State {
  my ($hash) = @_;
  my ($name, $io) = ($hash->{NAME}, $hash->{TRANSPORT});
  my $debug = ReadingsVal($io, "info_debug", "") =~ /^(?:true|1)$/ ? "on" : "off";
  my $s = IsDisabled($name) ? "disabled" : ReadingsVal($io, "status", "unknown");
  $s .= ", configuration error" if $hash->{helper}{c} && $hash->{helper}{c}{unusable};
  WallDisplay_Later($hash) if $init_done && ReadingsVal($name, "firmware", "?") ne ReadingsVal($io, "info_version", "?");   # get check looks at it
  my $themes = ReadingsVal($io, "info_themes", "");
  WallDisplay_Later($hash) if $init_done && $themes ne ReadingsVal($name, "themes", "");
  my $dims = ReadingsVal($io, "info_dimmable", "");
  $dims = $dims eq "" ? "" : $dims =~ /^(?:true|1)$/ ? "yes" : "no";
  WallDisplay_Later($hash) if $init_done && $dims ne ReadingsVal($name, "dimmable", "");
  readingsBeginUpdate($hash);
  readingsBulkUpdateIfChanged($hash, "ip", ReadingsVal($io, "info_ip", "?"));
  readingsBulkUpdateIfChanged($hash, "firmware", ReadingsVal($io, "info_version", "?"));
  readingsBulkUpdateIfChanged($hash, "themes", $themes) if $themes ne "" || ReadingsVal($name, "themes", "") ne "";
  readingsBulkUpdateIfChanged($hash, "dimmable", $dims) if $dims ne "" || ReadingsVal($name, "dimmable", "") ne "";
  readingsBulkUpdateIfChanged($hash, "debug", $debug);
  readingsBulkUpdateIfChanged($hash, "debugMinutesLeft", $debug eq "on" ? ReadingsVal($io, "info_minutes_left", 0) : 0);
  readingsBulkUpdateIfChanged($hash, "state", $s);
  readingsEndUpdate($hash, 1);
  return;
}

sub WallDisplay_Notify {
  my ($hash, $dev) = @_;
  my ($name, $n) = ($hash->{NAME}, $dev->{NAME});
  my $events = deviceEvents($dev, 1);
  return if !$events;
  if ($n eq "global") {
    foreach my $ev (@$events) {
      next if !defined($ev);
      if ($ev =~ /^(?:INITIALIZED|REREADCFG)$/) { delete $hash->{helper}{sentRev}; delete $hash->{helper}{sentTheme}; WallDisplay_Later($hash); }
      elsif (!$init_done) { next; }
      elsif ($ev =~ /^(?:ATTR|DELETEATTR) \S+ (?:display(?:Room|Name|Options|Monitor)|alias|model|subType|setList|readingList)\b/) { WallDisplay_Later($hash); }
      elsif ($ev =~ /^(?:ATTR|DELETEATTR) (\S+) (?:sleepMinutes|wakeTime|disable)\b/ && $defs{$1} && ($defs{$1}{TYPE} // "") eq "LampRoutine") { WallDisplay_Later($hash); }
      elsif ($ev =~ /^(?:DEFINED|MODIFIED|DELETED|RENAMED) (\S+)(?: (\S+))?/) {
        my $w = $hash->{helper}{c}{watch} // {};
        WallDisplay_Later($hash) if grep { defined($_) && ($w->{$_} || ($defs{$_} && ($defs{$_}{TYPE} // "") eq "LampRoutine") || $_ eq $hash->{TRANSPORT} || AttrVal($_, "displayRoom", "") ne "" || AttrVal($_, "displayMonitor", "") ne "") } $1, $2;
      }
    }
    return;
  }
  my $c = $hash->{helper}{c};
  return if !$init_done || !$c;
  if ($n eq $hash->{TRANSPORT}) {
    my $info;
    foreach my $ev (@$events) {
      next if !defined($ev);
      if ($ev =~ /^(?:info_|status: )/) { $info = 1; delete $hash->{helper}{debugOff} if $ev =~ /^info_debug: (?:false|0)$/; }
      elsif (IsDisabled($name)) { next; }
      elsif ($ev =~ /^hello: (\S+)/) { WallDisplay_SendAll($hash, $1 ne "state"); }
      elsif ($ev =~ /^test_report: (.*)\z/s) { WallDisplay_TestReport($hash, $1); }
      elsif ($ev =~ /^command: (.*)\z/s) { WallDisplay_Command($hash, $1); }
    }
    WallDisplay_State($hash) if $info;
  }
  return if IsDisabled($name) || $c->{unusable};
  WallDisplay_SendState($hash, $_) foreach sort keys %{$c->{watch}{$n} // {}};
  return;
}

# ---------------------------------------------------------------- Commands

sub WallDisplay_Command {
  my ($hash, $text) = @_;
  my $name = $hash->{NAME};
  my ($cmds, $err) = WallDisplay_Parse($hash, $text);
  readingsBeginUpdate($hash);
  readingsBulkUpdate($hash, "lastCommand", substr($text, 0, 200));
  readingsBulkUpdate($hash, "lastResult", $cmds ? "ok" : "rejected: $err");
  readingsEndUpdate($hash, 1);
  if (!$cmds) { Log3($name, 2, "$name: command rejected: $err"); return; }
  foreach my $x (@$cmds) {
    Log3($name, 4, "$name: $x");
    my $r = AnalyzeCommandChain(undef, $x);
    Log3($name, 2, "$name: $x: $r") if $r;
  }
  return;
}

# (list of FHEM commands) or (undef, reason). Everything is checked before anything is switched.
sub WallDisplay_Parse {
  my ($hash, $text) = @_;
  my $c = $hash->{helper}{c};
  return (undef, "not ready") if !$c;
  return (undef, "too long") if length($text) > $WallDisplay_MaxBytes;
  my $l = eval { local $SIG{__DIE__}; JSON::PP->new->max_depth(4)->decode($text) };
  return (undef, "no valid JSON list") if ref($l) ne "ARRAY";
  return (undef, "1 to 20 entries") if !@$l || @$l > 20;
  my (@b, %seen);
  foreach my $x (@$l) {
    return (undef, "entry is malformed") if ref($x) ne "HASH" || !defined($x->{device}) || ref($x->{device});
    return (undef, "value not allowed") if grep { !defined($_) || ref($_) } values %$x;
    my %w  = %$x;
    my $id = delete $w{device};
    return (undef, "device twice") if $seen{$id}++;
    return (undef, "command missing") if !%w;
    my $e = $c->{id}{$id};
    return (undef, "device not allowed") if !$e;
    my $k = defined($w{sleep}) || defined($w{wake}) ? WallDisplay_RoutineCommands($e, \%w) : $e->{class} == 1 ? WallDisplay_ClimateCommands($e, \%w) : defined($w{save}) ? WallDisplay_SaveColor($hash, $e, \%w) : WallDisplay_Commands($e, \%w);
    return (undef, "command not allowed") if !$k;
    unshift @$k, "set $e->{routine} stop" if $e->{routine} && !defined($w{sleep}) && !defined($w{wake}) && !defined($w{save}) && ReadingsVal($e->{routine}, "running", "none") ne "none";
    push @b, @$k;
  }
  return (\@b, undef);
}

# set, mode, target and fan, alone or together
sub WallDisplay_ClimateCommands {
  my ($e, $w) = @_;
  my $g = $e->{limits};
  my %list = (set => ["on", "off"], mode => $g->{modes}, fan => $g->{fans});
  foreach my $k (keys %$w) {
    my $v = $w->{$k};
    if ($k eq "target") {
      return undef if $v !~ /^[0-9]{1,2}(?:\.[0-9]{1,2})?\z/ || $v < $g->{min} || $v > $g->{max};
      my $steps = ($v - $g->{min}) / $g->{step};
      return undef if abs($steps - int($steps + 0.5)) > 0.001;
    } else {
      return undef if !$list{$k} || !grep { $v eq $_ } @{$list{$k}};
    }
  }
  my %name = (mode => "mode ", target => "desired-temp ", fan => "fan ", set => "");
  return [map { "set $e->{members}[0] $name{$_}$w->{$_}" } grep { defined($w->{$_}) } qw(mode target fan set)];
}

# sleep or wake. A wake-up light that is running only ends, it stays on for the next days
sub WallDisplay_RoutineCommands {
  my ($e, $w) = @_;
  my ($k) = keys %$w;
  return undef if !$e->{routine} || keys(%$w) != 1 || $w->{$k} !~ /^(?:on|off)\z/ || ($k eq "wake" && !WallDisplay_Wakes($e));
  my $runs = ReadingsVal($e->{routine}, "running", "none") eq $k;
  return [$runs ? "set $e->{routine} stop" : ()] if $k eq "sleep" && $w->{$k} eq "off";
  return ["set $e->{routine} stop"] if $k eq "wake" && $w->{$k} eq "off" && $runs;
  return ["set $e->{routine} " . ($k eq "sleep" ? "sleep" : "wake $w->{$k}")];
}

# Exactly one of set, pct, ct or rgb
sub WallDisplay_Commands {
  my ($e, $w) = @_;
  return undef if keys(%$w) != 1;
  my ($set, $pct) = ($w->{set}, $w->{pct});
  my ($k, $o) = ($e->{kind}, $e->{opt});
  my $g = join(",", @{$e->{members}});
  my @before = map { s/^\s+|\s+$//gr } split(/\|/, $o->{before} // "");
  if ($e->{class} == 2) {
    return undef if !defined($set) || $set !~ /^(?:open|close|stop)\z/;
    return [@before, "set $g $set"] if $k ne "somfy";
    # A stop while standing would drive a Somfy shutter to its stored position
    return defined($defs{$g}{updateState}) ? [@before, "set $g stop"] : [] if $set eq "stop";
    return [@before, "set $g " . ($set eq "open" ? "off" : "on")];
  }
  my $cmd;
  if (defined($set)) {
    return undef if $set !~ /^(?:on|off)\z/;
    $cmd = "set $g " . (defined($o->{channel}) ? "$o->{channel} " : "") . $set;
  } elsif (my ($what) = grep { defined($w->{$_}) } qw(ct rgb effect)) {
    return undef if !WallDisplay_LampValue($e, $what, $w->{$what});
    $cmd = join("; ", WallDisplay_LampCommands($e, $what, $w->{$what}));
  } else {
    return undef if !$e->{dim} || !defined($pct) || $pct !~ /^(?:[1-9][0-9]?|100)\z/a;
    my $fade = WallDisplay_OwnFade($e);
    my $on   = (WallDisplay_Light($e, $e->{members}[0]))[0] eq "on";
    $cmd = $k eq "hue" ? "set $g pct $pct $e->{fade}"
         : $k eq "nanoleaf" && $on && $e->{fade} > 0 ? "set $g pct $pct $e->{fade}"
         : $k eq "wled" && defined($fade) && !grep({ !WallDisplay_Raw($_) } @{$e->{members}}) ? WallDisplay_Wled($g, '"bri":' . int($pct * 255 / 100 + 0.5), $fade)
         : $k eq "zigbee" ? "set $g brightness " . int($pct * 254 / 100 + 0.5)
         : $k eq "wled"   ? "set $g brightness " . int($pct * 255 / 100 + 0.5) : "set $g pct $pct";
  }
  push @before, "set $e->{dev} $set" if $o->{mirror} && defined($set);
  my ($v) = $k eq "nanoleaf" ? grep { defined($_) && AttrVal($_, "startEffect", "") ne "" } map { WallDisplay_AuroraEvents($_) } @{$e->{members}} : ();
  if (defined($v)) {                                          # it chooses startEffect after every start, also after one by a color. So say it again
    my $timer = "$e->{dev}_an";
    push @before, "cancel $timer quiet" if !defined($o->{power});
    $cmd .= "; sleep 3 $timer quiet; $cmd" if grep({ defined($w->{$_}) } qw(ct rgb effect)) && (WallDisplay_Light($e, $e->{members}[0]))[0] ne "on";
  }
  if (defined($o->{power})) {                                 # the light hangs on a switched socket
    my $timer = "$e->{dev}_an";
    push @before, "cancel $timer quiet";
    if (ReadingsVal($o->{power}, "state", "on") =~ /off$/i) {
      return \@before if ($set // "") eq "off";
      return [@before, "set $o->{power} on", "sleep " . ($o->{powerDelay} // 20) . " $timer quiet; $cmd"];
    }
  }
  return [@before, $cmd];
}

# ---------------------------------------------------------------- Self test
#
# The display presses its own keys with a simulated finger and reports for every element: its state, the text on
# the screen and the commands of every key. Here each report is compared with the state in FHEM and with the
# command the key should give, and each command goes through the same check as a real one, without running it.
# With a device name two real presses are made: over and back again.

my $WallDisplay_TestSeconds = 180;

sub WallDisplay_TestStart {
  my ($hash, %t) = @_;
  my $name = $hash->{NAME};
  my $c = $hash->{helper}{c};
  return "$name is disabled" if IsDisabled($name);
  return "a self test is already running" if $hash->{helper}{test};
  return "the display is not connected" if lc(ReadingsVal($hash->{TRANSPORT}, "status", "")) ne "online";
  return "$name is not ready, see get $name check" if !$c || $c->{unusable};
  return "readingList of $hash->{TRANSPORT} lacks the line: " . (WallDisplay_Prefix($hash) // "<prefix>") . "/test_report:.* test_report"
    if AttrVal($hash->{TRANSPORT}, "readingList", "") !~ m{/test_report:};
  if (defined($t{device})) {
    my $e = $c->{id}{$t{device}};
    return "$t{device} is not on the display" if !$e;
    return "$t{device} is guarded and is not switched by a test" if $e->{opt}{guarded};
    return "only lights and switches can be tested by switching" if $t{kind} eq "switch" && $e->{class} != 0;
    my $s = WallDisplay_TestState($hash, $e);
    return "$t{device} is offline or its state is unknown" if $t{kind} eq "switch" && $s->{set} !~ /^(?:on|off)$/;
    $t{room} = $e->{room}; $t{before} = $s->{set};
  }
  $hash->{helper}{test} = { %t, errors => [], seen => {}, keys => 0, commands => 0, rev => $c->{rev}, step => 1, start => int(time()) };
  # debugOff: switched off a moment ago, the display has not confirmed it yet
  my $off = $hash->{helper}{debugOff} || ReadingsVal($hash->{TRANSPORT}, "info_debug", "") !~ /^(?:true|1)$/;
  if ($off || ReadingsNum($hash->{TRANSPORT}, "info_minutes_left", 0) < 5) {
    $hash->{helper}{test}{debug} = 1 if $off;
    WallDisplay_Send($hash, "debug", '{"on":true,"minutes":5}');
  }
  readingsSingleUpdate($hash, "selfTest", "running", 1);
  WallDisplay_TestSend($hash);
  InternalTimer(gettimeofday() + $WallDisplay_TestSeconds, "WallDisplay_TestTimeout", $hash, 0);
  return;
}

sub WallDisplay_TestSend {
  my ($hash) = @_;
  my $t = $hash->{helper}{test};
  $t->{id} = substr(md5_hex(rand() . time()), 0, 8);
  WallDisplay_Send($hash, "test", defined($t->{device}) ? sprintf('{"id":"%s","press":"%s","key":"%s"}', $t->{id}, $t->{device}, $t->{key}) : qq({"id":"$t->{id}"}));
  return;
}

sub WallDisplay_TestTimeout {
  my ($hash) = @_;
  my $t = $hash->{helper}{test};
  return if !$t;
  push @{$t->{errors}}, $t->{answered} ? "the display did not finish in time" : "the display did not answer (firmware 0.4.0 or newer is needed)";
  WallDisplay_TestEnd($hash);
  return;
}

# One state of the last messages to the display as a hash: set, pct, mode, fan, target, temp or value
sub WallDisplay_TestPick {
  my ($j, $e) = @_;
  my $x = eval { local $SIG{__DIE__}; JSON::PP->new->decode($j) } // {};
  my $f = $e->{field};
  my %s;
  if (($e->{kind} // "") eq "power") { $s{value} = $x->{$f} if defined($x->{$f}); return \%s; }
  $s{set} = $x->{$f} // "";
  $s{set} = "" if ($e->{class} // 0) == 2 && $s{set} =~ /^(?:open|closed|stopped)$/;
  foreach (qw(pct mode fan target temp ct rgb effect sleep wake wake_on)) { $s{$_} = $x->{"${f}_$_"} if defined($x->{"${f}_$_"}) && $x->{"${f}_$_"} ne ""; }
  return \%s;
}
sub WallDisplay_TestState { my ($hash, $e) = @_; return WallDisplay_TestPick(WallDisplay_RoomState($hash, $e->{room}), $e); }

sub WallDisplay_TestSame {
  my ($x, $y) = @_;
  foreach my $k (keys %{{ %$x, %$y }}) {
    my ($p, $q) = ($x->{$k}, $y->{$k});
    return 0 if !defined($p) || !defined($q);
    next if $p eq $q;
    return 0 if $p !~ /^-?\d+(?:\.\d+)?$/ || $q !~ /^-?\d+(?:\.\d+)?$/ || abs($p - $q) > 0.051;
  }
  return 1;
}
sub WallDisplay_TestText { my ($x) = @_; return $x ? join(", ", map { "$_=$x->{$_}" } sort keys %$x) : "nothing"; }

# The command a key must give in this state, undef = none
sub WallDisplay_TestExpect {
  my ($e, $s, $key) = @_;
  if ($e->{class} == 2) { my %k = (up => "open", stop => "stop", down => "close"); return { set => $k{$key} // "?" }; }
  my ($on, $p) = ($s->{set}, $s->{pct} // -1);
  return undef if $on !~ /^(?:on|off)$/;
  my $other = { set => $on eq "on" ? "off" : "on" };
  if ($e->{class} == 1) {
    my $l = $e->{limits};
    return $other if $key eq "power";
    if ($key eq "minus" || $key eq "plus") {
      return undef if !defined($s->{target});
      my $v = $s->{target} + ($key eq "plus" ? $l->{step} : -$l->{step});
      return { target => $v < $l->{min} ? $l->{min} : $v > $l->{max} ? $l->{max} : $v };
    }
    my @l = @{$key eq "mode" ? $l->{modes} : $l->{fans}};
    my ($i) = grep { $l[$_] eq ($s->{$key} // "") } 0 .. $#l;
    return { $key => $l[defined($i) ? ($i + 1) % @l : 0] };
  }
  return $on eq "on" ? $other : undef if $key eq "hold" && $e->{opt}{guarded};
  return undef if $key eq "hold" || ($key eq "toggle" && $e->{opt}{guarded} && $on eq "on");
  return $other if $key eq "toggle";
  return { rgb => $e->{keys}{colors}[$1 - 1] // "?" } if $key =~ /^color(\d)$/;
  return { ct => $e->{keys}{whites}[$1 - 1] // "?" } if $key =~ /^white(\d)$/;
  return { effect => $1 - 1 } if $key =~ /^effect(\d+)$/;
  return $s->{sleep} ? { sleep => "off" } : $on eq "on" ? { sleep => "on" } : undef if $key eq "sleep";
  return { wake => $s->{wake_on} ? "off" : "on" } if $key eq "wake";
  if ($key eq "up") { return $on eq "off" ? { set => "on" } : { pct => $p < 0 ? 100 : $p >= 80 ? 100 : (int($p / 20) + 1) * 20 }; }
  return undef if $on eq "off" || ($p >= 0 && $p <= 5);
  return { pct => $p < 0 ? 50 : $p <= 20 ? 5 : int(($p - 1) / 20) * 20 };
}

sub WallDisplay_TestReport {
  my ($hash, $text) = @_;
  my $t = $hash->{helper}{test};
  my $x = eval { local $SIG{__DIE__}; JSON::PP->new->decode($text) };
  return if !$t || ref($x) ne "HASH" || ($x->{id} // "") ne ($t->{id} // "-");
  $t->{answered} = 1;
  my $c = $hash->{helper}{c};
  if ($x->{done}) {
    push @{$t->{errors}}, "display: $x->{error}" if defined($x->{error});
    if (defined($t->{device})) { WallDisplay_TestEnd($hash) if @{$t->{errors}} || !$t->{pressed}; return; }
    foreach my $r ((map { $_->{id} } @{$c->{rooms}}), "monitor") {
      foreach my $e ($r eq "monitor" ? @{$c->{monitor}} : @{$c->{elements}{$r}}) {
        push @{$t->{errors}}, "$e->{dev}: not reported by the display" if !defined($x->{error}) && !$t->{seen}{"$r/$e->{field}"};
      }
    }
    WallDisplay_TestEnd($hash);
    return;
  }
  my $r = $x->{room} // "";
  my ($e) = defined($x->{pressed}) ? $c->{id}{$x->{pressed}} : grep { $_->{field} eq ($x->{field} // "") } $r eq "monitor" ? @{$c->{monitor}} : @{$c->{elements}{$r} // []};
  if (!$e) { push @{$t->{errors}}, "$r/" . ($x->{field} // "?") . ": unknown element"; return; }
  $r = $e->{room} // "monitor";
  $t->{seen}{"$r/$e->{field}"} = 1;
  my $bad = sub { push @{$t->{errors}}, "$e->{dev}: $_[0]"; };
  $bad->($x->{error}) if defined($x->{error});
  my $s = ref($x->{state}) eq "HASH" ? $x->{state} : {};
  # A state may have changed a moment ago, so the message before the last one also counts
  my @sent = map { WallDisplay_TestPick($_, $e) } grep { defined($_) } $hash->{helper}{sent}{$r}, time() - ($hash->{helper}{sentAt}{$r} // 0) < 5 ? $hash->{helper}{sentBefore}{$r} : ();
  if (WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 13)) { delete @{$_}{qw(ct rgb)} foreach @sent; }   # unknown to older firmware
  if (WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 16)) { delete $_->{effect} foreach @sent; }
  my $routines = $e->{routine} && !WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 17);
  if (!$routines) { delete @{$_}{qw(sleep wake wake_on)} foreach @sent; }
  $bad->("display shows " . WallDisplay_TestText($s) . ", FHEM sent " . WallDisplay_TestText($sent[0])) if !grep { WallDisplay_TestSame($s, $_) } @sent;
  return if $r eq "monitor";
  $bad->("wrong device name " . ($x->{device} // "?")) if !defined($x->{pressed}) && ($x->{device} // "") ne $e->{id};
  my $p = $s->{pct} // -1;
  $bad->("text \"" . ($x->{shown} // "") . "\" does not show $p %") if $p > 0 && ($x->{shown} // "") !~ /(?<!\d)$p\s*%/ && ($s->{set} // "") =~ ($e->{class} == 2 ? qr/^$/ : qr/^on$/);
  my @want = $e->{class} == 2 ? qw(up stop down) : $e->{class} == 1 ? qw(power minus plus mode fan) : $e->{dim} ? qw(up toggle down) : qw(toggle hold);
  if ($e->{color} || $e->{white}) {                           # the keys on the page of the lamp, since firmware 0.13.0
    my $new = !WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 13);
    $e->{keys} = { colors => !$e->{color} ? [] : @{$e->{own}{colors}} ? $e->{own}{colors} : $c->{palette}{colors}, whites => $e->{white} ? WallDisplay_Whites($e, $c->{palette}) : [] };
    push @want, map { my $w = $_; map { "$w$_" } 1 .. @{$e->{keys}{"${w}s"}} } qw(white color) if $new;
  }
  push @want, map { "effect$_" } 1 .. @{$e->{effects}} if $e->{effects} && !WallDisplay_Older(ReadingsVal($hash->{TRANSPORT}, "info_version", ""), 0, 16);
  push @want, "sleep", WallDisplay_Wakes($e) ? "wake" : () if $routines;
  @want = ($t->{key}) if defined($x->{pressed});
  my @k = ref($x->{keys}) eq "ARRAY" ? @{$x->{keys}} : ();
  $bad->("keys " . join(",", map { $_->{key} // "?" } @k) . " instead of " . join(",", @want)) if join(",", map { $_->{key} // "?" } @k) ne join(",", @want);
  foreach my $k (@k) {
    $t->{keys}++;
    my @got  = @{$k->{commands} // []};
    my $want = WallDisplay_TestExpect($e, $s, $k->{key} // "");
    my %g    = %{$got[0] // {}};
    my $dev  = delete $g{device} // "";
    if (@got > 1 || !!@got != !!$want || ($want && ($dev ne $e->{id} || !WallDisplay_TestSame(\%g, $want)))) {
      $bad->("key $k->{key} gives " . (@got ? "$dev " . WallDisplay_TestText(\%g) : "nothing") . " instead of " . WallDisplay_TestText($want));
      next;
    }
    next if !@got;
    $t->{commands}++;
    my (undef, $err) = WallDisplay_Parse($hash, JSON::PP->new->canonical->encode(\@got));
    $bad->("key $k->{key}: command would be rejected: $err") if $err;
  }
  return if !defined($x->{pressed});
  $t->{pressed} = 1;
  if ($t->{kind} eq "press" || @{$t->{errors}}) { WallDisplay_TestEnd($hash); return; }
  $t->{want} = $t->{step} == 1 ? ($t->{before} eq "on" ? "off" : "on") : $t->{before};
  $t->{until} = time() + 40;
  InternalTimer(gettimeofday() + 1, "WallDisplay_TestWait", $hash, 0);
  return;
}

# After a real press: waits until the device reports the new state, then presses once more
sub WallDisplay_TestWait {
  my ($hash) = @_;
  my $t = $hash->{helper}{test};
  return if !$t;
  my $e = $hash->{helper}{c}{id}{$t->{device}};
  my $s = $e ? WallDisplay_TestState($hash, $e)->{set} : "missing";
  if ($s ne $t->{want}) {
    if (time() < $t->{until}) { InternalTimer(gettimeofday() + 1, "WallDisplay_TestWait", $hash, 0); return; }
    push @{$t->{errors}}, "$t->{device}: is \"$s\" instead of \"$t->{want}\" after press $t->{step}, it was \"$t->{before}\" before the test";
    WallDisplay_TestEnd($hash);
    return;
  }
  if ($t->{step} == 2) { WallDisplay_TestEnd($hash); return; }
  $t->{step} = 2; $t->{pressed} = 0;
  InternalTimer(gettimeofday() + 2, "WallDisplay_TestAgain", $hash, 0);   # the display gets the new state first
  return;
}
sub WallDisplay_TestAgain { my ($hash) = @_; WallDisplay_TestSend($hash) if $hash->{helper}{test}; return; }

sub WallDisplay_TestEnd {
  my ($hash) = @_;
  my $name = $hash->{NAME};
  my $t = delete $hash->{helper}{test};
  return if !$t;
  RemoveInternalTimer($hash, "WallDisplay_Test$_") foreach qw(Timeout Wait Again);
  if ($t->{debug}) { WallDisplay_Send($hash, "debug", '{"on":false}'); $hash->{helper}{debugOff} = 1; }
  my @e = @{$t->{errors}};
  my $what = defined($t->{device}) ? ($t->{kind} eq "press" ? "$t->{device} $t->{key} pressed" : "$t->{device} " . (@e ? "real switching" : "switched over and back"))
           : scalar(keys %{$t->{seen}}) . " elements, $t->{keys} keys, $t->{commands} commands, nothing switched";
  my $sec = int(time() - $t->{start});
  $hash->{helper}{testText} = join("\n", FmtDateTime($t->{start}) . ", $sec s: " . (@e ? scalar(@e) . " errors" : "ok") . " ($what)", @e);
  readingsBeginUpdate($hash);
  readingsBulkUpdate($hash, "selfTestErrors", @e ? substr(join("; ", @e), 0, 1000) : "none");
  readingsBulkUpdate($hash, "selfTestInfo", "$what, $sec s");
  readingsBulkUpdate($hash, "selfTest", @e ? "failed" : "ok");
  readingsEndUpdate($hash, 1);
  Log3($name, @e ? 2 : 3, "$name: self test " . (@e ? "failed: $_" : "ok, $what")) foreach @e ? @e : "";
  return;
}

# ---------------------------------------------------------------- Update over Wi-Fi
# FHEM fetches the release from GitHub and hands it to the display with the protocol of ESPHome (port 3232).

sub WallDisplay_OtaState {
  my ($hash, $state, $info) = @_;
  readingsBeginUpdate($hash);
  readingsBulkUpdate($hash, "ota", $state);
  readingsBulkUpdate($hash, "otaInfo", $info) if defined($info);
  readingsEndUpdate($hash, 1);
  return;
}

sub WallDisplay_OtaStart {
  my ($hash, @a) = @_;
  my ($name, $io) = ($hash->{NAME}, $hash->{TRANSPORT});
  my ($version, $board) = ("latest", ReadingsVal($io, "info_board", ""));
  foreach (@a) {
    if    (/^\d+\.\d+\.\d+$/)              { $version = $_; }
    elsif (/^[a-z][a-z0-9.-]{3,50}$/)      { $board = $_ if $board eq ""; return "The display says it is $board" if $board ne $_; }
    else { return "Usage: set $name ota [<version>] [<board>]"; }
  }
  return "$name is disabled" if IsDisabled($name);
  return "An update is already running" if $hash->{helper}{ota} || $hash->{helper}{otaWait};
  my ($err, $pw) = getKeyValue("WallDisplay_ota_$name");
  return "Set the password first: set $name otaPassword <the one entered on the display>" if $err || !defined($pw) || $pw eq "";
  my $ip = ReadingsVal($io, "info_ip", "");
  return "The address of the display is unknown, $io needs the reading info_ip" if $ip !~ /^\d{1,3}(?:\.\d{1,3}){3}$/;
  return "The display is offline" if ReadingsVal($io, "status", "") eq "offline";
  return "This firmware does not tell its board yet, name it: set $name ota <board>, for example waveshare-esp32-c6-touch-lcd-1.47" if $board eq "";
  $hash->{helper}{ota} = BlockingCall("WallDisplay_OtaRun", join("|", $name, $version, $board, $ip, ReadingsVal($io, "info_version", "")),
    "WallDisplay_OtaDone", 600, "WallDisplay_OtaAborted", $hash);
  return "Cannot start the update" if !$hash->{helper}{ota};
  WallDisplay_OtaState($hash, "running", "looking for the firmware");
  return;
}

# In a process of its own. Returns name|state|version|text
sub WallDisplay_OtaRun {
  my ($name, $version, $board, $ip, $now) = split(/\|/, $_[0], -1);
  my ($state, $text) = ("failed", "");
  my $ok = eval {
    my $api = "https://api.github.com/repos/$WallDisplay_Repo/releases/" . ($version eq "latest" ? "latest" : "tags/v$version");
    my $rel = eval { JSON::PP->new->utf8->decode(WallDisplay_OtaGet($api)) } // die(($@ =~ /404/ ? "there is no release $version" : $@) . "\n");
    ($version) = ($rel->{tag_name} // "") =~ /^v(\d+\.\d+\.\d+)$/ or die "the release has an unexpected name\n" if $version eq "latest";
    if ($_[0] =~ /\|latest\|/ && $version eq $now) { ($state, $text) = ("current", "version $version is already the latest one"); return 1; }
    my $file = "walldisplay-$version-$board-ota.bin";
    my %url  = map { ($_->{name} // "") => $_->{browser_download_url} } @{$rel->{assets} // []};
    die "release $version has no file for $board\n" if !$url{$file} || !$url{SHA256SUMS};
    foreach ($url{$file}, $url{SHA256SUMS}) { die "unexpected address $_\n" if index($_, "https://github.com/$WallDisplay_Repo/releases/download/") != 0; }
    my ($sum) = WallDisplay_OtaGet($url{SHA256SUMS}) =~ /^([0-9a-f]{64}) [ *]\Q$file\E\r?$/m or die "no checksum for $file\n";
    my $bin = WallDisplay_OtaGet($url{$file});
    die "the checksum of $file is wrong\n" if sha256_hex($bin) ne $sum;
    my (undef, $pw) = getKeyValue("WallDisplay_ota_$name");
    WallDisplay_OtaUpload($ip, 3232, $pw, $bin, sub { BlockingInformParent("WallDisplay_OtaProgress", [$name, $version, $_[0]], 0); });
    ($state, $text) = ("restarting", "version $version is on the display, leave it alone for 90 seconds");
    return 1;
  };
  $text = $@ || "unknown error" if !$ok;
  $text =~ s/[^ -~]+|[|'"\\]+/ /g;
  $text =~ s/\s+$//;
  return join("|", $name, $state, $version, $text);
}

sub WallDisplay_OtaGet {
  my ($url) = @_;
  my $p = { url => $url, timeout => 30, noshutdown => 1, header => "User-Agent: fhem-walldisplay", loglevel => 5,
            sslargs => { SSL_verify_mode => 1, SSL_verifycn_scheme => "http" } };
  my ($err, $data) = HttpUtils_BlockingGet($p);
  die "$url: $err\n" if $err;
  die "$url: HTTP $p->{code}\n" if ($p->{code} // 200) != 200;
  die "$url: empty answer\n" if !defined($data) || $data eq "";
  return $data;
}

my %WallDisplay_OtaErrors = (
  0x81 => "the display cannot prepare its memory, restart it", 0x82 => "the password is wrong", 0x83 => "writing failed",
  0x84 => "the display refuses the file, is it for this board?", 0x86 => "wrong size of the memory", 0x87 => "the file does not fit this board", 0x89 => "the file is too large",
  0x8a => "the display has no room for updates, install it over USB", 0x8b => "the file arrived damaged", 0x94 => "the display wants encryption", 0x95 => "the display is busy with another update",
);

# Protocol version 1 and 2 of ESPHome, uncompressed, password as SHA256. Dies with a message.
sub WallDisplay_OtaUpload {
  my ($ip, $port, $pw, $bin, $progress) = @_;
  local $SIG{PIPE} = "IGNORE";
  my $s = IO::Socket::INET->new(PeerAddr => $ip, PeerPort => $port, Proto => "tcp", Timeout => 20)
    or die "the display does not accept updates at $ip, is the password set there?\n";
  binmode($s);
  my $get = sub {
    my ($n, $wait) = @_;
    my $d = "";
    while (length($d) < $n) {
      my $r = "";
      vec($r, fileno($s), 1) = 1;
      die "the display does not answer\n" if select($r, undef, undef, $wait // 60) < 1;
      sysread($s, $d, $n - length($d), length($d)) or die "the display closed the connection\n";
      last if length($d) == 1 && ord($d) >= 0x80;
    }
    return $d;
  };
  my $expect = sub {
    my ($code, $wait) = @_;
    my $c = ord($get->(1, $wait));
    die(($WallDisplay_OtaErrors{$c} // sprintf("the display reports error 0x%02x", $c)) . "\n") if $c >= 0x80;
    die sprintf("unexpected answer 0x%02x\n", $c) if defined($code) && $c != $code;
    return $c;
  };
  my $put = sub {
    my ($d) = @_;
    my $o = 0;
    while ($o < length($d)) {
      my $n = syswrite($s, $d, length($d) - $o, $o);
      die "the connection was lost\n" if !$n;
      $o += $n;
    }
  };
  $put->("\x6c\x26\xf7\x5c\x45");
  $expect->(0);
  my $v = ord($get->(1));
  die "unknown update protocol $v\n" if $v != 1 && $v != 2;
  $put->("\x02");            # only the password as SHA256
  $expect->(0x40);
  my $auth = $expect->(undef);
  if ($auth == 0x02) {
    my $nonce = $get->(64);
    my $own = sha256_hex(join(",", $$, gettimeofday(), map { rand() } 1 .. 8));
    $put->($own);
    $put->(sha256_hex($pw . $nonce . $own));
    $expect->(0x41);
  } elsif ($auth != 0x41) { die "unknown kind of password\n"; }
  $put->(pack("N", length($bin)));
  $expect->(0x42, 160);
  $put->(md5_hex($bin));
  $expect->(0x43);
  my $shown = 0;
  for (my $o = 0; $o < length($bin); $o += 8192) {
    $put->(substr($bin, $o, 8192));
    $expect->(0x47, 160) if $v == 2;
    my $pct = int(10 * $o / length($bin)) * 10;
    if ($progress && $pct > $shown) { $progress->($pct); $shown = $pct; }
  }
  $expect->(0x44, 160);
  $expect->(0x45, 160);
  eval { $put->("\x00") };       # the display restarts anyway
  close($s);
  return;
}

sub WallDisplay_OtaProgress {
  my ($name, $version, $pct) = @_;
  WallDisplay_OtaState($defs{$name}, "running", "version $version: $pct %") if $defs{$name} && $defs{$name}{helper}{ota};
  return "";
}

sub WallDisplay_OtaDone {
  my ($name, $state, $version, $text) = split(/\|/, $_[0], 4);
  my $hash = $defs{$name} or return;
  delete $hash->{helper}{ota};
  Log3($name, $state eq "failed" ? 2 : 3, "$name: update over Wi-Fi: $text");
  if ($state eq "restarting") {
    $hash->{helper}{otaWait} = { version => $version, start => time() };
    InternalTimer(gettimeofday() + 10, "WallDisplay_OtaCheck", "$name:ota", 0);   # not $hash, a new plan removes its timers
  }
  WallDisplay_OtaState($hash, $state, $text);
  return;
}

sub WallDisplay_OtaAborted {
  my ($hash, $why) = @_;
  delete $hash->{helper}{ota};
  WallDisplay_OtaState($hash, "failed", "aborted" . ($why ? ": $why" : ""));
  return;
}

# The display reports its version after every start.
sub WallDisplay_OtaCheck {
  my ($name) = split(/:/, $_[0]);
  my $hash = $defs{$name} or return;
  my $w = $hash->{helper}{otaWait} or return;
  my $io = $hash->{TRANSPORT};
  my $is = ReadingsVal($io, "info_version", "");
  my $new = time() - ReadingsAge($io, "info_version", 999999) > $w->{start};
  if ($new && $is eq $w->{version}) { WallDisplay_OtaState($hash, "ok", "version $is is running"); }
  elsif (time() - $w->{start} > 180) { WallDisplay_OtaState($hash, "failed", $new ? "the display still runs version $is" : "the display did not come back"); }
  else { InternalTimer(gettimeofday() + 10, "WallDisplay_OtaCheck", $_[0], 0); return; }
  delete $hash->{helper}{otaWait};
  return;
}

# ---------------------------------------------------------------- Restart
# The display restarts only if the message names its current start (reading info_boot). So a message that arrives
# late or was retained by the MQTT server cannot restart it again and again.

sub WallDisplay_Reboot {
  my ($hash) = @_;
  my ($name, $io) = ($hash->{NAME}, $hash->{TRANSPORT});
  my $status = lc(ReadingsVal($io, "status", ""));
  return "$name is disabled" if IsDisabled($name);
  return "the display is not connected" if $status ne "online";
  return "an update is running" if $hash->{helper}{ota} || $hash->{helper}{otaWait};
  # Restarted too early the display returns to the old firmware
  return "the display has just got new firmware, wait 90 seconds" if ReadingsVal($name, "ota", "") eq "ok" && ReadingsAge($name, "ota", 999) < 90;
  return "a self test is running" if $hash->{helper}{test};
  return "a restart is already running" if $hash->{helper}{reboot};
  my $boot = ReadingsVal($io, "info_boot", "");
  return "needs firmware 0.15.0 on the display, it has " . ReadingsVal($io, "info_version", "an unknown one") if $boot eq "";
  $hash->{helper}{reboot} = { boot => $boot, start => time() };
  readingsSingleUpdate($hash, "reboot", "running", 1);
  WallDisplay_Send($hash, "reboot", $boot);
  InternalTimer(gettimeofday() + 3, "WallDisplay_RebootCheck", "$name:reboot", 0);   # not $hash, a new plan removes its timers
  return;
}

# After its start the display reports a new info_boot and how long it has been running
sub WallDisplay_RebootCheck {
  my ($name) = split(/:/, $_[0]);
  my $hash = $defs{$name} or return;
  my $r  = $hash->{helper}{reboot} or return;
  my $io = $hash->{TRANSPORT};
  my ($boot, $sec) = (ReadingsVal($io, "info_boot", ""), time() - $r->{start});
  my $end;
  if ($boot ne $r->{boot}) {
    my $started = time() - ReadingsAge($io, "info_boot", 0) - ReadingsNum($io, "info_uptime", 0);
    if ($started >= $r->{start} - 2) { $end = "ok"; }
    else {   # it had restarted unnoticed before and only now told its new id: once more
      $r->{boot} = $boot;
      WallDisplay_Send($hash, "reboot", $boot);
    }
  }
  $end //= "failed" if $sec > 90;
  if (!$end) { InternalTimer(gettimeofday() + 3, "WallDisplay_RebootCheck", $_[0], 0); return; }
  delete $hash->{helper}{reboot};
  Log3($name, $end eq "ok" ? 3 : 2, "$name: restart of the display " . ($end eq "ok" ? "ok" : "failed, it did not come back within 90 seconds"));
  readingsSingleUpdate($hash, "reboot", $end, 1);
  return;
}

# ---------------------------------------------------------------- set and get

sub WallDisplay_Set {
  my ($hash, $name, $cmd, @a) = @_;
  $cmd //= "?";
  if ($cmd eq "debug") {
    my ($what, $min) = @a;
    return "Usage: set $name debug on [minutes 1-60] | off" if ($what // "") !~ /^(?:on|off)$/ || ($min // 15) !~ /^\d+$/ || ($min // 15) < 1 || ($min // 15) > 60;
    return "$name is disabled" if IsDisabled($name);
    WallDisplay_Send($hash, "debug", $what eq "on" ? sprintf('{"on":true,"minutes":%d}', $min // 15) : '{"on":false}');
    return;
  }
  if ($cmd eq "reboot") { return @a ? "Usage: set $name reboot" : WallDisplay_Reboot($hash); }
  if ($cmd eq "update") {
    return "$name is disabled" if IsDisabled($name);
    delete $hash->{helper}{sentRev};
    WallDisplay_Rebuild($hash);
    return;
  }
  if ($cmd eq "selftest") {
    return "Usage: set $name selftest [<device>]" if @a > 1;
    return WallDisplay_TestStart($hash, @a ? (kind => "switch", device => $a[0], key => "toggle") : (kind => "all"));
  }
  if ($cmd eq "press") {
    return "Usage: set $name press <device> <up|down|toggle|stop|power|minus|plus|mode|fan|white1-4|color1-9>" if @a != 2 || $a[1] !~ /^(?:up|down|toggle|stop|power|minus|plus|mode|fan|white[1-4]|color[1-9])$/;
    return WallDisplay_TestStart($hash, kind => "press", device => $a[0], key => $a[1]);
  }
  return WallDisplay_OtaStart($hash, @a) if $cmd eq "ota";
  if ($cmd eq "otaPassword") {
    return "Usage: set $name otaPassword <password> | off" if !@a;
    my $err = setKeyValue("WallDisplay_ota_$name", "@a" eq "off" ? undef : "@a");
    return ($err ? "Cannot save the password: $err" : undef, 1);   # 1: no event, it would contain the password
  }
  return "Unknown argument $cmd, choose one of debug:on,off ota otaPassword press reboot:noArg selftest update:noArg";
}

sub WallDisplay_Get {
  my ($hash, $name, $cmd, @a) = @_;
  $cmd //= "?";
  if ($cmd =~ /^(?:check|plan|states)$/) {
    my $c = $hash->{helper}{c} = WallDisplay_Build($hash);
    return join("\n", @{$c->{problems}} ? @{$c->{problems}} : "No problems found.", "",
      map { my $r = $_; ("$r->{id}:", map { "  $_->{dev}: $_->{type}, recognised as $_->{kind}" . ($_->{white} ? ", white $_->{white}[0]-$_->{white}[1] K" : "") . ($_->{color} ? ", color" : "") . ($_->{effects} ? ", effects " . join(", ", map { WallDisplay_EffectLabel($_) } @{$_->{effects}}) : "") . ($_->{routine} ? ", routine $_->{routine}" : "")
        . ($_->{kind} eq "tasmotalight" && $_->{fade} > 0 && ReadingsVal($_->{members}[0], "Fade", "") =~ /^off$/i ? ", does not fade: send the Tasmota commands Fade 1 and Speed " . (int($_->{fade} * 2) || 1) : "") } @{$c->{elements}{$r->{id}}}) } @{$c->{rooms}}) if $cmd eq "check";
    return join("\n", map { "$_->[0] $_->[1]" } @{$c->{plan}}) if $cmd eq "plan";
    return join("\n", (map { "state/$_ " . WallDisplay_RoomState($hash, $_) } (map { $_->{id} } @{$c->{rooms}}), @{$c->{monitor}} ? "monitor" : ()),
      "state/weather " . WallDisplay_Weather($hash));
  }
  if ($cmd eq "selftest") { return $hash->{helper}{test} ? "running" : $hash->{helper}{testText} // "no self test since the start of FHEM"; }
  if ($cmd eq "test") {
    my ($l, $err) = WallDisplay_Parse($hash, join(" ", @a));
    return $l ? join("\n", @$l) || "nothing" : "rejected: $err";
  }
  return "Unknown argument $cmd, choose one of check:noArg plan:noArg selftest:noArg states:noArg test";
}

1;

=pod
=item device
=item summary    room pages, states and commands for an MQTT touch wall display
=item summary_DE Raumseiten, Zust&auml;nde und Befehle f&uuml;r ein MQTT-Wanddisplay mit Touch
=begin html

<a id="WallDisplay"></a>
<h3>WallDisplay</h3>
<ul>
  Shows FHEM devices on a touch wall display and executes its commands. The display receives rooms, elements and states over MQTT and knows
  nothing about the house itself. Only devices with the attribute <code>displayRoom</code> can be switched.<br><br>
  <a id="WallDisplay-define"></a>
  <b>Define</b>
  <ul><code>define &lt;name&gt; WallDisplay &lt;MQTT2_DEVICE&gt; [&lt;topic prefix&gt;]</code><br>
  Every display has two devices in FHEM:
  <ul><li>The <b>MQTT2_DEVICE</b> is the postman. It uses the MQTT server FHEM already has, receives what the display reports and sends it the messages. It knows no rooms and switches nothing.
        It needs the readings hello, command, status, test_report and info_*.</li>
    <li><b>WallDisplay</b> is the brain. It builds the plan from rooms and devices, sends states, checks every key press and switches the devices. All settings and commands are here, for daily use this device is enough.</li></ul>
  So the module needs no MQTT connection of its own, and the raw messages can be seen separately when looking for a fault. Example:
  <pre>
define Display_MQTT MQTT2_DEVICE wall_display
attr Display_MQTT readingList wall-display/command:.* command\
  wall-display/hello:.* hello\
  wall-display/status:.* status\
  wall-display/test_report:.* test_report\
  wall-display/info:.* { json2nameValue($EVENT, "info_", $JSONMAP) }
define Panel WallDisplay Display_MQTT</pre>
  Without a topic prefix it is taken from the readingList.</ul><br>
  <b>Add a new device</b>
  <ul><code>attr MyCoffee displayRoom kitchen</code><br><code>attr MyCoffee displayName Coffee</code><br>
  Afterwards <code>get &lt;name&gt; check</code> shows whether everything was recognised. The display gets the new plan by itself.</ul><br>
  <a id="WallDisplay-set"></a>
  <b>Set</b>
  <ul>
    <li><a id="WallDisplay-set-debug"></a>debug on [minutes] | off<br>Remote access of the display for tests, 15 minutes if nothing else is given, at most 60.</li>
    <li><a id="WallDisplay-set-ota"></a>ota [&lt;version&gt;] [&lt;board&gt;]<br>Installs the latest firmware release, or the given version, over Wi-Fi. FHEM fetches the file from
        GitHub, compares its checksum and hands it to the display, which needs no internet itself. The settings are kept. Never happens by itself.
        Needs a password for updates on the display, <code>otaPassword</code>, the reading info_ip and IO::Socket::SSL in Perl. Firmware before 0.11.0 does not tell its board, name it then:
        <code>set &lt;name&gt; ota waveshare-esp32-c6-touch-lcd-1.47</code>. Leave the display alone for 90 seconds afterwards.
        Result: readings ota (running, restarting, ok, current, failed) and otaInfo.</li>
    <li><a id="WallDisplay-set-otaPassword"></a>otaPassword &lt;password&gt; | off<br>The password for updates that was entered on the display. It is saved in FHEM, but neither in the configuration nor in an event. With <code>global verbose 5</code> FHEM logs every command, this one, too. Avoid [ ] { } in it, FHEM may replace them.</li>
    <li><a id="WallDisplay-set-selftest"></a>selftest [&lt;device&gt;]<br>Without a device the display presses all its keys itself and reports states, texts and
        commands. Everything is compared with FHEM, nothing is switched. This takes about a minute, meanwhile the display shows a red frame.
        With a device this light or switch is <b>really switched</b> over and back by pressing its key on the display. Guarded devices are refused.
        Debug is switched on for this if necessary and off again afterwards. Result: readings selfTest (running, ok, failed), selfTestInfo, selfTestErrors and
        <code>get selftest</code>. Needs firmware 0.4.0 and the reading test_report.</li>
    <li><a id="WallDisplay-set-press"></a>press &lt;device&gt; &lt;key&gt;<br>Presses one key on the display, the device is <b>really switched</b>.
        Keys: up, toggle, down (lights), white1 to white4 and color1 to color9 (lamps with white tone or colors), sleep, wake (lamps with a LampRoutine), toggle (switches), up, stop, down (shutters), power, minus, plus, mode, fan (climate).</li>
    <li><a id="WallDisplay-set-reboot"></a>reboot<br>Restarts the display, for all displays at once <code>set TYPE=WallDisplay reboot</code>. It is back after about 15 seconds.
        Nothing in the house is switched, all settings are kept. Refused while an update or a self test is running and for 90 seconds after an update. Result: reading reboot (running, ok, failed).
        Needs firmware 0.15.0.</li>
    <li><a id="WallDisplay-set-update"></a>update<br>Reads the attributes again and sends plan and states. Necessary after a <code>reload</code> of the module.</li>
  </ul><br>
  <a id="WallDisplay-get"></a>
  <b>Get</b>
  <ul>
    <li><a id="WallDisplay-get-check"></a>check<br>Problems in the configuration and the recognised types.</li>
    <li><a id="WallDisplay-get-plan"></a><a id="WallDisplay-get-states"></a>plan, states<br>The messages for the display. Nothing is sent.</li>
    <li><a id="WallDisplay-get-selftest"></a>selftest<br>Result of the last self test with all errors.</li>
    <li><a id="WallDisplay-get-test"></a>test &lt;command as JSON&gt;<br>Shows what a command from the display would do. Nothing is switched.</li>
  </ul><br>
  <a id="WallDisplay-example"></a>
  <b>The shortest configuration</b>
  <ul>Only <code>rooms</code> and one <code>displayRoom</code> per device are necessary, everything else is optional:
  <pre>
attr Panel rooms kitchen Kitchen\
living Living room
attr MyLamp displayRoom kitchen
attr MyLamp displayName Ceiling</pre>
  <code>kitchen</code> is an id you choose yourself: a-z, 0-9 and _, at most 12 characters. It links the devices with the room and is not shown. Everything behind it is the name on the display.
  Afterwards <code>get &lt;name&gt; check</code> lists all problems.</ul><br>
  <a id="WallDisplay-attr"></a>
  <b>Attributes</b>
  <ul>
    <li><a id="WallDisplay-attr-floors"></a>floors<br>Optional. One line per floor: <code>&lt;id&gt; &lt;name&gt;</code>, e.g. <code>ground Ground floor</code>. Here <code>ground</code> is the id and
        "Ground floor" the name. Without this attribute the display shows all rooms in one list.</li>
    <li><a id="WallDisplay-attr-rooms"></a>rooms<br>One line per room. The order is the order on the display.<br>
        Without floors: <code>&lt;id&gt; &lt;name&gt;</code>, e.g. <code>kitchen Kitchen</code><br>
        With floors: <code>&lt;id&gt; &lt;id of the floor&gt; &lt;name&gt;</code>, e.g. <code>kitchen ground Kitchen</code><br>
        Names in both attributes can have two languages, German first: <code>kitchen K&uuml;che|Kitchen</code>. The attribute language chooses one.<br>
        Rooms without floors need firmware 0.10.0.</li>
    <li><a id="WallDisplay-attr-language"></a>language de|en<br>Language of the display.</li>
    <li><a id="WallDisplay-attr-dim"></a>dim &lt;seconds&gt; [&lt;percent&gt;]<br>Darkens the display when nobody has touched it for this time, to 10 percent if nothing else is given. <code>dim 60</code> dims after a minute,
        <code>dim 300 0</code> switches the light off after 5 minutes. The first touch only wakes the display and switches nothing. Default: always bright. Needs firmware 0.10.0.<br>
        If the reading dimmable is no, the backlight is not connected, and the attribute is refused (LOLIN TFT-2.4 with a D1 mini: solder TFT_LED to D1).</li>
    <li><a id="WallDisplay-attr-colors"></a>colors &lt;list&gt;<br>Keys on the page of lamps with white tone or colors: up to 9 colors as RRGGBB and up to 4 whites in kelvin, separated by spaces,
        e.g. <code>FF0000 FF7000 0028FF 2700K 4000K</code>. Default: nine common colors, whites spread over the range of the lamp. A long press on a key on the display saves the color
        shown there in this attribute, also for other displays with the same list. "Save config" keeps it after a restart. Needs firmware 0.13.0.</li>
    <li><a id="WallDisplay-attr-fade"></a>fade &lt;seconds&gt;<br>Lamps change softly in this time, 0 to 10, e.g. 0.5. Default: 1. Hue and Nanoleaf get it with the command. WLED fades by itself and gets it only if this attribute is set.
        Tasmota (<code>Fade 1</code> and <code>Speed 2</code> for one second) and zigbee2mqtt (<code>transition</code> in the settings of the lamp) are set once in the lamp.</li>
    <li><a id="WallDisplay-attr-lampControl"></a>lampControl keys|sliders<br>What the page of such a lamp shows first. A key on the page changes it. Default: keys. Needs firmware 0.13.0.</li>
    <li><a id="WallDisplay-attr-theme"></a>theme dark|light|night|navy<br>Look of the pages, default dark. The reading themes lists what the firmware of the display contains, own ones are possible, too. Needs firmware 0.14.0.</li>
    <li><a id="WallDisplay-attr-themeColors"></a>themeColors &lt;name&gt;=#RRGGBB ...<br>Changes single colours of the theme, without a new firmware: <code>themeColors lamp=#FF8800 background=#101010</code><br>
        Names: background, text, dim (less important text), key, key_text, lamp, lamp_text (key of a lamp that is on), on, on_text (other devices that are on), nav, nav_text (keys to other pages), accent (open doors, symbols), good, bad (status page). Needs firmware 0.14.0.</li>
    <li><a id="WallDisplay-attr-weatherDevice"></a>weatherDevice<br>A DWD_OpenData device with hourly forecast (ww, Neff, SunUp, TTT).</li>
    <li><a id="WallDisplay-attr-outdoorTemp"></a>outdoorTemp<br>List of <code>device:reading</code>, only values of the last 30 minutes count. If a device has the reading power with the value off, it is preferred.</li>
    <li><a id="WallDisplay-attr-neverControl"></a>neverControl<br>Regular expression with devices that must never be controlled, e.g. gates. Such a device is refused even with displayRoom.</li>
    <li><a id="WallDisplay-attr-disable"></a>disable<br>Sends nothing and executes nothing.</li>
  </ul>
  Limits: 10 floors, 24 rooms, 16 elements per room, 128 elements in total.<br><br>
  <b>Attributes of the shown devices</b>
  <ul>
    <li><a id="WallDisplay-attr-displayRoom"></a>displayRoom: id of the room from the attribute rooms, e.g. <code>kitchen</code>. With several displays <code>display:room</code> limits it to one of them (displayMonitor: option display=name).</li>
    <li><a id="WallDisplay-attr-displayName"></a>displayName: label, <code>german|english</code> or one text, at most 20 characters. Default: alias.</li>
    <li><a id="WallDisplay-attr-displayOptions"></a>displayOptions: name=value, separated by spaces. Usually not necessary.
      <ul>
        <li>type: hue, zigbee, wled, dimmer, nanoleaf, tasmota, tasmotalight, tplink, switch, wfrac, shutter, somfy. Default: recognised.</li>
        <li>order: number for the position in the room. field: name in the state. id: name in the command.</li>
        <li>members=a,b: this element shows and switches several devices. source=a: state and commands belong to another device.
            mirror=1: the device itself is switched along, e.g. a dummy.</li>
        <li>channel=POWER2: one relay of a Tasmota device. guarded=1: switching off needs a long press. dimmable=0: no brightness.
            light=1 or 0: the home page counts this switch as a lamp or as another device. Default: recognised by the name (light, lamp).</li>
        <li>power=socket powerDelay=20: the light hangs on a switched socket.</li>
        <li>before="cancel x quiet|set y off": FHEM commands before every command.</li>
        <li>min, max, step, modes, fans: limits of an air conditioner.</li>
        <li>white=2700-5000: range of the white tone in kelvin, 0 = not offered. color=0: no colors. colors=FF0000,2700K: own keys for this lamp.
            effects="Xmas tree,Warm White": only these effects of the lamp, in this order, 0 = none. Without it the first 12 are offered, of WLED 12 common ones.
            fade=0: own time for the attribute fade. Default: recognised for hue, wled, Tasmota lamps, zigbee and devices with colorpicker,CT, colorpicker,RGB or colorpicker,HEX in setList.</li>
      </ul></li>
    <li><a id="WallDisplay-attr-displayMonitor"></a>displayMonitor: shows the device on the read-only page: <code>contact</code>, <code>motion</code>, <code>power</code> or <code>gate</code>, then options
      name="Haust&uuml;r|Front door", reading, timeReading, maxAge (seconds until grey), order, field, for gates closed and open (readings of the end switches).</li>
  </ul><br>
  <a id="WallDisplay-readings"></a>
  <b>Readings</b>
  <ul>
    <li>state: online, offline, unknown or disabled, with "configuration error" if the display cannot use the plan</li>
    <li>problems: everything <code>get check</code> complains about, or none</li>
    <li>rooms, elements, rev: size and checksum of the plan</li>
    <li>firmware, ip: reported by the display</li>
    <li>dimmable: no if the backlight of the display is not connected and always on. Only the ESP8266 reports it, since firmware 0.14.2</li>
    <li>lastCommand, lastResult: last command of the display and whether it was accepted</li>
    <li>selfTest, selfTestInfo, selfTestErrors: result of the last self test</li>
    <li>reboot: result of the last <code>set &lt;name&gt; reboot</code></li>
    <li>debug, debugMinutesLeft: remote access for tests</li>
  </ul><br>
  <b>New firmware</b>
  <ul>Over USB or, once the display has a password for it, over Wi-Fi. <code>tools/usb_setup.py --ota-password</code> sets this password over USB, see the
  <a href="https://github.com/RaspiLED/fhem-walldisplay/blob/main/docs/en/guide.md">guide</a>. The module itself does not update the display.</ul>
</ul>

=end html
=begin html_DE

<a id="WallDisplay"></a>
<h3>WallDisplay</h3>
<ul>
  Zeigt FHEM-Ger&auml;te auf einem Wanddisplay mit Touch und f&uuml;hrt dessen Befehle aus. Das Display bekommt R&auml;ume, Elemente und Zust&auml;nde &uuml;ber MQTT
  und wei&szlig; selbst nichts &uuml;ber das Haus. Schalten lassen sich nur Ger&auml;te mit dem Attribut <code>displayRoom</code>.<br><br>
  <a id="WallDisplay-define"></a>
  <b>Define</b>
  <ul><code>define &lt;Name&gt; WallDisplay &lt;MQTT2_DEVICE&gt; [&lt;Topic-Pr&auml;fix&gt;]</code><br>
  Zu jedem Display geh&ouml;ren zwei Ger&auml;te in FHEM:
  <ul><li>Das <b>MQTT2_DEVICE</b> ist der Brieftr&auml;ger. Es nutzt den MQTT-Server, den FHEM schon hat, empf&auml;ngt die Meldungen des Displays und schickt ihm die Nachrichten. Es kennt keine R&auml;ume und schaltet nichts.
        Es braucht die Readings hello, command, status, test_report und info_*.</li>
    <li><b>WallDisplay</b> ist das Gehirn. Es baut aus R&auml;umen und Ger&auml;ten den Plan, sendet Zust&auml;nde, pr&uuml;ft jeden Tastendruck und schaltet die Ger&auml;te. Hier sind alle Einstellungen und Befehle, im Alltag reicht dieses Ger&auml;t.</li></ul>
  So braucht das Modul keine eigene MQTT-Verbindung, und bei der Fehlersuche sieht man die rohen Nachrichten getrennt. Beispiel:
  <pre>
define Display_MQTT MQTT2_DEVICE wall_display
attr Display_MQTT readingList wall-display/command:.* command\
  wall-display/hello:.* hello\
  wall-display/status:.* status\
  wall-display/test_report:.* test_report\
  wall-display/info:.* { json2nameValue($EVENT, "info_", $JSONMAP) }
define Panel WallDisplay Display_MQTT</pre>
  Ohne Topic-Pr&auml;fix wird es aus der readingList genommen.</ul><br>
  <b>Neues Ger&auml;t aufnehmen</b>
  <ul><code>attr MyCoffee displayRoom kitchen</code><br><code>attr MyCoffee displayName Kaffee</code><br>
  Danach zeigt <code>get &lt;Name&gt; check</code>, ob alles erkannt wurde. Das Display bekommt den neuen Plan von selbst.</ul><br>
  <a id="WallDisplay-set"></a>
  <b>Set</b>
  <ul>
    <li><a id="WallDisplay-set-debug"></a>debug on [Minuten] | off<br>Testzugang des Displays, ohne Angabe 15 Minuten, h&ouml;chstens 60.</li>
    <li><a id="WallDisplay-set-ota"></a>ota [&lt;Version&gt;] [&lt;Board&gt;]<br>Spielt die neueste ver&ouml;ffentlichte Firmware oder die genannte Version &uuml;ber WLAN auf. FHEM l&auml;dt die Datei von
        GitHub, vergleicht die Pr&uuml;fsumme und schickt sie ans Display, das selbst kein Internet braucht. Die Einstellungen bleiben erhalten. Von allein passiert das nie.
        Braucht ein Passwort f&uuml;r Updates auf dem Display, <code>otaPassword</code>, das Reading info_ip und IO::Socket::SSL in Perl. Firmware vor 0.11.0 nennt ihr Board nicht, dann geh&ouml;rt es dazu:
        <code>set &lt;Name&gt; ota waveshare-esp32-c6-touch-lcd-1.47</code>. Danach das Display 90 Sekunden in Ruhe lassen.
        Ergebnis: Readings ota (running, restarting, ok, current, failed) und otaInfo.</li>
    <li><a id="WallDisplay-set-otaPassword"></a>otaPassword &lt;Passwort&gt; | off<br>Das Passwort f&uuml;r Updates, das auf dem Display eingetragen ist. Es wird in FHEM gespeichert, steht aber weder in der Konfiguration noch in einem Ereignis. Mit <code>global verbose 5</code> schreibt FHEM jeden Befehl ins Log, auch diesen. [ ] { } darin vermeiden, FHEM ersetzt sie unter Umst&auml;nden.</li>
    <li><a id="WallDisplay-set-selftest"></a>selftest [&lt;Ger&auml;t&gt;]<br>Ohne Ger&auml;t dr&uuml;ckt das Display alle seine Tasten selbst und meldet Zust&auml;nde, Texte und Befehle.
        FHEM vergleicht alles, es wird nichts geschaltet. Das dauert etwa eine Minute, dabei hat das Display einen roten Rahmen.
        Mit Ger&auml;t wird dieses Licht oder dieser Schalter &uuml;ber die Taste am Display <b>wirklich</b> einmal um- und zur&uuml;ckgeschaltet. Gesch&uuml;tzte Ger&auml;te werden abgelehnt.
        Debug wird daf&uuml;r bei Bedarf ein- und danach wieder ausgeschaltet. Ergebnis: Readings selfTest (running, ok, failed), selfTestInfo, selfTestErrors
        und <code>get selftest</code>. Braucht Firmware ab 0.4.0 und das Reading test_report.</li>
    <li><a id="WallDisplay-set-press"></a>press &lt;Ger&auml;t&gt; &lt;Taste&gt;<br>Dr&uuml;ckt eine Taste am Display, das Ger&auml;t wird <b>wirklich</b> geschaltet.
        Tasten: up, toggle, down (Licht), white1 bis white4 und color1 bis color9 (Lampen mit Wei&szlig;ton oder Farbe), sleep, wake (Lampen mit einer LampRoutine), toggle (Schalter), up, stop, down (Rollladen), power, minus, plus, mode, fan (Klima).</li>
    <li><a id="WallDisplay-set-reboot"></a>reboot<br>Startet das Display neu, alle Displays auf einmal mit <code>set TYPE=WallDisplay reboot</code>. Nach etwa 15 Sekunden ist es wieder da.
        Im Haus wird nichts geschaltet, alle Einstellungen bleiben. Abgelehnt, solange ein Update oder ein Selbsttest l&auml;uft und 90 Sekunden nach einem Update. Ergebnis: Reading reboot (running, ok, failed).
        Braucht Firmware 0.15.0.</li>
    <li><a id="WallDisplay-set-update"></a>update<br>Liest die Attribute neu und sendet Plan und Zust&auml;nde. Nach einem <code>reload</code> des Moduls n&ouml;tig.</li>
  </ul><br>
  <a id="WallDisplay-get"></a>
  <b>Get</b>
  <ul>
    <li><a id="WallDisplay-get-check"></a>check<br>Fehler in der Konfiguration und die erkannten Ger&auml;tearten.</li>
    <li><a id="WallDisplay-get-plan"></a><a id="WallDisplay-get-states"></a>plan, states<br>Die Nachrichten f&uuml;r das Display. Es wird nichts gesendet.</li>
    <li><a id="WallDisplay-get-selftest"></a>selftest<br>Ergebnis des letzten Selbsttests mit allen Fehlern.</li>
    <li><a id="WallDisplay-get-test"></a>test &lt;Befehl als JSON&gt;<br>Zeigt, was ein Befehl vom Display ausl&ouml;sen w&uuml;rde. Es wird nichts geschaltet.</li>
  </ul><br>
  <a id="WallDisplay-example"></a>
  <b>Die k&uuml;rzeste Konfiguration</b>
  <ul>N&ouml;tig sind nur <code>rooms</code> und je Ger&auml;t ein <code>displayRoom</code>, alles andere ist freiwillig:
  <pre>
attr Panel rooms kitchen K&uuml;che\
living Wohnzimmer
attr MyLamp displayRoom kitchen
attr MyLamp displayName Decke</pre>
  <code>kitchen</code> ist eine selbst gew&auml;hlte id aus a-z, 0-9 und _, h&ouml;chstens 12 Zeichen. Sie verbindet die Ger&auml;te mit dem Raum und wird nicht angezeigt. Alles dahinter ist der Name am Display.
  Danach nennt <code>get &lt;Name&gt; check</code> alle Fehler.</ul><br>
  <a id="WallDisplay-attr"></a>
  <b>Attribute</b>
  <ul>
    <li><a id="WallDisplay-attr-floors"></a>floors<br>Freiwillig. Eine Zeile je Etage: <code>&lt;id&gt; &lt;Name&gt;</code>, z.B. <code>ground Erdgeschoss</code>. Dabei ist <code>ground</code> die id und
        "Erdgeschoss" der Name. Ohne dieses Attribut zeigt das Display alle R&auml;ume in einer Liste.</li>
    <li><a id="WallDisplay-attr-rooms"></a>rooms<br>Eine Zeile je Raum. Die Reihenfolge gilt auch am Display.<br>
        Ohne Etagen: <code>&lt;id&gt; &lt;Name&gt;</code>, z.B. <code>kitchen K&uuml;che</code><br>
        Mit Etagen: <code>&lt;id&gt; &lt;id der Etage&gt; &lt;Name&gt;</code>, z.B. <code>kitchen ground K&uuml;che</code><br>
        Namen in beiden Attributen k&ouml;nnen zweisprachig sein, zuerst Deutsch: <code>kitchen K&uuml;che|Kitchen</code>. Welche Sprache gilt, sagt das Attribut language.<br>
        R&auml;ume ohne Etagen brauchen Firmware 0.10.0.</li>
    <li><a id="WallDisplay-attr-language"></a>language de|en<br>Sprache des Displays.</li>
    <li><a id="WallDisplay-attr-dim"></a>dim &lt;Sekunden&gt; [&lt;Prozent&gt;]<br>Macht das Display dunkler, wenn es so lange niemand ber&uuml;hrt hat, ohne weitere Angabe auf 10 Prozent. <code>dim 60</code> dimmt nach einer Minute,
        <code>dim 300 0</code> schaltet das Licht nach 5 Minuten aus. Die erste Ber&uuml;hrung weckt das Display nur und schaltet nichts. Vorgabe: immer hell. Braucht Firmware 0.10.0.<br>
        Steht das Reading dimmable auf no, ist die Beleuchtung nicht angeschlossen, und das Attribut wird abgelehnt (LOLIN TFT-2.4 mit D1 mini: TFT_LED mit D1 verl&ouml;ten).</li>
    <li><a id="WallDisplay-attr-colors"></a>colors &lt;Liste&gt;<br>Tasten auf der Seite von Lampen mit Wei&szlig;ton oder Farbe: bis zu 9 Farben als RRGGBB und bis zu 4 Wei&szlig;t&ouml;ne in Kelvin, mit Leerzeichen getrennt,
        z.B. <code>FF0000 FF7000 0028FF 2700K 4000K</code>. Vorgabe: neun g&auml;ngige Farben, Wei&szlig;t&ouml;ne &uuml;ber den Bereich der Lampe verteilt. Ein langer Druck auf eine Taste am Display speichert
        die gerade leuchtende Farbe in diesem Attribut, auch bei anderen Displays mit derselben Liste. Mit "Save config" bleibt sie nach einem Neustart erhalten. Braucht Firmware 0.13.0.</li>
    <li><a id="WallDisplay-attr-fade"></a>fade &lt;Sekunden&gt;<br>In dieser Zeit &auml;ndern sich Lampen weich, 0 bis 10, z.B. 0.5. Vorgabe: 1. Hue und Nanoleaf bekommen sie mit dem Befehl. WLED &uuml;berblendet selbst und bekommt sie nur, wenn dieses Attribut gesetzt ist.
        Tasmota (<code>Fade 1</code> und <code>Speed 2</code> f&uuml;r eine Sekunde) und zigbee2mqtt (<code>transition</code> in den Einstellungen der Lampe) stellt man einmal in der Lampe ein.</li>
    <li><a id="WallDisplay-attr-lampControl"></a>lampControl keys|sliders<br>Was die Seite einer solchen Lampe zuerst zeigt, Tasten oder Schieber. Eine Taste auf der Seite wechselt. Vorgabe: keys. Braucht Firmware 0.13.0.</li>
    <li><a id="WallDisplay-attr-theme"></a>theme dark|light|night|navy<br>Aussehen der Seiten, Vorgabe dark. Das Reading themes nennt, was die Firmware des Displays enth&auml;lt, auch eigene sind m&ouml;glich. Braucht Firmware 0.14.0.</li>
    <li><a id="WallDisplay-attr-themeColors"></a>themeColors &lt;Name&gt;=#RRGGBB ...<br>&Auml;ndert einzelne Farben des Themes, ohne neue Firmware: <code>themeColors lamp=#FF8800 background=#101010</code><br>
        Namen: background (Hintergrund), text, dim (unwichtigerer Text), key, key_text (Taste), lamp, lamp_text (Taste einer Lampe, die an ist), on, on_text (andere Ger&auml;te, die an sind), nav, nav_text (Tasten zu anderen Seiten), accent (offene T&uuml;ren, Symbole), good, bad (Statusseite). Braucht Firmware 0.14.0.</li>
    <li><a id="WallDisplay-attr-weatherDevice"></a>weatherDevice<br>Ein DWD_OpenData-Ger&auml;t mit st&uuml;ndlicher Vorhersage (ww, Neff, SunUp, TTT).</li>
    <li><a id="WallDisplay-attr-outdoorTemp"></a>outdoorTemp<br>Liste aus <code>Ger&auml;t:Reading</code>, nur Werte der letzten 30 Minuten z&auml;hlen. Hat ein Ger&auml;t das Reading power mit dem Wert off, wird es bevorzugt.</li>
    <li><a id="WallDisplay-attr-neverControl"></a>neverControl<br>Regul&auml;rer Ausdruck mit Ger&auml;ten, die nie geschaltet werden d&uuml;rfen, z.B. Tore. Sie werden auch mit displayRoom abgelehnt.</li>
    <li><a id="WallDisplay-attr-disable"></a>disable<br>Sendet nichts und f&uuml;hrt nichts aus.</li>
  </ul>
  Grenzen: 10 Etagen, 24 R&auml;ume, 16 Elemente je Raum, 128 Elemente insgesamt.<br><br>
  <b>Attribute der angezeigten Ger&auml;te</b>
  <ul>
    <li><a id="WallDisplay-attr-displayRoom"></a>displayRoom: id des Raums aus dem Attribut rooms, z.B. <code>kitchen</code>. Bei mehreren Displays gilt <code>Display:Raum</code> nur f&uuml;r eines davon (displayMonitor: Option display=Name).</li>
    <li><a id="WallDisplay-attr-displayName"></a>displayName: Beschriftung, <code>deutsch|englisch</code> oder ein Text, h&ouml;chstens 20 Zeichen. Ohne Angabe gilt der alias.</li>
    <li><a id="WallDisplay-attr-displayOptions"></a>displayOptions: Name=Wert, mit Leerzeichen getrennt. Meist nicht n&ouml;tig.
      <ul>
        <li>type: hue, zigbee, wled, dimmer, nanoleaf, tasmota, tasmotalight, tplink, switch, wfrac, shutter, somfy. Ohne Angabe wird die Art erkannt.</li>
        <li>order: Zahl f&uuml;r die Position im Raum. field: Name im Zustand. id: Name im Befehl.</li>
        <li>members=a,b: Das Element zeigt und schaltet mehrere Ger&auml;te. source=a: Zustand und Befehle geh&ouml;ren zu einem anderen Ger&auml;t.
            mirror=1: Das Ger&auml;t selbst wird mitgeschaltet, z.B. ein dummy.</li>
        <li>channel=POWER2: ein Relais eines Tasmota-Ger&auml;ts. guarded=1: Ausschalten braucht einen langen Druck. dimmable=0: ohne Helligkeit.
            light=1 oder 0: Die Startseite z&auml;hlt diesen Schalter als Lampe oder als anderes Ger&auml;t. Vorgabe: am Namen erkannt (Licht, Lampe, Leuchte).</li>
        <li>power=Steckdose powerDelay=20: Das Licht h&auml;ngt an einer schaltbaren Steckdose.</li>
        <li>before="cancel x quiet|set y off": FHEM-Befehle vor jedem Befehl.</li>
        <li>min, max, step, modes, fans: Grenzen einer Klimaanlage.</li>
        <li>white=2700-5000: Bereich des Wei&szlig;tons in Kelvin, 0 = nicht anbieten. color=0: keine Farben. colors=FF0000,2700K: eigene Tasten f&uuml;r diese Lampe.
            effects="Xmas tree,Warm White": nur diese Effekte der Lampe, in dieser Reihenfolge, 0 = keine. Ohne Angabe gibt es die ersten 12, bei WLED 12 g&auml;ngige.
            fade=0: eigene Zeit f&uuml;r das Attribut fade. Vorgabe: erkannt bei hue, wled, Tasmota-Lampen, zigbee und Ger&auml;ten mit colorpicker,CT, colorpicker,RGB oder colorpicker,HEX im setList.</li>
      </ul></li>
    <li><a id="WallDisplay-attr-displayMonitor"></a>displayMonitor: Zeigt das Ger&auml;t auf der reinen Anzeigeseite: <code>contact</code>, <code>motion</code>, <code>power</code> oder <code>gate</code>, danach Optionen
      name="Haust&uuml;r|Front door", reading, timeReading, maxAge (Sekunden, bis der Wert grau wird), order, field, bei Toren closed und open (Readings der Endschalter).</li>
  </ul><br>
  <a id="WallDisplay-readings"></a>
  <b>Readings</b>
  <ul>
    <li>state: online, offline, unknown oder disabled, dazu "configuration error", wenn das Display den Plan nicht verwenden kann</li>
    <li>problems: alles, was <code>get check</code> bem&auml;ngelt, sonst none</li>
    <li>rooms, elements, rev: Gr&ouml;&szlig;e und Pr&uuml;fsumme des Plans</li>
    <li>firmware, ip: vom Display gemeldet</li>
    <li>dimmable: no, wenn die Beleuchtung des Displays nicht angeschlossen und immer an ist. Meldet nur der ESP8266, seit Firmware 0.14.2</li>
    <li>lastCommand, lastResult: letzter Befehl vom Display und ob er angenommen wurde</li>
    <li>selfTest, selfTestInfo, selfTestErrors: Ergebnis des letzten Selbsttests</li>
    <li>reboot: Ergebnis des letzten <code>set &lt;Name&gt; reboot</code></li>
    <li>debug, debugMinutesLeft: Testzugang des Displays</li>
  </ul><br>
  <b>Neue Firmware</b>
  <ul>&Uuml;ber USB oder, sobald das Display ein Passwort daf&uuml;r hat, &uuml;ber WLAN. Dieses Passwort setzt <code>tools/usb_setup.py --ota-password</code> &uuml;ber USB, siehe
  <a href="https://github.com/RaspiLED/fhem-walldisplay/blob/main/docs/de/anleitung.md">Anleitung</a>. Das Modul selbst aktualisiert das Display nicht.</ul>
</ul>

=end html_DE
=cut
