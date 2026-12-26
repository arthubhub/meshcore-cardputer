#include "RepeaterAdminScreen.h"
#include "../drivers/NodeLookup.h"
#include "../drivers/RepeaterAdmin.h"
#include <stdio.h>
#include <string.h>

using namespace theme;
using repadmin::Session;

RepeaterAdminScreen& repeaterAdminScreen() {
  static RepeaterAdminScreen s;
  return s;
}

void RepeaterAdminScreen::show(const ConvKey& node, const char* name) {
  _node = node;
  utf8Copy(_name, sizeof(_name), name && *name ? name : "?");
}

// The node's key: its contact's when it has one (the conversation key is only a prefix on the device), else the prefix
static const uint8_t* nodeKey(MeshService& mesh, const ConvKey& node, ContactView& c) {
  return mesh.findContact(node, c) ? c.pubKey : node.id;
}

void RepeaterAdminScreen::onEnter(App& app) {
  const Session* s = app.services().mesh->adminSession();
  ContactView c;
  // Back on the repeater we are logged in to: keep the session; another one: a password first
  _typing = !(s && s->state() == Session::State::Ready && !memcmp(s->key(), nodeKey(*app.services().mesh, _node, c), 6));
  memset(_password, 0, sizeof(_password));
  _neighbours = false;
  _top = 0;
}

const char* RepeaterAdminScreen::help() const {
  if (_typing) return tr("password, Enter: log in  Fn+`: back", "mot de passe, Entrée : connexion  Fn+` : retour");
  return tr("S:status N:neighb. C:clock A:advert R:restart", "S:état N:voisins C:heure A:annonce R:redémarrer");
}

void RepeaterAdminScreen::ask(App& app, uint8_t what) {
  if (!app.services().mesh->adminAsk(what)) app.notify(_name, tr("Cannot send now", "Envoi impossible"), 2000);
}

void RepeaterAdminScreen::command(App& app, const char* cli, const char* what) {
  _neighbours = false;   // its reply shows with the status
  if (app.services().mesh->adminCommand(cli)) app.notify(_name, what, 1500);
  else app.notify(_name, tr("Cannot send now", "Envoi impossible"), 2000);
}

bool RepeaterAdminScreen::onKey(App& app, const KeyEvent& e) {
  MeshService& mesh = *app.services().mesh;
  if (_typing) {
    if (e.code == KeyCode::Enter) {
      if (mesh.adminLogin(_node, _password)) _typing = false;
      else app.notify(_name, tr("Cannot log in now", "Connexion impossible"), 2000);
      memset(_password, 0, sizeof(_password));   // never kept
      return true;
    }
    if (e.code == KeyCode::Backspace) {
      utf8PopBack(_password);
      return true;
    }
    if (e.code == KeyCode::Char) {
      const char* add = e.text;
      char one[2] = {e.ch, 0};
      if (!add && e.ch >= ' ') add = one;
      if (add) utf8Append(_password, sizeof(_password), add);
      return true;
    }
    return false;   // Esc: back
  }
  const Session* s = mesh.adminSession();
  if (s && s->state() == Session::State::Failed && (e.code == KeyCode::Enter || e.is('l'))) {
    _typing = true;   // try another password
    return true;
  }
  if (e.is('s')) { _neighbours = false; ask(app, (uint8_t)Session::Ask::Status); return true; }
  if (e.is('n')) { _neighbours = true; _top = 0; ask(app, (uint8_t)Session::Ask::Neighbours); return true; }
  if (e.is('c')) { command(app, "clock sync", tr("Clock sync sent", "Mise à l'heure envoyée")); return true; }
  if (e.is('a')) { command(app, "advert", tr("Advert asked", "Annonce demandée")); return true; }
  if (e.is('r')) {   // restart: R twice within 3 s
    if ((int32_t)(app.now() - _rebootArmedUntil) >= 0) {
      _rebootArmedUntil = app.now() + 3000;
      app.notify(tr("Restart the repeater?", "Redémarrer le relais ?"), tr("R again to confirm", "R encore pour confirmer"), 3000);
    } else {
      _rebootArmedUntil = app.now();
      command(app, "reboot", tr("Restart sent (no answer)", "Redémarrage envoyé (sans réponse)"));
    }
    return true;
  }
  if (e.code == KeyCode::Up) { if (_top > 0) _top--; return true; }
  if (e.code == KeyCode::Down) { _top++; return true; }
  return false;
}

bool RepeaterAdminScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 500) { _lastRefresh = app.now(); return true; }
  return false;
}

void RepeaterAdminScreen::draw(App& app, lgfx::LovyanGFX& g) {
  MeshService& mesh = *app.services().mesh;
  const Session* s = mesh.adminSession();
  ContactView c;
  const bool mine = s && !memcmp(s->key(), nodeKey(mesh, _node, c), 6);
  utf8Copy(_title, sizeof(_title), _name);
  int row = 0;
  auto line = [&](const char* label, const char* value, uint16_t color) {
    if (row >= LIST_VISIBLE_ROWS) return;
    drawListRow(g, CONTENT_Y + 1 + row * LINE_H, label, value, false, color, true);
    row++;
  };
  auto note = [&](const char* text) {
    row += drawWrapped(g, text, 4, CONTENT_Y + 3 + row * LINE_H, SCREEN_W - 8, DIM, LIST_VISIBLE_ROWS - row);
  };
  char v[48];
  if (_typing) {
    char stars[34];
    const size_t n = strlen(_password);
    for (size_t i = 0; i < n && i + 1 < sizeof(stars); i++) stars[i] = '*';
    stars[n < sizeof(stars) - 1 ? n : sizeof(stars) - 2] = '_';
    stars[n < sizeof(stars) - 1 ? n + 1 : sizeof(stars) - 1] = 0;
    line(tr("Password", "Mot de passe"), stars, ACCENT);
    note(tr("The admin or guest password of this repeater (empty: if it already knows you). Typed here only, never kept.",
            "Le mot de passe admin ou invité de ce relais (vide : s'il te connaît déjà). Tapé ici seulement, jamais gardé."));
    return;
  }
  if (!mine || s->state() == Session::State::Idle) { line(tr("Status", "État"), "-", FG); return; }
  if (s->state() == Session::State::LoggingIn) { line(tr("Login", "Connexion"), tr("waiting...", "attente..."), FG); return; }
  if (s->state() == Session::State::Failed) {
    line(tr("Login", "Connexion"), tr("no answer", "pas de réponse"), COLOR_WARN);
    note(tr("Wrong password, or out of range. Enter: another password.",
            "Mauvais mot de passe, ou hors de portée. Entrée : autre mot de passe."));
    return;
  }
  // Logged in
  const char* pending = s->pending() == Session::Ask::None ? (s->timedOut() ? tr("no answer", "sans réponse") : nullptr)
                                                            : tr("asking...", "demande...");
  snprintf(v, sizeof(v), "%s%s%s", s->admin() ? tr("admin", "admin") : tr("guest", "invité"), pending ? ", " : "",
           pending ? pending : "");
  line(tr("Logged in", "Connecté"), v, s->timedOut() && s->pending() == Session::Ask::None ? COLOR_WARN : COLOR_OK);
  if (s->lastReply()[0] && !_neighbours) line(tr("Reply", "Réponse"), s->lastReply(), FG);
  if (_neighbours) {
    snprintf(v, sizeof(v), "%d", s->neighbourTotal());
    line(tr("Neighbours", "Voisins"), v, FG);
    const int rows = LIST_VISIBLE_ROWS - row;
    if (_top > s->neighbourCount() - rows) _top = s->neighbourCount() - rows;
    if (_top < 0) _top = 0;
    NodeLookup lookup(mesh);
    for (int i = _top; i < s->neighbourCount() && row < LIST_VISIBLE_ROWS; i++) {
      const repadmin::Neighbour& n = s->neighbour(i);
      char name[24], ago[16];
      if (!lookup.uniqueName(n.prefix, repadmin::NEIGHBOUR_PREFIX, NodeLookup::Kind::Relay, name, sizeof(name))) {
        snprintf(name, sizeof(name), "%02x%02x%02x%02x", n.prefix[0], n.prefix[1], n.prefix[2], n.prefix[3]);
      }
      repadmin::formatDuration(n.heardSecsAgo, ago, sizeof(ago));
      snprintf(v, sizeof(v), "%+.1f dB  %s", n.snr, ago);
      line(name, v, n.snr >= 5 ? COLOR_OK : n.snr >= -5 ? FG : n.snr >= -10 ? COLOR_WARN : COLOR_BAD);
    }
    return;
  }
  if (!s->hasStatus()) {
    note(tr("S: its status   N: the repeaters it hears", "S : son état   N : les relais qu'il entend"));
    return;
  }
  const repadmin::Status& st = s->status();
  char a[16], b[16];
  snprintf(v, sizeof(v), "%.2f V", st.battMv / 1000.0);
  line(tr("Battery", "Batterie"), v, FG);
  repadmin::formatDuration(st.upSecs, a, sizeof(a));
  line(tr("Running for", "En marche depuis"), a, FG);
  snprintf(v, sizeof(v), "%u / %u", (unsigned)st.recv, (unsigned)st.sent);
  line(tr("Packets in / out", "Paquets reçus / émis"), v, FG);
  const double air = st.upSecs ? 100.0 * st.airSecs / st.upSecs : 0;
  repadmin::formatDuration(st.airSecs, b, sizeof(b));
  snprintf(v, sizeof(v), "%s (%.1f %%)", b, air);
  line(tr("Transmit time", "Temps d'émission"), v, air > 10 ? COLOR_WARN : FG);
  snprintf(v, sizeof(v), "%d dBm, SNR %+.1f", st.noiseFloor, st.lastSnr);
  line(tr("Noise, last", "Bruit, dernier"), v, FG);
}
