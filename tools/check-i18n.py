"""Repo conformance check (audit finding 7+11): EFIGS table integrity and
the AGENTS.md 'Current:' version line vs actual tags/VERSION.

Usage (from repo root):  python tools/check-i18n.py
Exit 0 = all good, 1 = mismatch (fail the build, do not release).
"""
import re
import subprocess
import sys

FAILS = []


def fail(msg):
    FAILS.append(msg)
    print("MISMATCH:", msg)


def placeholders(s):
    return sorted(set(re.findall(r"\{(\d+)\}", s)))


# --- 1. windows-c Lang.cs: 6 strings per Add, same placeholders x5 ---
src = open("windows-c/source/Lang.cs", encoding="utf-8").read()
adds = re.findall(r'Add\(t,\s*("[^"]*")((?:[^;])*?)\);', src, re.S)
if not adds:
    fail("windows-c/source/Lang.cs: no Add() entries found")
seen = set()
for key_raw, body in adds:
    key = key_raw.strip('"')
    if key in seen:
        fail(f"Lang.cs: duplicate key {key}")
    seen.add(key)
    strs = re.findall(r'"(?:[^"\\]|\\.)*"', body)
    if len(strs) != 5:
        fail(f"Lang.cs: key {key} has {len(strs)} translations, want 5")
        continue
    ph = [placeholders(s) for s in strs]
    if any(p != ph[0] for p in ph):
        fail(f"Lang.cs: key {key} placeholder mismatch {ph}")
print(f"Lang.cs: {len(seen)} keys checked")

# --- 2. generic-python l10n.py: 5-tuple per key, same placeholders x5 ---
# Note: load l10n.py directly by file (not `from mandelbrot.l10n import`),
# so the check does not execute mandelbrot/__init__.py (which needs numpy).
import importlib.util
_spec = importlib.util.spec_from_file_location(
    "check_l10n", "generic-python/source/mandelbrot/l10n.py")
_mod = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_mod)
STRINGS = _mod.STRINGS
for key, row in STRINGS.items():
    if len(row) != 5:
        fail(f"l10n.py: key {key} has {len(row)} translations, want 5")
        continue
    ph = [placeholders(s) for s in row]
    if any(p != ph[0] for p in ph):
        fail(f"l10n.py: key {key} placeholder mismatch {ph}")
print(f"l10n.py: {len(STRINGS)} keys checked")

# --- 3. AGENTS.md Current: line vs latest tags / VERSION ---
agents = open("AGENTS.md", encoding="utf-8").read()
m = re.search(r"^- Current: mixed — (.*?)\(a lagging", agents, re.M | re.S)
if not m:
    fail("AGENTS.md: no 'Current:' line found")
    declared = {}
else:
    declared = dict((env.strip(), ver)
                    for ver, env in re.findall(r"`([\d.]+)` on\s+([a-z-]+)", m.group(1)))
    def norm4(v):
        # X.Y.Z.B; pre-scheme 3-part versions read as build 0.
        return tuple(map(int, (v.split(".") + ["0"])[:4]))

    tags = subprocess.run(["git", "tag", "--list"], capture_output=True,
                          text=True, check=True).stdout.split()
    latest = {}
    for t in tags:
        mm = re.match(r"^([a-z-]+)-v(\d+\.\d+\.\d+(?:\.\d+)?)$", t)
        if mm:
            env, ver = mm.group(1), mm.group(2)
            if env not in latest or norm4(ver) > norm4(latest[env]):
                latest[env] = ver
    pyver = re.search(r'VERSION = "([\d.]+)"',
                      open("generic-python/source/mandelbrot/__init__.py",
                           encoding="utf-8").read()).group(1)
    latest["generic-python"] = pyver
    for env, ver in declared.items():
        if env not in latest:
            fail(f"AGENTS.md: {env} has no tags/VERSION to compare")
        elif norm4(latest[env]) != norm4(ver):
            fail(f"AGENTS.md: {env} says {ver} but newest is {latest[env]}")
print(f"Current: line checked ({', '.join(f'{k}={v}' for k, v in sorted(declared.items()))})")

if FAILS:
    print(f"{len(FAILS)} PROBLEM(S) — do not release")
    sys.exit(1)
print("ALL CHECKS OK")
