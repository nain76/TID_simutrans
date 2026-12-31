#!/usr/bin/env python3
"""Writes the texts added by this branch (graphics, film, ...) to a short file, which players append to their own
simutrans/text/<lang>.tab. The ja.tab of the repository has only the texts of OTRP, so it must not replace the full
one of a game.
    python3 interlocking/tools/tab_additions.py <OTRP tag> <lang> <output file>
"""
import subprocess, sys

tag, lang, out = sys.argv[1:4]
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
    f.write(f"# TID_simutrans: texts added to OTRP ({tag}). Append these lines to the end of simutrans/text/{lang}.tab\n")
    for k, v in added:
        f.write(f"{k}\n{v}\n")
print(f"{out}: {len(added)} texts")
