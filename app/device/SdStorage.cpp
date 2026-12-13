#include "SdStorage.h"
#include "SdCard.h"
#include <CpadvLog.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
struct SdPath {
  char p[80];
  explicit SdPath(const char* path) { snprintf(p, sizeof(p), "/sd%s", path); }   // SD.begin()'s mount point
};
}  // namespace

bool SdStorage::read(const char* path, uint32_t off, void* buf, uint32_t len) {
  if (!sdcard::mounted()) return false;
  sdcard::Lock lock;
  const SdPath sp(path);
  const int fd = ::open(sp.p, O_RDONLY);
  if (fd < 0) return false;
  bool ok = ::lseek(fd, (off_t)off, SEEK_SET) == (off_t)off;
  uint8_t* b = (uint8_t*)buf;
  for (uint32_t left = len; ok && left;) {
    const ssize_t n = ::read(fd, b, left);
    if (n <= 0) ok = false;
    else { b += n; left -= (uint32_t)n; }
  }
  ::close(fd);
  return ok;
}

bool SdStorage::write(const char* path, uint32_t off, const void* buf, uint32_t len) {
  if (!sdcard::mounted()) return false;
  sdcard::Lock lock;
  const SdPath sp(path);
  const int fd = ::open(sp.p, O_RDWR | O_CREAT, 0644);
  if (fd < 0) {
    CPLOG_W("SD", "cannot open %s (errno %d)", path, errno);
    return false;
  }
  bool ok = ::lseek(fd, (off_t)off, SEEK_SET) == (off_t)off;
  const uint8_t* b = (const uint8_t*)buf;
  for (uint32_t left = len; ok && left;) {
    const ssize_t n = ::write(fd, b, left);
    if (n <= 0) ok = false;
    else { b += n; left -= (uint32_t)n; }
  }
  ok = ::close(fd) == 0 && ok;
  return ok;
}

bool SdStorage::remove(const char* path) {
  if (!sdcard::mounted()) return false;
  sdcard::Lock lock;
  const SdPath sp(path);
  return ::unlink(sp.p) == 0;
}

bool SdStorage::rename(const char* from, const char* to) {
  if (!sdcard::mounted()) return false;
  sdcard::Lock lock;
  const SdPath a(from), b(to);
  return ::rename(a.p, b.p) == 0;
}

bool SdStorage::makeDir(const char* path) {
  if (!sdcard::mounted()) return false;
  sdcard::Lock lock;
  const SdPath sp(path);
  struct stat st;
  if (::stat(sp.p, &st) == 0) return S_ISDIR(st.st_mode);
  return ::mkdir(sp.p, 0755) == 0;
}
