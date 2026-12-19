#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Theory.h"

namespace te = tracktion;

//==============================================================================
//  Working on a stretch of the song (1.28)
//
//  Select bars (drag across the bar numbers, or click a section) and copy,
//  paste, duplicate, clear or delete everything in them at once, on every
//  track: sections, chords, key changes, markers, the band, notes, recordings
//  and volume moves. "Copy this section to the end" and "after the Chorus"
//  use the same machinery, and chords can be copied on their own.
//
//  Positions are in beats; a stretch normally starts and ends on bars.
//==============================================================================
namespace RangeEdit
{
    struct ChordCopy { Theory::Chord chord; double start = 0.0, length = 0.0; };    // start: from the stretch's start

    struct Copied
    {
        double length = 0.0;                                     // beats
        struct ClipCopy { te::EditItemID track; juce::ValueTree state; double clipStart = 0.0, clipEnd = 0.0, from = 0.0, to = 0.0; };
        std::vector<ClipCopy> clips;                             // positions in the song when copied
        double origin = 0.0;                                     // where the stretch started when copied
        std::vector<ChordCopy> chords;
        std::vector<std::pair<double, juce::ValueTree>> keyChanges, markers;   // { offset, node }
        struct PointCopy { te::AutomatableParameter::Ptr param; double offset; float value; };
        std::vector<PointCopy> points;
        juce::String description;                                // "bars 9-16 (Verse)"
        bool isEmpty() const { return length <= 0.0; }
    };

    Copied copy (te::Edit&, double from, double to);

    // Paste making room (the rest of the song moves later), or over what is there
    void insertAt (te::Edit&, const Copied&, double at);
    void pasteOver (te::Edit&, const Copied&, double at);

    // Empty bars stay. keepSections: the section labels stay too (emptying bars keeps the song's shape)
    void clear (te::Edit&, double from, double to, bool keepSections = false);
    void remove (te::Edit&, double from, double to);             // the bars go; the rest moves earlier

    // Chords only
    std::vector<ChordCopy> copyChords (te::Edit&, double from, double to);
    void pasteChords (te::Edit&, const std::vector<ChordCopy>&, double at, double until = -1.0);   // replaces chords there

    double songEnd (te::Edit&);                                  // the end of the last section, chord or clip, on a bar
    juce::String describe (te::Edit&, double from, double to);   // "bars 9-16"
}
