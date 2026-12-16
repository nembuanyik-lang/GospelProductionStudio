#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Making room in a song (1.15): empty bars put in the middle or at the start,
//  with everything after them moving later together: sections, chords, key
//  changes, the band, notes, recordings, automation and tempo changes.
//==============================================================================
namespace Arrange
{
    // Beats in one bar at this beat (from the song's time signature)
    double beatsPerBar (te::Edit&, double beat = 0.0);

    // Moves everything from 'atBeat' on later by 'bars' bars. A chord or clip that crosses
    // 'atBeat' is cut in two there.
    void insertBars (te::Edit&, double atBeat, int bars);

    // The same, by beats (any length)
    void insertBeats (te::Edit&, double atBeat, double beats);

    // A section played again straight after itself: its chords, key changes, band, notes, recordings and
    // volume moves are copied, and the rest of the song moves later. Returns the new section.
    te::Clip* repeatSection (te::Edit&, te::Clip& section);

    // The first section's start (0 when the song has no sections)
    double songStart (te::Edit&);

    // Adds a section of 'bars' bars at 'atBeat', moving what is there later. Returns the new section.
    te::Clip* insertSection (te::Edit&, double atBeat, const juce::String& name, int bars, juce::Colour);

    // An Intro before the song; with chordsFromChorus its chords are the last bars of the first chorus.
    // Returns a short report for the person.
    juce::String addIntroBeforeSong (te::Edit&, int bars, bool chordsFromChorus, juce::Colour);
}
