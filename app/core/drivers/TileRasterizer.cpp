#include "TileRasterizer.h"

// Tile pixel shown at position `local` of the scaled tile
static int sourcePos(int local, int shift) { return shift >= 0 ? local >> shift : local << -shift; }

bool TileRasterizer::readRow(TileSource& source, const TileBlit& b, int sourceRow) {
  const int first = sourcePos(b.localX, b.shift);
  const int last = sourcePos(b.localX + b.w - 1, b.shift);
  if (!source.readRow(sourceRow, first, last - first + 1, _source)) return false;
  for (int i = 0; i < b.w; i++) _line[i] = _source[sourcePos(b.localX + i, b.shift) - first];
  return true;
}

bool TileRasterizer::drawWithFallback(TileSource& source, const TileBlit& blit, RowSink& sink, int* levelsUp) {
  TileBlit b = blit;
  for (int up = 0; up <= MAX_FALLBACK; up++) {
    if (draw(source, b, sink)) {
      if (levelsUp) *levelsUp = up;
      return true;
    }
    if (!b.hasData || b.z == 0) break;
    // The parent tile covers twice the area: this tile is the quarter at ((x & 1), (y & 1)) of it, drawn twice larger
    const int cell = b.shift >= 0 ? TileGrid::TILE_SIZE << b.shift : TileGrid::TILE_SIZE >> -b.shift;
    b.localX += (b.x & 1) * cell;
    b.localY += (b.y & 1) * cell;
    b.x >>= 1;
    b.y >>= 1;
    b.z -= 1;
    b.shift += 1;
  }
  return false;
}

bool TileRasterizer::draw(TileSource& source, const TileBlit& b, RowSink& sink) {
  if (!b.hasData || !source.beginTile(b.z, b.x, b.y)) return false;
  bool ok = true;
  int loaded = -1;   // an enlarged row repeats: it is read once
  for (int i = 0; i < b.h && ok; i++) {
    const int row = sourcePos(b.localY + i, b.shift);
    if (row != loaded) {
      ok = readRow(source, b, row);
      loaded = row;
    }
    if (ok) sink.row(b.screenX, b.screenY + i, b.w, _line);
  }
  source.endTile();
  return ok;
}
