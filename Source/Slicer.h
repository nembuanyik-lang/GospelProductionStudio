#pragma once
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;
class StudioEngine;

//==============================================================================
//  The slicer (1.7), from FL Studio's Slicex: chop a recording into pieces
//  and put them on the keys. A drum loop, a choir "Amen", a shout, a vocal
//  phrase: each piece plays on its own key, from the keyboard or the piano
//  roll. A MIDI clip is made that plays the pieces in their first order,
//  so it sounds the same until you move the notes around.
//==============================================================================
namespace Slicer
{
    enum class Mode { hits = 0, beats, halfBeats, bars };

    // Where the pieces start (seconds from the start of the audio): the first is always 0.
    std::vector<double> findHits (const juce::AudioBuffer<float>&, double sampleRate, int maxSlices = 64);
    std::vector<double> evenly (double lengthSeconds, double stepSeconds, int maxSlices = 64);

    // Chops the clip into a new track ("Slices: ...") played by My Sounds. Returns a short report.
    using TrackMaker = std::function<te::AudioTrack* (const juce::String& name, te::Track* after)>;   // a My Sounds track
    juce::String chop (te::Edit&, te::WaveAudioClip&, Mode, TrackMaker);
    juce::String chop (StudioEngine&, te::WaveAudioClip&, Mode);

    void addClipMenu (juce::PopupMenu&, int firstItemId);
    juce::String handleClipMenu (int itemId, int firstItemId, StudioEngine&, te::WaveAudioClip&);
}
