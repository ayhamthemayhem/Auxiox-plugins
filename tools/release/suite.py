#!/usr/bin/env python3
"""Release helper for the Auxiox suite (standard library only).

    suite.py plugins                      the suite's plugins, one per line
    suite.py version <Name>               the plugin's version (plugin.json)
    suite.py check-tag <tag>              "<Name>-v<version>": exit 1 unless it names a plugin at that version
    suite.py notes <Name>                 release notes: the version's changelog entry from the plugin's README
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


def notes(name):
    """The README's changelog entry for the current version ("- **1.4.2 (date)...:** text"), unwrapped."""
    version = manifest_of(name)["version"]
    with open(os.path.join(SUITE, name, "README.md"), encoding="utf-8") as f:
        text = f.read()
    m = re.search(r"^- \*\*%s\b.*$" % re.escape(version), text, re.M)
    entry = m.group(0)[2:] if m else "%s %s." % (name, version)
    return entry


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
        "summary": m.get("description", ""),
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
    elif cmd == "manifest" and len(args) == 4:
        write_manifest(*args)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
