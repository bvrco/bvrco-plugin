#pragma once
#include <cstdint>

namespace bvrco
{
// Constants shared by the whole engine.
inline constexpr int kChunk   = 64;   // control-rate chunk (samples) for sequencer + modulation
inline constexpr int kMaxCh   = 8;    // maximum number of channels the engine will process

// Host transport as seen by the engine. If the host gives no PPQ position (or is
// stopped) the engine free-runs an internal clock so sync'd effects keep working.
struct Transport
{
    double bpm = 120.0;
    double ppq = 0.0;
    bool   hasPpq = false;
    bool   playing = false;
};

// Everything a module needs to know about the current chunk.
struct BlockContext
{
    double sampleRate = 44100.0;
    double bpm = 120.0;
    double ppqStart = 0.0;          // musical position of sample 0 of this chunk (quarter notes)
    double ppqPerSample = 0.0;
    int    numSamples = 0;
    bool   playing = false;
    bool   seqEnabled = false;
    const float* mod = nullptr;     // per-destination normalised modulation offsets

    double ppqAt (int i) const noexcept { return ppqStart + ppqPerSample * (double) i; }
    double samplesPerBeat() const noexcept { return sampleRate * 60.0 / bpm; }
};

// Per-module view of the step sequencer for the current chunk.
struct LaneView
{
    const float*   gate = nullptr;  // smoothed 0..1 (step on * level * probability), per sample
    const uint8_t* on   = nullptr;  // raw step on/off (after probability + gate length), per sample
};
} // namespace bvrco
