#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Markers (1.21): little red flags on the ruler, "redo this part", dropped
//  from the phone remote (or the Studio) while you sing. Kept in beats, in the
//  song file, with undo.
//==============================================================================
namespace Markers
{
    struct Marker { double beat = 0.0; juce::String name; juce::ValueTree node; };

    std::vector<Marker> get (te::Edit&);                           // sorted
    juce::ValueTree add (te::Edit&, double beat, const juce::String& name = {});   // name empty: "Marker 1", "Marker 2"...
    void remove (te::Edit&, juce::ValueTree node);
    void clear (te::Edit&);
    void shiftFrom (te::Edit&, double at, double beats);           // arranging: everything at or after 'at' moves
}
