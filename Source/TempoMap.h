#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Tempo and time-signature changes inside a song (1.27)
//
//  A song can speed up for the last chorus, slow down at the end (gradually, over
//  a few bars), or have a bar of 2/4 or a section in 3/4. The engine already plays
//  a tempo map; this is the song-level view of it:
//    - changes always start on a bar,
//    - a gradual change is stored as a hidden "ramp start" point (curve 0) a few
//      bars before the new tempo; removing the change removes it too,
//    - MIDI, chords, sections, markers and the band keep their place in the song
//      (bars and beats); recordings are handled by TempoFollow (stretch or keep).
//
//  Beats here are the engine's beats: the bottom number of the time signature
//  (a quarter note in 4/4, an eighth note in 6/8 and 12/8). Tempo is always in
//  quarter notes per minute, as in the engine.
//==============================================================================
namespace TempoMap
{
    struct Tempo { int index = 0; double beat = 0.0; double bpm = 120.0; bool gradual = false; double rampFrom = 0.0; };
    struct Sig   { int index = 0; double beat = 0.0; int num = 4, den = 4; };
    struct Bar   { int index = 0; double start = 0.0, length = 4.0; int num = 4, den = 4; };

    std::vector<Tempo> tempos (te::Edit&);         // the first one is the song's tempo; ramp starts are not listed
    std::vector<Sig> sigs (te::Edit&);             // the first one is the song's time signature
    bool hasChanges (te::Edit&);

    // Bars (counted from 0; the ruler shows index + 1)
    double beatsPerBarAt (te::Edit&, double beat);
    int    barIndexAt (te::Edit&, double beat);
    double barStart (te::Edit&, int barIndex);
    double barStartAt (te::Edit&, double beat);     // start of the bar the beat is in
    double nearestBarStart (te::Edit&, double beat);
    std::vector<Bar> bars (te::Edit&, double fromBeat, double toBeat);
    double bpmAt (te::Edit&, double beat);          // follows gradual changes
    std::pair<int, int> sigAt (te::Edit&, double beat);

    // Editing (with undo). Call through StudioEngine::changeTempoMap so recordings follow.
    // 'beat' is moved to the start of its bar. gradualBars 0: a jump; 1, 2, 4...: reached gradually.
    void setTempoChange (te::Edit&, double beat, double bpm, int gradualBars);
    void removeTempoChange (te::Edit&, double beat);
    void setTimeSigChange (te::Edit&, double beat, int num, int den);
    void removeTimeSigChange (te::Edit&, double beat);
    void removeAllChanges (te::Edit&);              // back to one tempo and one time signature

    // Wraps a change so clips, automation, the loop and the start position keep their bars and beats
    void remapped (te::Edit&, const std::function<void()>& change);

    juce::String bpmText (double bpm);              // "72" or "72.5"

    // The song's Tempo box counts dotted quarters in 6/8, 9/8 and 12/8 (the engine always counts quarters)
    bool isCompound (int num, int den);
    double toDisplayBpm (te::Edit&, double beat, double engineBpm);
    double fromDisplayBpm (te::Edit&, double beat, double shownBpm);
}
