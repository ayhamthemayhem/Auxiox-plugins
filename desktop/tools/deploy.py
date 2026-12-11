#!/usr/bin/env python3
"""Install, list or remove the suite's desktop plug-ins on a Mac on the network (the studio Mac).

The desktop counterpart of the SDK's tools/mpc_remote.py. It copies the built VST3 and AU bundles
over SSH into the remote user's own plug-in folders (no administrator rights, nothing else on the
machine is touched), resets the Audio Unit cache and checks what it installed. Apple's auval only
sees third-party Audio Units from the logged-in desktop session, so over SSH it is skipped with the
command to run on that Mac instead.

    deploy.py --host <mac> list
    deploy.py --host <mac> install [Adept Athanor ...] [--formats vst3,au] [--dry-run]
    deploy.py --host <mac> remove Adept [--formats vst3,au] [--dry-run]
    deploy.py --host <mac> verify [Adept ...]

The host can also come from the AUXIOX_STUDIO_HOST environment variable. SSH key login must work
(ssh-copy-id once). Only bundles named "Auxiox <Name>" in ~/Library/Audio/Plug-Ins/VST3 and
~/Library/Audio/Plug-Ins/Components are ever written or removed.

Installs are the user's decision (AGENTS.md): run install or remove only when asked to.
Standard library only.
"""
import argparse
import json
import os
import plistlib
import shlex
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DESKTOP = os.path.dirname(HERE)
SUITE = os.path.dirname(DESKTOP)

MANUFACTURER_CODE = "Axox"           # permanent; the AU's manufacturer
FORMATS = {                          # format → (artefact folder, extension, remote folder)
    "vst3": ("VST3", ".vst3", "VST3"),
    "au": ("AU", ".component", "Components"),
}


def suite_plugins():
    """Every plugin of the suite: a folder with a plugin.json and a src/<Name>.cpp."""
    names = []
    for name in sorted(os.listdir(SUITE)):
        if os.path.isfile(os.path.join(SUITE, name, "plugin.json")) and os.path.isfile(os.path.join(SUITE, name, "src", name + ".cpp")):
            names.append(name)
    return names


def manifest(name):
    with open(os.path.join(SUITE, name, "plugin.json")) as f:
        return json.load(f)


def local_bundle(build, config, name, fmt):
    folder, ext, _ = FORMATS[fmt]
    return os.path.join(build, f"Auxiox{name}_artefacts", config, folder, f"Auxiox {name}{ext}")


def bundle_version(path):
    with open(os.path.join(path, "Contents", "Info.plist"), "rb") as f:
        return plistlib.load(f).get("CFBundleShortVersionString", "?")


def remote(host, script, stdin=None, capture=True):
    """Runs a POSIX sh script on the host. The remote login shell may be fish, so the script is
    passed to `sh -c` as one single-quoted word, which fish and sh read alike."""
    cmd = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", host, "sh -c " + shlex.quote(script)]
    return subprocess.run(cmd, stdin=stdin, capture_output=capture, text=stdin is None)


def cmd_list(args):
    script = r'''
for kind in VST3 Components; do
  for b in "$HOME/Library/Audio/Plug-Ins/$kind"/Auxiox*; do
    [ -e "$b" ] || continue
    v=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$b/Contents/Info.plist" 2>/dev/null || echo "?")
    echo "$kind|$(basename "$b")|$v"
  done
done
'''
    r = remote(args.host, script)
    if r.returncode != 0:
        sys.exit(f"ssh {args.host} failed: {r.stderr.strip()}")
    rows = [line.split("|") for line in r.stdout.splitlines() if line.count("|") == 2]
    if not rows:
        print(f"{args.host}: no Auxiox plug-ins installed")
        return
    print(f"{args.host}: Auxiox plug-ins installed")
    for kind, bundle, version in rows:
        print(f"  {kind:<10} {bundle:<28} {version}")


def selected(args):
    known = suite_plugins()
    names = args.plugins or known
    for n in names:
        if n not in known:
            sys.exit(f"{n}: not a plugin of the suite ({', '.join(known)})")
    fmts = [f.strip().lower() for f in args.formats.split(",") if f.strip()]
    for f in fmts:
        if f not in FORMATS:
            sys.exit(f"unknown format {f} (vst3, au)")
    return names, fmts


def cmd_install(args):
    names, fmts = selected(args)
    plan = []
    for name in names:
        for fmt in fmts:
            path = local_bundle(args.build, args.config, name, fmt)
            if not os.path.isdir(path):
                sys.exit(f"{path} not built: cmake --build --preset mac-release")
            sign = subprocess.run(["codesign", "--verify", "--deep", path], capture_output=True, text=True)
            if sign.returncode != 0:
                sys.exit(f"{path}: code signature does not verify: {sign.stderr.strip()}")
            version = bundle_version(path)
            want = manifest(name)["version"]
            if version != want:
                sys.exit(f"{path} is version {version}, plugin.json says {want}: rebuild first")
            plan.append((name, fmt, path, version))

    for name, fmt, path, version in plan:
        dest = FORMATS[fmt][2]
        bundle = os.path.basename(path)
        print(f"{'would install' if args.dry_run else 'installing'} {bundle} {version} → {args.host}:~/Library/Audio/Plug-Ins/{dest}/")
        if args.dry_run:
            continue
        # Unpack beside the target, then swap, so a failed copy never leaves half a bundle.
        script = f'''set -e
d="$HOME/Library/Audio/Plug-Ins/{dest}"
mkdir -p "$d"
tmp="$d/.auxiox-incoming"
rm -rf "$tmp"
mkdir "$tmp"
tar -C "$tmp" -xf -
xattr -dr com.apple.quarantine "$tmp/{bundle}" 2>/dev/null || true
rm -rf "$d/{bundle}"
mv "$tmp/{bundle}" "$d/{bundle}"
rmdir "$tmp"
'''
        tar = subprocess.Popen(["tar", "-C", os.path.dirname(path), "-cf", "-", bundle], stdout=subprocess.PIPE)
        r = remote(args.host, script, stdin=tar.stdout)
        tar.stdout.close()
        tar.wait()
        if tar.returncode != 0 or r.returncode != 0:
            sys.exit(f"copy of {bundle} failed: {(r.stderr or b'').decode(errors='replace').strip()}")

    if args.dry_run:
        return
    if "au" in fmts:
        reset_au_cache(args.host)
    verify(args.host, names, fmts)
    print("Done. In Live: rescan (Settings → Plug-Ins → Rescan), or restart Live if a changed plug-in was open.")


def reset_au_cache(host):
    remote(host, "killall -9 AudioComponentRegistrar 2>/dev/null; true")


def verify(host, names, fmts):
    """Checks the installed bundles on the host: present, the expected version, signature intact;
    and, where macOS allows it, validates each AU with auval."""
    failed = 0
    for name in names:
        want = manifest(name)["version"]
        for fmt in fmts:
            dest, bundle = FORMATS[fmt][2], f"Auxiox {name}{FORMATS[fmt][1]}"
            script = f'''b="$HOME/Library/Audio/Plug-Ins/{dest}/{bundle}"
[ -d "$b" ] || {{ echo "missing"; exit 0; }}
v=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$b/Contents/Info.plist" 2>/dev/null)
codesign --verify --deep --strict "$b" 2>/dev/null && s=signed || s=unsigned
echo "$v $s"'''
            out = remote(host, script).stdout.strip()
            ok = out == f"{want} signed"
            failed += 0 if ok else 1
            print(f"  {'PASS' if ok else 'FAIL'}  {bundle:<28} {out}")

    if "au" not in fmts:
        return failed == 0
    # macOS shows third-party Audio Units only to the logged-in desktop (Aqua) session. Over SSH
    # (a Background session) auval sees Apple's own units and nothing else, so it cannot validate.
    session = remote(host, "launchctl managername").stdout.strip()
    if session != "Aqua":
        print(f"  auval: skipped. Over SSH ({session} session) macOS hides third-party Audio Units from auval.")
        print("         To validate, run in Terminal on that Mac: "
              + "; ".join(f"auval -v aufx {manifest(n)['uid']} {MANUFACTURER_CODE}" for n in names))
    else:
        for name in names:
            r = remote(host, f"auval -v aufx {manifest(name)['uid']} {MANUFACTURER_CODE} 2>&1 | tail -3")
            ok = "AU VALIDATION SUCCEEDED" in r.stdout
            failed += 0 if ok else 1
            print(f"  {'PASS' if ok else 'FAIL'}  auval {name}" + ("" if ok else "\n" + r.stdout))
    if failed:
        sys.exit(1)
    return True


def cmd_verify(args):
    names, fmts = selected(args)
    verify(args.host, names, fmts)


def cmd_remove(args):
    if not args.plugins:
        sys.exit("name the plug-ins to remove (for example: remove Adept)")
    names, fmts = selected(args)
    for name in names:
        for fmt in fmts:
            dest = FORMATS[fmt][2]
            bundle = f"Auxiox {name}{FORMATS[fmt][1]}"
            print(f"{'would remove' if args.dry_run else 'removing'} {args.host}:~/Library/Audio/Plug-Ins/{dest}/{bundle}")
            if not args.dry_run:
                r = remote(args.host, f'rm -rf "$HOME/Library/Audio/Plug-Ins/{dest}/{bundle}"')
                if r.returncode != 0:
                    sys.exit(f"remove failed: {r.stderr.strip()}")
    if not args.dry_run and "au" in fmts:
        reset_au_cache(args.host)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default=os.environ.get("AUXIOX_STUDIO_HOST"), help="the Mac to install on (or AUXIOX_STUDIO_HOST)")
    ap.add_argument("--build", default=os.path.join(DESKTOP, "build", "mac"), help="the CMake build folder")
    ap.add_argument("--config", default="Release")
    sub = ap.add_subparsers(dest="command", required=True)
    sub.add_parser("list", help="the Auxiox plug-ins installed on the host")
    for name, helptext in (("install", "copy built plug-ins to the host"), ("remove", "delete plug-ins from the host"),
                           ("verify", "check the installed plug-ins (version, signature, auval where possible)")):
        p = sub.add_parser(name, help=helptext)
        p.add_argument("plugins", nargs="*", help="plug-ins (default for install: all)")
        p.add_argument("--formats", default="vst3,au", help="vst3, au or both (default)")
        p.add_argument("--dry-run", action="store_true", help="show what would happen, change nothing")
    args = ap.parse_args()
    if not args.host:
        sys.exit("no host: pass --host or set AUXIOX_STUDIO_HOST")
    {"list": cmd_list, "install": cmd_install, "remove": cmd_remove, "verify": cmd_verify}[args.command](args)


if __name__ == "__main__":
    main()
