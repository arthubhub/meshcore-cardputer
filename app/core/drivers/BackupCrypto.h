#pragma once
// Encryption of the SD card backup (SECURITY-1, batch D4): PBKDF2-HMAC-SHA256 makes the key from the passphrase,
// AES-256-GCM encrypts and authenticates (a wrong passphrase or a changed byte fails the tag). rweather/Crypto, the
// library MeshCore already uses (hardware AES on the ESP32). Tested on the PC by the wire tests (which build it).
#include <stddef.h>
#include <stdint.h>

namespace backupcrypto {

constexpr uint32_t ITERATIONS = 10000;   // about a second on the ESP32-S3; kept in the file's header

void pbkdf2Sha256(const uint8_t* password, size_t passwordLen, const uint8_t* salt, size_t saltLen,
                  uint32_t iterations, uint8_t* out, size_t outLen);

// One encryption or decryption, in pieces; the header goes in first as authenticated data
class Gcm {
public:
  Gcm();
  ~Gcm();
  bool begin(const uint8_t key[32], const uint8_t iv[12], const void* aad, size_t aadLen);
  void encrypt(uint8_t* out, const uint8_t* in, size_t n);
  void decrypt(uint8_t* out, const uint8_t* in, size_t n);
  void tag(uint8_t out[16]);
  bool check(const uint8_t tag[16]);

private:
  void* _impl;
};

}  // namespace backupcrypto
