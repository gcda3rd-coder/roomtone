// Following another machine's MIDI clock (an MPC, a drum machine): its tempo, start / continue / stop and
// song position. Plain logic, fed one MIDI message at a time from the MIDI thread; the song side reads
// what it should do from the message thread (take()).
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <array>
#include <mutex>
#include <string>

namespace roomtone {

class MidiClockFollower
{
public:
    // one incoming message; `seconds` is when it arrived (any steady clock in seconds)
    void handle (const juce::MidiMessage& m, double seconds, const std::string& from);

    double tempo() const { return bpm.load(); }   // 0 until about a beat of clock has come in, and after it stops
    std::string source() const;                    // the port the clock comes from
    bool clockRunning (double nowSeconds) const;   // clock seen in the last second

    struct Commands
    {
        bool start = false, cont = false, stop = false;
        double songPositionBeats = -1;   // a jump (MIDI song position), in quarter notes; -1 none
    };
    Commands take();                     // what came in since the last call (and clears it)
    void reset();

private:
    static constexpr int kWindow = 96;   // clock ticks averaged (4 beats at 24 per beat)
    std::array<double, kWindow> gaps {};
    int count = 0, at = 0;
    double last = -1;
    std::atomic<double> bpm { 0.0 }, lastTick { -10.0 };
    mutable std::mutex lock;
    Commands pending;
    std::string from_;
};

} // namespace roomtone
