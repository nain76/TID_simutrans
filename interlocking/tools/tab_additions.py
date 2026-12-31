#!/usr/bin/env python3
"""Writes the texts added by this branch (graphics, film, ...) to a short file for the text folder of a pakset
(<pakset>/text/ja_tid.tab). The game reads every <pakset>/text/<2 letters>*.tab after simutrans/text/<lang>.tab and
its texts win, so nobody has to edit ja.tab. (Never put it in simutrans/text/: each .tab there is a language.)
The ja.tab of the repository has only the texts of OTRP, so it must not replace the full one of a game.
    python3 interlocking/tools/tab_additions.py <OTRP tag> <lang> <output file> [plain]
With "plain" only the pairs are written (the data of ja_tsuiki.ps1, which appends them to ja.tab).
"""
import subprocess, sys

tag, lang, out = sys.argv[1:4]
plain = sys.argv[4:5] == ["plain"]
encoding = "utf-8" if lang == "ja" else "latin-1"


def pairs(text):
    lines = text.split("\n")
    result, i = [], 1  # the first line is the name of the language
    while i < len(lines):
        if lines[i].startswith("#") or lines[i] == "":
            i += 1
            continue
        result.append((lines[i], lines[i + 1] if i + 1 < len(lines) else ""))
        i += 2
    return result


base = {k for k, _ in pairs(subprocess.check_output(["git", "show", f"{tag}:simutrans/text/{lang}.tab"]).decode(encoding))}
own = pairs(open(f"simutrans/text/{lang}.tab", encoding=encoding).read())
added = [(k, v) for k, v in own if k not in base]
with open(out, "w", encoding=encoding, newline="\n") as f:
    # A UTF-8 file must start with the paragraph sign; the rest of that line is read as a comment
    mark = "\u00a7" if encoding == "utf-8" else ""
    if not plain:
        f.write(f"{mark}# TID_simutrans: texts added to OTRP ({tag}). Put this file in the text folder of the pakset\n")
    for k, v in added:
        f.write(f"{k}\n{v}\n")
print(f"{out}: {len(added)} texts")
