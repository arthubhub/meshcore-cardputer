#pragma once
// Files on the SD card for the portable code (GPX tracks MAP-1, exports CONNECTIVITY-6): POSIX calls on the card's
// mount point, each under sdcard::Lock (the SPI bus is shared with the radio). Fails cleanly without a card.
#include "../core/hal/Storage.h"

class SdStorage : public Storage {
public:
  bool read(const char* path, uint32_t off, void* buf, uint32_t len) override;
  bool write(const char* path, uint32_t off, const void* buf, uint32_t len) override;
  bool remove(const char* path) override;
  bool rename(const char* from, const char* to) override;
  bool makeDir(const char* path) override;
};
