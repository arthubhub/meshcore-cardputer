#include "TimeZone.h"
#include "../I18n.h"
#include "../Services.h"

namespace timezone_rules {

int32_t daysFromCivil(int y, unsigned m, unsigned d) {
  // Howard Hinnant's algorithm
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

void civilFromDays(int32_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = (int)yoe + era * 400 + (m <= 2);
}

int weekday(int32_t days) { return (int)((days % 7 + 11) % 7); }   // 1970-01-01 was a Thursday

namespace {
int32_t lastSunday(int y, unsigned m) {
  const unsigned lastDay = m == 2 ? 28 : (m == 4 || m == 6 || m == 9 || m == 11) ? 30 : 31;
  const int32_t d = daysFromCivil(y, m, lastDay);
  return d - weekday(d);
}
int32_t nthSunday(int y, unsigned m, int n) {
  const int32_t first = daysFromCivil(y, m, 1);
  return first + (7 - weekday(first)) % 7 + 7 * (n - 1);
}
}  // namespace

Rule effective(uint8_t rule, int standardOffsetMinutes) {
  if (rule == UNSET) return standardOffsetMinutes == 60 ? EUROPE : OFF;
  return rule < RULE_COUNT ? (Rule)rule : OFF;
}

bool summer(Rule rule, int std, uint32_t unix) {
  if (rule == OFF) return false;
  int y;
  unsigned m, d;
  civilFromDays((int32_t)(unix / 86400), y, m, d);
  int64_t start, end;
  if (rule == AUSTRALIA || rule == NEW_ZEALAND) {
    // Summer from the spring date of this year to the autumn date of the next: winter is between them
    const int64_t autumn = (int64_t)nthSunday(y, 4, 1) * 86400 + 2 * 3600 - (int64_t)std * 60;   // 03:00 summer
    const int64_t spring = (int64_t)(rule == AUSTRALIA ? nthSunday(y, 10, 1) : lastSunday(y, 9)) * 86400 + 2 * 3600 -
                           (int64_t)std * 60;                                                        // 02:00 standard
    return !((int64_t)unix >= autumn && (int64_t)unix < spring);
  } else if (rule == EUROPE) {
    start = (int64_t)lastSunday(y, 3) * 86400 + 3600;
    end = (int64_t)lastSunday(y, 10) * 86400 + 3600;
  } else {
    start = (int64_t)nthSunday(y, 3, 2) * 86400 + 2 * 3600 - (int64_t)std * 60;
    end = (int64_t)nthSunday(y, 11, 1) * 86400 + 2 * 3600 - (int64_t)(std + 60) * 60;
  }
  return (int64_t)unix >= start && (int64_t)unix < end;
}

int offsetMinutes(uint8_t rule, int std, uint32_t unix) {
  if (unix < 1600000000u) return std;      // no clock yet: the date is unknown
  return std + (summer(effective(rule, std), std, unix) ? 60 : 0);
}

const char* name(Rule rule) {
  switch (rule) {
    case EUROPE: return tr("Europe", "Europe");
    case NORTH_AMERICA: return tr("North America", "Amérique du Nord");
    case AUSTRALIA: return tr("Australia", "Australie");
    case NEW_ZEALAND: return tr("New Zealand", "Nouvelle-Zélande");
    default: return tr("off", "non");
  }
}

}  // namespace timezone_rules

int localOffsetMinutes(const UiSettings& s, uint32_t unix) {
  return timezone_rules::offsetMinutes(s.dstRule, s.utcOffsetMinutes, unix);
}
