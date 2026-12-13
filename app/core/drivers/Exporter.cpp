#include "Exporter.h"
#include "TextMatch.h"
#include <stdio.h>
#include <string.h>

namespace exporter {

const char* const CONTACTS_HEADER = "name,type,public_key,favourite,hops,last_heard_utc,latitude,longitude\r\n";

size_t csvField(const char* in, char* out, size_t n) {
  if (!out || !n) return 0;
  const char* s = in ? in : "";
  const size_t len = strlen(s);
  const bool quote = strpbrk(s, ",\"\r\n") || (len && (s[0] == ' ' || s[len - 1] == ' '));
  size_t k = 0;
  auto put = [&](char c) {
    if (k + 1 < n) out[k++] = c;
  };
  if (quote) put('"');
  for (const char* p = s; *p; p++) {
    const size_t need = (*p == '"' ? 2 : 1) + (quote ? 1 : 0);   // room for the closing quote
    if (k + need >= n) {
      while (k > (size_t)(quote ? 1 : 0) && ((unsigned char)out[k - 1] & 0xC0) == 0x80) k--;   // whole characters only
      if (k > (size_t)(quote ? 1 : 0) && ((unsigned char)out[k - 1] & 0xC0) == 0xC0) k--;
      break;
    }
    if (*p == '"') put('"');
    put(*p);
  }
  if (quote) put('"');
  out[k] = 0;
  return k;
}

void fileName(const char* name, const char* suffix, char* out, size_t n) {
  if (!out || !n) return;
  char folded[64];
  textmatch::fold(name ? name : "", folded, sizeof(folded));
  size_t k = 0;
  for (const char* p = folded; *p && k < 24 && k + 1 < n; p++) {
    const char c = *p;
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if ((unsigned char)c >= 0x80) {   // what folding kept (emoji, other scripts): one '_' for the whole character
      while ((((unsigned char)p[1]) & 0xC0) == 0x80) p++;
      if (!k || out[k - 1] == '_') continue;   // never a leading or doubled '_'
      out[k++] = '_';
    } else {
      if (!ok && (!k || out[k - 1] == '_')) continue;
      out[k++] = ok ? c : '_';
    }
  }
  while (k && out[k - 1] == '_') k--;
  if (!k && k + 1 < n) out[k++] = 'x';
  out[k] = 0;
  if (suffix && *suffix) {
    const size_t used = strlen(out);
    snprintf(out + used, n - used, "_%s", suffix);
  }
}

size_t messageLine(uint32_t unix, int utcOffsetMin, bool outgoing, const char* who, const char* text, const char* state,
                   char* out, size_t n) {
  const uint32_t t = unix + (uint32_t)(utcOffsetMin * 60);
  // Civil date (Howard Hinnant)
  const int64_t z = (int64_t)(t / 86400) + 719468, era = z / 146097;
  const unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  const unsigned d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
  const int y = (int)((int64_t)yoe + era * 400 + (m <= 2));
  const int k = snprintf(out, n, "%04d-%02u-%02u %02u:%02u  %s %s: %s%s%s%s\r\n", y, m, d, (unsigned)(t % 86400 / 3600),
                         (unsigned)(t % 3600 / 60), outgoing ? ">" : "<", who && *who ? who : "?", text ? text : "",
                         state && *state ? "  [" : "", state && *state ? state : "", state && *state ? "]" : "");
  if (k < 0) return 0;
  return (size_t)k < n ? (size_t)k : n - 1;
}

}  // namespace exporter
