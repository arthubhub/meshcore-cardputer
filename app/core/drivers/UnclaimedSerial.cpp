#include "UnclaimedSerial.h"
#include <string.h>

bool UnclaimedSerial::mayRead(int available, uint32_t nowMs) {
  if (_owned) return true;
  if (available <= 0) {
    _lastAvailable = 0;
    return false;
  }
  if (available != _lastAvailable) {         // someone reads, or more arrived: start watching again
    _lastAvailable = available;
    _since = nowMs;
    return false;
  }
  if (nowMs >= NOT_BEFORE_MS && nowMs - _since >= UNREAD_MS) _owned = true;
  return _owned;
}

bool UnclaimedSerial::feed(char c) {
  if (c == '\r' || c == '\n') {
    if (!_len) return false;
    _buf[_len] = 0;
    size_t a = 0, b = _len;
    while (a < b && _buf[a] == ' ') a++;
    while (b > a && _buf[b - 1] == ' ') b--;
    memcpy(_line, _buf + a, b - a);
    _line[b - a] = 0;
    _len = 0;
    return _line[0] != 0;
  }
  if (_len < LINE_LEN) _buf[_len++] = c;
  return false;
}
