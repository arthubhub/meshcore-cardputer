#pragma once
// MeshCore chat node for the standalone Cardputer firmware.
// BaseChatMesh does the networking (unchanged MeshCore code); this class adds what the
// phone app normally does: message history, delivery tracking with retries, contacts and
// channels persistence, and exposes it all to the UI through MeshService.
#include <Arduino.h>
#include "../core/drivers/DistanceRecords.h"
#include "ArchivingChatMesh.h"
#include <helpers/SimpleMeshTables.h>
#include "../core/Services.h"
#include "DeviceServices.h"
#include "ContactPositions.h"
#include "FloodPolicy.h"
#include "LittleFsStorage.h"
#include "PacketSdLogger.h"
#include "DeviceNodeArchive.h"
#include "../core/drivers/NodeMatchCache.h"
#include "../core/drivers/TrafficTracer.h"
#include "../core/drivers/EchoTracker.h"
#include "../core/drivers/ConversationTimers.h"
#include "../core/drivers/QuickReplies.h"
#include "../core/drivers/Telemetry.h"
#include "../core/drivers/TraceRoute.h"
#include "../core/drivers/RepeaterAdmin.h"
#include "../core/drivers/ReachQueue.h"

// Since MESSAGING-12 the contact table is backed by the node archive (ArchivingChatMesh, DeviceNodeArchive): every node
// heard is kept on flash, only people enter the table by themselves, and a node outside the table is brought back when
// it writes to us or when we write to it.
class CardputerMesh : public ArchivingChatMesh, public MeshService {
public:
  CardputerMesh(mesh::Radio& radio, mesh::RNG& rng, mesh::RTCClock& rtc, SimpleMeshTables& tables,
                DeviceSettings& settings);

  void begin();   // identity, contacts, channels, message index (cpadv::dataFs() must be mounted)
  void loop();    // mesh + retries + deferred saves; call as often as possible
  bool started() const { return _started; }
  // Before a backup, a restart or a mode switch: everything on flash, the archive's queue included
  void flush() { if (_started) { saveContacts(); _store.flush(); _nodes.flushAll(); } }
  void archiveSummary(char* out, size_t n) { _nodes.summary(out, n); }
  // Console `nodes`: test hearings (fill), a full count (count), removal of every bucket file (wipe)
  void archiveCommand(const char* args);
  void archiveTestLoop();             // `nodes fill`: one made-up hearing per pass of loop()
  void setGps(GpsService* gps) { _gps = gps; }

  // ---- MeshService ----
  const char* selfName() override { return _settings.get().nodeName; }
  MessageStore& messages() override { return _store; }
  bool sendText(const ConvKey& to, const char* text) override;
  int maxTextLen(const ConvKey& to) override;
  int contactCount() override { return getNumContacts(); }
  int contactCapacity() override { return MAX_CONTACTS; }
  bool contactAt(int i, ContactView& out) override;
  bool findContact(const ConvKey& key, ContactView& out) override;
  int findNodes(const uint8_t* hash, int bytes, bool relaysOnly, NodeMatch* out, int max) override;
  bool setFavourite(const ConvKey& key, bool fav) override;
  bool removeContact(const ConvKey& key) override;
  bool resetPath(const ConvKey& key) override;
  bool sendAdvert(bool flood, bool withPosition) override;
  bool joinChannel(const char* name) override;
  bool leaveChannel(const ConvKey& key) override;
  bool pollEvent(MeshEvent& out) override;
  int neighbours(NeighbourInfo* out, int max) override;
  RadioStats radioStats() override;
  bool startDiscovery() override;
  const NodeDiscovery& discovery() const override { return _discovery; }
  bool requestTelemetry(const ConvKey& key) override;
  const telemetry::Request* telemetryRequest() const override { return &_telemetry; }
  bool startTrace(const ConvKey& key) override;
  bool probeRepeater(const ConvKey& node) override;
  bool selfPublicKey(uint8_t* out32) override;
  bool adminLogin(const ConvKey& node, const char* password) override;
  bool adminAsk(uint8_t what) override;
  bool adminCommand(const char* cli) override;
  const repadmin::Session* adminSession() const override { return &_admin; }
  bool channelSecret(const ConvKey& key, char* name, size_t n, uint8_t* secret16) override;
  const traceroute::Request* traceRequest() const override { return &_trace; }
  const PacketLog& packetLog() const override { return _packets; }
  TrafficTracer& tracer() override { return _tracer; }
  ConversationTimers& timers() override { return _timers; }
  QuickReplies& quickReplies() override { return _quick; }
  const DistanceRecords& records() const override { return _records; }
  void clearPacketLog() override { _packets.clear(); }
  bool setPacketCapture(bool on) override;
  bool packetCapture() const override { return _capture.active(); }
  const FloodPolicy& floods() { syncFloods(); return _floods; }

protected:
  // ---- ArchivingChatMesh ----
  uint32_t nowMs() const override { return millis(); }
  int lastRssi() const override;
  int archiveCandidates() const override;   // ECDH takes 14 ms at 240 MHz, 43 ms at 80 (bench ecdh)
  void onBroughtBack(const ContactInfo& c) override;

  // ---- BaseChatMesh / Mesh ----
  float getAirtimeBudgetFactor() const override { return 1.0f; }
  int calcRxDelay(float score, uint32_t air_time) const override { return 0; }
  bool allowPacketForward(const mesh::Packet* packet) override { return false; }   // client, not a repeater
  void sendFloodScoped(const ContactInfo& recipient, mesh::Packet* pkt, uint32_t delay_millis = 0) override;
  void sendFloodScoped(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t delay_millis = 0) override;
  void logRx(mesh::Packet* packet, int len, float score) override;
  void logTx(mesh::Packet* packet, int len) override;
  void onControlDataRecv(mesh::Packet* packet) override;
  void onAdvertRecv(mesh::Packet* packet, const mesh::Identity& id, uint32_t timestamp, const uint8_t* app_data,
                    size_t app_data_len) override;
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override;
  // A full list replaces the oldest non-favourite instead of refusing new contacts (VALIDATION-11)
  bool shouldOverwriteWhenFull() const override { return true; }
  void onContactOverwrite(const uint8_t* pub_key) override;
  void onContactsFull() override;
  void onContactPathUpdated(const ContactInfo& contact) override;
  ContactInfo* processAck(const uint8_t* data) override;
  void onMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp, const char* text) override;
  void onCommandDataRecv(const ContactInfo& contact, mesh::Packet*, uint32_t, const char* text) override;
  void onCLICommandRecv(const ContactInfo&, mesh::Packet*, uint32_t, const char*, char*) override {}
  void onSignedMessageRecv(const ContactInfo& contact, mesh::Packet* pkt, uint32_t sender_timestamp,
                           const uint8_t* sender_prefix, const char* text) override;
  uint32_t calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const override;
  uint32_t calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const override;
  void onSendTimeout() override {}   // timeouts are tracked per message in loop()
  void onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp,
                            const char* text) override;
  // Telemetry (B1): answered like the companion, as allowed by Settings > Telemetry to
  uint8_t onContactRequest(const ContactInfo& contact, uint32_t senderTimestamp, const uint8_t* data, uint8_t len,
                           uint8_t* reply) override;
  void onContactResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) override;
  void onTraceRecv(mesh::Packet* pkt, uint32_t tag, uint32_t authCode, uint8_t flags, const uint8_t* snrs,
                   const uint8_t* hashes, uint8_t hashLen) override;

private:
  static constexpr int MAX_PENDING = 8;
  static constexpr int MAX_ATTEMPTS = 3;
  static constexpr int MAX_EVENTS = 8;
  static constexpr int MAX_NEIGHBOURS = 12;
  static constexpr int DEDUP = 12;

  struct Pending {
    ConvKey key;
    uint32_t seq;
    uint32_t ts;              // sender timestamp, identical for every attempt
    uint32_t acks[MAX_ATTEMPTS];
    uint32_t deadline;        // millis
    uint8_t attempts;
    bool used;
  };
  struct Neighbour { uint8_t prefix[6]; int8_t snrX4; uint32_t heardMs; };

  static ConvKey directKey(const uint8_t* pubKey);
  static ConvKey channelKey(const mesh::GroupChannel& ch);
  ContactInfo* contactFor(const ConvKey& key);
  ContactInfo* contactOrArchived(const ConvKey& key);   // brings an archived node back into the table to write to it
  int channelIndexFor(const ConvKey& key);
  void toView(const ContactInfo& c, ContactView& out);
  void storeIncoming(const ContactInfo& from, mesh::Packet* pkt, uint32_t senderTs, const char* text);
  bool isDuplicate(const uint8_t* prefix, uint32_t ts, const char* text);
  bool transmit(Pending& p, StoredMsg& m, ContactInfo& c);
  void checkPending();
  void pushEvent(MeshEvent::Type t, const ConvKey& k, const char* title, const char* text);
  void syncFloods();                  // follows the settings
  void markContactsDirty();           // saved a few seconds later, with the next changes
  void recordPacket(const mesh::Packet& p, int len, bool tx);
  void checkAirtime(uint32_t now);
  void checkContactCapacity();
  void checkEchoes(uint32_t now);

  void loadIdentity();
  void loadContacts();
  void saveContacts();
  void loadChannels();
  void saveChannels();
  bool addChannelSecret(const char* name, const uint8_t* secret, int len);
  void rebuildContactOrder();

  DeviceSettings& _settings;
  GpsService* _gps = nullptr;
  LittleFsStorage _storage;
  DeviceNodeArchive _nodes;
  NodeMatchCache _matchCache;
  NodeDiscovery _discovery;
  telemetry::Request _telemetry;   // the one request in flight (B1)
  traceroute::Request _trace;      // the trace in flight (B2)
  repadmin::Session _admin;        // the repeater being administered (batch C)
  ContactInfo* _adminContact = nullptr;
  ReachQueue _reach;               // MESSAGING-17: messages waiting for their contact
  void reachHeard(const ConvKey& key);
  bool resendStored(const ConvKey& key, uint32_t seq);
  ContactPositions _positions;
  FloodPolicy _floods;
  PacketLog _packets;
  TrafficTracer _tracer;               // fed by _packets (its observer): the live packet tracer
  EchoTracker _echoes;                 // fed by _packets: repeaters heard relaying what we sent (RADIO-13)
  ConversationTimers _timers;          // disappearing messages (MESSAGING-20), swept by the loop
  QuickReplies _quick;                 // MESSAGING-3
  DistanceRecords _records;            // RADIO-18
  uint32_t _lastSweep = 0;
  void offerDistance(const char* name, int32_t latE6, int32_t lonE6, int hops);
  PacketSdLogger _capture;
  AirtimeMeter _airtime;
  ContactCapacity _capacity;
  uint32_t _blockedNoticeMs = 0;
  uint32_t _lastAirtimeCheck = 0;
  MessageStore _store;
  bool _started = false;

  Pending _pending[MAX_PENDING] = {};
  MeshEvent _events[MAX_EVENTS];
  uint8_t _evHead = 0, _evCount = 0;
  Neighbour _nbs[MAX_NEIGHBOURS] = {};
  struct { uint32_t key; uint32_t hash; } _dedup[DEDUP] = {};
  uint8_t _dedupPos = 0;

  uint16_t _order[MAX_CONTACTS] = {};   // contact slots sorted for the UI
  int _orderCount = 0;
  bool _orderDirty = true;
  bool _contactsDirty = false;
  uint32_t _contactsDirtySince = 0;
  uint32_t _lastFlush = 0;
  int _testFill = 0;                  // made-up hearings still to queue (console `nodes fill`)
  uint32_t _testSeed = 0, _testLastMs = 0, _testQueuedMs = 0, _testPeriodMs = 50, _testMaxGapMs = 0, _testDropped = 0;
};
