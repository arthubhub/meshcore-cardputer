#pragma once
// Summer time (UX-6). The time-zone setting is the standard (winter) offset; a rule adds an hour in summer:
//   Europe: last Sunday of March 01:00 UTC to last Sunday of October 01:00 UTC (same instant everywhere in the EU)
//   North America: second Sunday of March 02:00 local to first Sunday of November 02:00 local summer time
//   Australia (NSW, ACT, VIC, TAS, SA): first Sunday of October 02:00 standard to first Sunday of April 03:00 summer
//   New Zealand: last Sunday of September 02:00 standard to first Sunday of April 03:00 summer
//   (southern hemisphere: the summer runs over the new year)
// Portable, unit-tested. Every displayed time goes through localOffsetMinutes().
#include <stdint.h>

struct UiSettings;

namespace timezone_rules {

enum Rule : uint8_t { OFF = 0, EUROPE = 1, NORTH_AMERICA = 2, AUSTRALIA = 3, NEW_ZEALAND = 4, RULE_COUNT = 5, UNSET = 0xFF };

// UNSET (settings written before UX-6): Europe when the offset is UTC+1 (the default, France in winter), else off,
// so a clock moved to UTC+2 by hand for the summer stays as it was
Rule effective(uint8_t rule, int standardOffsetMinutes);
bool summer(Rule rule, int standardOffsetMinutes, uint32_t unix);
int offsetMinutes(uint8_t rule, int standardOffsetMinutes, uint32_t unix);
const char* name(Rule rule);   // in the UI language

// Days since 1970-01-01 of a date (proleptic Gregorian); weekday 0 = Sunday
int32_t daysFromCivil(int y, unsigned m, unsigned d);
int weekday(int32_t days);
void civilFromDays(int32_t days, int& y, unsigned& m, unsigned& d);

}  // namespace timezone_rules

// The offset to show times with, at `unix` (summer time included)
int localOffsetMinutes(const UiSettings& s, uint32_t unix);
