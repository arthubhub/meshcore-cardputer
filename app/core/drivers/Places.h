#pragma once
// Where am I? (UX-1, first-boot setup): a GPS position -> the place's legal radio preset (RadioPresets.h), standard
// time offset and summer-time rule (TimeZone.h). Coarse latitude/longitude boxes, checked in order (small areas before
// the big ones that contain them): near a border the guess can be the neighbour, so the setup always shows what it
// found and lets the user change it. Places outside every box get nothing (the setup asks). Portable, unit-tested.
#include <stdint.h>

namespace places {

struct Place {
  const char* en;
  const char* fr;
  float latMin, latMax, lonMin, lonMax;
  uint8_t preset;              // index in RADIO_PRESETS
  int16_t offsetMinutes;       // standard (winter) time
  uint8_t dstRule;             // timezone_rules::Rule
};

int count();
const Place& at(int i);
const char* name(const Place& p);          // in the UI language
int guess(double lat, double lon);         // index, -1 when no place matches
// The places for a list to choose from: one entry per name (a place made of several boxes appears once)
int listCount();
int listAt(int k);                         // index in at()

}  // namespace places
