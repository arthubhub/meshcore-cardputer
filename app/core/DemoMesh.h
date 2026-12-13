#pragma once
#include "drivers/TrafficTracer.h"
#include "drivers/DistanceRecords.h"
#include "drivers/EchoTracker.h"
#include "drivers/ConversationTimers.h"
#include "drivers/QuickReplies.h"
#include "drivers/Telemetry.h"
#include "drivers/TraceRoute.h"
#include "drivers/RepeaterAdmin.h"
#include "drivers/ReachQueue.h"
// Fake MeshCore network, portable (std C++ only). Used by:
//  - the PC simulator, driven step by step by the scenarios (deterministic, bot off);
//  - the Cardputer demo firmware (no LoRa Cap needed): the bot makes characters talk.
// Messages go through the real MessageStore, so history and persistence are the real ones.
#include "Services.h"
#include <deque>
#include <string>
#include <vector>

class DemoMesh : public MeshService {
public:
  DemoMesh(SystemService& sys, SettingsService& settings, Storage& storage);

  void begin();               // loads the message history (storage must be ready)

  // ---- scenario hooks ----
  void addContact(const std::string& name, int hops, bool fav, uint8_t type, bool hasPos, double lat, double lon);
  // Without a route, one is made up from the repeaters among the contacts.
  void receive(const std::string& sender, const std::string& text, const MsgRoute* route = nullptr);   // direct
  void receiveChannel(const std::string& channel, const std::string& sender, const std::string& text,
                      const MsgRoute* route = nullptr);
  void setContactKey(const std::string& name, const std::vector<uint8_t>& keyStart);   // the bytes a route would name
  void hear(const std::string& name, float snr);
  // A repeater in direct range: it answers the next discovery requests, through the real NodeDiscovery.
  void addNearby(const std::string& name, float snrThere, float snrHere);
  void clearNearby();
  // A packet heard on the air, for the packet log: payload type name, as in PacketLog::typeName ("ADV", "TXT"...).
  void hearPacket(const std::string& type, const std::string& from, int hops, float snr, const std::string& region);
  // Telemetry: a contact that never answers (its default answer: battery, temperature, position if known)
  void setTelemetrySilent(const std::string& name, bool silent);
  int waitingCount() const { return _reach.count(); }
  void addAirtime(uint32_t ms);   // transmit time, as if the radio had sent that long
  void reboot();              // flush + reload the message store from the files
  void tick();                // advances the fake network (ACKs, retries, demo bot)
  // Demo firmware: characters chat on Public, reply to direct messages, adverts... (off in tests)
  void enableBot(uint32_t seed);
  void seedDemo();            // first boot of the demo: contacts and a few messages
  static void (*logSink)(const char* line);   // where logf() writes (printf by default)
  bool netAcks = true;        // contacts acknowledge direct messages
  uint32_t netDelayMs = 1500; // ACK round trip
  bool radioBusy = false;     // sendText fails (radio queue full)
  int sentPackets = 0;
  ConvKey keyByName(const std::string& name);   // conversation or contact by name

  // ---- MeshService ----
  const char* selfName() override { return _settings.get().nodeName; }
  MessageStore& messages() override { return _store; }
  bool sendText(const ConvKey& to, const char* text) override;
  int maxTextLen(const ConvKey& to) override;
  int contactCount() override { return (int)_contacts.size(); }
  int contactCapacity() override { return capacity; }
  int capacity = 100;         // as MAX_CONTACTS on the Cardputer; scenarios lower it
  bool contactAt(int i, ContactView& out) override;
  bool findContact(const ConvKey& key, ContactView& out) override;
  bool setFavourite(const ConvKey& key, bool fav) override;
  bool removeContact(const ConvKey& key) override;
  bool resetPath(const ConvKey& key) override;
  bool sendAdvert(bool flood, bool withPosition) override;
  GpsService* gps = nullptr;
  int advertsWithPosition = 0;
  double lastAdvertLat = 0, lastAdvertLon = 0;   // as sent (blurred: SECURITY-8)
  bool joinChannel(const char* name) override;
  bool leaveChannel(const ConvKey& key) override;
  bool pollEvent(MeshEvent& out) override;
  int neighbours(NeighbourInfo* out, int max) override;
  RadioStats radioStats() override;
  bool startDiscovery() override;
  bool requestTelemetry(const ConvKey& key) override;
  const telemetry::Request* telemetryRequest() const override { return &_telemetry; }
  bool startTrace(const ConvKey& key) override;
  bool probeRepeater(const ConvKey& node) override;
  bool probeLost = false;   // scenario hook: the probes get no answer
  bool selfPublicKey(uint8_t* out32) override;
  bool adminLogin(const ConvKey& node, const char* password) override;
  bool adminAsk(uint8_t what) override;
  bool adminCommand(const char* cli) override;
  const repadmin::Session* adminSession() const override { return &_admin; }
  int demoReboots = 0, demoAdverts = 0;   // what the fake repeater was told to do (scenarios)
  bool channelSecret(const ConvKey& key, char* name, size_t n, uint8_t* secret16) override;
  const traceroute::Request* traceRequest() const override { return &_trace; }
  void setTraceSnr(float worst) { _traceWorst = worst; }   // scenario hook: the SNR of the weakest link
  const NodeDiscovery& discovery() const override { return _discovery; }
  const PacketLog& packetLog() const override { return _packets; }
  TrafficTracer& tracer() override { return _tracer; }
  ConversationTimers& timers() override { return _timers; }
  QuickReplies& quickReplies() override { return _quick; }
  const DistanceRecords& records() const override { return _records; }
  // Simulator: our last channel message heard back through `repeaters` different repeaters (RADIO-13)
  void echoLast(int repeaters);
  void clearPacketLog() override { _packets.clear(); }
  bool setPacketCapture(bool on) override { _capture = on; return true; }
  bool packetCapture() const override { return _capture; }

private:
  void logf(const char* fmt, ...);
  uint32_t nowUnix() { return _sys.status().unixTime; }
  uint32_t rnd();
  void botTick();
  void scheduleReply(const ConvKey& to, const std::string& text);
  struct Reply { ConvKey key; uint32_t at; std::string text; };
  bool _bot = false;
  uint32_t _rng = 1;
  uint32_t _nextChatter = 0;
  std::vector<Reply> _replies;
  struct Contact { ContactView v; uint32_t heardAtMs; float snr; };
  struct Pending { ConvKey key; uint32_t seq; uint32_t deadline; uint32_t ackAt; };
  struct Channel { ConvKey key; std::string name; };

  Contact* findMut(const ConvKey& k);
  bool makeRoom();            // the same rule as MeshCore with shouldOverwriteWhenFull (VALIDATION-11)
  void sortContacts();
  void push(MeshEvent::Type t, const ConvKey& k, const std::string& title, const std::string& text);
  void transmit(Pending& p, StoredMsg& m);
  void record(uint8_t route, uint8_t payload, const std::vector<uint8_t>& body, int hops, int hashBytes, float snr, bool tx,
              bool scoped, bool ourRegion);
  void recordTx(uint8_t payload, const ConvKey& key, bool flood);
  void recordRx(uint8_t payload, const ConvKey& key, int hops, float snr);
  MsgRoute repeaterRoute(int hops) const;

  SystemService& _sys;
  SettingsService& _settings;
  MessageStore _store;
  Storage& _storage;
  std::vector<Contact> _contacts;
  std::vector<Channel> _channels;
  std::vector<Pending> _pending;
  std::deque<MeshEvent> _events;
  struct Nearby { std::string name; float snrThere, snrHere; };
  struct Answer { std::vector<uint8_t> frame; float snrHere; uint32_t at; };
  std::vector<Nearby> _nearby;
  std::vector<Answer> _answers;
  NodeDiscovery _discovery;
  ContactCapacity _capacityAlert;
  PacketLog _packets;
  TrafficTracer _tracer;               // fed by _packets (its observer)
  EchoTracker _echoes;                 // fed by _packets: echo receipts (RADIO-13)
  telemetry::Request _telemetry;
  traceroute::Request _trace;
  repadmin::Session _admin;
  ReachQueue _reach;           // MESSAGING-17: messages waiting for their contact
  void reachHeard(const ConvKey& k);
  struct AdminReply { uint32_t at = 0; int kind = 0; std::vector<uint8_t> data; std::string text; };   // 1 login 2 response 3 text
  AdminReply _adminReply;
  uint32_t _traceAnswerAt = 0;
  traceroute::Result _traceAnswer;
  float _traceWorst = -4.0f;
  bool _traceDrop = false;
  uint32_t _telemetryAnswerAt = 0;   // 0: no answer coming
  std::vector<std::string> _telemetrySilent;
  ConversationTimers _timers;          // disappearing messages (MESSAGING-20), swept by the loop
  QuickReplies _quick;                 // MESSAGING-3
  DistanceRecords _records;            // RADIO-18
  uint32_t _lastSweep = 0;
  void offerDistance(const char* name, int32_t latE6, int32_t lonE6, int hops);
  std::vector<uint8_t> _lastChannelBody;   // what the last channel message carried: `echo` replays it
  bool _capture = false;
  AirtimeMeter _airtime;
  uint32_t _airTotalMs = 0;
  uint32_t _rx = 0;
};
