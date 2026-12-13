#pragma once
// Reads one tile from the SD card row by row, at the scale the view needs, into a sink (MAP-6). No tile is ever held in
// RAM: the two line buffers below are all it uses. Reading goes through TileSource, so compressed tiles (MAP-4) only
// change the source.
#include "../Services.h"
#include "TileGrid.h"

class RowSink {
public:
  virtual ~RowSink() {}
  // `w` big-endian RGB565 pixels, as stored in the tiles. Offsets are relative to the screen.
  virtual void row(int x, int y, int w, const uint16_t* pixels) = 0;
};

class TileRasterizer {
public:
  // False if the tile is missing or a read failed. Rows sent before a failure stay sent: the caller paints over them.
  bool draw(TileSource& source, const TileBlit& blit, RowSink& sink);
  // Like draw(), but a missing tile is replaced by the matching part of a less detailed one, enlarged (up to
  // MAX_FALLBACK levels): map packs of different detail share the card, a country at zoom 9 under a city at zoom 15.
  // `levelsUp` (if given) says how many levels were needed (0: the tile itself).
  static constexpr int MAX_FALLBACK = 2;   // x4 at most: an x8 or x16 enlargement is only blocks of colour
  bool drawWithFallback(TileSource& source, const TileBlit& blit, RowSink& sink, int* levelsUp = nullptr);

private:
  bool readRow(TileSource& source, const TileBlit& b, int sourceRow);
  uint16_t _source[TileGrid::TILE_SIZE];   // one row of the tile
  uint16_t _line[TileGrid::TILE_SIZE];     // the same row at the scale of the screen
};
