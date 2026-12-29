#!/bin/sh
# Collects the license texts of all software inside the built firmware: collect_licenses.sh <build folder> <target folder>
# The build folder is .../build/<name>, the ESP-IDF is found where ESPHome keeps it.
set -e
build=$1; out=$2; root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$out"
cp "$root"/LICENSES/* "$out"/
idf=$(sed -n 's/.*"idf_path": *"\([^"]*\)".*/\1/p' "$build/build/project_description.json")
[ -d "$idf" ] || { echo "ESP-IDF not found"; exit 1; }
copy() { # <base folder> <prefix>
  (cd "$1" && find . -type f \( -iname 'LICENSE*' -o -iname 'COPYING*' -o -iname 'NOTICE*' \) -not -path './tools/*' -not -path './examples/*' -not -path './docs/*') |
    while read -r f; do cp "$1/$f" "$out/$2-$(echo "${f#./}" | tr '/ ' '__')"; done
}
copy "$idf" esp-idf
copy "$build/managed_components" component
for f in roboto montserrat; do
  curl -sSf -o "$out/font-$f-OFL.txt" "https://raw.githubusercontent.com/google/fonts/main/ofl/$f/OFL.txt"
done
curl -sSf -o "$out/font-material-symbols-LICENSE.txt" https://raw.githubusercontent.com/google/material-design-icons/master/LICENSE
curl -sSf -o "$out/esphome-LICENSE.txt" https://raw.githubusercontent.com/esphome/esphome/release/LICENSE
ls "$out" | wc -l
