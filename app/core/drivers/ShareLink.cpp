#include "ShareLink.h"
#include <stdio.h>
#include <string.h>

namespace sharelink {

static bool unreserved(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
         c == '.' || c == '~';
}

int urlEncode(const char* in, char* out, size_t cap) {
  static const char* HEX = "0123456789ABCDEF";
  if (!out || !cap) return -1;
  size_t k = 0;
  for (const char* p = in ? in : ""; *p; p++) {
    const uint8_t c = (uint8_t)*p;
    const size_t need = unreserved((char)c) || c == ' ' ? 1 : 3;
    if (k + need >= cap) { out[0] = 0; return -1; }
    if (c == ' ') out[k++] = '+';
    else if (need == 1) out[k++] = (char)c;
    else { out[k++] = '%'; out[k++] = HEX[c >> 4]; out[k++] = HEX[c & 15]; }
  }
  out[k] = 0;
  return (int)k;
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

size_t urlDecode(const char* in, size_t len, char* out, size_t cap) {
  if (!out || !cap) return 0;
  size_t k = 0;
  for (size_t i = 0; i < len && in[i] && k + 1 < cap; i++) {
    if (in[i] == '+') out[k++] = ' ';
    else if (in[i] == '%' && i + 2 < len && hexVal(in[i + 1]) >= 0 && hexVal(in[i + 2]) >= 0) {
      out[k++] = (char)(hexVal(in[i + 1]) * 16 + hexVal(in[i + 2]));
      i += 2;
    } else out[k++] = in[i];
  }
  out[k] = 0;
  return k;
}

static void hex(const uint8_t* b, int n, char* out) {
  for (int i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", b[i]);
}

bool contactUri(const char* name, const uint8_t* key, uint8_t type, char* out, size_t cap) {
  char enc[100], k[65];
  if (!key || !out || urlEncode(name, enc, sizeof(enc)) < 0) { if (out && cap) out[0] = 0; return false; }
  hex(key, 32, k);
  const int n = snprintf(out, cap, "meshcore://contact/add?name=%s&public_key=%s&type=%u", enc, k, (unsigned)type);
  if (n < 0 || (size_t)n >= cap) { if (cap) out[0] = 0; return false; }
  return true;
}

bool channelUri(const char* name, const uint8_t* secret, char* out, size_t cap) {
  char enc[100], s[33];
  if (!secret || !out || urlEncode(name, enc, sizeof(enc)) < 0) { if (out && cap) out[0] = 0; return false; }
  hex(secret, 16, s);
  const int n = snprintf(out, cap, "meshcore://channel/add?name=%s&secret=%s", enc, s);
  if (n < 0 || (size_t)n >= cap) { if (cap) out[0] = 0; return false; }
  return true;
}

// The value of `key=` in a query string (up to '&' or the end); false when absent
static bool param(const char* query, const char* key, const char** val, size_t* len) {
  const size_t kl = strlen(key);
  for (const char* p = query; p && *p;) {
    if (!strncmp(p, key, kl) && p[kl] == '=') {
      *val = p + kl + 1;
      const char* end = strchr(*val, '&');
      *len = end ? (size_t)(end - *val) : strlen(*val);
      return true;
    }
    p = strchr(p, '&');
    if (p) p++;
  }
  return false;
}

static bool unhex(const char* s, size_t len, uint8_t* out, size_t bytes) {
  if (len != bytes * 2) return false;
  for (size_t i = 0; i < bytes; i++) {
    const int a = hexVal(s[2 * i]), b = hexVal(s[2 * i + 1]);
    if (a < 0 || b < 0) return false;
    out[i] = (uint8_t)(a * 16 + b);
  }
  return true;
}

bool parse(const char* uri, Parsed& out) {
  out = Parsed();
  if (!uri) return false;
  const char* q;
  Parsed::Kind kind;
  if (!strncmp(uri, "meshcore://contact/add?", 23)) { kind = Parsed::CONTACT; q = uri + 23; }
  else if (!strncmp(uri, "meshcore://channel/add?", 23)) { kind = Parsed::CHANNEL; q = uri + 23; }
  else return false;
  const char* v;
  size_t len;
  if (!param(q, "name", &v, &len)) return false;
  urlDecode(v, len, out.name, sizeof(out.name));
  if (kind == Parsed::CONTACT) {
    if (!param(q, "public_key", &v, &len) || !unhex(v, len, out.key, 32)) return false;
    if (!param(q, "type", &v, &len) || len != 1 || v[0] < '1' || v[0] > '4') return false;
    out.type = (uint8_t)(v[0] - '0');
  } else {
    if (!param(q, "secret", &v, &len) || !unhex(v, len, out.key, 16)) return false;
  }
  out.kind = kind;
  return true;
}

void hexGroups(const uint8_t* key, int bytes, int perLine, char* out, size_t cap) {
  if (!out || !cap) return;
  size_t k = 0;
  out[0] = 0;
  for (int i = 0; i < bytes && k + 3 < cap; i++) {
    if (i && i % 4 == 0) out[k++] = (perLine > 0 && (i / 4) % perLine == 0) ? '\n' : ' ';
    if (k + 3 > cap) break;
    snprintf(out + k, cap - k, "%02x", key[i]);
    k += 2;
  }
  out[k < cap ? k : cap - 1] = 0;
}

}  // namespace sharelink
