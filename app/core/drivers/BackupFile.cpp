#include "BackupFile.h"
#include <string.h>

namespace backupfile {

Kind kind(const uint8_t* head, size_t n) {
  if (!head || n < 6) return Kind::Invalid;
  uint32_t magic;
  uint16_t version;
  memcpy(&magic, head, 4);
  memcpy(&version, head + 4, 2);
  if (magic != MAGIC) return Kind::Invalid;
  if (version == V_PLAIN) return Kind::Plain;
  if (version != V_SEALED || n < sizeof(SealedHeader)) return Kind::Invalid;
  SealedHeader h;
  memcpy(&h, head, sizeof(h));
  if (h.cipher != CIPHER_PBKDF2_AES256GCM || h.iterations < MIN_ITERATIONS || h.iterations > MAX_ITERATIONS) {
    return Kind::Invalid;
  }
  return Kind::Sealed;
}

bool RecordParser::feed(const uint8_t* d, size_t n, Sink* sink) {
  if (_failed) return false;
  size_t i = 0;
  while (i < n) {
    if (_state == 0) {
      _index = d[i++];
      if (_index >= _count) { _failed = true; return false; }
      _len = 0;
      _state = 1;
    } else if (_state <= 4) {
      _len |= (uint32_t)d[i++] << (8 * (_state - 1));
      if (++_state == 5) {
        if (_len > MAX_FILE || (sink && !sink->begin(_index, _len))) { _failed = true; return false; }
        _left = _len;
        if (!_left) {
          if (sink && !sink->end()) { _failed = true; return false; }
          _files++;
          _state = 0;
        }
      }
    } else {
      const size_t take = n - i < _left ? n - i : _left;
      if (sink && !sink->data(d + i, take)) { _failed = true; return false; }
      i += take;
      _left -= (uint32_t)take;
      if (!_left) {
        if (sink && !sink->end()) { _failed = true; return false; }
        _files++;
        _state = 0;
      }
    }
  }
  return true;
}

}  // namespace backupfile
