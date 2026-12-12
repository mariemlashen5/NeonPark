#pragma once
// ParkingLot.h - pure logic of the garage (no printing here).
//
// Data structures used:
//   std::vector         slots of the garage
//   std::unordered_map  plate -> slot index            (O(1) search)
//   std::priority_queue min-heap of free slot indexes  (nearest free slot first)
//   std::queue          waiting line when the garage is full (FIFO)
//   std::stack          activity history               (newest on top)
//   std::unordered_set  plates currently waiting       (duplicate check)

#include <chrono>
#include <queue>
#include <stack>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

enum class VehicleType { Car, SUV, Motorbike };

struct VehicleInfo {
    const char* name;
    const char* shortName;
    double      ratePerHour;
};
VehicleInfo vehicleInfo(VehicleType t);

using Clock = std::chrono::steady_clock;

struct Slot {
    int         id       = 0;
    bool        occupied = false;
    std::string plate;
    VehicleType type     = VehicleType::Car;
    Clock::time_point entry;
};

struct Bill {
    std::string plate;
    VehicleType type    = VehicleType::Car;
    int         slot    = 0;
    long        seconds = 0;
    int         hours   = 0;
    double      rate    = 0;
    double      total   = 0;
};

enum class LogKind { Entry, Exit, Waiting, Promoted };

struct LogEntry {
    LogKind     kind;
    std::string time;
    std::string text;
};

enum class EnterStatus { Parked, Queued, Duplicate, InvalidPlate };

struct EnterOutcome {
    EnterStatus status = EnterStatus::InvalidPlate;
    std::string plate;
    int         slotId        = 0;
    int         queuePosition = 0;
};

struct ExitOutcome {
    bool        found = false;
    Bill        bill;
    bool        promoted = false;       // a waiting car was parked automatically
    int         promotedSlot = 0;
    std::string promotedPlate;
};

std::string currentTime();              // "HH:MM:SS"

class ParkingLot {
public:
    explicit ParkingLot(int totalSlots);

    static std::string normalizePlate(const std::string& raw);
    static bool        validPlate(const std::string& raw);
    static long        secondsParked(const Slot& s);
    static int         billedHours(const Slot& s);

    EnterOutcome enterCar(const std::string& rawPlate, VehicleType type);
    ExitOutcome  exitCar(const std::string& rawPlate);
    bool         computeBill(const std::string& rawPlate, Bill& out) const;
    const Slot*  findCar(const std::string& rawPlate) const;
    int          queuePosition(const std::string& rawPlate) const;   // 0 = not waiting

    const std::vector<Slot>& slots() const { return slots_; }
    std::vector<int>         freeSlotIds() const;
    std::vector<LogEntry>    recentLog(int n) const;

    int    totalSlots()   const { return static_cast<int>(slots_.size()); }
    int    freeCount()    const { return static_cast<int>(freeSlots_.size()); }
    int    usedCount()    const { return totalSlots() - freeCount(); }
    int    waitingCount() const { return static_cast<int>(waiting_.size()); }
    double income()       const { return income_; }

private:
    struct Waiting { std::string plate; VehicleType type; };

    int  parkAt(const std::string& plate, VehicleType type);
    void log(LogKind kind, const std::string& text);

    std::vector<Slot>                                    slots_;
    std::unordered_map<std::string, int>                 index_;
    std::priority_queue<int, std::vector<int>, std::greater<int>> freeSlots_;
    std::queue<Waiting>                                  waiting_;
    std::unordered_set<std::string>                      waitingPlates_;
    std::stack<LogEntry>                                 history_;
    double                                               income_ = 0;
};
