#include "DeviceBackup.h"
#include "../core/I18n.h"
#include "../core/drivers/SoakGuard.h"
#include <CpadvLog.h>
#include <Arduino.h>
#include <CpadvDataFs.h>   // the data partition (shared with phone mode)
#include <SD.h>
#include "SdCard.h"
#include "../core/drivers/BackupCrypto.h"
#include "../core/drivers/BackupFile.h"
#include <esp_random.h>

namespace {
constexpr const char* BACKUP_PATH = "/cardputer_backup.bin";
constexpr uint32_t MAGIC = 0x4B425043;   // "CPBK"
// Files saved (internal flash paths). Messages are not part of the backup.
const char* const FILES[] = {"/cpadv_settings.bin", "/identity/_main.id", "/contacts.cp", "/channels.cp"};
constexpr int FILE_COUNT = sizeof(FILES) / sizeof(FILES[0]);
constexpr uint32_t MAX_FILE = 64 * 1024;

}  // namespace

bool DeviceBackup::available() { return sdcard::mounted(); }

// One record: index, length, bytes (BackupFile), encrypted on the way when a GCM is given
static bool writeRecord(File& in, File& out, uint8_t idx, uint32_t len, backupcrypto::Gcm* gcm) {
  uint8_t head[5] = {idx, (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), (uint8_t)(len >> 24)};
  uint8_t buf[256];
  if (gcm) gcm->encrypt(head, head, sizeof(head));
  if (out.write(head, sizeof(head)) != sizeof(head)) return false;
  while (len) {
    const uint32_t n = len > sizeof(buf) ? sizeof(buf) : len;
    if (in.read(buf, n) != n) return false;
    if (gcm) gcm->encrypt(buf, buf, n);
    if (out.write(buf, n) != n) return false;
    len -= n;
  }
  return true;
}

bool DeviceBackup::exportConfig(const char* passphrase, char* msg, size_t n) {
  if (soak::refuse("backup export")) { snprintf(msg, n, "%s", tr("Blocked (test)", "Bloqué (test)")); return false; }
  if (!sdcard::mounted()) { snprintf(msg, n, "%s", tr("No SD card", "Pas de carte SD")); return false; }
  const bool seal = passphrase && *passphrase;
  backupfile::SealedHeader h{backupfile::MAGIC, backupfile::V_SEALED, backupfile::CIPHER_PBKDF2_AES256GCM,
                             backupcrypto::ITERATIONS, {}, {}};
  backupcrypto::Gcm gcm;
  if (seal) {
    esp_fill_random(h.salt, sizeof(h.salt));
    esp_fill_random(h.iv, sizeof(h.iv));
    uint8_t key[32];
    const uint32_t t0 = millis();
    backupcrypto::pbkdf2Sha256((const uint8_t*)passphrase, strlen(passphrase), h.salt, sizeof(h.salt), h.iterations, key, 32);
    gcm.begin(key, h.iv, &h, sizeof(h));
    memset(key, 0, sizeof(key));
    CPLOG_I("BACKUP", "key from the passphrase: %u PBKDF2 iterations in %u ms", (unsigned)h.iterations, (unsigned)(millis() - t0));
  }
  if (_flush) _flush();
  sdcard::Lock lock;
  File out = SD.open(BACKUP_PATH, FILE_WRITE);
  if (!out) { snprintf(msg, n, "%s", tr("Cannot write to the SD card", "Écriture impossible sur la SD")); return false; }
  bool ok;
  if (seal) {
    ok = out.write((const uint8_t*)&h, sizeof(h)) == sizeof(h);
  } else {
    const uint16_t v = backupfile::V_PLAIN;
    ok = out.write((const uint8_t*)&MAGIC, 4) == 4 && out.write((const uint8_t*)&v, 2) == 2;
  }
  int saved = 0;
  for (int i = 0; i < FILE_COUNT && ok; i++) {
    File in = cpadv::dataFs().openIfExists(FILES[i]);
    if (!in) continue;   // e.g. no channels joined yet
    const uint32_t len = in.size();
    ok = len <= MAX_FILE && writeRecord(in, out, (uint8_t)i, len, seal ? &gcm : nullptr);
    in.close();
    if (ok) saved++;
  }
  if (ok && seal) {
    uint8_t tag[backupfile::TAG_SIZE];
    gcm.tag(tag);
    ok = out.write(tag, sizeof(tag)) == sizeof(tag);
  }
  out.close();
  CPLOG_I("BACKUP", "backup: %d files to SD, %s, %s", saved, seal ? "encrypted" : "NOT encrypted", ok ? "ok" : "FAILED");
  if (!ok) { snprintf(msg, n, "%s", tr("Write error", "Erreur d'écriture")); return false; }
  if (seal) snprintf(msg, n, tr("%d files, encrypted", "%d fichiers, chiffrés"), saved);
  else snprintf(msg, n, tr("%d files, NOT encrypted (private key!)", "%d fichiers, NON chiffrés (clé privée !)"), saved);
  return true;
}

int DeviceBackup::backupKind() {
  if (!sdcard::mounted()) return 0;
  sdcard::Lock lock;
  File in = SD.open(BACKUP_PATH, FILE_READ);
  if (!in) return 0;
  uint8_t head[sizeof(backupfile::SealedHeader)] = {};
  const size_t got = in.read(head, sizeof(head));
  in.close();
  const backupfile::Kind k = backupfile::kind(head, got);
  return k == backupfile::Kind::Sealed ? 2 : k == backupfile::Kind::Plain ? 1 : 0;
}

namespace {
// Writes the restored files on the flash, record by record
struct FlashSink : backupfile::RecordParser::Sink {
  File out;
  int restored = 0;
  bool begin(int index, uint32_t) override {
    out = cpadv::dataFs().open(FILES[index], "w", true);   // creates /identity if needed
    return (bool)out;
  }
  bool data(const uint8_t* d, size_t n) override { return out.write(d, n) == n; }
  bool end() override {
    out.close();
    restored++;
    return true;
  }
};
}  // namespace

bool DeviceBackup::importConfig(const char* passphrase, char* msg, size_t n) {
  if (soak::refuse("backup import")) { snprintf(msg, n, "%s", tr("Blocked (test)", "Bloqué (test)")); return false; }
  if (!sdcard::mounted()) { snprintf(msg, n, "%s", tr("No SD card", "Pas de carte SD")); return false; }
  sdcard::Lock lock;
  File in = SD.open(BACKUP_PATH, FILE_READ);
  if (!in) { snprintf(msg, n, "%s", tr("No backup on the card", "Aucune sauvegarde sur la carte")); return false; }
  uint8_t head[sizeof(backupfile::SealedHeader)] = {};
  const size_t got = in.read(head, sizeof(head));
  const backupfile::Kind kind = backupfile::kind(head, got);
  if (kind == backupfile::Kind::Invalid) {
    in.close();
    snprintf(msg, n, "%s", tr("Invalid backup file", "Fichier de sauvegarde invalide"));
    return false;
  }
  backupfile::RecordParser parser(FILE_COUNT);
  FlashSink sink;
  uint8_t buf[256];
  bool ok = true;
  if (kind == backupfile::Kind::Plain) {
    in.seek(6);
    while (ok) {
      const int r = in.read(buf, sizeof(buf));
      if (r <= 0) break;
      ok = parser.feed(buf, (size_t)r, &sink);
    }
  } else {
    // Encrypted: the tag is checked over the whole file first, nothing is written with a wrong passphrase
    backupfile::SealedHeader h;
    memcpy(&h, head, sizeof(h));
    const uint32_t size = in.size();
    if (size < sizeof(h) + backupfile::TAG_SIZE) { in.close(); snprintf(msg, n, "%s", tr("Damaged backup", "Sauvegarde abîmée")); return false; }
    const uint32_t body = size - sizeof(h) - backupfile::TAG_SIZE;
    uint8_t key[32], tag[backupfile::TAG_SIZE];
    backupcrypto::pbkdf2Sha256((const uint8_t*)(passphrase ? passphrase : ""), passphrase ? strlen(passphrase) : 0, h.salt,
                               sizeof(h.salt), h.iterations, key, 32);
    backupcrypto::Gcm gcm;
    for (int pass = 0; pass < 2 && ok; pass++) {
      gcm.begin(key, h.iv, &h, sizeof(h));
      in.seek(sizeof(h));
      for (uint32_t left = body; left && ok;) {
        const uint32_t take = left > sizeof(buf) ? sizeof(buf) : left;
        ok = in.read(buf, take) == (int)take;
        if (!ok) break;
        gcm.decrypt(buf, buf, take);
        if (pass == 1) ok = parser.feed(buf, take, &sink);
        left -= take;
      }
      if (pass == 0) {
        ok = ok && in.read(tag, sizeof(tag)) == (int)sizeof(tag) && gcm.check(tag);
        if (!ok) {
          in.close();
          memset(key, 0, sizeof(key));
          CPLOG_W("BACKUP", "restore refused: wrong passphrase or damaged file (GCM tag)");
          snprintf(msg, n, "%s", tr("Wrong passphrase (nothing changed)", "Mauvaise phrase (rien n'a changé)"));
          return false;
        }
      }
    }
    memset(key, 0, sizeof(key));
  }
  in.close();
  ok = ok && parser.complete();
  CPLOG_I("BACKUP", "restore (%s): %d files from SD %s", kind == backupfile::Kind::Sealed ? "encrypted" : "plain",
          sink.restored, ok ? "ok" : "FAILED");
  if (!ok) {
    snprintf(msg, n, tr("Damaged backup (%d files restored)", "Sauvegarde abîmée (%d fichiers restaurés)"), sink.restored);
    return false;
  }
  _restartAt = millis() + 2500;   // let the user read the message, then reload everything
  if (kind == backupfile::Kind::Plain) snprintf(msg, n, tr("%d files (backup NOT encrypted)", "%d fichiers (sauvegarde NON chiffrée)"), sink.restored);
  else snprintf(msg, n, tr("%d files, restarting...", "%d fichiers, redémarrage..."), sink.restored);
  return true;
}
