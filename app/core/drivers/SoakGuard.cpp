#include "SoakGuard.h"
#include "../Log.h"

namespace soak {
namespace {
bool g_on = false;
uint32_t g_blocked = 0;
}  // namespace

bool active() { return g_on; }

void set(bool on) {
  g_on = on;
  g_blocked = 0;
}

uint32_t blocked() { return g_blocked; }

bool refuse(const char* what) {
  if (!g_on) return false;
  g_blocked++;
  CORE_LOGI("SOAK", "blocked during the soak test: %s", what ? what : "?");
  return true;
}
}  // namespace soak
