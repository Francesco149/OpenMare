#!/usr/bin/env python3
"""check_links.py [FILE.md ..] — every relative link of the given (default: all tracked) markdown files resolves.
Code spans and fenced blocks are not links. Exit 1 and one line per broken link."""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
files = sys.argv[1:] or [os.path.join(ROOT, f) for f in subprocess.run(["git", "-C", ROOT, "ls-files", "*.md"], capture_output=True,
                                                                        text=True, check=True).stdout.split("\n") if f]
bad = n = 0
for f in files:
    with open(f, encoding="utf-8") as fh:
        text = fh.read()
    text = re.sub(r"^ *(```|~~~)[\s\S]*?^ *\1", lambda m: "\n" * m[0].count("\n"), text, flags=re.M)
    text = re.sub(r"`[^`\n]*`", "``", text)
    for m in re.finditer(r"\]\(([^()\s]+)\)", text):
        to = m[1].split("#")[0]
        if not to or re.match(r"[a-z]+:", to) or not re.search(r"/|\.(md|py|tsv|c|h|json|jsonl|sh|png|txt|yaml)$", to):    # `](x,y)` in decompiled prose
            continue
        n += 1
        if not os.path.exists(os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(f)), to))):
            print("%s:%d: %s" % (os.path.relpath(f, ROOT), text.count("\n", 0, m.start()) + 1, m[1]))
            bad += 1
print("%d files, %d relative links, %d broken" % (len(files), n, bad), file=sys.stderr)
sys.exit(1 if bad else 0)
