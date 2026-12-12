#include "ParkingLot.h"
#include "Config.h"
#include "Theme.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>

VehicleInfo vehicleInfo(VehicleType t) {
    switch (t) {
        case VehicleType::SUV:       return { "SUV",       "SUV",  15.0 };
        case VehicleType::Motorbike: return { "Motorbike", "BIKE",  5.0 };
        default:                     return { "Car",       "CAR",  10.0 };
    }
}

std::string currentTime() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%H:%M:%S", &tmv);
    return buf;
}

ParkingLot::ParkingLot(int totalSlots) {
    slots_.resize(totalSlots);
    for (int i = 0; i < totalSlots; ++i) {
        slots_[i].id = i + 1;
        freeSlots_.push(i);
    }
}

std::string ParkingLot::normalizePlate(const std::string& raw) {
    std::string out;
    for (char ch : raw) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) out += static_cast<char>(std::toupper(c));
    }
    return out;
}

bool ParkingLot::validPlate(const std::string& raw) {
    std::string p = normalizePlate(raw);
    return p.size() >= 2 && p.size() <= 8;
}

long ParkingLot::secondsParked(const Slot& s) {
    return static_cast<long>(
        std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - s.entry).count());
}

int ParkingLot::billedHours(const Slot& s) {
    double h = std::ceil(static_cast<double>(secondsParked(s)) / config::SECONDS_PER_HOUR);
    return (std::max)(1, static_cast<int>(h));
}

void ParkingLot::log(LogKind kind, const std::string& text) {
    history_.push({ kind, currentTime(), text });
}

int ParkingLot::parkAt(const std::string& plate, VehicleType type) {
    int i = freeSlots_.top();
    freeSlots_.pop();
    Slot& s = slots_[i];
    s.occupied = true;
    s.plate    = plate;
    s.type     = type;
    s.entry    = Clock::now();
    index_[plate] = i;
    return i;
}

EnterOutcome ParkingLot::enterCar(const std::string& rawPlate, VehicleType type) {
    EnterOutcome out;
    out.plate = normalizePlate(rawPlate);

    if (!validPlate(out.plate)) { out.status = EnterStatus::InvalidPlate; return out; }
    if (index_.count(out.plate) || waitingPlates_.count(out.plate)) {
        out.status = EnterStatus::Duplicate;
        return out;
    }

    if (freeSlots_.empty()) {
        waiting_.push({ out.plate, type });
        waitingPlates_.insert(out.plate);
        out.status = EnterStatus::Queued;
        out.queuePosition = waitingCount();
        log(LogKind::Waiting, theme::cat(out.plate, " joined the queue (#", out.queuePosition, ")"));
        return out;
    }

    int i = parkAt(out.plate, type);
    out.status = EnterStatus::Parked;
    out.slotId = slots_[i].id;
    log(LogKind::Entry, theme::cat(out.plate, " parked in #", theme::pad2(out.slotId)));
    return out;
}

bool ParkingLot::computeBill(const std::string& rawPlate, Bill& out) const {
    auto it = index_.find(normalizePlate(rawPlate));
    if (it == index_.end()) return false;
    const Slot& s = slots_[it->second];
    out.plate   = s.plate;
    out.type    = s.type;
    out.slot    = s.id;
    out.seconds = secondsParked(s);
    out.hours   = billedHours(s);
    out.rate    = vehicleInfo(s.type).ratePerHour;
    out.total   = out.hours * out.rate;
    return true;
}

ExitOutcome ParkingLot::exitCar(const std::string& rawPlate) {
    ExitOutcome out;
    const std::string plate = normalizePlate(rawPlate);
    if (!computeBill(plate, out.bill)) return out;
    out.found = true;
    income_ += out.bill.total;

    int i = index_[plate];
    index_.erase(plate);
    slots_[i].occupied = false;
    slots_[i].plate.clear();
    freeSlots_.push(i);
    log(LogKind::Exit, theme::cat(plate, " left #", theme::pad2(slots_[i].id),
                                  " - paid ", theme::money(out.bill.total)));

    if (!waiting_.empty()) {                    // first waiting car gets the free slot
        Waiting w = waiting_.front();
        waiting_.pop();
        waitingPlates_.erase(w.plate);
        int j = parkAt(w.plate, w.type);
        out.promoted      = true;
        out.promotedSlot  = slots_[j].id;
        out.promotedPlate = w.plate;
        log(LogKind::Promoted, theme::cat(w.plate, " left the queue -> #", theme::pad2(slots_[j].id)));
    }
    return out;
}

const Slot* ParkingLot::findCar(const std::string& rawPlate) const {
    auto it = index_.find(normalizePlate(rawPlate));
    return it == index_.end() ? nullptr : &slots_[it->second];
}

int ParkingLot::queuePosition(const std::string& rawPlate) const {
    const std::string plate = normalizePlate(rawPlate);
    std::queue<Waiting> copy = waiting_;
    int pos = 1;
    while (!copy.empty()) {
        if (copy.front().plate == plate) return pos;
        copy.pop();
        ++pos;
    }
    return 0;
}

std::vector<int> ParkingLot::freeSlotIds() const {
    auto copy = freeSlots_;
    std::vector<int> ids;
    while (!copy.empty()) { ids.push_back(slots_[copy.top()].id); copy.pop(); }
    return ids;
}

std::vector<LogEntry> ParkingLot::recentLog(int n) const {
    auto copy = history_;
    std::vector<LogEntry> v;
    while (!copy.empty() && static_cast<int>(v.size()) < n) { v.push_back(copy.top()); copy.pop(); }
    return v;
}
