#include "TextMatch.h"
#include <string.h>

namespace textmatch {

// Base letter of U+00C0..U+017F, 0: keep the character.
// Generated from Unicode decompositions (U+00C0..U+017F); letters without one (Ø, Ł, Đ, ß, Œ...) by hand
static const char LATIN[] =
    "aaaaaaaceeeeiiii"   // U+00C0
    "dnooooo\0ouuuuy\0s"   // U+00D0
    "aaaaaaaceeeeiiii"   // U+00E0
    "dnooooo\0ouuuuy\0y"   // U+00F0
    "aaaaaaccccccccdd"   // U+0100
    "ddeeeeeeeeeegggg"   // U+0110
    "gggghhhhiiiiiiii"   // U+0120
    "ii\0\0jjkkklllllll"   // U+0130
    "lllnnnnnnnnnoooo"   // U+0140
    "oooorrrrrrssssss"   // U+0150
    "ssttttttuuuuuuuu"   // U+0160
    "uuuuwwyyyzzzzzzs";  // U+0170

static int decode(const unsigned char* p, unsigned* cp) {
  if (p[0] < 0x80) { *cp = p[0]; return 1; }
  if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { *cp = ((p[0] & 0x1Fu) << 6) | (p[1] & 0x3F); return 2; }
  if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) { *cp = 0x10000; return 3; }
  if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
    *cp = 0x10000;
    return 4;
  }
  *cp = p[0];   // a stray byte: kept as it is
  return 1;
}

// Simple lower-case mapping of the basic Cyrillic block U+0400..U+04FF.
static unsigned cyrillicLower(unsigned cp) {
  if (cp <= 0x040F) return cp + 0x50;
  if (cp <= 0x042F) return cp + 0x20;
  if (cp >= 0x0460 && cp <= 0x0481) return (cp & 1) ? cp : cp + 1;
  if (cp >= 0x048A && cp <= 0x04BF) return (cp & 1) ? cp : cp + 1;
  if (cp == 0x04C0) return 0x04CF;
  if (cp >= 0x04C1 && cp <= 0x04CE) return (cp & 1) ? cp + 1 : cp;
  if (cp >= 0x04D0 && cp <= 0x04FF) return (cp & 1) ? cp : cp + 1;
  return cp;
}

size_t fold(const char* in, char* out, size_t cap) {
  if (!out || !cap) return 0;
  size_t k = 0;
  const unsigned char* p = (const unsigned char*)(in ? in : "");
  while (*p) {
    unsigned cp;
    const int n = decode(p, &cp);
    const unsigned original = cp;
    char base = 0;
    if (cp < 0x80) base = (cp >= 'A' && cp <= 'Z') ? (char)(cp + 32) : (char)cp;
    else if (cp >= 0xC0 && cp <= 0x17F && cp - 0xC0 < sizeof(LATIN) - 1) base = LATIN[cp - 0xC0];
    else if (cp >= 0x0400 && cp <= 0x04FF) cp = cyrillicLower(cp);
    if (base) {
      if (k + 1 >= cap) break;
      out[k++] = base;
    } else if (cp != original) {   // folded Cyrillic is UTF-8 too (2 bytes)
      if (k + 2 >= cap) break;
      out[k++] = (char)(0xC0 | (cp >> 6));
      out[k++] = (char)(0x80 | (cp & 0x3F));
    } else {
      if (k + (size_t)n >= cap) break;
      memcpy(out + k, p, n);
      k += n;
    }
    p += n;
  }
  out[k] = 0;
  return k;
}

bool contains(const char* haystack, const char* needle) {
  char h[96], n[64];
  fold(needle, n, sizeof(n));
  if (!n[0]) return true;
  fold(haystack, h, sizeof(h));
  return strstr(h, n) != nullptr;
}

void dropLastChar(char* s) {
  if (!s) return;
  size_t n = strlen(s);
  if (!n) return;
  n--;
  while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
  s[n] = 0;
}

}  // namespace textmatch
