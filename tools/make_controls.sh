#!/bin/sh
# Writes the file for the FHEM command "update". Run it after every change of a module.
cd "$(dirname "$0")/.." || exit 1
for f in FHEM/98_WallDisplay.pm FHEM/98_LampRoutine.pm; do
  echo "UPD $(date +%Y-%m-%d_%H:%M:%S) $(wc -c < $f | tr -d ' ') $f"
done > controls_fhem-walldisplay.txt
