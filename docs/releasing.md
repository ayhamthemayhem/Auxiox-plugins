# Releasing

How a plugin release is made, what it contains, and how other sites (the Auxiox website) read it.

## One release per plugin version

A release is one plugin at one version, tagged `<Plugin>-v<version>` (`Athanor-v1.4.2`). The version is the plugin's `plugin.json` `"version"` (and `info.version` in its `.cpp`, which must agree: see [../AGENTS.md](../AGENTS.md)). Plugins move independently: a change to one plugin is a release of that plugin only; a change to a shared module is a release of every plugin that uses it ([architecture.md](architecture.md) has the table).

### Cutting a release

1. Bump the version in `plugin.json` and `info.version`, add the changelog entry to the plugin's README (`- **<version> (<date>):** …`, under Status: the development log), and write the **release notes** for players under `## Release notes` → `### <version>` in the same README. The release refuses a version without release notes.
2. Run the tests locally (`tools/check_all.sh`; in `desktop/`, `ctest --preset mac`) and commit.
3. Tag and push: `git tag Athanor-v1.4.2 && git push origin Athanor-v1.4.2`.

The tag starts [`.github/workflows/release.yml`](../.github/workflows/release.yml). It refuses a tag whose version differs from `plugin.json`. To build several plugins at once, or to build without publishing (a dry run), use **Actions → Release → Run workflow**: name the plugins (or `all`) and tick **publish** to create the missing releases.

### What the pipeline does

| Job | Runner | Does |
|---|---|---|
| `plan` | Linux | Which plugins: the tag's, or the ones named |
| `mpc` | macOS | Checks out the MPC Plugin SDK (pinned: `SDK_REF`) with this repository as its `plugins/`, installs the pinned cross-compiler, then [`tools/release/build_mpc.sh`](../tools/release/build_mpc.sh): `tools/check_all.sh` (native + 32-bit + 64-bit ARM builds, the SDK's host simulator, every acceptance and module test) and the SDK's packager |
| `desktop-macos` | macOS | [`tools/release/build_desktop_macos.sh`](../tools/release/build_desktop_macos.sh): the universal desktop build, the MPC reference renders, every desktop test (the cores, the editor self-test, the null test of each VST3 against the references), signing, the zip |
| `desktop-windows` | Windows | Prepared, opt-in, not yet released: the cores' build and test |
| `release` | Linux | Per plugin: `release.json` and `SHA256SUMS.txt` ([`tools/release/suite.py`](../tools/release/suite.py)), then the GitHub release: the plugin's summary, its release notes, the downloads and how to install (`suite.py body`). A version that already has a release is skipped |

Nothing is published if a test fails. The module tests' CPU-time budgets are calibrated on a maintainer's Mac; on GitHub's shared machines they are reported, not enforced (`AUXIOX_CPU_ADVISORY`, see `AuxioxModules/tests/cpu_budget.h`), so run `tools/check_all.sh` locally before a release. The same scripts run on a Mac: `tools/release/build_mpc.sh dist Athanor` and `tools/release/build_desktop_macos.sh dist Athanor` (from this folder, inside an SDK checkout) write the same zips into `dist/`.

### macOS signing

Without signing secrets the desktop bundles carry an ad-hoc signature. They work, but macOS quarantines a downloaded copy, and `INSTALL.txt` then tells the user how to clear the quarantine. For downloads that open without warnings, add these repository secrets (an Apple Developer Program membership is needed):

| Secret | Value |
|---|---|
| `MACOS_CERTIFICATE_P12` | The "Developer ID Application" certificate and key, exported as .p12, base64-encoded |
| `MACOS_CERTIFICATE_PASSWORD` | The .p12's password |
| `MACOS_SIGN_IDENTITY` | `Developer ID Application: <name> (<team id>)` |
| `APPLE_ID`, `APPLE_TEAM_ID`, `APPLE_APP_PASSWORD` | For notarisation (`notarytool`; an app-specific password) |

The pipeline then signs with the hardened runtime, notarises and staples. This path has not been run yet: try it with **Run workflow** (publish off) the first time.

## Release files

File names follow one pattern, shared by every Auxiox tool so the website can sort them: **`<Vendor>-<Product>-<version>-<platform>.<ext>`**.

| Platform | File | Contents |
|---|---|---|
| `mpc` | `Auxiox-Athanor-1.4.2-mpc.zip` | `Auxiox - VST - Athanor/` (unzip into `VST2 Plugins`), `INSTALL.txt`, the plugin's README |
| `macos` | `Auxiox-Athanor-1.4.2-macos.zip` | `Auxiox Athanor.vst3`, `.component`, `.app`, `INSTALL.txt`, `LICENSES/` (MIT, AGPL-3.0, OFL) |
| `windows` | `Auxiox-Athanor-1.4.2-windows.zip` | (planned) |

Every release also has `release.json` and `SHA256SUMS.txt`.

## `release.json` (schema `auxiox.release/1`)

The machine-readable record of a release. A website or tool lists releases with the GitHub API (`GET /repos/ayhamthemayhem/auxiox-plugins/releases`; for another tool, its own repository), takes each release's `release.json` asset, and has everything it needs to show and link the downloads. Other Auxiox repositories attach the same file, so one site can list every tool.

```json
{
  "schema": "auxiox.release/1",
  "vendor": "Auxiox",
  "product": "Athanor",
  "id": "auxiox.athanor",
  "kind": "effect",
  "version": "1.4.2",
  "tag": "Athanor-v1.4.2",
  "date": "2026-12-11",
  "summary": "Athanor: room, delay and space for the MPC. …",
  "notes": "First public release, and the first for desktop DAWs: … Program 4 is now called Tape Echoes (same settings and sound).",
  "license": { "source": "MIT", "desktopBinaries": "AGPL-3.0 (built with JUCE)", "mpcBinaries": "MIT" },
  "source": "https://github.com/ayhamthemayhem/auxiox-plugins",
  "release": "https://github.com/ayhamthemayhem/auxiox-plugins/releases/tag/Athanor-v1.4.2",
  "mpcSampleKnobs": { "knobs": ["Time", "Fbk", "Mix"], "shiftKnobs": ["Decay", "PreDly", "Damp"] },
  "assets": [
    {
      "file": "Auxiox-Athanor-1.4.2-macos.zip",
      "platform": "macos",
      "platformLabel": "macOS",
      "formats": ["VST3", "AU", "Standalone"],
      "requires": "macOS 12 or later, Apple Silicon or Intel",
      "size": 29842939,
      "sha256": "…",
      "url": "https://github.com/ayhamthemayhem/auxiox-plugins/releases/download/Athanor-v1.4.2/Auxiox-Athanor-1.4.2-macos.zip"
    }
  ]
}
```

| Field | Meaning |
|---|---|
| `schema` | Always `auxiox.release/1` for this layout; a breaking change gets a new number |
| `id` | Stable product id, `<vendor>.<product>` in lower case: the key a site groups releases by |
| `kind` | `effect` or `instrument` (other tools may add their own kinds) |
| `version`, `tag`, `date` | Semantic version, the git tag, the release date (ISO) |
| `summary`, `notes` | One paragraph about the product; what's new in this version, from the README's release notes (Markdown) |
| `license` | Licences of the source and of each kind of binary |
| `assets[]` | One per download: platform key and label, formats, requirements, size in bytes, SHA-256, direct download URL |
| `mpcSampleKnobs` | Plugin-specific: the MPC Sample's Knob FX labels |

## Before you push

This repository is public. Maintainers may keep private notes in their own checkout (session logs, plans, design-review material); they list them in their clone's `.git/info/exclude`, so git never sees them. The safety net is [`tools/release/check_public.py`](../tools/release/check_public.py):

```sh
python3 tools/release/check_public.py                  # scan what git tracks or has staged
python3 tools/release/check_public.py --install-hook   # once per clone: run it before every push
```

It fails when a tracked file is one of the private notes, when a tracked text file contains a LAN address, a host or user name, a home path, a third-party product name or a reference to design documents outside the project, or when a Markdown link points at a file that is not in the repository. With the hook installed, such a push is refused before anything leaves the computer.
