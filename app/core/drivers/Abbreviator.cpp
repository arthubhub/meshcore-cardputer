#include "Abbreviator.h"
#include <ctype.h>
#include <string.h>

namespace {
struct Pair { const char* word; const char* abbr; };
// Lower case; only forms people read without thinking. English then French.
const Pair TABLE[] = {
    {"tomorrow", "tmrw"}, {"tonight", "tonite"}, {"because", "bc"}, {"please", "pls"}, {"thanks", "thx"},
    {"thank you", "ty"}, {"people", "ppl"}, {"message", "msg"}, {"messages", "msgs"}, {"minutes", "min"},
    {"minute", "min"}, {"about", "abt"}, {"before", "b4"}, {"really", "rly"},
    {"you are", "you're"}, {"see you", "cu"}, {"are", "r"}, {"you", "u"}, {"your", "ur"}, {"with", "w/"},
    {"without", "w/o"}, {"something", "smth"}, {"someone", "sb"}, {"kilometers", "km"}, {"kilometres", "km"},
    {"meters", "m"}, {"metres", "m"}, {"hours", "h"}, {"hour", "h"}, {"seconds", "s"}, {"information", "info"},
    {"repeater", "rpt"}, {"repeaters", "rpts"}, {"position", "pos"}, {"battery", "batt"},
    {"aujourd'hui", "auj"}, {"demain", "dem1"}, {"beaucoup", "bcp"}, {"pourquoi", "pq"}, {"parce que", "pcq"},
    {"quelque chose", "qqch"}, {"quelqu'un", "qqn"}, {"toujours", "tjrs"}, {"rendez-vous", "rdv"}, {"bonjour", "bjr"},
    {"bonsoir", "bsr"}, {"salut", "slt"}, {"merci", "mci"}, {"s'il te plait", "stp"}, {"s'il vous plait", "svp"},
    {"maintenant", "mtn"}, {"vraiment", "vrmt"}, {"pendant", "pdt"}, {"quand", "qd"}, {"avec", "avc"}, {"sans", "ss"},
    {"comment", "cmt"}, {"kilomètres", "km"}, {"mètres", "m"}, {"heures", "h"}, {"heure", "h"},
    {"routeur", "rtr"}, {"routeurs", "rtrs"},
};

bool wordChar(char c) { return isalnum((unsigned char)c) || c == '\'' || c == '-' || (unsigned char)c >= 0x80; }

bool matchAt(const char* s, const char* w) {
  // case-insensitive for ASCII; multi-word entries match spaces exactly
  for (; *w; s++, w++) {
    if (tolower((unsigned char)*s) != tolower((unsigned char)*w)) return false;
  }
  return !wordChar(*s);
}
}  // namespace

int Abbreviator::shorten(char* text) {
  const size_t before = strlen(text);
  char out[512];
  size_t o = 0;
  const char* p = text;
  bool startOfWord = true;
  while (*p && o + 1 < sizeof(out)) {
    // Mentions and positions are kept whole
    if (p[0] == '@' && p[1] == '[') {
      const char* end = strchr(p, ']');
      const size_t n = end ? (size_t)(end - p + 1) : strlen(p);
      if (o + n >= sizeof(out)) break;
      memcpy(out + o, p, n);
      o += n;
      p += n;
      startOfWord = false;
      continue;
    }
    if (startOfWord && !strncmp(p, "geo:", 4)) {
      while (*p && *p != ' ' && o + 1 < sizeof(out)) out[o++] = *p++;
      continue;
    }
    if (startOfWord && wordChar(*p)) {
      const Pair* best = nullptr;
      for (const Pair& e : TABLE) {        // the longest entry that matches here ("thank you" before "thanks")
        if (matchAt(p, e.word) && (!best || strlen(e.word) > strlen(best->word))) best = &e;
      }
      if (best && strlen(best->abbr) < strlen(best->word)) {
        const bool capital = isupper((unsigned char)*p);
        const size_t n = strlen(best->abbr);
        if (o + n >= sizeof(out)) break;
        memcpy(out + o, best->abbr, n);
        if (capital) out[o] = (char)toupper((unsigned char)out[o]);
        o += n;
        p += strlen(best->word);
        startOfWord = false;
        continue;
      }
    }
    startOfWord = !wordChar(*p);
    out[o++] = *p++;
  }
  out[o] = 0;
  if (o < before) memcpy(text, out, o + 1);
  return (int)(before - strlen(text));
}
