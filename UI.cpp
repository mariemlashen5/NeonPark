#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <conio.h>
#else
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "UI.h"
#include "Config.h"
#include "Theme.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <streambuf>
#include <thread>
#include <vector>

using namespace theme;
using std::cout;
using std::string;

namespace {

constexpr int W          = 74;      // total width of the main panels
constexpr int INNER      = W - 2;
constexpr int CARD_INNER = 11;      // inner width of one parking-slot card

const Color PURPLE_C{167, 139, 250};
const Color PINK_C{244, 114, 182};
const Color CYAN_C{34, 211, 238};

constexpr const char* CAR_R = "[\xE2\x97\x8F=\xE2\x97\x8F]\xE2\x96\xBA";   // [o=o]>
constexpr const char* CAR_L = "\xE2\x97\x84[\xE2\x97\x8F=\xE2\x97\x8F]";   // <[o=o]

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

void clearScreen() { cout << "\033[2J\033[3J\033[H" << std::flush; }

// ---------- horizontal centering ----------
// A stream buffer that puts N spaces at the start of every printed line, so the
// whole interface sits in the middle of a wide (full-screen) console.
class MarginBuf : public std::streambuf {
public:
    explicit MarginBuf(std::streambuf* target) : out_(target) {}
    void setMargin(int m) { margin_ = m < 0 ? 0 : m; }

protected:
    int overflow(int ch) override {
        if (ch == EOF) return 0;
        const char c = static_cast<char>(ch);
        if (inEsc_) {                                   // inside an ANSI escape sequence
            out_->sputc(c);
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                inEsc_ = false;
                if (c == 'H') atLineStart_ = true;      // cursor moved home
            }
            return ch;
        }
        if (c == '\n' || c == '\r') { out_->sputc(c); atLineStart_ = true; return ch; }
        if (atLineStart_) {
            for (int i = 0; i < margin_; ++i) out_->sputc(' ');
            atLineStart_ = false;
        }
        if (c == '\033') inEsc_ = true;
        out_->sputc(c);
        return ch;
    }
    int sync() override { return out_->pubsync(); }

private:
    std::streambuf* out_;
    int  margin_      = 0;
    bool atLineStart_ = true;
    bool inEsc_       = false;
};

MarginBuf* g_margin = nullptr;

#ifdef _WIN32
bool consoleSize(int& cols, int& rows) {
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) return false;
    cols = info.srWindow.Right  - info.srWindow.Left + 1;
    rows = info.srWindow.Bottom - info.srWindow.Top  + 1;
    return true;
}

void sendChord(WORD mod, WORD key) {
    keybd_event(static_cast<BYTE>(mod), 0, 0, 0);
    keybd_event(static_cast<BYTE>(key), 0, 0, 0);
    keybd_event(static_cast<BYTE>(key), 0, KEYEVENTF_KEYUP, 0);
    keybd_event(static_cast<BYTE>(mod), 0, KEYEVENTF_KEYUP, 0);
}

// Full screen (Alt+Enter), then make the font bigger step by step while the whole
// interface (about 82 x 40 characters) still fits on the screen.
void fitToScreen() {
    Sleep(300);
    sendChord(VK_MENU, VK_RETURN);
    Sleep(900);
    int pc = 0, pr = 0;
    consoleSize(pc, pr);
    for (int i = 0; i < 24; ++i) {
        sendChord(VK_CONTROL, VK_OEM_PLUS);             // Ctrl + "="  -> bigger font
        Sleep(350);
        int c = 0, r = 0;
        if (!consoleSize(c, r)) break;
        if (c == pc && r == pr) break;                  // terminal does not support zoom
        if (c < 82 || r < 40) {                         // too big now -> step back once
            sendChord(VK_CONTROL, VK_OEM_MINUS);
            Sleep(350);
            break;
        }
        pc = c; pr = r;
    }
}
#endif

void refreshMargin() {
    if (!g_margin) return;
    int margin = 0;
#ifdef _WIN32
    int cols = 0, rows = 0;
    if (consoleSize(cols, rows) && cols > W) margin = (cols - W) / 2;
#endif
    g_margin->setMargin(margin);
}


// ---------- panel building blocks ----------
string panelTop(int width, const string& title, const char* accent) {
    const int inner = width - 2;
    if (title.empty())
        return cat(C_BORDER, G_TL, repeat(G_H, inner), G_TR, S_RESET);
    return cat(C_BORDER, G_TL, G_H, " ", accent, S_BOLD, title, S_RESET, C_BORDER, " ",
               repeat(G_H, inner - 3 - static_cast<int>(title.size())), G_TR, S_RESET);
}

string panelBottom(int width) {
    return cat(C_BORDER, G_BL, repeat(G_H, width - 2), G_BR, S_RESET);
}

string panelRow(int width, const string& content) {
    return cat(C_BORDER, G_V, S_RESET, padRight(content, width - 2), C_BORDER, G_V, S_RESET);
}

string panelDivider(int width, const char* glyph) {
    return cat(C_BORDER, G_TEE_L, repeat(glyph, width - 2), G_TEE_R, S_RESET);
}

string kv(int width, const string& key, const string& value) {
    return panelRow(width, cat(" ", C_MUTED, padRight(key, 12), S_RESET, C_TEXT, value, S_RESET));
}

string gradientRule(int n, Color a, Color b) {
    std::ostringstream os;
    for (int i = 0; i < n; ++i) {
        double t = n > 1 ? static_cast<double>(i) / (n - 1) : 0.0;
        os << fgc(lerp(a, b, t)) << G_HEAVY;
    }
    os << S_RESET;
    return os.str();
}

// ---------- dashboard pieces ----------
string headerLine(const string& subtitle, const string& right) {
    string left = cat(" ", C_PINK, G_DIAMND, " ", S_RESET, S_BOLD,
                      gradientText(config::APP_NAME, PURPLE_C, PINK_C), S_RESET,
                      C_MUTED, "   ", subtitle, S_RESET);
    int gap = W - visibleLen(left) - visibleLen(right);
    return cat(left, string((std::max)(1, gap), ' '), right);
}

string statChip(const string& label, const string& value, const char* color) {
    return cat(C_MUTED, label, S_RESET, "  ", color, S_BOLD, value, S_RESET);
}

string loadBar(int used, int total, int width) {
    int filled = total > 0 ? (used * width + total / 2) / total : 0;
    std::ostringstream os;
    for (int i = 0; i < width; ++i) {
        if (i < filled)
            os << fgc(heat(width > 1 ? static_cast<double>(i) / (width - 1) : 0.0)) << G_FULL;
        else
            os << C_BORDER << G_SHADE;
    }
    os << S_RESET;
    return os.str();
}

// one parking slot = 3 lines
std::array<string, 3> slotCard(const Slot& s) {
    const string tag = cat(" #", pad2(s.id), " ");          // 5 columns
    if (!s.occupied) {
        const char* d = C_GREEN_DIM;
        return {
            cat(d, G_TL, S_BOLD, tag, S_RESET, d, repeat(G_H, CARD_INNER - 5), G_TR, S_RESET),
            cat(d, G_V, S_RESET, BG_FREE, C_GREEN, center("FREE", CARD_INNER), S_RESET, d, G_V, S_RESET),
            cat(d, G_BL, repeat(G_H, CARD_INNER), G_BR, S_RESET)
        };
    }
    const int h = ParkingLot::billedHours(s);
    const char* acc = h <= 1 ? C_CYAN : (h == 2 ? C_PURPLE : C_PINK);
    const string type = cat(" ", vehicleInfo(s.type).shortName, " ");
    const string hrs  = cat(" ", h, "h ");
    const int left  = (CARD_INNER - static_cast<int>(hrs.size())) / 2;
    const int right = CARD_INNER - static_cast<int>(hrs.size()) - left;
    return {
        cat(acc, G_TL, S_BOLD, tag, S_RESET, acc,
            repeat(G_H, CARD_INNER - 5 - static_cast<int>(type.size())),
            S_BOLD, type, S_RESET, acc, G_TR, S_RESET),
        cat(acc, G_V, S_RESET, BG_CARD, S_BOLD, C_TEXT, center(s.plate, CARD_INNER), S_RESET, acc, G_V, S_RESET),
        cat(acc, G_BL, repeat(G_H, left), S_RESET, C_MUTED, hrs, S_RESET, acc, repeat(G_H, right), G_BR, S_RESET)
    };
}

string menuItem(int n, const string& label) {
    return cat(BG_BADGE, S_BOLD, " ", n, " ", S_RESET, " ", C_TEXT, label, S_RESET);
}

void message(const char* color, const string& msg) {
    cout << "  " << color << G_BULLET << " " << S_RESET << C_TEXT << msg << S_RESET << "\n";
}

string barcode(const string& seed) {
    static const char* g[4] = { " ", "\xE2\x96\x8F", "\xE2\x96\x8C", "\xE2\x96\x88" };
    string r;
    for (int i = 0; i < 34; ++i) {
        unsigned c = static_cast<unsigned char>(seed[i % seed.size()]);
        r += g[(c * (i + 3) + i / 2) % 4];
    }
    return r;
}

// ---------- reusable screen parts ----------
void printOverview(const ParkingLot& lot) {
    const int total = lot.totalSlots(), used = lot.usedCount();
    const int pct = total > 0 ? used * 100 / total : 0;
    cout << panelTop(W, "OVERVIEW", C_CYAN) << "\n";
    cout << panelRow(W, cat(" ",
            statChip("FREE",   std::to_string(lot.freeCount()),    C_GREEN), "     ",
            statChip("USED",   std::to_string(used),               C_RED),   "     ",
            statChip("QUEUE",  std::to_string(lot.waitingCount()), C_AMBER), "     ",
            statChip("INCOME", cat(money(lot.income()), " ", config::CURRENCY), C_CYAN))) << "\n";
    cout << panelRow(W, cat(" ", C_MUTED, "LOAD ", S_RESET, loadBar(used, total, 36), "  ",
            fgc(heat(pct / 100.0)), S_BOLD, pct, "%", S_RESET,
            C_MUTED, "   ", used, "/", total, " slots", S_RESET)) << "\n";
    cout << panelBottom(W) << "\n";
}

void printMap(const ParkingLot& lot) {
    cout << panelTop(W, "PARKING MAP", C_PURPLE) << "\n";
    const auto& slots = lot.slots();
    const int n = static_cast<int>(slots.size());
    for (int start = 0; start < n; start += config::SLOTS_PER_ROW) {
        std::array<string, 3> lines;
        for (int k = 0; k < config::SLOTS_PER_ROW && start + k < n; ++k) {
            auto c = slotCard(slots[start + k]);
            for (int j = 0; j < 3; ++j) lines[j] += (k ? " " : "") + c[j];
        }
        const int lead = (std::max)(0, (INNER - visibleLen(lines[0])) / 2);
        for (int j = 0; j < 3; ++j) cout << panelRow(W, string(lead, ' ') + lines[j]) << "\n";
    }
    cout << panelBottom(W) << "\n";
}

string mmss(int sec) { return cat(pad2(sec / 60), ":", pad2(sec % 60)); }

const char* moodColor(Mood m) {
    switch (m) {
        case Mood::Sleeping: return C_PURPLE;
        case Mood::Dozing:   return C_AMBER;
        default:             return C_RED;
    }
}

string moodState(Mood m) {
    switch (m) {
        case Mood::Sleeping: return "SLEEPING  (do not disturb)";
        case Mood::Dozing:   return "HALF AWAKE  (grumpy)";
        case Mood::Angry:    return "ANGRY  (do not talk to her)";
        default:             return "FURIOUS  (run!)";
    }
}

// Noura on her chair - 6 lines, 15 columns each
std::array<string, 6> nouraArt(Mood m) {
    const char* eyes  = "- -";
    const char* mouth = " ~ ";
    switch (m) {
        case Mood::Sleeping: eyes = "- -"; mouth = " ~ "; break;
        case Mood::Dozing:   eyes = "o -"; mouth = " _ "; break;
        case Mood::Angry:    eyes = "> <"; mouth = "###"; break;
        case Mood::Furious:  eyes = "@ @"; mouth = "WWW"; break;
    }
    const bool armsUp = (m == Mood::Angry || m == Mood::Furious);
    return {
        padRight("    .-----.", 15),
        padRight(cat("   /  ", eyes, "  \\"), 15),
        padRight(cat("   |  ", mouth, "  |"), 15),
        padRight("    '-._.-'", 15),
        padRight(armsUp ? "  \\_| NK |_/" : "   /| NK |\\", 15),
        padRight("  [_|_____|_]", 15)
    };
}

string zzzRow(const GameView& v) {
    string frame;
    switch (v.mood) {
        case Mood::Sleeping: { static const char* f[4] = { "z", "z Z", "z Z Z", "Z Z" };
                               frame = cat(C_PURPLE, S_BOLD, f[v.tick % 4], S_RESET); break; }
        case Mood::Dozing:   frame = cat(C_AMBER, S_BOLD, v.tick % 2 ? "?" : "? ?", S_RESET); break;
        case Mood::Angry:    frame = cat(C_RED, S_BOLD, v.tick % 2 ? "#!@%" : "%@!#", S_RESET); break;
        default:             frame = cat(C_RED, S_BOLD, v.tick % 2 ? "!!#@%!" : "#@!!%#", S_RESET); break;
    }
    return padRight(cat(string(13, ' '), frame), 17);
}

void printNoura(const GameView& v) {
    const Mood m = v.mood;
    const char* col = moodColor(m);
    const bool furious = (m == Mood::Furious);
    const bool jitter  = (m == Mood::Angry || m == Mood::Furious) && (v.tick % 2 == 0);
    const auto art = nouraArt(m);

    auto left = [&](int i) {
        const string a = jitter ? cat(" ", art[i], " ") : cat("  ", art[i]);
        return cat(col, furious ? S_BOLD : "", a, S_RESET);
    };

    // speech bubble (thought bubble when she is asleep)
    const bool thought = (m == Mood::Sleeping);
    const string text = v.bubble.substr(0, 34);
    const string bTop = cat(col, thought ? " " : ".", repeat("-", 36), thought ? " " : ".", S_RESET);
    const string bMid = cat(col, thought ? "( " : "| ", S_RESET, S_BOLD, C_TEXT, padRight(text, 34),
                            S_RESET, col, thought ? " )" : " |", S_RESET);
    const string bBot = bTop;

    const string sign1 = cat(C_MUTED, "NAME   ", S_RESET, C_TEXT, config::ATTENDANT_NAME, S_RESET);
    const string sign2 = cat(C_MUTED, "POST   ", S_RESET, C_TEXT, "Parking Attendant (allegedly)", S_RESET);
    const string sign3 = cat(C_MUTED, "STATE  ", S_RESET, col, S_BOLD, moodState(m), S_RESET);

    cout << panelTop(W, cat("ATTENDANT - ", config::ATTENDANT_NAME), col) << "\n";
    cout << panelRow(W, zzzRow(v)) << "\n";
    cout << panelRow(W, cat(left(0), "  ", bTop)) << "\n";
    cout << panelRow(W, cat(left(1), "  ", bMid)) << "\n";
    cout << panelRow(W, cat(left(2), "  ", bBot)) << "\n";
    cout << panelRow(W, cat(left(3), "  ", sign1)) << "\n";
    cout << panelRow(W, cat(left(4), "  ", sign2)) << "\n";
    cout << panelRow(W, cat(left(5), "  ", sign3)) << "\n";
    cout << panelRow(W, cat(" ", C_MUTED, "GRUMPY ", S_RESET, loadBar(v.grumpiness, 100, 24), "  ",
                            fgc(heat(v.grumpiness / 100.0)), S_BOLD, v.grumpiness, "%", S_RESET,
                            "   ", C_MUTED, "Naps ", S_RESET, C_TEXT, v.stats.naps, S_RESET,
                            "   ", C_MUTED, "Honks ", S_RESET, C_TEXT, v.stats.honks, S_RESET,
                            "   ", C_MUTED, "Pokes ", S_RESET, C_TEXT, v.stats.pokes, S_RESET)) << "\n";
    cout << panelBottom(W) << "\n";
}

void printFeed(const GameView& v) {
    cout << panelTop(W, v.rush ? "LIVE FEED  - RUSH HOUR!" : "LIVE FEED", v.rush ? C_PINK : C_CYAN) << "\n";
    for (int i = 0; i < 3; ++i) {
        if (i < static_cast<int>(v.feed.size())) {
            const FeedItem& f = v.feed[i];
            const char* c = f.kind == FeedKind::Arrive ? C_GREEN
                          : f.kind == FeedKind::Pay    ? C_CYAN
                          : f.kind == FeedKind::Queue  ? C_AMBER
                          : f.kind == FeedKind::Honk   ? C_RED : C_PINK;
            cout << panelRow(W, cat(" ", C_MUTED, f.time, S_RESET, "  ", c, G_BULLET, S_RESET,
                                    " ", C_TEXT, f.text, S_RESET)) << "\n";
        } else {
            cout << panelRow(W, "") << "\n";
        }
    }
    cout << panelBottom(W) << "\n";
}

} // namespace

namespace ui {

void init() {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | 0x0004);  // virtual terminal (colours)
    SetConsoleOutputCP(65001);                                        // UTF-8 output
    SetConsoleTitleA("NEON PARK - Smart Garage Manager");
    if (config::AUTO_FULLSCREEN) fitToScreen();
#endif
    g_margin = new MarginBuf(cout.rdbuf());     // intentionally never deleted
    cout.rdbuf(g_margin);
    refreshMargin();
}

void splash() {
    refreshMargin();
    static const char* logo[5] = {
        R"ART( ____   _    ____  _  __)ART",
        R"ART(|  _ \ / \  |  _ \| |/ /)ART",
        R"ART(| |_) / _ \ | |_) | ' / )ART",
        R"ART(|  __/ ___ \|  _ <| . \ )ART",
        R"ART(|_| /_/   \_\_| \_\_|\_\)ART"
    };
    clearScreen();
    cout << "\n\n\n";
    for (int i = 0; i < 5; ++i)
        cout << string(24, ' ') << fgc(lerp(PURPLE_C, PINK_C, i / 4.0)) << S_BOLD << logo[i] << S_RESET << "\n";
    cout << "\n" << center(cat(C_MUTED, "S M A R T   G A R A G E   M A N A G E R", S_RESET), W) << "\n\n";

    cout << "\033[?25l";
    const int BAR = 40;
    for (int i = 0; i <= BAR; ++i) {
        std::ostringstream bar;
        for (int j = 0; j < BAR; ++j) {
            if (j < i) bar << fgc(lerp(PURPLE_C, CYAN_C, j / (BAR - 1.0))) << G_FULL;
            else       bar << C_BORDER << G_SHADE;
        }
        cout << "\r" << string(16, ' ') << C_MUTED << "Loading " << S_RESET << bar.str() << S_RESET
             << " " << C_TEXT << (i * 100 / BAR) << "% " << S_RESET << std::flush;
        sleepMs(30);
    }
    sleepMs(250);
    cout << "\033[?25h";
}

void goodbye() {
    refreshMargin();
    clearScreen();
    cout << "\n\n\n"
         << center(gradientText("THANKS FOR PLAYING NEON PARK", PURPLE_C, PINK_C), W) << "\n"
         << center(cat(C_MUTED, "See you next time!", S_RESET), W) << "\n\n";
}

void drawDashboard(const ParkingLot& lot) {
    refreshMargin();
    clearScreen();
    cout << headerLine("Smart Garage Manager", cat(C_MUTED, currentTime(), " ", S_RESET)) << "\n"
         << gradientRule(W, PURPLE_C, PINK_C) << "\n";
    printOverview(lot);
    printMap(lot);

    // ---- activity (always 3 rows so the layout never jumps) ----
    cout << panelTop(W, "ACTIVITY", C_AMBER) << "\n";
    auto log = lot.recentLog(3);
    for (int i = 0; i < 3; ++i) {
        if (i < static_cast<int>(log.size())) {
            const LogEntry& e = log[i];
            const char* col = e.kind == LogKind::Entry   ? C_GREEN
                            : e.kind == LogKind::Exit    ? C_CYAN
                            : e.kind == LogKind::Waiting ? C_AMBER : C_PURPLE;
            cout << panelRow(W, cat(" ", C_MUTED, e.time, S_RESET, "  ", col, G_BULLET, S_RESET,
                                    " ", C_TEXT, e.text, S_RESET)) << "\n";
        } else if (i == 0) {
            cout << panelRow(W, cat(" ", C_MUTED, "No activity yet - park your first vehicle!", S_RESET)) << "\n";
        } else {
            cout << panelRow(W, "") << "\n";
        }
    }
    cout << panelBottom(W) << "\n";

    // ---- menu ----
    cout << panelTop(W, "COMMANDS", C_PINK) << "\n";
    const char* left[3]  = { "Park a vehicle", "Release & pay", "Free slots" };
    const char* right[3] = { "Find a vehicle", "Live bill",     "Quit" };
    for (int i = 0; i < 3; ++i)
        cout << panelRow(W, cat(" ", padRight(menuItem(i + 1, left[i]), 34), menuItem(i + 4, right[i]))) << "\n";
    cout << panelRow(W, cat(" ", BG_CYAN, S_BOLD, " 7 ", S_RESET, " ",
                            gradientText("PLAY LIVE GAME", CYAN_C, PINK_C), C_MUTED,
                            "   ", config::ATTENDANT_NAME, "'s garage - cars, chaos & naps", S_RESET)) << "\n";
    cout << panelBottom(W) << "\n\n";
}

string ask(const string& label) {
    cout << "  " << C_PINK << G_ARROW << " " << S_RESET << C_TEXT << label << S_RESET
         << C_MUTED << ": " << S_RESET << C_CYAN << std::flush;
    string s;
    if (!std::getline(std::cin, s)) {            // input closed -> quit cleanly
        cout << S_RESET << "\033[?25h\n";
        std::exit(0);
    }
    cout << S_RESET;
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

VehicleType askVehicleType() {
    const VehicleType types[3] = { VehicleType::Car, VehicleType::SUV, VehicleType::Motorbike };
    cout << "\n  " << C_MUTED << "Vehicle type" << S_RESET << "\n";
    for (int i = 0; i < 3; ++i) {
        VehicleInfo vi = vehicleInfo(types[i]);
        cout << "    " << BG_BADGE << S_BOLD << " " << (i + 1) << " " << S_RESET << " "
             << C_TEXT << padRight(vi.name, 11) << C_MUTED << money(vi.ratePerHour) << " "
             << config::CURRENCY << "/h" << S_RESET << "\n";
    }
    const string c = ask("Choose type (Enter = Car)");
    if (c == "2") return VehicleType::SUV;
    if (c == "3") return VehicleType::Motorbike;
    return VehicleType::Car;
}

void pause() {
    cout << "\n  " << C_MUTED << "Press ENTER to return to the dashboard..." << S_RESET << std::flush;
    string t;
    std::getline(std::cin, t);
}

void success(const string& m) { message(C_GREEN, m); }
void error(const string& m)   { message(C_RED,   m); }
void warn(const string& m)    { message(C_AMBER, m); }
void info(const string& m)    { message(C_CYAN,  m); }

void animateEntry(int slotId) {
    const int L = 34;
    cout << "\033[?25l";
    for (int p = 0; p <= L; ++p) {
        cout << "\r  " << C_MUTED << "ENTRANCE " << C_BORDER << repeat(G_H, p)
             << C_CYAN << S_BOLD << CAR_R << S_RESET << C_BORDER << repeat(G_H, L - p) << S_RESET
             << " " << C_GREEN << "SLOT #" << pad2(slotId) << S_RESET << std::flush;
        sleepMs(22);
    }
    cout << "\033[?25h\n";
}

void animateExit(int slotId) {
    const int L = 34;
    cout << "\033[?25l";
    for (int p = L; p >= 0; --p) {
        cout << "\r  " << C_GREEN << "SLOT #" << pad2(slotId) << S_RESET << " "
             << C_BORDER << repeat(G_H, p) << C_PINK << S_BOLD << CAR_L << S_RESET
             << C_BORDER << repeat(G_H, L - p) << S_RESET << C_MUTED << " EXIT" << S_RESET << std::flush;
        sleepMs(22);
    }
    cout << "\033[?25h\n";
}

void showReceipt(const Bill& b, bool isFinal) {
    const int RW = 46;
    const char* acc = isFinal ? C_GREEN : C_AMBER;
    VehicleInfo vi = vehicleInfo(b.type);

    cout << panelTop(RW, "", acc) << "\n";
    cout << panelRow(RW, center(cat(acc, S_BOLD, isFinal ? "PARKING RECEIPT" : "LIVE BILL  (still parked)", S_RESET), RW - 2)) << "\n";
    cout << panelDivider(RW, G_H) << "\n";
    cout << kv(RW, "Plate",   b.plate) << "\n";
    cout << kv(RW, "Vehicle", vi.name) << "\n";
    cout << kv(RW, "Slot",    cat("#", pad2(b.slot))) << "\n";
    cout << kv(RW, "Parked",  cat(duration(b.seconds), "  (demo time)")) << "\n";
    cout << kv(RW, "Billed",  cat(b.hours, " h x ", money(b.rate))) << "\n";
    cout << panelDivider(RW, G_DOTS) << "\n";

    const string l = cat(S_BOLD, C_TEXT, "TOTAL", S_RESET);
    const string r = cat(acc, S_BOLD, money(b.total), " ", config::CURRENCY, S_RESET);
    const int gap = RW - 2 - 2 - visibleLen(l) - visibleLen(r);
    cout << panelRow(RW, cat(" ", l, string((std::max)(1, gap), ' '), r, " ")) << "\n";
    cout << panelDivider(RW, G_H) << "\n";
    cout << panelRow(RW, center(cat(C_BORDER, barcode(b.plate), S_RESET), RW - 2)) << "\n";
    if (isFinal)
        cout << panelRow(RW, center(cat(C_MUTED, "Thank you - drive safe!", S_RESET), RW - 2)) << "\n";
    cout << panelBottom(RW) << "\n";
}

void showVehicle(const ParkingLot& lot, const Slot& s) {
    const int PW = 46;
    Bill b;
    lot.computeBill(s.plate, b);
    cout << panelTop(PW, "VEHICLE FOUND", C_GREEN) << "\n";
    cout << kv(PW, "Plate",   s.plate) << "\n";
    cout << kv(PW, "Vehicle", vehicleInfo(s.type).name) << "\n";
    cout << kv(PW, "Slot",    cat("#", pad2(s.id))) << "\n";
    cout << kv(PW, "Parked",  cat(duration(b.seconds), "  (demo time)")) << "\n";
    cout << kv(PW, "Bill now", cat(money(b.total), " ", config::CURRENCY)) << "\n";
    cout << panelBottom(PW) << "\n";
}

void showFreeSlots(const ParkingLot& lot) {
    const auto ids = lot.freeSlotIds();
    cout << panelTop(W, "AVAILABLE SLOTS", C_GREEN) << "\n";
    if (ids.empty()) {
        cout << panelRow(W, cat(" ", C_RED, "Garage is FULL - new vehicles will join the waiting queue.", S_RESET)) << "\n";
    } else {
        const size_t PER = 12;
        for (size_t i = 0; i < ids.size(); i += PER) {
            string line = " ";
            for (size_t j = i; j < ids.size() && j < i + PER; ++j)
                line += cat(BG_CHIP, S_BOLD, " ", pad2(ids[j]), " ", S_RESET, " ");
            cout << panelRow(W, line) << "\n";
        }
    }
    cout << panelDivider(W, G_H) << "\n";
    cout << panelRow(W, cat(" ", C_MUTED, ids.size(), " of ", lot.totalSlots(), " slots are free", S_RESET)) << "\n";
    cout << panelBottom(W) << "\n";
}


// ---------------------------------------------------------------------------
//  Live game screen
// ---------------------------------------------------------------------------
#ifndef _WIN32
static struct termios g_oldTerm;
static bool g_rawMode = false;
#endif

void gameBegin() {
    clearScreen();
    cout << "\033[?25l" << std::flush;
#ifndef _WIN32
    if (tcgetattr(0, &g_oldTerm) == 0) {
        struct termios t = g_oldTerm;
        t.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        tcsetattr(0, TCSANOW, &t);
        g_rawMode = true;
    }
#endif
}

void gameEnd() {
    cout << "\033[?25h" << S_RESET << std::flush;
#ifdef _WIN32
    FlushConsoleInputBuffer(GetStdHandle(STD_INPUT_HANDLE));   // drop stray key presses
#else
    if (g_rawMode) { tcsetattr(0, TCSANOW, &g_oldTerm); g_rawMode = false; }
#endif
}

char pollKey() {
#ifdef _WIN32
    if (_kbhit()) {
        int c = _getch();
        if (c == 0 || c == 224) { _getch(); return 0; }        // arrow / function keys
        return static_cast<char>(std::tolower(c));
    }
    return 0;
#else
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(0, &fds);
    struct timeval tv = { 0, 0 };
    if (select(1, &fds, nullptr, nullptr, &tv) > 0) {
        char c = 0;
        const ssize_t n = read(0, &c, 1);
        if (n == 1) return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (n == 0) return 'q';                                  // input closed
    }
    return 0;
#endif
}

void pauseMs(int ms) { sleepMs(ms); }

void drawGame(const ParkingLot& lot, const GameView& v) {
    refreshMargin();
    cout << "\033[H";
    cout << headerLine(cat("LIVE GAME - ", config::ATTENDANT_NAME, "'s garage"),
                       cat(C_MUTED, "SHIFT ", S_RESET, C_TEXT, S_BOLD, mmss(v.secondsLeft), S_RESET,
                           C_MUTED, " left ", S_RESET)) << "\n";

    // shift progress bar
    const double frac = 1.0 - static_cast<double>(v.secondsLeft) / config::GAME_SHIFT_SECONDS;
    const int filled = static_cast<int>(frac * W);
    std::ostringstream rule;
    for (int i = 0; i < W; ++i) {
        if (i < filled) rule << fgc(lerp(PURPLE_C, PINK_C, static_cast<double>(i) / (W - 1))) << G_HEAVY;
        else            rule << C_BORDER << G_HEAVY;
    }
    cout << rule.str() << S_RESET << "\n";

    printOverview(lot);
    printMap(lot);
    printNoura(v);
    printFeed(v);

    cout << "  " << BG_BADGE << S_BOLD << " P " << S_RESET << C_TEXT << " Poke " << config::ATTENDANT_NAME
         << S_RESET << "    " << BG_BADGE << S_BOLD << " R " << S_RESET << C_TEXT << " Rush hour" << S_RESET
         << "    " << BG_BADGE << S_BOLD << " Q " << S_RESET << C_TEXT << " End shift" << S_RESET << "\n";
    cout << "\033[J" << std::flush;
}

void showShiftReport(const GameView& v) {
    const int RW = 64;
    const GameStats& s = v.stats;
    const int asleep = s.ticks > 0 ? s.asleepTicks * 100 / s.ticks : 0;

    clearScreen();
    cout << "\n";
    cout << panelTop(RW, "SHIFT REPORT", C_PINK) << "\n";
    cout << panelRow(RW, center(cat(C_MUTED, "Attendant: ", S_RESET, C_TEXT, S_BOLD,
                                    config::ATTENDANT_NAME, S_RESET), RW - 2)) << "\n";
    cout << panelDivider(RW, G_H) << "\n";
    cout << kv(RW, "Income",       cat(money(v.income), " ", config::CURRENCY)) << "\n";
    cout << kv(RW, "Vehicles",     cat(s.served, " served")) << "\n";
    cout << kv(RW, "Peak queue",   cat(s.maxQueue, " cars")) << "\n";
    cout << kv(RW, "Horn honks",   cat(s.honks)) << "\n";
    cout << kv(RW, "Pokes",        cat(s.pokes)) << "\n";
    cout << kv(RW, "Naps taken",   cat(s.naps)) << "\n";
    cout << kv(RW, "Time asleep",  cat(asleep, "%")) << "\n";
    cout << kv(RW, "Made asleep",  cat(money(s.earnedAsleep), " ", config::CURRENCY)) << "\n";
    cout << panelDivider(RW, G_DOTS) << "\n";
    const string verdict = asleep >= 75 ? "Verdict: slept through the whole shift. Still got paid."
                         : asleep >= 40 ? "Verdict: worked a little, complained a lot."
                                        : "Verdict: awake all shift... and furious about it.";
    cout << panelRow(RW, cat(" ", C_AMBER, S_BOLD, verdict, S_RESET)) << "\n";
    cout << panelBottom(RW) << "\n";
}

} // namespace ui
