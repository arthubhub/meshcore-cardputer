#pragma once
// Shorten a long message (MESSAGING-19): common English and French words replaced by their usual SMS forms, word by
// word, keeping case of the first letter, punctuation, "@[name]" mentions and "geo:" positions untouched. Fewer
// bytes = less airtime, and a message over the limit may fit again.
#include <stddef.h>

class Abbreviator {
public:
  // Rewrites `text` in place (it only gets shorter). Returns the bytes saved.
  static int shorten(char* text);
};
