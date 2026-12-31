#!/bin/sh
# 【共通】 A zip, which runs by itself (no Simutrans needed beforehand): the Windows build (after build_windows.sh),
# the data of the game from simutrans/, pak64, the panel, and a short guide in Japanese.
#   sh interlocking/tools/make_portable.sh <output dir> [pak64 zip]
# Without the pak64 zip it is downloaded (simupak64-124-0.zip, Artistic License).
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(mkdir -p "$1" && cd "$1" && pwd)
PAKZIP=$2
cd "$R"
H=$(git rev-parse --short HEAD)
N=TID-simutrans-portable-win64-$H
D="$OUT/$N"
rm -rf "$D" "$D.zip"
mkdir -p "$D"
cp build/win64/sim-WinGDI-OTRP-TID.exe "$D/"
for f in ai config font music script text themes film_helper.ps1 readme.txt license.txt license_squirrel.txt copyright.txt thanks.txt; do
	cp -r "simutrans/$f" "$D/"
done
cp -r interlocking/panel "$D/interlocking_panel"
cp interlocking/tools/il_cli.py "$D/"
if [ -z "$PAKZIP" ]; then
	PAKZIP="$OUT/simupak64-124-0.zip"
	[ -f "$PAKZIP" ] || curl -sSL -o "$PAKZIP" https://downloads.sourceforge.net/project/simutrans/pak64/124-0/simupak64-124-0.zip
fi
T=$(mktemp -d)
unzip -q "$PAKZIP" -d "$T"
cp -r "$T/simutrans/pak" "$D/pak"
python3 interlocking/tools/tab_additions.py "${OTRP_TAG:-otrp-v64_3_1}" ja "$D/pak/text/ja_tid.tab"
python3 interlocking/tools/tab_additions.py "${OTRP_TAG:-otrp-v64_3_1}" en "$D/pak/text/en_tid.tab"
rm -rf "$T"
sed "s/@COMMIT@/$H/" interlocking/tools/portable_README.txt > "$D/README_TID.txt"
(cd "$OUT" && zip -qr "$N.zip" "$N")
echo "=> $OUT/$N.zip"
