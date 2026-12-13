#pragma once
// The links the MeshCore phone app scans as QR codes (MESSAGING-1 / -2, batch B3), format of docs.meshcore.io/qr_codes:
//   meshcore://contact/add?name=<url-encoded>&public_key=<64 hex>&type=<1 companion, 2 repeater, 3 room, 4 sensor>
//   meshcore://channel/add?name=<url-encoded>&secret=<32 hex>
// Portable: building them, and reading them back (the tests, and a link typed or scanned later).
#include <stddef.h>
#include <stdint.h>

namespace sharelink {

// Unreserved characters kept, space as '+', everything else (UTF-8 bytes included) as %XX.
// Returns the length written, or -1 when it does not fit (out is then "").
int urlEncode(const char* in, char* out, size_t cap);
// The reverse ('+' is a space); invalid escapes are kept as they are. Returns the length written.
size_t urlDecode(const char* in, size_t len, char* out, size_t cap);

bool contactUri(const char* name, const uint8_t* publicKey32, uint8_t type, char* out, size_t cap);
bool channelUri(const char* name, const uint8_t* secret16, char* out, size_t cap);

struct Parsed {
  enum Kind : uint8_t { NONE, CONTACT, CHANNEL } kind = NONE;
  char name[32] = {};
  uint8_t key[32] = {};     // contact: public key; channel: secret in the first 16 bytes
  uint8_t type = 0;         // contact type
};
bool parse(const char* uri, Parsed& out);

// "8b3387e9 c5cdea6a" ... : a key in groups of 8 hex digits, `groups` per line joined by '\n'
void hexGroups(const uint8_t* key, int bytes, int groupsPerLine, char* out, size_t cap);

}  // namespace sharelink
