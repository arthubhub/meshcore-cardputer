// Renders raster tiles for the Cardputer from a vector .pmtiles extract (OpenStreetMap data, Protomaps basemap).
//   node render.mjs <in.pmtiles> <south> <west> <north> <east> <zmin> <zmax> <out_dir> [assets_dir]
// Writes <out_dir>/<z>/<x>/<y>.bin: 256x256 RGB565 big endian, 131072 bytes, what the Cardputer reads.
// Run inside the Docker image of this folder (tools/tiles/build_packs.py does it): it needs OpenGL and the fonts.
// LANG_LABELS (default en): the language of names not written in the Latin alphabet; Latin names stay local.
import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";
import mbgl from "@maplibre/maplibre-gl-native";
import { PMTiles } from "pmtiles";
import { layers, namedFlavor } from "@protomaps/basemaps";

const [pm, s, w, n, e, zmin, zmax, out, assetsArg] = process.argv.slice(2);
const ASSETS = assetsArg || "/assets";   // fonts and sprites of the Protomaps basemap, in the image
const META = 4;          // a block of 4 x 4 tiles per render: labels are not cut at every tile border
const MARGIN = 96;       // extra pixels around the block, cropped away


// The "light" flavor of Protomaps with more contrast: a 240x135 screen, often read outdoors
function cardputerFlavor() {
  return {
    ...namedFlavor("light"),
    background: "#f2efe9", earth: "#f2efe9", water: "#7fb5e3", buildings: "#e4ddd2", pedestrian: "#ece6da",
    park_a: "#c8e6c0", park_b: "#a6d79a", wood_a: "#c8e2bf", wood_b: "#9ccf8e", scrub_a: "#d2e4c8", scrub_b: "#b6d8a6",
    industrial: "#e3dcd6", hospital: "#f0d8d6", school: "#f0e6c8", aerodrome: "#dcdce4", runway: "#c0c0c8",
    other: "#ffffff", minor_service: "#ffffff", minor_a: "#ffffff", minor_b: "#ffffff",
    minor_casing: "#9c9488", minor_service_casing: "#b0a99e", link: "#ffd98a", link_casing: "#c08a2e",
    major: "#ffe38a", major_casing_early: "#c09a3e", major_casing_late: "#c09a3e",
    highway: "#f7a24f", highway_casing_early: "#b4642a", highway_casing_late: "#b4642a",
    bridges_minor: "#ffffff", bridges_major: "#ffe38a", bridges_highway: "#f7a24f", bridges_link: "#ffd98a",
    bridges_minor_casing: "#8c8478", bridges_major_casing: "#9a7a2e", bridges_highway_casing: "#8a4a1e",
    bridges_link_casing: "#9a7a2e", bridges_other_casing: "#8c8478",
    railway: "#6e6e6e", boundaries: "#9a6fb0",
    roads_label_minor: "#3a3a3a", roads_label_major: "#2a2a2a", roads_label_minor_halo: "#ffffff",
    roads_label_major_halo: "#ffffff", city_label: "#141414", city_label_halo: "#ffffff",
    subplace_label: "#454545", subplace_label_halo: "#ffffff", state_label: "#6a6a6a", state_label_halo: "#ffffff",
    country_label: "#4a4a4a", ocean_label: "#3f6fb3", address_label: "#5a5a5a",
  };
}

// The style is made for 512 px tiles: at our 256 px zoom z it draws what it would draw at its zoom z - 1 (thinner roads,
// smaller text, fewer names). Every zoom it depends on is moved one level down, so each tile looks like its own zoom.
const SHIFT = 1;
function shiftZoom(v) {
  if (Array.isArray(v)) {
    const isZoom = (x) => Array.isArray(x) && x.length === 1 && x[0] === "zoom";
    if ((v[0] === "interpolate" || v[0] === "interpolate-hcl" || v[0] === "interpolate-lab") && isZoom(v[2])) {
      return v.map((x, i) => (i >= 3 && (i - 3) % 2 === 0 ? x - SHIFT : shiftZoom(x)));
    }
    if (v[0] === "step" && isZoom(v[1])) {
      return v.map((x, i) => (i >= 3 && (i - 3) % 2 === 0 ? x - SHIFT : shiftZoom(x)));
    }
    if (["<", "<=", ">", ">=", "==", "!="].includes(v[0]) && isZoom(v[1]) && typeof v[2] === "number") {
      return [v[0], v[1], v[2] - SHIFT];
    }
    return v.map(shiftZoom);
  }
  if (v && typeof v === "object") {
    if (Array.isArray(v.stops) && v.stops.every((st) => Array.isArray(st) && typeof st[0] === "number")) {
      return { ...v, stops: v.stops.map(([z, val]) => [z - SHIFT, val]) };
    }
    const out = {};
    for (const [k, x] of Object.entries(v)) out[k] = shiftZoom(x);
    return out;
  }
  return v;
}

function cardputerLayers() {
  const all = layers("protomaps", cardputerFlavor(), { lang: process.env.LANG_LABELS || "en" }).map((l) => {
    const s = shiftZoom(l);
    if (typeof s.minzoom === "number") s.minzoom = Math.max(0, s.minzoom - SHIFT);
    if (typeof s.maxzoom === "number") s.maxzoom = s.maxzoom - SHIFT;
    return s;
  });
  // The town's name over its centre hides the street names once in the streets (from our zoom 14)
  for (const l of all) if (l.id === "places_locality") l.maxzoom = 13;
  return all;
}

class FileSource {
  constructor(p) { this.fd = fs.openSync(p, "r"); this.key = p; }
  getKey() { return this.key; }
  async getBytes(offset, length) {
    const buf = Buffer.alloc(length);
    fs.readSync(this.fd, buf, 0, length, offset);
    return { data: buf.buffer.slice(buf.byteOffset, buf.byteOffset + length) };
  }
}
const archive = new PMTiles(new FileSource(pm));
const header = await archive.getHeader();

const style = {
  version: 8,
  glyphs: "file://" + ASSETS + "/fonts/{fontstack}/{range}.pbf",
  sprite: "file://" + ASSETS + "/sprites/v4/light",
  sources: { protomaps: { type: "vector", tiles: ["pmtiles://t/{z}/{x}/{y}"], maxzoom: header.maxZoom,
                          attribution: "© OpenStreetMap contributors, Protomaps" } },
  layers: cardputerLayers(),
};

function request(req, cb) {
  const url = req.url;
  if (url.startsWith("pmtiles://")) {
    const [z, x, y] = url.split("/").slice(-3).map(Number);
    archive.getZxy(z, x, y).then((t) => {
      if (!t) return cb();                    // no data here (sea, outside the extract)
      let data = Buffer.from(t.data);
      if (data[0] === 0x1f && data[1] === 0x8b) data = zlib.gunzipSync(data);
      cb(null, { data });
    }).catch((err) => cb(err));
    return;
  }
  if (url.startsWith("file://")) {
    const p = decodeURIComponent(url.slice(7));
    fs.readFile(p, (err, data) => (err ? cb() : cb(null, { data })));   // a missing glyph range is not an error
    return;
  }
  cb(new Error("unexpected url " + url));
}

const map = new mbgl.Map({ request, ratio: 1 });
map.load(style);

function lon2x(lon, z) { return ((lon + 180) / 360) * 2 ** z; }
function lat2y(lat, z) {
  const r = (Math.min(Math.max(lat, -85.0511), 85.0511) * Math.PI) / 180;
  return ((1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2) * 2 ** z;
}
function x2lon(x, z) { return (x / 2 ** z) * 360 - 180; }
function y2lat(y, z) { const k = Math.PI - (2 * Math.PI * y) / 2 ** z; return (180 / Math.PI) * Math.atan(Math.sinh(k)); }

function render(opts) {
  return new Promise((ok, ko) => map.render(opts, (err, px) => (err ? ko(err) : ok(px))));
}

function toRgb565(rgba, stride, ox, oy) {
  const outBuf = Buffer.alloc(256 * 256 * 2);
  let j = 0;
  for (let r = 0; r < 256; r++) {
    let i = ((oy + r) * stride + ox) * 4;
    for (let c = 0; c < 256; c++, i += 4) {
      // premultiplied RGBA over white (the style paints every pixel; this only matters at the very edge)
      const a = rgba[i + 3] / 255;
      const R = rgba[i] + 255 * (1 - a), G = rgba[i + 1] + 255 * (1 - a), B = rgba[i + 2] + 255 * (1 - a);
      const v = ((R & 0xf8) << 8) | ((G & 0xfc) << 3) | (B >> 3);
      outBuf[j++] = v >> 8;
      outBuf[j++] = v & 0xff;
    }
  }
  return outBuf;
}

let written = 0;
const t0 = Date.now();
for (let z = Number(zmin); z <= Number(zmax); z++) {
  const x0 = Math.floor(lon2x(Number(w), z)), x1 = Math.floor(lon2x(Number(e), z));
  const y0 = Math.floor(lat2y(Number(n), z)), y1 = Math.floor(lat2y(Number(s), z));
  for (let bx = x0; bx <= x1; bx += META) {
    for (let by = y0; by <= y1; by += META) {
      const nx = Math.min(META, x1 - bx + 1), ny = Math.min(META, y1 - by + 1);
      const width = nx * 256 + 2 * MARGIN, height = ny * 256 + 2 * MARGIN;
      // centre of the block, in tile coordinates
      const cx = bx + nx / 2, cy = by + ny / 2;
      const px = await render({ zoom: z - 1, center: [x2lon(cx, z), y2lat(cy, z)], width, height, bearing: 0, pitch: 0 });
      for (let i = 0; i < nx; i++) {
        for (let k = 0; k < ny; k++) {
          const dir = path.join(out, String(z), String(bx + i));
          fs.mkdirSync(dir, { recursive: true });
          fs.writeFileSync(path.join(dir, `${by + k}.bin`), toRgb565(px, width, MARGIN + i * 256, MARGIN + k * 256));
          written++;
        }
      }
    }
  }
  console.log(`z${z}: ${written} tiles so far, ${((Date.now() - t0) / 1000).toFixed(1)} s`);
}
map.release();
console.log(`done: ${written} tiles in ${((Date.now() - t0) / 1000).toFixed(1)} s`);
