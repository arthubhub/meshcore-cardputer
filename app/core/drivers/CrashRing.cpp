#include "CrashRing.h"

namespace {
constexpr uint32_t SEED = 0x5A17C0DEu;
uint32_t checkOf(uint32_t magic, uint32_t head, uint32_t used) { return magic ^ head ^ (used * 2654435761u) ^ SEED; }
}  // namespace

void CrashRing::reset() {
  magic = MAGIC;
  head = 0;
  used = 0;
  check = checkOf(magic, head, used);
}

bool CrashRing::valid() const {
  return magic == MAGIC && head < SIZE && used <= SIZE && (used == SIZE || head == used) &&
         check == checkOf(magic, head, used);
}

void CrashRing::append(const char* s, size_t n) {
  if (!valid()) reset();
  for (size_t i = 0; i < n; i++) {
    buf[head] = s[i];
    head = (head + 1) % SIZE;
    if (used < SIZE) used++;
  }
  check = checkOf(magic, head, used);
}

size_t CrashRing::copy(char* out, size_t n) const {
  if (!n) return 0;
  if (!valid()) {
    out[0] = 0;
    return 0;
  }
  const uint32_t start = used == SIZE ? head : 0;
  size_t o = 0;
  for (uint32_t i = 0; i < used && o + 1 < n; i++) {
    const char c = buf[(start + i) % SIZE];
    out[o++] = (c == '\n' || (c >= 32 && c < 127)) ? c : '?';
  }
  out[o] = 0;
  return o;
}
