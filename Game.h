#pragma once
// Game.h - the live game: cars arrive, park, pay and leave by themselves while
// the attendant (Noura Khaled) sleeps on her chair and gets grumpy.

#include <chrono>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "ParkingLot.h"

enum class Mood { Sleeping, Dozing, Angry, Furious };
enum class FeedKind { Arrive, Pay, Queue, Honk, Noura };

struct FeedItem {
    FeedKind    kind;
    std::string time;
    std::string text;
};

struct GameStats {
    int    served = 0, honks = 0, naps = 0, pokes = 0, maxQueue = 0;
    int    ticks = 0, asleepTicks = 0;
    double earnedAsleep = 0;                 // money collected while Noura was asleep
};

// everything the screen needs to draw one frame
struct GameView {
    Mood        mood        = Mood::Sleeping;
    int         grumpiness  = 0;             // 0..100
    std::string bubble;
    int         tick        = 0;
    bool        rush        = false;
    int         secondsLeft = 0;
    double      income      = 0;
    GameStats   stats;
    std::vector<FeedItem> feed;              // newest first (max 3)
};

class GameSim {
public:
    explicit GameSim(ParkingLot& lot);

    void     step();                         // advance the game by one tick
    void     poke();                         // player pokes Noura
    void     rushHour();                     // burst of arrivals
    bool     finished() const;
    GameView view() const;

private:
    double elapsed() const;
    int    rint(int a, int b);
    double rreal();
    std::string makePlate();
    VehicleType pickType();
    void   assignStay(const std::string& plate, VehicleType type);
    void   spawnCar();
    void   processDepartures();
    void   processArrivals();
    void   processHonks();
    void   updateMood();
    void   pushFeed(FeedKind kind, const std::string& text);
    std::string pickBubble(Mood m);

    ParkingLot&        lot_;
    std::mt19937       rng_;
    Clock::time_point  start_;
    std::unordered_map<std::string, Clock::time_point> leaveAt_;
    std::vector<FeedItem> feed_;
    GameStats          stats_;
    Mood               mood_      = Mood::Sleeping;
    int                grump_     = 0;
    int                tick_      = 0;
    int                bubbleAge_ = 0;
    int                rushTicks_ = 0;
    std::string        bubble_;
};

void runGame();                              // full game loop: play one shift + report
