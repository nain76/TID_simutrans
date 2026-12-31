#!/bin/sh
# 【共通】 The files the launcher does not hand out (scripts): film_helper.ps1, il_cli.py, the added texts and a guide.
#   sh interlocking/tools/make_extras.sh <output dir>
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(mkdir -p "$1" && cd "$1" && pwd)
cd "$R"
H=$(git rev-parse --short HEAD)
N=TID-simutrans-extras-$H
D="$OUT/$N"
rm -rf "$D" "$D.zip"
mkdir -p "$D"
cp simutrans/film_helper.ps1 interlocking/tools/il_cli.py "$D/"
sh interlocking/tools/make_tsuiki.sh "$D/ja_tsuiki"
sed "s/@COMMIT@/$H/" interlocking/tools/extras_README.txt > "$D/README_TID_extras.txt"
(cd "$OUT" && zip -qr "$N.zip" "$N")
echo "=> $OUT/$N.zip"
