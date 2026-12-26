#include "MessagingScreens.h"
#include "../drivers/Geohash.h"
#include "../drivers/PositionBlur.h"
#include "../drivers/Telemetry.h"
#include "../drivers/TraceRoute.h"
#include "../drivers/NodeLookup.h"
#include "ShareScreen.h"
#include "RepeaterAdminScreen.h"
#include "RadioToolsScreens.h"
#include "../drivers/TextMatch.h"
#include "../drivers/TimeZone.h"
#include "GpsScreens.h"
#include "MapScreen.h"
#include "RouteScreen.h"
#include "../Geo.h"
#include "../drivers/GeoText.h"
#include "../drivers/Abbreviator.h"
#include "../drivers/ChatCommands.h"
#include "../drivers/LoraAirtime.h"
#include "../drivers/AirtimeMeter.h"
#include "../drivers/ConversationTimers.h"
#include "../drivers/RadioConfig.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

namespace {

uint32_t nowUnix(App& app) { return app.services().sys->status().unixTime; }
// The offset of the local time at `at` (summer time included, UX-6); 0: now
int utcOffset(App& app, uint32_t at = 0) { return localOffsetMinutes(app.services().settings->get(), at ? at : nowUnix(app)); }

void hopsLabel(int8_t hops, char* out, size_t n) {
  if (hops < 0) snprintf(out, n, "%s", tr("path ?", "chemin ?"));
  else if (hops == 0) snprintf(out, n, "direct");
  else snprintf(out, n, tr("%d hop%s", "%d saut%s"), hops, hops > 1 ? "s" : "");
}

const char* deliveryStatus(const StoredMsg& m, uint16_t* color) {
  switch (m.state) {
    case MSG_PENDING: return tr("sending...", "envoi...");
    case MSG_SENT_FLOOD:
    case MSG_SENT_DIRECT: return m.attempt > 1 ? tr("resent", "renvoyé") : tr("sent", "envoyé");
    case MSG_DELIVERED: *color = COLOR_OK; return tr("delivered", "reçu");
    case MSG_FAILED: *color = COLOR_BAD; return tr("failed", "échec");
    case MSG_WAITING: *color = COLOR_WARN; return tr("waits for them", "en attente");
    case MSG_CHANNEL_SENT: {
      // Echo receipts (RADIO-13): the repeaters heard relaying it
      static char b[32];
      if (m.hops == 0xFF) return tr("sent", "envoyé");
      snprintf(b, sizeof(b), tr("sent \xC2\xB7 %u rpt", "envoyé \xC2\xB7 %u rel."), (unsigned)m.hops);
      *color = COLOR_OK;
      return b;
    }
    default: return "";
  }
}

const char* typePrefix(uint8_t type) {
  switch (type) {
    case CONTACT_REPEATER: return "[R] ";
    case CONTACT_ROOM: return tr("[Rm] ", "[S] ");
    case CONTACT_SENSOR: return tr("[Sn] ", "[C] ");
    default: return "";
  }
}

const char* typeName(uint8_t type) {
  switch (type) {
    case CONTACT_CHAT: return tr("Person", "Personne");
    case CONTACT_REPEATER: return tr("Repeater", "Répéteur");
    case CONTACT_ROOM: return tr("Room", "Salon");
    case CONTACT_SENSOR: return tr("Sensor", "Capteur");
    default: return "?";
  }
}

void emptyState(lgfx::LovyanGFX& g, const char* l1, const char* l2) {
  g.setTextDatum(lgfx::middle_center);
  g.setFont(&fontText);
  g.setTextColor(DIM);
  g.drawString(l1, SCREEN_W / 2, CONTENT_Y + CONTENT_H / 2 - 8);
  g.drawString(l2, SCREEN_W / 2, CONTENT_Y + CONTENT_H / 2 + 8);
  g.setTextDatum(lgfx::top_left);
}

// Who can be tagged from a conversation, in the order of preference (MESSAGING-13): favourites, then the recent senders
// of this conversation (newest first), then the other contacts. People only, never myself.
class ChatMentionSource : public MentionSource {
public:
  ChatMentionSource(App& app, const StoredMsg* msgs, int n) : _mesh(*app.services().mesh), _msgs(msgs), _n(n) {
    _contacts = _mesh.contactCount();
    ContactView c;
    while (_favs < _contacts && _mesh.contactAt(_favs, c) && c.favourite) _favs++;
  }
  int count() override { return _contacts + _n; }
  bool name(int i, char* out, size_t n) override {
    if (i < _favs) return contact(i, out, n);
    if (i < _favs + _n) {                       // senders, newest first
      const StoredMsg& m = _msgs[_n - 1 - (i - _favs)];
      if (m.outgoing || !m.sender[0]) return false;
      return keep(m.sender, out, n);
    }
    return contact(i - _n, out, n);
  }

private:
  bool contact(int i, char* out, size_t n) {
    ContactView c;
    if (!_mesh.contactAt(i, c) || c.type != CONTACT_CHAT) return false;
    return keep(c.name, out, n);
  }
  bool keep(const char* name, char* out, size_t n) {
    if (MentionText::sameName(name, _mesh.selfName())) return false;
    snprintf(out, n, "%s", name);
    return true;
  }
  MeshService& _mesh;
  const StoredMsg* _msgs;
  int _n;
  int _contacts = 0, _favs = 0;
};

}  // namespace

bool ConfirmPress::check(App& app, int t, const char* what) {
  if (target == t && (int32_t)(app.now() - until) < 0) {
    target = -1;
    return true;
  }
  target = t;
  until = app.now() + 3000;
  app.notify(what, tr("Press D again to confirm", "Appuyer encore sur D pour confirmer"), 3000);
  return false;
}

// =============================================================== ChatScreen

void ChatScreen::open(App& app, const ConvKey& key, const char* name) {
  if (key != _key) _draft[0] = 0;   // the draft belongs to one conversation
  _picker.close();
  _quickOpen = false;
  _key = key;
  utf8Copy(_title, sizeof(_title), name);
  _scroll = 0;
  _selecting = false;
  _maxLen = app.services().mesh->maxTextLen(key);
  if (_maxLen > MSG_TEXT_MAX) _maxLen = MSG_TEXT_MAX;
}

void ChatScreen::onEnter(App& app) { reload(app); }

void ChatScreen::countPollVotes(App& app) {
  // Each poll shown: the votes of every later message - those on screen and the newer ones in the store when the
  // view is scrolled up (read one at a time, at most MAX_NEWER) - one per person, the last one counts
  static constexpr int MAX_NEWER = 30;
  MessageStore& st = app.services().mesh->messages();
  for (int i = 0; i < _n; i++) {
    _tally[i][0] = 0;
    const int options = ChatCommands::pollOptions(_msgs[i].text);
    if (!options) continue;
    struct Voter { char who[24]; int vote; };
    Voter voters[16];
    int nv = 0;
    auto count = [&](const StoredMsg& m) {
      const int v = ChatCommands::pollVote(m.text, options);
      if (!v) return;
      const char* who = m.outgoing ? "\x01me" : (m.sender[0] ? m.sender : _title);
      for (int k = 0; k < nv; k++) {
        if (!strcmp(voters[k].who, who)) { voters[k].vote = v; return; }
      }
      if (nv < 16) {
        snprintf(voters[nv].who, sizeof(voters[nv].who), "%s", who);
        voters[nv++].vote = v;
      }
    };
    for (int j = i + 1; j < _n; j++) count(_msgs[j]);
    // Sequence numbers count every message ever written: the newest is written - 1, the screen skips _scroll of them
    const ConvMeta* meta = st.find(_key);
    const uint32_t written = meta ? meta->total : 0;
    uint32_t from = written > (uint32_t)_scroll ? written - (uint32_t)_scroll : 0;
    if (_scroll > MAX_NEWER) from = written - MAX_NEWER;   // the newest MAX_NEWER only
    for (uint32_t seq = from; seq < written && _scroll > 0; seq++) {
      StoredMsg m;
      if (st.read(_key, seq, m)) count(m);
    }
    int votes[10] = {};
    for (int k = 0; k < nv; k++) votes[voters[k].vote]++;
    size_t o = (size_t)snprintf(_tally[i], sizeof(_tally[i]), "%s", tr("votes:", "votes :"));
    for (int k = 1; k <= options && o < sizeof(_tally[i]); k++) o += (size_t)snprintf(_tally[i] + o, sizeof(_tally[i]) - o, " %d)%d", k, votes[k]);
  }
}

int ChatScreen::reactionTarget(int kept, const StoredMsg& r, const char* target) const {
  // The nearest earlier bubble written by the person named ("@[name]"); without a name (a direct conversation), the
  // nearest earlier one from the other side
  for (int j = kept - 1; j >= 0; j--) {
    const StoredMsg& m = _msgs[j];
    if (target[0]) {
      const char* who = m.outgoing ? _selfName : (m.sender[0] ? m.sender : _title);
      if (MentionText::sameName(who, target)) return j;
    } else if (m.outgoing != r.outgoing) {
      return j;
    }
  }
  return -1;
}

void ChatScreen::reload(App& app) {
  utf8Copy(_selfName, sizeof(_selfName), app.services().mesh->selfName());
  MessageStore& st = app.services().mesh->messages();
  if (const ConvMeta* c = st.find(_key)) utf8Copy(_title, sizeof(_title), c->name);
  const uint32_t timer = app.services().mesh->timers().get(_key);
  if (timer) {
    char d[12];
    ConversationTimers::format(timer, d, sizeof(d));
    snprintf(_shownTitle, sizeof(_shownTitle), "%s (%s)", _title, d);
  } else {
    snprintf(_shownTitle, sizeof(_shownTitle), "%s", _title);
  }
  for (int pass = 0; pass < 2; pass++) {
    _total = st.total(_key);
    if (_scroll > 0 && (uint32_t)_scroll >= _total) _scroll = _total ? _total - 1 : 0;
    const int loaded = st.loadRecent(_key, _msgs, WINDOW, _scroll);
    // Erased messages (a timer) are not shown; reactions become chips on the message they answer
    int kept = 0, firstKept = -1;
    _newestHidden = false;
    for (int i = 0; i < loaded; i++) {
      const StoredMsg& m = _msgs[i];
      bool hide = MessageStore::erased(m);
      if (!hide) {
        if (firstKept < 0) firstKept = i;
        char target[24];
        const int kind = Reactions::parse(m.text, target, sizeof(target));
        const int t = kind >= 0 ? reactionTarget(kept, m, target) : -1;
        if (t >= 0) {
          if (_react[t][kind] < 255) _react[t][kind]++;
          hide = true;
        }
      }
      if (hide) {
        if (i == loaded - 1) _newestHidden = true;
        continue;
      }
      if (kept != i) _msgs[kept] = _msgs[i];
      memset(_react[kept], 0, sizeof(_react[kept]));
      kept++;
    }
    _n = kept;
    // Erased ones are the oldest: nothing to scroll up to beyond the oldest one kept
    if (firstKept > 0) _total = (uint32_t)(_scroll + loaded - firstKept);
    else if (firstKept < 0 && loaded) _total = (uint32_t)_scroll;
    if (_n || _scroll == 0) break;
    _scroll = 0;                              // everything here vanished: back to the newest
    _selecting = false;
  }
  countPollVotes(app);
  _layoutValid = false;
  st.markRead(_key);
}

bool ChatScreen::step(App& app, int delta) {
  // One message older (+1) or newer (-1); messages that are not bubbles (a reaction, an erased one) are skipped
  for (int guard = 0; guard < WINDOW; guard++) {
    if (delta > 0 && (uint32_t)_scroll + 1 >= _total) return false;
    if (delta < 0 && _scroll == 0) return false;
    _scroll += delta;
    reload(app);
    if (!_newestHidden) return true;
  }
  return true;
}

void ChatScreen::draftChanged(App& app) {
  ChatMentionSource src(app, _msgs, _n);
  _picker.update(_draft, src);
}

bool ChatScreen::onKey(App& app, const KeyEvent& e) {
  _cursorOn = true;
  _lastBlink = app.now();
  if (_picker.open()) {                          // the "@" suggestions take the arrows, Enter, Tab and Esc
    switch (e.code) {
      case KeyCode::Up: _picker.move(-1); return true;
      case KeyCode::Down: _picker.move(+1); return true;
      case KeyCode::Enter:
      case KeyCode::Tab:
        if (_picker.count()) {
          if (!_picker.accept(_draft, (size_t)_maxLen + 1)) app.notify(tr("Message too long", "Message trop long"), "", 1500);
          return true;
        }
        if (e.code == KeyCode::Tab) return true;
        _picker.close();                         // no contact matches: Enter sends the text as typed
        break;
      case KeyCode::Esc: _picker.close(); return true;
      default: break;
    }
  }
  if (_quickOpen) {                              // the quick replies take the arrows, Enter, digits and Esc
    QuickReplies& q = app.services().mesh->quickReplies();
    const int n = q.count();
    switch (e.code) {
      case KeyCode::Up: if (_quickSel > 0) _quickSel--; return true;
      case KeyCode::Down: if (_quickSel + 1 < n) _quickSel++; return true;
      case KeyCode::Enter: insertQuick(app, _quickSel); return true;
      case KeyCode::Esc: _quickOpen = false; return true;
      case KeyCode::Char:
        if (e.ch >= '1' && e.ch <= '9' && e.ch - '1' < n) {
          insertQuick(app, e.ch - '1');
          return true;
        }
        _quickOpen = false;                      // typing closes it and goes into the draft
        break;
      default: return true;
    }
  }
  if (e.code == KeyCode::Tab) {                  // shorten the draft (MESSAGING-19)
    const int saved = Abbreviator::shorten(_draft);
    char t[48];
    if (saved > 0) snprintf(t, sizeof(t), tr("%d characters saved", "%d caractères gagnés"), saved);
    app.notify(saved > 0 ? t : tr("Nothing to shorten", "Rien à raccourcir"), "", 1500);
    draftChanged(app);
    return true;
  }
  switch (e.code) {
    case KeyCode::Enter: {
      if (_selecting) {
        if (_detail && _n > 0) {
          _detail->show(_key, _title, _msgs[_n - 1], _scroll);
          app.push(_detail);
        }
        return true;
      }
      // trim trailing spaces
      size_t n = strlen(_draft);
      while (n && _draft[n - 1] == ' ') _draft[--n] = 0;
      if (!n) return true;
      if (_draft[0] == '/') {                    // a command (MESSAGING-15, MESSAGING-23)
        if (runCommand(app)) return true;
      }
      if (!strncmp(_draft, "//", 2)) memmove(_draft, _draft + 1, strlen(_draft));   // "//text" sends "/text"
      if (app.services().mesh->sendText(_key, _draft)) {
        _draft[0] = 0;
        _scroll = 0;
      } else {
        app.notify(tr("Cannot send", "Envoi impossible"), tr("Radio busy or unknown contact", "Radio occupée ou contact inconnu"), 2500);
      }
      reload(app);
      return true;
    }
    case KeyCode::Backspace:
      _selecting = false;
      utf8PopBack(_draft);
      draftChanged(app);
      return true;
    case KeyCode::Up:
      if (!_selecting) {
        _selecting = _n > 0;
        if (_selecting && _newestHidden) step(app, +1);   // the newest bubble, not a hidden reaction
      } else {
        step(app, +1);
      }
      return true;
    case KeyCode::Down:
      if (_scroll > 0) step(app, -1);
      else _selecting = false;
      return true;
    case KeyCode::Char: {
      if (_selecting && e.ch >= '1' && e.ch < '1' + Reactions::KINDS && !(e.mods & MOD_ALT)) {   // MESSAGING-16
        react(app, e.ch - '1');
        return true;
      }
      _selecting = false;
      size_t cap = _maxLen + 1;
      if (e.mods & MOD_ALT) composeAccent(_draft, cap, e.ch);
      else if (e.text) utf8Append(_draft, cap, e.text);
      else if (e.ch >= 0x20 && e.ch < 0x7F) {
        char s[2] = {e.ch, 0};
        utf8Append(_draft, cap, s);
      }
      draftChanged(app);
      return true;
    }
    default:
      return false;   // Esc: back
  }
}

TemplateContext ChatScreen::templateContext(App& app) {
  TemplateContext c;
  const DeviceStatus st = app.services().sys->status();
  c.hasPos = st.hasPosition;
  c.lat = st.lat;
  c.lon = st.lon;
  PositionBlur::apply(app.services().settings->get(), c.lat, c.lon);   // {pos} is sent: SECURITY-8
  c.batteryPercent = st.batteryPercent;
  c.unixTime = st.unixTime;
  c.utcOffsetMinutes = utcOffset(app);
  c.name = _selfName;
  ContactView v;
  if (_key.kind == ConvKey::DIRECT && app.services().mesh->findContact(_key, v) && v.hasPos) {
    c.otherHasPos = true;
    c.otherLat = v.latE6 / 1e6;
    c.otherLon = v.lonE6 / 1e6;
  }
  return c;
}

bool ChatScreen::insertQuick(App& app, int index) {
  QuickReplies& q = app.services().mesh->quickReplies();
  _quickOpen = false;
  if (index < 0 || index >= q.count()) return false;
  char text[MSG_TEXT_MAX + 1];
  QuickReplies::expand(q.at(index), templateContext(app), text, sizeof(text));
  utf8Copy(_draft, (size_t)_maxLen + 1, text);         // in the draft (cut to fit): read, edit, then Enter
  _selecting = false;
  draftChanged(app);
  return true;
}

bool ChatScreen::react(App& app, int kind) {
  if (!_n) return false;
  const StoredMsg& m = _msgs[_n - 1];
  // On a channel the reaction names whose message it answers; in a direct conversation there is only one other person
  char target[32] = "";
  if (_key.kind == ConvKey::CHANNEL) utf8Copy(target, sizeof(target), m.outgoing ? _selfName : (m.sender[0] ? m.sender : _title));
  char text[48];
  Reactions::format(kind, target, text, sizeof(text));
  if (!app.services().mesh->sendText(_key, text)) {
    app.notify(tr("Cannot send", "Envoi impossible"), tr("Radio busy or unknown contact", "Radio occupée ou contact inconnu"), 2500);
    return false;
  }
  app.notify(tr("Reaction sent", "Réaction envoyée"), text, 1200);
  reload(app);                                  // the chip appears; the selection stays on the same message
  return true;
}

namespace {
uint32_t g_rng = 0x9E3779B9u;
uint32_t commandRandom(uint32_t n, void*) {
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 17;
  g_rng ^= g_rng << 5;
  return n ? g_rng % n : 0;
}
}  // namespace

bool ChatScreen::runCommand(App& app) {
  MeshService& mesh = *app.services().mesh;
  const ChatCommand c = ChatCommands::parse(_draft);
  if (c.kind == ChatCommand::NONE) return false;
  g_rng ^= app.now() * 2654435761u ^ app.services().sys->status().unixTime;
  char out[MSG_TEXT_MAX + 1];
  char t[64];
  bool sent = false, clear = true;
  switch (c.kind) {
    case ChatCommand::ME:
    case ChatCommand::ROLL:
    case ChatCommand::FLIP:
    case ChatCommand::POLL:
      ChatCommands::format(c, out, sizeof(out), commandRandom, nullptr);
      sent = mesh.sendText(_key, out);
      if (!sent) {
        app.notify(tr("Cannot send", "Envoi impossible"), tr("Radio busy or unknown contact", "Radio occupée ou contact inconnu"), 2500);
        clear = false;
      }
      break;
    case ChatCommand::JOIN:
      if (mesh.joinChannel(c.arg)) app.notify(c.arg, tr("Channel joined: see Messages", "Canal rejoint : voir Messages"), 2500);
      else app.notify(tr("Cannot join", "Impossible de rejoindre"), c.arg, 2500);
      break;
    case ChatCommand::LEAVE:
      if (_key.kind != ConvKey::CHANNEL) {
        app.notify(tr("Not a channel", "Pas un canal"), tr("/leave works in a channel", "/leave marche dans un canal"), 2000);
        clear = false;
        break;
      }
      _draft[0] = 0;
      mesh.leaveChannel(_key);
      app.pop();
      return true;
    case ChatCommand::MSG: {
      ConvKey to;
      ContactView v;
      for (int i = 0; i < mesh.contactCount(); i++) {
        if (mesh.contactAt(i, v) && MentionText::sameName(v.name, c.arg)) { to = v.key; break; }
      }
      if (!to.valid()) {
        snprintf(t, sizeof(t), tr("No contact '%s'", "Pas de contact « %s »"), c.arg);
        app.notify(t, "", 2500);
        clear = false;
      } else if (mesh.sendText(to, c.text)) {
        snprintf(t, sizeof(t), tr("Sent to %s", "Envoyé à %s"), v.name);
        app.notify(t, c.text, 2000);
      } else {
        app.notify(tr("Cannot send", "Envoi impossible"), v.name, 2500);
        clear = false;
      }
      break;
    }
    case ChatCommand::WHO: {
      // The senders of the messages loaded here, newest first, once each
      char names[96] = "";
      size_t o = 0;
      for (int i = _n - 1; i >= 0 && o + 2 < sizeof(names); i--) {
        const char* who = _msgs[i].outgoing ? nullptr : (_msgs[i].sender[0] ? _msgs[i].sender : _title);
        if (!who || strstr(names, who)) continue;
        o += (size_t)snprintf(names + o, sizeof(names) - o, "%s%s", o ? ", " : "", who);
      }
      app.notify(tr("Recent senders", "Derniers à écrire"), names[0] ? names : tr("nobody yet", "personne encore"), 4000);
      break;
    }
    case ChatCommand::NICK: {
      UiSettings st = app.services().settings->get();
      utf8Copy(st.nodeName, sizeof(st.nodeName), c.arg);
      app.services().settings->save(st);
      app.notify(tr("Name changed", "Nom changé"), st.nodeName, 2000);
      break;
    }
    case ChatCommand::EXPIRE: {
      ConversationTimers& timers = mesh.timers();
      char d[12];
      if (!c.hasNumber) {                        // "/expire": what is set
        const uint32_t cur = timers.get(_key);
        ConversationTimers::format(cur, d, sizeof(d));
        if (cur) snprintf(t, sizeof(t), tr("Messages vanish after %s", "Messages effacés après %s"), d);
        app.notify(cur ? t : tr("Messages are kept", "Messages conservés"),
                   cur ? tr("/expire off to keep them", "/expire off pour les garder") : "/expire 30m | 1h | 24h | 7d", 3000);
        break;
      }
      if (!timers.set(_key, c.number)) {
        snprintf(t, sizeof(t), tr("At most %d conversations", "Au plus %d conversations"), ConversationTimers::MAX);
        app.notify(tr("Cannot set the timer", "Minuteur impossible"), t, 3000);
        clear = false;
        break;
      }
      ConversationTimers::format(c.number, d, sizeof(d));
      if (c.number) snprintf(t, sizeof(t), tr("Messages vanish after %s", "Messages effacés après %s"), d);
      app.notify(c.number ? t : tr("Timer off: messages are kept", "Minuteur coupé : messages conservés"),
                 c.number ? tr("On this device only", "Sur cet appareil seulement") : "", 3000);
      break;
    }
    case ChatCommand::MEET: {
      const DeviceStatus st = app.services().sys->status();
      if (!st.hasPosition) {
        app.notify(tr("No position", "Pas de position"), tr("Wait for a GPS fix (outdoors)", "Attendre le fix GPS (en extérieur)"), 2500);
        clear = false;
        break;
      }
      char meet[MSG_TEXT_MAX + 1];
      double lat = st.lat, lon = st.lon;
      PositionBlur::apply(app.services().settings->get(), lat, lon);   // SECURITY-8
      ChatCommands::formatMeet(lat, lon, c.text, meet, sizeof(meet));
      utf8Copy(out, (size_t)_maxLen + 1, meet);   // the note is cut to fit, never a character
      sent = mesh.sendText(_key, out);
      if (!sent) {
        app.notify(tr("Cannot send", "Envoi impossible"), tr("Radio busy or unknown contact", "Radio occupée ou contact inconnu"), 2500);
        clear = false;
      }
      break;
    }
    case ChatCommand::QUICK:
      _draft[0] = 0;
      _picker.close();
      if (c.number) {
        if (!insertQuick(app, (int)c.number - 1)) {
          snprintf(t, sizeof(t), tr("No quick reply %u", "Pas de réponse rapide %u"), (unsigned)c.number);
          app.notify(t, tr("/q lists them", "/q les liste"), 2500);
        }
      } else {
        _quickOpen = true;
        _quickSel = _quickTop = 0;
      }
      reload(app);
      return true;
    case ChatCommand::QUICK_ADD: {
      QuickReplies& q = mesh.quickReplies();
      if (q.add(c.text)) {
        snprintf(t, sizeof(t), tr("Quick reply %d added", "Réponse rapide %d ajoutée"), q.count());
        app.notify(t, c.text, 2500);
      } else {
        snprintf(t, sizeof(t), tr("At most %d of your own", "Au plus %d personnelles"), QuickReplies::MAX_USER);
        app.notify(tr("Cannot add it", "Ajout impossible"), t, 2500);
        clear = false;
      }
      break;
    }
    case ChatCommand::QUICK_DEL: {
      QuickReplies& q = mesh.quickReplies();
      const int i = (int)c.number - 1;
      if (i >= 0 && i < q.count() && q.isUser(i) && q.removeUser(i - QuickReplies::builtinCount())) {
        snprintf(t, sizeof(t), tr("Quick reply %d removed", "Réponse rapide %d supprimée"), i + 1);
        app.notify(t, "", 2000);
      } else {
        snprintf(t, sizeof(t), tr("Yours are %d to %d", "Les tiennes : %d à %d"), QuickReplies::builtinCount() + 1, q.count());
        app.notify(tr("Only your own can go", "Seules les tiennes s'effacent"), q.userCount() ? t : tr("You have none", "Tu n'en as pas"), 2500);
        clear = false;
      }
      break;
    }
    case ChatCommand::GEO: {
      const DeviceStatus st = app.services().sys->status();
      if (!st.hasPosition) {
        app.notify(tr("No position", "Pas de position"), tr("Wait for a GPS fix (outdoors)", "Attendre le fix GPS (en extérieur)"), 2500);
        clear = false;
        break;
      }
      char name[16] = "#";
      geohash::encode(st.lat, st.lon, (int)c.number, name + 1);
      if (mesh.joinChannel(name)) {
        snprintf(t, sizeof(t), tr("Area channel %s", "Canal de zone %s"), name);
        char sub[64];
        snprintf(sub, sizeof(sub), tr("Open to anyone %s around", "Ouvert à tous, %s autour"), geohash::areaLabel((int)c.number));
        app.notify(t, sub, 3500);
      } else {
        app.notify(tr("Cannot join", "Impossible de rejoindre"), name, 2500);
      }
      break;
    }
    case ChatCommand::HELP:
      app.notify("/me /join /leave /msg /who /nick /q /geo", "/roll /flip /poll /expire 24h /meet", 6000);
      break;
    case ChatCommand::UNKNOWN:
      snprintf(t, sizeof(t), tr("Unknown command %s", "Commande inconnue %s"), c.arg);
      app.notify(t, tr("/help lists them, // sends a /", "/help les liste, // envoie un /"), 3000);
      clear = false;
      break;
    case ChatCommand::BAD:
      app.notify(tr("How to use it:", "Utilisation :"), c.error, 3000);
      clear = false;
      break;
    default:
      return false;
  }
  if (clear) {
    _draft[0] = 0;
    _picker.close();
  }
  if (sent) _scroll = 0;
  reload(app);
  return true;
}

bool ChatScreen::tick(App& app) {
  if (app.now() - _lastBlink >= 500) {
    _lastBlink = app.now();
    _cursorOn = !_cursorOn;
    return true;
  }
  return false;
}

bool ChatScreen::onEvent(App& app, const MeshEvent& ev) {
  if (ev.key != _key) return false;
  if (ev.type == MeshEvent::MESSAGE || ev.type == MeshEvent::MENTION) {
    if (_selecting || _scroll > 0) _scroll++;   // the same message stays on screen, one more is now newer
    reload(app);
    // discreet: the message is on screen; a mention of me sounds like a direct message
    app.chime(ev, ev.type == MeshEvent::MENTION ? SOUND_DIRECT_MSG : SOUND_CHANNEL_MSG);
    return true;
  }
  if (ev.type == MeshEvent::ECHO || ev.type == MeshEvent::EXPIRED) {   // an echo count changed, or a timer erased: quietly
    reload(app);
    return true;
  }
  if (ev.type == MeshEvent::DELIVERED || ev.type == MeshEvent::FAILED || ev.type == MeshEvent::WAITING) {
    reload(app);
    if (ev.type != MeshEvent::DELIVERED) app.chime(ev, SOUND_FAIL);
    return true;
  }
  return false;
}

static constexpr int COMPOSE_H = 16;
static constexpr int BUBBLE_TEXT_W = 176;
static constexpr int META_H = 10;

void ChatScreen::layout(lgfx::LovyanGFX& g) {
  for (int i = 0; i < _n; i++) {
    const StoredMsg& m = _msgs[i];
    Layout& l = _lay[i];
    // "@[name]" shows as "@name" on a highlight; "@me" stands out. "/me" actions read "* Name waves".
    char prefix[40] = "";
    const char* src = m.text;
    _action[i] = ChatCommands::isAction(m.text);
    if (_action[i]) {
      const char* who = m.outgoing ? _selfName : (m.sender[0] ? m.sender : _title);
      snprintf(prefix, sizeof(prefix), "* %s ", who);
      src = m.text + 2;
    } else if (ChatCommands::isMeet(m.text)) {   // MAP-14: Enter on it gives the distance and the walk
      _action[i] = true;
      snprintf(prefix, sizeof(prefix), "%s ", tr("Meeting point:", "Point de RDV :"));
      src = m.text + strlen(ChatCommands::MEET_TAG);
    }
    char shown[MSG_TEXT_MAX + 1];
    _nSpans[i] = (uint8_t)MentionText::toDisplay(src, shown, sizeof(shown), _spans[i], MAX_SPANS);
    snprintf(_disp[i], sizeof(_disp[i]), "%s%s", prefix, shown);
    const uint16_t shift = (uint16_t)strlen(prefix);
    for (int k = 0; k < _nSpans[i]; k++) {
      _spans[i][k].start += shift;
      _spans[i][k].nameStart += shift;
    }
    g.setFont(&fontText);
    l.lines = wrapText(g, _disp[i], BUBBLE_TEXT_W, l.line, MAX_LINES);
    if (l.lines == 0) { l.lines = 1; l.line[0] = {0, 0}; }
    int w = 0;
    char buf[MSG_WRAP_BUF];
    for (int k = 0; k < l.lines; k++) {
      memcpy(buf, _disp[i] + l.line[k].start, l.line[k].len);
      buf[l.line[k].len] = 0;
      int lw = g.textWidth(buf);
      if (lw > w) w = lw;
    }
    if (!m.outgoing && m.sender[0]) {
      g.setFont(&fontBold);
      int sw = g.textWidth(m.sender);
      if (sw > w) w = sw;
    }
    if (w < 60) w = 60;   // room for the time / status line
    const int cw = chipsWidth(g, i);
    if (cw > w) w = cw;
    l.width = w + 8;
    l.height = 3 + l.lines * LINE_H + META_H + ((!m.outgoing && m.sender[0]) ? LINE_H : 0) + (_tally[i][0] ? 11 : 0) +
               (hasChips(i) ? 13 : 0);
  }
  _layoutValid = true;
}

void ChatScreen::drawBubble(App& app, lgfx::LovyanGFX& g, const StoredMsg& m, const Layout& l, int y) {
  // Meta line first: time, then delivery status (outgoing) or reception quality (incoming).
  // Its width depends on the language and the hop count, so the bubble grows to fit it.
  char when[12], meta[48];
  formatWhen(m.ts, nowUnix(app), utcOffset(app, m.ts), when, sizeof(when));
  uint16_t statusColor = DIM;
  if (m.outgoing) {
    snprintf(meta, sizeof(meta), "%s \xC2\xB7 %s", when, deliveryStatus(m, &statusColor));
  } else if (m.hops == 0xFF) {
    snprintf(meta, sizeof(meta), "%s", when);
  } else {
    char hops[16];
    hopsLabel(m.hops, hops, sizeof(hops));
    snprintf(meta, sizeof(meta), "%s \xC2\xB7 %s \xC2\xB7 %.1f dB", when, hops, m.snrX4 / 4.0f);
  }
  g.setFont(&fontSmall);
  int width = l.width;
  int metaW = g.textWidth(meta) + 8;
  if (metaW > width) width = metaW;
  if (width > SCREEN_W - 9) width = SCREEN_W - 9;

  const int x = m.outgoing ? SCREEN_W - 6 - width : 3;
  g.fillRoundRect(x, y, width, l.height, 4, m.outgoing ? BUBBLE_OUT : BUBBLE_IN);
  int ty = y + 2;
  if (!m.outgoing && m.sender[0]) {
    g.setFont(&fontBold);
    g.setTextColor(ACCENT);
    g.drawString(m.sender, x + 4, ty);
    ty += LINE_H;
  }
  const int msg = (int)(&m - _msgs);
  if (msg >= 0 && msg < _n && _meSpans[msg]) g.drawRoundRect(x, y, width, l.height, 4, MENTION_ME_BG);   // for me
  g.setFont(&fontText);
  for (int k = 0; k < l.lines; k++) {
    if (msg >= 0 && msg < _n) drawLine(g, msg, l.line[k], x + 4, ty);
    ty += LINE_H;
  }
  if (msg >= 0 && msg < _n && hasChips(msg)) {    // its reactions
    drawChips(g, msg, x + 4, ty + 1);
    ty += 13;
  }
  if (msg >= 0 && msg < _n && _tally[msg][0]) {   // a poll's count
    g.setFont(&fontSmall);
    g.setTextColor(COLOR_OK);
    g.drawString(_tally[msg], x + 4, ty);
    ty += 11;
  }

  g.setFont(&fontSmall);
  g.setTextColor(statusColor);
  g.setTextDatum(lgfx::top_right);
  g.drawString(meta, x + width - 4, ty);
  g.setTextDatum(lgfx::top_left);
}

void ChatScreen::drawLine(lgfx::LovyanGFX& g, int msg, const TextLine& line, int x, int y) {
  // The line in pieces: plain text, and mentions on their highlight (a mention may continue on the next line)
  const char* text = _disp[msg];
  const int end = line.start + line.len;
  int pos = line.start;
  char buf[MSG_WRAP_BUF];
  while (pos < end) {
    int next = end, span = -1;
    for (int k = 0; k < _nSpans[msg]; k++) {
      const MentionSpan& sp = _spans[msg][k];
      const int a = sp.start, b = sp.start + sp.len;
      if (pos >= a && pos < b) { span = k; next = b < end ? b : end; break; }
      if (a > pos && a < next) next = a;
    }
    const int n = next - pos;
    memcpy(buf, text + pos, (size_t)n);
    buf[n] = 0;
    const int w = g.textWidth(buf);
    if (span >= 0) {
      const bool me = (_meSpans[msg] >> span) & 1;
      g.fillRoundRect(x - 1, y, w + 2, LINE_H - 1, 2, me ? MENTION_ME_BG : MENTION_BG);
      g.setTextColor(me ? BG : ACCENT);
    } else {
      g.setTextColor(_action[msg] ? ACCENT : FG);   // an action ("/me") reads in the accent colour
    }
    g.drawString(buf, x, y);
    x += w;
    pos = next;
  }
}

bool ChatScreen::hasChips(int msg) const {
  for (int k = 0; k < Reactions::KINDS; k++) {
    if (_react[msg][k]) return true;
  }
  return false;
}

namespace {
void chipLabel(int kind, int count, char* out, size_t n) {
  if (count > 1) snprintf(out, n, "%s %d", Reactions::TEXT[kind], count);
  else snprintf(out, n, "%s", Reactions::TEXT[kind]);
}
}  // namespace

int ChatScreen::chipsWidth(lgfx::LovyanGFX& g, int msg) {
  if (!hasChips(msg)) return 0;
  g.setFont(&fontSmall);
  int w = 0;
  for (int k = 0; k < Reactions::KINDS; k++) {
    if (!_react[msg][k]) continue;
    char b[12];
    chipLabel(k, _react[msg][k], b, sizeof(b));
    w += g.textWidth(b) + 8;
  }
  return w;
}

void ChatScreen::drawChips(lgfx::LovyanGFX& g, int msg, int x, int y) {
  g.setFont(&fontSmall);
  for (int k = 0; k < Reactions::KINDS; k++) {
    if (!_react[msg][k]) continue;
    char b[12];
    chipLabel(k, _react[msg][k], b, sizeof(b));
    const int w = g.textWidth(b) + 6;
    g.fillRoundRect(x, y, w, 11, 4, MENTION_BG);
    g.setTextColor(ACCENT);
    g.drawString(b, x + 3, y + 1);
    x += w + 2;
  }
}

void ChatScreen::drawQuick(App& app, lgfx::LovyanGFX& g) {
  // Above the compose line: the quick replies, filled in as they would be inserted
  QuickReplies& q = app.services().mesh->quickReplies();
  static constexpr int ROWS = 5;
  const int n = q.count();
  if (_quickSel < _quickTop) _quickTop = _quickSel;
  if (_quickSel >= _quickTop + ROWS) _quickTop = _quickSel - ROWS + 1;
  const int rows = n < ROWS ? n : ROWS;
  const int h = rows * LINE_H + 4, w = SCREEN_W - 6;
  const int y = CONTENT_Y + CONTENT_H - COMPOSE_H - h - 1;
  g.fillRoundRect(3, y, w, h, 3, BAR_BG);
  g.drawRoundRect(3, y, w, h, 3, ACCENT);
  const TemplateContext ctx = templateContext(app);
  for (int r = 0; r < rows; r++) {
    const int i = _quickTop + r;
    const int ry = y + 2 + r * LINE_H;
    const bool sel = i == _quickSel;
    if (sel) g.fillRect(5, ry, w - 4, LINE_H, SELECT_BG);
    char num[4], text[MSG_TEXT_MAX + 1], shown[64];
    snprintf(num, sizeof(num), "%d", i + 1);
    QuickReplies::expand(q.at(i), ctx, text, sizeof(text));
    g.setFont(&fontSmall);
    g.setTextColor(q.isUser(i) ? COLOR_OK : ACCENT);   // the user's own in another colour
    g.drawString(num, 8, ry + 2);
    g.setFont(&fontText);
    fitText(g, text, w - 26, shown, sizeof(shown));
    g.setTextColor(FG);
    g.drawString(shown, 22, ry);
  }
}

void ChatScreen::drawPicker(lgfx::LovyanGFX& g) {
  // Above the compose line: the names that match what follows the "@"
  const int rows = _picker.count() ? _picker.count() : 1;
  const int h = rows * LINE_H + 4, w = 150;
  const int y = CONTENT_Y + CONTENT_H - COMPOSE_H - h - 1;
  g.fillRoundRect(3, y, w, h, 3, BAR_BG);
  g.drawRoundRect(3, y, w, h, 3, ACCENT);
  g.setFont(&fontText);
  if (!_picker.count()) {
    g.setTextColor(DIM);
    g.drawString(tr("no contact matches", "aucun contact"), 8, y + 2);
    return;
  }
  for (int i = 0; i < _picker.count(); i++) {
    const int ry = y + 2 + i * LINE_H;
    const bool sel = i == _picker.selected();
    if (sel) g.fillRect(5, ry, w - 4, LINE_H, SELECT_BG);
    char shown[40];
    fitText(g, _picker.suggestion(i), w - 22, shown, sizeof(shown));
    g.setTextColor(sel ? FG : ACCENT);
    g.drawString("@", 8, ry);
    g.setTextColor(FG);
    g.drawString(shown, 16, ry);
  }
}

void ChatScreen::drawCompose(App& app, lgfx::LovyanGFX& g) {
  const int y = CONTENT_Y + CONTENT_H - COMPOSE_H;
  g.fillRect(0, y, SCREEN_W, COMPOSE_H, BG);
  g.drawRoundRect(1, y + 1, SCREEN_W - 2, COMPOSE_H - 1, 3, ACCENT);
  g.setFont(&fontText);
  size_t len = strlen(_draft);
  int counterW = 0;
  char counter[40];
  if (len) {
    counter[0] = 0;
    if (_draft[0] != '/') {
      // What it will cost on air (MESSAGING-18): the time, and its share of the hourly limit where there is one
      const RadioParams rp = RadioConfig::of(app.services().settings->get());
      const int bytes = _key.kind == ConvKey::CHANNEL ? LoraAirtime::channelPacketBytes((int)strlen(_selfName), (int)len, false)
                                                      : LoraAirtime::directPacketBytes((int)len);
      const float s = LoraAirtime::micros(bytes, rp) / 1e6f;
      const float limit = AirtimeMeter::limitPercent(rp.freqMHz);
      if (limit > 0) snprintf(counter, sizeof(counter), "%.1fs %.2f%%", s, s * 100.0f / (36.0f * limit));
      else snprintf(counter, sizeof(counter), "%.1fs", s);
    }
    // The limit is in UTF-8 bytes, not characters (Cyrillic takes two bytes a letter): say what is left.
    const size_t used = strlen(counter);
    const unsigned left = len < (size_t)_maxLen ? (unsigned)(_maxLen - (int)len) : 0;
    const char* fmt = used ? tr(" %u B left", " %u o restants") : tr("%u B left", "%u o restants");
    snprintf(counter + used, sizeof(counter) - used, fmt, left);
    g.setFont(&fontSmall);
    counterW = g.textWidth(counter) + 4;
    g.setTextColor((int)len >= _maxLen ? COLOR_WARN : DIM);
    g.setTextDatum(lgfx::top_right);
    g.drawString(counter, SCREEN_W - 5, y + 4);
    g.setTextDatum(lgfx::top_left);
    g.setFont(&fontText);
  }
  if (!len) {
    g.setTextColor(DIM);
    g.drawString(tr("Write a message... (/help)", "Écrire un message... (/help)"), 6, y + 2);
    if (_cursorOn) g.fillRect(5, y + 3, 2, LINE_H - 1, FG);
    return;
  }
  const int maxW = SCREEN_W - 14 - counterW;
  const char* p = _draft;
  while (*p && g.textWidth(p) > maxW) {   // show the end of a long draft
    p++;
    while ((*p & 0xC0) == 0x80) p++;
  }
  g.setTextColor(FG);
  g.drawString(p, 6, y + 2);
  if (_cursorOn) g.fillRect(7 + g.textWidth(p), y + 3, 2, LINE_H - 1, FG);
}

void ChatScreen::draw(App& app, lgfx::LovyanGFX& g) {
  if (!_layoutValid) layout(g);
  const int top = CONTENT_Y;
  int y = CONTENT_Y + CONTENT_H - COMPOSE_H - 2;
  if (_n == 0) {
    emptyState(g, tr("No messages yet", "Pas encore de message"), tr("Type your text, then Enter", "Tape ton texte puis Entrée"));
  }
  for (int i = _n - 1; i >= 0 && y > top; i--) {
    y -= _lay[i].height;
    drawBubble(app, g, _msgs[i], _lay[i], y);
    if (_selecting && i == _n - 1) g.drawRect(0, y - 1, SCREEN_W - 4, _lay[i].height + 2, ACCENT);
    y -= 3;
  }
  // Scrollbar: position of the loaded window in the history
  uint32_t hiddenAbove = _total > (uint32_t)(_scroll + _n) ? _total - _scroll - _n : 0;
  if (_total > 1) drawScrollbar(g, hiddenAbove, _n, _total);
  if (_scroll > 0) {
    g.setFont(&fontSmall);
    g.setTextColor(COLOR_WARN);
    g.setTextDatum(lgfx::top_right);
    char b[24];
    if (i18n::french()) snprintf(b, sizeof(b), "%d plus récent%s", _scroll, _scroll > 1 ? "s" : "");
    else snprintf(b, sizeof(b), "%d newer", _scroll);
    g.drawString(b, SCREEN_W - 6, CONTENT_Y + CONTENT_H - COMPOSE_H - 11);
    g.setTextDatum(lgfx::top_left);
  }
  drawCompose(app, g);
  if (_picker.open()) drawPicker(g);
  if (_quickOpen) drawQuick(app, g);
}

// =============================================================== ContactsScreen

const char* ContactsScreen::help() const {
  if (_searching || (_pick && _query[0])) {
    return tr("type a name  ;.:select  Enter  `:stop", "tape un nom  ;.:choisir  Entrée  `:fin");
  }
  return _pick ? tr("type a name  ;.:select  Enter:write", "tape un nom  ;.:choisir  Entrée:écrire")
               : tr("M:write F:fav. D:delete A:advert S:search Q:my QR", "M:écrire F:favori D:suppr. A:annonce S:chercher Q:mon QR");
}

void ContactsScreen::onEnter(App&) {
  _list = ListState();
  _selKey = ConvKey();
  _searching = false;
  _query[0] = 0;
}

void ContactsScreen::filter(MeshService& mesh) {
  const int n = mesh.contactCount();
  if (!_query[0]) { _shown = n; return; }
  _shown = 0;
  ContactView c;
  for (int i = 0; i < n && _shown < MAX_SHOWN && i < 256; i++) {
    if (mesh.contactAt(i, c) && textmatch::contains(c.name, _query)) _match[_shown++] = (uint8_t)i;
  }
}

bool ContactsScreen::shownAt(MeshService& mesh, int i, ContactView& out) {
  if (i < 0 || i >= _shown) return false;
  return mesh.contactAt(_query[0] ? _match[i] : i, out);
}

void ContactsScreen::syncSelection(MeshService& mesh) {
  filter(mesh);
  if (_selKey.valid()) {
    ContactView c;
    for (int i = 0; i < _shown; i++) {
      if (shownAt(mesh, i, c) && c.key == _selKey) { _list.sel = i; break; }
    }
  }
  _list.clamp(_shown, LIST_VISIBLE_ROWS);
}

void ContactsScreen::remember(MeshService& mesh) {
  ContactView c;
  _selKey = shownAt(mesh, _list.sel, c) ? c.key : ConvKey();
}

bool ContactsScreen::onKey(App& app, const KeyEvent& raw) {
  // While searching the screen takes text, but ; . , / ` keep moving and going back: names hardly hold them
  const KeyEvent e = wantsText() && raw.code == KeyCode::Char && strchr(";.,/`", raw.ch) && !(raw.mods & MOD_FN)
                         ? toNavigation(raw) : raw;
  MeshService& mesh = *app.services().mesh;
  syncSelection(mesh);
  int n = shown();
  ContactView c;
  bool has = n > 0 && shownAt(mesh, _list.sel, c);

  // Searching: letters go to the search, Backspace removes one, Esc (Fn+`) stops and shows everyone again
  if (wantsText()) {
    if (e.code == KeyCode::Esc) {
      if (_query[0] || _searching) {
        _query[0] = 0;
        _searching = false;
        _list = ListState();
        return true;
      }
      _pick = false;
      return false;
    }
    if (e.code == KeyCode::Backspace) {
      if (_query[0]) textmatch::dropLastChar(_query);
      else _searching = false;
      _list = ListState();
      return true;
    }
    if (e.code == KeyCode::Char && !(e.mods & (MOD_CTRL | MOD_ALT))) {
      const char* add = e.text;
      char one[2] = {e.ch, 0};
      if (!add && e.ch >= ' ') add = one;
      if (!add || !utf8Append(_query, sizeof(_query), add)) return true;   // full: keep the query, consume the key
      _list = ListState();
      _selKey = ConvKey();
      return true;
    }
  } else if (e.is('s')) {
    _searching = true;
    _query[0] = 0;
    return true;
  }

  if (e.code == KeyCode::Esc) { _pick = false; return false; }
  if (!_pick && e.is('q')) {   // my contact as a QR code for the phone app (MESSAGING-1)
    uint8_t key[32];
    if (mesh.selfPublicKey(key) && shareScreen().showContact(mesh.selfName(), key, CONTACT_CHAT, true)) {
      app.push(&shareScreen());
    } else {
      app.notify(tr("Share", "Partager"), tr("Not available", "Indisponible"), 2000);
    }
    return true;
  }
  if (e.code == KeyCode::Up) { _list.move(-1, n, LIST_VISIBLE_ROWS); remember(mesh); return true; }
  if (e.code == KeyCode::Down) { _list.move(1, n, LIST_VISIBLE_ROWS); remember(mesh); return true; }
  if (e.code == KeyCode::Enter && has) {
    if (_pick) {
      _pick = false;
      _chat.open(app, c.key, c.name);
      app.pop();            // replace the picker by the chat
      app.push(&_chat);
    } else {
      _detail.show(c.key);
      app.push(&_detail);
    }
    return true;
  }
  if (e.is('a')) {
    bool ok = mesh.sendAdvert(true, app.services().settings->get().shareLocation);
    app.notify(ok ? tr("Advert sent", "Annonce envoyée") : tr("Cannot advertise", "Annonce impossible"),
               ok ? tr("Other nodes will see you", "Les autres appareils vont te voir") : tr("Radio unavailable", "Radio indisponible"),
               2000);
    return true;
  }
  if (!has) return false;
  if (e.is('m')) {
    _chat.open(app, c.key, c.name);
    app.push(&_chat);
    return true;
  }
  if (e.is('f')) {
    _selKey = c.key;   // keep the cursor on this contact when it moves in the list
    mesh.setFavourite(c.key, !c.favourite);
    app.notify(c.name, c.favourite ? tr("Removed from favourites", "Retiré des favoris") : tr("Added to favourites", "Ajouté aux favoris"), 1500);
    return true;
  }
  if (e.is('d')) {
    if (_confirm.check(app, _list.sel, tr("Delete this contact?", "Supprimer ce contact ?"))) {
      _selKey = ConvKey();
      mesh.removeContact(c.key);
      app.notify(c.name, tr("Contact deleted", "Contact supprimé"), 1500);
      filter(mesh);
      _list.clamp(shown(), LIST_VISIBLE_ROWS);
    }
    return true;
  }
  return false;
}

bool ContactsScreen::onEvent(App&, const MeshEvent&) {
  return false;   // list refreshes on redraw; let the banner show new messages
}

void ContactsScreen::draw(App& app, lgfx::LovyanGFX& g) {
  MeshService& mesh = *app.services().mesh;
  const int all = mesh.contactCount();
  const int max = mesh.contactCapacity();
  syncSelection(mesh);
  const int n = shown();
  if (_searching || _query[0]) {
    char q[sizeof(_query) + 4];
    snprintf(q, sizeof(q), "%s_", _query);   // the cursor
    snprintf(_title, sizeof(_title), tr("Search: %s (%d)", "Cherche : %s (%d)"), q, n);
  } else if (!_pick && ContactCapacity::near(all, max)) snprintf(_title, sizeof(_title), "Contacts %d/%d", all, max);   // VALIDATION-11
  else snprintf(_title, sizeof(_title), _pick ? tr("Write to... (%d)", "Écrire à... (%d)") : "Contacts (%d)", all);
  if (all == 0) {
    emptyState(g, tr("No contacts yet", "Aucun contact pour l'instant"), tr("A: advertise on the network", "A : s'annoncer sur le réseau"));
    return;
  }
  if (n == 0) {
    emptyState(g, tr("Nobody by that name", "Personne de ce nom"), tr("Backspace: change the search", "Retour arrière : modifier"));
    return;
  }
  DeviceStatus st = app.services().sys->status();
  uint32_t now = st.unixTime;
  for (int i = 0; i < LIST_VISIBLE_ROWS && _list.top + i < n; i++) {
    int k = _list.top + i;
    ContactView c;
    if (!shownAt(mesh, k, c)) break;
    int y = CONTENT_Y + 1 + i * LINE_H;
    char right[32], hops[16], ago[12], name[48];
    if (c.hasPos && st.hasPosition) {
      double d = geo::distanceM(st.lat, st.lon, c.latE6 / 1e6, c.lonE6 / 1e6);
      if (d < 1000) snprintf(hops, sizeof(hops), "%.0f m", d);
      else snprintf(hops, sizeof(hops), "%.1f km", d / 1000);
    } else {
      hopsLabel(c.hops, hops, sizeof(hops));
    }
    if (c.lastHeard && clockValid(now) && now >= c.lastHeard) {
      formatAgo(now - c.lastHeard, ago, sizeof(ago));
      snprintf(right, sizeof(right), "%s  %s", hops, ago);
    } else {
      snprintf(right, sizeof(right), "%s", hops);
    }
    snprintf(name, sizeof(name), "%s%s%s", c.favourite ? "* " : "", typePrefix(c.type), c.name);
    drawListRow(g, y, name, right, k == _list.sel, DIM, c.type != CONTACT_CHAT);
  }
  drawScrollbar(g, _list.top, LIST_VISIBLE_ROWS, n);
}

// =============================================================== MessageDetailScreen

void MessageDetailScreen::show(const ConvKey& conv, const char* convName, const StoredMsg& m, int position) {
  _position = position;
  _conv = conv;
  utf8Copy(_convName, sizeof(_convName), convName);
  _m = m;
}

MessageDetailScreen::Link MessageDetailScreen::findProfile(App& app, ContactView& out, int* matches) {
  MeshService& mesh = *app.services().mesh;
  *matches = 0;
  if (_conv.kind == ConvKey::DIRECT) {
    if (!mesh.findContact(_conv, out)) return Link::None;
    *matches = 1;
    return Link::ByKey;
  }
  if (_m.outgoing) return Link::Self;
  if (!_m.sender[0]) return Link::None;
  // StoredMsg::sender is cut to its size: compare with contact names cut the same way
  char cut[sizeof(_m.sender)];
  ContactView c;
  for (int i = 0; i < mesh.contactCount(); i++) {
    if (!mesh.contactAt(i, c)) continue;
    utf8Copy(cut, sizeof(cut), c.name);
    if (strcmp(cut, _m.sender) == 0) {
      if (!*matches) out = c;
      (*matches)++;
    }
  }
  return *matches ? Link::ByName : Link::None;
}

int MessageDetailScreen::fillRows(App& app, const char** labels, char (*v)[48]) {
  int n = 0;
  const auto row = [&](const char* label) -> char* {
    labels[n] = label;
    return v[n++];
  };
  bool channel = _conv.kind == ConvKey::CHANNEL;
  if (_m.outgoing) {
    snprintf(row(tr("To", "À")), 48, "%s", _convName);
  } else {
    snprintf(row(tr("From", "De")), 48, "%s", _m.sender[0] ? _m.sender : _convName);
    if (channel) snprintf(row(tr("Channel", "Canal")), 48, "%s", _convName);
  }
  char clock[12], day[12];
  formatClock(_m.ts, utcOffset(app, _m.ts), clock, sizeof(clock));
  formatWhen(_m.ts, _m.ts + 2 * 86400, utcOffset(app, _m.ts), day, sizeof(day));
  snprintf(row(tr("Time", "Heure")), 48, "%s %s", clockValid(_m.ts) ? day : "", clock);
  if (_m.outgoing) {
    uint16_t color = DIM;
    snprintf(row(tr("Status", "État")), 48, "%s", deliveryStatus(_m, &color));
    if (!channel) {
      snprintf(row(tr("Attempts", "Essais")), 48, "%u", _m.attempt);
    }
  } else {
    if (_m.hops == 0xFF) snprintf(row(tr("Hops", "Sauts")), 48, "%s", tr("unknown", "inconnu"));
    else hopsLabel((int8_t)_m.hops, row(tr("Hops", "Sauts")), 48);
    if (_m.rssi) snprintf(row("Signal"), 48, "%.1f dB  %d dBm", _m.snrX4 / 4.0f, _m.rssi);
    else snprintf(row("Signal"), 48, "%.1f dB", _m.snrX4 / 4.0f);
  }
  if (_m.route.known()) {
    char* out = row(_m.route.kind == PATH_PLANNED ? tr("Route, planned", "Route prévue") : "Route");
    if (_m.route.view().hops()) _m.route.view().format(out, 48);
    else snprintf(out, 48, "direct");
  } else if (!channel || !_m.outgoing) {
    snprintf(row("Route"), 48, "%s", _m.state == MSG_SENT_FLOOD ? "flood" : tr("unknown", "inconnue"));
  }
  ContactView c;
  int matches = 0;
  Link link = findProfile(app, c, &matches);
  if (link != Link::Self) {
    char* out = row(tr("Profile", "Profil"));
    if (link == Link::None) snprintf(out, 48, "%s", tr("not in contacts", "pas dans les contacts"));
    else if (link == Link::ByKey) snprintf(out, 48, "%s >", c.name);
    else if (matches == 1) snprintf(out, 48, "%s", tr("name match >", "même nom >"));
    else snprintf(out, 48, tr("%d same names >", "%d noms identiques >"), matches);
  }
  double lat, lon;
  if (geotext::find(_m.text, lat, lon)) {      // a position in the text (MAP-14): how far, which way, how long a walk
    const DeviceStatus st = app.services().sys->status();
    char* out = row(tr("Walk", "À pied"));
    if (!st.hasPosition) {
      snprintf(out, 48, "%s", tr("no GPS fix here", "pas de fix GPS ici"));
    } else {
      const double m = geo::distanceM(st.lat, st.lon, lat, lon);
      char value[16];
      const char* unit = "m";
      formatDistance(m, value, sizeof(value), &unit);
      const int minutes = (int)(m / (5000.0 / 60.0) + 0.5);
      char walk[16];
      if (minutes < 60) snprintf(walk, sizeof(walk), "%d min", minutes < 1 ? 1 : minutes);
      else snprintf(walk, sizeof(walk), "%dh%02d", minutes / 60, minutes % 60);
      snprintf(out, 48, "%s %s %s, %s", value, unit,
               geo::compassLabel(geo::bearingDeg(st.lat, st.lon, lat, lon)), walk);
    }
  }
  utf8Copy(row(tr("Text", "Texte")), 48, _m.text);
  return n;
}

void MessageDetailScreen::openRoute(App& app) {
  if (!_m.route.known() || !_route) {
    app.notify(tr("No route for this message", "Pas de route pour ce message"),
               tr("Floods only show theirs on arrival", "Un flood ne la donne qu'à l'arrivée"), 3000);
    return;
  }
  DeviceStatus st = app.services().sys->status();
  RouteEndpoint me;
  me.name = tr("Me", "Moi");
  me.hasPos = st.hasPosition;
  me.lat = st.lat;
  me.lon = st.lon;
  RouteEndpoint other;
  other.name = _m.sender[0] ? _m.sender : _convName;
  ContactView c;
  int matches = 0;
  if (findProfile(app, c, &matches) != Link::None && matches == 1) {   // with several, its position would be a guess
    other.key = c.key;
    other.hasPos = c.hasPos;
    other.lat = c.latE6 / 1e6;
    other.lon = c.lonE6 / 1e6;
  }
  _route->show(app, _m.route, _m.outgoing ? me : other, _m.outgoing ? other : me);
  app.push(_route);
}

bool MessageDetailScreen::onKey(App& app, const KeyEvent& e) {
  if (e.is('m') && _m.text[0]) {             // UX-15: the message in Morse
    app.playMorse(_m.text);
    app.notify(tr("Morse", "Morse"), tr("Any key stops it", "Une touche l'arrête"), 2000);
    return true;
  }
  const char* labels[MAX_ROWS];
  char v[MAX_ROWS][48];
  int n = fillRows(app, labels, v);
  if (e.code == KeyCode::Up) { _list.move(-1, n, LIST_VISIBLE_ROWS); return true; }
  if (e.code == KeyCode::Down) { _list.move(1, n, LIST_VISIBLE_ROWS); return true; }
  if (e.code == KeyCode::Esc) {
    // The contact sheet may have moved the chat to another conversation
    if (_chat.key() != _conv) {
      _chat.open(app, _conv, _convName);
      _chat.selectAt(_position);
    }
    return false;
  }
  if (e.is('t')) {
    openRoute(app);
    return true;
  }
  if (e.code == KeyCode::Enter || e.is('p')) {
    ContactView c;
    int matches = 0;
    Link link = findProfile(app, c, &matches);
    if (link == Link::Self) {
      app.notify(tr("That is you", "C'est toi"), tr("Your own message", "Ton propre message"), 1500);
    } else if (link == Link::None) {
      app.notify(tr("Not in your contacts", "Pas dans tes contacts"),
                 _conv.kind == ConvKey::CHANNEL ? tr("Channels only give a name", "Un canal ne donne que le nom")
                                                : tr("The contact was removed", "Le contact a été supprimé"), 3000);
    } else {
      _contact.show(c.key);
      app.push(&_contact);
      if (matches > 1) app.notify(tr("Same name: several contacts", "Même nom : plusieurs contacts"), c.name, 3000);
    }
    return true;
  }
  return false;
}

void MessageDetailScreen::draw(App& app, lgfx::LovyanGFX& g) {
  const char* labels[MAX_ROWS];
  char v[MAX_ROWS][48];
  int n = fillRows(app, labels, v);
  _list.clamp(n, LIST_VISIBLE_ROWS);
  for (int i = 0; i < LIST_VISIBLE_ROWS && _list.top + i < n; i++) {
    int k = _list.top + i;
    drawListRow(g, CONTENT_Y + 1 + i * LINE_H, labels[k], v[k], k == _list.sel, FG, true);
  }
  drawScrollbar(g, _list.top, LIST_VISIBLE_ROWS, n);
}

// =============================================================== ContactDetailScreen

bool ContactDetailScreen::onKey(App& app, const KeyEvent& e) {
  MeshService& mesh = *app.services().mesh;
  ContactView c;
  if (!mesh.findContact(_key, c)) return false;
  if (e.is('m')) {
    _chat.open(app, c.key, c.name);
    app.push(&_chat);
    return true;
  }
  if (e.is('f')) {
    mesh.setFavourite(c.key, !c.favourite);
    return true;
  }
  if (e.is('b') && _compass) {
    if (!c.hasPos) {
      app.notify(c.name, tr("Position unknown (not shared)", "Position inconnue (il ne la partage pas)"), 2500);
      return true;
    }
    _compass->setTarget(c.key);
    app.push(_compass);
    return true;
  }
  if (e.is('k')) {
    openMap(app, c);
    return true;
  }
  if (e.is('p')) {
    sendPosition(app, c);
    return true;
  }
  if (e.is('g')) {   // range test (RADIO-3): a person by telemetry, a repeater by trace
    rangeTestScreen().show(c.key, c.name, c.type == CONTACT_CHAT);
    app.push(&rangeTestScreen());
    return true;
  }
  if (e.is('l') && (c.type == CONTACT_REPEATER || c.type == CONTACT_ROOM)) {   // administer it (MESSAGING-4)
    repeaterAdminScreen().show(c.key, c.name);
    app.push(&repeaterAdminScreen());
    return true;
  }
  if (e.is('r')) {
    if (c.hops < 0) {
      app.notify(tr("No route known", "Trajet inconnu"), tr("A message's answer finds it", "La réponse à un message le trouve"), 2500);
    } else if (c.hops == 0) {
      app.notify(tr("Direct neighbour", "Voisin direct"), tr("No repeater to trace", "Aucun relais à tracer"), 2500);
    } else {
      _trace.show(c.key);
      app.push(&_trace);
    }
    return true;
  }
  if (e.is('t')) {
    _telemetry.show(c.key);
    app.push(&_telemetry);
    return true;
  }
  if (e.is('x')) {
    mesh.resetPath(c.key);
    app.notify(c.name, tr("Path reset (next message floods)", "Chemin réinitialisé (prochain envoi en flood)"), 2500);
    return true;
  }
  return false;
}

void ContactDetailScreen::openMap(App& app, const ContactView& c) {
  if (!_map) {
    app.notify(tr("Map not included", "Carte non incluse"), tr("This build has no map", "Firmware sans carte"), 2500);
    return;
  }
  if (!c.hasPos) {
    app.notify(c.name, tr("Position unknown (not shared)", "Position inconnue (il ne la partage pas)"), 2500);
    return;
  }
  _nav.setTarget(c.key);
  _nav.refresh(app);
  _map->showOverlay(&_nav);
  app.push(_map);
}

void ContactDetailScreen::sendPosition(App& app, const ContactView& c) {
  DeviceStatus st = app.services().sys->status();
  if (c.type != CONTACT_CHAT) {
    app.notify(c.name, tr("Only people receive messages", "Seules les personnes reçoivent des messages"), 2500);
    return;
  }
  if (!st.hasPosition) {
    app.notify(tr("No position", "Pas de position"), tr("Wait for a GPS fix (outdoors)", "Attendre le fix GPS (en extérieur)"), 2500);
    return;
  }
  if ((int32_t)(app.now() - _sendArmedUntil) >= 0) {
    _sendArmedUntil = app.now() + 3000;
    app.notify(tr("Send your position?", "Envoyer ta position ?"), tr("P again to send it", "P encore pour l'envoyer"), 3000);
    return;
  }
  _sendArmedUntil = app.now();
  char text[48];
  double lat = st.lat, lon = st.lon;
  PositionBlur::apply(app.services().settings->get(), lat, lon);   // SECURITY-8
  geotext::format(lat, lon, text, sizeof(text));
  bool ok = app.services().mesh->sendText(c.key, text);
  app.notify(ok ? tr("Position sent", "Position envoyée") : tr("Cannot send", "Envoi impossible"), c.name, 2000);
}

bool ContactDetailScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 1000) { _lastRefresh = app.now(); return true; }
  return false;
}

void ContactDetailScreen::draw(App& app, lgfx::LovyanGFX& g) {
  ContactView c;
  if (!app.services().mesh->findContact(_key, c)) {
    emptyState(g, tr("Contact not found", "Contact introuvable"), tr("` to go back", "` pour revenir"));
    return;
  }
  DeviceStatus st = app.services().sys->status();
  char v[8][48];
  const char* labels[8] = {tr("Name", "Nom"), "Type", tr("Key", "Clé"), tr("Path", "Chemin"), tr("Heard", "Entendu"),
                           "Position", "Distance", "Route"};
  snprintf(v[0], 48, "%s%s", c.favourite ? "* " : "", c.name);
  snprintf(v[1], 48, "%s", typeName(c.type));
  snprintf(v[2], 48, "%02x%02x%02x%02x%02x%02x..", c.pubKey[0], c.pubKey[1], c.pubKey[2], c.pubKey[3], c.pubKey[4],
           c.pubKey[5]);
  if (c.hops < 0) snprintf(v[3], 48, "%s", tr("unknown (flood)", "inconnu (flood)"));
  else hopsLabel(c.hops, v[3], 48);
  if (c.lastHeard && clockValid(st.unixTime) && st.unixTime >= c.lastHeard) {
    char ago[12];
    formatAgo(st.unixTime - c.lastHeard, ago, sizeof(ago));
    snprintf(v[4], 48, tr("%s ago", "il y a %s"), ago);
  } else {
    snprintf(v[4], 48, "%s", tr("never", "jamais"));
  }
  double lat = c.latE6 / 1e6, lon = c.lonE6 / 1e6;
  if (c.hasPos) snprintf(v[5], 48, "%.5f, %.5f", lat, lon);
  else snprintf(v[5], 48, "%s", tr("unknown", "inconnue"));
  if (c.hasPos && st.hasPosition) {
    double d = geo::distanceM(st.lat, st.lon, lat, lon);
    double b = geo::bearingDeg(st.lat, st.lon, lat, lon);
    if (d < 1000) snprintf(v[6], 48, "%.0f m  %s (%.0f\xC2\xB0)", d, geo::compassLabel(b), b);
    else snprintf(v[6], 48, "%.1f km  %s (%.0f\xC2\xB0)", d / 1000, geo::compassLabel(b), b);
  } else {
    snprintf(v[6], 48, "%s", c.hasPos ? tr("my position?", "ma position ?") : "-");
  }
  if (c.hops > 0) c.route.view().format(v[7], 48);
  else snprintf(v[7], 48, "-");
  for (int i = 0; i < 8; i++) {
    drawListRow(g, CONTENT_Y + 1 + i * LINE_H, labels[i], v[i], false, i == 0 ? ACCENT : FG, true);
  }
}

// =============================================================== TelemetryScreen

void TelemetryScreen::onEnter(App& app) {
  const telemetry::Request* q = app.services().mesh->telemetryRequest();
  // Back on the same contact while its answer is still fresh or coming: keep it; otherwise ask
  if (q && q->key() == _key && q->state() != telemetry::Request::State::Idle &&
      (q->state() == telemetry::Request::State::Waiting || q->elapsedMs(app.now()) < 60000)) return;
  ask(app);
}

void TelemetryScreen::ask(App& app) {
  if (!app.services().mesh->requestTelemetry(_key)) {
    app.notify(tr("Telemetry", "Télémétrie"), tr("Cannot ask now", "Demande impossible"), 2000);
  }
}

bool TelemetryScreen::onKey(App& app, const KeyEvent& e) {
  if (e.is('t') || e.code == KeyCode::Enter) {
    const telemetry::Request* q = app.services().mesh->telemetryRequest();
    if (q && q->key() == _key && q->state() == telemetry::Request::State::Waiting) return true;   // already asking
    ask(app);
    return true;
  }
  return false;
}

bool TelemetryScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 500) { _lastRefresh = app.now(); return true; }
  return false;
}

void TelemetryScreen::draw(App& app, lgfx::LovyanGFX& g) {
  MeshService& mesh = *app.services().mesh;
  ContactView c;
  if (!mesh.findContact(_key, c)) {
    emptyState(g, tr("Contact not found", "Contact introuvable"), tr("` to go back", "` pour revenir"));
    return;
  }
  const telemetry::Request* q = mesh.telemetryRequest();
  const bool mine = q && q->key() == _key;
  const auto state = mine ? q->state() : telemetry::Request::State::Idle;
  char status[48];
  const uint32_t secs = mine ? (q->elapsedMs(app.now()) + 500) / 1000 : 0;
  switch (state) {
    case telemetry::Request::State::Waiting:
      snprintf(status, sizeof(status), tr("asking... %u s", "demande... %u s"), (unsigned)secs);
      break;
    case telemetry::Request::State::Answered:
      snprintf(status, sizeof(status), tr("answered in %.1f s", "réponse en %.1f s"), q->elapsedMs(app.now()) / 1000.0);
      break;
    case telemetry::Request::State::NoAnswer:
      // how long it waited, not how long ago it asked
      snprintf(status, sizeof(status), tr("no answer (%u s)", "sans réponse (%u s)"), (unsigned)((q->timeoutMs() + 500) / 1000));
      break;
    default: snprintf(status, sizeof(status), "-"); break;
  }
  int row = 0;
  auto line = [&](const char* label, const char* value, uint16_t color) {
    if (row >= LIST_VISIBLE_ROWS) return;
    drawListRow(g, CONTENT_Y + 1 + row * LINE_H, label, value, false, color, true);
    row++;
  };
  auto note = [&](const char* text) {   // a sentence across the screen, wrapped
    row += drawWrapped(g, text, 4, CONTENT_Y + 3 + row * LINE_H, SCREEN_W - 8, DIM, LIST_VISIBLE_ROWS - row);
  };
  line(tr("Name", "Nom"), c.name, ACCENT);
  line(tr("Status", "État"), status, state == telemetry::Request::State::NoAnswer ? COLOR_WARN : FG);
  if (state == telemetry::Request::State::NoAnswer) {
    note(tr("Out of range, or it shares nothing. Each node chooses who may ask (T to try again).",
            "Hors de portée, ou il ne partage rien. Chacun choisit qui peut demander (T pour réessayer)."));
    return;
  }
  if (state != telemetry::Request::State::Answered) return;
  telemetry::Reading r[8];
  const int n = telemetry::decode(q->data(), q->size(), r, 8);
  if (n == 0) {
    note(tr("It answered, but shares nothing.", "Il a répondu, mais ne partage rien."));
    return;
  }
  DeviceStatus st = app.services().sys->status();
  for (int i = 0; i < n; i++) {
    char label[24], value[48];
    telemetry::describe(r[i], label, sizeof(label), value, sizeof(value));
    line(label, value, FG);
    if (r[i].type == telemetry::GPS && st.hasPosition) {
      const double d = geo::distanceM(st.lat, st.lon, r[i].v[0], r[i].v[1]);
      const double b = geo::bearingDeg(st.lat, st.lon, r[i].v[0], r[i].v[1]);
      if (d < 1000) snprintf(value, sizeof(value), "%.0f m  %s", d, geo::compassLabel(b));
      else snprintf(value, sizeof(value), "%.1f km  %s", d / 1000, geo::compassLabel(b));
      line("Distance", value, FG);
    }
  }
}

// =============================================================== TraceScreen

void TraceScreen::onEnter(App& app) {
  _top = 0;
  send(app);
}

void TraceScreen::send(App& app) {
  if (!app.services().mesh->startTrace(_key)) {
    app.notify(tr("Trace route", "Trace du trajet"), tr("Cannot send now", "Envoi impossible"), 2000);
  }
}

bool TraceScreen::onKey(App& app, const KeyEvent& e) {
  if (e.is('r') || e.code == KeyCode::Enter) {
    const traceroute::Request* q = app.services().mesh->traceRequest();
    if (!(q && q->state() == traceroute::Request::State::Waiting)) send(app);
    _top = 0;
    return true;
  }
  if (e.code == KeyCode::Up) { if (_top > 0) _top--; return true; }
  if (e.code == KeyCode::Down) { _top++; return true; }   // clamped in draw
  return false;
}

bool TraceScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 500) { _lastRefresh = app.now(); return true; }
  return false;
}

void TraceScreen::draw(App& app, lgfx::LovyanGFX& g) {
  MeshService& mesh = *app.services().mesh;
  ContactView c;
  if (!mesh.findContact(_key, c)) {
    emptyState(g, tr("Contact not found", "Contact introuvable"), tr("` to go back", "` pour revenir"));
    return;
  }
  const traceroute::Request* q = mesh.traceRequest();
  const bool mine = q && !memcmp(q->key(), c.pubKey, 6);
  const auto state = mine ? q->state() : traceroute::Request::State::Idle;
  char status[48];
  switch (state) {
    case traceroute::Request::State::Waiting:
      snprintf(status, sizeof(status), tr("tracing... %u s", "en cours... %u s"), (unsigned)((q->elapsedMs(app.now()) + 500) / 1000));
      break;
    case traceroute::Request::State::Answered:
      snprintf(status, sizeof(status), tr("back in %.1f s", "retour en %.1f s"), q->elapsedMs(app.now()) / 1000.0);
      break;
    case traceroute::Request::State::NoAnswer:
      snprintf(status, sizeof(status), tr("nothing back (%u s)", "pas de retour (%u s)"), (unsigned)((q->timeoutMs() + 500) / 1000));
      break;
    default: snprintf(status, sizeof(status), "-"); break;
  }
  int row = 0;
  auto line = [&](const char* label, const char* value, uint16_t color) {
    if (row >= LIST_VISIBLE_ROWS) return;
    drawListRow(g, CONTENT_Y + 1 + row * LINE_H, label, value, false, color, true);
    row++;
  };
  line(tr("Name", "Nom"), c.name, ACCENT);
  line(tr("Status", "État"), status, state == traceroute::Request::State::NoAnswer ? COLOR_WARN : FG);
  if (state == traceroute::Request::State::NoAnswer) {
    drawWrapped(g, tr("A repeater on the way did not pass it on, or the route changed. R: try again.",
                      "Un relais n'a pas transmis, ou le trajet a changé. R : réessayer."),
                4, CONTENT_Y + 3 + row * LINE_H, SCREEN_W - 8, DIM, LIST_VISIBLE_ROWS - row);
    return;
  }
  if (state != traceroute::Request::State::Answered) return;
  const traceroute::Result& r = q->result();
  const int rows = LIST_VISIBLE_ROWS - row;
  if (_top > r.count - rows) _top = r.count - rows;
  if (_top < 0) _top = 0;
  NodeLookup lookup(mesh);
  auto name = [&](const uint8_t* id, bool self, char* out, size_t n) {
    if (self) { snprintf(out, n, "%s", tr("me", "moi")); return; }
    char full[24];
    if (lookup.uniqueName(id, r.idBytes, NodeLookup::Kind::Relay, full, sizeof(full))) utf8Copy(out, n, full);
    else if (r.idBytes >= 2) snprintf(out, n, "%02x%02x", id[0], id[1]);
    else snprintf(out, n, "%02x", id[0]);
  };
  for (int i = _top; i < r.count && row < LIST_VISIBLE_ROWS; i++) {
    char a[9], b[9], label[24], value[32];
    name(r.link[i].from, r.link[i].fromSelf, a, sizeof(a));
    name(r.link[i].to, r.link[i].toSelf, b, sizeof(b));
    snprintf(label, sizeof(label), "%s>%s", a, b);
    const float snr = r.link[i].snr;
    snprintf(value, sizeof(value), "%+.1f dB %s", snr, traceroute::quality(snr));
    const uint16_t color = snr >= 5 ? COLOR_OK : snr >= -5 ? FG : snr >= -10 ? COLOR_WARN : COLOR_BAD;
    line(label, value, color);
  }
}

// =============================================================== ConversationsScreen

void ConversationsScreen::onJoinDone(App& app, const char* text, void*) {
  char name[32];
  if (text[0] == '#') utf8Copy(name, sizeof(name), text);
  else snprintf(name, sizeof(name), "#%s", text);
  if (strlen(name) < 2) return;
  bool ok = app.services().mesh->joinChannel(name);
  app.notify(name, ok ? tr("Channel added", "Canal ajouté") : tr("Failed (too many channels?)", "Impossible (trop de canaux ?)"), 2000);
}

void ConversationsScreen::syncSelection(MessageStore& st) {
  if (_selKey.valid()) {
    for (int i = 0; i < st.count(); i++) {
      if (st.at(i)->key == _selKey) { _list.sel = i; break; }
    }
  }
  _list.clamp(st.count(), VISIBLE);
}

void ConversationsScreen::remember(MessageStore& st) {
  const ConvMeta* c = st.at(_list.sel);
  _selKey = c ? c->key : ConvKey();
}

bool ConversationsScreen::onKey(App& app, const KeyEvent& e) {
  MeshService& mesh = *app.services().mesh;
  MessageStore& st = mesh.messages();
  int n = st.count();
  syncSelection(st);
  if (e.code == KeyCode::Up) { _list.move(-1, n, VISIBLE); remember(st); return true; }
  if (e.code == KeyCode::Down) { _list.move(1, n, VISIBLE); remember(st); return true; }
  if (e.is('q') && n) {   // the selected channel or contact as a QR code (MESSAGING-1 / -2)
    const ConvMeta* c = st.at(_list.sel);
    bool ok = false;
    if (c && c->key.kind == ConvKey::CHANNEL) {
      char name[32];
      uint8_t secret[16];
      ok = mesh.channelSecret(c->key, name, sizeof(name), secret) && shareScreen().showChannel(name, secret);
    } else if (c) {
      ContactView v;
      ok = mesh.findContact(c->key, v) && shareScreen().showContact(v.name, v.pubKey, v.type, false);
    }
    if (ok) app.push(&shareScreen());
    else app.notify(tr("Share", "Partager"), tr("Not available", "Indisponible"), 2000);
    return true;
  }
  if (e.code == KeyCode::Enter && n) {
    const ConvMeta* c = st.at(_list.sel);
    if (c) {
      _chat.open(app, c->key, c->name);
      app.push(&_chat);
    }
    return true;
  }
  if (e.is('n')) {
    _contacts.setPickMode(true);
    app.push(&_contacts);
    return true;
  }
  if (e.is('j')) {
    _input.setup(tr("Join a channel", "Rejoindre un canal"), "#", 30, onJoinDone, this);
    app.push(&_input);
    return true;
  }
  if (e.is('d') && n) {
    const ConvMeta* c = st.at(_list.sel);
    if (!c) return true;
    bool channel = c->key.kind == ConvKey::CHANNEL;
    if (_confirm.check(app, _list.sel, channel ? tr("Leave this channel?", "Quitter ce canal ?") : tr("Delete this conversation?", "Effacer cette conversation ?"))) {
      ConvKey k = c->key;
      if (channel) mesh.leaveChannel(k);
      else st.remove(k);
      _list.clamp(st.count(), VISIBLE);
    }
    return true;
  }
  return false;
}

bool ConversationsScreen::onEvent(App&, const MeshEvent&) {
  return false;   // the list is redrawn; the banner still announces the message
}

void ConversationsScreen::draw(App& app, lgfx::LovyanGFX& g) {
  MessageStore& st = app.services().mesh->messages();
  int n = st.count();
  if (n == 0) {
    emptyState(g, tr("No conversations", "Aucune conversation"), tr("N: write   J: join a channel", "N : écrire   J : rejoindre un canal"));
    return;
  }
  syncSelection(st);
  uint32_t now = nowUnix(app);
  int tz = utcOffset(app);
  char buf[96], line[96];
  for (int i = 0; i < VISIBLE && _list.top + i < n; i++) {
    const ConvMeta* c = st.at(_list.top + i);
    if (!c) break;
    const int y = CONTENT_Y + i * ROW_H;
    const bool sel = _list.top + i == _list.sel;
    if (sel) g.fillRect(0, y, SCREEN_W - 4, ROW_H, SELECT_BG);

    // line 1: name + time
    char when[12];
    when[0] = 0;
    if (c->total) formatWhen(c->lastTs, now, tz, when, sizeof(when));
    g.setFont(&fontSmall);
    g.setTextColor(DIM);
    g.setTextDatum(lgfx::top_right);
    g.drawString(when, SCREEN_W - 8, y + 2);
    int whenW = g.textWidth(when);
    g.setTextDatum(lgfx::top_left);
    g.setFont(c->unread ? &fontBold : &fontText);
    g.setTextColor(c->key.kind == ConvKey::CHANNEL ? ACCENT : FG);
    fitText(g, c->name, SCREEN_W - 16 - whenW, line, sizeof(line));
    g.drawString(line, MARGIN, y + 1);

    // line 2: preview + unread badge
    int badgeW = 0;
    if (c->unread) {
      snprintf(buf, sizeof(buf), "%u", c->unread);
      g.setFont(&fontSmall);
      badgeW = g.textWidth(buf) + 8;
      g.fillRoundRect(SCREEN_W - 8 - badgeW, y + LINE_H + 1, badgeW, 11, 5, COLOR_WARN);
      g.setTextColor(BG);
      g.setTextDatum(lgfx::top_center);
      g.drawString(buf, SCREEN_W - 8 - badgeW / 2, y + LINE_H + 2);
      g.setTextDatum(lgfx::top_left);
    }
    char shown[MSG_TEXT_MAX + 1];
    MentionText::toDisplay(c->last, shown, sizeof(shown), nullptr, 0);   // "@[name]" -> "@name"
    if (c->total) snprintf(buf, sizeof(buf), "%s%s", c->lastOutgoing ? tr("Me: ", "Moi : ") : "", shown);
    else snprintf(buf, sizeof(buf), "%s", tr("(no messages)", "(aucun message)"));
    g.setFont(&fontText);
    g.setTextColor(c->unread ? FG : DIM);
    fitText(g, buf, SCREEN_W - 14 - badgeW, line, sizeof(line));
    g.drawString(line, MARGIN + 6, y + LINE_H);
  }
  drawScrollbar(g, _list.top, VISIBLE, n);
}
