#include "ShareScreen.h"
#include "../drivers/ShareLink.h"
#include <lgfx/utility/lgfx_qrcode.h>
#include <stdio.h>
#include <string.h>

using namespace theme;

namespace {
constexpr int QUIET = 2;                                  // light modules around the code (phones read it with 2)
constexpr int MAX_IN_CONTENT = CONTENT_H / 2 - 2 * QUIET;   // 2 px per module inside the content area
constexpr int MAX_FULL = SCREEN_H / 2 - 2 * QUIET;          // ... or over the whole height
}  // namespace

ShareScreen& shareScreen() {
  static ShareScreen s;
  return s;
}

bool ShareScreen::encode() {
  _version = 0;
  // Medium error correction when it still fits at 2 px per module, else low; a longer link takes the whole height
  for (uint8_t ecc : {(uint8_t)ECC_MEDIUM, (uint8_t)ECC_LOW}) {
    for (uint8_t v = 1; v <= 11; v++) {
      QRCode qr;
      if (lgfx_qrcode_getBufferSize(v) > sizeof(_modules)) break;
      if (lgfx_qrcode_initText(&qr, _modules, v, ecc, _uri) != 0) continue;
      if (qr.size > (ecc == ECC_MEDIUM ? MAX_IN_CONTENT : MAX_FULL)) break;
      _version = v;
      _size = qr.size;
      return true;
    }
  }
  return false;
}

bool ShareScreen::showContact(const char* name, const uint8_t* key, uint8_t type, bool mine) {
  _channel = false;
  _mine = mine;
  _public = false;
  utf8Copy(_name, sizeof(_name), name ? name : "");
  snprintf(_keyText, sizeof(_keyText), "%02x%02x%02x%02x..", key[0], key[1], key[2], key[3]);
  return sharelink::contactUri(_name, key, type, _uri, sizeof(_uri)) && encode();
}

bool ShareScreen::showChannel(const char* name, const uint8_t* secret) {
  _channel = true;
  _mine = false;
  utf8Copy(_name, sizeof(_name), name ? name : "");
  _public = !strcmp(_name, "Public");
  sharelink::hexGroups(secret, 16, 2, _keyText, sizeof(_keyText));
  return sharelink::channelUri(_name, secret, _uri, sizeof(_uri)) && encode();
}

void ShareScreen::draw(App&, lgfx::LovyanGFX& g) {
  if (!_version) {
    g.setFont(&fontText);
    g.setTextColor(DIM);
    g.drawString(tr("Cannot make the code", "Code impossible"), 4, CONTENT_Y + 4);
    return;
  }
  QRCode qr;
  qr.version = (uint8_t)_version;
  qr.size = (uint8_t)_size;
  qr.modules = _modules;
  const int px = 2, side = (_size + 2 * QUIET) * px;
  const bool full = side > CONTENT_H;
  const int y0 = full ? (SCREEN_H - side) / 2 : CONTENT_Y + (CONTENT_H - side) / 2;
  g.fillRect(0, y0, side, side, 0xFFFF);
  for (int y = 0; y < _size; y++) {
    for (int x = 0; x < _size; x++) {
      if (lgfx_qrcode_getModule(&qr, x, y)) g.fillRect((x + QUIET) * px, y0 + (y + QUIET) * px, px, px, 0x0000);
    }
  }
  // Beside the code: what it is, and the key for typing by hand
  const int x = side + 6, w = SCREEN_W - x - 2;
  int y = CONTENT_Y + 2;
  g.setFont(&fontText);
  g.setTextDatum(lgfx::top_left);
  char line[48];
  auto text = [&](const char* s, uint16_t color) {
    TextLine tl[4];
    g.setTextColor(color);
    const int n = wrapText(g, s, w, tl, 4);
    for (int i = 0; i < n && y < CONTENT_Y + CONTENT_H - LINE_H + 2; i++, y += LINE_H) {
      char buf[64];
      const size_t len = tl[i].len < sizeof(buf) - 1 ? tl[i].len : sizeof(buf) - 1;
      memcpy(buf, s + tl[i].start, len);
      buf[len] = 0;
      g.drawString(buf, x, y);
    }
  };
  if (_channel) {
    text(_name, ACCENT);
    text(_keyText, FG);
    y += 3;
    text(_public ? tr("The channel everyone has", "Le canal de tout le monde")
                 : tr("Whoever scans it can read this channel", "Qui le scanne peut lire ce canal"),
         _public ? DIM : COLOR_WARN);
  } else {
    text(_mine ? tr("My contact", "Mon contact") : _name, ACCENT);
    if (_mine) text(_name, FG);
    snprintf(line, sizeof(line), tr("Key %s", "Clé %s"), _keyText);
    text(line, DIM);
    y += 3;
    text(tr("App: Add contact > Scan QR code", "Appli : Ajouter > Scanner un QR"), DIM);
  }
}
