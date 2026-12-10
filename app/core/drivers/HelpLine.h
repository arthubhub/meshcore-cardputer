#pragma once
// The help line of a screen ("Enter:open N:new J:channel", "+- zoom  ;,./ move  R frame") cut into key / action pairs,
// for the shortcuts screen (UX-2). Two forms: items separated by two spaces ("key action"), or "key:action" tokens
// separated by one space (words without ':' continue the previous action). Portable, unit-tested.
#include <stddef.h>

struct HelpItem {
  char key[16] = {};
  char action[40] = {};
};

class HelpLine {
public:
  static int split(const char* help, HelpItem* out, int max);
};
