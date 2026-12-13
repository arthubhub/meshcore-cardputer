#pragma once
// The SD card backup file, /cardputer_backup.bin (SECURITY-1, batch D4). Portable, no cryptography here (BackupCrypto).
//   version 1, plain:  "CPBK" (4) | version 1 (2) | records
//   version 2, sealed: "CPBK" (4) | version 2 (2) | cipher 1 (2) | PBKDF2 iterations (4) | salt (16) | GCM IV (12)
//                      | records encrypted with AES-256-GCM, the 40-byte header as authenticated data | tag (16)
// A record: file index (1) | length (4, little-endian) | the file's bytes. Without a passphrase the firmware still
// writes version 1, which older firmwares read.
#include <stddef.h>
#include <stdint.h>

namespace backupfile {

constexpr uint32_t MAGIC = 0x4B425043;   // "CPBK"
constexpr uint16_t V_PLAIN = 1, V_SEALED = 2;
constexpr uint16_t CIPHER_PBKDF2_AES256GCM = 1;
constexpr uint32_t MAX_FILE = 64 * 1024;
constexpr size_t TAG_SIZE = 16;
constexpr uint32_t MIN_ITERATIONS = 1000, MAX_ITERATIONS = 1000000;

#pragma pack(push, 1)
struct SealedHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t cipher;
  uint32_t iterations;
  uint8_t salt[16];
  uint8_t iv[12];
};
#pragma pack(pop)
static_assert(sizeof(SealedHeader) == 40, "sealed header layout");

enum class Kind : uint8_t { Invalid, Plain, Sealed };
// What a file starting with these bytes is (6 bytes are enough for Plain, 40 for Sealed)
Kind kind(const uint8_t* head, size_t n);

// Reads records from a stream given in pieces of any size (a decryption chunk can end in the middle of a record)
class RecordParser {
public:
  struct Sink {
    virtual ~Sink() {}
    virtual bool begin(int index, uint32_t length) = 0;
    virtual bool data(const uint8_t* d, size_t n) = 0;
    virtual bool end() = 0;
  };
  explicit RecordParser(int fileCount) : _count(fileCount) {}
  // False: a damaged stream (unknown index, a length over MAX_FILE) or the sink refused
  bool feed(const uint8_t* d, size_t n, Sink* sink);
  bool complete() const { return _state == 0 && !_failed; }   // not in the middle of a record
  int files() const { return _files; }

private:
  int _count;
  int _state = 0;            // 0 index, 1..4 length bytes, 5 data
  int _index = 0;
  uint32_t _len = 0, _left = 0;
  int _files = 0;
  bool _failed = false;
};

}  // namespace backupfile
