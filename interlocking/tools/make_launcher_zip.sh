#!/bin/sh
# 【共通】 The files the launcher can hand out: the exe, the panel, the base scripts of the game (script/*.nut) and
# text/ja.tab, en.tab with the added texts (no .ps1, .py), for the admin to unpack over the Simutrans folder of the server before publishing again.
#   sh interlocking/tools/make_launcher_zip.sh <output dir>
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(mkdir -p "$1" && cd "$1" && pwd)
cd "$R"
H=$(git rev-parse --short HEAD)
N=TID-simutrans-launcher-$H
D="$OUT/$N"
rm -rf "$D" "$D.zip"
mkdir -p "$D/text"
cp build/win64/sim-WinGDI-OTRP-TID.exe "$D/"
cp -r interlocking/panel "$D/interlocking_panel"
# with old base scripts no scripted tool (pak/tool/) can be selected
cp -r simutrans/script "$D/script"
cp simutrans/text/ja.tab simutrans/text/en.tab "$D/text/"
sed "s/@COMMIT@/$H/" interlocking/tools/launcher_README.txt > "$D/README_launcher.txt"
(cd "$OUT" && zip -qr "$N.zip" "$N")
echo "=> $OUT/$N.zip"
