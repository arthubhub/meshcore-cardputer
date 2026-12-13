// Real MeshCore code on a PC (RADIO-6, RADIO-9, RADIO-10): the files of meshcore/src compiled unchanged, linked with
// app/device/FloodPolicy and the portable PacketLog, on an air simulated in memory. The chat node below floods exactly
// as CardputerMesh does; the repeater uses MeshCore's RegionMap with the decision of simple_repeater/MyMesh.cpp
// (onRecvPacket + allowPacketForward).
//
// What it proves that the fake mesh of the simulator cannot: the bytes we send are valid MeshCore packets, repeaters
// accept or refuse them as expected, and a 2 or 3 byte path comes back and works for direct messages.
// Not covered: the radio itself, and repeaters older than 1.14 (their refusal comes from meshcore/docs/faq.md).
//   make -C app/sim wire
#include <helpers/AdvertDataHelpers.h>
#include <helpers/BaseChatMesh.h>
#include <helpers/RegionMap.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/TxtDataHelpers.h>
#include "../../core/drivers/PacketLog.h"
#include "../../device/FloodPolicy.h"
#include "../../device/ContactFile.h"
#include "../../device/ArchivingChatMesh.h"
#include "../fakes/FakeStorage.h"
#include "../../device/ContactPositions.h"
#include "../../device/MessageRoute.h"
#include "../../core/drivers/Telemetry.h"
#include "../../core/drivers/TraceRoute.h"
#include "../../core/drivers/RepeaterAdmin.h"
#include "../../core/drivers/BackupCrypto.h"
#include "../../core/drivers/BackupFile.h"
#include <map>

#include <deque>
#include <functional>
#include <string>
#include <vector>

// Our copy of the header layout must stay MeshCore's
static_assert(wire::ROUTE_TRANSPORT_FLOOD == ROUTE_TYPE_TRANSPORT_FLOOD && wire::ROUTE_FLOOD == ROUTE_TYPE_FLOOD &&
              wire::ROUTE_DIRECT == ROUTE_TYPE_DIRECT && wire::ROUTE_TRANSPORT_DIRECT == ROUTE_TYPE_TRANSPORT_DIRECT, "routes");
static_assert(wire::PL_REQ == PAYLOAD_TYPE_REQ && wire::PL_RESPONSE == PAYLOAD_TYPE_RESPONSE && wire::PL_TXT == PAYLOAD_TYPE_TXT_MSG &&
              wire::PL_ACK == PAYLOAD_TYPE_ACK && wire::PL_ADVERT == PAYLOAD_TYPE_ADVERT && wire::PL_GRP_TXT == PAYLOAD_TYPE_GRP_TXT &&
              wire::PL_GRP_DATA == PAYLOAD_TYPE_GRP_DATA && wire::PL_ANON_REQ == PAYLOAD_TYPE_ANON_REQ && wire::PL_PATH == PAYLOAD_TYPE_PATH &&
              wire::PL_TRACE == PAYLOAD_TYPE_TRACE && wire::PL_MULTIPART == PAYLOAD_TYPE_MULTIPART && wire::PL_CONTROL == PAYLOAD_TYPE_CONTROL &&
              wire::PL_RAW == PAYLOAD_TYPE_RAW_CUSTOM, "payload types");
static_assert(wire::header(ROUTE_TYPE_FLOOD, PAYLOAD_TYPE_ADVERT) == ((PAYLOAD_TYPE_ADVERT << PH_TYPE_SHIFT) | ROUTE_TYPE_FLOOD), "header");
static_assert(floodopt::REGION_MAX + 1 == sizeof(RegionEntry::name), "region names");

static int g_checks = 0, g_failed = 0;
static const char* g_test = "";
#define CHECK(c) do { g_checks++; if (!(c)) { g_failed++; printf("  FAIL line %d [%s] %s\n", __LINE__, g_test, #c); } } while (0)

// ---------------------------------------------------------------- the air

static uint32_t g_now = 1000;

class Clock : public mesh::MillisecondClock { public: unsigned long getMillis() override { return g_now; } };
class Rtc : public mesh::RTCClock {
public:
  uint32_t getCurrentTime() override { return 1793541600 + g_now / 1000; }
  void setCurrentTime(uint32_t) override {}
};
class Rng : public mesh::RNG {
public:
  explicit Rng(uint32_t seed) : _s(seed) {}
  void random(uint8_t* d, size_t n) override {
    for (size_t i = 0; i < n; i++) { _s = _s * 1664525u + 1013904223u; d[i] = (uint8_t)(_s >> 16); }
  }
private:
  uint32_t _s;
};

class FakeRadio : public mesh::Radio {
public:
  std::vector<FakeRadio*> hears;            // who receives what this radio sends
  std::deque<std::vector<uint8_t>> inbox;
  int sent = 0;
  std::vector<std::vector<uint8_t>> onAir;  // raw copies of what it sent

  int recvRaw(uint8_t* b, int sz) override {
    if (inbox.empty()) return 0;
    std::vector<uint8_t> f = inbox.front();
    inbox.pop_front();
    if (!f.empty()) memcpy(b, f.data(), f.size());
    return (int)f.size();
  }
  uint32_t getEstAirtimeFor(int) override { return 20; }
  float packetScore(float, int) override { return 1.0f; }
  bool startSendRaw(const uint8_t* b, int n) override {
    sent++;
    std::vector<uint8_t> f(b, b + n);
    onAir.push_back(f);
    for (FakeRadio* r : hears) r->inbox.push_back(f);
    return true;
  }
  bool isSendComplete() override { return true; }
  void onSendFinished() override {}
  bool isInRecvMode() const override { return true; }
  float getLastSNR() const override { return -7.5f; }
  float getLastRSSI() const override { return -105; }
};

static void link(FakeRadio& a, FakeRadio& b) { a.hears.push_back(&b); b.hears.push_back(&a); }

// What a node needs before MeshCore's constructors run (a base class, so it exists first: they read the clock)
struct NodeParts {
  explicit NodeParts(uint32_t seed) : partRng(seed), partPool(16) {}
  Clock partClock;
  Rng partRng;
  Rtc partRtc;
  StaticPoolPacketManager partPool;
  SimpleMeshTables partTables;
};

// ---------------------------------------------------------------- a chat node that floods like CardputerMesh

class ChatNode : private NodeParts, public ArchivingChatMesh {
public:
  ChatNode(FakeRadio& r, uint32_t seed)
    : NodeParts(seed), ArchivingChatMesh(r, partClock, partRng, partRtc, partPool, partTables), radio(r) {}
  FakeRadio& radio;
  FloodPolicy floods;
  PacketLog packets;
  std::vector<std::string> inbox;
  StoredMsg lastMsg;                 // the record CardputerMesh would store for the last message received
  ContactPositions positions;        // as in CardputerMesh
  bool replaceWhenFull = false;      // CardputerMesh: true since VALIDATION-11
  bool keepOnLeave = false;          // CardputerMesh: true when a conversation exists
  std::vector<std::string> replaced;
  int fullCalls = 0;
  int contacts() { return getNumContacts(); }
  void favourite(const ChatNode& other) { contact(other)->flags |= 1; }
  // Speaks as another node from now on: one radio, many identities, to fill a contact list
  void become(uint32_t seed, const char* name) {
    Rng rng(seed);
    self_id = mesh::LocalIdentity(&rng);
    _name = name;
  }
  int acks = 0;
  uint32_t expectedAck = 0;

  void start(const char* name) {
    BaseChatMesh::begin();
    self_id = mesh::LocalIdentity(&partRng);
    _name = name;
  }
  const mesh::LocalIdentity& id() const { return self_id; }
  void advertise() { floods.send(*this, createSelfAdvert(_name.c_str())); }
  mesh::Packet* advertAt(double lat, double lon) { return createSelfAdvert(_name.c_str(), lat, lon); }   // dated now
  void flood(mesh::Packet* p) { floods.send(*this, p); }
  mesh::Packet* advertRepeater(const char* name) {    // an advert as a repeater sends it
    uint8_t data[MAX_ADVERT_DATA_SIZE];
    AdvertDataBuilder b(ADV_TYPE_REPEATER, name);
    const uint8_t len = b.encodeTo(data);
    return createAdvert(self_id, data, len);
  }
  // A message for `to` with our sender ID but a secret that is not ours: no candidate decrypts it
  void sendGarbledTo(ChatNode& to) {
    uint8_t wrong[PUB_KEY_SIZE];
    memset(wrong, 0x5a, sizeof(wrong));
    static uint8_t counter = 0;
    uint8_t data[16] = {1, 2, 3, 4, 0, 'h', 'i', ++counter};   // each different: MeshCore drops repeated packets
    flood(createDatagram(PAYLOAD_TYPE_TXT_MSG, to.self_id, wrong, data, sizeof(data)));
  }
  bool discover(const ChatNode& other) { return contact(other) != nullptr; }
  ContactInfo* contact(const ChatNode& other) { return lookupContactByPubKey(other.self_id.pub_key, PUB_KEY_SIZE); }
  int send(ChatNode& to, const char* text) {
    uint32_t timeout = 0;
    return sendMessage(*contact(to), getRTCClock()->getCurrentTime(), 0, text, expectedAck, timeout);
  }
  void joinPublic() { _ch = addChannel("Public", "izOH6cXN6mrJ5e26oRXNcg=="); }
  bool sendChannel(const char* text) { return sendGroupMessage(getRTCClock()->getCurrentTime(), _ch->channel, _name.c_str(), text, strlen(text)); }

  using ArchivingChatMesh::bringBack;

protected:
  uint32_t nowMs() const override { return g_now; }
  float getAirtimeBudgetFactor() const override { return 1.0f; }
  int calcRxDelay(float, uint32_t) const override { return 0; }
  bool allowPacketForward(const mesh::Packet*) override { return false; }
  // The two overrides of CardputerMesh
  void sendFloodScoped(const ContactInfo&, mesh::Packet* p, uint32_t d) override { floods.send(*this, p, d); }
  void sendFloodScoped(const mesh::GroupChannel&, mesh::Packet* p, uint32_t d) override { floods.send(*this, p, d); }
  void logRx(mesh::Packet* p, int len, float) override { record(*p, len, false); }
  void logTx(mesh::Packet* p, int len) override { record(*p, len, true); }

  void onDiscoveredContact(ContactInfo&, bool, uint8_t, const uint8_t*) override {}
  bool shouldOverwriteWhenFull() const override { return replaceWhenFull; }
  void onContactOverwrite(const uint8_t* key) override {
    if (ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE)) replaced.push_back(c->name);
    archiveLeaving(key, keepOnLeave);     // as CardputerMesh: it stays in the archive
    positions.book().remove(key);
  }
  void onContactsFull() override { fullCalls++; }
  void onContactPathUpdated(const ContactInfo&) override {}
  ContactInfo* processAck(const uint8_t* data) override {
    if (memcmp(data, &expectedAck, 4) == 0) acks++;
    return nullptr;
  }
  void onMessageRecv(const ContactInfo& from, mesh::Packet* p, uint32_t ts, const char* text) override {
    inbox.push_back(text);
    lastMsg = StoredMsg();
    MessageRoute::received(lastMsg, *p, from);
    bool found;
    if (ContactInfo* c = lookupContactByPubKey(from.id.pub_key, PUB_KEY_SIZE)) positions.fromMessage(*c, text, ts, found);
  }
  void onAdvertRecv(mesh::Packet* p, const mesh::Identity& id, uint32_t ts, const uint8_t* data, size_t len) override {
    const ContactPositions::Before before = ContactPositions::before(lookupContactByPubKey(id.pub_key, PUB_KEY_SIZE));
    ArchivingChatMesh::onAdvertRecv(p, id, ts, data, len);
    positions.afterAdvert(before, lookupContactByPubKey(id.pub_key, PUB_KEY_SIZE), ts, data, len);
  }
  void onCLICommandRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, char*) override {}
  void onSignedMessageRecv(const ContactInfo&, mesh::Packet*, uint32_t, const uint8_t*, const char*) override {}
  uint32_t calcFloodTimeoutMillisFor(uint32_t) const override { return 2000; }
  uint32_t calcDirectTimeoutMillisFor(uint32_t, uint8_t) const override { return 2000; }
  void onSendTimeout() override {}
  void onChannelMessageRecv(const mesh::GroupChannel&, mesh::Packet* p, uint32_t, const char* text) override {
    inbox.push_back(text);
    lastMsg = StoredMsg();
    MessageRoute::receivedOnChannel(lastMsg, *p);
  }
public:
  // Telemetry (B1), the same portable calls as CardputerMesh
  uint8_t telemetryMode = telemetry::NOBODY;
  bool shareLocation = false;
  telemetry::Self self;
  telemetry::Request asked;
  int telemetryRequestsSeen = 0;
  int askTelemetry(ChatNode& other, uint8_t inverseMask = 0) {
    uint32_t tag = 0, est = 0;
    int r;
    if (inverseMask) {
      const uint8_t req[5] = {telemetry::REQ_TYPE, inverseMask, 0, 0, 0};
      r = sendRequest(*contact(other), req, sizeof(req), tag, est);
    } else {
      r = sendRequest(*contact(other), telemetry::REQ_TYPE, tag, est);
    }
    if (r != MSG_SEND_FAILED) asked.start(ConvKey(), tag, g_now, est);
    return r;
  }
  uint8_t onContactRequest(const ContactInfo& c, uint32_t ts, const uint8_t* data, uint8_t len, uint8_t* reply) override {
    telemetryRequestsSeen++;
    return (uint8_t)telemetry::answerRequest(data, len, ts, telemetryMode, c.isFav(), shareLocation, self, reply, 68);
  }
  // Repeater administration (batch C), the same calls as CardputerMesh
  repadmin::Session admin;
  ContactInfo* adminTarget = nullptr;
  bool adminLogin(const mesh::LocalIdentity& rep, const char* password) {
    adminTarget = lookupContactByPubKey(rep.pub_key, PUB_KEY_SIZE);
    if (!adminTarget) return false;
    uint32_t est = 0;
    if (sendLogin(*adminTarget, password, est) == MSG_SEND_FAILED) return false;
    admin.begin(adminTarget->id.pub_key, g_now, est);
    return true;
  }
  bool adminAsk(repadmin::Session::Ask what) {
    uint32_t tag = 0, est = 0;
    int r;
    if (what == repadmin::Session::Ask::Status) {
      r = sendRequest(*adminTarget, repadmin::REQ_STATUS, tag, est);
    } else {
      uint8_t req[16];
      const size_t n = repadmin::buildNeighboursRequest(repadmin::Session::MAX_NEIGHBOURS, 0, 0x1234, req, sizeof(req));
      r = sendRequest(*adminTarget, req, (uint8_t)n, tag, est);
    }
    if (r == MSG_SEND_FAILED) return false;
    admin.asked(what, tag, g_now, est);
    return true;
  }
  bool adminCommand(const char* cmd) {
    uint32_t est = 0;
    if (sendCommandData(*adminTarget, getRTCClock()->getCurrentTimeUnique(), 0, TXT_TYPE_CLI_DATA, cmd, est) ==
        MSG_SEND_FAILED) return false;
    admin.asked(repadmin::Session::Ask::Command, 0, g_now, est);
    return true;
  }
  void onCommandDataRecv(const ContactInfo& c, mesh::Packet*, uint32_t, const char* text) override {
    admin.onText(c.id.pub_key, text, g_now);
  }
  // Trace route (B2), the same portable calls as CardputerMesh
  traceroute::Request traced;
  size_t traceTo(ChatNode& other, uint32_t tag) {
    ContactInfo* c = contact(other);
    if (!c || c->out_path_len == OUT_PATH_UNKNOWN) return 0;
    PathView v(c->out_path_len, c->out_path, sizeof(c->out_path));
    const uint8_t code = traceroute::sizeCode(v.hashBytes());
    uint8_t path[64];
    const size_t n = traceroute::buildPath(v, code, path, sizeof(path));
    if (!n) return 0;
    mesh::Packet* p = createTrace(tag, 0, code);
    if (!p) return 0;
    sendDirect(p, path, (uint8_t)n);
    traced.start(c->id.pub_key, tag, g_now, 2000);
    return n;
  }
  // A probe of a repeater in direct range (RADIO-3 / RADIO-1), as CardputerMesh::probeRepeater: a trace through it alone
  bool probe(const mesh::Identity& rep, uint32_t tag, int idBytes = 1) {
    mesh::Packet* p = createTrace(tag, 0, idBytes >= 2 ? 1 : 0);
    if (!p) return false;
    sendDirect(p, rep.pub_key, (uint8_t)(idBytes >= 2 ? 2 : 1));
    traced.start(rep.pub_key, tag, g_now, 2000);
    return true;
  }
  void onTraceRecv(mesh::Packet* pkt, uint32_t tag, uint32_t, uint8_t flags, const uint8_t* snrs, const uint8_t* hashes,
                   uint8_t len) override {
    traceroute::Result r;
    if (traceroute::parse(snrs, pkt->path_len, hashes, len, flags, pkt->getSNR(), r)) traced.onTrace(tag, r, g_now);
  }
  void onContactResponse(const ContactInfo& c, const uint8_t* data, uint8_t len) override {
    uint32_t tag;
    if (len < 4) return;
    memcpy(&tag, data, 4);
    if (adminTarget && admin.onLogin(c.id.pub_key, data + 4, len - 4, g_now)) return;   // a login answer has no tag
    if (admin.onResponse(c.id.pub_key, tag, data + 4, len - 4, g_now)) return;
    asked.onResponse(tag, data + 4, len - 4, g_now);
  }

private:
  void record(const mesh::Packet& p, int len, bool tx) {   // CardputerMesh::recordPacket
    PacketLog::Frame f;
    f.header = p.header;
    f.pathLen = (uint8_t)p.path_len;
    f.path = p.path;
    f.payload = p.payload;
    f.payloadLen = p.payload_len;
    f.transportCode = p.transport_codes[0];
    f.rawLen = len;
    f.snr = p.getSNR();
    f.tx = tx;
    f.ourRegion = floods.isOurRegion(p);
    packets.add(f);
  }
  std::string _name;
  ChannelDetails* _ch = nullptr;
};

// ---------------------------------------------------------------- a repeater with simple_repeater's server side
// Login (ANON_REQ with a password), status and neighbours requests, CLI commands: the logic and the answer formats of
// meshcore/examples/simple_repeater/MyMesh.cpp (v1.18), condensed (no region scopes, no stored ACL).

struct RepStats {   // RepeaterStats of simple_repeater/MyMesh.h
  uint16_t batt_milli_volts, curr_tx_queue_len;
  int16_t noise_floor, last_rssi;
  uint32_t n_packets_recv, n_packets_sent, total_air_time_secs, total_up_time_secs;
  uint32_t n_sent_flood, n_sent_direct, n_recv_flood, n_recv_direct;
  uint16_t err_events;
  int16_t last_snr;
  uint16_t n_direct_dups, n_flood_dups;
  uint32_t total_rx_air_time_secs, n_recv_errors;
};

class AdminRepeater : private NodeParts, public mesh::Mesh {
public:
  explicit AdminRepeater(FakeRadio& r, uint32_t seed)
    : NodeParts(seed), mesh::Mesh(r, partClock, partRng, partRtc, partPool, partTables) {}
  std::string password = "secret", guestPassword = "guest";
  uint32_t clock = 1700000000;     // its own clock, behind ours: "clock sync" moves it
  int adverts = 0, reboots = 0;
  struct Client { mesh::Identity id; uint8_t secret[PUB_KEY_SIZE]; bool admin; uint32_t lastTs; };
  std::vector<Client> clients;
  std::vector<std::pair<std::vector<uint8_t>, int8_t>> neighbours;   // key prefix (4), SNR x 4
  void start() { begin(); self_id = mesh::LocalIdentity(&partRng); }
  const mesh::LocalIdentity& id() const { return self_id; }
  void advertise() {
    uint8_t data[MAX_ADVERT_DATA_SIZE];
    AdvertDataBuilder b(ADV_TYPE_REPEATER, "Pic");
    sendFlood(createAdvert(self_id, data, b.encodeTo(data)), (uint32_t)0, (uint8_t)1);
  }
protected:
  float getAirtimeBudgetFactor() const override { return 1.0f; }
  uint32_t getRetransmitDelay(const mesh::Packet*) override { return 10; }
  uint32_t getDirectRetransmitDelay(const mesh::Packet*) override { return 10; }
  int calcRxDelay(float, uint32_t) const override { return 0; }
  bool allowPacketForward(const mesh::Packet*) override { return true; }
  void reply(mesh::Packet* in, const Client& c, const uint8_t* data, size_t len, uint8_t type = PAYLOAD_TYPE_RESPONSE) {
    if (in->isRouteFlood()) {
      mesh::Packet* p = createPathReturn(c.id, c.secret, in->path, in->path_len, type, data, len);
      if (p) sendFlood(p, (uint32_t)10, (uint8_t)in->getPathHashSize());
    } else {
      mesh::Packet* p = createDatagram(type, c.id, c.secret, data, len);
      if (p) sendFlood(p, (uint32_t)10, (uint8_t)1);
    }
  }
  void onAnonDataRecv(mesh::Packet* pkt, const uint8_t* secret, const mesh::Identity& sender, uint8_t* data,
                      size_t len) override {
    if (pkt->getPayloadType() != PAYLOAD_TYPE_ANON_REQ || len < 5) return;
    uint32_t ts;
    memcpy(&ts, data, 4);
    data[len] = 0;
    const char* pw = (const char*)&data[4];
    bool isAdmin;
    if (password == pw) isAdmin = true;
    else if (guestPassword == pw) isAdmin = false;
    else return;   // a wrong password gets no answer
    Client c{sender, {}, isAdmin, ts};
    memcpy(c.secret, secret, PUB_KEY_SIZE);
    clients.push_back(c);
    uint8_t r[13] = {};
    memcpy(r, &clock, 4);
    r[4] = 0;                  // RESP_SERVER_LOGIN_OK
    r[6] = isAdmin ? 1 : 0;
    r[7] = isAdmin ? 3 : 2;
    reply(pkt, c, r, sizeof(r));
  }
  int searchPeersByHash(const uint8_t* hash) override {
    _matches.clear();
    for (size_t i = 0; i < clients.size(); i++) if (clients[i].id.isHashMatch(hash)) _matches.push_back((int)i);
    return (int)_matches.size();
  }
  void getPeerSharedSecret(uint8_t* dest, int idx) override { memcpy(dest, clients[_matches[idx]].secret, PUB_KEY_SIZE); }
  void onPeerDataRecv(mesh::Packet* pkt, uint8_t type, int idx, const uint8_t*, uint8_t* data, size_t len) override {
    Client& c = clients[_matches[idx]];
    uint32_t ts;
    memcpy(&ts, data, 4);
    uint8_t r[180];
    memcpy(r, &ts, 4);   // the asker's tag, reflected
    if (type == PAYLOAD_TYPE_REQ && ts > c.lastTs) {
      c.lastTs = ts;
      if (data[4] == repadmin::REQ_STATUS) {
        RepStats s = {};
        s.batt_milli_volts = 4123;
        s.noise_floor = -110;
        s.n_packets_recv = 5000;
        s.n_packets_sent = 1200;
        s.total_up_time_secs = 2 * 86400 + 3600;
        s.total_air_time_secs = 360;
        s.last_snr = 22;
        memcpy(r + 4, &s, sizeof(s));
        reply(pkt, c, r, 4 + sizeof(s));
      } else if (data[4] == repadmin::REQ_NEIGHBOURS && data[5] == 0) {
        const int want = data[6], prefix = data[10];
        int16_t total = (int16_t)neighbours.size(), count = 0;
        size_t k = 8;
        for (auto& nb : neighbours) {
          if (count >= want) break;
          memcpy(r + k, nb.first.data(), prefix); k += prefix;
          uint32_t ago = 60u * (count + 1);
          memcpy(r + k, &ago, 4); k += 4;
          r[k++] = (uint8_t)nb.second;
          count++;
        }
        memcpy(r + 4, &total, 2);
        memcpy(r + 6, &count, 2);
        reply(pkt, c, r, k);
      }
    } else if (type == PAYLOAD_TYPE_TXT_MSG && len > 5 && c.admin) {
      data[len] = 0;
      const char* cmd = (const char*)&data[5];
      char* out = (char*)&r[5];
      if (!strncmp(cmd, "clock sync", 10)) {
        if (ts > clock) { clock = ts + 1; strcpy(out, "OK - clock set"); } else strcpy(out, "ERR: clock cannot go backwards");
      } else if (!strncmp(cmd, "advert", 6)) { adverts++; strcpy(out, "OK - Advert sent"); }
      else if (!strncmp(cmd, "reboot", 6)) { reboots++; return; }   // restarts at once: no answer
      else strcpy(out, "Unknown command");
      r[4] = (TXT_TYPE_CLI_DATA << 2);
      reply(pkt, c, r, 5 + strlen(out), PAYLOAD_TYPE_TXT_MSG);
    }
  }
private:
  std::vector<int> _matches;
};

// ---------------------------------------------------------------- a repeater that decides like simple_repeater

class Repeater : private NodeParts, public mesh::Mesh {
public:
  explicit Repeater(FakeRadio& r, uint32_t seed)
    : NodeParts(seed), mesh::Mesh(r, partClock, partRng, partRtc, partPool, partTables), _regions(_keys) {}
  void start() { begin(); self_id = mesh::LocalIdentity(&partRng); }
  RegionMap& regions() { return _regions; }
  const mesh::LocalIdentity& id() const { return self_id; }
protected:
  float getAirtimeBudgetFactor() const override { return 1.0f; }
  uint32_t getRetransmitDelay(const mesh::Packet*) override { return 10; }
  uint32_t getDirectRetransmitDelay(const mesh::Packet*) override { return 10; }
  int calcRxDelay(float, uint32_t) const override { return 0; }
  mesh::DispatcherAction onRecvPacket(mesh::Packet* pkt) override {
    if (pkt->getRouteType() == ROUTE_TYPE_TRANSPORT_FLOOD) _recv = _regions.findMatch(pkt, REGION_DENY_FLOOD);
    else if (pkt->getRouteType() == ROUTE_TYPE_FLOOD) _recv = (_regions.getWildcard().flags & REGION_DENY_FLOOD) ? nullptr : &_regions.getWildcard();
    else _recv = nullptr;
    return mesh::Mesh::onRecvPacket(pkt);
  }
  bool allowPacketForward(const mesh::Packet* p) override { return !(p->isRouteFlood() && !_recv); }
private:
  TransportKeyStore _keys;
  RegionMap _regions;
  RegionEntry* _recv = nullptr;
};

// CLI of a real repeater: "region put <name>" then "region allowf <name>" (a new region is refused by default)
static void allow(RegionMap& map, const char* name) { map.putRegion(name, 0)->flags &= ~REGION_DENY_FLOOD; }

// A -- R -- B: A and B only reach each other through R
struct Net {
  FakeRadio ra, rb, rr;
  ChatNode a{ra, 11}, b{rb, 22};
  Repeater r{rr, 33};
  NodeBook* book = nullptr;          // A's archive, written as the storage task of the firmware does
  Net() {
    link(ra, rr);
    link(rb, rr);
    a.start("Alice");
    b.start("Bob");
    r.start();
  }
  void run(int ms = 3000) {
    for (int t = 0; t < ms; t += 10) {
      g_now += 10;
      a.loop();
      r.loop();
      b.loop();
      if (book && t % 100 == 0) book->flushOne(g_now);
    }
  }
  void meet() {
    a.advertise();
    run();
    b.advertise();
    run();
  }
};

// A -- R1 -- R2 -- B: the order of the hops can only be seen with two repeaters
struct Chain {
  FakeRadio ra, rb, r1, r2;
  ChatNode a{ra, 11}, b{rb, 22};
  Repeater first{r1, 33}, second{r2, 44};
  Chain() {
    link(ra, r1);
    link(r1, r2);
    link(r2, rb);
    a.start("Alice");
    b.start("Bob");
    first.start();
    second.start();
  }
  void run(int ms = 3000) {
    for (int t = 0; t < ms; t += 10) {
      g_now += 10;
      a.loop();
      first.loop();
      second.loop();
      b.loop();
    }
  }
  void meet() {
    a.advertise();
    run();
    b.advertise();
    run();
  }
};

static std::vector<std::pair<const char*, std::function<void()>>> g_tests;
struct Reg { Reg(const char* n, std::function<void()> f) { g_tests.push_back({n, f}); } };
#define TEST(n) static void n(); static Reg reg_##n(#n, n); static void n()

// ---------------------------------------------------------------- the tests

TEST(identities_sign_and_verify) {
  Rng rng(5);
  mesh::LocalIdentity id(&rng);
  uint8_t sig[SIGNATURE_SIZE];
  const uint8_t msg[] = "cardputer";
  id.sign(sig, msg, sizeof(msg));
  mesh::Identity pub(id.pub_key);
  CHECK(pub.verify(sig, msg, sizeof(msg)));
  sig[3] ^= 1;
  CHECK(!pub.verify(sig, msg, sizeof(msg)));
}

TEST(region_key_is_the_one_repeaters_derive) {
  uint8_t expected[16];
  mesh::Utils::sha256(expected, 16, (const uint8_t*)"#fr", 3);   // computed independently of FloodPolicy
  TransportKey k;
  memcpy(k.key, expected, 16);
  mesh::Packet p;
  p.header = wire::header(wire::ROUTE_FLOOD, wire::PL_TXT);
  p.payload_len = 3;
  memcpy(p.payload, "abc", 3);
  p.transport_codes[0] = k.calcTransportCode(&p);
  p.header = wire::header(wire::ROUTE_TRANSPORT_FLOOD, wire::PL_TXT);
  FloodPolicy fr, frHash, upper, none;
  fr.configure(1, "fr");
  frHash.configure(1, "#fr");
  upper.configure(1, "FR");
  none.configure(1, "");
  CHECK(fr.isOurRegion(p));
  CHECK(frHash.isOurRegion(p));
  CHECK(!upper.isOurRegion(p));
  CHECK(!none.isOurRegion(p));

  // Both spellings of a region on a repeater, with MeshCore's own matching
  TransportKeyStore k1, k2, k3;
  RegionMap plain(k1), tagged(k2), other(k3);
  allow(plain, "fr");
  allow(tagged, "#fr");
  allow(other, "eu");
  CHECK(plain.findMatch(&p, REGION_DENY_FLOOD) != nullptr);
  CHECK(tagged.findMatch(&p, REGION_DENY_FLOOD) != nullptr);
  CHECK(other.findMatch(&p, REGION_DENY_FLOOD) == nullptr);
}

TEST(configure_follows_the_settings) {
  FloodPolicy f;
  CHECK(f.pathHashBytes() == 1 && !f.scoped());
  f.configure(2, "fr");
  CHECK(f.pathHashBytes() == 2 && f.scoped() && !strcmp(f.region(), "fr"));
  f.configure(9, "$private");      // damaged settings: the safe values
  CHECK(f.pathHashBytes() == 1 && !f.scoped());
  f.configure(3, "fr");
  f.configure(3, "");
  CHECK(!f.scoped());
}

// Every size with and without region: what leaves the node, what the repeater adds, what the far node hears
TEST(floods_with_every_size_and_region) {
  for (int bytes = 1; bytes <= 3; bytes++) {
    for (const char* region : {"", "fr"}) {
      Net n;
      allow(n.r.regions(), "fr");
      n.a.floods.configure(bytes, region);
      n.a.advertise();
      n.run();
      CHECK(n.ra.sent == 1);
      const std::vector<uint8_t>& raw = n.ra.onAir[0];
      bool scoped = region[0];
      CHECK((raw[0] & PH_ROUTE_MASK) == (scoped ? ROUTE_TYPE_TRANSPORT_FLOOD : ROUTE_TYPE_FLOOD));
      uint8_t pathByte = raw[scoped ? 5 : 1];
      CHECK((pathByte >> 6) + 1 == bytes);
      CHECK((pathByte & 63) == 0);

      CHECK(n.b.discover(n.a));              // signature, parsing, everything on the real path
      const std::vector<uint8_t>& fwd = n.rr.onAir.at(0);
      uint8_t fwdPath = fwd[scoped ? 5 : 1];
      CHECK((fwdPath >> 6) + 1 == bytes);
      CHECK((fwdPath & 63) == 1);
      CHECK(memcmp(&fwd[scoped ? 6 : 2], n.r.id().pub_key, bytes) == 0);   // the repeater's ID on `bytes` bytes

      const PacketRecord* r = n.b.packets.recent(0);
      CHECK(r && r->type == wire::PL_ADVERT && r->hops == 1 && r->hashBytes == bytes);
      CHECK(r->scoped() == scoped);
      CHECK(memcmp(r->lastHop, n.r.id().pub_key, bytes) == 0);
      CHECK(r->fromLen == 3 && memcmp(r->from, n.a.id().pub_key, 3) == 0);
      CHECK(r->source == PacketRecord::SRC_NODE);
    }
  }
}

TEST(repeaters_decide_on_the_region) {
  struct Case { const char* sender; const char* repeater; bool denyUnscoped; bool heard; };
  const Case cases[] = {
    {"", nullptr, false, true},      // no region anywhere: as today
    {"", "fr", false, true},         // a region-aware repeater still forwards plain floods
    {"", "fr", true, false},         // ...unless it refuses unscoped floods
    {"fr", "fr", true, true},        // the reason to set a region
    {"fr", "fr", false, true},
    {"fr", "eu", false, false},      // the wrong name stops the flood at the first hop
    {"fr", nullptr, false, false},   // and so does a repeater without regions
    {"FR", "fr", false, false},      // the case counts
  };
  for (const Case& c : cases) {
    Net n;
    if (c.repeater) allow(n.r.regions(), c.repeater);
    if (c.denyUnscoped) n.r.regions().getWildcard().flags |= REGION_DENY_FLOOD;
    n.a.floods.configure(1, c.sender);
    n.a.advertise();
    n.run();
    if (n.b.discover(n.a) != c.heard) printf("  case sender '%s' repeater '%s' deny %d\n", c.sender, c.repeater ? c.repeater : "-", c.denyUnscoped);
    CHECK(n.b.discover(n.a) == c.heard);
  }
}

// The whole path of a message: flood out, path returned, then direct with the stored 1, 2 or 3 byte path
TEST(messages_find_a_route_with_every_size) {
  for (int bytes = 1; bytes <= 3; bytes++) {
    Net n;
    allow(n.r.regions(), "fr");
    n.r.regions().getWildcard().flags |= REGION_DENY_FLOOD;
    n.a.floods.configure(bytes, "fr");
    n.b.floods.configure(bytes, "fr");
    n.meet();
    CHECK(n.a.discover(n.b) && n.b.discover(n.a));
    CHECK(n.a.contact(n.b)->out_path_len == OUT_PATH_UNKNOWN);

    CHECK(n.a.send(n.b, "first") == MSG_SEND_SENT_FLOOD);
    n.run();
    CHECK(n.b.inbox.size() == 1 && n.b.inbox[0] == "first");
    CHECK(n.a.acks == 1);
    uint8_t path = n.a.contact(n.b)->out_path_len;
    CHECK(path != OUT_PATH_UNKNOWN);
    CHECK((path >> 6) + 1 == bytes);
    CHECK((path & 63) == 1);
    CHECK(memcmp(n.a.contact(n.b)->out_path, n.r.id().pub_key, bytes) == 0);

    CHECK(n.a.send(n.b, "second") == MSG_SEND_SENT_DIRECT);
    n.run();
    CHECK(n.b.inbox.size() == 2 && n.b.inbox[1] == "second");
    CHECK(n.a.acks == 2);

    const PacketRecord* sent = nullptr;
    for (int i = 0; i < n.a.packets.count() && !sent; i++) {
      const PacketRecord* r = n.a.packets.recent(i);
      if (r->tx() && r->type == wire::PL_TXT) sent = r;
    }
    CHECK(sent && sent->route == wire::ROUTE_DIRECT && sent->hashBytes == bytes);
    CHECK(sent->from[0] == n.a.id().pub_key[0] && sent->to == n.b.id().pub_key[0]);
  }
}

TEST(channel_messages_carry_the_settings) {
  Net n;
  allow(n.r.regions(), "fr");
  n.a.joinPublic();
  n.b.joinPublic();
  n.a.floods.configure(2, "fr");
  n.b.floods.configure(1, "fr");
  CHECK(n.a.sendChannel("hello"));
  n.run();
  CHECK(n.b.inbox.size() == 1 && n.b.inbox[0].find("hello") != std::string::npos);
  const PacketRecord* r = n.b.packets.recent(0);
  CHECK(r->type == wire::PL_GRP_TXT && r->hops == 1 && r->hashBytes == 2);
  CHECK(r->source == PacketRecord::SRC_CHANNEL && r->fromLen == 1);
  CHECK(r->scoped() && r->ourRegion());    // B's region is the sender's: the log shows it
}

TEST(a_region_not_allowed_on_the_repeater_is_refused) {
  Net n;
  n.r.regions().putRegion("fr", 0);       // put, but no "region allowf fr"
  n.a.floods.configure(1, "fr");
  n.a.advertise();
  n.run();
  CHECK(!n.b.discover(n.a));
}

// The route of a flood is written from the sender to us, and our ACK and returned path use it the other way
TEST(a_flood_records_its_real_route_in_order) {
  for (int bytes = 1; bytes <= 3; bytes++) {
    Chain n;
    n.a.floods.configure(bytes, "");
    n.b.floods.configure(bytes, "");
    n.meet();
    CHECK(n.a.send(n.b, "first") == MSG_SEND_SENT_FLOOD);
    n.run();
    CHECK(n.b.inbox.size() == 1);
    const StoredMsg& m = n.b.lastMsg;
    CHECK(m.route.kind == PATH_TAKEN);
    CHECK(m.routeType == ROUTE_TYPE_FLOOD);
    CHECK(m.hops == 2);
    PathView v = m.route.view();
    CHECK(v.hops() == 2 && v.hashBytes() == bytes && !v.truncated());
    CHECK(memcmp(v.hash(0), n.first.id().pub_key, bytes) == 0);     // the repeater next to the sender comes first
    CHECK(memcmp(v.hash(1), n.second.id().pub_key, bytes) == 0);    // the last one is the one we heard
  }
}

TEST(a_direct_message_only_has_the_planned_route) {
  for (int bytes = 1; bytes <= 3; bytes++) {
    Chain n;
    n.a.floods.configure(bytes, "");
    n.b.floods.configure(bytes, "");
    n.meet();
    CHECK(n.a.send(n.b, "flood") == MSG_SEND_SENT_FLOOD);
    n.run();
    n.b.send(n.a, "reply");            // B learns its route to A from the path A returns
    n.run();
    CHECK(n.b.contact(n.a)->out_path_len != OUT_PATH_UNKNOWN);
    CHECK(n.a.send(n.b, "direct") == MSG_SEND_SENT_DIRECT);
    n.run();
    CHECK(n.b.inbox.back() == "direct");
    const StoredMsg& m = n.b.lastMsg;
    CHECK(m.routeType == ROUTE_TYPE_DIRECT);
    CHECK(m.route.kind == PATH_PLANNED);                            // not proof of the way it came
    PathView v = m.route.view();
    CHECK(v.hops() == 2 && v.hashBytes() == bytes);
    CHECK(memcmp(v.hash(0), n.first.id().pub_key, bytes) == 0);     // travel order, sender's side first
    CHECK(memcmp(v.hash(1), n.second.id().pub_key, bytes) == 0);
    StoredMsg sent;
    MessageRoute::sending(sent, true, *n.a.contact(n.b));
    CHECK(sent.route.kind == PATH_PLANNED);
    CHECK(memcmp(sent.route.view().hash(0), n.first.id().pub_key, bytes) == 0);   // our side first
    MessageRoute::sending(sent, false, *n.a.contact(n.b));
    CHECK(sent.route.kind == PATH_NONE);
  }
}

TEST(a_channel_message_records_its_route) {
  Chain n;
  n.a.joinPublic();
  n.b.joinPublic();
  n.a.floods.configure(2, "");
  CHECK(n.a.sendChannel("hello"));
  n.run();
  const StoredMsg& m = n.b.lastMsg;
  CHECK(m.route.kind == PATH_TAKEN && m.hops == 2);
  PathView v = m.route.view();
  CHECK(v.hashBytes() == 2);
  CHECK(memcmp(v.hash(0), n.first.id().pub_key, 2) == 0);
  CHECK(memcmp(v.hash(1), n.second.id().pub_key, 2) == 0);
}

TEST(the_log_tells_another_region_from_ours) {
  Net n;
  allow(n.r.regions(), "fr");
  allow(n.r.regions(), "eu");
  n.a.floods.configure(1, "fr");
  n.b.floods.configure(1, "eu");
  n.a.advertise();
  n.run();
  const PacketRecord* r = n.b.packets.recent(0);
  CHECK(r->scoped() && !r->ourRegion());
  CHECK(r->transportCode != 0);
}

// ---------------------------------------------------------------- the contacts file (MESSAGING-11)

class MemoryStorage : public Storage {
public:
  bool read(const char* path, uint32_t off, void* buf, uint32_t len) override {
    auto it = files.find(path);
    if (it == files.end() || off + len > it->second.size()) return false;
    memcpy(buf, it->second.data() + off, len);
    return true;
  }
  bool write(const char* path, uint32_t off, const void* buf, uint32_t len) override {
    if (failWrites) return false;
    std::vector<uint8_t>& f = files[path];
    if (f.size() < off + len) f.resize(off + len);
    memcpy(f.data() + off, buf, len);
    return true;
  }
  bool remove(const char* path) override { return files.erase(path) > 0; }
  bool rename(const char* from, const char* to) override {
    if (failRename) return false;
    auto it = files.find(from);
    if (it == files.end() || files.count(to)) return false;
    files[to] = it->second;
    files.erase(from);
    return true;
  }
  std::map<std::string, std::vector<uint8_t>> files;
  bool failWrites = false, failRename = false;
};

static ContactEntry someContact(uint8_t seed, const char* name) {
  Rng rng(seed);
  mesh::LocalIdentity id(&rng);
  ContactEntry e;
  memset(&e.info, 0, sizeof(e.info));
  e.info.id = mesh::Identity(id.pub_key);
  strcpy(e.info.name, name);
  e.info.type = ADV_TYPE_CHAT;
  e.info.flags = 1;
  e.info.out_path_len = (1 << 6) | 2;
  e.info.out_path[0] = 0xA1;
  e.info.out_path[3] = 0xD4;
  e.info.last_advert_timestamp = 1793541000 + seed;
  e.info.lastmod = 1793541600;
  e.info.gps_lat = 43604700 + seed;
  e.info.gps_lon = 1444200;
  e.position.time = 1793541500 + seed;
  e.position.source = PositionSource::Message;
  return e;
}

static int loadAll(ContactFile& f, std::vector<ContactEntry>& out) {
  out.clear();
  return f.load([&](const ContactEntry& e) { out.push_back(e); return true; });
}

TEST(contacts_file_round_trip) {
  MemoryStorage disk;
  ContactFile f(disk, "/contacts.cp");
  CHECK(f.begin());
  for (int i = 0; i < 9; i++) CHECK(f.add(someContact((uint8_t)i, i == 4 ? "Bob" : "Someone")));   // spans chunks
  CHECK(f.commit());
  CHECK(!disk.files.count("/contacts.cp.new"));
  std::vector<ContactEntry> got;
  CHECK(loadAll(f, got) == 9);
  if (got.size() != 9) return;           // nothing more can be read safely
  CHECK(f.lastFormat() == 2);
  const ContactEntry want = someContact(4, "Bob");
  const ContactEntry& e = got[4];
  CHECK(!strcmp(e.info.name, "Bob"));
  CHECK(e.info.id.matches(want.info.id));
  CHECK(e.info.out_path_len == want.info.out_path_len && e.info.out_path[3] == 0xD4);
  CHECK(e.info.gps_lat == want.info.gps_lat && e.info.flags == 1);
  CHECK(e.position.time == want.position.time && e.position.source == PositionSource::Message);
  // a smaller list replaces the bigger one entirely
  CHECK(f.begin());
  CHECK(f.add(someContact(1, "Only")));
  CHECK(f.commit());
  CHECK(loadAll(f, got) == 1 && !strcmp(got[0].info.name, "Only"));
}

TEST(contacts_file_reads_version_1) {
  MemoryStorage disk;
  // A file written by the previous firmware: magic, then 148-byte records until the end
  std::vector<uint8_t> v1(4);
  uint32_t magic = ContactFile::MAGIC_V1;
  memcpy(v1.data(), &magic, 4);
  for (int i = 0; i < 3; i++) {
    ContactEntry e = someContact((uint8_t)(10 + i), "Old");
    uint8_t rec[148] = {};
    memcpy(rec, e.info.id.pub_key, 32);
    memcpy(rec + 32, e.info.name, 32);
    rec[64] = e.info.type;
    rec[66] = e.info.out_path_len;
    memcpy(rec + 132, &e.info.last_advert_timestamp, 4);
    memcpy(rec + 140, &e.info.gps_lat, 4);
    memcpy(rec + 144, &e.info.gps_lon, 4);
    if (i == 2) memset(rec + 140, 0, 8);    // no position
    v1.insert(v1.end(), rec, rec + sizeof(rec));
  }
  disk.files["/contacts.cp"] = v1;
  ContactFile f(disk, "/contacts.cp");
  std::vector<ContactEntry> got;
  CHECK(loadAll(f, got) == 3);
  if (got.size() != 3) return;
  CHECK(f.lastFormat() == 1);
  CHECK(got[0].info.id.matches(someContact(10, "").info.id));
  CHECK(got[0].position.source == PositionSource::Advert);           // dated by its advert
  CHECK(got[0].position.time == got[0].info.last_advert_timestamp);
  CHECK(got[2].position.source == PositionSource::None);
  // and the next save writes version 2
  CHECK(f.begin());
  for (auto& e : got) CHECK(f.add(e));
  CHECK(f.commit());
  CHECK(loadAll(f, got) == 3 && f.lastFormat() == 2);
}

TEST(contacts_file_survives_an_interrupted_save) {
  MemoryStorage disk;
  ContactFile f(disk, "/contacts.cp");
  f.begin();
  f.add(someContact(1, "Kept"));
  CHECK(f.commit());
  // the device stops while writing the new list: the old one is still read
  disk.files["/contacts.cp.new"] = std::vector<uint8_t>(40, 0x55);
  std::vector<ContactEntry> got;
  CHECK(loadAll(f, got) == 1 && !strcmp(got[0].info.name, "Kept"));
  // a full write that cannot finish leaves the old list
  f.begin();
  f.add(someContact(2, "New"));
  disk.failWrites = true;
  CHECK(!f.commit());
  disk.failWrites = false;
  CHECK(loadAll(f, got) == 1 && !strcmp(got[0].info.name, "Kept"));
  // it stops between removing the old file and renaming the new one: the new one is read
  f.begin();
  f.add(someContact(3, "Renamed"));
  disk.failRename = true;
  CHECK(!f.commit());
  disk.failRename = false;
  CHECK(!disk.files.count("/contacts.cp"));
  CHECK(loadAll(f, got) == 1 && !strcmp(got[0].info.name, "Renamed"));
  if (got.empty()) return;
  // the next save puts things back in order
  f.begin();
  f.add(got[0]);
  CHECK(f.commit());
  CHECK(disk.files.count("/contacts.cp") && !disk.files.count("/contacts.cp.new"));
}

TEST(contacts_file_stops_when_the_list_is_full) {
  MemoryStorage disk;
  ContactFile f(disk, "/contacts.cp");
  f.begin();
  for (int i = 0; i < 5; i++) f.add(someContact((uint8_t)i, "C"));
  f.commit();
  int taken = 0;
  f.load([&](const ContactEntry&) { return ++taken < 2; });
  CHECK(taken == 2);
  MemoryStorage empty;
  ContactFile none(empty, "/contacts.cp");
  std::vector<ContactEntry> got;
  CHECK(loadAll(none, got) == 0);
  empty.files["/contacts.cp"] = {1, 2, 3};   // too short to be anything
  CHECK(loadAll(none, got) == 0);
}

// ---------------------------------------------------------------- positions from adverts and messages (MESSAGING-11)

TEST(the_newest_position_wins_whatever_arrives_last) {
  Net n;
  n.a.advertise();
  n.run();
  n.b.flood(n.b.advertAt(43.60, 1.44));                  // Bob's advert with a position
  n.run();
  ContactInfo* bob = n.a.contact(n.b);
  CHECK(bob && bob->gps_lat == 43600000);
  CHECK(n.a.positions.meta(*bob).source == PositionSource::Advert);

  mesh::Packet* late = n.b.advertAt(48.85, 2.29);         // an advert made now...
  g_now += 5000;
  n.b.send(n.a, "here: geo:43.6500,1.5000");              // ...then a message, 5 s later by Bob's clock
  n.run();
  CHECK(bob->gps_lat == 43650000 && bob->gps_lon == 1500000);
  CHECK(n.a.positions.meta(*bob).source == PositionSource::Message);

  n.b.flood(late);                                        // the older advert arrives last
  n.run();
  CHECK(bob->last_advert_timestamp != 0);
  CHECK(bob->gps_lat == 43650000);                        // MeshCore took the advert, its position did not win
  CHECK(n.a.positions.meta(*bob).source == PositionSource::Message);

  g_now += 5000;
  n.b.flood(n.b.advertAt(44.00, 2.00));                   // a newer advert does
  n.run();
  CHECK(bob->gps_lat == 44000000);
  CHECK(n.a.positions.meta(*bob).source == PositionSource::Advert);

  n.b.flood(n.b.advertAt(0, 0));                          // an advert without position keeps the known one
  g_now += 2000;
  n.run();
  CHECK(bob->gps_lat == 44000000);
}

TEST(only_a_direct_message_moves_a_contact) {
  Net n;
  n.meet();
  n.a.joinPublic();
  n.b.joinPublic();
  ContactInfo* bob = n.a.contact(n.b);
  CHECK(bob->gps_lat == 0);
  n.b.sendChannel("I am at geo:45.0,5.0");                // a channel message only carries a name
  n.run();
  CHECK(bob->gps_lat == 0);
  n.b.send(n.a, "1.5, 2.5 km away");                      // not a position
  n.run();
  CHECK(bob->gps_lat == 0);
  n.b.send(n.a, "geo:45.0,5.0");
  n.run();
  CHECK(bob->gps_lat == 45000000);
}

// ---------------------------------------------------------------- a full contact list (VALIDATION-11)

// Fills A's list with `count` contacts heard one after the other (the first heard is the oldest)
static void fill(Net& n, int count) {
  for (int i = 0; i < count; i++) {
    char name[16];
    snprintf(name, sizeof(name), "Node%02d", i);
    n.b.become(1000 + i, name);
    n.b.advertise();
    g_now += 1500;                 // a different "last heard" second for each
    n.run(500);
  }
}

TEST(a_full_list_refused_new_contacts) {        // the bug reported on 2026-11-08, as it was
  Net n;
  fill(n, MAX_CONTACTS);
  CHECK(n.a.contacts() == MAX_CONTACTS);
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  CHECK(!n.a.discover(n.b));                    // refused
  CHECK(n.a.fullCalls == 1);
}

TEST(a_full_list_replaces_the_oldest_non_favourite) {
  Net n;
  n.a.replaceWhenFull = true;
  fill(n, MAX_CONTACTS);
  n.b.become(1000, "Node00");                   // the oldest is a favourite: protected
  n.a.favourite(n.b);
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  CHECK(n.a.discover(n.b));
  CHECK(n.a.contacts() == MAX_CONTACTS);
  CHECK(n.a.replaced.size() == 1 && n.a.replaced[0] == "Node01");
  n.b.become(1000, "Node00");
  CHECK(n.a.discover(n.b));
  n.b.become(1001, "Node01");
  CHECK(!n.a.discover(n.b));
  // and the friend's messages can now be read
  n.b.become(77, "Friend");
  n.a.advertise();                              // so that the friend knows A
  n.run();
  CHECK(n.b.discover(n.a));
  n.b.send(n.a, "can you read me?");
  n.run();
  CHECK(!n.a.inbox.empty() && n.a.inbox.back() == "can you read me?");
}

TEST(a_list_of_favourites_only_still_refuses) {
  Net n;
  n.a.replaceWhenFull = true;
  fill(n, MAX_CONTACTS);
  for (int i = 0; i < MAX_CONTACTS; i++) {
    char name[16];
    snprintf(name, sizeof(name), "Node%02d", i);
    n.b.become(1000 + i, name);
    n.a.favourite(n.b);
  }
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  CHECK(!n.a.discover(n.b));
  CHECK(n.a.replaced.empty());
  CHECK(n.a.fullCalls == 1);                    // the firmware is told, and tells the user
}

// ---------------------------------------------------------------- MESSAGING-12: the archive behind the table

// The repeaters of a busy mesh: each advert is a new node for A (one radio, many identities)
static void repeaterBurst(Net& n, int count, uint32_t firstSeed) {
  for (int i = 0; i < count; i++) {
    char name[16];
    snprintf(name, sizeof(name), "Rpt%02d", i);
    n.b.become(firstSeed + i, name);
    n.b.flood(n.b.advertRepeater(name));
    g_now += 1500;
    n.run(500);
  }
}

TEST(a_busy_mesh_pushed_a_friend_out_of_the_table) {   // the bug reported on 2026-11-18, without the archive
  Net n;
  n.a.replaceWhenFull = true;
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  CHECK(n.a.discover(n.b));
  n.a.advertise();
  n.run();
  repeaterBurst(n, MAX_CONTACTS, 5000);   // a day of repeater adverts: the friend is the oldest, replaced
  n.b.become(77, "Friend");
  CHECK(!n.a.discover(n.b));
  n.b.send(n.a, "are you there?");
  n.run();
  CHECK(n.a.inbox.empty());               // not decrypted: this is the bug
}

TEST(with_the_archive_a_friend_outside_the_table_is_read_and_comes_back) {
  Net n;
  FakeStorage disk;
  disk.setAtomic(true);
  NodeArchive archive(disk);
  NodeBook book(archive);
  n.book = &book;
  n.a.attachArchive(&book);
  n.a.replaceWhenFull = true;
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  CHECK(n.a.discover(n.b));
  n.a.advertise();
  n.run();
  repeaterBurst(n, MAX_CONTACTS + 5, 5000);
  CHECK(n.a.contacts() == 1);              // repeaters stay in the archive: the table keeps the friend
  n.b.become(77, "Friend");
  CHECK(n.a.discover(n.b));
  NodeRecord r;
  const uint8_t id[] = {0};
  (void)id;
  int stored = 0;
  struct Count : NodeVisitor { int n = 0; bool visit(const NodeRecord&) override { n++; return true; } } c;
  book.flushAll();
  for (int next = 0; next >= 0;) next = archive.scan(next, 16, c);
  stored = c.n;
  CHECK(stored == MAX_CONTACTS + 5 + 1);   // every node heard: the friend and the repeaters
  CHECK(n.a.archiveStats().adverts >= (uint32_t)(MAX_CONTACTS + 6));
  n.b.send(n.a, "still here");
  n.run();
  CHECK(!n.a.inbox.empty() && n.a.inbox.back() == "still here");
  CHECK(n.a.archiveStats().ecdh == 0);     // a contact of the table: the archive was not even read
}

TEST(a_message_from_a_node_only_in_the_archive_is_decrypted_and_acknowledged) {
  Net n;
  FakeStorage disk;
  disk.setAtomic(true);
  NodeArchive archive(disk);
  NodeBook book(archive);
  n.book = &book;
  n.a.attachArchive(&book);
  n.a.replaceWhenFull = true;
  // Fill the table with people (they do enter it), the friend first so that it is the oldest
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  n.a.advertise();
  n.run();
  CHECK(n.b.discover(n.a));
  g_now += 1500;
  fill(n, MAX_CONTACTS);                   // people: they push the friend out of the table
  n.b.become(77, "Friend");
  CHECK(!n.a.discover(n.b));
  NodeRecord r;
  CHECK(book.get(n.b.id().pub_key, r));    // but the archive kept it
  CHECK(!r.has(NodeRecord::InContacts));

  n.b.acks = 0;
  n.b.send(n.a, "from the archive");
  n.run();
  CHECK(!n.a.inbox.empty() && n.a.inbox.back() == "from the archive");
  CHECK(n.a.discover(n.b));                // back in the table
  CHECK(n.a.archiveStats().broughtBack == 1);
  CHECK(n.a.archiveStats().ecdh >= 1);
  CHECK(n.b.acks == 1);                    // and A answered with the ACK, like for any contact
  CHECK(book.get(n.b.id().pub_key, r));
  CHECK(r.has(NodeRecord::InContacts));
}

TEST(sending_to_a_conversation_whose_contact_left_brings_it_back) {
  Net n;
  FakeStorage disk;
  disk.setAtomic(true);
  NodeArchive archive(disk);
  NodeBook book(archive);
  n.book = &book;
  n.a.attachArchive(&book);
  n.a.replaceWhenFull = true;
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  n.a.advertise();
  n.run();
  g_now += 1500;
  fill(n, MAX_CONTACTS);
  n.b.become(77, "Friend");
  CHECK(!n.a.discover(n.b));
  ContactInfo* c = n.a.bringBack(n.b.id().pub_key, 6);   // a conversation key holds 6 bytes of the key
  CHECK(c != nullptr);
  CHECK(n.a.discover(n.b));
  CHECK(c && strcmp(c->name, "Friend") == 0);
  n.a.send(n.b, "I found you again");
  n.run();
  CHECK(!n.b.inbox.empty() && n.b.inbox.back() == "I found you again");
}

TEST(forged_packets_cost_a_bounded_number_of_key_exchanges) {
  Net n;
  FakeStorage disk;
  disk.setAtomic(true);
  NodeArchive archive(disk);
  NodeBook book(archive);
  n.book = &book;
  n.a.attachArchive(&book);
  n.a.advertise();
  n.run();
  // Archive many nodes sharing B's first key byte would need key grinding; instead: B is archived and out of the
  // table, and sends many messages that fail to decrypt for everyone but B... the budget counts each candidate tried.
  n.b.become(77, "Friend");
  n.b.advertise();
  n.run();
  CHECK(n.b.discover(n.a));
  ContactInfo* friendInA = n.a.contact(n.b);
  CHECK(friendInA != nullptr);
  if (friendInA) n.a.removeContact(*friendInA);   // out of the table, still in the archive
  CHECK(!n.a.discover(n.b));
  for (int i = 0; i < ArchivingChatMesh::ECDH_PER_MINUTE + 10; i++) {
    n.b.sendGarbledTo(n.a);                // the right sender ID, a MAC no secret matches
    n.run(200);
  }
  CHECK(n.a.archiveStats().ecdh <= (uint32_t)ArchivingChatMesh::ECDH_PER_MINUTE);
  CHECK(n.a.archiveStats().ecdhRefused > 0);
  CHECK(n.a.inbox.empty());
}

// Breakage test (improvement batch A): anything can come over the air. Real frames of this network, damaged, cut or
// replaced by random bytes (at most 255, what the radio delivers), go into A's receiver; A must survive (no crash, no
// memory error under `make asan`) and still exchange messages with B afterwards.
// ---------------------------------------------------------------- telemetry (batch B1)

static int readings(const telemetry::Request& q, telemetry::Reading* r) {
  return telemetry::decode(q.data(), q.size(), r, 8);
}

TEST(telemetry_round_trip_through_the_repeater) {
  Net n;
  n.meet();
  n.b.self.batteryMv = 3870;
  n.b.self.mcuTempC = 31.5f;
  n.b.self.hasPos = true;
  n.b.self.lat = 47.2184;
  n.b.self.lon = -1.5536;
  // Nobody (the default): the request arrives, no answer goes back
  CHECK(n.a.askTelemetry(n.b) == MSG_SEND_SENT_FLOOD);
  n.run();
  CHECK(n.b.telemetryRequestsSeen == 1);
  CHECK(n.a.asked.state() == telemetry::Request::State::Waiting);
  n.run(30000);
  n.a.asked.tick(g_now);
  CHECK(n.a.asked.state() == telemetry::Request::State::NoAnswer);
  // Everyone, location not shared: battery and temperature come back, matched by the tag
  n.b.telemetryMode = telemetry::EVERYONE;
  n.a.askTelemetry(n.b);
  n.run();
  CHECK(n.a.asked.state() == telemetry::Request::State::Answered);
  telemetry::Reading r[8];
  CHECK(readings(n.a.asked, r) == 2);
  CHECK(r[0].type == telemetry::VOLTAGE && fabs(r[0].v[0] - 3.87) < 1e-9);
  CHECK(r[1].type == telemetry::TEMPERATURE && fabs(r[1].v[0] - 31.5) < 1e-9);
  // The answer to a flood request taught A the path: the next request goes direct
  CHECK(n.a.contact(n.b)->out_path_len != OUT_PATH_UNKNOWN);
  n.b.shareLocation = true;
  CHECK(n.a.askTelemetry(n.b) == MSG_SEND_SENT_DIRECT);
  n.run();
  CHECK(n.a.asked.state() == telemetry::Request::State::Answered);
  CHECK(readings(n.a.asked, r) == 3);   // 23 bytes padded to 28: the padding is not read as readings
  CHECK(r[2].type == telemetry::GPS && fabs(r[2].v[0] - 47.2184) < 1e-9 && fabs(r[2].v[1] + 1.5536) < 1e-9);
  // The asker can say what it does not want (the app's inverse mask): no position
  n.a.askTelemetry(n.b, telemetry::PERM_LOCATION);
  n.run();
  CHECK(readings(n.a.asked, r) == 2);
}

TEST(telemetry_for_favourites_only) {
  Net n;
  n.meet();
  n.b.telemetryMode = telemetry::FAVOURITES;
  n.b.self.batteryMv = 4000;
  n.a.askTelemetry(n.b);
  n.run();
  CHECK(n.a.asked.state() == telemetry::Request::State::Waiting);   // A is not one of B's favourites
  n.b.favourite(n.a);
  n.a.askTelemetry(n.b);
  n.run();
  CHECK(n.a.asked.state() == telemetry::Request::State::Answered);
  // A stray answer (another tag) is not taken for ours
  const uint32_t before = n.a.asked.size();
  CHECK(!n.a.asked.onResponse(n.a.asked.tag() + 1, nullptr, 0, g_now));
  CHECK(n.a.asked.size() == before);
}

// ---------------------------------------------------------------- trace route (batch B2)

TEST(trace_goes_through_the_repeaters_and_back) {
  for (int bytes = 1; bytes <= 3; bytes++) {
    Chain n;
    n.a.floods.configure(bytes, "");
    n.b.floods.configure(bytes, "");
    n.meet();
    CHECK(n.a.send(n.b, "hello") == MSG_SEND_SENT_FLOOD);   // the ACK teaches A the route
    n.run();
    ContactInfo* c = n.a.contact(n.b);
    CHECK(c->out_path_len != OUT_PATH_UNKNOWN && (c->out_path_len & 63) == 2);
    const size_t sent = n.a.traceTo(n.b, 0xC0FFEE00u + bytes);
    const int id = bytes >= 2 ? 2 : 1;
    CHECK(sent == (size_t)(3 * id));                       // R1 R2 R1
    n.run();
    CHECK(n.a.traced.state() == traceroute::Request::State::Answered);
    const traceroute::Result& r = n.a.traced.result();
    CHECK(r.count == 4 && r.idBytes == id);
    CHECK(r.link[0].fromSelf && !memcmp(r.link[0].to, n.first.id().pub_key, id));
    CHECK(!memcmp(r.link[1].from, n.first.id().pub_key, id) && !memcmp(r.link[1].to, n.second.id().pub_key, id));
    CHECK(!memcmp(r.link[2].from, n.second.id().pub_key, id) && !memcmp(r.link[2].to, n.first.id().pub_key, id));
    CHECK(r.link[3].toSelf && !memcmp(r.link[3].from, n.first.id().pub_key, id));
    for (int i = 0; i < r.count; i++) CHECK(fabs(r.link[i].snr + 7.5f) < 1e-6);   // the fake radio's SNR
    CHECK(n.b.inbox.size() == 1);                          // B never sees the trace as a message
  }
}

TEST(a_trace_to_a_direct_neighbour_is_not_sent) {
  Net n;
  n.meet();
  // Through the one repeater: R only
  n.a.send(n.b, "x");
  n.run();
  CHECK(n.a.traceTo(n.b, 7) == 1);
  n.run();
  CHECK(n.a.traced.state() == traceroute::Request::State::Answered && n.a.traced.result().count == 2);
  // No route known: nothing sent
  Net m;
  m.meet();
  CHECK(m.a.traceTo(m.b, 8) == 0);
  CHECK(m.a.traced.state() == traceroute::Request::State::Idle);
}

// ---------------------------------------------------------------- repeater administration (batch C)

struct AdminNet {
  FakeRadio ra, rr;
  ChatNode a{ra, 11};
  AdminRepeater r{rr, 77};
  AdminNet() {
    link(ra, rr);
    a.start("Alice");
    r.start();
    r.advertise();
    run();
  }
  void run(int ms = 3000) {
    for (int t = 0; t < ms; t += 10) {
      g_now += 10;
      a.loop();
      r.loop();
    }
  }
};

TEST(repeater_admin_login_status_neighbours_commands) {
  AdminNet n;
  using S = repadmin::Session;
  CHECK(n.a.adminLogin(n.r.id(), "secret"));
  n.run();
  CHECK(n.a.admin.state() == S::State::Ready && n.a.admin.admin());
  // Status
  CHECK(n.a.adminAsk(S::Ask::Status));
  n.run();
  CHECK(n.a.admin.hasStatus() && n.a.admin.pending() == S::Ask::None);
  CHECK(n.a.admin.status().battMv == 4123 && n.a.admin.status().noiseFloor == -110);
  CHECK(n.a.admin.status().upSecs == 2 * 86400 + 3600 && fabs(n.a.admin.status().lastSnr - 5.5f) < 1e-6);
  // Neighbours: strongest first as asked; 4 key bytes each
  n.r.neighbours.push_back({{0xA1, 1, 2, 3}, 24});
  n.r.neighbours.push_back({{0xB2, 4, 5, 6}, -12});
  CHECK(n.a.adminAsk(S::Ask::Neighbours));
  n.run();
  CHECK(n.a.admin.neighbourCount() == 2 && n.a.admin.neighbourTotal() == 2);
  CHECK(n.a.admin.neighbour(0).prefix[0] == 0xA1 && fabs(n.a.admin.neighbour(1).snr + 3.0f) < 1e-6);
  CHECK(n.a.admin.neighbour(1).heardSecsAgo == 120);
  // Clock sync: the repeater was behind, it takes our time
  CHECK(n.a.adminCommand("clock sync"));
  n.run();
  CHECK(!strncmp(n.a.admin.lastReply(), "OK - clock set", 14));
  CHECK(n.r.clock > 1793541600);
  CHECK(n.a.adminCommand("advert"));
  n.run();
  CHECK(n.r.adverts == 1 && !strcmp(n.a.admin.lastReply(), "OK - Advert sent"));
  // Reboot: no answer, the request times out but the session stays
  CHECK(n.a.adminCommand("reboot"));
  n.run(20000);
  n.a.admin.tick(g_now);
  CHECK(n.r.reboots == 1 && n.a.admin.timedOut() && n.a.admin.state() == S::State::Ready);
}

TEST(repeater_admin_wrong_password_and_guest) {
  AdminNet n;
  using S = repadmin::Session;
  CHECK(n.a.adminLogin(n.r.id(), "nope"));
  n.run(20000);
  n.a.admin.tick(g_now);
  CHECK(n.a.admin.state() == S::State::Failed && n.a.admin.timedOut());
  // Guest: status yes, CLI commands ignored (admins only)
  CHECK(n.a.adminLogin(n.r.id(), "guest"));
  n.run();
  CHECK(n.a.admin.state() == S::State::Ready && !n.a.admin.admin());
  CHECK(n.a.adminAsk(S::Ask::Status));
  n.run();
  CHECK(n.a.admin.hasStatus());
  CHECK(n.a.adminCommand("advert"));
  n.run(20000);
  n.a.admin.tick(g_now);
  CHECK(n.r.adverts == 0 && n.a.admin.timedOut());
}

// ---------------------------------------------------------------- encrypted SD backup (SECURITY-1, batch D4)

static std::vector<uint8_t> unhex(const char* h) {
  std::vector<uint8_t> v;
  for (; h[0] && h[1]; h += 2) { unsigned x; sscanf(h, "%2x", &x); v.push_back((uint8_t)x); }
  return v;
}

TEST(backup_crypto_reference_vectors) {
  // PBKDF2-HMAC-SHA256, RFC 7914 section 11: "passwd" / "salt", 1 iteration, 64 bytes
  uint8_t dk[64];
  backupcrypto::pbkdf2Sha256((const uint8_t*)"passwd", 6, (const uint8_t*)"salt", 4, 1, dk, 64);
  CHECK(unhex("55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783") ==
        std::vector<uint8_t>(dk, dk + 64));
  // and "Password" / "NaCl", 80000 iterations
  backupcrypto::pbkdf2Sha256((const uint8_t*)"Password", 8, (const uint8_t*)"NaCl", 4, 80000, dk, 64);
  CHECK(unhex("4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56a1d425a1225833549adb841b51c9b3176a272bdebba1d078478f62b397f33c8d") ==
        std::vector<uint8_t>(dk, dk + 64));
  // AES-256-GCM, test case 16 of the GCM specification (McGrew and Viega)
  const auto key = unhex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308");
  const auto iv = unhex("cafebabefacedbaddecaf888");
  const auto pt = unhex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
  const auto aad = unhex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
  const auto ct = unhex("522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662");
  const auto tag = unhex("76fc6ece0f4e1768cddf8853bb2d551b");
  backupcrypto::Gcm g;
  CHECK(g.begin(key.data(), iv.data(), aad.data(), aad.size()));
  std::vector<uint8_t> out(pt.size());
  g.encrypt(out.data(), pt.data(), 20);              // in two pieces, as the backup streams it
  g.encrypt(out.data() + 20, pt.data() + 20, pt.size() - 20);
  uint8_t t[16];
  g.tag(t);
  CHECK(out == ct && std::vector<uint8_t>(t, t + 16) == tag);
  CHECK(g.begin(key.data(), iv.data(), aad.data(), aad.size()));
  g.decrypt(out.data(), ct.data(), ct.size());
  CHECK(out == pt && g.check(tag.data()));
}

TEST(backup_sealed_round_trip_wrong_passphrase_and_tampering) {
  using namespace backupfile;
  // Seal: header as authenticated data, records encrypted, tag at the end (what DeviceBackup writes)
  SealedHeader h{MAGIC, V_SEALED, CIPHER_PBKDF2_AES256GCM, 2000, {}, {}};
  for (int i = 0; i < 16; i++) h.salt[i] = (uint8_t)(i * 7 + 1);
  for (int i = 0; i < 12; i++) h.iv[i] = (uint8_t)(i * 13 + 5);
  std::vector<uint8_t> body = {0, 3, 0, 0, 0, 'k', 'e', 'y', 2, 2, 0, 0, 0, 'c', 'h'};
  auto seal = [&](const char* pass) {
    uint8_t key[32];
    backupcrypto::pbkdf2Sha256((const uint8_t*)pass, strlen(pass), h.salt, 16, h.iterations, key, 32);
    std::vector<uint8_t> f((uint8_t*)&h, (uint8_t*)&h + sizeof(h));
    std::vector<uint8_t> c(body.size());
    backupcrypto::Gcm g;
    g.begin(key, h.iv, &h, sizeof(h));
    g.encrypt(c.data(), body.data(), body.size());
    uint8_t t[16];
    g.tag(t);
    f.insert(f.end(), c.begin(), c.end());
    f.insert(f.end(), t, t + 16);
    return f;
  };
  auto open = [&](const std::vector<uint8_t>& f, const char* pass, std::vector<uint8_t>* plain) {
    if (kind(f.data(), f.size()) != Kind::Sealed || f.size() < sizeof(SealedHeader) + TAG_SIZE) return false;
    SealedHeader fh;
    memcpy(&fh, f.data(), sizeof(fh));
    uint8_t key[32];
    backupcrypto::pbkdf2Sha256((const uint8_t*)pass, strlen(pass), fh.salt, 16, fh.iterations, key, 32);
    const size_t n = f.size() - sizeof(fh) - TAG_SIZE;
    std::vector<uint8_t> p(n);
    backupcrypto::Gcm g;
    g.begin(key, fh.iv, f.data(), sizeof(fh));
    g.decrypt(p.data(), f.data() + sizeof(fh), n);
    if (!g.check(f.data() + sizeof(fh) + n)) return false;
    if (plain) *plain = p;
    return true;
  };
  const auto f = seal("correct horse");
  std::vector<uint8_t> back;
  CHECK(open(f, "correct horse", &back) && back == body);
  RecordParser p(4);
  CHECK(p.feed(back.data(), back.size(), nullptr) && p.complete() && p.files() == 2);
  CHECK(!open(f, "correct hors", nullptr));          // a wrong passphrase fails the tag: nothing would be written
  CHECK(!open(f, "", nullptr));
  for (size_t i = 0; i < f.size(); i += 3) {         // any byte changed, header included, fails too
    auto t = f;
    t[i] ^= 0x40;
    CHECK(!open(t, "correct horse", nullptr));
  }
  auto shortFile = f;
  shortFile.resize(30);
  CHECK(!open(shortFile, "correct horse", nullptr));
}

// ---------------------------------------------------------------- range test probe (batch G)

TEST(a_probe_measures_both_directions_of_a_repeater_link) {
  for (int id = 1; id <= 2; id++) {
    Net n;
    n.meet();
    CHECK(n.a.probe(n.r.id(), 0xBEEF0000u + id, id));
    n.run();
    CHECK(n.a.traced.state() == traceroute::Request::State::Answered);
    const traceroute::Result& r = n.a.traced.result();
    CHECK(r.count == 2 && r.idBytes == id);
    CHECK(r.link[0].fromSelf && !memcmp(r.link[0].to, n.r.id().pub_key, id));    // how the repeater heard A
    CHECK(r.link[1].toSelf && !memcmp(r.link[1].from, n.r.id().pub_key, id));    // how A heard the repeater
    CHECK(fabs(r.link[0].snr + 7.5f) < 1e-6 && fabs(r.link[1].snr + 7.5f) < 1e-6);
    CHECK(n.b.traced.state() == traceroute::Request::State::Idle);              // B heard it too: not its trace
  }
  // A repeater that is not there: no answer
  Net m;
  m.meet();
  mesh::LocalIdentity ghost;
  memset(ghost.pub_key, 0x77, PUB_KEY_SIZE);
  CHECK(m.a.probe(ghost, 1));
  m.run(10000);
  m.a.traced.tick(g_now);
  CHECK(m.a.traced.state() == traceroute::Request::State::NoAnswer);
}

TEST(random_frames_from_the_air_do_not_break_a_node) {
  Net n;
  n.meet();
  n.a.joinPublic();
  n.b.joinPublic();
  n.b.sendChannel("hello channel");
  n.run();
  n.b.send(n.a, "hello direct");
  n.run();
  std::vector<std::vector<uint8_t>> real;
  for (FakeRadio* r : {&n.ra, &n.rb, &n.rr}) for (auto& f : r->onAir) real.push_back(f);
  CHECK(real.size() >= 4);
  uint32_t s = 0xF0221;
  auto rnd = [&s]() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; };
  for (int i = 0; i < 20000; i++) {
    std::vector<uint8_t> f;
    const int kind = (int)(rnd() % 4);
    if (kind == 0) {                                   // random bytes
      f.resize(rnd() % 256);
      for (auto& b : f) b = (uint8_t)rnd();
    } else {                                           // a real frame, damaged
      f = real[rnd() % real.size()];
      const int edits = 1 + (int)(rnd() % 4);
      for (int e = 0; e < edits && !f.empty(); e++) f[rnd() % f.size()] ^= (uint8_t)(1u << (rnd() % 8));
      if (kind == 2) f.resize(rnd() % (f.size() + 1));  // cut
      if (kind == 3 && f.size() < 255) f.resize(f.size() + rnd() % (256 - f.size()), (uint8_t)rnd());   // too long
    }
    if (f.size() > 255) f.resize(255);
    n.ra.inbox.push_back(f);
    g_now += 10;
    n.a.loop();
  }
  n.ra.inbox.clear();
  n.run();
  // A still works with B
  const size_t before = n.b.inbox.size();
  CHECK(n.a.send(n.b, "still alive") != MSG_SEND_FAILED);
  n.run();
  CHECK(n.b.inbox.size() == before + 1 && n.b.inbox.back() == "still alive");
}

int main() {
  for (auto& t : g_tests) {
    g_test = t.first;
    int before = g_failed;
    t.second();
    printf("%s %s\n", g_failed == before ? "ok  " : "FAIL", t.first);
  }
  printf("== wire tests (real MeshCore): %d tests, %d checks, %d failure(s)\n", (int)g_tests.size(), g_checks, g_failed);
  return g_failed ? 1 : 0;
}
