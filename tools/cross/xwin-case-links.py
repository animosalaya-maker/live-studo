#!/usr/bin/env python3
"""Add case-variant symlinks to an `xwin splat` tree.

Windows file names are case-insensitive, so sources say <Mmdeviceapi.h> or link Dxgi.lib
while the SDK ships mmdeviceapi.h / dxgi.lib. For every header and library this adds the
lower-case and capitalised spellings, and the exact spellings used by the given source trees.

usage: xwin-case-links.py XWIN_DIR [SOURCE_DIR ...]
"""
import os, re, sys

root = sys.argv[1]
dirs = {}
for d, _, files in os.walk(root):
    if files:
        dirs[d] = files

wanted = set()
pat = re.compile(rb'([A-Za-z0-9_.]+\.(?:h|hpp|lib))\b')
for src in sys.argv[2:]:
    for d, _, files in os.walk(src):
        if '/.git' in d:
            continue
        for f in files:
            if not f.endswith(('.c', '.cpp', '.h', '.hpp', '.cmake', '.txt', '.cc', '.inl')):
                continue
            try:
                data = open(os.path.join(d, f), 'rb').read()
            except OSError:
                continue
            for m in pat.finditer(data):
                name = m.group(1).decode(errors='ignore')
                wanted.add(name)

made = 0
for d, files in dirs.items():
    existing = set(os.listdir(d))
    lower = {f.lower(): f for f in files}
    variants = set()
    for f in files:
        variants.add(f.lower())
        variants.add(f[:1].upper() + f[1:].lower())
    for w in wanted:
        if w.lower() in lower:
            variants.add(w)
    for v in variants:
        if v not in existing and v.lower() in lower:
            os.symlink(lower[v.lower()], os.path.join(d, v))
            existing.add(v)
            made += 1
print(f'{made} links added')
