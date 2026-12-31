#include "MidiClock.h"
#include <cmath>

namespace roomtone {

void MidiClockFollower::handle (const juce::MidiMessage& m, double seconds, const std::string& from)
{
    const auto* d = m.getRawData();
    if (m.getRawDataSize() < 1) return;
    const juce::uint8 status = d[0];
    std::lock_guard<std::mutex> l (lock);
    if (status == 0xf8)   // clock: 24 per quarter note
    {
        from_ = from;
        if (last >= 0)
        {
            const double gap = seconds - last;
            if (gap > 0.0005 && gap < 0.25)   // 10..5000 BPM; a longer gap means the clock had stopped
            {
                gaps[(size_t) at] = gap;
                at = (at + 1) % kWindow;
                count = std::min (count + 1, kWindow);
                if (count >= 24)
                {
                    double sum = 0;
                    for (int i = 0; i < count; ++i) sum += gaps[(size_t) i];
                    const double b = 60.0 / (sum / count * 24.0);
                    bpm = std::round (b * 10.0) / 10.0;   // to 0.1 BPM, so jitter doesn't keep nudging the song
                }
            }
            else count = 0;
        }
        last = seconds;
        lastTick = seconds;
    }
    else if (status == 0xfa) { pending.start = true; pending.stop = false; pending.songPositionBeats = -1; from_ = from; }
    else if (status == 0xfb) { pending.cont = true; pending.stop = false; from_ = from; }
    else if (status == 0xfc) { pending.stop = true; pending.start = pending.cont = false; }
    else if (status == 0xf2 && m.getRawDataSize() >= 3)   // song position: in 16th notes
        pending.songPositionBeats = ((int) d[1] | ((int) d[2] << 7)) / 4.0;
}

std::string MidiClockFollower::source() const
{
    std::lock_guard<std::mutex> l (lock);
    return from_;
}

bool MidiClockFollower::clockRunning (double now) const
{
    return now - lastTick.load() < 1.0;
}

MidiClockFollower::Commands MidiClockFollower::take()
{
    std::lock_guard<std::mutex> l (lock);
    auto c = pending;
    pending = {};
    return c;
}

void MidiClockFollower::reset()
{
    std::lock_guard<std::mutex> l (lock);
    count = at = 0;
    last = -1;
    bpm = 0;
    lastTick = -10;
    pending = {};
}

} // namespace roomtone
