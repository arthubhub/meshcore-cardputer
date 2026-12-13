// Send when reachable (MESSAGING-17, batch D3). Included from test_drivers.cpp.
#include "../../core/drivers/ReachQueue.h"

static ConvKey channelKeyFor(uint8_t b) {
  ConvKey k;
  k.kind = ConvKey::CHANNEL;
  k.id[0] = b;
  return k;
}

TEST(reach_queue_sends_again_when_heard) {
  MemoryStorage disk;
  ReachQueue q;
  q.begin(&disk);
  const ConvKey bob = directConv(1), ann = directConv(2);
  CHECK(q.add(bob, 7, 1000));
  CHECK(q.add(bob, 8, 1001));
  CHECK(q.add(ann, 3, 1002));
  CHECK(!q.add(channelKeyFor(1), 1, 1000));   // channels have no ACK: nothing to wait for
  CHECK(q.add(bob, 7, 1003) && q.count() == 3);   // already there
  uint32_t seqs[4], gone[4];
  int ns = 0, ng = 0;
  q.heard(bob, 2000, 10000, seqs, &ns, gone, &ng, 4);
  CHECK(ns == 2 && ng == 0 && seqs[0] == 7 && seqs[1] == 8);
  // Heard again a moment later: not twice in a row
  q.heard(bob, 2010, 20000, seqs, &ns, gone, &ng, 4);
  CHECK(ns == 0);
  // Delivered: gone
  CHECK(q.remove(bob, 8) && !q.contains(bob, 8) && q.count(bob) == 1);
  // A restart keeps them (millis start again from 0)
  ReachQueue again;
  again.begin(&disk);
  CHECK(again.count() == 2 && again.contains(bob, 7) && again.contains(ann, 3));
  again.heard(bob, 2100, 5, seqs, &ns, gone, &ng, 4);
  CHECK(ns == 1 && seqs[0] == 7);
  // After MAX_RESENDS hearings it gives up
  again.heard(bob, 2200, 100000, seqs, &ns, gone, &ng, 4);
  CHECK(ns == 1);
  again.heard(bob, 2300, 200000, seqs, &ns, gone, &ng, 4);
  CHECK(ns == 0 && ng == 1 && gone[0] == 7 && !again.contains(bob, 7));
  // Too old: given up at the next hearing
  again.heard(ann, 1002 + ReachQueue::MAX_AGE_S + 1, 300000, seqs, &ns, gone, &ng, 4);
  CHECK(ns == 0 && ng == 1 && again.count() == 0);
}

TEST(reach_queue_full_and_damaged_files) {
  MemoryStorage disk;
  ReachQueue q;
  q.begin(&disk);
  for (int i = 0; i < ReachQueue::SIZE + 3; i++) CHECK(q.add(directConv((uint8_t)(i % 5)), (uint32_t)i, 1000u + i));
  CHECK(q.count() == ReachQueue::SIZE);
  CHECK(!q.contains(directConv(0), 0) && q.contains(directConv((ReachQueue::SIZE + 2) % 5), ReachQueue::SIZE + 2));
  // Garbage, a short file, a lying count: starts empty or keeps only valid entries, never crashes
  fuzz::Rng rng(0xBEEF);
  for (int it = 0; it < 3000; it++) {
    std::vector<uint8_t> junk(rng.next() % 600);
    for (auto& b : junk) b = (uint8_t)rng.next();
    if (it % 3 == 0 && junk.size() >= 8) { const uint32_t magic = 0x48434552; memcpy(junk.data(), &magic, 4); }
    MemoryStorage d;
    d.write(ReachQueue::PATH, 0, junk.data(), (uint32_t)junk.size());
    ReachQueue r;
    r.begin(&d);
    CHECK(r.count() <= ReachQueue::SIZE);
    uint32_t seqs[ReachQueue::SIZE], gone[ReachQueue::SIZE];
    int ns, ng;
    r.heard(directConv((uint8_t)rng.next()), rng.next(), rng.next(), seqs, &ns, gone, &ng, ReachQueue::SIZE);
    CHECK(ns >= 0 && ng >= 0 && ns + ng <= ReachQueue::SIZE);
  }
}
