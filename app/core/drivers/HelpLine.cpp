#include "HelpLine.h"
#include <stdio.h>
#include <string.h>

namespace {
void trimInto(char* out, size_t n, const char* from, size_t len) {
  while (len && *from == ' ') { from++; len--; }
  while (len && from[len - 1] == ' ') len--;
  if (len >= n) len = n - 1;
  memcpy(out, from, len);
  out[len] = 0;
}
// One "key:action" or "key action" item
bool item(const char* s, size_t len, HelpItem& out) {
  while (len && *s == ' ') { s++; len--; }
  if (!len) return false;
  // The key ends at the first ':' after its first character (":" alone, or "Fn+`:back"), else at the first space
  size_t cut = 0;
  for (size_t i = 1; i < len; i++) {
    if (s[i] == ':') { cut = i; break; }
  }
  size_t rest;
  if (cut) {
    rest = cut + 1;
  } else {
    cut = 0;
    while (cut < len && s[cut] != ' ') cut++;
    rest = cut;
  }
  trimInto(out.key, sizeof(out.key), s, cut);
  trimInto(out.action, sizeof(out.action), s + rest, len > rest ? len - rest : 0);
  return out.key[0] != 0;
}
}  // namespace

int HelpLine::split(const char* help, HelpItem* out, int max) {
  if (!help) return 0;
  int n = 0;
  if (strstr(help, "  ")) {                    // items apart by two spaces
    const char* p = help;
    while (*p && n < max) {
      const char* end = strstr(p, "  ");
      const size_t len = end ? (size_t)(end - p) : strlen(p);
      if (item(p, len, out[n])) n++;
      if (!end) break;
      p = end;
      while (*p == ' ') p++;
    }
    return n;
  }
  // "key:action" tokens; a token without ':' belongs to the action before it
  const char* p = help;
  while (*p && n < max) {
    while (*p == ' ') p++;
    const char* start = p;
    const char* colon = nullptr;
    while (*p && *p != ' ') {
      if (*p == ':' && p > start && !colon) colon = p;
      p++;
    }
    const size_t len = (size_t)(p - start);
    if (!len) break;
    if (len == 1 && *start == ':') continue;   // French spacing, "Entrée : ouvrir"
    if (colon || n == 0) {
      if (item(start, len, out[n])) n++;
    } else {
      const size_t used = strlen(out[n - 1].action);
      snprintf(out[n - 1].action + used, sizeof(out[n - 1].action) - used, used ? " %.*s" : "%.*s", (int)len, start);
    }
  }
  return n;
}
