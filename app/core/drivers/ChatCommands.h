#pragma once
// Commands typed in a conversation (IRC style, MESSAGING-15; dice, coins and polls, MESSAGING-23). Parsing and the
// texts they send are portable and unit-tested; ChatScreen runs them. Everything sent stays plain text, readable by
// the MeshCore phone app:
//   /me waves           -> "* waves" (shown as an action)          /join #name   joins a hashtag channel
//   /msg Bob hi there   -> a direct message to Bob                 /leave        leaves this channel
//   /who                -> who wrote here recently                 /nick Name    this node's name
//   /roll 2d6           -> "[dice] 2d6: 3 + 5 = 8"                 /flip         -> "[coin] heads"
//   /poll Lunch? pizza | sushi  -> "[poll] Lunch? 1) pizza 2) sushi - reply with a number"
//   /expire 24h         -> this conversation's messages vanish from this device after 24 h (/expire off)
//   /meet note          -> "[meet] geo:lat,lon note": a meeting point at my GPS position
//   /q                  -> the quick replies (/q 2 inserts the second, /q+ text adds one, /q- 2 removes one)
//   /geo [4|5|6]        -> joins the channel of my area: "#" + its geohash (MESSAGING-21), 5 = about 5 km
//   /help               -> the list
#include <stddef.h>
#include <stdint.h>

struct ChatCommand {
  enum Kind : uint8_t { NONE, ME, JOIN, LEAVE, MSG, WHO, NICK, ROLL, FLIP, POLL, HELP, EXPIRE, MEET, QUICK, QUICK_ADD,
                       QUICK_DEL, GEO, UNKNOWN, BAD };
  Kind kind = NONE;            // NONE: not a command (send the text as it is)
  char arg[64] = {};           // JOIN: "#name"; MSG: the name; NICK: the name; ROLL: "2d6"
  char text[161] = {};         // ME / MSG: the text; POLL: the question
  char options[4][24] = {};    // POLL
  int optionCount = 0;
  uint32_t number = 0;         // EXPIRE: seconds (0: off); QUICK / QUICK_DEL: the number given (0: none); GEO: precision
  bool hasNumber = false;      // EXPIRE: a duration was given (without: show the current one)
  const char* error = "";      // BAD: why (English and French through tr() by the screen)
};

class ChatCommands {
public:
  static ChatCommand parse(const char* draft);

  // Random numbers for /roll and /flip: anything that returns 0..n-1
  using Random = uint32_t (*)(uint32_t n, void* ctx);
  // The text to send for ME, ROLL, FLIP, POLL; false for the others. `out` holds at least 161 bytes.
  static bool format(const ChatCommand& c, char* out, size_t n, Random rnd, void* ctx);
  // Parses "NdM" (1-9 dice, 2-100 faces); defaults to 1d6
  static bool dice(const char* spec, int& count, int& faces);

  static constexpr const char* MEET_TAG = "[meet] ";
  // "[meet] geo:lat,lon note" from a position and a note
  static void formatMeet(double lat, double lon, const char* note, char* out, size_t n);
  static bool isMeet(const char* text) { return !strncmpPrefix(text, MEET_TAG); }

  static bool isAction(const char* text) { return text[0] == '*' && text[1] == ' '; }
  static bool isPoll(const char* text) { return !strncmpPrefix(text, "[poll] "); }
  // A reply to a poll: just its option number ("2", " 2 ", "2!")
  static int pollVote(const char* text, int optionCount);
  static int pollOptions(const char* pollText);   // how many options a "[poll]" text offers

private:
  static int strncmpPrefix(const char* s, const char* prefix);
};
