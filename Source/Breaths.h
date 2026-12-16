#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Softer breaths (1.19): the breaths a singer takes between lines are found
//  (airy, no pitch, quieter than the singing, a tenth of a second or more) and
//  lowered smoothly, leaving every sung note, consonant and word ending as it was.
//==============================================================================
namespace Breaths
{
    struct Found { double start, end; };       // seconds

    // Where the breaths are in a recording (mono or stereo)
    std::vector<Found> find (const juce::AudioBuffer<float>&, double sampleRate);

    // Lowers them by 'reduceDb' (6 = a little, 10 = normal, 20 = almost silent). Returns how many.
    int soften (juce::AudioBuffer<float>&, double sampleRate, float reduceDb);

    // A recording in the song: play a copy with softer breaths ("back" or Undo goes back)
    bool apply (te::WaveAudioClip&, float reduceDb, juce::String& report);
    void restore (te::WaveAudioClip&);
    bool isSoftened (const te::WaveAudioClip&);
    void forget (te::WaveAudioClip&);           // the recording changed underneath (noise reduction redone)
}
