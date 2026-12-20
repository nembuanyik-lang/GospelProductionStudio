#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Theory.h"
#include "ChordTrack.h"

namespace te = tracktion;

/** 1.46: "Play the Chord Track" on a track you made.

    The Chord Track is a chart: it says which chords, not how to play them. This plays it on one
    track, with that track's own sound, in a pattern you choose by name. It plays exactly your
    chords, where you placed them and as long as they last, and adds nothing else (no other
    players, no ending, no lighter intro).

    The sound connects: each chord rings until the next one starts, picked notes ring over each
    other, the last chord (and a chord before a gap) is left to fade on its own.

    The clip follows the Chord Track: change a chord and the clip is made again. Your own clips on
    the track are never touched. */
namespace ChordPlayer
{
    enum class Pattern { held = 0, worshipPicking, softStrum, flowingPiano, bassRoots, numPatterns };

    juce::String nameOf (Pattern p);
    juce::String describe (Pattern p);
    /** The pattern that suits the track's instrument (picking for a guitar, roots for a bass, held chords otherwise) */
    Pattern suggestedFor (const juce::String& instrumentId);

    /** How the track's instrument holds a chord */
    enum class Role { keys, guitar, bass };
    Role roleFor (const juce::String& instrumentId);

    struct Note { int pitch; double start, length; int velocity; };

    /** The notes (in beats from the song's start) for these chords; pure, for tests */
    std::vector<Note> notesFor (const std::vector<ChordTrack::Event>& events, const std::function<Theory::Key (double)>& keyAt,
                                Pattern pattern, Role role);

    /** Plays the Chord Track on this track (replacing an earlier "Chords:" clip there). Returns a report. */
    juce::String playOnTrack (te::AudioTrack& track, const std::function<Theory::Key (double)>& keyAt, Pattern pattern);
    /** Removes the "Chords:" clip from this track */
    bool stopOnTrack (te::AudioTrack& track);
    /** The pattern this track plays the Chord Track with, or -1 */
    int patternOn (te::AudioTrack& track);

    /** Remakes every "Chords:" clip whose chords no longer match the Chord Track. Returns how many. */
    int followChordTrack (te::Edit& edit, const std::function<Theory::Key (double)>& keyAt);

    /** The text that changes whenever the chords (or the key) change */
    juce::String signatureOf (const std::vector<ChordTrack::Event>& events, const std::function<Theory::Key (double)>& keyAt);

    extern const juce::Identifier patternId, sigId;
}
