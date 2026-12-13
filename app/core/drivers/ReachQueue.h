#pragma once
// Send when reachable (MESSAGING-17, batch D3): a private message that got no ACK after all its tries waits here;
// as soon as its contact is heard again (an advert, a message) it is sent once more, with a fresh timestamp. A message
// gives up after MAX_RESENDS hearings or MAX_AGE_S, whichever comes first. Kept on the data partition (/reach) so a
// restart does not forget them. Portable.
#include <stdint.h>
#include "../MessageStore.h"   // ConvKey

class Storage;

class ReachQueue {
public:
  static constexpr int SIZE = 16;
  static constexpr int MAX_RESENDS = 3;
  static constexpr uint32_t MAX_AGE_S = 24 * 3600;
  static constexpr uint32_t MIN_GAP_MS = 60000;   // a contact heard twice in a row does not get it twice
  static constexpr const char* PATH = "/reach";

  void begin(Storage* st);                        // loads what a previous run left (damaged file: starts empty)
  // Queues a message (full: the oldest goes). Already there: kept with its count. False: it already used its resends.
  bool add(const ConvKey& key, uint32_t seq, uint32_t nowUnix);
  // The contact was heard: the messages to send again now (up to max) in `seqs`, and those that gave up in `gaveUp`
  // (their resends spent, or too old). Both counts are returned through the pointers.
  void heard(const ConvKey& key, uint32_t nowUnix, uint32_t nowMs, uint32_t* seqs, int* nSeqs, uint32_t* gaveUp,
             int* nGaveUp, int max);
  bool remove(const ConvKey& key, uint32_t seq);  // delivered, or deleted
  int count() const;
  int count(const ConvKey& key) const;
  bool contains(const ConvKey& key, uint32_t seq) const;

private:
  struct Entry {
    ConvKey key;
    uint8_t used = 0, resends = 0;
    uint32_t seq = 0, queuedUnix = 0, lastTryMs = 0;
  };
  bool save();
  Entry _e[SIZE];
  Storage* _st = nullptr;
};
