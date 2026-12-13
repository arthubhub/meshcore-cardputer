#include "SimServices.h"
#include "../core/drivers/TileCatalog.h"
#include "../core/I18n.h"
#include <dirent.h>
#include <sys/stat.h>
#include <vector>
#include <stdio.h>
#include <string.h>
#include <algorithm>

// ------------------------------------------------------------------ SimStorage

std::string SimStorage::full(const char* path) const { return _dir + path; }

bool SimStorage::read(const char* path, uint32_t off, void* buf, uint32_t len) {
  FILE* f = fopen(full(path).c_str(), "rb");
  if (!f) return false;
  bool ok = fseek(f, off, SEEK_SET) == 0 && fread(buf, 1, len, f) == len;
  fclose(f);
  return ok;
}

bool SimStorage::write(const char* path, uint32_t off, const void* buf, uint32_t len) {
  std::string p = full(path);
  FILE* f = fopen(p.c_str(), "r+b");
  if (!f) f = fopen(p.c_str(), "w+b");
  if (!f) return false;
  bool ok = fseek(f, off, SEEK_SET) == 0 && fwrite(buf, 1, len, f) == len;
  fclose(f);
  writes++;
  return ok;
}

bool SimStorage::remove(const char* path) { return ::remove(full(path).c_str()) == 0; }
bool SimStorage::rename(const char* from, const char* to) { return ::rename(full(from).c_str(), full(to).c_str()) == 0; }
bool SimStorage::makeDir(const char* path) {
  struct stat st;
  const std::string p = full(path);
  if (::stat(p.c_str(), &st) == 0) return S_ISDIR(st.st_mode);
  return ::mkdir(p.c_str(), 0755) == 0;
}

// ------------------------------------------------------------------ SimTiles

bool SimTiles::open(const std::string& dir) {
  // Same reading as the firmware (device/SdTiles): the zoom folders present, the first view from info.txt or a pack
  _dir = dir;
  _ok = false;
  tilesRead = rowsRead = 0;
  TileCatalog cat;
  auto readText = [](const std::string& path, char* buf, size_t n) {
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return false;
    const size_t got = fread(buf, 1, n - 1, f);
    buf[got] = 0;
    fclose(f);
    return true;
  };
  DIR* root = opendir((dir + "/tiles").c_str());
  if (!root) return false;
  for (dirent* e = readdir(root); e; e = readdir(root)) {
    if (e->d_name[0] != '.') cat.addEntry(e->d_name);
  }
  closedir(root);
  char buf[96];
  if (readText(dir + "/tiles/info.txt", buf, sizeof(buf))) cat.addDescription(buf, true);
  if (DIR* packs = opendir((dir + "/tiles/packs").c_str())) {
    std::vector<std::string> names;
    for (dirent* e = readdir(packs); e; e = readdir(packs)) if (e->d_name[0] != '.') names.push_back(e->d_name);
    closedir(packs);
    std::sort(names.begin(), names.end());   // a stable order for the tests
    for (const std::string& n : names) if (readText(dir + "/tiles/packs/" + n, buf, sizeof(buf))) cat.addDescription(buf, false);
  }
  _ok = cat.hasLevels();
  _zmin = cat.zmin();
  _zmax = cat.zmax();
  _lat = cat.lat();
  _lon = cat.lon();
  return _ok;
}

bool SimTiles::beginTile(int z, int x, int y) {
  char p[64];
  snprintf(p, sizeof(p), "/tiles/%d/%d/%d.bin", z, x, y);
  _f = fopen((_dir + p).c_str(), "rb");
  if (_f) tilesRead++;
  return _f != nullptr;
}

bool SimTiles::readRow(int row, int x0, int w, uint16_t* dst) {
  if (!_f || fseek(_f, (row * 256 + x0) * 2, SEEK_SET) != 0) return false;
  rowsRead++;
  return fread(dst, 2, w, _f) == (size_t)w;
}

void SimTiles::endTile() {
  if (_f) fclose(_f);
  _f = nullptr;
}

// ------------------------------------------------------------------ SimSystem / SimSettings

DeviceStatus SimSystem::status() {
  DeviceStatus s = st;
  if (s.unixTime) s.unixTime += virtualMillis / 1000;
  if (gps) {
    const GpsState& g = gps->state();
    s.gpsFix = g.valid;
    s.gpsSatellites = g.sats;
    if (g.valid) { s.hasPosition = true; s.lat = g.lat; s.lon = g.lon; }
  }
  return s;
}

void SimGps::quick(const std::string& mode, int sats) {
  _quick = true;
  _q = GpsState();
  _present = mode != "none";
  if (mode == "fix") {
    DeviceStatus st = _sys.st;   // position from the "pos" command, if any
    _q.valid = true;
    _q.sats = sats;
    _q.hdop = 0.9f;
    _q.fixType = 3;
    _q.lat = st.hasPosition ? st.lat : 43.6116;
    _q.lon = st.hasPosition ? st.lon : 1.3346;
    _q.altM = 162;
    _q.fixMillis = _sys.millis();
    _q.sentences = 10;
  } else if (mode == "nofix") {
    _q.sats = sats;
    _q.sentences = 10;
  }
}

void SimSystem::beep(uint16_t freqHz, uint16_t durationMs) {
  if (_quiet) { printf("[SIM] beep %u Hz (quiet: face down)\n", freqHz); return; }
  beeps++;
  printf("[SIM] beep %u Hz %u ms\n", freqHz, durationMs);
}

void SimSystem::playSound(SoundKind kind) {
  static const char* const names[] = {"direct", "channel", "sent", "fail"};
  if (_quiet) { printf("[SIM] sound %s (quiet: face down)\n", names[kind]); return; }
  sounds++;
  printf("[SIM] sound %s\n", names[kind]);
}

bool SimSettings::save(const UiSettings& n) {
  s = n;
  saves++;
  printf("[SIM] settings saved: name='%s' preset=%u tx=%d tz=%d timeout=%u sound=%d ble=%d lang=%u\n", s.nodeName,
         s.radioPreset, s.txPowerDbm, s.utcOffsetMinutes, s.screenTimeoutSecs, s.sound, s.ble, s.language);
  return true;
}

// ------------------------------------------------------------------ SimBackup

bool SimBackup::exportConfig(const char* passphrase, char* msg, size_t n) {
  if (!card) { snprintf(msg, n, "Pas de carte SD"); return false; }
  _saved = _settings.get();
  _has = true;
  _pass = passphrase ? passphrase : "";
  snprintf(msg, n, "%s", _pass.empty() ? tr("cardputer_backup.bin, NOT encrypted", "cardputer_backup.bin, NON chiffrée")
                                       : tr("cardputer_backup.bin, encrypted", "cardputer_backup.bin, chiffrée"));
  printf("[SIM] backup exported\n");
  return true;
}

bool SimBackup::importConfig(const char* passphrase, char* msg, size_t n) {
  if (!card || !_has) { snprintf(msg, n, "Aucune sauvegarde sur la carte"); return false; }
  if (_pass != (passphrase ? passphrase : "")) {
    snprintf(msg, n, "%s", tr("Wrong passphrase (nothing changed)", "Mauvaise phrase (rien n'a changé)"));
    return false;
  }
  _settings.save(_saved);
  restores++;
  snprintf(msg, n, "Redémarrage dans 2 s...");
  printf("[SIM] backup restored (the device would restart)\n");
  return true;
}


// ---------------------------------------------------------------- SimThemes

#include <algorithm>
#include <dirent.h>
#include <strings.h>

std::vector<std::string> SimThemes::files() {
  std::vector<std::string> out;
  if (dir.empty()) return out;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n.size() > 4 && strcasecmp(n.c_str() + n.size() - 4, ".txt") == 0) out.push_back(n);
    }
    closedir(d);
  }
  std::sort(out.begin(), out.end());
  if (out.size() > (size_t)ThemeCatalog::MAX_CUSTOM) out.resize(ThemeCatalog::MAX_CUSTOM);
  return out;
}

int SimThemes::count() { return (int)files().size(); }

bool SimThemes::read(int i, char* name, size_t nameLen, char* text, size_t cap) {
  std::vector<std::string> f = files();
  if (i < 0 || i >= (int)f.size() || !cap) return false;
  snprintf(name, nameLen, "%s", f[i].substr(0, f[i].size() - 4).c_str());
  FILE* fp = fopen((dir + "/" + f[i]).c_str(), "rb");
  if (!fp) return false;
  const size_t n = fread(text, 1, cap - 1, fp);
  fclose(fp);
  text[n] = 0;
  return true;
}
