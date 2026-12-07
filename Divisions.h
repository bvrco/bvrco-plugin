#pragma once
// Shared rhythmic division table used by every tempo-synced control.
#include <juce_core/juce_core.h>
#include <array>

namespace bvrco
{
namespace Div
{
    // Ordered shortest -> longest. Values are in quarter notes (beats).
    inline constexpr int kCount = 11;
    inline constexpr std::array<double, kCount> kBeats { 0.0625, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5,
                                                          2.0 / 3.0, 1.0, 2.0, 4.0, 8.0 };
    inline juce::StringArray labels()
    {
        return { "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 bar", "2 bars" };
    }
    inline double beats (int idx) noexcept
    {
        return kBeats[(size_t) juce::jlimit (0, kCount - 1, idx)];
    }
    inline constexpr int kIdx16th = 3, kIdx8th = 5, kIdx4th = 7, kIdxBar = 9;
} // namespace Div
} // namespace bvrco
