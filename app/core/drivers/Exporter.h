#pragma once
// Exports to the SD card (CONNECTIVITY-6, batch F2): the contacts as CSV (spreadsheets, MeshMapper-like tools) and each
// conversation as plain text. Portable: the formats; App writes the files through the SD card's Storage.
#include <stddef.h>
#include <stdint.h>

namespace exporter {

// One CSV field (RFC 4180): quoted when it holds a comma, a quote, a line break or leading/trailing spaces; quotes doubled.
// Returns the length written (out always terminated); a field that does not fit is cut between UTF-8 characters.
size_t csvField(const char* in, char* out, size_t n);
// A file name from a conversation name: letters, digits, '-' and '_' kept, accents folded, the rest '_', at most 24
// characters, never empty; `suffix` (e.g. the key's start) appended to keep two "Bob" apart.
void fileName(const char* name, const char* suffix, char* out, size_t n);
// "2026-11-01 14:00  > Bob: text" (">" ours, "<" received), local time from utcOffsetMin
size_t messageLine(uint32_t unix, int utcOffsetMin, bool outgoing, const char* who, const char* text, const char* state,
                   char* out, size_t n);
extern const char* const CONTACTS_HEADER;   // the first line of contacts.csv

}  // namespace exporter
