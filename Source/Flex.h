#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Flex Time (1.36): move single notes and words inside a recording.
//
//  The start of every note, word and hit is found (a "flex marker"). Drag a
//  marker and only the sound on each side of it is stretched or squeezed to
//  fit; every other note stays exactly where it was played. The first moment
//  of each note (its attack: the pluck, the hit, the consonant) is never
//  stretched, so it stays crisp. "Line up" moves the selected markers onto
//  the song's beat grid, all the way or part of the way.
//  The recording as played is kept: "Back to the timing as played".
//==============================================================================
namespace Flex
{
    struct Marker
    {
        double source = 0.0;            // where it was played (seconds in the recording)
        double target = 0.0;            // where it is heard now
        bool isMoved() const            { return std::abs (target - source) > 0.0005; }
    };

    // The starts of the notes, words and hits in a recording (seconds)
    std::vector<double> findOnsets (const juce::AudioBuffer<float>&, double sampleRate);
    std::vector<Marker> markersFor (const std::vector<double>& onsets);

    // Moves the chosen markers towards the nearest grid line (nearestGrid gives it for a time):
    // strength 1 = onto the line, 0.5 = half way. Neighbours are never crossed.
    void lineUp (std::vector<Marker>&, const std::vector<int>& which, const std::function<double (double)>& nearestGrid,
                 float strength, double recordingSeconds);

    // Where marker i may move to without crossing its neighbours (keeps 15 ms between them)
    juce::Range<double> allowedRange (const std::vector<Marker>&, int i, double recordingSeconds);

    // The recording with the markers moved (same length). Returns false if stopped.
    bool render (const juce::AudioBuffer<float>& in, double sampleRate, const std::vector<Marker>&,
                 juce::AudioBuffer<float>& out, const std::function<bool (float)>& progress = {});

    //==========================================================================
    // A recording in the song
    juce::File recordingAsPlayed (te::WaveAudioClip&);       // the file before Flex Time
    bool isEdited (const te::WaveAudioClip&);
    std::vector<Marker> savedMarkers (const te::WaveAudioClip&);
    bool use (te::WaveAudioClip&, const juce::AudioBuffer<float>& rendered, double sampleRate,
              const std::vector<Marker>&, juce::String& report);
    void restore (te::WaveAudioClip&);                       // back to the timing as played
    // The sound under the timing changed (the pitch editor made a new file): the same timing on it
    bool reapply (te::WaveAudioClip&, const juce::File& newSource, juce::String& report);
}
