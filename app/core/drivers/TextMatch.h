#pragma once
// Text search that ignores case and accents (MESSAGING-14, batch B4): "seb" finds "Sébastien", "ETE" finds "été".
// Latin letters with accents (U+00C0..U+017F) fold to their base letter, ASCII and the basic Cyrillic block
// (U+0400..U+04FF) fold to lower case; anything else (other scripts, emoji) is kept as it is, so it still
// matches itself. Portable.
#include <stddef.h>

namespace textmatch {

// The folded form of UTF-8 `in`, cut between characters to fit `cap`. Returns its length.
size_t fold(const char* in, char* out, size_t cap);

// `needle` anywhere in `haystack`, both folded. An empty needle matches everything.
bool contains(const char* haystack, const char* needle);

// Removes the last UTF-8 character of `s` (Backspace in a search box)
void dropLastChar(char* s);

}  // namespace textmatch
