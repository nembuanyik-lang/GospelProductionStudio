#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "SongLibrary.h"
#include "Theory.h"

namespace te = tracktion;
class StudioEngine;

//==============================================================================
//  The link with Psalmist (Minister Kemamah's music ministry phone app), by file.
//
//  Import: Psalmist's own files (a backup .json, a full backup .zip with the
//  recordings, or a shared setlist) are read and the chosen songs come into the
//  Song Library: title, key, tempo, scriptures, lyrics in sections, and, when
//  the song is first opened in the Studio, the chords on the Chord Track and
//  the Melody Writer's melody on a "Melody" track. Recordings Windows can read
//  become the song's voice memo.
//
//  Export: a .zip in Psalmist's full-backup format with the song (the original
//  Psalmist song with the Studio's changes) and, if chosen, the finished MP3 as
//  a recording of that song. In Psalmist: Backup & Restore, restore the file,
//  and choose "Add what's missing".
//
//  Psalmist itself is not changed. The formats follow Psalmist v138
//  (psalmist-backup.json, recordings/index.json, setlist files).
//==============================================================================
namespace Psalmist
{
    //==========================================================================
    //  Reading Psalmist files
    //==========================================================================
    struct Recording
    {
        juce::String name, entry, type;     // entry: the file inside the zip
        double seconds = 0.0;
        juce::int64 createdAt = 0;
    };

    struct IncomingSong
    {
        juce::var raw;                     // the song exactly as Psalmist wrote it
        juce::String id, title, summary;   // summary: "G major · 76 BPM · chords · melody · 2 recordings"
        juce::String studioId;             // the Studio song made from it before (empty: new)
        std::vector<Recording> recordings;
    };

    struct Package
    {
        juce::File file;
        juce::String kind;                 // "full backup", "backup", "setlist"
        std::vector<IncomingSong> songs;
        juce::String error;                // set when the file cannot be read
        std::unique_ptr<juce::ZipFile> zip;
    };

    std::unique_ptr<Package> read (const juce::File& file, const SongLibrary& library);

    //==========================================================================
    //  Importing a song
    //==========================================================================
    struct ImportResult
    {
        juce::String studioId;
        int recordingsImported = 0, recordingsUnreadable = 0;
        bool updated = false;              // the song was already in the Studio
    };

    ImportResult importSong (Package&, const IncomingSong&, SongLibrary&);

    //==========================================================================
    //  What the song becomes (also used by the tests)
    //==========================================================================
    struct Plan
    {
        Song song;                                       // details and sections (bars set when known)
        std::vector<std::pair<double, Theory::TimedChord>> chords;   // start beat, chord (beats = length)
        struct Note { double start, length; int pitch; };
        std::vector<Note> melody;
        double beatsPerBar = 4.0;
        juce::String chordsFrom;                         // "melody", "chart" or ""
    };

    Plan planFor (const juce::var& psalmistSong);

    // "G", "Em", "Bb", "F#m", "G major" -> pitch class and minor; false if not a key
    bool parseKey (const juce::String& text, int& pitchClass, bool& minor);
    // "Em7", "D/F#", "Bbmaj7", "C#m7b5" relative to the key's tonic; false if not a chord
    bool parseChord (const juce::String& name, int tonic, Theory::Chord& out);

    //==========================================================================
    //  In the Studio: chords and melody, once, the first time the song opens
    //==========================================================================
    bool hasPending (const juce::File& songFolder);
    bool applyPending (StudioEngine&, const juce::File& songFolder);
    // The parts applyPending uses (tests call them on an edit directly)
    void insertChords (te::Edit&, const Plan&);
    void insertMelody (te::AudioTrack&, const Plan&);
    Plan loadPending (const juce::File& songFolder);

    //==========================================================================
    //  Sending a song back to Psalmist
    //==========================================================================
    struct ExportResult { juce::File file; juce::String error; bool changed = false; bool withAudio = false; };

    // audio: an MP3 (or WAV) of the finished song to include, or {} for none
    ExportResult exportSong (const Song&, const SongLibrary&, const juce::File& audio, const juce::File& outFolder);

    juce::File defaultExportFolder();
    juce::String keyToPsalmist (const juce::String& studioKey);     // "G major" -> "G", "E minor" -> "Em"
    juce::String lyricsToPsalmist (const Song&);                     // sections with their labels
}
