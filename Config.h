#pragma once
// Config.h - all game settings in one place.

namespace config {

constexpr int         TOTAL_SLOTS      = 15;   // number of parking slots
constexpr int         SLOTS_PER_ROW    = 5;    // slots drawn per row on the map
constexpr int         SECONDS_PER_HOUR = 10;   // DEMO MODE: 10 real seconds = 1 parking hour
                                               // (set to 3600 for real hours)
constexpr bool        AUTO_FULLSCREEN  = true; // go full screen + enlarge the font on start (Windows Terminal)
constexpr int         GAME_SHIFT_SECONDS = 150; // length of one live-game shift
constexpr int         GAME_TICK_MS       = 400; // game speed (smaller = faster)
constexpr const char* ATTENDANT_NAME   = "Noura Khaled";
constexpr const char* CURRENCY         = "EGP";
constexpr const char* APP_NAME         = "NEON PARK";

} // namespace config
