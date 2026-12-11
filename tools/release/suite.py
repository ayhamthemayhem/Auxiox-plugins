#!/usr/bin/env python3
"""Release helper for the Auxiox suite (standard library only).

    suite.py plugins                      the suite's plugins, one per line
    suite.py version <Name>               the plugin's version (plugin.json)
    suite.py check-tag <tag>              "<Name>-v<version>": exit 1 unless it names a plugin at that version
    suite.py notes <Name>                 what's new in the current version (the README's "Release notes")
    suite.py body <Name> [--notarised]    the GitHub release page: summary, what's new, downloads, install
    suite.py manifest <Name> <tag> <repo> <assets dir>
                                          writes <assets dir>/release.json and SHA256SUMS.txt for a release

release.json is the suite's release record, read by the website (docs/releasing.md has the schema,
"auxiox.release/1"): the product, its version, and every downloadable file with its platform,
format, size, SHA-256 and download URL. Every Auxiox repository that publishes releases attaches one.
"""
import datetime
import hashlib
import json
import os
import re
import sys

SUITE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCHEMA = "auxiox.release/1"

# Asset file names: <Vendor>-<Product>-<version>-<platform>.<ext>
ASSET = re.compile(r"^(?P<vendor>[A-Za-z0-9]+)-(?P<product>[A-Za-z0-9]+)-(?P<version>\d+\.\d+\.\d+)-(?P<platform>[a-z0-9]+)\.(?P<ext>zip|dmg|pkg|exe|msi)$")
PLATFORMS = {
    "mpc": {"label": "MPC (standalone)", "formats": ["MPC plugin (VST2, 32- and 64-bit ARM)"],
            "requires": "MPC OS 3.10.1 or later, External Plugin Support on; effects also run on the MPC Sample (firmware 1.4.0+) as Knob FX"},
    "macos": {"label": "macOS", "formats": ["VST3", "AU", "Standalone"],
              "requires": "macOS 12 or later, Apple Silicon or Intel"},
    "windows": {"label": "Windows", "formats": ["VST3", "Standalone"], "requires": "Windows 10 or later, x64"},
}


def plugins():
    return sorted(n for n in os.listdir(SUITE)
                  if os.path.isfile(os.path.join(SUITE, n, "plugin.json")) and os.path.isfile(os.path.join(SUITE, n, "src", n + ".cpp")))


def manifest_of(name):
    with open(os.path.join(SUITE, name, "plugin.json"), encoding="utf-8") as f:
        return json.load(f)


def summary(m):
    """plugin.json's description, which the MPC shows, as a release summary for every platform."""
    return re.sub(r" for the MPC\.", ".", m.get("description", ""), count=1)


def notes(name):
    """What changed in the current version, for players: the README's "## Release notes" → "### <version>"
    text. Release notes are written for the people who download the plugin; the "Status" changelog below
    them is the development log and is not used here. A version without its own notes fails the release."""
    version = manifest_of(name)["version"]
    with open(os.path.join(SUITE, name, "README.md"), encoding="utf-8") as f:
        text = f.read()
    section = re.search(r"^## Release notes\n(.*?)(?=^## )", text, re.M | re.S)
    entry = section and re.search(r"^### %s\s*\n(.*?)(?=^### |\Z)" % re.escape(version), section.group(1), re.M | re.S)
    if not entry or not entry.group(1).strip():
        sys.exit("suite.py: %s/README.md has no \"### %s\" under \"## Release notes\": write the release notes first" % (name, version))
    return entry.group(1).strip()


def release_body(name, notarised=False):
    """The GitHub release page: the summary, what's new, the downloads, how to install."""
    m = manifest_of(name)
    v = m["version"]
    knobs = ", ".join(k["label"] for k in m.get("knobs", []))
    shift = ", ".join(k["label"] for k in m.get("shiftKnobs", []))
    gate = ("The macOS builds are signed and notarised by Apple." if notarised else
            "The macOS builds are not notarised by Apple yet: if macOS blocks them after the download, `INSTALL.txt` in the zip shows the one-line fix.")
    return "\n".join([
        summary(m),
        "",
        "### What's new",
        "",
        notes(name),
        "",
        "### Downloads",
        "",
        "| File | For |",
        "|---|---|",
        "| `Auxiox-%s-%s-mpc.zip` | Akai MPC standalone hardware (MPC OS 3.10.1 or later) and the MPC Sample as a Knob FX (firmware 1.4.0 or later) |" % (name, v),
        "| `Auxiox-%s-%s-macos.zip` | macOS 12 or later, Apple Silicon or Intel: VST3, AU and a standalone app |" % (name, v),
        "",
        "### Install",
        "",
        "- **MPC:** turn on *Preferences → Enhancements (Beta) → Enable Enhancements* and *External Plugin Support*. Unzip, copy the "
        "`Auxiox - VST - %s` folder into a folder named `VST2 Plugins` at the top of a drive, and restart the MPC: the plugin is under "
        "External Plugins." % name,
        "- **MPC Sample:** turn on *MIDI Config → Dev Enhancements (Beta) → Custom Plug-In Support*, copy the same folder into `VST2 Plugins` "
        "on the microSD card (SD Card Access mode), and pick it at the bottom of the FX list. Knobs: %s; with SHIFT: %s." % (knobs, shift),
        "- **macOS:** copy `Auxiox %s.vst3` into `~/Library/Audio/Plug-Ins/VST3/` and `Auxiox %s.component` into "
        "`~/Library/Audio/Plug-Ins/Components/`, then rescan plug-ins in your DAW. %s" % (name, name, gate),
        "",
        "The desktop and MPC builds give the same audio: every release is null-tested against the MPC build before it is published. "
        "Source code: MIT. Desktop builds: AGPLv3 (built with JUCE). Checksums: `SHA256SUMS.txt`; machine-readable record: `release.json`.",
    ])


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def write_manifest(name, tag, repo, folder):
    m = manifest_of(name)
    assets = []
    for file in sorted(os.listdir(folder)):
        a = ASSET.match(file)
        if not a:
            continue
        if a["product"] != name or a["version"] != m["version"]:
            sys.exit("suite.py: %s does not belong to %s %s" % (file, name, m["version"]))
        path = os.path.join(folder, file)
        info = PLATFORMS.get(a["platform"], {"label": a["platform"], "formats": [], "requires": ""})
        assets.append({"file": file, "platform": a["platform"], "platformLabel": info["label"], "formats": info["formats"],
                       "requires": info["requires"], "size": os.path.getsize(path), "sha256": sha256(path),
                       "url": "https://github.com/%s/releases/download/%s/%s" % (repo, tag, file)})
    if not assets:
        sys.exit("suite.py: no release files for %s in %s" % (name, folder))
    record = {
        "schema": SCHEMA,
        "vendor": m["manufacturer"],
        "product": m["name"],
        "id": "%s.%s" % (m["manufacturer"].lower(), m["name"].lower()),
        "kind": m.get("kind", "effect"),
        "version": m["version"],
        "tag": tag,
        "date": datetime.date.today().isoformat(),
        "summary": summary(m),
        "notes": notes(name),
        "license": {"source": "MIT", "desktopBinaries": "AGPL-3.0 (built with JUCE)", "mpcBinaries": "MIT"},
        "source": "https://github.com/%s" % repo,
        "release": "https://github.com/%s/releases/tag/%s" % (repo, tag),
        "mpcSampleKnobs": {"knobs": [k["label"] for k in m.get("knobs", [])], "shiftKnobs": [k["label"] for k in m.get("shiftKnobs", [])]},
        "assets": assets,
    }
    with open(os.path.join(folder, "release.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(record, f, indent=2)
        f.write("\n")
    with open(os.path.join(folder, "SHA256SUMS.txt"), "w", encoding="utf-8", newline="\n") as f:
        for a in assets:
            f.write("%s  %s\n" % (a["sha256"], a["file"]))
    print("release.json: %s %s, %d files" % (name, m["version"], len(assets)))


def main(argv):
    if not argv:
        sys.exit(__doc__)
    cmd, args = argv[0], argv[1:]
    if cmd == "plugins":
        print("\n".join(plugins()))
    elif cmd == "version" and len(args) == 1:
        print(manifest_of(args[0])["version"])
    elif cmd == "check-tag" and len(args) == 1:
        m = re.match(r"^([A-Za-z0-9]+)-v(\d+\.\d+\.\d+)$", args[0])
        if not m or m.group(1) not in plugins():
            sys.exit("tag %s is not <Plugin>-v<version> for a plugin of the suite (%s)" % (args[0], ", ".join(plugins())))
        if manifest_of(m.group(1))["version"] != m.group(2):
            sys.exit("tag %s, but %s/plugin.json is version %s" % (args[0], m.group(1), manifest_of(m.group(1))["version"]))
        print(m.group(1))
    elif cmd == "notes" and len(args) == 1:
        print(notes(args[0]))
    elif cmd == "body" and len(args) in (1, 2):
        print(release_body(args[0], notarised="--notarised" in args[1:]))
    elif cmd == "manifest" and len(args) == 4:
        write_manifest(*args)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
