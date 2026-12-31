#!/bin/sh
# 【共通】 Puts ja_tsuiki.bat / ja_tsuiki.ps1 / ja_tsuiki.txt (the Japanese texts added by this branch) in a folder.
# Double-clicking ja_tsuiki.bat appends the texts to text\ja.tab of a game (again and again without doubling them).
#   sh interlocking/tools/make_tsuiki.sh <folder>
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$1"
D=$(cd "$1" && pwd)
cd "$R"
cp interlocking/tools/ja_tsuiki.bat interlocking/tools/ja_tsuiki.ps1 "$D/"
python3 interlocking/tools/tab_additions.py "${OTRP_TAG:-otrp-v64_3_1}" ja "$D/ja_tsuiki.txt" plain >/dev/null
