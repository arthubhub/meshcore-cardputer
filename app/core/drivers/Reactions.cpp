#include "Reactions.h"
#include <stdio.h>
#include <string.h>

const char* const Reactions::TEXT[KINDS] = {"+1", "<3", "ok", "lol"};

int Reactions::parse(const char* text, char* target, size_t n) {
  if (n) target[0] = 0;
  for (int k = 0; k < KINDS; k++) {
    const size_t len = strlen(TEXT[k]);
    if (strncmp(text, TEXT[k], len) != 0) continue;
    const char* rest = text + len;
    if (!*rest) return k;
    if (rest[0] != ' ' || rest[1] != '@' || rest[2] != '[') continue;
    const char* end = strchr(rest + 3, ']');
    if (!end || end[1] || end == rest + 3) continue;   // exactly "@[name]" and nothing after
    snprintf(target, n, "%.*s", (int)(end - rest - 3), rest + 3);
    return k;
  }
  return -1;
}

void Reactions::format(int kind, const char* target, char* out, size_t n) {
  if (kind < 0 || kind >= KINDS) kind = 0;
  if (target && *target) snprintf(out, n, "%s @[%s]", TEXT[kind], target);
  else snprintf(out, n, "%s", TEXT[kind]);
}
