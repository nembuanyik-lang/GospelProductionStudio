#pragma once
#include "Theory.h"
#include <functional>
#include <vector>

//==============================================================================
//  Piano roll helpers (1.7), from FL Studio's piano roll: draw a whole chord
//  with one click, stay in the key, strum a chord, make a chord an arpeggio.
//  Pure functions on plain notes, so they can be tested.
//==============================================================================
namespace RollTools
{
    enum class Stamp { note = 0, triad, seventh, chordTrack };
    struct Note { int pitch = 60; double start = 0.0, length = 1.0; int velocity = 100; };

    int nearestInKey (int pitch, const Theory::Key&);

    // The notes one click draws. chordHere: the Chord Track's chord at that place (or nullptr)
    std::vector<int> stamp (int clickedPitch, Stamp, bool stayInKey, const Theory::Key&, const Theory::Chord* chordHere);

    // Notes struck together (within 0.06 beats) are one chord; returns index groups, low to high
    std::vector<std::vector<size_t>> chords (const std::vector<Note>&);

    // Strum each chord: the notes start one after another. stepBeats(startBeat) gives the gap between strings.
    // The ends stay where they were. Returns how many chords were strummed.
    int strum (std::vector<Note>&, bool down, std::function<double (double)> stepBeats);

    // Each chord becomes an arpeggio over its length. pattern: 0 up, 1 down, 2 up and down
    int arpeggiate (std::vector<Note>&, int pattern, double stepBeats);
}
