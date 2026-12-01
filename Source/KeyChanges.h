#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Theory.h"
#include "ChordTrack.h"

namespace te = tracktion;

//==============================================================================
//  Key changes (modulation): from a beat on, the song is in another key,
//  for example the last chorus a step higher.
//
//  Each change stores its distance from the song's key in semitones. Chords
//  are stored relative to the key in force where they sit, so after a change
//  "1 4 5" still reads 1 4 5 and sounds in the new key. Everything that makes
//  sound from chords (the band, Chords to notes, harmonies) asks keyAt().
//==============================================================================
namespace KeyChanges
{
    struct Change
    {
        double beat = 0.0;
        int shift = 0;                 // semitones from the song's key (+2 = a whole step up)
        juce::ValueTree node;
    };

    std::vector<Change> get (te::Edit&);                            // sorted by beat
    int shiftAt (te::Edit&, double beat);                           // 0 before any change
    Theory::Key shifted (const Theory::Key& songKey, int shift);    // the key a shift away (spelt sensibly)
    Theory::Key keyAt (te::Edit&, const Theory::Key& songKey, double beat);

    struct Region { double start = 0.0, end = 0.0; int shift = 0; };
    std::vector<Region> regions (te::Edit&);                        // the song cut at each change (first starts at 0, last ends far away)

    /** Adds (or replaces) a change at 'beat' moving 'delta' semitones from the key in force just before it.
        With moveNotes, notes on pitched instrument tracks from 'beat' to the next change move with it.
        Returns a short report for the user. Uses the edit's undo history (one step). */
    juce::String add (te::Edit&, const Theory::Key& songKey, double beat, int delta, bool moveNotes = true);

    /** Back to the key before 'beat': removes the change there (notes move back too). */
    juce::String remove (te::Edit&, const Theory::Key& songKey, double beat, bool moveNotes = true);

    bool hasChangeAt (te::Edit&, double beat);

    /** Moves the notes of pitched instrument tracks (not drums or percussion) that start in [from, to). */
    int transposeNotes (te::Edit&, double from, double to, int semitones, juce::StringArray* tracksMoved = nullptr,
                        int* patternsSkipped = nullptr);

    juce::String keyName (const Theory::Key&);                      // "A major"
    juce::String deltaName (int delta);                             // "up a whole step"
}
