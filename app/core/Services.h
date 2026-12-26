#pragma once
// The only boundary between the UI and the rest of the firmware.
// - Hardware build: implemented on top of MeshCore (BaseChatMesh), the GPS UART, the battery ADC...
// - Simulator build: implemented by sim/SimServices.* (fake mesh, NMEA replay, virtual clock).
// The UI must never include Arduino, RadioLib or MeshCore headers directly.
#include <stdint.h>
#include <stddef.h>
#include "MessageStore.h"
#include "Nmea.h"
#include "drivers/AirtimeMeter.h"
#include "drivers/ContactCapacity.h"
#include "drivers/ContactPosition.h"
#include "drivers/FloodOptions.h"
#include "drivers/NodeDiscovery.h"
#include "drivers/PacketLog.h"

struct DeviceStatus {
  int  batteryPercent = -1;   // -1 = unknown
  bool charging = false;
  bool gpsFix = false;
  int  gpsSatellites = 0;
  bool bleEnabled = false;
  bool bleConnected = false;
  uint32_t unixTime = 0;      // 0 = time not known yet (no GPS fix, no phone sync)
  bool hasPosition = false;   // own position (GPS fix or manual)
  double lat = 0, lon = 0;
};

struct RadioStats {
  uint32_t rxPackets = 0;
  uint32_t txPackets = 0;
  uint32_t rxErrors = 0;
  float lastRssi = 0;
  float lastSnr = 0;
  float freqMHz = 0;
  float bandwidthKHz = 0;
  uint8_t spreadingFactor = 0;
  int8_t txPowerDbm = 0;
  uint32_t txAirMsHour = 0;     // transmit time over the last hour
  float txAirPercent = 0;       // the same as a share of the hour
  float txAirLimitPercent = 0;  // duty cycle of this frequency, 0 = no limit known
};

struct NeighbourInfo {
  char name[32];
  float snr;
  uint32_t lastHeardSecs;     // seconds since last heard
};

enum ContactType : uint8_t { CONTACT_CHAT = 1, CONTACT_REPEATER = 2, CONTACT_ROOM = 3, CONTACT_SENSOR = 4 };

struct ContactView {
  ConvKey key;                // DIRECT + public key prefix: also the conversation key
  uint8_t pubKey[32];
  char name[32];
  uint8_t type;               // ContactType
  bool favourite;
  int8_t hops;                // -1: no known path (messages are flooded)
  MsgRoute route;             // the route to this contact, first repeater first
  uint32_t lastHeard;         // unix time (our clock) of the last advert, 0 = never
  bool hasPos;
  int32_t latE6, lonE6;       // position from the contact's advert or message (degrees * 1e6)
  uint32_t posTime;           // when the contact was there, by its clock (unix), 0 unknown
  uint8_t posSource;          // PositionSource
};

struct MeshEvent {
  enum Type : uint8_t {
    NONE = 0, MESSAGE, DELIVERED, FAILED, CONTACT_NEW, AIRTIME,
    CONTACTS_NEAR_FULL,   // text "92/100"
    CONTACTS_REPLACING,   // the list is full: new contacts now replace the oldest non-favourites
    CONTACTS_BLOCKED,     // full of favourites: a new contact was refused
    MENTION,              // a channel message mentioning my name, "@[name]" (MESSAGING-13): notified like a direct one
    ECHO,                 // repeaters were heard relaying one of our channel messages (RADIO-13): its count changed
    EXPIRED,              // messages of the conversation vanished (its timer, MESSAGING-20)
    RECORD,               // a new distance record (RADIO-18): title the node, text "12.3 km, heard directly"
    WAITING,              // a private message got no ACK: it goes again when the contact is heard (MESSAGING-17)
  };
  Type type = NONE;
  ConvKey key;
  char title[32] = {};        // conversation / contact name
  char text[64] = {};         // message preview (AIRTIME: "8.1 % / 10 %", CONTACTS_*: "92/100")
};

// A node found from the start of its key (a hop of a route, the sender of a packet)
class TrafficTracer;
class ConversationTimers;
class QuickReplies;
class DistanceRecords;
class Safety;
class Storage;
namespace telemetry { class Request; }
namespace traceroute { class Request; }
namespace repadmin { class Session; }

struct NodeMatch {
  ConvKey key;
  char name[16] = {};
  uint8_t type = 0;
  bool hasPos = false;
  int32_t latE6 = 0, lonE6 = 0;
};

// The known nodes, favourites first, then most recently heard. What looking a node up needs from the mesh.
class NodeDirectory {
public:
  virtual ~NodeDirectory() {}
  virtual int contactCount() = 0;
  virtual bool contactAt(int i, ContactView& out) = 0;
  // Every node heard, beyond the contacts (MESSAGING-12's archive): the nodes whose key starts with `hash`, relays
  // only (repeaters, rooms) if asked. Fills up to `max` and returns how many match. -1: no archive here, NodeLookup
  // then searches the contacts.
  virtual int findNodes(const uint8_t* hash, int bytes, bool relaysOnly, NodeMatch* out, int max) {
    (void)hash; (void)bytes; (void)relaysOnly; (void)out; (void)max;
    return -1;
  }
};

class MeshService : public NodeDirectory {
public:
  virtual const char* selfName() = 0;

  // Conversations and history (read by the screens, written by the mesh).
  virtual MessageStore& messages() = 0;
  int unreadCount() { return messages().unreadTotal(); }
  // Stores the message and sends it (direct with ACK + retries, or to a channel).
  virtual bool sendText(const ConvKey& to, const char* text) = 0;
  // Max text length in bytes for this conversation (channels: name prefix included).
  virtual int maxTextLen(const ConvKey& to) = 0;

  // Most contacts kept. When the list is full, a new contact replaces the non-favourite heard the longest time ago.
  virtual int contactCapacity() = 0;
  virtual bool findContact(const ConvKey& key, ContactView& out) = 0;
  virtual bool setFavourite(const ConvKey& key, bool fav) = 0;
  virtual bool removeContact(const ConvKey& key) = 0;
  virtual bool resetPath(const ConvKey& key) = 0;

  // withPosition: include the GPS position (only if there is a fix).
  virtual bool sendAdvert(bool flood, bool withPosition) = 0;
  // Joins a hashtag channel ("#name", key derived from the name, like the MeshCore app).
  virtual bool joinChannel(const char* name) = 0;
  virtual bool leaveChannel(const ConvKey& key) = 0;

  // Events for notifications (new message, delivery...). Returns false when empty.
  virtual bool pollEvent(MeshEvent& out) = 0;

  virtual int neighbours(NeighbourInfo* out, int max) = 0;
  virtual RadioStats radioStats() = 0;

  // Search for the repeaters within direct radio range. False: radio unavailable or too soon after the last
  // search (see discovery().secondsUntilNext). Answers appear in discovery() as they arrive.
  virtual bool startDiscovery() = 0;
  virtual const NodeDiscovery& discovery() const = 0;

  // Last packets heard and sent (RADIO-6); always recording. With the capture on, they also go to a CSV file on the
  // SD card. setPacketCapture(true) is false when that file cannot be opened.
  virtual const PacketLog& packetLog() const = 0;
  // Live packet tracer: the repeaters and senders of the packets heard in the last 20 minutes (fed by the packet log)
  virtual TrafficTracer& tracer() = 0;
  virtual void clearPacketLog() = 0;
  // Disappearing messages (MESSAGING-20): the timer of each conversation; the mesh erases what expired, a little at a
  // time, and sends EXPIRED
  virtual ConversationTimers& timers() = 0;
  // Quick replies (MESSAGING-3): built-in and the user's own, kept on the data partition
  virtual QuickReplies& quickReplies() = 0;
  // Distance records (RADIO-18): the farthest nodes heard, by GPS distance
  virtual const DistanceRecords& records() const = 0;
  virtual bool setPacketCapture(bool on) = 0;
  virtual bool packetCapture() const = 0;
  // Telemetry (batch B1, as the phone app): ask a contact for its battery, temperature and position. One request at
  // a time; its state and answer (Cayenne LPP) in telemetryRequest(). False: unknown contact, radio not ready.
  virtual bool requestTelemetry(const ConvKey&) { return false; }
  virtual const telemetry::Request* telemetryRequest() const { return nullptr; }
  // Trace route (MESSAGING-5, B2): a TRACE through the repeaters of a contact's route and back, the SNR of each link.
  // False: unknown contact, no route through a repeater (unknown or direct), radio not ready.
  virtual bool startTrace(const ConvKey&) { return false; }
  virtual const traceroute::Request* traceRequest() const { return nullptr; }
  // A probe of a repeater in direct range (RADIO-3 / RADIO-1): a TRACE through it alone; the answer in traceRequest()
  // (link 0: how it heard us, link 1: how we heard it). No contact or login needed: its key prefix is enough.
  virtual bool probeRepeater(const ConvKey& node) { (void)node; return false; }
  // Sharing as QR codes (MESSAGING-1 / -2, B3): our own public key; a joined channel's name and 16-byte secret
  virtual bool selfPublicKey(uint8_t* out32) { (void)out32; return false; }
  // Repeater administration (MESSAGING-4, batch C): log in to a repeater or room (its key prefix), then one request at
  // a time: status, neighbours (what = repadmin::Session::Ask), or a CLI command ("clock sync", "advert", "reboot").
  virtual bool adminLogin(const ConvKey& node, const char* password) { (void)node; (void)password; return false; }
  virtual bool adminAsk(uint8_t what) { (void)what; return false; }
  virtual bool adminCommand(const char* cli) { (void)cli; return false; }
  virtual const repadmin::Session* adminSession() const { return nullptr; }
  virtual bool channelSecret(const ConvKey& key, char* name, size_t n, uint8_t* secret16) {
    (void)key; (void)name; (void)n; (void)secret16;
    return false;
  }
};

enum SoundKind : uint8_t { SOUND_DIRECT_MSG, SOUND_CHANNEL_MSG, SOUND_SENT, SOUND_FAIL };

class SystemService {
protected:
  bool _quiet = false;

public:
  virtual ~SystemService() {}
  virtual uint32_t millis() = 0;
  virtual DeviceStatus status() = 0;
  virtual uint32_t freeHeap() = 0;
  virtual uint32_t minFreeHeap() = 0;          // lowest free heap since boot
  virtual uint16_t batteryMilliVolts() = 0;
  virtual const char* firmwareVersion() = 0;
  virtual void beep(uint16_t freqHz, uint16_t durationMs) = 0;
  // Short notification jingles (respect the "Son" setting).
  virtual void playSound(SoundKind kind) = 0;
  // Face down (HARDWARE-1): beeps and sounds stay quiet until turned back over
  virtual void setQuiet(bool on) { _quiet = on; }
  bool quiet() const { return _quiet; }
  // Accelerometer present (the motion setting shows "no sensor" otherwise)
  virtual bool hasMotionSensor() { return false; }
  // Called by long UI operations (map rendering) so the radio keeps being served.
  virtual void yield() {}
  // Dual-boot image (this firmware + the official MeshCore companion for the phone app):
  // true when the companion is installed next to us; the request restarts into it shortly after.
  virtual bool companionInstalled() { return false; }
  virtual void requestCompanionBoot() {}
};

// User settings edited on the device. Persisted by the platform (LittleFS on the Cardputer).
struct UiSettings {
  char nodeName[32] = "Cardputer";
  uint8_t radioPreset = 0;          // index in RADIO_PRESETS (core/RadioPresets.h), RADIO_PRESET_CUSTOM: the custom* values
  int8_t txPowerDbm = 22;
  int16_t utcOffsetMinutes = 60;    // standard (winter) time; France: +60. Summer time: dstRule (UX-6)
  uint16_t screenTimeoutSecs = 60;  // 0 = never
  bool sound = true;
  bool ble = false;                 // unused by the standalone firmware (Bluetooth = companion firmware)
  bool shareLocation = false;       // include the GPS position in adverts
  uint8_t brightness = 1;           // 0 low, 1 medium, 2 high
  uint8_t language = 0;             // LANG_EN / LANG_FR (core/I18n.h); English by default
  // Fields are only ever added at the end (DeviceSettings::load keeps the defaults of what an older file lacks).
  // reserved0 fills what was the padding byte of the older, 44-byte layout: files may hold anything there.
  uint8_t reserved0 = 0;
  uint8_t pathHashBytes = 1;        // bytes of each repeater ID in a flood's path (floodopt, RADIO-9)
  char region[31] = "";             // flood scope, "" = none (floodopt, RADIO-10)
  uint8_t wakeOn = 0;               // silent mode: WakeMode (core/drivers/NotifyPolicy.h), 0 = every notice wakes
  // Custom radio values (radioPreset == RADIO_PRESET_CUSTOM), read through core/drivers/RadioConfig
  uint8_t customSf = 8, customCr = 5;
  uint16_t customBwX100 = 6250;     // kHz x 100
  uint32_t customFreqKHz = 869618;
  char theme[16] = "Dark";          // UI theme by name (core/drivers/Palette.h): a built-in one or a file of the SD card
  uint8_t dstRule = 0xFF;           // summer time, timezone_rules::Rule (core/drivers/TimeZone.h); 0xFF: not chosen yet
  uint8_t positionBlur = 0;         // shared positions rounded (SECURITY-8): 0 exact, 1 to ~100 m, 2 to ~1 km
  uint8_t autoAdvertMin = 0;        // automatic position sharing while moving (MAP-3): minutes, 0 off (AutoAdvert)
  // First-start setup done (UX-1). 1 by default, so that a settings file written before it existed counts as set up;
  // the firmware sets 0 when it finds no settings file at all (a new Cardputer, or settings lost).
  uint8_t setupDone = 1;
  // Who may ask our battery, temperature and position (B1, telemetry::Mode): nobody by default, as the companion.
  // The position also needs shareLocation, and goes out blurred by positionBlur.
  uint8_t telemetryMode = 0;
  // Battery saver (POWER-3): on, it set the screen timeout to 15 s, the brightness low and the auto share off; the
  // values before it are kept here and come back when it is turned off
  uint8_t saver = 0, saverPrevBrightness = 1, saverPrevAutoShare = 0;
  uint16_t saverPrevTimeout = 60;
  // Motion (HARDWARE-1): 0 off, 1 pick up or shake to wake the screen, 2 that and face down = silent
  uint8_t motion = 2;
  // reserved1 fills the tail padding of the older 116-byte layout (files may hold anything there).
  uint8_t reserved1 = 0;
  // Keyboard layouts (core/KeyLayouts.h): active index, and enabled layouts as a bit mask. Bit 0 (Latin)
  // is always set; other layouts are opt-in in Settings. The first run starts with Latin only.
  uint8_t keyLayout = 0;
  uint8_t keyLayoutMask = 1;
};

class SettingsService {
public:
  virtual ~SettingsService() {}
  virtual const UiSettings& get() = 0;
  // Stores and applies the new settings (radio parameters, name...). Returns false on error.
  virtual bool save(const UiSettings& s) = 0;
};

class GpsService {
public:
  virtual ~GpsService() {}
  virtual const GpsState& state() = 0;
  virtual bool present() = 0;          // NMEA sentences received (module wired and talking)
  virtual uint32_t baud() = 0;         // detected baud rate, 0 while searching
  virtual void coldRestart() = 0;      // forget the almanac / last position
};

// Offline raster map tiles (256x256, big-endian RGB565, "/tiles/<z>/<x>/<y>.bin" on the SD card).
class TileSource {
public:
  virtual ~TileSource() {}
  virtual bool available() = 0;                  // card mounted and tiles found
  virtual bool zoomRange(int& zmin, int& zmax) = 0;
  // Default view of the tile set (tiles/info.txt), used before the first GPS fix.
  virtual bool hint(double& lat, double& lon) = 0;
  virtual bool beginTile(int z, int x, int y) = 0;    // false if the tile is missing
  // Reads `w` pixels of row `row` starting at column `x0` of the open tile.
  virtual bool readRow(int row, int x0, int w, uint16_t* dst) = 0;
  virtual void endTile() = 0;
};

// Configuration backup on the SD card: settings, identity (private key!), contacts, channels.
class BackupService {
public:
  virtual ~BackupService() {}
  virtual bool available() = 0;                          // SD card mounted
  // passphrase "": the plain format (older firmwares read it); else encrypted (SECURITY-1). msg: result for the user
  virtual bool exportConfig(const char* passphrase, char* msg, size_t n) = 0;
  // The backup on the card: 0 none or unreadable, 1 plain, 2 encrypted (a passphrase is needed)
  virtual int backupKind() { return 1; }
  // On success the device restarts a moment later to load the restored configuration.
  virtual bool importConfig(const char* passphrase, char* msg, size_t n) = 0;
};

// Theme files the user adds (custom themes): /themes/*.txt on the SD card. Read once at start.
class ThemeSource {
public:
  virtual ~ThemeSource() {}
  virtual int count() = 0;
  // The i-th file: its name without ".txt" and its text (cut at `cap`). False when it cannot be read.
  virtual bool read(int i, char* name, size_t nameLen, char* text, size_t cap) = 0;
};

struct Services {
  MeshService* mesh;
  SystemService* sys;
  SettingsService* settings;
  GpsService* gps;
  TileSource* tiles;    // nullptr when the firmware is built without the map
  BackupService* backup;
  ThemeSource* themes;  // nullptr: built-in themes only
  Safety* safety;       // SOS beacon and check-in (batch D); nullptr: not in this build
  Storage* sdFiles;     // files on the SD card (GPX tracks, exports); its calls fail without a card; nullptr: none
};
