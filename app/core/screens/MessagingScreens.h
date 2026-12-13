#pragma once
#include "../drivers/QuickReplies.h"
#include "../drivers/Reactions.h"
#include "../App.h"
#include "../drivers/Mentions.h"
#include "../Widgets.h"
#include "SettingsScreens.h"
#include "../drivers/RouteResolver.h"
#include "NavigationLayer.h"

// "Press D again to confirm" helper for destructive actions.
struct ConfirmPress {
  uint32_t until = 0;
  int target = -1;
  // First press arms (returns false), second press within 3 s on the same target confirms.
  bool check(App& app, int t, const char* what);
};

class MessageDetailScreen;
class RouteScreen;

// Conversation thread: bubbles, delivery status, compose line.
// Fn+; selects the newest message and then walks back: the selected message is always the lowest bubble, and Enter
// opens its details. Typing leaves the selection.
class ChatScreen : public Screen {
public:
  static constexpr int WINDOW = 10;          // messages loaded at once (~2 KB)
  static constexpr int MAX_LINES = 8;

  // Prepares the screen for a conversation; then App::push(&chat).
  void open(App& app, const ConvKey& key, const char* name);
  const ConvKey& key() const { return _key; }
  void setMessageDetail(MessageDetailScreen* detail) { _detail = detail; }
  // Selected message, as messages back from the newest; selectAt() comes back to it after open().
  int selectedPosition() const { return _scroll; }
  void selectAt(int position) { _scroll = position; _selecting = true; }

  const char* title() const override { return _shownTitle; }
  const char* help() const override {
    if (_picker.open()) return tr("Enter:tag Fn+;.:choose Fn+`:close", "Entrée:taguer Fn+;.:choisir Fn+`:fermer");
    if (_quickOpen) return tr("Enter/1-9:insert Fn+;.:choose", "Entrée/1-9:insérer Fn+;.:choisir");
    return _selecting ? tr("Enter:details 1-4:react Fn+;.:move", "Entrée:détail 1-4:réagir Fn+;.:bouger")
                      : tr("Enter:send @:tag Fn+;:select Fn+`:back", "Entrée:envoi @:tag Fn+;:sél Fn+`:retour");
  }
  bool wantsText() const override { return true; }
  void onEnter(App& app) override;
  void onResume(App& app) override { reload(app); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  bool onEvent(App& app, const MeshEvent& ev) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  struct Layout {
    uint8_t lines;
    uint8_t height;
    uint8_t width;
    TextLine line[MAX_LINES];
  };
  void reload(App& app);
  void layout(lgfx::LovyanGFX& g);
  void drawBubble(App& app, lgfx::LovyanGFX& g, const StoredMsg& m, const Layout& l, int y);
  void drawCompose(App& app, lgfx::LovyanGFX& g);
  void drawPicker(lgfx::LovyanGFX& g);
  void drawQuick(App& app, lgfx::LovyanGFX& g);
  void drawChips(lgfx::LovyanGFX& g, int msg, int x, int y);
  int chipsWidth(lgfx::LovyanGFX& g, int msg);
  bool hasChips(int msg) const;
  int reactionTarget(int kept, const StoredMsg& reaction, const char* target) const;
  TemplateContext templateContext(App& app);
  bool insertQuick(App& app, int index);   // quick reply `index` (0-based), filled in, becomes the draft
  bool react(App& app, int kind);           // sends a reaction to the selected message
  void drawLine(lgfx::LovyanGFX& g, int msg, const TextLine& line, int x, int y);
  void draftChanged(App& app);        // the "@" suggestions follow the draft
  bool runCommand(App& app);
  void countPollVotes(App& app);      // the votes of each poll shown, newer messages of the store included
  bool step(App& app, int delta);     // the selection moves one message, over the ones not shown as bubbles

  MessageDetailScreen* _detail = nullptr;
  bool _selecting = false;    // the lowest bubble (the newest of those shown) is selected
  ConvKey _key;
  char _title[32] = {};
  char _shownTitle[40] = {};  // with the timer of the conversation: "Bob (24h)" (MESSAGING-20)
  StoredMsg _msgs[WINDOW];
  Layout _lay[WINDOW];
  int _n = 0;
  int _scroll = 0;            // messages skipped from the newest
  uint32_t _total = 0;
  bool _layoutValid = false;
  char _draft[MSG_TEXT_MAX + 1] = {};
  int _maxLen = MSG_TEXT_MAX;
  bool _cursorOn = true;
  uint32_t _lastBlink = 0;
  // Mentions (MESSAGING-13): the bubbles show "@name" highlighted instead of "@[name]"
  static constexpr int MAX_SPANS = 4;
  char _disp[WINDOW][MSG_TEXT_MAX + 1] = {};
  MentionSpan _spans[WINDOW][MAX_SPANS];
  uint8_t _nSpans[WINDOW] = {};
  uint8_t _meSpans[WINDOW] = {};      // bit per span: it mentions me
  bool _action[WINDOW] = {};          // "/me" messages, drawn as actions
  char _tally[WINDOW][40] = {};       // polls: the votes counted in the later messages shown
  // Reactions (MESSAGING-16): "+1 @[name]" replies shown as chips under the message they answer, not as bubbles.
  // Only the reactions loaded with the window are counted.
  uint8_t _react[WINDOW][Reactions::KINDS] = {};
  bool _newestHidden = false;         // the newest message loaded is not a bubble (a reaction, or erased)
  // Quick replies (MESSAGING-3): "/q" opens the list above the compose line
  bool _quickOpen = false;
  int _quickSel = 0, _quickTop = 0;
  MentionPicker _picker;
  char _selfName[32] = {};
};

class ContactDetailScreen;

class ContactsScreen : public Screen {
public:
  ContactsScreen(ChatScreen& chat, ContactDetailScreen& detail) : _chat(chat), _detail(detail) {}
  // pick = true: "new message" mode, Enter opens the chat directly.
  void setPickMode(bool pick) { _pick = pick; }

  const char* title() const override { return _title; }
  const char* help() const override;
  // Searching (MESSAGING-14): S starts it, or typing in the "Write to..." picker; letters then go to the search
  bool wantsText() const override { return _searching || _pick; }
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  bool onEvent(App& app, const MeshEvent& ev) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void syncSelection(MeshService& mesh);   // the selection follows the contact when the list re-sorts
  void remember(MeshService& mesh);
  // The contacts shown: all, or those matching the search (case and accents ignored, any part of the name)
  void filter(MeshService& mesh);
  int shown() const { return _shown; }
  bool shownAt(MeshService& mesh, int i, ContactView& out);

  ChatScreen& _chat;
  ContactDetailScreen& _detail;
  ListState _list;
  ConvKey _selKey;
  ConfirmPress _confirm;
  bool _pick = false;
  bool _searching = false;
  char _query[24] = {};
  static constexpr int MAX_SHOWN = 160;
  uint8_t _match[MAX_SHOWN] = {};   // indexes into the contact list while searching
  int _shown = 0;
  char _title[40] = "Contacts";
};

class CompassScreen;
class MapScreen;

// A contact's telemetry (batch B1, as the phone app): asks on entry, then shows its battery, temperature, position and
// sensors as they come back. T or Enter asks again.
class TelemetryScreen : public Screen {
public:
  void show(const ConvKey& key) { _key = key; }
  const char* title() const override { return tr("Telemetry", "Télémétrie"); }
  const char* help() const override { return tr("T/Enter: ask again  `: back", "T/Entrée : redemander  ` : retour"); }
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void ask(App& app);
  ConvKey _key;
  uint32_t _lastRefresh = 0;
};

// A trace through the repeaters of a contact's route and back (MESSAGING-5, B2): the SNR of every link, the weakest
// in colour. Sent on entry; R or Enter traces again.
class TraceScreen : public Screen {
public:
  void show(const ConvKey& key) { _key = key; }
  const char* title() const override { return tr("Trace route", "Trace du trajet"); }
  const char* help() const override { return tr("R/Enter: again  ;.: scroll  `: back", "R : relancer  ;. : défiler  ` : retour"); }
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void send(App& app);
  ConvKey _key;
  int _top = 0;
  uint32_t _lastRefresh = 0;
};

class ContactDetailScreen : public Screen {
public:
  explicit ContactDetailScreen(ChatScreen& chat) : _chat(chat) {}
  void show(const ConvKey& key) { _key = key; }
  void setCompass(CompassScreen* compass) { _compass = compass; _nav.setCompass(compass); }
  void setMap(MapScreen* map) { _map = map; }

  const char* title() const override { return tr("Contact", "Contact"); }
  // The footer has room up to P; X (reset the path) is in the full list (Fn+H)
  const char* help() const override { return tr("M:msg F:fav T:tel K:map B:comp P:pos X:path R:trace L:admin G:range", "M:écr F:fav T:tél K:carte B:bous P:pos X:chem R:trace L:admin G:portée"); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void openMap(App& app, const ContactView& c);
  void sendPosition(App& app, const ContactView& c);

  ChatScreen& _chat;
  CompassScreen* _compass = nullptr;
  MapScreen* _map = nullptr;
  NavigationLayer _nav;
  ConvKey _key;
  uint32_t _lastRefresh = 0;
  uint32_t _sendArmedUntil = 0;   // P twice: sending one's position is never accidental
  TelemetryScreen _telemetry;
  TraceScreen _trace;
};

// One message: who, when, how it travelled; Enter opens the sender's contact sheet. A direct conversation knows its
// contact by key. A channel message only carries a name, so there it is a match on that name, and may find nobody.
class MessageDetailScreen : public Screen {
public:
  MessageDetailScreen(ChatScreen& chat, ContactDetailScreen& contact) : _chat(chat), _contact(contact) {}
  void show(const ConvKey& conv, const char* convName, const StoredMsg& m, int position);
  void setRouteScreen(RouteScreen* route) { _route = route; }

  const char* title() const override { return "Message"; }
  const char* help() const override { return tr("Enter:profile T:route M:Morse ;.:scroll", "Entrée:profil T:route M:morse ;.:défiler"); }
  void onEnter(App& app) override { _list = ListState(); }
  bool onKey(App& app, const KeyEvent& e) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  static constexpr int MAX_ROWS = 10;
  enum class Link : uint8_t { None, ByKey, ByName, Self };
  Link findProfile(App& app, ContactView& out, int* matches);
  int fillRows(App& app, const char** labels, char (*values)[48]);
  void openRoute(App& app);

  ChatScreen& _chat;
  ContactDetailScreen& _contact;
  RouteScreen* _route = nullptr;
  ConvKey _conv;
  char _convName[32] = {};
  StoredMsg _m;
  int _position = 0;
  ListState _list;
};

class ConversationsScreen : public Screen {
public:
  ConversationsScreen(ChatScreen& chat, ContactsScreen& contacts, TextInputScreen& input)
    : _chat(chat), _contacts(contacts), _input(input) {}

  const char* title() const override { return "Messages"; }
  const char* help() const override { return tr("Enter:open N:new J:channel D:delete Q:share", "Entrée:ouvrir N:nouv. J:canal D:suppr. Q:partager"); }
  void onEnter(App& app) override { _list = ListState(); _selKey = ConvKey(); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool onEvent(App& app, const MeshEvent& ev) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

  static constexpr int ROW_H = 2 * theme::LINE_H;
  static constexpr int VISIBLE = theme::CONTENT_H / ROW_H;   // 4

private:
  static void onJoinDone(App& app, const char* text, void* ctx);
  void syncSelection(MessageStore& st);   // re-finds the selected conversation after re-sorting
  void remember(MessageStore& st);

  ChatScreen& _chat;
  ContactsScreen& _contacts;
  TextInputScreen& _input;
  ListState _list;
  ConvKey _selKey;
  ConfirmPress _confirm;
};
