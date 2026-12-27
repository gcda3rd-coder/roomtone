// Master Session - title, description and hashtag suggestions built from the song's analysis.
// Rule-based (word banks chosen by mood, mood chosen from key, tempo, density and brightness). No AI service.
#pragma once
#include <string>
#include <vector>
#include <random>
#include <cstdio>

namespace msw {

struct SongInfo
{
    int key = 0;            // 0 none, 1..12 major, 13..24 minor
    double bpm = 0, lufs = -14, plr = 10, bright = 0.5;
    std::string style;      // "Hip-Hop", "Pop", ...
    std::string keyText;    // "A minor (8A)"
    std::string platform;   // "Spotify"
    double outLufs = 0;     // measured master loudness (0 = unknown)
};

enum Mood { Night, Drive, Uplift, Warm, Haze };
inline Mood moodOf(const SongInfo& s)
{
    const bool minor = s.key > 12;
    const bool fast = s.bpm >= 118 || (s.bpm > 0 && s.bpm < 85 && s.style.find("Trap") != std::string::npos);
    const bool dense = s.plr < 8.0;
    if (s.style == "Lo-Fi" || (s.bright < 0.35 && !fast)) return Haze;
    if (minor && (fast || dense)) return Drive;
    if (minor) return Night;
    if (fast) return Uplift;
    return Warm;
}
inline const char* moodName(Mood m) { static const char* n[5] = {"late-night", "driving", "uplifting", "warm", "hazy"}; return n[m]; }

inline std::string makeTitle(const SongInfo& s, uint32_t seed)
{
    static const std::vector<std::vector<const char*>> adj = {
        {"Midnight", "Velvet", "Silent", "Neon", "Hollow", "Distant", "Cold", "Blue", "Quiet", "Faded", "Shadow", "Moonlit"},
        {"Heavy", "Electric", "Rapid", "Iron", "Burning", "Restless", "Savage", "Chrome", "Wired", "Feral", "Static", "Concrete"},
        {"Golden", "Bright", "Endless", "Rising", "Brave", "Higher", "Open", "Wild", "Shining", "Sunlit", "Bold", "Clear"},
        {"Slow", "Soft", "Honey", "Amber", "Easy", "Gentle", "Tender", "Sunday", "Warm", "Lazy", "Sweet", "Mellow"},
        {"Dusty", "Faded", "Vintage", "Sleepy", "Rainy", "Washed", "Hazy", "Paper", "Grainy", "Analog", "Foggy", "Pastel"}};
    static const std::vector<std::vector<const char*>> noun = {
        {"Streets", "Static", "Echoes", "Signals", "Tides", "Satellites", "Mirrors", "Rooftops", "Ghosts", "Lights", "Rain", "Avenue"},
        {"Pressure", "Engines", "Voltage", "Motion", "Pulse", "Gravity", "Thunder", "Circuit", "Velocity", "Heat", "Machines", "Rush"},
        {"Horizons", "Skies", "Fireworks", "Daylight", "Summer", "Heights", "Waves", "Sunrise", "Colors", "Wings", "Glory", "Run"},
        {"Embers", "Mornings", "Heartbeat", "Window", "Coffee", "Letters", "Blossom", "Glow", "Home", "Dreams", "Silk", "Sunset"},
        {"Tapes", "Polaroids", "Afternoons", "Clouds", "Memories", "Radio", "Pages", "Snowfall", "Postcards", "Daydreams", "Rooms", "Vinyl"}};
    std::mt19937 r(seed * 747796405u + (uint32_t)s.key);
    const Mood m = moodOf(s);
    const auto& A = adj[(size_t)m]; const auto& N = noun[(size_t)m];
    const char* a = A[r() % A.size()];
    const char* n = N[r() % N.size()];
    const char* n2 = N[r() % N.size()];
    switch (r() % 5)
    {
        case 0: case 1: return std::string(a) + " " + n;
        case 2: return std::string(n) + " & " + n2;
        case 3: return std::string("The ") + a + " " + n;
        default: return std::string(a) + " " + n + " (" + std::to_string((int)(r() % 2 ? 1 : 2)) + "AM)";
    }
}

inline std::string tagify(std::string t)
{
    std::string o;
    for (char c : t) if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) o += (char)std::tolower((unsigned char)c);
    return o;
}

inline std::string makeHashtags(const SongInfo& s)
{
    std::string h;
    auto add = [&](const std::string& t) { if (!t.empty()) h += (h.empty() ? "#" : " #") + t; };
    if (!s.style.empty() && s.style != "Balanced" && s.style != "Match Ref") add(tagify(s.style));
    add(tagify(moodName(moodOf(s))) + "vibes");
    add("newmusic"); add("producer"); add("beatmaker");
    if (s.bpm > 0) add(std::to_string((int)std::lround(s.bpm)) + "bpm");
    if (s.key > 0) add(tagify(s.keyText.substr(0, s.keyText.find(' ') == std::string::npos ? s.keyText.size() : s.keyText.find(' ')))
                       + (s.key > 12 ? "minor" : "major"));
    add("mpc"); add("musicproduction");
    return h;
}

inline std::string makeDescription(const SongInfo& s, const std::string& title, uint32_t seed)
{
    std::mt19937 r(seed * 2891336453u + 17u);
    const Mood m = moodOf(s);
    static const std::vector<std::vector<const char*>> lines = {
        {"Made for the hours after midnight.", "A slow walk through empty streets.", "Headphones on, lights off."},
        {"Turn it up and keep moving.", "Built for the drive and the late session.", "Pure pressure from the first bar."},
        {"Windows down, volume up.", "A lift for the whole day.", "For the moments that feel bigger than you."},
        {"Something warm for slow mornings.", "Easy, close, and honest.", "For the people you play it for."},
        {"Dust, tape and a little rain.", "Press play and drift.", "A faded memory you can put on repeat."}};
    const auto& L = lines[(size_t)m];
    std::string d = title + "\n\n";
    d += L[r() % L.size()];
    d += "\n\n";
    char b[200];
    std::string what = s.style.empty() || s.style == "Balanced" || s.style == "Match Ref" ? std::string("Track") : s.style + " track";
    std::snprintf(b, sizeof b, "%s", what.c_str());
    d += b;
    if (s.bpm > 0) { std::snprintf(b, sizeof b, " at %d BPM", (int)std::lround(s.bpm)); d += b; }
    if (s.key > 0) d += " in " + s.keyText.substr(0, s.keyText.find(" (") == std::string::npos ? s.keyText.size() : s.keyText.find(" ("));
    d += ".\n";
    if (!s.platform.empty() && s.platform != "Use Target") d += "Mastered for " + s.platform + ".\n";
    d += "\nStream it, share it, and tell me what you hear.\n\n";
    d += makeHashtags(s);
    return d;
}

} // namespace msw
