#include "Places.h"
#include "../I18n.h"
#include <string.h>

namespace places {

namespace {
// Presets (RADIO_PRESETS): 0 EU/UK Narrow, 3 USA, 4 Canada, 5 Australia, 8 Australia SA WA, 9 Australia QLD,
// 10 New Zealand, 11 NZ Gisborne, 12 Brazil, 13 Costa Rica, 14 Czech Republic, 15 Hungary, 16 Netherlands,
// 17 NL Limburg, 18 Portugal 868, 19 Slovakia, 20 Switzerland, 21 Thailand, 22 Vietnam Narrow.
// Summer time: 0 none, 1 Europe, 2 North America, 3 Australia, 4 New Zealand.
const Place PLACES[] = {
    // Europe: the countries with a preset of their own first
    {"Netherlands - Limburg", "Pays-Bas - Limbourg", 50.80f, 51.80f, 5.55f, 6.10f, 17, 60, 1},
    {"Netherlands", "Pays-Bas", 51.25f, 53.60f, 3.30f, 7.25f, 16, 60, 1},
    {"Portugal", "Portugal", 36.90f, 42.20f, -9.60f, -6.85f, 18, 0, 1},
    {"Switzerland", "Suisse", 45.82f, 47.81f, 5.96f, 10.49f, 20, 60, 1},
    {"Czech Republic", "République tchèque", 48.55f, 51.06f, 12.09f, 18.86f, 14, 60, 1},
    // The Danube is the border west of 18.9 E, the hills further east: two boxes each
    {"Hungary", "Hongrie", 45.74f, 47.95f, 16.11f, 22.90f, 15, 60, 1},
    {"Slovakia", "Slovaquie", 47.73f, 49.61f, 16.83f, 18.90f, 19, 60, 1},
    {"Slovakia", "Slovaquie", 48.20f, 49.61f, 18.90f, 22.57f, 19, 60, 1},
    {"Hungary", "Hongrie", 45.74f, 48.59f, 18.90f, 22.90f, 15, 60, 1},
    {"UK and Ireland", "Royaume-Uni, Irlande", 49.85f, 60.90f, -10.70f, 1.80f, 0, 0, 1},
    {"Finland", "Finlande", 59.70f, 64.90f, 21.00f, 31.60f, 0, 120, 1},
    {"Finland", "Finlande", 64.90f, 70.10f, 24.00f, 31.60f, 0, 120, 1},
    {"Baltic states", "Pays baltes", 54.00f, 59.70f, 21.00f, 28.30f, 0, 120, 1},
    {"Greece", "Grèce", 34.80f, 41.75f, 20.00f, 28.30f, 0, 120, 1},
    {"Romania, Bulgaria, Ukraine", "Roumanie, Bulgarie, Ukraine", 41.20f, 52.40f, 22.10f, 40.20f, 0, 120, 1},
    {"Europe (UTC+1)", "Europe (UTC+1)", 35.00f, 71.50f, -9.60f, 24.20f, 0, 60, 1},
    // North America
    {"USA - Hawaii", "USA - Hawaï", 18.90f, 22.30f, -160.30f, -154.80f, 3, -600, 0},
    {"USA - Alaska", "USA - Alaska", 51.00f, 71.50f, -170.00f, -130.00f, 3, -540, 2},
    {"Canada - Newfoundland", "Canada - Terre-Neuve", 46.60f, 51.70f, -59.50f, -52.60f, 4, -210, 2},
    {"Canada - Saskatchewan", "Canada - Saskatchewan", 49.00f, 60.00f, -110.00f, -101.50f, 4, -360, 0},
    {"Canada - Pacific", "Canada - Pacifique", 48.30f, 60.00f, -139.10f, -120.00f, 4, -480, 2},
    {"Canada - Mountain", "Canada - Rocheuses", 49.00f, 60.00f, -120.00f, -110.00f, 4, -420, 2},
    {"Canada - Central", "Canada - Centre", 49.00f, 60.00f, -101.50f, -89.00f, 4, -360, 2},
    {"Canada - Atlantic", "Canada - Atlantique", 45.00f, 48.10f, -67.70f, -64.00f, 4, -240, 2},
    {"Canada - Atlantic", "Canada - Atlantique", 43.30f, 60.00f, -64.00f, -59.50f, 4, -240, 2},
    {"Canada - Eastern", "Canada - Est", 43.40f, 44.60f, -80.60f, -78.60f, 4, -300, 2},   // around Toronto
    {"Canada - Eastern", "Canada - Est", 45.00f, 62.00f, -89.00f, -64.00f, 4, -300, 2},
    {"USA - Arizona", "USA - Arizona", 31.30f, 37.00f, -114.80f, -109.05f, 3, -420, 0},
    {"USA - Pacific", "USA - Pacifique", 32.50f, 49.40f, -125.00f, -114.50f, 3, -480, 2},
    {"USA - Mountain", "USA - Rocheuses", 31.30f, 49.40f, -114.50f, -102.00f, 3, -420, 2},
    {"USA - Central", "USA - Centre", 25.80f, 49.40f, -102.00f, -86.50f, 3, -360, 2},
    {"USA - Eastern", "USA - Est", 24.40f, 47.50f, -86.50f, -66.90f, 3, -300, 2},
    // Central and South America
    {"Costa Rica", "Costa Rica", 8.00f, 11.30f, -86.00f, -82.50f, 13, -360, 0},
    {"Brazil", "Brésil", -33.80f, 5.30f, -74.00f, -34.80f, 12, -180, 0},
    // Oceania
    {"New Zealand - Gisborne", "Nouvelle-Zélande - Gisborne", -39.20f, -37.50f, 177.00f, 178.60f, 11, 720, 4},
    {"New Zealand", "Nouvelle-Zélande", -47.50f, -34.00f, 166.00f, 178.70f, 10, 720, 4},
    {"Australia - Western", "Australie-Occidentale", -35.20f, -13.70f, 112.90f, 129.00f, 8, 480, 0},
    {"Australia - Northern Territory", "Australie - Territoire du Nord", -26.00f, -10.90f, 129.00f, 138.00f, 5, 570, 0},
    {"Australia - South", "Australie-Méridionale", -38.10f, -26.00f, 129.00f, 141.00f, 8, 570, 3},
    {"Australia - Queensland", "Australie - Queensland", -28.20f, -10.00f, 138.00f, 153.60f, 9, 600, 0},
    {"Australia - East", "Australie - Est", -43.70f, -28.20f, 141.00f, 153.70f, 5, 600, 3},
    // Asia
    {"Thailand", "Thaïlande", 5.60f, 20.50f, 97.30f, 105.70f, 21, 420, 0},
    {"Vietnam", "Viêt Nam", 8.40f, 23.40f, 102.10f, 109.50f, 22, 420, 0},
};
constexpr int COUNT = sizeof(PLACES) / sizeof(PLACES[0]);
}  // namespace

int count() { return COUNT; }
const Place& at(int i) { return PLACES[i >= 0 && i < COUNT ? i : 0]; }
const char* name(const Place& p) { return tr(p.en, p.fr); }

int guess(double lat, double lon) {
  for (int i = 0; i < COUNT; i++) {
    const Place& p = PLACES[i];
    if (lat >= p.latMin && lat <= p.latMax && lon >= p.lonMin && lon <= p.lonMax) return i;
  }
  return -1;
}

int listCount() {
  int n = 0;
  for (int i = 0; i < COUNT; i++) {
    bool seen = false;
    for (int k = 0; k < i && !seen; k++) seen = !strcmp(PLACES[k].en, PLACES[i].en);
    n += !seen;
  }
  return n;
}

int listAt(int want) {
  int n = 0;
  for (int i = 0; i < COUNT; i++) {
    bool seen = false;
    for (int k = 0; k < i && !seen; k++) seen = !strcmp(PLACES[k].en, PLACES[i].en);
    if (seen) continue;
    if (n++ == want) return i;
  }
  return 0;
}

}  // namespace places
