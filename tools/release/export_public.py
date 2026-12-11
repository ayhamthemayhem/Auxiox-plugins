#!/usr/bin/env python3
"""Exports the public tree of this repository into a folder (the public repository's working copy).

    export_public.py <target folder> [--check]

This repository is the private workshop: working notes, design-tool files and specs live here and are
listed in .publicignore. The exporter copies every *tracked* file except those, then makes the copy
safe to publish:
  - Markdown links to files that stay private become plain text (no dead links in the public tree);
  - every exported text file is scanned for private details (LAN addresses, host and user names,
    home paths), third-party product names and reverse-engineering wording, and the export stops
    if anything is found, naming the file and line.
The target folder keeps its own .git (if any); everything else in it is replaced. --check scans and
reports without writing. Standard library only.
"""
import fnmatch
import os
import re
import shutil
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEXT = (".md", ".txt", ".json", ".py", ".sh", ".cmake", ".cpp", ".h", ".in", ".yml", ".yaml", ".toml", "LICENSE", ".gitignore")

# Things that must never reach the public tree. (pattern, why)
FORBIDDEN = [
    (r"\b192\.168\.\d+\.\d+\b|\b10\.\d+\.\d+\.\d+\b", "a LAN address"),
    (r"ayhams-mac-mini|ayhamkteash|/Users/[A-Za-z]", "a host, user name or home path"),
    (r"Auxiox-archive", "a private archive path"),
    (r"(?i)decompil|disassembl|reverse[- ]engineer|reference binary|reference implementation", "reverse-engineering wording"),
    (r"(?i)\bspace echo\b|\brc-?20\b|\bxln\b|lexicon|marshall|soundtoys|fabfilter|dolby|pultec|fairchild|\bneve\b|studer|ampex|technics|ortofon|\bshure\b|roland|tascam", "a third-party product name"),
    (r"\b(?:SSL|EMT|dbx|TEAC|LA-?2A|RC20|XLN)\b", "a third-party product name"),   # short names: exact case only
    (r"VST_SPEC_NEW|ATHANOR-PAN-ROOM", "a private file"),
    (r"_SPEC\.md|module-specs|\.\./specs/|\(specs/|-spec\.md", "a reference to the removed design specs"),
    (r"(?<![A-Za-z])\[(?:O|D|I)\]", "a confidence tag from the removed design specs"),
]


def tracked():
    out = subprocess.run(["git", "-C", REPO, "ls-files", "-z"], capture_output=True, check=True).stdout
    return [p for p in out.decode().split("\0") if p]


def private_patterns():
    pats = []
    with open(os.path.join(REPO, ".publicignore"), encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#"):
                pats.append(line)
    return pats


def is_private(path, pats):
    for p in pats:
        if p.endswith("/"):
            if path.startswith(p) or ("/" + p) in ("/" + path):
                return True
        elif fnmatch.fnmatch(path, p) or fnmatch.fnmatch(os.path.basename(path), p):
            return True
    return False


LINK = re.compile(r"(!?)\[([^\]]*)\]\(([^)\s]+)\)")


def unlink_private(text, path, pats):
    """[text](target) → text, when the target (relative to the file) is a private path."""
    base = os.path.dirname(path)

    def repl(m):
        bang, label, target = m.groups()
        if re.match(r"^[a-z]+:", target) or target.startswith("#"):
            return m.group(0)
        resolved = os.path.normpath(os.path.join(base, target.split("#")[0])).replace(os.sep, "/")
        if resolved.startswith("../"):
            return m.group(0)       # outside the repository (the SDK): left alone
        probe = resolved + ("/" if not os.path.splitext(resolved)[1] else "")
        if is_private(resolved, pats) or is_private(probe, pats):
            return label
        return m.group(0)

    return LINK.sub(repl, text)


def main(argv):
    if not argv:
        sys.exit(__doc__)
    target, check = os.path.abspath(argv[0]), "--check" in argv[1:]
    pats = private_patterns()
    files = [p for p in tracked() if not is_private(p, pats)]
    problems = []
    outputs = {}
    for p in files:
        src = os.path.join(REPO, p)
        if not os.path.isfile(src):
            continue
        if p.endswith(TEXT) or os.path.basename(p) in TEXT:
            with open(src, encoding="utf-8", errors="replace") as f:
                text = f.read()
            if p.endswith(".md"):
                text = unlink_private(text, p, pats)
            for n, line in enumerate(text.splitlines(), 1):
                for pattern, why in FORBIDDEN:
                    if p == "tools/release/export_public.py":
                        continue
                    if re.search(pattern, line):
                        problems.append("%s:%d: %s: %s" % (p, n, why, line.strip()[:120]))
            outputs[p] = text
        else:
            outputs[p] = None
    print("export_public: %d of %d tracked files are public" % (len(files), len(tracked())))
    if problems:
        print("export_public: %d problem(s); nothing exported:" % len(problems))
        print("\n".join("  " + x for x in problems))
        return 1
    if check:
        print("export_public: clean (--check: nothing written)")
        return 0
    os.makedirs(target, exist_ok=True)
    for name in os.listdir(target):
        if name == ".git":
            continue
        full = os.path.join(target, name)
        shutil.rmtree(full) if os.path.isdir(full) and not os.path.islink(full) else os.remove(full)
    for p, text in outputs.items():
        dst = os.path.join(target, p)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if text is None:
            shutil.copy2(os.path.join(REPO, p), dst)
        else:
            with open(dst, "w", encoding="utf-8", newline="") as f:
                f.write(text)
            shutil.copymode(os.path.join(REPO, p), dst)
    print("export_public: wrote %s" % target)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
