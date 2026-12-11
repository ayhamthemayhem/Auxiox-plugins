#!/usr/bin/env python3
"""Checks that everything git tracks in this repository is fit to publish (the repository is public).

    check_public.py                    scan the tracked and staged files; exit 1 on any problem
    check_public.py --install-hook     also install it as this clone's git pre-push hook

Maintainers keep private notes in their checkout (session logs, plans, design-review material),
ignored through .git/info/exclude, so they are never committed. This check is the safety net:
  - no tracked file may be one of those private notes;
  - no tracked text file may contain a LAN address, a host or user name or a home path, a
    third-party product name, or a reference to design documents that are not part of the project;
  - no Markdown link may point at a file that is not in the repository.
The pre-push hook runs it before every push. Standard library only.
"""
import os
import re
import stat
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEXT = (".md", ".txt", ".json", ".py", ".sh", ".cmake", ".cpp", ".h", ".in", ".yml", ".yaml", ".toml", "LICENSE", ".gitignore")
SELF = "tools/release/check_public.py"

PRIVATE_FILES = re.compile(r"^(NEXT-SESSION|SUITE-PLAN|DESKTOP-PLAN|ATHANOR-PAN-ROOM-PROPOSAL)\.md$|^\.impeccable/|^\.publicignore$|^specs/|^VST_SPEC_NEW/")

FORBIDDEN = [
    (r"\b192\.168\.\d+\.\d+\b|\b10\.\d+\.\d+\.\d+\b", "a LAN address"),
    (r"ayhams-mac-mini|ayhamkteash|/Users/[A-Za-z]", "a host, user name or home path"),
    (r"Auxiox-archive", "a private archive path"),
    (r"(?i)decompil|disassembl|reverse[- ]engineer|reference binary|reference implementation", "wording about where designs came from"),
    (r"(?i)\bspace echo\b|\brc-?20\b|\bxln\b|lexicon|marshall|soundtoys|fabfilter|dolby|pultec|fairchild|\bneve\b|studer|ampex|technics|ortofon|\bshure\b|roland|tascam", "a third-party product name"),
    (r"\b(?:SSL|EMT|dbx|TEAC|LA-?2A|RC20|XLN)\b", "a third-party product name"),   # short names: exact case only
    (r"VST_SPEC_NEW|ATHANOR-PAN-ROOM|SUITE-PLAN|NEXT-SESSION|DESKTOP-PLAN|\.impeccable/", "a private note"),
    (r"_SPEC\.md|module-specs|\.\./specs/|\(specs/|-spec\.md", "a reference to design documents outside the project"),
    (r"(?<![A-Za-z])\[(?:O|D|I)\]", "a confidence tag from design documents outside the project"),
]
# Files allowed to name the private notes (they explain that the notes exist and stay out of git).
MAY_NAME_NOTES = {"AGENTS.md", "docs/releasing.md"}

LINK = re.compile(r"(?<!\w)\[([^\]]*)\]\(([^)\s]+)\)")


def git(*args):
    return subprocess.run(["git", "-C", REPO] + list(args), capture_output=True, text=True, check=True).stdout


def tracked():
    files = set(git("ls-files").splitlines()) | set(git("diff", "--cached", "--name-only", "--diff-filter=AM").splitlines())
    return sorted(f for f in files if f and os.path.isfile(os.path.join(REPO, f)))


def check():
    files = tracked()
    problems = []
    for p in files:
        if PRIVATE_FILES.search(p):
            problems.append("%s: a private note is tracked (git rm --cached it)" % p)
            continue
        if not (p.endswith(TEXT) or os.path.basename(p) in TEXT) or p == SELF:
            continue
        with open(os.path.join(REPO, p), encoding="utf-8", errors="replace") as f:
            text = f.read()
        in_code = False
        for n, line in enumerate(text.splitlines(), 1):
            for pattern, why in FORBIDDEN:
                if why == "a private note" and p in MAY_NAME_NOTES:
                    continue
                if re.search(pattern, line):
                    problems.append("%s:%d: %s: %s" % (p, n, why, line.strip()[:120]))
            if p.endswith(".md"):
                if line.lstrip().startswith("```"):
                    in_code = not in_code
                    continue
                if in_code:
                    continue
                for m in LINK.finditer(line):
                    target = m.group(2)
                    if re.match(r"^[a-z]+:", target) or target.startswith("#") or target.startswith("../../releases"):
                        continue
                    path = os.path.normpath(os.path.join(os.path.dirname(p), target.split("#")[0]))
                    if path.startswith(".."):
                        continue      # outside the repository (the MPC Plugin SDK around it)
                    if not os.path.exists(os.path.join(REPO, path)):
                        problems.append("%s:%d: a link to a file that is not in the repository: %s" % (p, n, target))
    print("check_public: %d tracked files" % len(files))
    if problems:
        print("check_public: %d problem(s):" % len(problems))
        print("\n".join("  " + x for x in problems))
        return 1
    print("check_public: clean")
    return 0


def install_hook():
    hook = os.path.join(git("rev-parse", "--git-dir").strip(), "hooks", "pre-push")
    hook = hook if os.path.isabs(hook) else os.path.join(REPO, hook)
    os.makedirs(os.path.dirname(hook), exist_ok=True)
    with open(hook, "w") as f:
        f.write("#!/bin/sh\n# Installed by tools/release/check_public.py --install-hook: blocks a push that is not fit to publish.\n"
                "exec python3 \"$(git rev-parse --show-toplevel)/tools/release/check_public.py\"\n")
    os.chmod(hook, os.stat(hook).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    print("check_public: pre-push hook installed at %s" % hook)


if __name__ == "__main__":
    if "--install-hook" in sys.argv[1:]:
        install_hook()
    sys.exit(check())
