#pragma once
#include "../App.h"
#include "../Widgets.h"

// A contact or a channel as a QR code the MeshCore phone app scans (MESSAGING-1 / -2, batch B3), with the key in text
// beside it for typing by hand. The link format is in core/drivers/ShareLink.
class ShareScreen;
ShareScreen& shareScreen();   // the one instance, opened from Contacts and Messages

class ShareScreen : public Screen {
public:
  // false when the link cannot be made (the screen is then not worth opening)
  bool showContact(const char* name, const uint8_t* publicKey32, uint8_t type, bool mine);
  bool showChannel(const char* name, const uint8_t* secret16);

  const char* title() const override { return tr("Share", "Partager"); }
  const char* help() const override { return tr("Scan it with the MeshCore app", "À scanner avec l'appli MeshCore"); }
  void draw(App& app, lgfx::LovyanGFX& g) override;

  const char* uri() const { return _uri; }   // for the tests
  int qrVersion() const { return _version; }

private:
  bool encode();
  char _uri[260] = {};
  char _name[32] = {};
  char _keyText[48] = {};
  bool _channel = false, _mine = false, _public = false;
  uint8_t _modules[600] = {};   // QR module bits (version 11 at most: 466 bytes)
  int _version = 0, _size = 0;
};
