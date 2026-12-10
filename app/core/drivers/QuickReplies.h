#pragma once
// Quick replies with variables (MESSAGING-3): ready-made texts ("/q" in a conversation opens the list), filled in at
// the moment they are inserted. Built-in ones in the UI language, plus up to MAX_USER of the user's own ("/q+ text",
// "/q- 2"), kept in /quick on the data partition. Portable, unit-tested.
//   {pos}  my position as geo:lat,lon      {batt} my battery, "82%"      {time} the time, "14:05"
//   {eta}  walking time to the person of the conversation (5 km/h), "15 min"    {name} my name
// A value that is not known reads "?".
#include <stddef.h>
#include <stdint.h>

class Storage;

struct TemplateContext {
  bool hasPos = false;
  double lat = 0, lon = 0;
  int batteryPercent = -1;
  uint32_t unixTime = 0;
  int utcOffsetMinutes = 0;
  bool otherHasPos = false;                 // the contact of the conversation
  double otherLat = 0, otherLon = 0;
  const char* name = "";
};

class QuickReplies {
public:
  static constexpr int MAX_USER = 8;
  static constexpr int TEXT_LEN = 80;

  void begin(Storage* st);
  // Built-in texts first (in the language of tr()), then the user's own
  int count() const;
  const char* at(int i) const;
  bool isUser(int i) const { return i >= builtinCount(); }
  bool add(const char* text);               // false when full or empty
  bool removeUser(int userIndex);           // 0-based among the user's own
  int userCount() const { return _n; }

  static int builtinCount();
  // Fills the variables of `tpl` into `out`
  static void expand(const char* tpl, const TemplateContext& c, char* out, size_t n);

private:
  bool save();
  Storage* _st = nullptr;
  char _user[MAX_USER][TEXT_LEN + 1] = {};
  int _n = 0;
};
