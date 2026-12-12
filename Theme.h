#pragma once
// Theme.h - colour palette ("Neon Night"), box-drawing glyphs and text helpers.
// Colours use 24-bit ANSI escape codes. Glyphs are written as UTF-8 byte
// escapes so the project compiles correctly with any source-file encoding.

#include <string>
#include <sstream>
#include <iomanip>
#include <initializer_list>

namespace theme {

// ---------------- styles ----------------
constexpr const char* S_RESET = "\033[0m";
constexpr const char* S_BOLD  = "\033[1m";

// ---------------- palette ----------------
constexpr const char* C_TEXT      = "\033[38;2;226;232;255m";
constexpr const char* C_MUTED     = "\033[38;2;118;126;170m";
constexpr const char* C_BORDER    = "\033[38;2;71;78;130m";
constexpr const char* C_PURPLE    = "\033[38;2;167;139;250m";
constexpr const char* C_PINK      = "\033[38;2;244;114;182m";
constexpr const char* C_CYAN      = "\033[38;2;34;211;238m";
constexpr const char* C_GREEN     = "\033[38;2;52;211;153m";
constexpr const char* C_GREEN_DIM = "\033[38;2;38;150;115m";
constexpr const char* C_AMBER     = "\033[38;2;251;191;36m";
constexpr const char* C_RED       = "\033[38;2;248;113;113m";

constexpr const char* BG_CARD  = "\033[48;2;32;28;66m";
constexpr const char* BG_FREE  = "\033[48;2;14;42;38m";
constexpr const char* BG_BADGE = "\033[48;2;244;114;182m\033[38;2;24;20;48m";
constexpr const char* BG_CYAN  = "\033[48;2;34;211;238m\033[38;2;8;28;40m";
constexpr const char* BG_CHIP  = "\033[48;2;52;211;153m\033[38;2;10;30;24m";

// ---------------- glyphs (UTF-8) ----------------
constexpr const char* G_H      = "\xE2\x94\x80";   // light horizontal
constexpr const char* G_V      = "\xE2\x94\x82";   // light vertical
constexpr const char* G_TL     = "\xE2\x95\xAD";   // rounded corners
constexpr const char* G_TR     = "\xE2\x95\xAE";
constexpr const char* G_BR     = "\xE2\x95\xAF";
constexpr const char* G_BL     = "\xE2\x95\xB0";
constexpr const char* G_TEE_L  = "\xE2\x94\x9C";
constexpr const char* G_TEE_R  = "\xE2\x94\xA4";
constexpr const char* G_HEAVY  = "\xE2\x94\x81";   // heavy horizontal
constexpr const char* G_DOTS   = "\xE2\x94\x84";   // dotted horizontal
constexpr const char* G_FULL   = "\xE2\x96\x88";   // full block
constexpr const char* G_SHADE  = "\xE2\x96\x91";   // light shade
constexpr const char* G_BULLET = "\xE2\x97\x8F";
constexpr const char* G_DIAMND = "\xE2\x97\x86";
constexpr const char* G_ARROW  = "\xE2\x96\xBA";

// ---------------- colour helpers ----------------
struct Color { int r, g, b; };

inline std::string fgc(Color c) {
    std::ostringstream os;
    os << "\033[38;2;" << c.r << ';' << c.g << ';' << c.b << 'm';
    return os.str();
}

inline Color lerp(Color a, Color b, double t) {
    return { static_cast<int>(a.r + (b.r - a.r) * t),
             static_cast<int>(a.g + (b.g - a.g) * t),
             static_cast<int>(a.b + (b.b - a.b) * t) };
}

// green -> amber -> red   (t in 0..1)
inline Color heat(double t) {
    const Color g{52, 211, 153}, a{251, 191, 36}, r{248, 113, 113};
    return t < 0.5 ? lerp(g, a, t * 2.0) : lerp(a, r, (t - 0.5) * 2.0);
}

// ---------------- text helpers ----------------
template <typename... A>
std::string cat(const A&... parts) {          // concatenate anything streamable
    std::ostringstream os;
    (void)std::initializer_list<int>{ ((os << parts), 0)... };
    return os.str();
}

inline std::string repeat(const char* s, int n) {
    std::string r;
    for (int i = 0; i < n; ++i) r += s;
    return r;
}

// number of visible columns (skips ANSI codes, counts UTF-8 code points)
inline int visibleLen(const std::string& s) {
    int n = 0;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '\033') {
            while (i < s.size() && s[i] != 'm') ++i;
            ++i;
        } else {
            if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++n;
            ++i;
        }
    }
    return n;
}

inline std::string padRight(const std::string& s, int w) {
    int v = visibleLen(s);
    return v >= w ? s : s + std::string(w - v, ' ');
}

inline std::string center(const std::string& s, int w) {
    int v = visibleLen(s);
    if (v >= w) return s;
    int left = (w - v) / 2;
    return std::string(left, ' ') + s + std::string(w - v - left, ' ');
}

inline std::string gradientText(const std::string& ascii, Color a, Color b) {
    std::ostringstream os;
    const int n = static_cast<int>(ascii.size());
    for (int i = 0; i < n; ++i) {
        double t = n > 1 ? static_cast<double>(i) / (n - 1) : 0.0;
        os << fgc(lerp(a, b, t)) << ascii[i];
    }
    os << S_RESET;
    return os.str();
}

inline std::string money(double v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(2) << v;
    return os.str();
}

inline std::string pad2(int v) {
    std::ostringstream os;
    os << std::setw(2) << std::setfill('0') << v;
    return os.str();
}

inline std::string duration(long sec) {
    std::ostringstream os;
    os << pad2(static_cast<int>(sec / 3600)) << ':'
       << pad2(static_cast<int>((sec / 60) % 60)) << ':'
       << pad2(static_cast<int>(sec % 60));
    return os.str();
}

} // namespace theme
