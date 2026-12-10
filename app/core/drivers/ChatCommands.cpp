#include "ChatCommands.h"
#include "Geohash.h"
#include "ConversationTimers.h"
#include "GeoText.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ChatCommands::strncmpPrefix(const char* s, const char* prefix) { return strncmp(s, prefix, strlen(prefix)); }

namespace {
const char* skipSpaces(const char* p) {
  while (*p == ' ') p++;
  return p;
}
// The next word of `p` into `out`; returns what follows it
const char* word(const char* p, char* out, size_t n) {
  p = skipSpaces(p);
  size_t o = 0;
  while (*p && *p != ' ' && o + 1 < n) out[o++] = *p++;
  out[o] = 0;
  while (*p && *p != ' ') p++;
  return skipSpaces(p);
}
void trimCopy(char* out, size_t n, const char* from, size_t len) {
  while (len && *from == ' ') { from++; len--; }
  while (len && from[len - 1] == ' ') len--;
  if (len >= n) len = n - 1;
  memcpy(out, from, len);
  out[len] = 0;
}
}  // namespace

bool ChatCommands::dice(const char* spec, int& count, int& faces) {
  count = 1;
  faces = 6;
  if (!spec || !*spec) return true;
  const char* d = strchr(spec, 'd');
  if (!d) d = strchr(spec, 'D');
  if (!d) return false;
  char* end;
  const long c = d == spec ? 1 : strtol(spec, &end, 10);
  if (d != spec && end != d) return false;
  const long f = strtol(d + 1, &end, 10);
  if (*end || c < 1 || c > 9 || f < 2 || f > 100) return false;
  count = (int)c;
  faces = (int)f;
  return true;
}

ChatCommand ChatCommands::parse(const char* draft) {
  ChatCommand c;
  if (!draft || draft[0] != '/' || draft[1] == '/' || draft[1] == ' ' || !draft[1]) return c;   // "//" sends a "/"
  char name[12];
  const char* rest = word(draft + 1, name, sizeof(name));
  for (char* q = name; *q; q++) *q = (char)tolower((unsigned char)*q);
  auto need = [&](bool ok, const char* why) {
    if (!ok) {
      c.kind = ChatCommand::BAD;
      c.error = why;
    }
    return ok;
  };
  if (!strcmp(name, "me")) {
    c.kind = ChatCommand::ME;
    if (need(*rest, "/me what?")) snprintf(c.text, sizeof(c.text), "%s", rest);
  } else if (!strcmp(name, "join")) {
    c.kind = ChatCommand::JOIN;
    const char* r = word(rest, c.arg + 1, sizeof(c.arg) - 1);
    (void)r;
    if (need(c.arg[1], "/join #name")) {
      if (c.arg[1] == '#') memmove(c.arg, c.arg + 1, strlen(c.arg + 1) + 1);
      else c.arg[0] = '#';
    }
  } else if (!strcmp(name, "leave") || !strcmp(name, "part")) {
    c.kind = ChatCommand::LEAVE;
  } else if (!strcmp(name, "msg") || !strcmp(name, "query")) {
    c.kind = ChatCommand::MSG;
    // "/msg @[Name with spaces] text" or "/msg Name text"
    if (rest[0] == '@' && rest[1] == '[') {
      const char* end = strchr(rest, ']');
      if (need(end, "/msg name text")) {
        trimCopy(c.arg, sizeof(c.arg), rest + 2, (size_t)(end - rest - 2));
        snprintf(c.text, sizeof(c.text), "%s", skipSpaces(end + 1));
      }
    } else {
      const char* text = word(rest, c.arg, sizeof(c.arg));
      snprintf(c.text, sizeof(c.text), "%s", text);
    }
    if (c.kind == ChatCommand::MSG) need(c.arg[0] && c.text[0], "/msg name text");
  } else if (!strcmp(name, "who") || !strcmp(name, "names")) {
    c.kind = ChatCommand::WHO;
  } else if (!strcmp(name, "nick")) {
    c.kind = ChatCommand::NICK;
    trimCopy(c.arg, 32, rest, strlen(rest));
    need(c.arg[0], "/nick name");
  } else if (!strcmp(name, "roll") || !strcmp(name, "dice")) {
    c.kind = ChatCommand::ROLL;
    word(rest, c.arg, sizeof(c.arg));
    int n, f;
    need(dice(c.arg, n, f), "/roll 2d6 (1-9 dice, 2-100 faces)");
  } else if (!strcmp(name, "flip") || !strcmp(name, "coin")) {
    c.kind = ChatCommand::FLIP;
  } else if (!strcmp(name, "poll")) {
    c.kind = ChatCommand::POLL;
    // "/poll question? a | b | c": the question ends at the first '?' or, without one, at the first '|'
    const char* q = strchr(rest, '?');
    const char* bar = strchr(rest, '|');
    const char* qEnd = q && (!bar || q < bar) ? q + 1 : bar;
    if (need(qEnd, "/poll question? a | b")) {
      trimCopy(c.text, sizeof(c.text), rest, (size_t)(qEnd - rest));
      const char* o = q && qEnd == q + 1 ? qEnd : bar + 1;
      while (*o && c.optionCount < 4) {
        const char* sep = strchr(o, '|');
        const size_t len = sep ? (size_t)(sep - o) : strlen(o);
        trimCopy(c.options[c.optionCount], sizeof(c.options[0]), o, len);
        if (c.options[c.optionCount][0]) c.optionCount++;
        if (!sep) break;
        o = sep + 1;
      }
      need(c.text[0] && c.optionCount >= 2, "/poll question? a | b");
    }
  } else if (!strcmp(name, "expire") || !strcmp(name, "timer")) {
    c.kind = ChatCommand::EXPIRE;
    trimCopy(c.arg, sizeof(c.arg), rest, strlen(rest));
    if (c.arg[0]) {
      c.hasNumber = true;
      need(ConversationTimers::parse(c.arg, c.number), "/expire 30m | 1h | 24h | 7d | off");
    }
  } else if (!strcmp(name, "meet") || !strcmp(name, "rdv")) {
    c.kind = ChatCommand::MEET;
    trimCopy(c.text, 100, rest, strlen(rest));
  } else if (!strcmp(name, "q") || !strcmp(name, "quick")) {
    c.kind = ChatCommand::QUICK;
    if (*rest) {
      char* end;
      const long v = strtol(rest, &end, 10);
      if (need(end != rest && !*skipSpaces(end) && v > 0, "/q  /q 2  /q+ text  /q- 2")) c.number = (uint32_t)v;
    }
  } else if (!strcmp(name, "q+")) {
    c.kind = ChatCommand::QUICK_ADD;
    trimCopy(c.text, 81, rest, strlen(rest));
    need(c.text[0], "/q+ text ({pos} {batt} {time} {eta} {name})");
  } else if (!strcmp(name, "q-")) {
    c.kind = ChatCommand::QUICK_DEL;
    char* end;
    const long v = strtol(rest, &end, 10);
    if (need(end != rest && v > 0, "/q- 2 (the number in /q)")) c.number = (uint32_t)v;
  } else if (!strcmp(name, "geo") || !strcmp(name, "area")) {
    c.kind = ChatCommand::GEO;
    c.number = geohash::DEFAULT_PRECISION;
    if (*rest) {
      char* end;
      const long v = strtol(rest, &end, 10);
      if (need(end != rest && v >= geohash::MIN_PRECISION && v <= geohash::MAX_PRECISION, "/geo 4 (30 km) | 5 (5 km) | 6 (1 km)"))
        c.number = (uint32_t)v;
    }
  } else if (!strcmp(name, "help") || !strcmp(name, "?")) {
    c.kind = ChatCommand::HELP;
  } else {
    c.kind = ChatCommand::UNKNOWN;
    snprintf(c.arg, sizeof(c.arg), "/%s", name);
  }
  return c;
}

bool ChatCommands::format(const ChatCommand& c, char* out, size_t n, Random rnd, void* ctx) {
  switch (c.kind) {
    case ChatCommand::ME:
      snprintf(out, n, "* %s", c.text);
      return true;
    case ChatCommand::ROLL: {
      int count, faces;
      dice(c.arg, count, faces);
      int total = 0;
      size_t o = (size_t)snprintf(out, n, "[dice] %dd%d: ", count, faces);
      for (int i = 0; i < count && o < n; i++) {
        const int v = 1 + (int)rnd((uint32_t)faces, ctx);
        total += v;
        o += (size_t)snprintf(out + o, n - o, i ? " + %d" : "%d", v);
      }
      if (count > 1 && o < n) snprintf(out + o, n - o, " = %d", total);
      return true;
    }
    case ChatCommand::FLIP:
      snprintf(out, n, "[coin] %s", rnd(2, ctx) ? "heads" : "tails");
      return true;
    case ChatCommand::POLL: {
      size_t o = (size_t)snprintf(out, n, "[poll] %s", c.text);
      for (int i = 0; i < c.optionCount && o < n; i++) o += (size_t)snprintf(out + o, n - o, " %d) %s", i + 1, c.options[i]);
      if (o < n) snprintf(out + o, n - o, " - reply with a number");
      return true;
    }
    default:
      return false;
  }
}

void ChatCommands::formatMeet(double lat, double lon, const char* note, char* out, size_t n) {
  char geo[40];
  geotext::format(lat, lon, geo, sizeof(geo));
  if (note && *note) snprintf(out, n, "%s%s %s", MEET_TAG, geo, note);
  else snprintf(out, n, "%s%s", MEET_TAG, geo);
}

int ChatCommands::pollOptions(const char* text) {
  if (strncmp(text, "[poll] ", 7) != 0) return 0;
  int n = 0;
  for (int k = 1; k <= 9; k++) {
    char tag[6];
    snprintf(tag, sizeof(tag), " %d) ", k);
    if (strstr(text, tag)) n = k;
    else break;
  }
  return n;
}

int ChatCommands::pollVote(const char* text, int optionCount) {
  const char* p = skipSpaces(text);
  if (!isdigit((unsigned char)*p)) return 0;
  const int v = *p - '0';
  p++;
  while (*p == ' ' || *p == '!' || *p == '.') p++;
  if (*p || v < 1 || v > optionCount) return 0;
  return v;
}
