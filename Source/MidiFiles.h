#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Theory.h"

namespace te = tracktion;
class StudioEngine;

//==============================================================================
//  MIDI files in and out (1.27)
//
//  Import: a .mid from another musician, a backing-track shop or a notation
//  program. Each part (a track, or a channel of a one-track file) becomes an
//  instrument track with a sound chosen from its General MIDI program (piano,
//  organ, bass, strings, sax...; channel 10 is the drum kit). The file's tempo,
//  tempo changes, time signatures and key can come too; its markers become
//  sections (or red flags when the song already has sections). Sustain pedal,
//  modulation, expression and pitch bend are kept.
//
//  Export: every instrument track (the band included) as one track of a
//  standard MIDI file, with names, sounds as General MIDI programs, drums on
//  channel 10, the tempo map, time signatures, key, section names as markers
//  and, if wished, the Chord Track as a track of block chords.
//
//  Positions: MIDI files count quarter notes; the engine counts the bottom
//  number of the time signature (eighths in 6/8). Both ways are converted.
//==============================================================================
namespace MidiFiles
{
    struct Note { double start = 0.0, length = 0.25; int pitch = 60, velocity = 100; };
    struct Controller { double beat = 0.0; int type = 64, value = 0; };       // type < 128: CC (value 0-127); 0x1005: pitch bend (0-16383)

    struct Part
    {
        juce::String name;              // from the file, or from its sound
        int channel = 1, program = 0;   // program: General MIDI 0-127
        bool drums = false;
        std::vector<Note> notes;        // in the engine's beats from the file's start
        std::vector<Controller> controllers;
        int lowest = 127, highest = 0;
        juce::String instrumentId;      // the suggested sound
    };

    struct Contents
    {
        bool valid = false;
        juce::String error;
        std::vector<Part> parts;
        std::vector<std::pair<double, double>> tempos;           // { beat, BPM } (first at 0)
        std::vector<std::tuple<double, int, int>> sigs;          // { beat, numerator, denominator } (first at 0)
        bool hasKey = false;
        Theory::Key key;
        std::vector<std::pair<double, juce::String>> markers;    // { beat, text }
        double lengthBeats = 0.0;
        juce::String keyText() const;                            // "D major"
    };

    Contents read (const juce::File&);

    // General MIDI program <-> our sounds
    juce::String instrumentForProgram (int program, bool drums);   // "grand", "sfz:<file>" (installed orchestra / sax)...
    int programForInstrument (const juce::String& instrumentId, const juce::String& trackName);
    std::vector<std::pair<juce::String, juce::String>> instrumentChoices();   // { id, name } for the import window

    struct ImportOptions
    {
        bool useTempo = true;              // the file's tempo, tempo changes and time signatures
        bool useKey = false;               // the file's key for the song
        bool sectionsFromMarkers = true;
        double atBeat = 0.0;               // where the file's start goes (only used when the file's tempo is not)
        std::vector<bool> include;         // per part (empty: all)
        std::vector<juce::String> instruments;   // per part (empty: the suggestion)
    };

    struct ImportResult { int tracks = 0, notes = 0; juce::String report; std::vector<te::AudioTrack*> made; };

    // songTempo / songSig / songKey: set the song's own tempo, time signature and key (the Studio's boxes).
    ImportResult import (StudioEngine&, const Contents&, const ImportOptions&,
                         std::function<void (double)> songTempo, std::function<void (int, int)> songSig,
                         std::function<void (const juce::String&)> songKey);

    // The window: lists the parts with a sound each, then imports
    void showImportWindow (StudioEngine&, const juce::File&, double playheadBeat,
                           std::function<void (double)> songTempo, std::function<void (int, int)> songSig,
                           std::function<void (const juce::String&)> songKey, std::function<void (const ImportResult&)> done);

    struct ExportOptions { bool chordTrack = true; bool leaveOutMuted = true; bool sectionMarkers = true; juce::String title; };
    // Returns the number of tracks written (0: failed). 'key' is the song's key (written as the key signature).
    int exportSong (te::Edit&, const juce::File&, const ExportOptions&, const Theory::Key& key, juce::String* report = nullptr);
    bool exportClip (te::MidiClip&, const juce::File&);
}
