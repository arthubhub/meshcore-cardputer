#pragma once
// Channel messages arrive as "sender: message" in one MeshCore text buffer. Splitting it here
// keeps the UTF-8-safe truncation portable and unit-tested (CardputerMesh uses the same helper).
#include <stddef.h>

namespace channelmsg {
// Splits text at the first ": ". The sender is copied with utf8CopyN: a long name is cut on a
// code-point boundary and kept (not dropped); the whole text after the separator goes to body.
// Without a separator, sender is empty and body is the whole text.
void split(const char* text, char* sender, size_t senderCap, char* body, size_t bodyCap);
}  // namespace channelmsg
