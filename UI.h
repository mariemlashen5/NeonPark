#pragma once
// UI.h - everything that draws on the screen or reads from the keyboard.

#include <string>
#include "Game.h"
#include "ParkingLot.h"

namespace ui {

void init();                                   // enable colours + UTF-8 on Windows
void splash();                                 // animated loading screen
void goodbye();                                // closing screen
void drawDashboard(const ParkingLot& lot);     // header, stats, map, activity, menu

std::string ask(const std::string& label);     // prompt + read one line
VehicleType askVehicleType();
void        pause();

void success(const std::string& msg);
void error(const std::string& msg);
void warn(const std::string& msg);
void info(const std::string& msg);

void animateEntry(int slotId);
void animateExit(int slotId);

void showReceipt(const Bill& bill, bool isFinal);
void showVehicle(const ParkingLot& lot, const Slot& slot);
void showFreeSlots(const ParkingLot& lot);

// ---- live game ----
void gameBegin();                              // hide cursor, prepare keyboard
void gameEnd();                                // restore cursor / keyboard
char pollKey();                                // non-blocking key press (lower-case) or 0
void pauseMs(int ms);
void drawGame(const ParkingLot& lot, const GameView& view);
void showShiftReport(const GameView& view);

} // namespace ui
