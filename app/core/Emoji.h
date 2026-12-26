#pragma once
// Monochrome emoji rendering for glyphs missing from the built-in fonts.
#include "Theme.h"

// Installs the LovyanGFX/M5GFX emoji callback. It is shared by every screen and
// keeps textWidth(), drawString(), fitting and wrapping consistent.
void installEmojiRenderer(lgfx::LovyanGFX& gfx);
