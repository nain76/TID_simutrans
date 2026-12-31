#!/bin/sh
# Packs the Windows build (after build_windows.sh) into a zip for the players.
#   sh interlocking/tools/make_zip.sh <output dir>
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(mkdir -p "$1" && cd "$1" && pwd)
cd "$R"
H=$(git rev-parse --short HEAD)
N=TID-simutrans-OTRP-v64.3.1-win64-$H
D="$OUT/$N"
rm -rf "$D" "$D.zip"
mkdir -p "$D/text"
cp build/win64/sim-WinGDI-OTRP-TID.exe "$D/"
cp -r interlocking/panel "$D/interlocking_panel"
cp interlocking/tools/il_cli.py simutrans/film_helper.ps1 "$D/"
# only the added texts: the ja.tab of the repository lacks many texts of a full game
T=${OTRP_TAG:-otrp-v64_3_1}  # the OTRP version this branch is based on
python3 interlocking/tools/tab_additions.py "$T" ja "$D/text/ja_tid_add.tab"
python3 interlocking/tools/tab_additions.py "$T" en "$D/text/en_tid_add.tab"
sed "s/@COMMIT@/$H/" interlocking/tools/dist_README.txt > "$D/README.txt"
(cd "$OUT" && zip -qr "$N.zip" "$N")
echo "=> $OUT/$N.zip"
