#include "Game.h"

#include <algorithm>
#include <cmath>

#include "Config.h"
#include "Theme.h"
#include "UI.h"

namespace {

const double TICK_SEC = config::GAME_TICK_MS / 1000.0;

const std::vector<std::string>& bubbleLines(Mood m) {
    static const std::vector<std::string> sleeping = {
        "Zzz... zzz...", "Zzz... five more minutes...", "*snooore*",
        "Zzz... tea... zzz...", "Mmm... habibi... zzz..." };
    static const std::vector<std::string> dozing = {
        "Hmm? Who's there?", "...park anywhere, ya3ni.", "Pay at the box... zzz...",
        "Is it lunch yet?" };
    static const std::vector<std::string> angry = {
        "WHO WOKE ME UP?!", "Do I LOOK like I'm working?!", "Not my problem, habibi!",
        "Ma3lesh, but GO AWAY!", "I was IN THE MIDDLE of a nap!" };
    static const std::vector<std::string> furious = {
        "THE GARAGE IS FULL! GO HOME!!", "WAIT IN LINE OR WALK!", "STOP HONKING!!!",
        "EVERYONE OUT! I'M ON BREAK!" };
    switch (m) {
        case Mood::Sleeping: return sleeping;
        case Mood::Dozing:   return dozing;
        case Mood::Angry:    return angry;
        default:             return furious;
    }
}

} // namespace

GameSim::GameSim(ParkingLot& lot)
    : lot_(lot),
      rng_(static_cast<unsigned>(Clock::now().time_since_epoch().count())),
      start_(Clock::now()) {
    bubble_ = pickBubble(Mood::Sleeping);
    pushFeed(FeedKind::Noura, std::string(config::ATTENDANT_NAME) + " sits down. Shift started.");
}

double GameSim::elapsed() const {
    return std::chrono::duration<double>(Clock::now() - start_).count();
}
int    GameSim::rint(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng_); }
double GameSim::rreal()            { return std::uniform_real_distribution<double>(0.0, 1.0)(rng_); }

bool GameSim::finished() const { return elapsed() >= config::GAME_SHIFT_SECONDS; }

void GameSim::pushFeed(FeedKind kind, const std::string& text) {
    feed_.push_back({ kind, currentTime(), text });
    if (feed_.size() > 40) feed_.erase(feed_.begin());
}

std::string GameSim::pickBubble(Mood m) {
    const auto& v = bubbleLines(m);
    return v[rint(0, static_cast<int>(v.size()) - 1)];
}

std::string GameSim::makePlate() {
    static const char* L = "ABCDEFGHJKLMNPRSTUVXYZ";
    std::string p;
    for (int i = 0; i < 3; ++i) p += L[rint(0, 21)];
    for (int i = 0; i < 3; ++i) p += static_cast<char>('0' + rint(0, 9));
    return p;
}

VehicleType GameSim::pickType() {
    const int r = rint(1, 100);
    if (r <= 60) return VehicleType::Car;
    if (r <= 85) return VehicleType::SUV;
    return VehicleType::Motorbike;
}

void GameSim::assignStay(const std::string& plate, VehicleType type) {
    int sec = 0;
    switch (type) {
        case VehicleType::Motorbike: sec = rint(6, 16);  break;
        case VehicleType::SUV:       sec = rint(12, 34); break;
        default:                     sec = rint(8, 30);  break;
    }
    leaveAt_[plate] = Clock::now() + std::chrono::seconds(sec);
}

void GameSim::spawnCar() {
    const std::string plate = makePlate();
    const VehicleType type  = pickType();
    const EnterOutcome r    = lot_.enterCar(plate, type);

    if (r.status == EnterStatus::Parked) {
        assignStay(plate, type);
        pushFeed(FeedKind::Arrive, theme::cat(plate, " (", vehicleInfo(type).name,
                                               ") parked in #", theme::pad2(r.slotId)));
        if (mood_ == Mood::Sleeping && rreal() < 0.30) grump_ += 10;   // engine noise
    } else if (r.status == EnterStatus::Queued) {
        pushFeed(FeedKind::Queue, theme::cat(plate, " is waiting - queue: ", lot_.waitingCount()));
        grump_ += 22;
    }
}

void GameSim::processDepartures() {
    const auto now = Clock::now();
    std::vector<std::string> due;
    for (const auto& kv : leaveAt_)
        if (kv.second <= now) due.push_back(kv.first);

    for (const auto& plate : due) {
        leaveAt_.erase(plate);
        const ExitOutcome r = lot_.exitCar(plate);
        if (!r.found) continue;
        ++stats_.served;
        if (mood_ == Mood::Sleeping || mood_ == Mood::Dozing) stats_.earnedAsleep += r.bill.total;
        pushFeed(FeedKind::Pay, theme::cat(plate, " paid ", theme::money(r.bill.total), " ",
                                            config::CURRENCY, " and left #", theme::pad2(r.bill.slot)));
        if (r.promoted) {
            if (const Slot* s = lot_.findCar(r.promotedPlate)) assignStay(r.promotedPlate, s->type);
            pushFeed(FeedKind::Arrive, theme::cat(r.promotedPlate, " left the queue -> #",
                                                   theme::pad2(r.promotedSlot)));
        }
    }
}

void GameSim::processArrivals() {
    const double t = elapsed();
    // traffic comes in waves: quiet -> rush -> quiet (period 60 s)
    double rate = 0.12 + 0.95 * (0.5 + 0.5 * std::sin(6.2831853 * t / 60.0 - 1.5707963));
    if (rushTicks_ > 0) rate *= 2.2;
    if (rreal() < (std::min)(0.95, rate * TICK_SEC)) spawnCar();
}

void GameSim::processHonks() {
    if (lot_.waitingCount() > 0 && rreal() < 0.30) {
        ++stats_.honks;
        grump_ += 12;
        pushFeed(FeedKind::Honk, theme::cat("BEEP BEEP! ", lot_.waitingCount(), " car(s) waiting"));
    }
}

void GameSim::updateMood() {
    grump_ = (std::max)(0, (std::min)(100, grump_));
    const Mood m = grump_ < 20 ? Mood::Sleeping
                 : grump_ < 45 ? Mood::Dozing
                 : grump_ < 75 ? Mood::Angry : Mood::Furious;

    if (m != mood_) {
        if (m == Mood::Sleeping) {
            ++stats_.naps;
            pushFeed(FeedKind::Noura, std::string(config::ATTENDANT_NAME) + " fell asleep again.");
        } else if (mood_ == Mood::Sleeping) {
            pushFeed(FeedKind::Noura, static_cast<int>(m) >= static_cast<int>(Mood::Angry)
                         ? std::string(config::ATTENDANT_NAME) + " woke up ANGRY!"
                         : std::string(config::ATTENDANT_NAME) + " opens one eye...");
        }
        mood_ = m;
        bubble_ = pickBubble(m);
        bubbleAge_ = 0;
    } else if (++bubbleAge_ >= 8) {
        bubble_ = pickBubble(m);
        bubbleAge_ = 0;
    }
}

void GameSim::step() {
    ++tick_;
    ++stats_.ticks;
    processDepartures();
    processArrivals();
    processHonks();
    grump_ -= 2;                                  // she calms down slowly
    updateMood();
    if (mood_ == Mood::Sleeping) ++stats_.asleepTicks;
    if (rushTicks_ > 0) --rushTicks_;
    stats_.maxQueue = (std::max)(stats_.maxQueue, lot_.waitingCount());
}

void GameSim::poke() {
    grump_ += 45;
    ++stats_.pokes;
    pushFeed(FeedKind::Noura, "You poked Noura. Big mistake.");
    updateMood();
    bubble_ = pickBubble(mood_);
    bubbleAge_ = 0;
}

void GameSim::rushHour() {
    rushTicks_ = 40;
    pushFeed(FeedKind::Noura, "RUSH HOUR! Cars everywhere!");
    for (int i = 0; i < 4; ++i) spawnCar();
    grump_ += 10;
    updateMood();
}

GameView GameSim::view() const {
    GameView v;
    v.mood        = mood_;
    v.grumpiness  = grump_;
    v.bubble      = bubble_;
    v.tick        = tick_;
    v.rush        = rushTicks_ > 0;
    v.secondsLeft = (std::max)(0, config::GAME_SHIFT_SECONDS - static_cast<int>(elapsed()));
    v.income      = lot_.income();
    v.stats       = stats_;
    for (int i = static_cast<int>(feed_.size()) - 1; i >= 0 && v.feed.size() < 3; --i)
        v.feed.push_back(feed_[i]);
    return v;
}

// ---------------------------------------------------------------------------
void runGame() {
    ParkingLot lot(config::TOTAL_SLOTS);           // a fresh garage for every shift
    GameSim sim(lot);

    ui::gameBegin();
    bool quit = false;
    while (!quit && !sim.finished()) {
        ui::drawGame(lot, sim.view());
        const auto until = Clock::now() + std::chrono::milliseconds(config::GAME_TICK_MS);
        while (Clock::now() < until) {
            const char k = ui::pollKey();
            if (k == 'q') { quit = true; break; }
            if (k == 'p') { sim.poke();      ui::drawGame(lot, sim.view()); }
            if (k == 'r') { sim.rushHour();  ui::drawGame(lot, sim.view()); }
            ui::pauseMs(20);
        }
        if (!quit) sim.step();
    }
    ui::gameEnd();
    ui::showShiftReport(sim.view());
    ui::pause();
}
