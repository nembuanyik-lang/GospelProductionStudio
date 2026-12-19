#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Harmony.h"
#include "Theory.h"

namespace te = tracktion;

//==============================================================================
//  Pitch editing (1.34): fix a sung recording note by note.
//
//  The whole recording is studied first (every note found before anything is
//  changed, so fast runs and long notes are judged on all of their sound, not
//  on the last few milliseconds as live tuning must). Each note can then be:
//    - moved to another pitch (by semitones, or by a few cents),
//    - corrected to the nearest note of the song's key ("blue notes" allowed
//      for gospel runs), fully or part of the way,
//    - straightened: its drift and vibrato reduced, from 0 (as sung) to 100 %.
//  Only the notes that change are processed; every other moment of the
//  recording stays exactly as sung, sample for sample. The voice keeps its own
//  colour (the formants stay where they are when the pitch moves).
//==============================================================================
namespace PitchEdit
{
    struct Note
    {
        double start = 0.0, end = 0.0;  // seconds in the recording
        float sung = 0.0f;              // where it was sung (MIDI note with cents, the middle of any vibrato)
        float target = 0.0f;            // where it should be (= sung: unchanged)
        float straighten = 0.0f;        // 0 = as sung, 1 = drift and vibrato removed
        bool isChanged() const          { return std::abs (target - sung) > 0.004f || straighten > 0.004f; }
    };

    struct Analysis
    {
        Harmony::Melody melody;         // the pitch of each short frame
        std::vector<Note> notes;
        double sampleRate = 44100.0;
        double seconds = 0.0;
    };

    // Study a whole recording (mono or stereo)
    Analysis analyse (const juce::AudioBuffer<float>&, double sampleRate);

    // The pitch heard at a moment (MIDI note), 0 when there is none (breath, consonant, silence)
    float pitchAt (const Analysis&, double seconds);

    // The nearest note of the key (with the blue notes b3 and b7 in major, #4 and 7 in minor, if allowed)
    int nearestInKey (float sung, const Theory::Key&, bool blueNotes);
    // Moves the note towards that nearest note: strength 1 = all the way, 0.5 = half way
    void correct (Note&, const Theory::Key&, bool blueNotes, float strength);

    // How far the voice is moved at a moment, in semitones (before smoothing)
    float shiftAt (const Analysis&, const std::vector<Note>&, double seconds);

    // The recording with the notes changed. Returns false if stopped.
    bool render (const juce::AudioBuffer<float>& in, double sampleRate, const Analysis&, const std::vector<Note>&,
                 juce::AudioBuffer<float>& out, const std::function<bool (float)>& progress = {});

    //==========================================================================
    // A recording in the song
    juce::File recordingAsSung (te::WaveAudioClip&);        // the file before any pitch editing
    bool isEdited (const te::WaveAudioClip&);
    std::vector<Note> savedNotes (const te::WaveAudioClip&); // the changed notes kept with the clip
    // Puts a rendered recording in place of the clip's file (the changed notes are kept with the clip)
    bool use (te::WaveAudioClip&, const juce::AudioBuffer<float>& rendered, double sampleRate,
              const std::vector<Note>&, juce::String& report);
    void restore (te::WaveAudioClip&);                       // back to the recording as sung
    void forget (te::WaveAudioClip&);                        // the recording changed underneath
}
