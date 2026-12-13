#include "SdTiles.h"
#include <CpadvLog.h>

#if CPADV_MAP
#include <Arduino.h>
#include <SD.h>
#include "SdCard.h"
#include "../core/drivers/TileCatalog.h"
#include "../core/drivers/TileColumns.h"

namespace {
File g_tile;
TileColumns g_columns;   // columns known present / missing: no lookup of absent tiles at every redraw
uint32_t g_skipped = 0;
using BusLock = sdcard::Lock;
}  // namespace

static void readDescription(TileCatalog& cat, File f, bool isInfo) {
  char buf[96] = {};
  f.read((uint8_t*)buf, sizeof(buf) - 1);
  cat.addDescription(buf, isInfo);
}

bool SdTiles::begin() {
  g_columns.clear();      // maybe another card
  if (!sdcard::begin()) return false;
  BusLock lock;
  TileCatalog cat;
  File root = SD.open("/tiles");
  if (!root || !root.isDirectory()) {
    CPLOG_I("SD", "no /tiles folder (unzip a map pack, or copy the folder made by tools/tiles/make_tiles.py)");
    return false;
  }
  for (File e = root.openNextFile(); e; e = root.openNextFile()) {
    if (e.isDirectory()) cat.addEntry(e.name());
    e.close();
  }
  root.close();
  // Checked first: opening a missing file makes the Arduino SD layer log an error
  if (SD.exists("/tiles/info.txt")) {
    File info = SD.open("/tiles/info.txt", FILE_READ);
    if (info) {
      readDescription(cat, info, true);
      info.close();
    }
  }
  if (File packs = SD.exists("/tiles/packs") ? SD.open("/tiles/packs") : File()) {
    for (File p = packs.openNextFile(); p; p = packs.openNextFile()) {
      if (!p.isDirectory()) {
        readDescription(cat, p, false);
        CPLOG_I("SD", "map pack %s", p.name());
      }
      p.close();
    }
    packs.close();
  }
  _ok = cat.hasLevels();
  _zmin = cat.zmin();
  _zmax = cat.zmax();
  _lat = cat.lat();
  _lon = cat.lon();
  CPLOG_I("SD", "map tiles zoom %d-%d, %d pack(s), first view %s %.4f, %.4f", _zmin, _zmax, cat.packs(),
          cat.hasView() ? "at" : "(none, GPS)", _lat, _lon);
  if (!_ok) CPLOG_W("SD", "/tiles has no zoom folder (0..22): nothing to draw");
  return _ok;
}

bool SdTiles::beginTile(int z, int x, int y) {
  if (!_ok) return false;
  char path[40];
  BusLock lock;
  TileColumns::Known col = g_columns.lookup(z, x);
  if (col == TileColumns::UNKNOWN) {
    // exists() is a silent stat; open() of a missing file prints a framework error and costs as much
    snprintf(path, sizeof(path), "/tiles/%d/%d", z, x);
    col = SD.exists(path) ? TileColumns::PRESENT : TileColumns::MISSING;
    g_columns.put(z, x, col == TileColumns::PRESENT);
  }
  if (col == TileColumns::MISSING) {
    if ((++g_skipped & 0x3FF) == 1) CPLOG_D("SD", "map: tile column /tiles/%d/%d absent (%u lookups saved)", z, x, (unsigned)g_skipped);
    return false;
  }
  snprintf(path, sizeof(path), "/tiles/%d/%d/%d.bin", z, x, y);
  g_tile = SD.open(path, FILE_READ);
  return (bool)g_tile;
}

bool SdTiles::readRow(int row, int x0, int w, uint16_t* dst) {
  BusLock lock;
  if (!g_tile || !g_tile.seek((row * 256 + x0) * 2)) return false;
  return g_tile.read((uint8_t*)dst, w * 2) == (size_t)(w * 2);
}

void SdTiles::endTile() {
  BusLock lock;
  if (g_tile) g_tile.close();
}
#endif
