// Short videos for the community: how long a clip is (read from the MP4 / MOV file itself), and making it small
// enough to share (Windows: Media Foundation re-encodes it to 640 pixels wide, H.264 at about 1 Mbit/s with AAC
// sound, so a 30-second clip is about 4 MB). Watching opens it in the computer's own video player.
#pragma once
#include <juce_core/juce_core.h>
#include <functional>

namespace roomtone::video {

constexpr double kMaxSeconds = 30.5;
constexpr juce::int64 kMaxBytes = 8 * 1024 * 1024;

double durationSeconds (const juce::File&);   // 0 = not an MP4 / MOV file Roomtone can read

bool canCompress();   // this computer can make clips smaller (Windows)
// Makes a smaller copy of `in` at `out` on a background thread; `done` (message thread) gets "" or why it failed
void compress (const juce::File& in, const juce::File& out, std::function<void (juce::String error)> done);

void play (const juce::File&);   // in the system's video player

} // namespace roomtone::video
