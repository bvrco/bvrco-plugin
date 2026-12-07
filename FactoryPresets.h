#pragma once
#include "PresetData.h"

namespace bvrco
{
// Factory presets: defined in code (one compact builder per preset) so they are versioned,
// diffable and validated by the unit tests against the real parameter list.
const std::vector<PresetDef>& factoryPresets();
juce::StringArray presetCategories();
} // namespace bvrco
