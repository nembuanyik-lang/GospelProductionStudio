#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Remove the band that leaked into a recording.
//
//  Recorded without headphones, the microphone hears the band from the
//  speakers, a little late and coloured by the room: played back with the
//  band, that copy sounds like an echo. The app knows exactly what the band
//  played, so it plays the song again without this recording, finds how late
//  and how changed the band arrived in the microphone, and takes that copy
//  out. The voice stays.
//==============================================================================
namespace Leak
{
    struct Result
    {
        bool found = false;        // the band was clearly in the recording
        double delaySec = 0.0;     // how late it arrived (the system's delay plus the distance)
        float loweredDb = 0.0f;    // how much quieter the band's copy is now, where nobody sang
    };

    /** Removes the reference (what the speakers played) from the recording, in place.
        Both start at the same moment; the reference is mono. strength 0..1. */
    Result removeKnown (juce::AudioBuffer<float>& recording, const juce::AudioBuffer<float>& reference, double sampleRate, float strength = 0.8f);

    /** For a recording in the song: plays the song without it (in the background), removes the band, and makes
        the clip play the cleaned copy. 'done' is called on the message thread with a report for the user. */
    void remove (te::WaveAudioClip&, std::function<void (bool ok, const juce::String& report)> done);

    /** Back to the recording as it was before. */
    void restore (te::WaveAudioClip&);
    bool isRemoved (const te::WaveAudioClip&);

    /** Why it cannot be done for this clip (empty when it can). */
    juce::String whyNot (te::WaveAudioClip&);
}
