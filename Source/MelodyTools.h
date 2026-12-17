#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>
#include "Theory.h"
#include "ChordTrack.h"
#include "Harmony.h"
#include "Backing.h"

namespace te = tracktion;

//==============================================================================
//  Melody tools (1.25)
//
//  1. Sing to notes: a recording of your voice (sung or hummed) becomes the
//     notes of a melody on an instrument track: flute, sax, violin, piano...
//     The pitch is followed note by note, repeated syllables on one pitch stay
//     separate notes, notes can keep to the song's key and line up with the beat.
//
//  2. The band's melody player: a lead instrument (sax, flute, violin) that
//     plays the song's melody in the Intro, and short answers in the gaps
//     between the sung lines, like a sax player in a gospel band.
//==============================================================================
namespace MelodyTools
{
    struct Range { int low = 48, high = 84; };
    Range rangeFor (const juce::String& instrumentName);           // a comfortable range for flute, tenor sax, violin...

    // The instruments that suit a melody: installed flutes, saxes, strings, brass, then built-in ones. { id, name }
    std::vector<std::pair<juce::String, juce::String>> melodyInstruments();
    juce::String bestLeadSound();                                  // tenor sax, else flute, else violins, else the Rhodes
    juce::String nameOf (const juce::String& instrumentId);

    //--------------------------------------------------------------------------
    struct SingOptions
    {
        bool keepToKey = true;          // a note sung between two keys of the scale goes to the scale one
        int lineUp = 2;                 // 0 as sung, 1 sixteenths, 2 eighths, 3 beats
        int octave = 0;                 // 0 to suit the instrument, 1 as sung, 2 an octave up, 3 an octave down
    };

    // Pure: the sung notes (seconds in the recording) -> notes in song beats, for a range
    std::vector<Backing::Note> notesFromSinging (const Harmony::Melody&,
                                                 const std::vector<float>& energyDb, double energyFrameSec,
                                                 const std::function<double (double)>& recordingSecondsToBeat,
                                                 const std::function<Theory::Key (double beat)>& keyAt,
                                                 const SingOptions&, Range);

    // Loudness of a recording every 10 ms (dB), to keep repeated syllables apart
    std::vector<float> energyOf (const juce::File&, double& frameSec);

    using TrackMaker = std::function<te::AudioTrack* (const juce::String& name, juce::Colour, const juce::String& instrumentId, te::Track* after)>;

    // Makes the melody track. Returns a report (or why it could not).
    juce::String singToNotes (te::WaveAudioClip&, const std::function<Theory::Key (double beat)>& keyAt,
                              const SingOptions&, const juce::String& instrumentId, TrackMaker);

    std::unique_ptr<juce::Component> createPanel (te::WaveAudioClip&, std::function<Theory::Key (double beat)> keyAt,
                                                  TrackMaker, std::function<void()> onDone);

    //--------------------------------------------------------------------------
    //  The band's melody player
    struct LeadOptions
    {
        bool intro = true;              // the melody (or a melody line) in the Intro
        bool answers = true;            // short answers where the singer rests
        bool ballad = true;             // long, singing answers; false: quicker runs for praise
        Range range;
    };

    // Melody notes you wrote or sang onto a track called Melody, Lead or Vocal (not the band's), in beats
    std::vector<Backing::Note> findMelodyNotes (te::Edit&);

    // Pure: the melody player's notes
    std::vector<Backing::Note> leadPart (const std::vector<ChordTrack::Event>&, const std::vector<Backing::SectionSpan>&,
                                         const std::vector<Backing::Note>& melody,
                                         const std::vector<std::pair<double, double>>& singing,
                                         const std::function<Theory::Key (double beat)>& keyAt,
                                         double beatsPerBar, const LeadOptions&,
                                         int* answersMade = nullptr, bool* introFromMelody = nullptr);
}
