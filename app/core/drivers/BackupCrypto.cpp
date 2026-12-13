#include "BackupCrypto.h"
#include <AES.h>
#include <Crypto.h>
#include <GCM.h>
#include <SHA256.h>
#include <string.h>

namespace backupcrypto {

void pbkdf2Sha256(const uint8_t* pw, size_t pwLen, const uint8_t* salt, size_t saltLen, uint32_t iterations,
                  uint8_t* out, size_t outLen) {
  // HMAC with the inner and outer pads hashed once: each iteration then costs two SHA-256 blocks
  uint8_t key[64] = {};
  if (pwLen > sizeof(key)) {
    SHA256 h;
    h.update(pw, pwLen);
    h.finalize(key, 32);
  } else if (pwLen) {
    memcpy(key, pw, pwLen);
  }
  uint8_t pad[64];
  SHA256 inner, outer;
  for (int i = 0; i < 64; i++) pad[i] = key[i] ^ 0x36;
  inner.update(pad, 64);
  for (int i = 0; i < 64; i++) pad[i] = key[i] ^ 0x5c;
  outer.update(pad, 64);
  uint8_t u[32], t[32];
  for (uint32_t block = 1; outLen; block++) {
    const uint8_t be[4] = {(uint8_t)(block >> 24), (uint8_t)(block >> 16), (uint8_t)(block >> 8), (uint8_t)block};
    SHA256 h = inner;
    h.update(salt, saltLen);
    h.update(be, 4);
    h.finalize(u, 32);
    SHA256 o = outer;
    o.update(u, 32);
    o.finalize(u, 32);
    memcpy(t, u, 32);
    for (uint32_t j = 1; j < iterations; j++) {
      h = inner;
      h.update(u, 32);
      h.finalize(u, 32);
      o = outer;
      o.update(u, 32);
      o.finalize(u, 32);
      for (int k = 0; k < 32; k++) t[k] ^= u[k];
    }
    const size_t n = outLen < 32 ? outLen : 32;
    memcpy(out, t, n);
    out += n;
    outLen -= n;
  }
  clean(key, sizeof(key));
  clean(pad, sizeof(pad));
  clean(u, sizeof(u));
  clean(t, sizeof(t));
}

Gcm::Gcm() : _impl(new GCM<AES256>()) {}
Gcm::~Gcm() { delete static_cast<GCM<AES256>*>(_impl); }

bool Gcm::begin(const uint8_t key[32], const uint8_t iv[12], const void* aad, size_t aadLen) {
  auto* g = static_cast<GCM<AES256>*>(_impl);
  g->clear();
  if (!g->setKey(key, 32) || !g->setIV(iv, 12)) return false;
  if (aad && aadLen) g->addAuthData(aad, aadLen);
  return true;
}

void Gcm::encrypt(uint8_t* out, const uint8_t* in, size_t n) { static_cast<GCM<AES256>*>(_impl)->encrypt(out, in, n); }
void Gcm::decrypt(uint8_t* out, const uint8_t* in, size_t n) { static_cast<GCM<AES256>*>(_impl)->decrypt(out, in, n); }
void Gcm::tag(uint8_t out[16]) { static_cast<GCM<AES256>*>(_impl)->computeTag(out, 16); }
bool Gcm::check(const uint8_t tag[16]) { return static_cast<GCM<AES256>*>(_impl)->checkTag(tag, 16); }

}  // namespace backupcrypto
