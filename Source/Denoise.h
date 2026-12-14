#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Background noise reduction (for recordings made with a laptop microphone
//  or in a noisy room).
//
//  The steady noise under a recording (a fan, the laptop's hiss, mains hum,
//  air conditioning) is measured in the quietest moments, then lowered in
//  every moment by as much as the voice allows. Rumble under 80 Hz goes
//  completely. The harmoniser uses the same cleaning before it listens to the
//  melody and before it moves the voice to new notes.
//==============================================================================
namespace Denoise
{
    // Cleans the audio in place. strength 0..1: how far the noise is lowered (up to about 20 dB).
    // Returns how loud the noise was against the voice before cleaning (dB, e.g. 28 = noise 28 dB under the voice).
    float process (juce::AudioBuffer<float>&, double sampleRate, float strength = 0.7f);

    // How far the steady noise sits under the voice (dB): under about 40 dB a clean-up helps.
    float voiceOverNoiseDb (const juce::AudioBuffer<float>&, double sampleRate);

    // A cleaned copy of a whole file (24-bit WAV).
    bool cleanFile (const juce::File& source, const juce::File& dest, float strength, juce::String& problem);

    // A recording in the song: play a cleaned copy (Undo or remove() goes back to the original).
    bool apply (te::WaveAudioClip&, float strength, juce::String& report);
    void remove (te::WaveAudioClip&);
    bool isCleaned (const te::WaveAudioClip&);
}
