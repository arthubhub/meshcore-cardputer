#include "SafetyScreen.h"
#include "../drivers/Safety.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

const char* SafetyScreen::help() const {
  return tr(";.:select  ,/:change  Enter: SOS on/off", ";.:choisir ,/:changer Entrée:SOS oui/non");
}

static int favouriteCount(MeshService& mesh) {
  int n = 0;
  ContactView c;
  for (int i = 0, all = mesh.contactCount(); i < all; i++) {
    if (mesh.contactAt(i, c) && c.favourite && c.type == CONTACT_CHAT) n++;
  }
  return n;
}

// The channels of the conversations, in their order, then "none"
void SafetyScreen::stepChannel(App& app, int delta) {
  Safety& sf = *app.services().safety;
  MessageStore& st = app.services().mesh->messages();
  ConvKey keys[16];
  int n = 0;
  for (int i = 0; i < st.count() && n < 15; i++) {
    const ConvMeta* m = st.at(i);
    if (m && m->key.kind == ConvKey::CHANNEL) keys[n++] = m->key;
  }
  keys[n++] = ConvKey();   // none
  int at = n - 1;
  for (int i = 0; i < n; i++) if (keys[i] == sf.config().sosChannel) at = i;
  Safety::Config c = sf.config();
  c.sosChannel = keys[((at + delta) % n + n) % n];
  sf.setConfig(c);
}

bool SafetyScreen::onKey(App& app, const KeyEvent& e) {
  Safety* sf = app.services().safety;
  if (!sf) return false;
  if (e.code == KeyCode::Up) { _sel = (_sel + ROWS - 1) % ROWS; return true; }
  if (e.code == KeyCode::Down) { _sel = (_sel + 1) % ROWS; return true; }
  const int delta = e.code == KeyCode::Left ? -1 : e.code == KeyCode::Right ? 1 : 0;
  if (delta) {
    Safety::Config c = sf->config();
    switch (_sel) {
      case EVERY: c.sosMinutes = Safety::stepMinutes(c.sosMinutes, delta); sf->setConfig(c); break;
      case FAVOURITES: c.sosToFavourites = !c.sosToFavourites; sf->setConfig(c); break;
      case CHANNEL: stepChannel(app, delta); break;
      case CHECK_IN: c.checkInHours = Safety::stepHours(c.checkInHours, delta); sf->setConfig(c); break;
      default: break;
    }
    return true;
  }
  if (e.code == KeyCode::Enter && _sel == SOS) {
    if (sf->sosActive()) {
      sf->stopSos();
      app.notify(tr("SOS stopped", "SOS arrêté"), tr("No more messages", "Plus de messages"), 2500);
    } else if ((int32_t)(app.now() - _armedUntil) >= 0) {
      _armedUntil = app.now() + 3000;
      app.notify(tr("Start the SOS?", "Lancer le SOS ?"), tr("Enter again to send it", "Entrée encore pour l'envoyer"), 3000);
    } else {
      _armedUntil = app.now();
      if (!sf->startSos(app.services().sys->status().unixTime)) app.notify("SOS", tr("Cannot start now", "Impossible maintenant"), 2500);
    }
    return true;
  }
  return false;
}

bool SafetyScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 1000) { _lastRefresh = app.now(); return true; }
  return false;
}

void SafetyScreen::draw(App& app, lgfx::LovyanGFX& g) {
  Safety* sf = app.services().safety;
  if (!sf) {
    drawWrapped(g, tr("Not in this build", "Absent de cette version"), 4, CONTENT_Y + 4, SCREEN_W - 8, DIM, 2);
    return;
  }
  MeshService& mesh = *app.services().mesh;
  const Safety::Config& c = sf->config();
  char v[ROWS][48];
  if (sf->sosActive()) {
    const uint32_t next = sf->sosNextInMs(app.now()) / 1000;
    snprintf(v[SOS], 48, tr("ON #%u, next %u:%02u", "OUI n°%u, suivant %u:%02u"), (unsigned)sf->sosCount(),
             (unsigned)(next / 60), (unsigned)(next % 60));
  } else {
    snprintf(v[SOS], 48, "%s", tr("off  (Enter x2)", "non  (Entrée x2)"));
  }
  snprintf(v[EVERY], 48, tr("< %u min >", "< %u min >"), (unsigned)c.sosMinutes);
  const int favs = favouriteCount(mesh);
  snprintf(v[FAVOURITES], 48, "%s (%d)", c.sosToFavourites ? tr("yes", "oui") : tr("no", "non"), favs > 4 ? 4 : favs);
  const ConvMeta* ch = c.sosChannel.valid() ? mesh.messages().find(c.sosChannel) : nullptr;
  snprintf(v[CHANNEL], 48, "< %s >", ch ? ch->name : tr("none", "aucun"));
  if (c.checkInHours) snprintf(v[CHECK_IN], 48, "< %u h >", (unsigned)c.checkInHours);
  else snprintf(v[CHECK_IN], 48, "< %s >", tr("off", "non"));
  const char* labels[ROWS] = {"SOS", tr("  Every", "  Toutes les"), tr("  To favourites", "  Aux favoris"),
                              tr("  On channel", "  Sur le canal"), tr("Check-in after", "Veille après")};
  for (int i = 0; i < ROWS; i++) {
    const uint16_t color = i == SOS && sf->sosActive() ? COLOR_BAD : (i == 0 ? ACCENT : DIM);
    drawListRow(g, CONTENT_Y + 1 + i * LINE_H, labels[i], v[i], i == _sel, color, true);
  }
  const int y = CONTENT_Y + 3 + ROWS * LINE_H;
  const char* note = _sel == CHECK_IN
      ? tr("No key pressed for that long: one message to your favourites, with your last position.",
           "Aucune touche pendant ce temps : un message à tes favoris, avec ta dernière position.")
      : tr("Your exact position, again and again until you stop it, even after a restart.",
           "Ta position exacte, encore et encore jusqu'à l'arrêt, même après un redémarrage.");
  drawWrapped(g, note, 4, y, SCREEN_W - 8, DIM, LIST_VISIBLE_ROWS - ROWS);
}

void safetySummary(App& app, char l[3][48]) {
  Safety* sf = app.services().safety;
  if (!sf) { snprintf(l[0], 48, "-"); return; }
  if (sf->sosActive()) snprintf(l[0], 48, tr("SOS ON: %u sent", "SOS EN COURS : %u envoyés"), (unsigned)sf->sosCount());
  else snprintf(l[0], 48, "%s", tr("SOS: off", "SOS : arrêté"));
  if (sf->config().checkInHours) snprintf(l[1], 48, tr("Check-in after %u h", "Veille après %u h"), (unsigned)sf->config().checkInHours);
  else snprintf(l[1], 48, "%s", tr("Check-in: off", "Veille : non"));
  snprintf(l[2], 48, "%s", tr("O: open", "O : ouvrir"));
}
