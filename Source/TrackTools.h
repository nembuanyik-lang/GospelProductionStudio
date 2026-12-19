#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Track tools (1.30)
//
//  Duplicate a track: the copy sits just below it, in the same folder, with
//  the same sound, effects, sends, volume, pan and colour; with its notes and
//  recordings, or empty (to play a new part with the same sound).
//
//  Copy a track's sound and effects and paste them onto another track: the
//  other track keeps its notes, recordings, fader and pan. An instrument sound
//  only goes onto an instrument track; a voice track takes the effects only.
//==============================================================================
namespace TrackTools
{
    te::AudioTrack* duplicate (te::Edit&, te::AudioTrack&, bool withClips);

    struct Sound
    {
        juce::Array<juce::ValueTree> plugins;       // in order; the track's own fader and meter are not in it
        int instrumentIndex = -1;                   // which of them is the instrument (-1: a voice track's effects only)
        juce::String from;                          // the track it came from
        bool isEmpty() const { return plugins.isEmpty(); }
    };

    Sound copySound (te::AudioTrack&);
    juce::String pasteSound (te::AudioTrack&, const Sound&);     // returns what was done, for a short message
}
