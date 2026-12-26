#include "ChannelMessage.h"
#include "../MessageStore.h"
#include <string.h>

namespace channelmsg {
void split(const char* text, char* sender, size_t senderCap, char* body, size_t bodyCap) {
  if (sender && senderCap) sender[0] = 0;
  if (body && bodyCap) body[0] = 0;
  if (!text) return;
  const char* sep = strstr(text, ": ");
  if (!sep) {
    if (body && bodyCap) utf8Copy(body, bodyCap, text);
    return;
  }
  if (sender && senderCap) utf8CopyN(sender, senderCap, text, (size_t)(sep - text));
  if (body && bodyCap) utf8Copy(body, bodyCap, sep + 2);
}
}  // namespace channelmsg
