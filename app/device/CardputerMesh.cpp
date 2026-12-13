#include "CardputerMesh.h"
#include <helpers/AdvertDataHelpers.h>
#include "../core/Geo.h"
#include "../core/I18n.h"
#include "../core/drivers/TimeZone.h"
#include "../core/drivers/PositionBlur.h"
#include "../core/drivers/RadioConfig.h"
#include "../core/drivers/Mentions.h"
#include "../core/drivers/SoakGuard.h"
#include <CpadvLog.h>
#if !CPADV_DEMO
#include "../core/RadioPresets.h"
#include "ContactFile.h"
#include "MessageRoute.h"
#include <CpadvDataFs.h>   // the data partition (shared with phone mode)
#include <helpers/ArduinoHelpers.h>
#include <helpers/IdentityStore.h>
#include <helpers/StaticPoolPacketManager.h>
#include <target.h>

namespace {
ArduinoMillis g_millis;
StaticPoolPacketManager g_packets(16);

constexpr const char* CONTACTS_PATH = "/contacts.cp";
constexpr const char* CHANNELS_PATH = "/channels.cp";
constexpr uint32_t CHANNELS_MAGIC = 0x31484350;   // "PCH1"
constexpr const char* PUBLIC_PSK_B64 = "izOH6cXN6mrJ5e26oRXNcg==";   // MeshCore "Public" channel

struct ChannelRecord {
  char name[32];
  uint8_t secret[32];
  uint8_t len;
};

uint32_t fnv(const void* p, size_t n, uint32_t h = 2166136261u) {
  const uint8_t* b = (const uint8_t*)p;
  for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
  return h;
}

void base64(const uint8_t* in, int len, char* out) {
  static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int o = 0;
  for (int i = 0; i < len; i += 3) {
    uint32_t v = in[i] << 16 | (i + 1 < len ? in[i + 1] << 8 : 0) | (i + 2 < len ? in[i + 2] : 0);
    out[o++] = T[(v >> 18) & 63];
    out[o++] = T[(v >> 12) & 63];
    out[o++] = i + 1 < len ? T[(v >> 6) & 63] : '=';
    out[o++] = i + 2 < len ? T[v & 63] : '=';
  }
  out[o] = 0;
}

uint32_t nowUnix() { return rtc_clock.getCurrentTime(); }
}  // namespace

CardputerMesh::CardputerMesh(mesh::Radio& radio, mesh::RNG& rng, mesh::RTCClock& rtc, SimpleMeshTables& tables,
                             DeviceSettings& settings)
    : ArchivingChatMesh(radio, g_millis, rng, rtc, g_packets, tables), _settings(settings) {
  _packets.addObserver(&_tracer);
  _packets.addObserver(&_echoes);
}

// ================================================================ startup / persistence

void CardputerMesh::begin() {
  BaseChatMesh::begin();
  loadIdentity();
  loadContacts();
  bootstrapRTCfromContacts();
  loadChannels();
  _store.begin(&_storage);
  _timers.begin(&_storage);
  _quick.begin(&_storage);
  _reach.begin(&_storage);
  _records.begin(&_storage);
  CPLOG_I("MSG", "%d conversation timer(s), %d quick reply(ies) of the user", _timers.count(), _quick.userCount());
  // Channels are listed in Messages even before their first message
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    ChannelDetails ch;
    if (getChannel(i, ch) && ch.name[0]) _store.ensure(channelKey(ch.channel), ch.name);
  }
  _store.flush();
  attachArchive(&_nodes.book());
  _nodes.begin();
  _started = true;
  syncFloods();
  CPLOG_I("MESH", "mesh ready: %d contacts, %d conversations, %d unread", getNumContacts(), _store.count(),
                _store.unreadTotal());
  CPLOG_I("MESH", "floods: path ID %u byte(s), region %s", _floods.pathHashBytes(), _floods.scoped() ? _floods.region() : "none");
}

void CardputerMesh::loadIdentity() {
  IdentityStore ids(cpadv::dataFs(), "/identity");
  if (ids.load("_main", self_id)) {
    CPLOG_I("MESH", "identity loaded, key %02x%02x%02x%02x...", self_id.pub_key[0], self_id.pub_key[1],
                  self_id.pub_key[2], self_id.pub_key[3]);
    return;
  }
  // New device: random identity from radio noise (avoid the reserved 0x00 / 0xFF hashes)
  self_id = radio_new_identity();
  for (int n = 0; n < 10 && (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF); n++) {
    self_id = radio_new_identity();
  }
  bool ok = ids.save("_main", self_id);
  CPLOG_I("MESH", "new identity created (%s), key %02x%02x%02x%02x...", ok ? "saved" : "SAVE FAILED",
                self_id.pub_key[0], self_id.pub_key[1], self_id.pub_key[2], self_id.pub_key[3]);
}

void CardputerMesh::loadContacts() {
  ContactFile file(_storage, CONTACTS_PATH);
  _positions.book().clear();
  int n = file.load([this](const ContactEntry& e) {
    if (!addContact(e.info)) return false;   // the table is full
    if (e.position.source != PositionSource::None) _positions.book().set(e.info.id.pub_key, e.position);
    return true;
  });
  _orderDirty = true;
  CPLOG_I("MESH", "%d contacts loaded (file version %d)", n, file.lastFormat());
}

void CardputerMesh::saveContacts() {
  ContactFile file(_storage, CONTACTS_PATH);
  file.begin();
  ContactsIterator it = startContactsIterator();
  ContactEntry e;
  int n = 0;
  bool ok = true;
  while (ok && it.hasNext(this, e.info)) {
    e.position = _positions.book().get(e.info.id.pub_key);
    ok = file.add(e);
    n++;
  }
  ok = ok && file.commit();
  if (!ok) { CPLOG_E("MESH", "cannot save contacts: the previous list is kept"); return; }
  _contactsDirty = false;
  CPLOG_I("MESH", "%d contacts saved", n);
}

bool CardputerMesh::addChannelSecret(const char* name, const uint8_t* secret, int len) {
  char b64[48];
  base64(secret, len, b64);
  return addChannel(name, b64) != nullptr;
}

void CardputerMesh::loadChannels() {
  addChannel("Public", PUBLIC_PSK_B64);
  File f = cpadv::dataFs().openIfExists(CHANNELS_PATH);
  if (!f) return;
  uint32_t magic = 0;
  if (f.read((uint8_t*)&magic, 4) == 4 && magic == CHANNELS_MAGIC) {
    ChannelRecord r;
    while (f.read((uint8_t*)&r, sizeof(r)) == sizeof(r)) {
      r.name[sizeof(r.name) - 1] = 0;
      if (r.len == 16 || r.len == 32) addChannelSecret(r.name, r.secret, r.len);
    }
  }
  f.close();
}

void CardputerMesh::saveChannels() {
  File f = cpadv::dataFs().open(CHANNELS_PATH, "w");
  if (!f) return;
  f.write((const uint8_t*)&CHANNELS_MAGIC, 4);
  for (int i = 1; i < MAX_GROUP_CHANNELS; i++) {   // slot 0 = Public, always re-created
    ChannelDetails ch;
    if (!getChannel(i, ch) || !ch.name[0]) continue;
    ChannelRecord r;
    memset(&r, 0, sizeof(r));
    memcpy(r.name, ch.name, sizeof(r.name));
    memcpy(r.secret, ch.channel.secret, sizeof(r.secret));
    r.len = 16;   // hashtag channels use 128-bit keys
    f.write((const uint8_t*)&r, sizeof(r));
  }
  f.close();
}

// ================================================================ keys and lookups

ConvKey CardputerMesh::directKey(const uint8_t* pubKey) {
  ConvKey k;
  k.kind = ConvKey::DIRECT;
  memcpy(k.id, pubKey, sizeof(k.id));
  return k;
}

ConvKey CardputerMesh::channelKey(const mesh::GroupChannel& ch) {
  ConvKey k;
  k.kind = ConvKey::CHANNEL;
  uint32_t a = fnv(ch.secret, sizeof(ch.secret)), b = fnv(ch.secret, sizeof(ch.secret), a);
  memcpy(k.id, &a, 4);
  memcpy(k.id + 4, &b, 2);
  return k;
}

ContactInfo* CardputerMesh::contactFor(const ConvKey& key) {
  if (key.kind != ConvKey::DIRECT) return nullptr;
  return lookupContactByPubKey(key.id, sizeof(key.id));
}

ContactInfo* CardputerMesh::contactOrArchived(const ConvKey& key) {
  if (ContactInfo* c = contactFor(key)) return c;
  if (key.kind != ConvKey::DIRECT) return nullptr;
  ContactInfo* c = bringBack(key.id, sizeof(key.id));
  if (!c) CPLOG_W("MESH", "conversation %02x%02x%02x: no contact, and not in the archive", key.id[0], key.id[1], key.id[2]);
  return c;
}

int CardputerMesh::lastRssi() const { return (int)radio_driver.getLastRSSI(); }

int CardputerMesh::archiveCandidates() const { return getCpuFrequencyMhz() >= 160 ? 8 : 4; }

void CardputerMesh::onBroughtBack(const ContactInfo& c) {
  _orderDirty = true;
  _matchCache.clear();
  markContactsDirty();
  _store.rename(directKey(c.id.pub_key), c.name);
  CPLOG_I("MESH", "%s back from the archive into the contacts (%d/%d)", c.name, getNumContacts(), MAX_CONTACTS);
}

int CardputerMesh::channelIndexFor(const ConvKey& key) {
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    ChannelDetails ch;
    if (getChannel(i, ch) && ch.name[0] && channelKey(ch.channel) == key) return i;
  }
  return -1;
}

void CardputerMesh::toView(const ContactInfo& c, ContactView& out) {
  out = ContactView{};
  out.key = directKey(c.id.pub_key);
  memcpy(out.pubKey, c.id.pub_key, sizeof(out.pubKey));
  memcpy(out.name, c.name, sizeof(out.name));
  out.name[sizeof(out.name) - 1] = 0;
  out.type = c.type;
  out.favourite = c.isFav();
  out.hops = c.out_path_len == OUT_PATH_UNKNOWN ? -1 : (int8_t)(c.out_path_len & 63);
  if (out.hops >= 0) out.route.set(PATH_PLANNED, c.out_path_len, c.out_path);
  out.lastHeard = c.lastmod;
  out.hasPos = c.gps_lat != 0 || c.gps_lon != 0;
  const PositionBook::Meta pos = _positions.meta(c);
  out.posTime = pos.time;
  out.posSource = (uint8_t)pos.source;
  out.latE6 = c.gps_lat;
  out.lonE6 = c.gps_lon;
}

// ================================================================ contacts (UI)

void CardputerMesh::rebuildContactOrder() {
  _orderCount = 0;
  ContactInfo c;
  // Sort keys only (fav, lastmod): copying ContactInfo during the sort would be expensive
  static uint32_t keys[MAX_CONTACTS];
  for (int idx = MAX_ANON_CONTACTS; idx < getTotalContactSlots() && _orderCount < MAX_CONTACTS; idx++) {
    if (!getContactByIdx(idx, c) || c.type == 0) continue;
    _order[_orderCount] = idx;
    // favourites first (top bit), then most recent lastmod
    keys[_orderCount] = (c.isFav() ? 0x80000000u : 0) | ((c.lastmod >> 1) & 0x7FFFFFFFu);
    _orderCount++;
  }
  for (int i = 1; i < _orderCount; i++) {
    uint16_t o = _order[i];
    uint32_t k = keys[i];
    int j = i - 1;
    while (j >= 0 && keys[j] < k) { keys[j + 1] = keys[j]; _order[j + 1] = _order[j]; j--; }
    keys[j + 1] = k;
    _order[j + 1] = o;
  }
  _orderDirty = false;
}

bool CardputerMesh::contactAt(int i, ContactView& out) {
  if (_orderDirty) rebuildContactOrder();
  if (i < 0 || i >= _orderCount) return false;
  ContactInfo c;
  if (!getContactByIdx(_order[i], c)) return false;
  toView(c, out);
  return true;
}

bool CardputerMesh::findContact(const ConvKey& key, ContactView& out) {
  if (ContactInfo* c = contactFor(key)) {
    toView(*c, out);
    return true;
  }
  // Not in the table: the archive still knows its name and position (a conversation whose contact left, a repeater)
  if (key.kind != ConvKey::DIRECT || !archive()) return false;
  NodeRecord r;
  if (archive()->findByHash(key.id, sizeof(key.id), NodeArchive::ALL_TYPES, &r, 1) != 1) return false;
  out = ContactView{};
  out.key = key;
  memcpy(out.pubKey, r.pubKey, sizeof(out.pubKey));
  memcpy(out.name, r.name, sizeof(out.name));
  out.name[sizeof(out.name) - 1] = 0;
  out.type = r.type;
  out.favourite = r.has(NodeRecord::Favourite);
  out.hops = -1;
  out.lastHeard = r.lastHeard;
  out.hasPos = r.hasPos();
  out.latE6 = r.latE6;
  out.lonE6 = r.lonE6;
  out.posTime = r.posTime;
  out.posSource = r.posSource;
  return true;
}

int CardputerMesh::findNodes(const uint8_t* hash, int bytes, bool relaysOnly, NodeMatch* out, int max) {
  if (!archive() || bytes < 1) return -1;
  const uint32_t now = millis();
  int count = 0;
  if (_matchCache.get(hash, bytes, relaysOnly, now, out, max, count)) return count;
  static constexpr int MAXN = NodeMatchCache::PER;
  NodeMatch found[MAXN];
  int n = 0;
  auto add = [&](const ConvKey& k, const char* name, uint8_t type, bool hasPos, int32_t lat, int32_t lon) {
    for (int i = 0; i < n && i < MAXN; i++) {
      if (found[i].key == k) return;   // in the table and in the archive: once
    }
    if (n < MAXN) {
      NodeMatch& m = found[n];
      m.key = k;
      utf8Copy(m.name, sizeof(m.name), name);
      m.type = type;
      m.hasPos = hasPos;
      m.latE6 = lat;
      m.lonE6 = lon;
    }
    n++;
  };
  // The table first (its positions are the newest: MESSAGING-11), then the archive
  ContactInfo c;
  for (int idx = MAX_ANON_CONTACTS; idx < getTotalContactSlots(); idx++) {
    if (!getContactByIdx(idx, c) || c.type == 0 || memcmp(c.id.pub_key, hash, (size_t)bytes) != 0) continue;
    if (relaysOnly && c.type != ADV_TYPE_REPEATER && c.type != ADV_TYPE_ROOM) continue;
    add(directKey(c.id.pub_key), c.name, c.type, c.gps_lat || c.gps_lon, c.gps_lat, c.gps_lon);
  }
  const uint8_t mask = relaysOnly ? (uint8_t)(NodeArchive::typeBit(ADV_TYPE_REPEATER) | NodeArchive::typeBit(ADV_TYPE_ROOM))
                                  : NodeArchive::ALL_TYPES;
  NodeRecord recs[MAXN];
  const int total = archive()->findByHash(hash, bytes, mask, recs, MAXN);
  int beyond = total > MAXN ? total - MAXN : 0;   // archive matches not copied: counted, assumed not in the table
  for (int i = 0; i < total && i < MAXN; i++) {
    add(directKey(recs[i].pubKey), recs[i].name, recs[i].type, recs[i].hasPos(), recs[i].latE6, recs[i].lonE6);
  }
  const int matches = n + beyond;
  _matchCache.put(hash, bytes, relaysOnly, now, found, matches);
  for (int i = 0; out && i < n && i < MAXN && i < max; i++) out[i] = found[i];
  return matches;
}

bool CardputerMesh::setFavourite(const ConvKey& key, bool fav) {
  if (soak::refuse("favourite")) return false;
  ContactInfo* c = contactFor(key);
  if (!c) return false;
  if (fav) c->flags |= 0x01; else c->flags &= ~0x01;
  if (archive()) archive()->markFlags(c->id.pub_key, fav ? NodeRecord::Favourite : 0, fav ? 0 : NodeRecord::Favourite, millis());
  _orderDirty = true;
  saveContacts();   // explicit user action: save now
  return true;
}

bool CardputerMesh::removeContact(const ConvKey& key) {
  if (soak::refuse("remove contact")) return false;
  ContactInfo* c = contactFor(key);
  if (!c) return false;
  _positions.book().remove(c->id.pub_key);
  if (archive()) archive()->forget(c->id.pub_key, millis());   // the user removed it: forgotten until heard again
  _matchCache.clear();
  bool ok = BaseChatMesh::removeContact(*c);
  _orderDirty = true;
  saveContacts();
  return ok;
}

bool CardputerMesh::resetPath(const ConvKey& key) {
  if (soak::refuse("reset path")) return false;
  ContactInfo* c = contactFor(key);
  if (!c) return false;
  resetPathTo(*c);
  saveContacts();
  return true;
}

bool CardputerMesh::sendAdvert(bool flood, bool withPosition) {
  if (soak::refuse("advert")) return false;
  if (!_started) return false;
  bool pos = withPosition && _gps && _gps->state().valid;
  double lat = pos ? _gps->state().lat : 0, lon = pos ? _gps->state().lon : 0;
  if (pos) PositionBlur::apply(_settings.get(), lat, lon);   // SECURITY-8
  mesh::Packet* pkt = pos ? createSelfAdvert(selfName(), lat, lon) : createSelfAdvert(selfName());
  if (!pkt) return false;
  if (flood) _echoes.expect(EchoTracker::Tag());   // its echoes say how far it went
  if (flood) { syncFloods(); _floods.send(*this, pkt); }
  else sendZeroHop(pkt);
  if (pos) CPLOG_I("MESH", "advert sent (%s) as '%s' at %.5f, %.5f (precision: %s)", flood ? "flood" : "zero hop",
                   selfName(), lat, lon, PositionBlur::name(_settings.get().positionBlur));
  else CPLOG_I("MESH", "advert sent (%s) as '%s'", flood ? "flood" : "zero hop", selfName());
  return true;
}

// ================================================================ how floods leave this node (RADIO-9, RADIO-10)

void CardputerMesh::syncFloods() {
  const UiSettings& s = _settings.get();
  _floods.configure(s.pathHashBytes, s.region);
}

// Everything BaseChatMesh floods (messages, ACKs, returned paths) arrives here
void CardputerMesh::sendFloodScoped(const ContactInfo&, mesh::Packet* pkt, uint32_t delay_millis) {
  syncFloods();
  _floods.send(*this, pkt, delay_millis);
}

void CardputerMesh::sendFloodScoped(const mesh::GroupChannel&, mesh::Packet* pkt, uint32_t delay_millis) {
  syncFloods();
  _floods.send(*this, pkt, delay_millis);
}

// ================================================================ packet log (RADIO-6), airtime (RADIO-4)

void CardputerMesh::recordPacket(const mesh::Packet& p, int len, bool tx) {
  syncFloods();     // the region may have just changed: packets are compared with the current one
  PacketLog::Frame f;
  f.header = p.header;
  f.pathLen = (uint8_t)p.path_len;
  f.path = p.path;
  f.payload = p.payload;
  f.payloadLen = p.payload_len;
  f.transportCode = p.transport_codes[0];
  f.rawLen = len;
  f.snr = tx ? 0 : p.getSNR();
  f.rssi = tx ? 0 : radio_driver.getLastRSSI();
  f.ms = millis();
  f.unixTime = nowUnix();
  f.tx = tx;
  f.ourRegion = _floods.isOurRegion(p);
  _packets.add(f);
}

void CardputerMesh::logRx(mesh::Packet* packet, int len, float) { recordPacket(*packet, len, false); }
void CardputerMesh::logTx(mesh::Packet* packet, int len) { recordPacket(*packet, len, true); }

bool CardputerMesh::setPacketCapture(bool on) {
  if (on) return _capture.start(_packets);
  _capture.stop(_packets);
  return true;
}

void CardputerMesh::checkAirtime(uint32_t now) {
  if (now - _lastAirtimeCheck < 1000) return;
  _lastAirtimeCheck = now;
  checkContactCapacity();      // once a second, with the airtime
  _airtime.update((uint32_t)getTotalAirTime(), now);
  float limit = radioStats().txAirLimitPercent;
  AirtimeMeter::Alert alert = _airtime.pollAlert(limit);
  if (alert == AirtimeMeter::Alert::None) return;
  char text[32];
  snprintf(text, sizeof(text), "%.1f %% / %g %%", _airtime.percent(), limit);
  pushEvent(MeshEvent::AIRTIME, ConvKey(), "", text);
  CPLOG_W("MESH", "airtime %s the limit: %s over the last hour", alert == AirtimeMeter::Alert::Over ? "over" : "near", text);
}

// ================================================================ nearby repeaters (RADIO-8)

// ================================================================ telemetry (batch B1, as the companion)

uint8_t CardputerMesh::onContactRequest(const ContactInfo& contact, uint32_t senderTimestamp, const uint8_t* data,
                                        uint8_t len, uint8_t* reply) {
  if (len < 1 || data[0] != telemetry::REQ_TYPE) return 0;
  const UiSettings& s = _settings.get();
  telemetry::Self me;
  me.batteryMv = board.getBattMilliVolts();
  me.mcuTempC = board.getMCUTemperature();
  me.hasPos = s.shareLocation && _gps && _gps->state().valid;
  if (me.hasPos) {
    me.lat = _gps->state().lat;
    me.lon = _gps->state().lon;
    me.altM = _gps->state().altM;
    PositionBlur::apply(s, me.lat, me.lon);   // SECURITY-8: the same precision as our adverts
  }
  uint8_t granted = 0;
  const size_t n = telemetry::answerRequest(data, len, senderTimestamp, s.telemetryMode, contact.isFav(),
                                            s.shareLocation, me, reply, 4 + 64, &granted);
  if (!n) {
    CPLOG_I("TELEM", "%s asked for our telemetry: not answered (Settings > Telemetry to: %s)", contact.name,
            telemetry::modeName(s.telemetryMode));
    return 0;
  }
  CPLOG_I("TELEM", "%s asked for our telemetry: answered, %u bytes (battery, temperature%s)", contact.name,
          (unsigned)n, (granted & telemetry::PERM_LOCATION) && me.hasPos ? ", position" : "");
  return (uint8_t)n;
}

void CardputerMesh::onContactResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) {
  if (len < 4) return;
  uint32_t tag;
  memcpy(&tag, data, 4);
  // A login answer starts with the repeater's clock, not our tag: matched by its sender
  if (_admin.onLogin(contact.id.pub_key, data + 4, len - 4, millis())) {
    CPLOG_I("ADMIN", "logged in to %s (%s)", contact.name, _admin.admin() ? "admin" : "guest");
    return;
  }
  if (_admin.onResponse(contact.id.pub_key, tag, data + 4, len - 4, millis())) {
    CPLOG_I("ADMIN", "answer from %s: %u bytes", contact.name, (unsigned)(len - 4));
    return;
  }
  if (_telemetry.onResponse(tag, data + 4, len - 4, millis(), radio_driver.getLastSNR())) {   // the answer just heard
    CPLOG_I("TELEM", "telemetry of %s: %u bytes after %u ms", contact.name, (unsigned)(len - 4),
            (unsigned)_telemetry.elapsedMs(millis()));
  } else {
    CPLOG_D("TELEM", "response from %s (%u bytes) matches no request of ours", contact.name, (unsigned)len);
  }
}

bool CardputerMesh::requestTelemetry(const ConvKey& key) {
  if (soak::refuse("telemetry request")) return false;
  if (!_started) return false;
  ContactInfo* c = contactFor(key);
  if (!c) return false;
  uint32_t tag = 0, est = 0;
  const int r = sendRequest(*c, telemetry::REQ_TYPE, tag, est);
  if (r == MSG_SEND_FAILED) {
    CPLOG_W("TELEM", "telemetry request to %s: could not send (no packet free?)", c->name);
    return false;
  }
  _telemetry.start(key, tag, millis(), est);
  CPLOG_I("TELEM", "telemetry asked from %s (%s), waiting up to %u ms", c->name,
          r == MSG_SEND_SENT_FLOOD ? "flood" : "direct", (unsigned)_telemetry.timeoutMs());
  return true;
}

// ================================================================ trace route (MESSAGING-5, batch B2)

// ================================================================ sharing as QR codes (MESSAGING-1 / -2, B3)

// ================================================================ repeater administration (MESSAGING-4, batch C)

bool CardputerMesh::adminLogin(const ConvKey& node, const char* password) {
  if (soak::refuse("repeater login")) return false;
  if (!_started || node.kind != ConvKey::DIRECT) return false;
  ContactInfo* c = contactFor(node);
  if (!c) c = bringBack(node.id, sizeof(node.id));   // repeaters live in the archive: MeshCore needs it in the table
  if (!c) {
    CPLOG_W("ADMIN", "login: node %02x%02x%02x not found (or the table is full of favourites)", node.id[0], node.id[1],
            node.id[2]);
    return false;
  }
  uint32_t est = 0;
  if (sendLogin(*c, password ? password : "", est) == MSG_SEND_FAILED) {
    CPLOG_W("ADMIN", "login to %s: could not send", c->name);
    return false;
  }
  _admin.begin(c->id.pub_key, millis(), est);
  _adminContact = c;
  CPLOG_I("ADMIN", "login sent to %s (%s password), waiting up to %u ms", c->name, password && *password ? "with" : "blank",
          (unsigned)repadmin::Session::timeoutFor(est));
  return true;
}

bool CardputerMesh::adminAsk(uint8_t what) {
  if (soak::refuse("repeater request")) return false;
  ContactInfo* c = _adminContact && _admin.state() == repadmin::Session::State::Ready
                       ? lookupContactByPubKey(_admin.key(), 6) : nullptr;
  if (!c) return false;
  uint32_t tag = 0, est = 0;
  int r;
  const auto ask = (repadmin::Session::Ask)what;
  if (ask == repadmin::Session::Ask::Status) {
    r = sendRequest(*c, repadmin::REQ_STATUS, tag, est);
  } else if (ask == repadmin::Session::Ask::Neighbours) {
    uint8_t req[16];
    uint32_t rnd;
    getRNG()->random((uint8_t*)&rnd, 4);
    const size_t n = repadmin::buildNeighboursRequest(repadmin::Session::MAX_NEIGHBOURS, 0, rnd, req, sizeof(req));
    r = sendRequest(*c, req, (uint8_t)n, tag, est);
  } else {
    return false;
  }
  if (r == MSG_SEND_FAILED) return false;
  _admin.asked(ask, tag, millis(), est);
  CPLOG_I("ADMIN", "%s asked from %s", ask == repadmin::Session::Ask::Status ? "status" : "neighbours", c->name);
  return true;
}

bool CardputerMesh::adminCommand(const char* cli) {
  if (soak::refuse("repeater command")) return false;
  ContactInfo* c = _adminContact && _admin.state() == repadmin::Session::State::Ready
                       ? lookupContactByPubKey(_admin.key(), 6) : nullptr;
  if (!c || !cli || !*cli) return false;
  uint32_t est = 0;
  if (sendCommandData(*c, getRTCClock()->getCurrentTimeUnique(), 0, TXT_TYPE_CLI_DATA, cli, est) == MSG_SEND_FAILED) return false;
  _admin.asked(repadmin::Session::Ask::Command, 0, millis(), est);
  CPLOG_I("ADMIN", "command '%s' sent to %s", cli, c->name);
  return true;
}

void CardputerMesh::onCommandDataRecv(const ContactInfo& contact, mesh::Packet*, uint32_t, const char* text) {
  if (_admin.onText(contact.id.pub_key, text, millis())) CPLOG_I("ADMIN", "%s answered: %s", contact.name, text);
}

bool CardputerMesh::selfPublicKey(uint8_t* out32) {
  if (!out32) return false;
  memcpy(out32, self_id.pub_key, 32);
  return true;
}

bool CardputerMesh::channelSecret(const ConvKey& key, char* name, size_t n, uint8_t* secret16) {
  const int idx = channelIndexFor(key);
  ChannelDetails ch;
  if (idx < 0 || !getChannel(idx, ch)) return false;
  if (name && n) snprintf(name, n, "%s", ch.name);
  memcpy(secret16, ch.channel.secret, 16);   // 128-bit channel keys, as the app shares them
  return true;
}

bool CardputerMesh::startTrace(const ConvKey& key) {
  if (soak::refuse("trace")) return false;
  if (!_started) return false;
  ContactInfo* c = contactFor(key);
  if (!c || c->out_path_len == OUT_PATH_UNKNOWN) return false;
  PathView route(c->out_path_len, c->out_path, sizeof(c->out_path));
  const uint8_t code = traceroute::sizeCode(route.hashBytes());
  uint8_t ids[64];
  const size_t n = traceroute::buildPath(route, code, ids, sizeof(ids));
  if (!n) return false;   // a direct neighbour: no repeater to trace
  uint32_t tag;
  getRNG()->random((uint8_t*)&tag, sizeof(tag));
  mesh::Packet* pkt = createTrace(tag, 0, code);
  if (!pkt) {
    CPLOG_W("TRACE", "trace to %s: no packet free", c->name);
    return false;
  }
  sendDirect(pkt, ids, (uint8_t)n);
  const uint32_t air = _radio->getEstAirtimeFor(pkt->payload_len + 2 + (int)(n / traceroute::idBytes(code)));
  _trace.start(c->id.pub_key, tag, millis(), calcDirectTimeoutMillisFor(air, (uint8_t)(n / traceroute::idBytes(code))));
  CPLOG_I("TRACE", "trace to %s: %u repeater ID(s) of %d byte(s) out and back, waiting up to %u ms", c->name,
          (unsigned)(n / traceroute::idBytes(code)), traceroute::idBytes(code), (unsigned)_trace.timeoutMs());
  return true;
}

bool CardputerMesh::probeRepeater(const ConvKey& node) {
  if (soak::refuse("probe")) return false;
  if (!_started || node.kind != ConvKey::DIRECT) return false;
  const uint8_t code = traceroute::sizeCode(_settings.get().pathHashBytes);
  const int id = traceroute::idBytes(code);
  uint32_t tag;
  getRNG()->random((uint8_t*)&tag, sizeof(tag));
  mesh::Packet* pkt = createTrace(tag, 0, code);
  if (!pkt) return false;
  sendDirect(pkt, node.id, (uint8_t)id);   // through it alone: it adds how it heard us, we hear its answer
  const uint32_t air = _radio->getEstAirtimeFor(pkt->payload_len + 3);
  _trace.start(node.id, tag, millis(), calcDirectTimeoutMillisFor(air, 1));
  CPLOG_I("TRACE", "probe of %02x%02x%02x (%d-byte ID)", node.id[0], node.id[1], node.id[2], id);
  return true;
}

void CardputerMesh::onTraceRecv(mesh::Packet* pkt, uint32_t tag, uint32_t, uint8_t flags, const uint8_t* snrs,
                                const uint8_t* hashes, uint8_t hashLen) {
  traceroute::Result r;
  if (!traceroute::parse(snrs, pkt->path_len, hashes, hashLen, flags, pkt->getSNR(), r)) {
    CPLOG_D("TRACE", "trace heard (%u IDs, %u SNRs): not a shape of ours", (unsigned)hashLen, (unsigned)pkt->path_len);
    return;
  }
  if (_trace.onTrace(tag, r, millis())) {
    CPLOG_I("TRACE", "trace back after %u ms: %d links, weakest %.2f dB", (unsigned)_trace.elapsedMs(millis()),
            r.count, r.worstSnr());
  }
}

bool CardputerMesh::startDiscovery() {
  if (soak::refuse("discovery")) return false;
  uint32_t now = millis();
  if (!_started || !_discovery.canStart(now)) return false;
  uint32_t tag;
  getRNG()->random((uint8_t*)&tag, sizeof(tag));
  _discovery.start(tag, now);
  uint8_t req[NodeDiscovery::REQUEST_LEN];
  _discovery.buildRequest(req);
  mesh::Packet* pkt = createControlData(req, sizeof(req));
  if (!pkt) {
    CPLOG_W("MESH", "discover: no free packet");
    return false;
  }
  sendZeroHop(pkt);
  CPLOG_I("MESH", "discover: request sent (zero hop), %d repeaters known", _discovery.count());
  return true;
}

void CardputerMesh::onControlDataRecv(mesh::Packet* packet) {
  float rssi = radio_driver.getLastRSSI();
  if (!_discovery.accept(packet->payload, packet->payload_len, packet->getSNR(), rssi, millis())) return;
  const uint8_t* id = &packet->payload[6];
  CPLOG_I("MESH", "discover: repeater %02x%02x%02x%02x, it heard us at %.1f dB, we heard it at %.1f dB (%.0f dBm)", id[0],
          id[1], id[2], id[3], (int8_t)packet->payload[1] / 4.0f, packet->getSNR(), rssi);
}

// ================================================================ channels (UI)

bool CardputerMesh::joinChannel(const char* name) {
  if (soak::refuse("join channel")) return false;
  if (!name || !*name) return false;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    ChannelDetails ch;
    if (getChannel(i, ch) && strcmp(ch.name, name) == 0) return true;   // already joined
  }
  // Hashtag channel: key = first 16 bytes of SHA-256 of the name (with the '#')
  uint8_t secret[32];
  mesh::Utils::sha256(secret, 16, (const uint8_t*)name, strlen(name));
  if (!addChannelSecret(name, secret, 16)) return false;
  saveChannels();
  int idx = -1;
  for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
    ChannelDetails ch;
    if (getChannel(i, ch) && strcmp(ch.name, name) == 0) idx = i;
  }
  ChannelDetails ch;
  if (idx >= 0 && getChannel(idx, ch)) _store.ensure(channelKey(ch.channel), name);
  CPLOG_I("MESH", "joined channel %s", name);
  return true;
}

bool CardputerMesh::leaveChannel(const ConvKey& key) {
  if (soak::refuse("leave channel")) return false;
  int idx = channelIndexFor(key);
  if (idx <= 0) return false;   // Public (slot 0) cannot be left
  ChannelDetails empty;
  memset(&empty, 0, sizeof(empty));
  setChannel(idx, empty);       // empty name = slot ignored by the mesh
  saveChannels();
  _store.remove(key);
  return true;
}

int CardputerMesh::maxTextLen(const ConvKey& to) {
  if (to.kind == ConvKey::CHANNEL) return MAX_TEXT_LEN - (int)strlen(selfName()) - 2;   // "name: " prefix
  return MAX_TEXT_LEN;
}

// ================================================================ sending

bool CardputerMesh::transmit(Pending& p, StoredMsg& m, ContactInfo& c) {
  uint32_t ack = 0, timeout = 0;
  int rc = sendMessage(c, p.ts, p.attempts, m.text, ack, timeout);
  if (rc == MSG_SEND_FAILED) return false;
  p.acks[p.attempts] = ack;
  p.attempts++;
  p.deadline = millis() + timeout + 1000;
  m.attempt = p.attempts;
  m.ackTag = ack;
  m.state = rc == MSG_SEND_SENT_DIRECT ? MSG_SENT_DIRECT : MSG_SENT_FLOOD;
  MessageRoute::sending(m, rc == MSG_SEND_SENT_DIRECT, c);
  CPLOG_I("MESH", "msg to %s attempt %u (%s), ack %08x, timeout %u ms", c.name, p.attempts,
                rc == MSG_SEND_SENT_DIRECT ? "direct" : "flood", (unsigned)ack, (unsigned)timeout);
  return true;
}

bool CardputerMesh::sendText(const ConvKey& to, const char* text) {
  if (soak::refuse("send message")) return false;
  if (!_started || !text || !*text) return false;
  StoredMsg m;
  m.ts = nowUnix();
  m.outgoing = 1;
  utf8Copy(m.text, (size_t)maxTextLen(to) + 1, text);

  if (to.kind == ConvKey::CHANNEL) {
    int idx = channelIndexFor(to);
    ChannelDetails ch;
    if (idx < 0 || !getChannel(idx, ch)) return false;
    EchoTracker::Tag echo;                 // the packet about to leave is this message (its sequence: the next one)
    echo.key = to;
    echo.seq = _store.total(to);
    _echoes.expect(echo);
    if (!sendGroupMessage(m.ts, ch.channel, selfName(), m.text, strlen(m.text))) return false;
    m.state = MSG_CHANNEL_SENT;
    return _store.append(to, ch.name, m, false) >= 0;
  }

  ContactInfo* c = contactOrArchived(to);   // its contact may have left the table: the archive brings it back
  if (!c) return false;
  Pending* p = nullptr;
  for (auto& e : _pending) if (!e.used) { p = &e; break; }
  if (!p) {   // all slots busy: give up on the oldest
    p = &_pending[0];
    for (auto& e : _pending) if ((int32_t)(e.deadline - p->deadline) < 0) p = &e;
  }
  *p = Pending{};
  p->key = to;
  p->ts = m.ts;
  if (!transmit(*p, m, *c)) return false;
  int32_t seq = _store.append(to, c->name, m, false);
  if (seq < 0) return false;
  p->seq = seq;
  p->used = true;
  return true;
}

// MESSAGING-17: a contact was heard; its waiting messages go again (fresh timestamp: the earlier packets were seen)
void CardputerMesh::reachHeard(const ConvKey& key) {
  if (!_reach.count(key)) return;
  uint32_t seqs[ReachQueue::SIZE], gone[ReachQueue::SIZE];
  int ns = 0, ng = 0;
  _reach.heard(key, nowUnix(), millis(), seqs, &ns, gone, &ng, ReachQueue::SIZE);
  for (int i = 0; i < ng; i++) {
    StoredMsg m;
    if (_store.read(key, gone[i], m) && m.state == MSG_WAITING) {
      m.state = MSG_FAILED;
      _store.update(key, gone[i], m);
    }
  }
  for (int i = 0; i < ns; i++) {
    if (!resendStored(key, seqs[i])) _reach.remove(key, seqs[i]);
  }
}

bool CardputerMesh::resendStored(const ConvKey& key, uint32_t seq) {
  if (soak::refuse("send again")) return false;
  StoredMsg m;
  if (!_store.read(key, seq, m) || !m.outgoing || m.state != MSG_WAITING) return false;
  ContactInfo* c = contactOrArchived(key);
  if (!c) return false;
  Pending* p = nullptr;
  for (auto& e : _pending) if (!e.used) { p = &e; break; }
  if (!p) return false;   // all slots busy: the next hearing will do
  *p = Pending{};
  p->key = key;
  p->seq = seq;
  p->ts = getRTCClock()->getCurrentTimeUnique();
  m.attempt = 0;
  if (!transmit(*p, m, *c)) return false;
  _store.update(key, seq, m);
  p->used = true;
  CPLOG_I("MESH", "%s heard: message %u sent again", c->name, (unsigned)seq);
  return true;
}

void CardputerMesh::checkPending() {
  uint32_t now = millis();
  for (auto& p : _pending) {
    if (!p.used || (int32_t)(now - p.deadline) < 0) continue;
    StoredMsg m;
    ContactInfo* c = contactOrArchived(p.key);
    if (!c || !_store.read(p.key, p.seq, m)) { p.used = false; continue; }
    if (p.attempts < MAX_ATTEMPTS) {
      if (p.attempts == MAX_ATTEMPTS - 1) resetPathTo(*c);   // last try: flood, the path may be stale
      if (!transmit(p, m, *c)) p.deadline = now + 2000;     // radio busy: try again shortly
      _store.update(p.key, p.seq, m);
    } else {
      // MESSAGING-17: it waits for its contact to be heard again, until its resends are spent
      const bool wait = _reach.add(p.key, p.seq, nowUnix());
      m.state = wait ? MSG_WAITING : MSG_FAILED;
      if (!wait) _reach.remove(p.key, p.seq);
      _store.update(p.key, p.seq, m);
      pushEvent(wait ? MeshEvent::WAITING : MeshEvent::FAILED, p.key, c->name, m.text);
      CPLOG_I("MESH", "msg to %s %s after %u attempts", c->name, wait ? "WAITING (sent again when heard)" : "FAILED",
              p.attempts);
      p.used = false;
    }
  }
}

ContactInfo* CardputerMesh::processAck(const uint8_t* data) {
  uint32_t ack;
  memcpy(&ack, data, 4);
  for (auto& p : _pending) {
    if (!p.used) continue;
    for (int i = 0; i < p.attempts; i++) {
      if (p.acks[i] != ack) continue;
      StoredMsg m;
      ContactInfo* c = contactFor(p.key);
      if (_store.read(p.key, p.seq, m)) {
        m.state = MSG_DELIVERED;
        _store.update(p.key, p.seq, m);
        _reach.remove(p.key, p.seq);
        pushEvent(MeshEvent::DELIVERED, p.key, c ? c->name : "", m.text);
      }
      CPLOG_I("MESH", "ACK %08x (%s)", (unsigned)ack, c ? c->name : "?");
      p.used = false;
      return c;
    }
  }
  return nullptr;
}

uint32_t CardputerMesh::calcFloodTimeoutMillisFor(uint32_t airtime) const {
  return 500 + (uint32_t)(16.0f * airtime);
}

uint32_t CardputerMesh::calcDirectTimeoutMillisFor(uint32_t airtime, uint8_t path_len) const {
  uint8_t hops = path_len & 63;
  return 500 + (uint32_t)((airtime * 6.0f + 250) * (hops + 1));
}

// ================================================================ receiving

bool CardputerMesh::isDuplicate(const uint8_t* prefix, uint32_t ts, const char* text) {
  // The sender retries with the same timestamp when our ACK got lost: show the message once.
  uint32_t key = fnv(prefix, 4, ts);
  uint32_t hash = fnv(text, strlen(text));
  for (auto& d : _dedup) if (d.key == key && d.hash == hash) return true;
  _dedup[_dedupPos] = {key, hash};
  _dedupPos = (_dedupPos + 1) % DEDUP;
  return false;
}

void CardputerMesh::storeIncoming(const ContactInfo& from, mesh::Packet* pkt, uint32_t senderTs, const char* text) {
  if (isDuplicate(from.id.pub_key, senderTs, text)) return;
  ConvKey k = directKey(from.id.pub_key);
  StoredMsg m;
  m.ts = nowUnix();
  m.state = MSG_RECEIVED;
  m.rssi = (int16_t)radio_driver.getLastRSSI();
  MessageRoute::received(m, *pkt, from);
  utf8Copy(m.text, sizeof(m.text), text);
  _store.append(k, from.name, m, true);
  pushEvent(MeshEvent::MESSAGE, k, from.name, m.text);
  CPLOG_I("MESH", "msg from %s (%s, snr %.1f)", from.name, pkt->isRouteFlood() ? "flood" : "direct",
                pkt->getSNR());
}

void CardputerMesh::onMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t ts, const char* text) {
  storeIncoming(contact, pkt, ts, text);
  reachHeard(directKey(contact.id.pub_key));   // MESSAGING-17: it is reachable again
  // A direct message is authenticated: its position may update the contact (never a channel message, never a room
  // post, whose sender is someone else)
  ContactInfo* c = contactFor(directKey(contact.id.pub_key));
  bool found = false;
  if (!c) return;
  if (_positions.fromMessage(*c, text, ts, found)) {
    markContactsDirty();
    CPLOG_I("MESH", "position of %s updated from a message: %.5f, %.5f", c->name, c->gps_lat / 1e6, c->gps_lon / 1e6);
  } else if (found) {
    CPLOG_I("MESH", "position in a message from %s ignored: older than the one known", c->name);
  }
}

void CardputerMesh::markContactsDirty() {
  _orderDirty = true;
  if (!_contactsDirty) _contactsDirtySince = millis();
  _contactsDirty = true;
}


void CardputerMesh::onSignedMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t ts,
                                        const uint8_t*, const char* text) {
  storeIncoming(contact, pkt, ts, text);   // room server posts
}

void CardputerMesh::onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t ts,
                                         const char* text) {
  int idx = findChannelIdx(channel);
  ChannelDetails ch;
  if (idx < 0 || !getChannel(idx, ch)) return;
  ConvKey k = channelKey(ch.channel);
  StoredMsg m;
  m.ts = nowUnix();
  m.state = MSG_RECEIVED;
  m.rssi = (int16_t)radio_driver.getLastRSSI();
  MessageRoute::receivedOnChannel(m, *pkt);
  // "sender: message"
  const char* sep = strstr(text, ": ");
  if (sep && sep - text < (int)sizeof(m.sender)) {
    memcpy(m.sender, text, sep - text);
    m.sender[sep - text] = 0;
    utf8Copy(m.text, sizeof(m.text), sep + 2);
  } else {
    utf8Copy(m.text, sizeof(m.text), text);
  }
  if (strcmp(m.sender, selfName()) == 0) return;   // our own message echoed back
  uint8_t prefix[4];
  memcpy(prefix, k.id, 4);
  if (isDuplicate(prefix, ts, text)) return;
  _store.append(k, ch.name, m, true);
  char preview[64];
  snprintf(preview, sizeof(preview), "%s: %s", m.sender, m.text);
  const bool mentionsMe = MentionText::mentions(m.text, selfName());   // "@[my name]": notified like a direct message
  pushEvent(mentionsMe ? MeshEvent::MENTION : MeshEvent::MESSAGE, k, ch.name, preview);
  CPLOG_I("MESH", "channel %s msg (%u hops, snr %.1f)%s", ch.name, m.hops, pkt->getSNR(), mentionsMe ? ", mentions me" : "");
}

void CardputerMesh::onAdvertRecv(mesh::Packet* packet, const mesh::Identity& id, uint32_t timestamp,
                                 const uint8_t* app_data, size_t app_data_len) {
  // Remember the SNR of neighbours for the home screen (BaseChatMesh does not keep it)
  int slot = 0;
  for (int i = 0; i < MAX_NEIGHBOURS; i++) {
    if (memcmp(_nbs[i].prefix, id.pub_key, 6) == 0) { slot = i; break; }
    if ((int32_t)(_nbs[i].heardMs - _nbs[slot].heardMs) < 0) slot = i;
  }
  memcpy(_nbs[slot].prefix, id.pub_key, 6);
  _nbs[slot].snrX4 = (int8_t)(packet->getSNR() * 4);
  _nbs[slot].heardMs = millis() | 1;

  // MeshCore writes the advert's position over the contact's. A position from a later message must win: keep what was
  // there, then offer the advert's position with its own time (MESSAGING-11).
  const ContactPositions::Before before = ContactPositions::before(lookupContactByPubKey(id.pub_key, PUB_KEY_SIZE));
  ArchivingChatMesh::onAdvertRecv(packet, id, timestamp, app_data, app_data_len);   // and to the archive
  ContactInfo* c = lookupContactByPubKey(id.pub_key, PUB_KEY_SIZE);
  if (_positions.afterAdvert(before, c, timestamp, app_data, app_data_len)) markContactsDirty();
  AdvertDataParser advert(app_data, app_data_len);
  if (advert.isValid() && advert.hasLatLon() && memcmp(id.pub_key, self_id.pub_key, PUB_KEY_SIZE) != 0) {
    offerDistance(advert.hasName() ? advert.getName() : "?", advert.getIntLat(), advert.getIntLon(), packet->getPathHashCount());
  }
}

// RADIO-18: an advert with a position, my GPS fix: is it the farthest node heard?
void CardputerMesh::offerDistance(const char* name, int32_t latE6, int32_t lonE6, int hops) {
  if (!_gps || !_gps->state().valid || (!latE6 && !lonE6)) return;
  const uint32_t now = getRTCClock()->getCurrentTime();
  if (now < 1600000000u) return;
  const double m = geo::distanceM(_gps->state().lat, _gps->state().lon, latE6 / 1e6, lonE6 / 1e6);
  const int32_t day = (int32_t)((now + localOffsetMinutes(_settings.get(), now) * 60) / 86400);
  if (!_records.offer(name, m, hops, now, day)) return;
  char text[48], d[16];
  DistanceRecords::formatMeters((uint32_t)(m + 0.5), d, sizeof(d));
  snprintf(text, sizeof(text), "%s, %s", d, hops ? tr("through the mesh", "par le réseau") : tr("heard directly", "entendu en direct"));
  CPLOG_I("MESH", "distance record: %s at %s (%d hop(s))", name, d, hops);
  pushEvent(MeshEvent::RECORD, ConvKey(), name, text);
}


void CardputerMesh::onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t, const uint8_t*) {
  _orderDirty = true;
  if (!_contactsDirty) _contactsDirtySince = millis();
  _contactsDirty = true;
  _store.rename(directKey(contact.id.pub_key), contact.name);   // keep conversation names current
  reachHeard(directKey(contact.id.pub_key));                     // MESSAGING-17
  if (is_new) {
    pushEvent(MeshEvent::CONTACT_NEW, directKey(contact.id.pub_key), contact.name, "");
    CPLOG_I("MESH", "new contact %s (type %u)", contact.name, contact.type);
  }
}

void CardputerMesh::onContactOverwrite(const uint8_t* pub_key) {
  // Called just before the slot is reused: the contact is still there. Its conversation stays.
  if (ContactInfo* c = lookupContactByPubKey(pub_key, PUB_KEY_SIZE)) {
    CPLOG_I("MESH", "contact list full: %s (oldest, not a favourite) moves to the archive for a new contact", c->name);
  }
  // It stays findable: a conversation with it keeps it in the archive whatever comes (Keep)
  archiveLeaving(pub_key, _store.find(directKey(pub_key)) != nullptr);
  _matchCache.clear();
  _positions.book().remove(pub_key);
  markContactsDirty();
}

void CardputerMesh::onContactsFull() {
  // Only when every contact is a favourite. MeshCore calls it at each refused advert: tell the user now and then.
  CPLOG_W("MESH", "contact list full of favourites: a new contact was refused");
  uint32_t now = millis();
  if (_blockedNoticeMs && now - _blockedNoticeMs < 10 * 60 * 1000UL) return;
  _blockedNoticeMs = now | 1;
  char text[16];
  snprintf(text, sizeof(text), "%d/%d", getNumContacts(), MAX_CONTACTS);
  pushEvent(MeshEvent::CONTACTS_BLOCKED, ConvKey(), "", text);
}

void CardputerMesh::checkContactCapacity() {
  const ContactCapacity::Alert a = _capacity.poll(getNumContacts(), MAX_CONTACTS);
  if (a == ContactCapacity::Alert::None) return;
  char text[16];
  snprintf(text, sizeof(text), "%d/%d", getNumContacts(), MAX_CONTACTS);
  pushEvent(a == ContactCapacity::Alert::Full ? MeshEvent::CONTACTS_REPLACING : MeshEvent::CONTACTS_NEAR_FULL, ConvKey(), "", text);
  CPLOG_W("MESH", "contacts %s: %s", a == ContactCapacity::Alert::Full ? "full, the oldest non-favourites will be replaced" : "almost full", text);
}

void CardputerMesh::onContactPathUpdated(const ContactInfo&) {
  if (!_contactsDirty) _contactsDirtySince = millis();
  _contactsDirty = true;
}

// ================================================================ events, loop, stats

void CardputerMesh::pushEvent(MeshEvent::Type t, const ConvKey& k, const char* title, const char* text) {
  uint8_t pos = (_evHead + _evCount) % MAX_EVENTS;
  if (_evCount == MAX_EVENTS) _evHead = (_evHead + 1) % MAX_EVENTS;   // drop the oldest
  else _evCount++;
  MeshEvent& e = _events[pos];
  e.type = t;
  e.key = k;
  utf8Copy(e.title, sizeof(e.title), title);
  utf8Copy(e.text, sizeof(e.text), text);
}

bool CardputerMesh::pollEvent(MeshEvent& out) {
  if (!_evCount) return false;
  out = _events[_evHead];
  _evHead = (_evHead + 1) % MAX_EVENTS;
  _evCount--;
  return true;
}

void CardputerMesh::archiveCommand(const char* a) {
  char line[128];
  if (!strncmp(a, "fill", 4)) {
    // "fill <count> [<per second>]"
    int count = 200, rate = 20;
    sscanf(a + 4, "%d %d", &count, &rate);
    _testFill = count > 0 ? count : 200;
    _testPeriodMs = rate > 0 ? 1000 / rate : 50;
    _testSeed = millis() | 1;
    _testLastMs = millis();
    _testMaxGapMs = 0;
    _testDropped = archive()->stats().dropped;
    CPLOG_I("NODES", "test: %d made-up hearings, %lu per second, names 'test ...'", _testFill,
            (unsigned long)(1000 / _testPeriodMs));
    return;
  }
  if (!strncmp(a, "count", 5)) {
    struct Count : NodeVisitor {
      int n = 0, test = 0;
      bool visit(const NodeRecord& r) override { n++; test += strncmp(r.name, "test ", 5) == 0; return true; }
    } c;
    _nodes.flushAll();
    const uint32_t t0 = millis();
    for (int next = 0; next >= 0;) next = _nodes.scanSlice(next, 16, c);
    CPLOG_I("NODES", "count: %d nodes (%d made-up) in %lu ms at %u MHz", c.n, c.test, (unsigned long)(millis() - t0),
            (unsigned)getCpuFrequencyMhz());
  } else if (!strncmp(a, "wipe", 4)) {
    _testFill = 0;
    _nodes.flushAll();
    const int removed = _nodes.wipe();
    _matchCache.clear();
    CPLOG_W("NODES", "archive wiped: %d bucket files removed (heard again, nodes come back)", removed);
  }
  _nodes.summary(line, sizeof(line));
  CPLOG_I("NODES", "%s | contacts %d/%d", line, getNumContacts(), MAX_CONTACTS);
}

void CardputerMesh::archiveTestLoop() {
  if (_testFill <= 0 || !archive()) return;
  const uint32_t now = millis();
  if (now - _testLastMs > _testMaxGapMs) _testMaxGapMs = now - _testLastMs;
  _testLastMs = now;
  if (now - _testQueuedMs < _testPeriodMs) return;   // 20 per second by default: denser than a real mesh
  _testQueuedMs = now;
  NodeRecord r;
  for (int i = 0; i < 32; i++) {
    _testSeed ^= _testSeed << 13;
    _testSeed ^= _testSeed >> 17;
    _testSeed ^= _testSeed << 5;
    r.pubKey[i] = (uint8_t)_testSeed;
  }
  snprintf(r.name, sizeof(r.name), "test %08lx", (unsigned long)_testSeed);
  r.type = ADV_TYPE_REPEATER;
  r.lastHeard = nowUnix();
  r.hops = (uint8_t)(_testSeed % 6);
  archive()->heard(r, now);
  if (--_testFill == 0) {
    const uint32_t dropped = archive()->stats().dropped - _testDropped;
    CPLOG_I("NODES", "test: queued, longest pause of loop() meanwhile %lu ms, %lu dropped (queue full)",
            (unsigned long)_testMaxGapMs, (unsigned long)dropped);
  }
}

void CardputerMesh::checkEchoes(uint32_t now) {
  EchoTracker::Tag tag;
  int repeaters = 0;
  while (_echoes.takeChanged(now, tag, repeaters)) {
    if (!tag.key.valid()) {                // our advert
      CPLOG_I("MESH", "advert relayed by %d repeater(s) heard", repeaters);
      continue;
    }
    StoredMsg m;
    if (!_store.read(tag.key, tag.seq, m) || !m.outgoing) continue;
    m.hops = (uint8_t)(repeaters > 254 ? 254 : repeaters);
    _store.update(tag.key, tag.seq, m);    // one write once the echoes stopped
    pushEvent(MeshEvent::ECHO, tag.key, "", "");
    CPLOG_I("MESH", "channel message %lu relayed by %d repeater(s) heard", (unsigned long)tag.seq, repeaters);
  }
}

void CardputerMesh::loop() {
  if (!_started) return;
  archiveTestLoop();
  BaseChatMesh::loop();
  checkPending();
  uint32_t now = millis();
  checkEchoes(now);
  if (_telemetry.tick(now)) CPLOG_I("TELEM", "telemetry: no answer after %u ms", (unsigned)_telemetry.timeoutMs());
  if (_trace.tick(now)) CPLOG_I("TRACE", "trace: nothing back after %u ms", (unsigned)_trace.timeoutMs());
  if (_admin.tick(now)) CPLOG_I("ADMIN", "no answer from the repeater (%s)",
                               _admin.state() == repadmin::Session::State::Failed ? "login: wrong password or out of range" : "request");
  checkAirtime(now);
  if (now - _lastSweep >= 5000) {            // disappearing messages: at most one flash write every 5 s
    _lastSweep = now;
    ConvKey touched;
    if (_timers.sweep(_store, getRTCClock()->getCurrentTime(), 1, &touched)) {
      CPLOG_D("MSG", "a message expired (timer)");
      pushEvent(MeshEvent::EXPIRED, touched, "", "");
    }
  }
  _capture.loop(_packets, now);
  // Deferred writes: group bursts of adverts / messages into one flash write
  if (_contactsDirty && now - _contactsDirtySince > 10000) saveContacts();
  if (_store.dirty() && now - _lastFlush > 3000) {
    _store.flush();
    _lastFlush = now;
  }
}

int CardputerMesh::neighbours(NeighbourInfo* out, int max) {
  int idx[MAX_NEIGHBOURS], n = 0;
  for (int i = 0; i < MAX_NEIGHBOURS; i++) if (_nbs[i].heardMs) idx[n++] = i;
  for (int i = 1; i < n; i++) {   // most recent first
    int v = idx[i], j = i - 1;
    while (j >= 0 && (int32_t)(_nbs[idx[j]].heardMs - _nbs[v].heardMs) < 0) { idx[j + 1] = idx[j]; j--; }
    idx[j + 1] = v;
  }
  int count = 0;
  uint32_t now = millis();
  for (int i = 0; i < n && count < max; i++) {
    const Neighbour& nb = _nbs[idx[i]];
    ContactInfo* c = lookupContactByPubKey(nb.prefix, 6);
    if (!c) continue;
    utf8Copy(out[count].name, sizeof(out[count].name), c->name);
    out[count].snr = nb.snrX4 / 4.0f;
    out[count].lastHeardSecs = (now - nb.heardMs) / 1000;
    count++;
  }
  return count;
}

RadioStats CardputerMesh::radioStats() {
  RadioStats r;
  const UiSettings& s = _settings.get();
  const RadioParams p = RadioConfig::of(s);
  r.freqMHz = p.freqMHz;
  r.bandwidthKHz = p.bwKHz;
  r.spreadingFactor = p.sf;
  r.txPowerDbm = s.txPowerDbm;
  r.rxPackets = radio_driver.getPacketsRecv();
  r.txPackets = radio_driver.getPacketsSent();
  r.rxErrors = radio_driver.getPacketsRecvErrors();
  r.lastRssi = radio_driver.getLastRSSI();
  r.lastSnr = radio_driver.getLastSNR();
  r.txAirMsHour = _airtime.lastHourMs();
  r.txAirPercent = _airtime.percent();
  r.txAirLimitPercent = AirtimeMeter::limitPercent(p.freqMHz);
  return r;
}

#endif  // !CPADV_DEMO
