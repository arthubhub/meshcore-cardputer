// Cardputer UI simulator (headless).
//
// Runs the portable UI (app/core) on a PC, with fake services,
// driven by a scenario script. Writes PNG screenshots (scaled x3) on demand.
//
// Usage: cardputer_sim <scenario.txt> [output_dir]      (scenario "-" = stdin)
//
// Scenario commands (one per line; lines starting with '#' are comments):
//   wait <ms>                      advance the virtual clock (UI loop runs every 20 ms)
//   key <k>[*N]                    one key press (N times): a char, or enter|esc|bksp|tab|up|down|left|right|space,
//                                  optional prefixes fn+ shift+ ctrl+ alt+   (e.g. key fn+;  key bksp*5)
//   type <text>                    type each character of <text> (everything after "type ", spaces included)
//   rx <from> <text...>            receive a direct message (creates the contact if unknown)
//   rxch <channel> <from> <text>   receive a message on a joined channel (e.g. Public)
//                                  (quote <from> when the name contains spaces)
//   hear <name> <snr>              a neighbour advert is heard (new contact => notification)
//   nearby <name> <snrThere> <snrHere>  a repeater in direct range answers the next searches (name: no spaces)
//   nearby none                    no repeater in range
//   expect-nearby <n>              number of repeaters listed by the search
//   pkt <type> <from> <hops> <snr> [region]   a packet heard, for the packet log (type: ADV, TXT, GRP, ACK, PATH...)
//   airtime <ms>                   transmit time added to the airtime meter
//   telemetry-silent <name> <0|1>  that contact does not answer telemetry requests (1) / answers again (0)
//   expect-telemetry <idle|waiting|answered|noanswer> [readings]   the request in flight, and readings in its answer
//   expect-admin <idle|loggingin|ready|failed> [admin|guest] [reboots] [adverts]   repeater administration (MESSAGING-4)
//   expect-battery-left <min> <max>  the estimated time left (POWER-4), in minutes; -1 -1: no estimate
//   expect-sd-file <path> <text...>   a file on the simulated SD card contains this text (GPX, exports); * in the path: glob
//   probe-lost <0|1>               the probes of repeaters get no answer (1) / answers again (0) (RADIO-3)
//   expect-range <sent> <answered>  the range test so far
//   expect-signal <packets>        packets counted by the signal finder (RADIO-1)
//   expect-share <uri>             the link shown as a QR code by the Share screen (MESSAGING-1 / -2)
//   trace-snr <dB>                 SNR of the weakest link of the next traces (-99: the trace is lost on the way)
//   expect-trace <idle|waiting|answered|noanswer> [links]   the trace in flight, and the links in its answer
//   sdcapture <0|1>                expect the packet capture to the SD card off / on
//   expect-packets <n>             packets recorded in the log
//   expect-last-tx <type> <route> <idBytes>   the newest packet sent (route: F, TF, D)
//   rxroute <channel|-> <from> <taken|planned> <idBytes> <hex,hex...|none> <text...>   a message with its route, in travel
//                                  order, each ID as hex ("a1", or "a1b2" with idBytes 2); "-": a direct message
//   expect-route <points> <placed> <ambiguous> <unknown>   the route screen: points include the two ends
//   rxburst <from> <n>             receive n numbered direct messages ("message 1".."message n"), 1 s apart
//   contact <name> [hops] [fav] [repeater|room] [pos <lat> <lon>] [key <hex>]   add a known contact (hops -1 = no path);
//                                  key: the first bytes of its public key, to make IDs match or collide
//   net ack on|off                 contacts acknowledge direct messages (off => retries then failure)
//   net delay <ms>                 ACK round trip;  net busy on|off: the radio refuses to send
//   reboot                         flush and reload the message store from disk, back to the home screen
//   pos <lat> <lon> | pos none     own position (contact distance / bearing)
//   tca <row> <col> [down|up]      raw Cardputer ADV key through the TCA8418 decoding (KeyMatrix),
//                                  row 0..3 / col 0..13 of the physical keyboard; default = press+release
//   name <self name>               set this node's name (without going through the settings screen)
//   lang en|fr                     UI language (English by default, like the firmware)
//   battery <pct> [charging]
//   gps fix <sats> | gps nofix | gps none   quick GPS states (none = module silent)
//   nmea <sentence>                feed one NMEA sentence to the GPS parser ("$GPGGA,...*hh")
//   nmeafile <path> [ms]           replay a recorded NMEA file, one sentence group per [ms] (default 1000)
//   expect-gps <field> <value>     fix 0/1 | sats | lat | lon (6 decimals) | speed (km/h, 1 decimal)
//   demo                           demo firmware mode: talking characters (bot) + fake walking GPS
//   sd on|off                      SD card present (backup / restore)
//   tiles <dir>                    use the map tiles of <dir>/tiles (made by tools/tiles/make_tiles.py)
//   expect-tiles-read <n>          number of tile files opened so far (render cost / caching checks)
//   expect-zoom <z>                zoom level of the map
//   expect-compass heading|north   what is up on the compass dial
//   expect-contact-pos <name> <lat> <lon> | none   a contact's position (5 decimals)
//   nmea-bad <sentence>            the sentence must be rejected (bad checksum / malformed)
//   expect-adverts-pos <n>         number of adverts sent with the GPS position
//   ble on|off|connected
//   dual on|off                    the companion firmware is installed next to this one (dual-boot image)
//   expect-companion-boots <n>     number of "restart in phone mode" requests
//   time <unix>                    set the wall clock (UTC)
//   firstboot                      a new Cardputer: no settings yet, the first-start setup opens (UX-1)
//   expect-tour <step>             the step of the tour (1-based), 0: not running (UX-18)
//   shot <name>                    write <output_dir>/<name>.png
//   expect-screen <title>          fail (exit 1) if the current screen title differs
//   expect-help <text...>          fail if the current screen's bottom help line differs
//   expect-unread <n>              fail if the unread counter differs
//   expect-setting <field> <value> name|preset|tx|tz|timeout|brightness|sound|share|lang|wake|pathid|theme|dst|blur|autoshare|setup|telemetry|layout|layouts (tz in minutes, bools 0/1)
//   expect-convs <n>               number of conversations
//   expect-msgs <conv> <n>         number of stored messages in a conversation (by name)
//   expect-last <conv> <state> [text...]  state of the newest message: received|pending|sent|delivered|failed|channel|waiting
//                                  (a text ending in * only checks the start)
//   expect-contacts <n>            number of contacts
//   contacts-max <n>               most contacts kept (100 on the Cardputer)
//   expect-has-contact <name> 0|1  whether a contact is in the list
//   expect-sounds <n>              number of notification sounds played so far
//   motion <lift|shake|facedown|faceup>   an accelerometer event (HARDWARE-1), as the firmware gets it
//   expect-echo <conv> <n>         repeaters counted for the newest message of a conversation (echo receipts)
//   echo <n>                       our last channel message heard back through n repeaters (echo receipts)
//   expect-tracer <nodes> [links]  what the live packet tracer holds
//   expect-timer <conv> <seconds>  the disappearing-messages timer of a conversation (0: none)
//   expect-beeps <n>               beeps played so far (Morse)
//   expect-map-missing <n>         tiles left empty at the last map drawing (packs of other zooms fill the others)
//   expect-clock <hh:mm>           the local time shown in the top bar (time zone and summer time)
//   expect-advert-at <lat> <lon>   the position of the last advert sent (3 decimals; blurred location)
//   expect-record direct|mesh <name> <metres>   the farthest node heard (all time), metres within 1 %
//   expect-erased <conv> <n>       messages of a conversation whose text the timer erased
//   themes <dir>                   read the theme files (*.txt) of <dir> as if on the SD card (custom themes)
//   theme <name>                   choose a theme without going through the settings
//   expect-theme <name>            the theme applied to the screen
//   expect-radio <MHz> BW<kHz> SF<n> CR<n>   the radio parameters in use, e.g. "910.525 BW62.5 SF7 CR5"
//   screen off|on                  the screen sleeps: events only, like the firmware (a notice may wake it)
//   expect-woke <n>                times the screen was woken by a notice (silent mode, NotifyPolicy)
//
// Fake hardware (real drivers of core/drivers against the fake chips of fakes/, see HwRig.h).
// With SIM_HW=1 in the environment the keyboard mode is on from the start ("make run" runs every
// scenario both ways). Then key / type / tca press physical keys of a fake TCA8418.
//   hw keyboard on|absent|present|reset|nowire   reset = chip lost its configuration (power glitch)
//   hw gps on                      the UI GPS becomes the GpsLink driver fed by a fake module
//   hw gps baud <n> | silent on|off | fix <lat> <lon> <sats> | nofix | badsum on|off
//   hw cap [absent]                probe the Cap expander and switch the antenna on (like the board)
//   expect-hw <what> <value>       keyboard 0/1 | kb-reinits n | gps-baud n | gps-present 0/1 | cap-p0 0/1
//                                  | clock-sets n
#include "../core/App.h"
#include "../core/KeyLayouts.h"
#include "../core/drivers/RadioConfig.h"
#include "../core/screens/HomeScreen.h"
#include "../core/screens/SetupScreen.h"
#include "../core/screens/TracerScreen.h"
#include "../core/screens/ShareScreen.h"
#include "../core/screens/SafetyScreen.h"
#include "../core/screens/RadioToolsScreens.h"
#include "../core/drivers/Safety.h"
#include "../core/drivers/MotionDetector.h"
#include "../core/screens/SettingsScreens.h"
#include "../core/screens/MessagingScreens.h"
#include "../core/screens/GpsScreens.h"
#include "../core/screens/MapScreen.h"
#include "../core/screens/NearbyScreen.h"
#include "../core/screens/PacketsScreen.h"
#include "../core/screens/RouteScreen.h"
#include "../core/DemoGps.h"
#include "../core/drivers/TimeZone.h"
#include "../core/drivers/KeyNames.h"
#include "../core/drivers/DistanceRecords.h"
#include "../core/KeyMatrix.h"
#include "SimServices.h"
#include "PngWriter.h"
#include "HwRig.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <glob.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

static constexpr int ZOOM = 3;
static constexpr uint32_t LOOP_MS = 20;

static LGFX_Sprite g_canvas;     // the single 240x135 RGB565 framebuffer (same as on the device)
static int g_frames = 0;
static int g_failures = 0;

static bool writePng(const std::string& path) {
  const int W = theme::SCREEN_W * ZOOM, H = theme::SCREEN_H * ZOOM;
  std::vector<uint8_t> rgb((size_t)W * H * 3);
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      uint16_t c = g_canvas.readPixel(x / ZOOM, y / ZOOM);   // RGB565
      uint8_t* p = &rgb[((size_t)y * W + x) * 3];
      p[0] = ((c >> 11) & 0x1F) * 255 / 31;
      p[1] = ((c >> 5) & 0x3F) * 255 / 63;
      p[2] = (c & 0x1F) * 255 / 31;
    }
  }
  return png::write(path, W, H, rgb);
}

static std::vector<uint8_t> hexBytes(const std::string& hex) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i + 1 < hex.size(); i += 2) out.push_back((uint8_t)strtol(hex.substr(i, 2).c_str(), nullptr, 16));
  return out;
}

static bool parseKey(const std::string& k, KeyEvent& e) { return parseKeyName(k.c_str(), e); }

static std::string rest(std::istringstream& in) {
  std::string r;
  std::getline(in, r);
  size_t p = r.find_first_not_of(' ');
  return p == std::string::npos ? "" : r.substr(p);
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s <scenario.txt|-> [output_dir]\n", argv[0]);
    return 2;
  }
  std::string outDir = argc > 2 ? argv[2] : ".";

  g_canvas.setColorDepth(16);
  if (!g_canvas.createSprite(theme::SCREEN_W, theme::SCREEN_H)) {
    fprintf(stderr, "cannot allocate framebuffer\n");
    return 2;
  }

  // Fresh storage directory per scenario: build/simfs/<scenario name>
  std::string scen = strcmp(argv[1], "-") ? argv[1] : "stdin";
  scen = scen.substr(scen.find_last_of('/') + 1);
  std::string fsDir = outDir + "/../simfs/" + scen;
  std::string cmdline = "rm -rf '" + fsDir + "' && mkdir -p '" + fsDir + "'";
  if (system(cmdline.c_str()) != 0) { fprintf(stderr, "cannot create %s\n", fsDir.c_str()); return 2; }
  SimStorage storage(fsDir);

  SimSystem sys;
  SimSettings settings;
  strcpy(settings.s.nodeName, "Cardputer-Sim");
  SimGps gpsSvc(sys);
  sys.gps = &gpsSvc;
  SimMesh mesh(sys, settings, storage);
  mesh.begin();
  mesh.gps = &gpsSvc;
  SimTiles tiles;
  SimBackup backup(settings);
  DemoGps demoGps(sys);
  bool demo = false;
  SimThemes themes;
  Safety safety;            // SOS and check-in (batch D)
  safety.begin(&storage);
  const std::string sdDir = fsDir + "_sd";
  if (system(("rm -rf '" + sdDir + "' && mkdir -p '" + sdDir + "'").c_str()) != 0) return 2;
  SimSdStorage sdFiles(sdDir, backup.card);
  Services svc{&mesh, &sys, &settings, &gpsSvc, &tiles, &backup, &themes, &safety, &sdFiles};
  App app(svc, g_canvas);
  KeyMatrix matrix;

  TextInputScreen textInput;
  ChatScreen chat;
  ContactDetailScreen contactDetail(chat);
  MessageDetailScreen messageDetail(chat, contactDetail);
  chat.setMessageDetail(&messageDetail);
  RouteScreen routeScreen(contactDetail);
  messageDetail.setRouteScreen(&routeScreen);
  ContactsScreen contacts(chat, contactDetail);
  ConversationsScreen conversations(chat, contacts, textInput);
  CompassScreen compass;
  compass.setChat(&chat);
  contactDetail.setCompass(&compass);
  GpsScreen gps(compass);
  MapScreen map;
  routeScreen.setMap(&map);
  contactDetail.setMap(&map);
  SystemScreen systemScreen;
  PacketDetailScreen packetDetail;
  PacketsScreen packets(packetDetail);
  TracerScreen tracerScreen;
  SettingsScreen settingsScreen(textInput, systemScreen, packets);
  NearbyScreen nearby(contactDetail);
  HomeScreen home(&conversations, &contacts, &gps, &map, &nearby, &settingsScreen);
  home.addSection(NavSection("Packet log", "Journal radio", 'p', NavIcon::PACKETS, &packets,
                             HomeScreen::defaultSummary(NavIcon::PACKETS)));
  home.addSection(NavSection("Packet tracer", "Traceur radio", 't', NavIcon::TRACER, &tracerScreen,
                             HomeScreen::defaultSummary(NavIcon::TRACER)));   // as app/device/main.cpp
  SafetyScreen safetyScreen;
  home.addSection(NavSection("Safety", "Sécurité", 'o', NavIcon::SAFETY, &safetyScreen,
                             HomeScreen::defaultSummary(NavIcon::SAFETY)));
  app.begin(&home);
  SetupScreen setupScreen(textInput);
  app.setSetupScreen(&setupScreen);

  HwRig hw(sys);
  const char* simHw = getenv("SIM_HW");
  if (simHw && *simHw == '1') {
    hw.keyboardOn();
    printf("[SIM] fake hardware keyboard: keys go through the TCA8418 driver\n");
  }
  bool capP0 = false;
  bool screenOff = false;      // `screen off`: the firmware's loop while the screen sleeps (events only, no drawing)
  int woke = 0;

  auto runFor = [&](uint32_t ms) {
    uint32_t end = sys.virtualMillis + ms;
    do {
      hw.tick(sys.virtualMillis, [&](const KeyEvent& e) { app.handleKey(e); });
      if (demo) demoGps.tick();
      mesh.tick();
      if (screenOff) {
        if (app.pollEvents() && app.takeWakeRequest()) {   // as app/device/main.cpp
          screenOff = false;
          woke++;
        }
      } else if (app.loop()) {
        g_frames++;
      }
      if (sys.virtualMillis >= end) break;
      sys.virtualMillis += LOOP_MS;
    } while (true);
  };

  std::ifstream file;
  std::istream* in = &std::cin;
  if (strcmp(argv[1], "-") != 0) {
    file.open(argv[1]);
    if (!file) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    in = &file;
  }

  std::string line;
  int lineNo = 0;
  runFor(0);
  while (std::getline(*in, line)) {
    lineNo++;
    size_t first = line.find_first_not_of(" \t");
    if (first == std::string::npos || line[first] == '#') continue;   // blank line or comment
    std::istringstream ls(line);
    std::string cmd;
    if (!(ls >> cmd)) continue;

    if (cmd == "wait") {
      uint32_t ms = 0; ls >> ms; runFor(ms);
    } else if (cmd == "key") {
      std::string k; ls >> k;
      int times = 1;
      size_t star = k.rfind('*');
      if (star != std::string::npos && star > 0 && star + 1 < k.size()) { times = atoi(k.c_str() + star + 1); k = k.substr(0, star); }
      KeyEvent e;
      if (!parseKey(k, e)) { fprintf(stderr, "line %d: unknown key '%s'\n", lineNo, k.c_str()); g_failures++; continue; }
      for (int i = 0; i < times; i++) {
        if (hw.keyboardEnabled()) {
          if (!hw.tapKey(e)) { fprintf(stderr, "line %d: no physical key for '%s'\n", lineNo, k.c_str()); g_failures++; break; }
        } else {
          app.handleKey(e);
        }
        runFor(LOOP_MS);
      }
    } else if (cmd == "type") {
      std::string t = line.substr(line.find("type") + 4);
      if (!t.empty() && t[0] == ' ') t.erase(0, 1);
      for (char c : t) {
        if (hw.keyboardEnabled()) {
          if (!hw.tapChar(c)) { fprintf(stderr, "line %d: no physical key for '%c'\n", lineNo, c); g_failures++; }
        } else {
          KeyEvent e; e.code = KeyCode::Char; e.ch = c; app.handleKey(e);
        }
        runFor(LOOP_MS);
      }
    } else if (cmd == "rx") {
      std::string from; ls >> from; mesh.receive(from, rest(ls)); runFor(LOOP_MS);
    } else if (cmd == "rxch") {
      std::string ch, from; ls >> ch >> std::quoted(from); mesh.receiveChannel(ch, from, rest(ls)); runFor(LOOP_MS);
    } else if (cmd == "rxroute") {
      std::string ch, from, kind, hashes; int idBytes = 1;
      ls >> ch >> from >> kind >> idBytes >> hashes;
      std::vector<uint8_t> path;
      int hops = 0;
      if (hashes != "none") {
        std::string joined;
        for (char c : hashes) if (c == ',') hops++; else joined += c;
        hops++;
        path = hexBytes(joined);
      }
      path.resize(64);
      MsgRoute r;
      r.set(kind == "planned" ? PATH_PLANNED : PATH_TAKEN, (uint8_t)(((idBytes - 1) << 6) | hops), path.data());
      if (ch == "-") mesh.receive(from, rest(ls), &r);
      else mesh.receiveChannel(ch, from, rest(ls), &r);
      runFor(LOOP_MS);
    } else if (cmd == "rxburst") {
      std::string from; int n = 0; ls >> from >> n;
      for (int i = 1; i <= n; i++) { mesh.receive(from, "message " + std::to_string(i)); runFor(1000); }
    } else if (cmd == "contact") {
      std::string name, w; ls >> name;
      int hops = 1; bool fav = false, hasPos = false; uint8_t type = CONTACT_CHAT; double lat = 0, lon = 0;
      std::string key;
      if (ls >> hops) {
        while (ls >> w) {
          if (w == "fav") fav = true;
          else if (w == "repeater") type = CONTACT_REPEATER;
          else if (w == "room") type = CONTACT_ROOM;
          else if (w == "pos") { ls >> lat >> lon; hasPos = true; }
          else if (w == "key") ls >> key;
        }
      }
      mesh.addContact(name, hops, fav, type, hasPos, lat, lon);
      if (!key.empty()) mesh.setContactKey(name, hexBytes(key));
      app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "net") {
      std::string what, v; ls >> what >> v;
      if (what == "ack") mesh.netAcks = (v == "on");
      else if (what == "delay") mesh.netDelayMs = atoi(v.c_str());
      else if (what == "busy") mesh.radioBusy = (v == "on");
    } else if (cmd == "reboot") {
      mesh.reboot(); safety.begin(&storage); app.begin(&home); runFor(LOOP_MS);   // the SOS state comes from /safety
    } else if (cmd == "pos") {
      std::string a; ls >> a;
      if (a == "none") sys.st.hasPosition = false;
      else { sys.st.lat = atof(a.c_str()); ls >> sys.st.lon; sys.st.hasPosition = true; }
      app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "hear") {
      std::string n; float snr = 0; ls >> n >> snr; mesh.hear(n, snr); runFor(LOOP_MS);
    } else if (cmd == "nearby") {
      std::string n; float there = 0, here = 0; ls >> n >> there >> here;
      if (n == "none") mesh.clearNearby(); else mesh.addNearby(n, there, here);
    } else if (cmd == "tca") {
      int r = -1, c = -1; std::string mode; ls >> r >> c >> mode;
      uint8_t k = KeyMatrix::fromGrid(r, c);
      if (!k) { fprintf(stderr, "line %d: no key at %d,%d\n", lineNo, r, c); g_failures++; continue; }
      if (hw.keyboardEnabled()) {
        if (mode != "up") hw.kbChip.pressGrid(r, c, true);
        if (mode != "down") hw.kbChip.pressGrid(r, c, false);
      } else {
        KeyEvent e;
        if (mode != "up" && matrix.feed(0x80 | k, e)) app.handleKey(e);
        if (mode != "down" && matrix.feed(k, e)) app.handleKey(e);
      }
      runFor(LOOP_MS);
    } else if (cmd == "hw") {
      std::string what, a; ls >> what >> a;
      if (what == "keyboard") {
        if (a == "on") hw.keyboardOn();
        else if (a == "absent") hw.kbChip.absent = true;
        else if (a == "present") hw.kbChip.absent = false;
        else if (a == "nowire") hw.kbChip.intWired = false;
        else if (a == "reset") { hw.kbChip.regs.assign(0x30, 0); hw.kbChip.fifo.clear(); }
        else { fprintf(stderr, "line %d: hw keyboard on|absent|present|reset|nowire\n", lineNo); g_failures++; }
      } else if (what == "gps") {
        if (a == "on") { GpsService* g = hw.gpsOn(); sys.gps = g; mesh.gps = g; app.services().gps = g; }
        else if (a == "baud") ls >> hw.gpsUart.moduleBaud;
        else if (a == "silent") { std::string v; ls >> v; hw.gpsUart.silent = (v == "on"); }
        else if (a == "badsum") { std::string v; ls >> v; hw.gpsUart.corruptChecksums = (v == "on"); }
        else if (a == "fix") { double la = 0, lo = 0; int n = 0; ls >> la >> lo >> n; hw.gpsModuleFix(la, lo, n); }
        else if (a == "nofix") hw.gpsModuleNoFix();
        else { fprintf(stderr, "line %d: hw gps on|baud|silent|badsum|fix|nofix\n", lineNo); g_failures++; }
      } else if (what == "cap") {
        hw.capChip.absent = (a == "absent");
        capP0 = hw.capBegin();
      } else {
        fprintf(stderr, "line %d: hw keyboard|gps|cap\n", lineNo); g_failures++;
      }
      app.invalidate();
      runFor(LOOP_MS);
    } else if (cmd == "expect-hw") {
      std::string what; long want = 0; ls >> what >> want;
      long got = -1;
      if (what == "keyboard") got = hw.kb.ok();
      else if (what == "kb-reinits") got = hw.kb.reinits();
      else if (what == "gps-baud") got = hw.gps.baud();
      else if (what == "gps-present") got = hw.gps.present(sys.virtualMillis);
      else if (what == "cap-p0") got = capP0 && hw.capChip.drives(0, true);
      else if (what == "clock-sets") got = hw.gps.clockSets();
      if (got != want) { fprintf(stderr, "line %d: FAIL hw %s expected %ld, got %ld\n", lineNo, what.c_str(), want, got); g_failures++; }
    } else if (cmd == "lang") {
      std::string l; ls >> l;
      UiSettings s = settings.get();
      if (l == "en") s.language = LANG_EN;
      else if (l == "fr") s.language = LANG_FR;
      else { fprintf(stderr, "line %d: lang en|fr\n", lineNo); g_failures++; continue; }
      settings.save(s); app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "name") {
      UiSettings s = settings.get(); std::string n = rest(ls);
      utf8Copy(s.nodeName, sizeof(s.nodeName), n.c_str());
      settings.save(s); app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "battery") {
      std::string c; ls >> sys.st.batteryPercent >> c; sys.st.charging = (c == "charging"); app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "gps") {
      std::string m; ls >> m;
      int sats = 0;
      if (m == "fix") ls >> sats;
      gpsSvc.quick(m, sats);
      app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "nmea") {
      std::string s = rest(ls);
      if (!gpsSvc.feed(s)) { fprintf(stderr, "line %d: NMEA sentence rejected: %s\n", lineNo, s.c_str()); g_failures++; }
      runFor(LOOP_MS);
    } else if (cmd == "nmeafile") {
      std::string path; uint32_t ms = 1000; ls >> path >> ms;
      if (!ms) ms = 1000;
      std::ifstream nf(path);
      if (!nf) { fprintf(stderr, "line %d: cannot open %s\n", lineNo, path.c_str()); g_failures++; continue; }
      std::string s; int count = 0;
      while (std::getline(nf, s)) {
        if (s.empty()) continue;
        gpsSvc.feed(s);
        // a new second starts with RMC: advance the clock between groups
        if (s.compare(3, 3, "RMC") == 0) runFor(ms);
        count++;
      }
      printf("[SIM] replayed %d NMEA sentences from %s\n", count, path.c_str());
    } else if (cmd == "demo") {
      demo = true;
      demoGps.baseUnix = sys.nowUnix() ? sys.nowUnix() : demoGps.baseUnix;
      sys.gps = &demoGps;
      mesh.gps = &demoGps;
      app.services().gps = &demoGps;
      mesh.enableBot(42);
      mesh.seedDemo();
      runFor(LOOP_MS);
    } else if (cmd == "sd") {
      std::string v; ls >> v; backup.card = (v == "on"); app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "tiles") {
      std::string d; ls >> d;
      if (!tiles.open(d)) { fprintf(stderr, "line %d: no tiles in %s\n", lineNo, d.c_str()); g_failures++; }
    } else if (cmd == "expect-route") {
      int points = 0, placed = 0, ambiguous = 0, unknown = 0;
      ls >> points >> placed >> ambiguous >> unknown;
      const ResolvedRoute& r = routeScreen.route();
      if (points != r.count || placed != r.placed || ambiguous != r.ambiguous || unknown != r.unknown) {
        fprintf(stderr, "line %d: FAIL route expected %d %d %d %d, got %d %d %d %d\n", lineNo, points, placed, ambiguous, unknown,
                r.count, r.placed, r.ambiguous, r.unknown);
        g_failures++;
      }
    } else if (cmd == "expect-compass") {
      std::string want; ls >> want;
      std::string got = compass.headingUp() ? "heading" : "north";
      if (want != got) { fprintf(stderr, "line %d: FAIL compass expected %s up, got %s\n", lineNo, want.c_str(), got.c_str()); g_failures++; }
    } else if (cmd == "expect-contact-pos") {
      std::string name, a, b; ls >> name >> a >> b;
      ContactView c;
      std::string got = "none";
      if (mesh.findContact(mesh.keyByName(name), c) && c.hasPos) {
        char buf[48];
        snprintf(buf, sizeof(buf), "%.5f %.5f", c.latE6 / 1e6, c.lonE6 / 1e6);
        got = buf;
      }
      std::string want = a == "none" ? "none" : a + " " + b;
      if (want != got) { fprintf(stderr, "line %d: FAIL position of %s expected %s, got %s\n", lineNo, name.c_str(), want.c_str(), got.c_str()); g_failures++; }
    } else if (cmd == "expect-zoom") {
      int want = 0; ls >> want;
      if (want != map.zoom()) { fprintf(stderr, "line %d: FAIL expected zoom %d, got %d\n", lineNo, want, map.zoom()); g_failures++; }
    } else if (cmd == "expect-tiles-read") {
      int want = 0; ls >> want;
      if (want != tiles.tilesRead) { fprintf(stderr, "line %d: FAIL expected %d tile reads, got %d\n", lineNo, want, tiles.tilesRead); g_failures++; }
    } else if (cmd == "nmea-bad") {
      std::string s = rest(ls);
      if (gpsSvc.feed(s)) { fprintf(stderr, "line %d: FAIL NMEA sentence accepted: %s\n", lineNo, s.c_str()); g_failures++; }
    } else if (cmd == "expect-adverts-pos") {
      int want = 0; ls >> want;
      if (want != mesh.advertsWithPosition) { fprintf(stderr, "line %d: FAIL expected %d adverts with position, got %d\n", lineNo, want, mesh.advertsWithPosition); g_failures++; }
    } else if (cmd == "expect-gps") {
      std::string field, want; ls >> field >> want;
      const GpsState& g = app.services().gps->state();
      char got[32];
      if (field == "fix") snprintf(got, sizeof(got), "%d", g.valid ? 1 : 0);
      else if (field == "sats") snprintf(got, sizeof(got), "%u", g.sats);
      else if (field == "lat") snprintf(got, sizeof(got), "%.6f", g.lat);
      else if (field == "lon") snprintf(got, sizeof(got), "%.6f", g.lon);
      else if (field == "speed") snprintf(got, sizeof(got), "%.1f", g.speedKmh);
      else snprintf(got, sizeof(got), "<unknown>");
      if (want != got) { fprintf(stderr, "line %d: FAIL gps %s expected %s, got %s\n", lineNo, field.c_str(), want.c_str(), got); g_failures++; }
    } else if (cmd == "dual") {
      std::string v; ls >> v; sys.dualBoot = (v == "on"); app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "expect-companion-boots") {
      int want = 0; ls >> want;
      if (want != sys.companionBoots) { fprintf(stderr, "line %d: FAIL expected %d companion boots, got %d\n", lineNo, want, sys.companionBoots); g_failures++; }
    } else if (cmd == "ble") {
      std::string m; ls >> m;
      sys.st.bleEnabled = (m != "off"); sys.st.bleConnected = (m == "connected");
      app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "time") {
      uint32_t t; ls >> t; sys.st.unixTime = t - sys.virtualMillis / 1000; app.invalidate(); runFor(LOOP_MS);
    } else if (cmd == "shot") {
      std::string n; ls >> n;
      app.drawAll();
      std::string path = outDir + "/" + n + ".png";
      if (writePng(path)) printf("[SIM] screenshot %s\n", path.c_str());
      else { fprintf(stderr, "line %d: cannot write %s\n", lineNo, path.c_str()); g_failures++; }
    } else if (cmd == "expect-screen") {
      std::string want = rest(ls);
      const char* got = app.top() ? app.top()->title() : "";
      if (want != got) { fprintf(stderr, "line %d: FAIL expected screen '%s', got '%s'\n", lineNo, want.c_str(), got); g_failures++; }
    } else if (cmd == "expect-help") {
      std::string want = rest(ls);
      const char* got = app.top() ? app.top()->help() : "";
      if (want != got) { fprintf(stderr, "line %d: FAIL expected help '%s', got '%s'\n", lineNo, want.c_str(), got); g_failures++; }
    } else if (cmd == "expect-unread") {
      int want = 0; ls >> want;
      int got = mesh.unreadCount();
      if (want != got) { fprintf(stderr, "line %d: FAIL expected %d unread, got %d\n", lineNo, want, got); g_failures++; }
    } else if (cmd == "expect-admin") {
      std::string want, role; int reboots = -1, adverts = -1; ls >> want >> role >> reboots >> adverts;
      const repadmin::Session* q = mesh.adminSession();
      const char* names[] = {"idle", "loggingin", "ready", "failed"};
      const std::string got = q ? names[(int)q->state()] : "none";
      const std::string gotRole = q && q->admin() ? "admin" : "guest";
      if (got != want || (!role.empty() && role != gotRole) || (reboots >= 0 && reboots != mesh.demoReboots) ||
          (adverts >= 0 && adverts != mesh.demoAdverts)) {
        fprintf(stderr, "line %d: FAIL admin expected %s %s %d %d, got %s %s %d %d\n", lineNo, want.c_str(), role.c_str(),
                reboots, adverts, got.c_str(), gotRole.c_str(), mesh.demoReboots, mesh.demoAdverts);
        g_failures++;
      }
    } else if (cmd == "expect-battery-left") {
      int lo = 0, hi = 0; ls >> lo >> hi;
      const int got = app.battery().minutesLeft();
      if (got < lo || got > hi) {
        fprintf(stderr, "line %d: FAIL battery time left expected %d..%d min, got %d\n", lineNo, lo, hi, got);
        g_failures++;
      }
    } else if (cmd == "expect-sd-file") {
      std::string path; ls >> path; const std::string want = rest(ls);
      std::string got;
      std::string real = sdDir + path;
      if (path.find('*') != std::string::npos) {   // a file name with a key in it: the first match
        glob_t g;
        if (glob(real.c_str(), 0, nullptr, &g) == 0 && g.gl_pathc) real = g.gl_pathv[0];
        globfree(&g);
      }
      if (FILE* f = fopen(real.c_str(), "rb")) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) got.append(buf, n);
        fclose(f);
      }
      if (got.find(want) == std::string::npos) {
        fprintf(stderr, "line %d: FAIL %s on the SD card: '%s' not found (%zu bytes)\n", lineNo, path.c_str(), want.c_str(), got.size());
        g_failures++;
      }
    } else if (cmd == "probe-lost") {
      int v = 1; ls >> v; mesh.probeLost = v != 0;
    } else if (cmd == "expect-range") {
      uint32_t sent = 0, ok = 0; ls >> sent >> ok;
      if (app.range().sent() != sent || app.range().answered() != ok) {
        fprintf(stderr, "line %d: FAIL range test expected %u/%u, got %u/%u\n", lineNo, sent, ok, app.range().sent(), app.range().answered());
        g_failures++;
      }
    } else if (cmd == "expect-signal") {
      int want = 0; ls >> want;
      if (signalScreen().history().count() != want) {
        fprintf(stderr, "line %d: FAIL signal finder expected %d packets, got %d\n", lineNo, want, signalScreen().history().count());
        g_failures++;
      }
    } else if (cmd == "expect-share") {
      const std::string want = rest(ls);
      if (want != shareScreen().uri()) {
        fprintf(stderr, "line %d: FAIL share link expected '%s', got '%s'\n", lineNo, want.c_str(), shareScreen().uri());
        g_failures++;
      }
    } else if (cmd == "trace-snr") {
      float db = 0; ls >> db; mesh.setTraceSnr(db);
    } else if (cmd == "expect-trace") {
      std::string want; int links = -1; ls >> want >> links;
      const traceroute::Request* q = mesh.traceRequest();
      const char* names[] = {"idle", "waiting", "answered", "noanswer"};
      const std::string got = q ? names[(int)q->state()] : "none";
      const int n = q && q->state() == traceroute::Request::State::Answered ? q->result().count : 0;
      if (got != want || (links >= 0 && links != n)) {
        fprintf(stderr, "line %d: FAIL trace expected %s/%d, got %s/%d\n", lineNo, want.c_str(), links, got.c_str(), n);
        g_failures++;
      }
    } else if (cmd == "expect-telemetry") {
      std::string want; int readings = -1; ls >> want >> readings;
      const telemetry::Request* q = mesh.telemetryRequest();
      const char* names[] = {"idle", "waiting", "answered", "noanswer"};
      const std::string got = q ? names[(int)q->state()] : "none";
      telemetry::Reading r[16];
      const int n = q ? telemetry::decode(q->data(), q->size(), r, 16) : 0;
      if (got != want || (readings >= 0 && readings != n)) {
        fprintf(stderr, "line %d: FAIL telemetry expected %s/%d, got %s/%d\n", lineNo, want.c_str(), readings, got.c_str(), n);
        g_failures++;
      }
    } else if (cmd == "expect-setting") {
      std::string field; ls >> field; std::string want = rest(ls);
      const UiSettings& s = settings.get();
      std::string got;
      if (field == "name") got = s.nodeName;
      else if (field == "preset") got = std::to_string(s.radioPreset);
      else if (field == "tx") got = std::to_string(s.txPowerDbm);
      else if (field == "tz") got = std::to_string(s.utcOffsetMinutes);
      else if (field == "timeout") got = std::to_string(s.screenTimeoutSecs);
      else if (field == "sound") got = std::to_string(s.sound);
      else if (field == "ble") got = std::to_string(s.ble);
      else if (field == "share") got = std::to_string(s.shareLocation);
      else if (field == "wake") got = std::to_string(s.wakeOn);
      else if (field == "pathid") got = std::to_string(s.pathHashBytes);
      else if (field == "theme") got = s.theme;
      else if (field == "brightness") got = std::to_string(s.brightness);
      else if (field == "lang") got = s.language == LANG_FR ? "fr" : "en";
      else if (field == "pathbytes") got = std::to_string(s.pathHashBytes);
      else if (field == "region") got = s.region;
      else if (field == "dst") got = std::to_string((int)s.dstRule);
      else if (field == "blur") got = std::to_string((int)s.positionBlur);
      else if (field == "autoshare") got = std::to_string((int)s.autoAdvertMin);
      else if (field == "setup") got = std::to_string((int)s.setupDone);
      else if (field == "telemetry") got = std::to_string((int)s.telemetryMode);
      else if (field == "saver") got = std::to_string((int)s.saver);
      else if (field == "motion") got = std::to_string((int)s.motion);
      else if (field == "layout") got = KEY_LAYOUTS[keyLayoutCurrent(s.keyLayout, s.keyLayoutMask)].code;
      else if (field == "layouts") got = std::to_string(keyLayoutEnabledMask(s.keyLayoutMask));
      else got = "<unknown field>";
      if (want != got) { fprintf(stderr, "line %d: FAIL setting %s expected '%s', got '%s'\n", lineNo, field.c_str(), want.c_str(), got.c_str()); g_failures++; }
    } else if (cmd == "expect-convs") {
      int want = 0; ls >> want;
      if (want != mesh.messages().count()) { fprintf(stderr, "line %d: FAIL expected %d conversations, got %d\n", lineNo, want, mesh.messages().count()); g_failures++; }
    } else if (cmd == "contacts-max") {
      ls >> mesh.capacity; runFor(LOOP_MS);
    } else if (cmd == "expect-has-contact") {
      std::string name; int want = 0; ls >> name >> want;
      ContactView c;
      bool has = false;
      for (int i = 0; i < mesh.contactCount(); i++) if (mesh.contactAt(i, c) && name == c.name) has = true;
      if (has != (want != 0)) { fprintf(stderr, "line %d: FAIL contact %s expected %s\n", lineNo, name.c_str(), want ? "present" : "absent"); g_failures++; }
    } else if (cmd == "expect-contacts") {
      int want = 0; ls >> want;
      if (want != mesh.contactCount()) { fprintf(stderr, "line %d: FAIL expected %d contacts, got %d\n", lineNo, want, mesh.contactCount()); g_failures++; }
    } else if (cmd == "pkt") {
      std::string type, from, region; int hops = 0; float snr = 0;
      ls >> type >> from >> hops >> snr >> region;
      mesh.hearPacket(type, from, hops, snr, region); runFor(LOOP_MS);
    } else if (cmd == "telemetry-silent") {
      std::string name; int on = 1; ls >> name >> on;
      mesh.setTelemetrySilent(name, on != 0);
    } else if (cmd == "airtime") {
      uint32_t ms = 0; ls >> ms; mesh.addAirtime(ms); runFor(LOOP_MS * 2);
    } else if (cmd == "sdcapture") {
      int want = 0; ls >> want;
      if ((want != 0) != mesh.packetCapture()) { fprintf(stderr, "line %d: FAIL packet capture expected %d\n", lineNo, want); g_failures++; }
    } else if (cmd == "expect-packets") {
      uint32_t want = 0; ls >> want;
      if (want != mesh.packetLog().total()) { fprintf(stderr, "line %d: FAIL expected %u packets, got %u\n", lineNo, want, mesh.packetLog().total()); g_failures++; }
    } else if (cmd == "expect-last-tx") {
      std::string type, route; int bytes = 0; ls >> type >> route >> bytes;
      const PacketRecord* tx = nullptr;
      for (int i = 0; i < mesh.packetLog().count() && !tx; i++) {
        const PacketRecord* r = mesh.packetLog().recent(i);
        if (r->tx()) tx = r;
      }
      if (!tx || type != PacketLog::typeName(tx->type) || route != PacketLog::routeName(tx->route) || bytes != tx->hashBytes) {
        fprintf(stderr, "line %d: FAIL last sent packet expected %s %s %d, got %s %s %d\n", lineNo, type.c_str(), route.c_str(), bytes,
                tx ? PacketLog::typeName(tx->type) : "none", tx ? PacketLog::routeName(tx->route) : "-", tx ? tx->hashBytes : 0);
        g_failures++;
      }
    } else if (cmd == "expect-nearby") {
      int want = 0; ls >> want;
      if (want != mesh.discovery().count()) { fprintf(stderr, "line %d: FAIL expected %d nearby repeaters, got %d\n", lineNo, want, mesh.discovery().count()); g_failures++; }
    } else if (cmd == "expect-echo") {
      std::string conv; int want = 0; ls >> conv >> want;
      StoredMsg m;
      ConvKey k = mesh.keyByName(conv);
      const int got = k.valid() && mesh.messages().loadRecent(k, &m, 1, 0) == 1 ? (m.hops == 0xFF ? 0 : m.hops) : -1;
      if (got != want) { fprintf(stderr, "line %d: FAIL echo of the last message in %s: expected %d repeaters, got %d\n", lineNo, conv.c_str(), want, got); g_failures++; }
    } else if (cmd == "echo") {
      int n = 1; ls >> n; mesh.echoLast(n); runFor(LOOP_MS);
    } else if (cmd == "expect-tracer") {
      int nodes = 0, links = -1; ls >> nodes >> links;
      TrafficTracer& t = mesh.tracer();
      if (t.nodes() != nodes || (links >= 0 && t.links() != links)) {
        fprintf(stderr, "line %d: FAIL tracer expected %d nodes %d links, got %d nodes %d links\n", lineNo, nodes, links, t.nodes(), t.links());
        g_failures++;
      }
    } else if (cmd == "themes") {
      ls >> themes.dir; app.loadThemes(); runFor(LOOP_MS);
    } else if (cmd == "theme") {
      UiSettings s = settings.get();
      std::string name; std::getline(ls >> std::ws, name);
      snprintf(s.theme, sizeof(s.theme), "%s", name.c_str()); settings.save(s); runFor(LOOP_MS);
    } else if (cmd == "expect-theme") {
      std::string want; std::getline(ls >> std::ws, want);
      if (want != theme::applied()) { fprintf(stderr, "line %d: FAIL theme expected '%s', got '%s'\n", lineNo, want.c_str(), theme::applied()); g_failures++; }
    } else if (cmd == "expect-radio") {
      std::string want, got;
      std::getline(ls >> std::ws, want);
      char d[48];
      RadioConfig::describe(RadioConfig::of(settings.get()), d, sizeof(d));
      if (want != d) { fprintf(stderr, "line %d: FAIL radio expected '%s', got '%s'\n", lineNo, want.c_str(), d); g_failures++; }
    } else if (cmd == "screen") {
      std::string v; ls >> v; screenOff = v == "off";
    } else if (cmd == "motion") {
      std::string v; ls >> v;
      const MotionDetector::Event ev = v == "lift" ? MotionDetector::Event::Lift : v == "shake" ? MotionDetector::Event::Shake
                                     : v == "facedown" ? MotionDetector::Event::FaceDown : MotionDetector::Event::FaceUp;
      const bool wake = app.motion((uint8_t)ev);
      if (wake && screenOff) { screenOff = false; woke++; }
      if (ev == MotionDetector::Event::FaceDown && settings.get().motion >= 2) screenOff = true;   // as the firmware
      runFor(LOOP_MS);
    } else if (cmd == "expect-woke") {
      int want = 0; ls >> want;
      if (want != woke) { fprintf(stderr, "line %d: FAIL expected the screen woken %d times, got %d\n", lineNo, want, woke); g_failures++; }
    } else if (cmd == "expect-sounds") {
      int want = 0; ls >> want;
      if (want != sys.sounds) { fprintf(stderr, "line %d: FAIL expected %d sounds, got %d\n", lineNo, want, sys.sounds); g_failures++; }
    } else if (cmd == "firstboot") {
      settings.s = UiSettings();
      settings.s.setupDone = 0;
      i18n::set(settings.s.language);
      app.begin(&home);
      app.startSetup();
      runFor(LOOP_MS);
    } else if (cmd == "expect-tour") {
      int want = 0; ls >> want;
      const int got = app.tutorialActive() ? app.tutorialStep() + 1 : 0;
      if (got != want) { fprintf(stderr, "line %d: FAIL tour step expected %d, got %d\n", lineNo, want, got); g_failures++; }
    } else if (cmd == "expect-map-missing") {
      int want = 0; ls >> want;
      if (want != map.lastMissingTiles()) { fprintf(stderr, "line %d: FAIL expected %d empty map tiles, got %d\n", lineNo, want, map.lastMissingTiles()); g_failures++; }
    } else if (cmd == "expect-beeps") {
      int want = 0; ls >> want;
      if (want != sys.beeps) { fprintf(stderr, "line %d: FAIL expected %d beeps, got %d\n", lineNo, want, sys.beeps); g_failures++; }
    } else if (cmd == "expect-clock") {
      std::string want; ls >> want;
      const uint32_t u = sys.status().unixTime;
      char got[12];
      formatClock(u, localOffsetMinutes(settings.get(), u), got, sizeof(got));
      if (want != got) { fprintf(stderr, "line %d: FAIL clock expected %s, got %s\n", lineNo, want.c_str(), got); g_failures++; }
    } else if (cmd == "expect-advert-at") {
      double la = 0, lo = 0; ls >> la >> lo;
      if (fabs(mesh.lastAdvertLat - la) > 0.0005 || fabs(mesh.lastAdvertLon - lo) > 0.0005) {
        fprintf(stderr, "line %d: FAIL last advert at %.5f, %.5f, expected %.5f, %.5f\n", lineNo, mesh.lastAdvertLat, mesh.lastAdvertLon, la, lo);
        g_failures++;
      }
    } else if (cmd == "expect-record") {
      std::string kind, name; double m = 0; ls >> kind >> name >> m;
      const DistanceRecord& r = mesh.records().best(kind == "direct");
      if (name != r.name || fabs((double)r.meters - m) > m * 0.01) {
        fprintf(stderr, "line %d: FAIL %s record expected %s %.0f m, got '%s' %u m\n", lineNo, kind.c_str(), name.c_str(), m, r.name, (unsigned)r.meters);
        g_failures++;
      }
    } else if (cmd == "expect-timer") {
      std::string conv; long want = 0; ls >> conv >> want;
      ConvKey k = mesh.keyByName(conv);
      const long got = k.valid() ? (long)mesh.timers().get(k) : -1;
      if (got != want) { fprintf(stderr, "line %d: FAIL timer of %s: expected %ld s, got %ld\n", lineNo, conv.c_str(), want, got); g_failures++; }
    } else if (cmd == "expect-erased") {
      std::string conv; int want = 0; ls >> conv >> want;
      ConvKey k = mesh.keyByName(conv);
      int got = -1;
      if (k.valid()) {
        got = 0;
        StoredMsg m[MessageStore::MAX_MSGS];
        const int n = mesh.messages().loadRecent(k, m, MessageStore::MAX_MSGS, 0);
        for (int i = 0; i < n; i++) got += MessageStore::erased(m[i]);
      }
      if (got != want) { fprintf(stderr, "line %d: FAIL erased in %s: expected %d, got %d\n", lineNo, conv.c_str(), want, got); g_failures++; }
    } else if (cmd == "expect-msgs") {
      std::string conv; int want = 0; ls >> conv >> want;
      ConvKey k = mesh.keyByName(conv);
      int got = k.valid() ? (int)mesh.messages().total(k) : -1;
      if (want != got) { fprintf(stderr, "line %d: FAIL expected %d messages in %s, got %d\n", lineNo, want, conv.c_str(), got); g_failures++; }
    } else if (cmd == "expect-last-sender") {
      std::string conv, want; ls >> conv >> std::quoted(want);
      ConvKey k = mesh.keyByName(conv);
      StoredMsg m;
      if (!k.valid() || mesh.messages().loadRecent(k, &m, 1, 0) != 1) {
        fprintf(stderr, "line %d: FAIL no message in %s\n", lineNo, conv.c_str()); g_failures++;
      } else if (want != m.sender) {
        fprintf(stderr, "line %d: FAIL last sender of %s: expected '%s', got '%s'\n", lineNo, conv.c_str(), want.c_str(), m.sender);
        g_failures++;
      }
    } else if (cmd == "expect-last") {
      std::string conv, state; ls >> conv >> state; std::string text = rest(ls);
      static const char* const names[] = {"received", "pending", "sent", "sent", "delivered", "failed", "channel", "waiting"};
      ConvKey k = mesh.keyByName(conv);
      StoredMsg m;
      if (!k.valid() || mesh.messages().loadRecent(k, &m, 1, 0) != 1) {
        fprintf(stderr, "line %d: FAIL no message in %s\n", lineNo, conv.c_str()); g_failures++;
      } else {
        std::string got = m.state < 8 ? names[m.state] : "?";
        // A text ending in "*" only checks the start (random results: dice, coins)
        const bool prefix = !text.empty() && text.back() == '*';
        const bool textOk = text.empty() || (prefix ? strncmp(m.text, text.c_str(), text.size() - 1) == 0 : text == m.text);
        if (got != state || !textOk) {
          fprintf(stderr, "line %d: FAIL last of %s: expected %s '%s', got %s '%s'\n", lineNo, conv.c_str(), state.c_str(), text.c_str(), got.c_str(), m.text);
          g_failures++;
        }
      }
    } else {
      fprintf(stderr, "line %d: unknown command '%s'\n", lineNo, cmd.c_str());
      g_failures++;
    }
  }

  printf("[SIM] done: %u ms simulated, %d frames drawn, %d failure(s)\n", sys.virtualMillis, g_frames, g_failures);
  return g_failures ? 1 : 0;
}
