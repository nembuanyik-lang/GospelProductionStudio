#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Making a played part flow (1.31)
//
//  Played on a MIDI keyboard without a sustain pedal, each note stops the
//  moment the finger lifts, so chords come out separated ("one stops, then the
//  next starts"). Two tools do what a pianist's pedal and fingers would:
//
//  - Sustain pedal: pedal presses written into the part, the way a gospel
//    pianist pedals: lifted at each chord change and pressed again just after
//    the new chord sounds ("legato pedalling"), so chords join without
//    blurring. Changes follow the Chord Track when it has chords there,
//    otherwise the chord changes found in the playing. After the last note the
//    pedal holds a bar so the end rings out.
//  - Connect the notes: small gaps between one chord (or note) and the next
//    are closed, so each flows into the next. Notes are only lengthened.
//==============================================================================
namespace PlayFeel
{
    struct Report { int changes = 0, connected = 0; bool clipLengthened = false; };

    // On a whole MIDI clip (positions in the clip's own beats are handled inside)
    Report addSustainPedal (te::MidiClip&);
    int removeSustainPedal (te::MidiClip&);
    int connectNotes (te::MidiClip&, double maxGapBeats = 0.75);

    // On some notes of a list (the note editor's selection); 'others' are the rest of the clip's notes
    int connectNotes (te::MidiList&, const juce::Array<te::MidiNote*>& notes, double maxGapBeats, juce::UndoManager*);

    bool hasSustainPedal (te::MidiClip&);
    bool looksPlayed (te::MidiClip&);                 // played in (uneven timing), not drawn or made by the band
    bool isKeyboardSound (te::AudioTrack&);           // piano, electric piano, organ, keys: the pedal suits it
}
