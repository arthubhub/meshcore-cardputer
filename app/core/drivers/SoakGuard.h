#pragma once
#include <stdint.h>
// Soak guard (VALIDATION-14): while a soak test drives the UI with random keys (tools/soak.py, console `soak on`),
// nothing may leave the device or change the user's data: no message, advert or discovery is sent, no setting,
// contact, channel, timer or quick reply is changed, no restore and no mode switch. Received packets are still
// handled and stored as usual. RAM only: a restart always clears it.
namespace soak {
bool active();
void set(bool on);
uint32_t blocked();             // actions refused since the guard was turned on
bool refuse(const char* what);  // true (and counted, logged) when the guard is on: the caller returns early
}  // namespace soak
