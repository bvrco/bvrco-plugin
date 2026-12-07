// Compiles only the GUI-free JUCE modules the DSP engine needs. Used for quick headless test builds
// on machines without a full JUCE/X11 toolchain (the normal CMake build does not use this file).
#include <juce_core/juce_core.cpp>
#include <juce_audio_basics/juce_audio_basics.cpp>
#include <juce_core/juce_core_CompilationTime.cpp>
