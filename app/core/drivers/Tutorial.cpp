#include "Tutorial.h"
#include "../I18n.h"
#include <ctype.h>

namespace {
// Two lines per card, about 38 characters each (the small font across the screen)
const Tutorial::Step STEPS[] = {
    {true, KeyCode::Enter, 0, false,
     {"Welcome! A 2-minute tour of the keys.", "Enter: next     Fn+Q: leave the tour"},
     {"Bienvenue ! Visite des touches, 2 min.", "Entrée : suite   Fn+Q : quitter"}},
    {false, KeyCode::Right, 0, false,
     {"Home is a row of pages: press /", "to slide to the next one."},
     {"L'accueil est une suite de pages :", "appuie sur / pour avancer."}},
    {false, KeyCode::Left, 0, false,
     {"Press , to slide back.", "Each page opens one part."},
     {"Appuie sur , pour revenir.", "Chaque page ouvre une partie."}},
    {false, KeyCode::Down, 0, false,
     {"Press . to list every part", "(; and . move up and down in lists)."},
     {"Appuie sur . pour tout lister", "(; et . montent et descendent)."}},
    {false, KeyCode::Esc, 0, false,
     {"Press ` (esc) to go back.", "It works on every screen."},
     {"Appuie sur ` (esc) pour revenir.", "Ça marche sur tous les écrans."}},
    {false, KeyCode::Char, 'm', false,
     {"Letters open the parts directly:", "press M for the messages."},
     {"Les lettres ouvrent les parties :", "appuie sur M pour les messages."}},
    {true, KeyCode::Enter, 0, false,
     {"Enter opens a conversation, N writes", "to a contact.          Enter: next"},
     {"Entrée ouvre une conversation, N", "écrit à un contact.   Entrée : suite"}},
    {false, KeyCode::Esc, 0, false,
     {"Press ` to go back home.", ""},
     {"Appuie sur ` pour revenir.", ""}},
    {false, KeyCode::Char, 'h', true,
     {"Fn+H lists the keys of any screen:", "try it now."},
     {"Fn+H liste les touches de chaque", "écran : essaie maintenant."}},
    {false, KeyCode::Esc, 0, false,
     {"` closes the list.", ""},
     {"` ferme la liste.", ""}},
    {true, KeyCode::Enter, 0, false,
     {"In a chat, Fn+; selects a message,", "/help lists commands.   Enter: next"},
     {"Dans une discussion, Fn+; choisit un", "message, /help : commandes. Entrée"}},
    {true, KeyCode::Enter, 0, false,
     {"That's it! Settings > Tour shows it", "again.               Enter: finish"},
     {"C'est tout ! Réglages > Visite la", "relance.          Entrée : terminer"}},
};
constexpr int COUNT = sizeof(STEPS) / sizeof(STEPS[0]);
}  // namespace

int Tutorial::count() { return COUNT; }
const Tutorial::Step& Tutorial::current() const { return STEPS[_step < COUNT ? _step : COUNT - 1]; }
const char* Tutorial::line(int i) const {
  const Step& s = current();
  return i18n::french() ? s.fr[i & 1] : s.en[i & 1];
}

void Tutorial::next() {
  if (++_step >= COUNT) _active = false;
}

bool Tutorial::matches(const KeyEvent& raw, const KeyEvent& seen) const {
  const Step& s = current();
  if (s.fn != ((raw.mods & MOD_FN) != 0) && s.code == KeyCode::Char) return false;
  if (s.code != KeyCode::Char) return seen.code == s.code;
  return seen.code == KeyCode::Char && tolower((unsigned char)seen.ch) == s.ch;
}

Tutorial::Result Tutorial::before(const KeyEvent& raw, const KeyEvent& seen) {
  _pendingMatch = false;
  if (!_active) return Result::PASS;
  if (raw.code == KeyCode::Char && (raw.mods & MOD_FN) && tolower((unsigned char)raw.ch) == 'q') {
    _active = false;
    return Result::KEEP;
  }
  if (current().read) {
    if (seen.code == KeyCode::Enter || raw.code == KeyCode::Enter) next();
    return Result::KEEP;                     // a card to read: the screen underneath does not move
  }
  _pendingMatch = matches(raw, seen);
  return Result::PASS;
}

void Tutorial::after(const KeyEvent&, const KeyEvent&) {
  if (_active && _pendingMatch) next();
  _pendingMatch = false;
}
