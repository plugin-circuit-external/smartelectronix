#pragma once

#include <wclap_juce/protocol.h>

/** What the pages and the modules exchange beside parameters and states. */
enum Frames : juce::uint8
{
    kSampleRate = juce::webclap::protocol::firstPluginType, // Smexoscope, module to page: a double
    kWave,   // Smexoscope, module to page: the heights of the wave's points, as floats
    kNote,   // MadShifta, module to page: an int32, the MIDI note that sets the pitch, or -1
    kPoints, // Cyanide2, page to module: the points of the curve, as SplinePoint
};
