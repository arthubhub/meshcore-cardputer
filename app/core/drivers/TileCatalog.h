#pragma once
// What the map packs on the SD card offer (map packs ready to download: one folder per zoom level in /tiles, any number
// of packs unzipped into it). The zoom levels come from the folders present, not from one info file that every pack
// would overwrite; the first view comes from /tiles/info.txt if there is one (made by tools/tiles/make_tiles.py),
// else from the first pack description (/tiles/packs/<name>.txt). Portable, unit-tested: the firmware and the
// simulator only list the folders and read the files.
//   info.txt and packs/<name>.txt:  "<lat> <lon> <zmin> <zmax>" on the first line, the pack's name on the second
#include <stddef.h>

class TileCatalog {
public:
  void reset() { *this = TileCatalog(); }
  // A name found in /tiles: a zoom folder ("12") counts, anything else is ignored
  void addEntry(const char* name);
  // The content of info.txt (preferred) or of a pack description
  void addDescription(const char* text, bool isInfo);

  bool hasLevels() const { return _zmin <= _zmax; }
  int zmin() const { return _zmin; }
  int zmax() const { return _zmax; }
  bool hasView() const { return _viewFrom != NONE; }
  double lat() const { return _lat; }
  double lon() const { return _lon; }
  int packs() const { return _packs; }

private:
  enum From { NONE, PACK, INFO };
  int _zmin = 99, _zmax = -1;
  From _viewFrom = NONE;
  double _lat = 0, _lon = 0;
  int _packs = 0;
};
