// The effect kinds Roomtone offers on a track, and their parameters (plain C++: the app's editor uses this too).
#pragma once
#include <string>
#include <vector>

namespace roomtone {

struct FxParam
{
    std::string id, label, unit;
    double lo = 0, hi = 1, def = 0;
    double mid = 0;            // skew: the value at the middle of the control (0 = linear)
    bool perBand = false;      // one copy per band: id "b<n>_<id>", n = 0..5
    bool toggle = false;
    std::vector<std::string> choices;   // a list control; the value is the index
};

struct FxKind
{
    std::string id, name, group;   // group: "Dynamics", "Tone", "Space", "Modulation", "Character"
    bool multiband = false;        // has "bands" and crossover points "xo1".."xo5"
    std::vector<FxParam> params;
    // ready-made settings: a name and the values it sets
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, double>>>> presets {};
};

const std::vector<FxKind>& fxKinds();
const FxKind* fxKind (const std::string& id);
std::string bandParamId (int band, const std::string& id);   // "b2_threshold"

} // namespace roomtone
