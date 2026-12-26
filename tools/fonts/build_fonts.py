#!/usr/bin/env python3
"""Regenerate app/core/FontData.h from the X11 misc-fixed BDF fonts.

The three fonts are rendered by LovyanGFX's U8g2 support. We build them with
U8g2's bdfconv using the same flags:

    bdfconv -f 1 -b 0 -m '32-255,1024-1279' -n NAME font.bdf -o font.c

Ranges:
  32-255      ASCII + Latin-1 (French accents and the old font coverage)
  1024-1279   U+0400..U+04FF, the whole basic Cyrillic block (including Ё/ё)

To add another script, add its Unicode range to RANGES (and keep the layout
mapping in app/core/KeyLayouts.cpp in sync), then run this script and inspect
the generated header. The X11 misc-fixed fonts are public domain.

Usage:
  python tools/fonts/build_fonts.py                 # download pinned U8g2 once, build bdfconv if needed
  python tools/fonts/build_fonts.py --check         # fail if FontData.h is stale
  python tools/fonts/build_fonts.py --u8g2-dir ../u8g2 --bdfconv ../u8g2/tools/font/bdfconv/bdfconv

Network is only needed for the first form (the download is cached in the user's
cache directory; set CPADV_FONT_CACHE to choose another). Requires a C compiler for the
bdfconv helper unless --bdfconv points at a ready executable.
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

# Pinned U8g2 snapshot used when --u8g2-dir is not given.
U8G2_COMMIT = "761f68c0858aa370b4361d81ab8c4c452e76582e"
U8G2_URL = f"https://github.com/olikraus/u8g2/archive/{U8G2_COMMIT}.tar.gz"
RANGES = "32-255,1024-1279"
FONTS = [
    ("6x10.bdf", "u8g2_font_6x10_tf"),
    ("6x13.bdf", "u8g2_font_6x13_tf"),
    ("6x13B.bdf", "u8g2_font_6x13B_tf"),
]
ROOT = Path(__file__).resolve().parents[2]
SCRIPT_DIR = Path(__file__).resolve().parent
CACHE = Path(os.environ.get("CPADV_FONT_CACHE", Path.home() / ".cache" / "cpadv-fonts"))
DEFAULT_OUT = ROOT / "app" / "core" / "FontData.h"


def download_u8g2(cache: Path) -> Path:
    target = cache / f"u8g2-{U8G2_COMMIT}"
    if target.is_dir():
        return target
    cache.mkdir(parents=True, exist_ok=True)
    archive = cache / f"u8g2-{U8G2_COMMIT[:12]}.tar.gz"
    if not archive.exists():
        print(f"Downloading {U8G2_URL} ...", file=sys.stderr)
        with urllib.request.urlopen(U8G2_URL) as response, archive.open("wb") as out:
            shutil.copyfileobj(response, out)
    print(f"Extracting {archive.name} ...", file=sys.stderr)
    with tarfile.open(archive, "r:gz") as tf:
        # Python 3.12+ supports the safe data filter; older Pythons ignore it.
        try:
            tf.extractall(cache, filter="data")
        except TypeError:
            tf.extractall(cache)
    if not target.is_dir():
        raise SystemExit(f"unexpected archive layout: {target} not found")
    return target


def find_u8g2(explicit: str | None) -> Path:
    if explicit:
        path = Path(explicit).expanduser().resolve()
        if not (path / "tools" / "font" / "bdf").is_dir():
            raise SystemExit(f"not a U8g2 checkout: {path}")
        return path
    env = os.environ.get("U8G2_DIR")
    if env:
        return find_u8g2(env)
    return download_u8g2(CACHE)


def find_bdfconv(u8g2: Path, explicit: str | None, cc: str | None) -> Path:
    if explicit:
        path = Path(explicit).expanduser().resolve()
        if not path.is_file():
            raise SystemExit(f"bdfconv not found: {path}")
        return path
    tool = u8g2 / "tools" / "font" / "bdfconv"
    local = tool / ("bdfconv.exe" if os.name == "nt" else "bdfconv")
    if local.is_file() and not (cc and explicit):
        # U8g2 ships a Windows bdfconv.exe; on other systems prefer building our own below.
        if os.name == "nt":
            return local
    built = CACHE / ("bdfconv.exe" if os.name == "nt" else "bdfconv")
    if built.is_file():
        return built
    compiler = cc or os.environ.get("CC") or "cc"
    CACHE.mkdir(parents=True, exist_ok=True)
    sources = sorted(tool.glob("bdf*.c")) + [tool / "fd.c", tool / "main.c"]
    missing = [p for p in sources if not p.is_file()]
    if missing:
        raise SystemExit(f"bdfconv sources missing: {missing[0]}")
    cmd = [compiler, "-O2", "-I", str(tool), *[str(p) for p in sources], "-o", str(built)]
    if os.name != "nt":
        cmd.append("-lm")
    print("Compiling bdfconv:", " ".join(cmd), file=sys.stderr)
    subprocess.run(cmd, check=True)
    return built


def build_font(bdfconv: Path, bdf_dir: Path, bdf: str, name: str, tmp: Path) -> str:
    source = bdf_dir / bdf
    if not source.is_file():
        raise SystemExit(f"missing BDF source: {source}")
    c_file = tmp / f"{name}.c"
    if c_file.exists(): c_file.unlink()
    cmd = [str(bdfconv), "-f", "1", "-b", "0", "-m", RANGES, "-n", name, "-o", str(c_file), str(source)]
    print("Running:", " ".join(cmd), file=sys.stderr)
    subprocess.run(cmd, check=True)
    lines = c_file.read_text(encoding="utf-8", errors="strict").replace("\r\n", "\n").splitlines()
    start = next(i for i, line in enumerate(lines) if line.startswith("const uint8_t"))
    match = re.match(r"const uint8_t (\w+)\[(\d+)\]", lines[start])
    if not match or match.group(1) != name:
        raise SystemExit(f"unexpected bdfconv declaration in {c_file}: {lines[start]}")
    strings = []
    for line in lines[start + 1:]:
        if line.startswith('  "'):
            strings.append(line.rstrip())
            if line.rstrip().endswith('";'):
                break
    if not strings or not strings[-1].endswith('";'):
        raise SystemExit(f"could not find the array data in {c_file}")
    return f"static const uint8_t {name}[{match.group(2)}] =\n" + "\n".join(strings)


def generate(u8g2: Path, bdfconv: Path, tmp: Path) -> str:
    bdf_dir = u8g2 / "tools" / "font" / "bdf"
    arrays = [build_font(bdfconv, bdf_dir, bdf, name, tmp) for bdf, name in FONTS]
    header = "\n".join([
        "#pragma once",
        "// Latin-1 + Cyrillic bitmap fonts generated by tools/fonts/build_fonts.py from the X11 misc-fixed",
        "// BDF sources (public domain) with U8g2 bdfconv: -f 1 -b 0 -m '32-255,1024-1279'.",
        f"// U8g2 pin: {U8G2_COMMIT}.",
        "// Format: U8g2, rendered by lgfx::U8g2font. Do not edit by hand: regenerate with the script.",
        "#include <stdint.h>",
        "",
    ])
    return header + "\n" + "\n\n".join(arrays) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--u8g2-dir", help="local U8g2 checkout (default: download the pinned snapshot)")
    parser.add_argument("--bdfconv", help="ready bdfconv executable (default: bundled/built from U8g2)")
    parser.add_argument("--cc", help="C compiler used to build bdfconv (default: CC or cc)")
    parser.add_argument("--out", default=str(DEFAULT_OUT), help="output header (default: app/core/FontData.h)")
    parser.add_argument("--check", action="store_true", help="only compare; fail if the output differs")
    args = parser.parse_args()

    u8g2 = find_u8g2(args.u8g2_dir)
    bdfconv = find_bdfconv(u8g2, args.bdfconv, args.cc)
    work = CACHE / "work"   # keep intermediates in the workspace on Windows sandboxes too
    work.mkdir(parents=True, exist_ok=True)
    generated = generate(u8g2, bdfconv, work)
    out = Path(args.out).expanduser().resolve()
    if args.check:
        current = out.read_text(encoding="utf-8").replace("\r\n", "\n") if out.is_file() else ""
        if current != generated:
            print(f"{out} is stale: run python tools/fonts/build_fonts.py", file=sys.stderr)
            return 1
        print(f"{out} matches bdfconv output ({len(generated)} bytes)")
        return 0
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("w", encoding="utf-8", newline="\n") as f:
        f.write(generated)
    print(f"Wrote {out} ({len(generated)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
