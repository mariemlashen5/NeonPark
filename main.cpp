// main.cpp - program flow: show dashboard, read a command, run it.

#include <iostream>
#include <string>

#include "Config.h"
#include "Game.h"
#include "ParkingLot.h"
#include "Theme.h"
#include "UI.h"

namespace {

void handleEnter(ParkingLot& lot) {
    const std::string plate = ui::ask("Plate number (letters/digits, e.g. ABC1234)");
    if (!ParkingLot::validPlate(plate)) {
        ui::error("Invalid plate. Use 2 to 8 letters or digits.");
        return;
    }
    const VehicleType type = ui::askVehicleType();
    const EnterOutcome r = lot.enterCar(plate, type);
    std::cout << "\n";

    switch (r.status) {
        case EnterStatus::Parked:
            ui::animateEntry(r.slotId);
            ui::success(r.plate + " parked in slot #" + theme::pad2(r.slotId) + ".");
            break;
        case EnterStatus::Queued:
            ui::warn("Garage is full. " + r.plate + " joined the waiting queue (position " +
                     std::to_string(r.queuePosition) + ").");
            break;
        case EnterStatus::Duplicate:
            ui::error("This vehicle is already inside (or waiting in the queue).");
            break;
        case EnterStatus::InvalidPlate:
            ui::error("Invalid plate.");
            break;
    }
}

void handleExit(ParkingLot& lot) {
    const std::string plate = ui::ask("Plate number");
    const ExitOutcome r = lot.exitCar(plate);
    std::cout << "\n";
    if (!r.found) {
        ui::error("Vehicle not found in the garage.");
        return;
    }
    ui::animateExit(r.bill.slot);
    ui::showReceipt(r.bill, true);
    if (r.promoted)
        ui::info("Waiting vehicle " + r.promotedPlate + " was parked in slot #" +
                 theme::pad2(r.promotedSlot) + ".");
}

void handleFree(const ParkingLot& lot) { ui::showFreeSlots(lot); }

void handleSearch(const ParkingLot& lot) {
    const std::string plate = ui::ask("Plate number");
    std::cout << "\n";
    if (const Slot* s = lot.findCar(plate)) {
        ui::showVehicle(lot, *s);
    } else if (int pos = lot.queuePosition(plate)) {
        ui::warn("This vehicle is waiting in the queue (position " + std::to_string(pos) + ").");
    } else {
        ui::error("Vehicle not found.");
    }
}

void handleBill(const ParkingLot& lot) {
    const std::string plate = ui::ask("Plate number");
    std::cout << "\n";
    Bill b;
    if (lot.computeBill(plate, b)) ui::showReceipt(b, false);
    else                           ui::error("Vehicle not found in the garage.");
}

} // namespace

int main() {
    ui::init();
    ui::splash();

    ParkingLot lot(config::TOTAL_SLOTS);

    bool running = true;
    while (running) {
        ui::drawDashboard(lot);
        const std::string choice = ui::ask("Select an option (1-7)");
        std::cout << "\n";

        if      (choice == "1") handleEnter(lot);
        else if (choice == "2") handleExit(lot);
        else if (choice == "3") handleFree(lot);
        else if (choice == "4") handleSearch(lot);
        else if (choice == "5") handleBill(lot);
        else if (choice == "6") { running = false; continue; }
        else if (choice == "7") { runGame(); continue; }
        else ui::error("Invalid option - please choose a number from 1 to 7.");

        ui::pause();
    }

    ui::goodbye();
    return 0;
}
