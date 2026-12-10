#pragma once
// Reactions to messages (MESSAGING-16): a reply that is only "+1", "<3", "ok" or "lol", optionally followed by
// "@[name]" (whose message it answers on a channel). Plain text for the phone app; this firmware draws it as a chip
// under the message it answers instead of a bubble of its own.
#include <stddef.h>

class Reactions {
public:
  static constexpr int KINDS = 4;
  static const char* const TEXT[KINDS];     // "+1", "<3", "ok", "lol"

  // The kind (0..KINDS-1) of a reaction message, -1 if it is not one; `target` gets the @[name] (empty without)
  static int parse(const char* text, char* target, size_t n);
  // "+1 @[Alice]" (channel) or "+1" (direct: target empty)
  static void format(int kind, const char* target, char* out, size_t n);
};
