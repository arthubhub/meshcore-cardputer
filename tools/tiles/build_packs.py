#!/usr/bin/env python3
"""Map packs ready to unzip onto the Cardputer's SD card, from OpenStreetMap data (tools/tiles/packs/catalog.json).

Each pack is one zip holding tiles/<z>/<x>/<y>.bin and tiles/packs/<id>.txt: any number of packs unzip into the same
SD card, the firmware reads them all (zoom levels from the folders, a missing tile taken from a less detailed pack).

Needs Docker and Python 3 (no other package). Per pack: the area is cut out of the latest Protomaps build of
OpenStreetMap (only the parts needed are downloaded), drawn by MapLibre Native in the Docker image of
tools/tiles/renderer/, converted to the Cardputer's raw format, zipped; the intermediate files are then deleted, so the
disk only ever holds one pack in progress plus the zips. Stopped and run again, it carries on where it was.

    python3 tools/tiles/build_packs.py --estimate                  # sizes of every pack, nothing built
    python3 tools/tiles/build_packs.py --out ~/cardputer-maps      # everything (resumes)
    python3 tools/tiles/build_packs.py --out ~/cardputer-maps --only europe,capital-paris
    python3 tools/tiles/build_packs.py --out ~/cardputer-maps --group 4 --jobs 3

Licences: the map data is (c) OpenStreetMap contributors, ODbL 1.0; the map style is the Protomaps basemap (BSD-3),
its fonts Noto (OFL). Each pack carries this attribution (tiles/packs/<id>.txt and ATTRIBUTION.txt in the output).
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import sys
import time
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
CATALOG = os.path.join(HERE, "packs", "catalog.json")
RENDERER = os.path.join(HERE, "renderer")
IMAGE = "cardputer-tiles:1"
BUILDS = "https://build-metadata.protomaps.dev/builds.json"
PLANET = "https://build.protomaps.com/{}"
TILE_BYTES = 256 * 256 * 2
ZIP_RATIO = 0.15        # measured: 8 % (Europe, zoom 3-9) to 17 % (a city, zoom 10-15) of the raw tiles
ATTRIBUTION = ("Map data (c) OpenStreetMap contributors, ODbL 1.0 - https://www.openstreetmap.org/copyright\n"
               "Map style: Protomaps basemap (BSD-3-Clause) - https://protomaps.com, fonts Noto (SIL OFL)\n")


# ------------------------------------------------------------------ the catalog

def bbox_of(p):
    if "bbox" in p:
        return p["bbox"]                                   # south, west, north, east
    lat, lon = p["center"]
    dlat = p["radius_km"] / 111.32
    dlon = p["radius_km"] / (111.32 * math.cos(math.radians(lat)))
    return [lat - dlat, lon - dlon, lat + dlat, lon + dlon]


def view_of(p):
    if "center" in p:
        return p["center"]
    s, w, n, e = p["bbox"]
    return [(s + n) / 2, (w + e) / 2]


def tile_xy(lat, lon, z):
    lat = max(min(lat, 85.0511), -85.0511)
    n = 2 ** z
    x = (lon + 180) / 360 * n
    s = math.sin(math.radians(lat))
    y = (0.5 - math.log((1 + s) / (1 - s)) / (4 * math.pi)) * n
    return int(x), int(y)


def tile_count(p):
    s, w, n, e = bbox_of(p)
    total = 0
    for z in range(p["zooms"][0], p["zooms"][1] + 1):
        x0, y0 = tile_xy(n, w, z)
        x1, y1 = tile_xy(s, e, z)
        total += (x1 - x0 + 1) * (y1 - y0 + 1)
    return total


def load_catalog():
    with open(CATALOG, encoding="utf-8") as f:
        cat = json.load(f)
    packs = []
    for gi, g in enumerate(cat["groups"], 1):
        for p in g["packs"]:
            packs.append(dict(p, group=gi, folder=g["folder"], folder_fr=g["folder_fr"]))
    ids = [p["id"] for p in packs]
    dup = {i for i in ids if ids.count(i) > 1}
    if dup:
        sys.exit(f"catalog: duplicate ids {sorted(dup)}")
    return packs


def human(n):
    return f"{n / 1e9:.2f} GB" if n >= 1e9 else f"{n / 1e6:.0f} MB"


def estimate(packs):
    total_raw = 0
    print(f"{'pack':34s} {'zooms':>6s} {'tiles':>8s} {'on SD':>9s} {'zip ~':>9s}")
    group = None
    for p in packs:
        if p["group"] != group:
            group = p["group"]
            print(f"-- {p['folder']}")
        n = tile_count(p)
        raw = n * TILE_BYTES
        total_raw += raw
        print(f"{p['id']:34s} {p['zooms'][0]:>2d}-{p['zooms'][1]:<3d} {n:8d} {human(raw):>9s} {human(raw * ZIP_RATIO):>9s}")
    print(f"{len(packs)} packs: {human(total_raw)} on SD cards, about {human(total_raw * ZIP_RATIO)} zipped")


# ------------------------------------------------------------------ building

def run(cmd, log):
    with open(log, "a") as f:
        f.write("$ " + " ".join(cmd) + "\n")
        f.flush()
        r = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        raise RuntimeError(f"{cmd[0]} failed ({r.returncode}), see {log}")


def docker(work, args):
    user = ["-u", f"{os.getuid()}:{os.getgid()}"] if hasattr(os, "getuid") else []
    return ["docker", "run", "--rm", *user, "-v", f"{work}:/w", IMAGE, *args]


def latest_build():
    req = urllib.request.Request(BUILDS, headers={"User-Agent": "cardputer-map-packs"})
    with urllib.request.urlopen(req, timeout=60) as r:
        builds = json.load(r)
    return builds[-1]["key"]


def zip_pack(src_tiles, dest_zip, pack_txt):
    tmp = dest_zip + ".part"
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr("ATTRIBUTION.txt", ATTRIBUTION)
        for root, dirs, files in os.walk(src_tiles):
            dirs.sort()
            for name in sorted(files):
                full = os.path.join(root, name)
                z.write(full, os.path.join("tiles", os.path.relpath(full, src_tiles)))
        z.writestr(f"tiles/packs/{os.path.basename(pack_txt)}", open(pack_txt, encoding="utf-8").read())
    os.replace(tmp, dest_zip)


def build_one(p, out, work_root, build, lang):
    folder = os.path.join(out, p["folder"])
    dest = os.path.join(folder, p["id"] + ".zip")
    if os.path.exists(dest):
        return p["id"], "already there", 0
    work = os.path.join(work_root, p["id"])
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    log = os.path.join(work_root, p["id"] + ".log")
    t0 = time.time()
    s, w, n, e = bbox_of(p)
    zmin, zmax = p["zooms"]
    # The style draws our 256 px zoom z from the vector data of zoom z - 1 (it is made for 512 px tiles)
    vector_max = max(0, min(15, zmax - 1))
    run(docker(work, ["pmtiles", "extract", PLANET.format(build), "/w/area.pmtiles",
                      f"--bbox={w},{s},{e},{n}", f"--maxzoom={vector_max}"]), log)
    run(docker(work, ["sh", "-c", f"LANG_LABELS={lang} xvfb-run -a node render.mjs /w/area.pmtiles "
                                  f"{s} {w} {n} {e} {zmin} {zmax} /w/tiles"]), log)
    lat, lon = view_of(p)
    pack_txt = os.path.join(work, p["id"] + ".txt")
    with open(pack_txt, "w", encoding="utf-8") as f:
        f.write(f"{lat:.6f} {lon:.6f} {zmin} {zmax}\n{p['en']} / {p['fr']}\n"
                f"OpenStreetMap build {build.split('.')[0]}\n{ATTRIBUTION}")
    os.makedirs(folder, exist_ok=True)
    zip_pack(os.path.join(work, "tiles"), dest, pack_txt)
    raw = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(os.path.join(work, "tiles")) for f in fs)
    shutil.rmtree(work, ignore_errors=True)
    os.remove(log)
    return p["id"], f"{human(raw)} -> {human(os.path.getsize(dest))} in {time.time() - t0:.0f} s", raw


def write_readme(out, packs, build):
    lines = ["Cardputer Mesh - offline map packs / cartes hors ligne", "",
             "Install: unzip one or more packs to the root of the microSD card (FAT32): they all go into the",
             "same 'tiles' folder (replace files if asked). Needs a firmware with the map (standalone_map or dual) that",
             "reads several packs (December 2026 or later); an older one only reads the last pack unzipped.",
             "Installer : dézipper un ou plusieurs packs à la racine de la carte microSD (FAT32) : ils vont tous dans",
             "le même dossier 'tiles' (remplacer si demandé). Il faut un firmware avec la carte (standalone_map ou dual)",
             "qui lit plusieurs packs (décembre 2026 ou après) ; un plus ancien ne lit que le dernier pack dézippé.",
             "", f"OpenStreetMap data of {build.split('.')[0]}.", "", ATTRIBUTION, "Packs:"]
    for p in packs:
        z = os.path.join(out, p["folder"], p["id"] + ".zip")
        size = human(os.path.getsize(z)) if os.path.exists(z) else "(not built)"
        lines.append(f"  {p['folder']}/{p['id']}.zip  zoom {p['zooms'][0]}-{p['zooms'][1]}  {size}  "
                     f"{p['en']} / {p['fr']}  - on the SD card {human(tile_count(p) * TILE_BYTES)}")
    with open(os.path.join(out, "README.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(out, "ATTRIBUTION.txt"), "w", encoding="utf-8") as f:
        f.write(ATTRIBUTION)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", help="output folder: one sub-folder per group, one zip per pack")
    ap.add_argument("--estimate", action="store_true", help="print the size of every pack, build nothing")
    ap.add_argument("--only", help="comma-separated pack ids")
    ap.add_argument("--group", type=int, help="only this group of the catalog (1, 2, ...)")
    ap.add_argument("--jobs", type=int, default=2, help="packs built at the same time (default 2)")
    ap.add_argument("--build", help="Protomaps build, e.g. 20261210.pmtiles (default: the latest)")
    ap.add_argument("--lang", default="en", help="language of names not written in Latin letters (default en)")
    ap.add_argument("--rebuild-image", action="store_true", help="rebuild the Docker image first")
    a = ap.parse_args()

    packs = load_catalog()
    if a.only:
        wanted = set(a.only.split(","))
        unknown = wanted - {p["id"] for p in packs}
        if unknown:
            sys.exit(f"unknown pack(s): {', '.join(sorted(unknown))} (see --estimate)")
        packs = [p for p in packs if p["id"] in wanted]
    if a.group:
        packs = [p for p in packs if p["group"] == a.group]
    if a.estimate or not a.out:
        estimate(packs)
        if not a.out:
            print("\nadd --out <folder> to build them")
        return

    if shutil.which("docker") is None:
        sys.exit("Docker is needed: https://docs.docker.com/get-docker/")
    have = subprocess.run(["docker", "image", "inspect", IMAGE], capture_output=True).returncode == 0
    if a.rebuild_image or not have:
        print(f"building the Docker image {IMAGE} (once, a few minutes)...")
        subprocess.run(["docker", "build", "-t", IMAGE, RENDERER], check=True)
    build = a.build or latest_build()
    out = os.path.abspath(os.path.expanduser(a.out))
    work_root = os.path.join(out, ".work")
    os.makedirs(work_root, exist_ok=True)
    print(f"OpenStreetMap build {build}, {len(packs)} pack(s), {a.jobs} at a time -> {out}")
    failed = []
    with ThreadPoolExecutor(max_workers=max(1, a.jobs)) as pool:
        futures = {pool.submit(build_one, p, out, work_root, build, a.lang): p for p in packs}
        for i, fut in enumerate(futures, 1):
            p = futures[fut]
            try:
                pid, msg, _ = fut.result()
                print(f"[{i}/{len(packs)}] {pid}: {msg}", flush=True)
            except Exception as ex:   # one pack failing does not stop the others; run again to retry it
                failed.append(p["id"])
                print(f"[{i}/{len(packs)}] {p['id']}: FAILED - {ex}", flush=True)
    write_readme(out, load_catalog(), build)
    if not os.listdir(work_root):
        os.rmdir(work_root)
    if failed:
        sys.exit(f"{len(failed)} pack(s) failed: {','.join(failed)} - run the same command again to retry them")
    print(f"done: {out} (README.txt lists the packs)")


if __name__ == "__main__":
    main()
