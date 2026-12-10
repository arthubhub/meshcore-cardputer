#pragma once
// Key names as typed in a script or on the serial console: "enter", "esc", "bksp", "tab", "up", "down", "left",
// "right", "space", one character, with optional "fn+", "shift+", "ctrl+", "alt+" prefixes ("fn+;" = Up, like the
// keyboard driver). Used by the simulator's scenarios and the device console's `press` (driving the UI over USB).
#include "../Keys.h"

bool parseKeyName(const char* name, KeyEvent& e);
