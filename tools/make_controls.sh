#!/bin/sh
# Writes the file for the FHEM command "update". Run it after every change of the module.
cd "$(dirname "$0")/.." || exit 1
f=FHEM/98_WallDisplay.pm
echo "UPD $(date +%Y-%m-%d_%H:%M:%S) $(wc -c < $f | tr -d ' ') $f" > controls_fhem-walldisplay.txt
