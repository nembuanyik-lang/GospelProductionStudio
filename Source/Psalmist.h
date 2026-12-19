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
//  (psalmist-backup.json, recordings/index.json, setlist files), and since
//  1.41 Psalmist v187: chord-readings.json (Key & Chords readings timed to the
//  song's recording) coming in; the finished song going out (final key,
//  tempo and chords as a chord chart, the "studio" details and tracks to
//  rehearse with, part "studio-send").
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
        juce::var reading;                 // the Key & Chords reading's "summary" (1.41), or void
        juce::String readingAudio;         // the song's own recording in the zip (recordings/audio-<id>.*), or empty
        bool hasChart = false;             // chords in the chord chart or the Melody Writer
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

    // useReading: chords and parts from the Key & Chords reading, timed to the song's recording (1.41)
    ImportResult importSong (Package&, const IncomingSong&, SongLibrary&, bool useReading = false);

    //==========================================================================
    //  Psalmist's Key & Chords reading (1.41): chord-readings.json "summary"
    //==========================================================================
    struct Reading
    {
        bool valid = false;
        double bpm = 0.0, downbeatSec = 0.0;
        int meter = 4;
        juce::String key;                                // "A major"
        struct KeyAt { double beat = 0.0; juce::String key; };
        struct ChordAt { double at = 0.0, beat = 0.0, beats = 0.0; juce::String name; bool mine = false; };
        struct Part { juce::String name; bool guessed = false; int fromBar = 0, bars = 0, barsEach = 0, times = 1; };
        std::vector<KeyAt> keys;
        std::vector<ChordAt> chords;
        std::vector<Part> parts;
    };
    Reading parseReading (const juce::var& summary);

    // Puts the reading on a song: tempo (following the singer if needed), time signature, key changes,
    // chords on the Chord Track and a marker at each part. Returns where beat 0 of the reading falls in
    // the recording (seconds): the recording is placed that much earlier so it lines up with bar 1.
    double applyReading (te::Edit&, const Reading&, const Theory::Key& songKey);
    // The song's recording on a track, lined up so 'startSec' of the file sits on bar 1 beat 1
    void placeRecording (te::AudioTrack&, const juce::File& audio, double startSec);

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
    struct ExportResult { juce::File file; juce::String error; bool changed = false; bool withAudio = false; int tracks = 0; };

    //==========================================================================
    //  The finished work (1.41): what the Studio made of the song
    //==========================================================================
    struct Finished
    {
        bool valid = false;
        double beatsPerBar = 4.0;
        struct ChordAt { double beat = 0.0, beats = 0.0; juce::String name; };
        struct KeyAt { double beat = 0.0; juce::String key; };       // "D major"
        struct SectionAt { double start = 0.0, end = 0.0; juce::String name; };
        std::vector<ChordAt> chords;
        std::vector<KeyAt> keyChanges;                   // after the start (the start key is the song's key)
        std::vector<SectionAt> sections;
        bool hasArrangement = false, hasVocals = false, mastered = false;

        juce::var toVar() const;
        static Finished fromVar (const juce::var&);
    };
    Finished collectFinished (te::Edit&, const Song&);
    void saveFinished (te::Edit&, const Song&, const juce::File& songFolder);   // on every save of the song
    Finished loadFinished (const juce::File& songFolder);

    // The chord chart Psalmist shows: chords in brackets in the words, a label per section,
    // "[Last Chorus · key of D]" where the key changes
    juce::String chordChartFor (const Song&, const Finished&);
    // "Bbmaj7", "D/F#", "C#m7b5" (plain letters Psalmist reads)
    juce::String chordName (const Theory::Chord&, const Theory::Key&);

    // A track to rehearse with (A4): kind "master", "backing", "instrumental", "part" (with part), "guide"
    struct Track { juce::File file; juce::String kind, part; };

    // tracks: the finished song ("master") and the rehearsal tracks to include
    // fresh: the finished work just collected from the open song (else the last one saved is used)
    ExportResult exportSong (const Song&, const SongLibrary&, const std::vector<Track>& tracks, const juce::File& outFolder,
                             const Finished* fresh = nullptr, juce::int64 nowMs = 0);
    // Older call: one finished MP3 (or none)
    ExportResult exportSong (const Song&, const SongLibrary&, const juce::File& audio, const juce::File& outFolder);

    // The "studio" object (A3)
    juce::var studioDetails (const Song&, const Finished&, bool masterIncluded, juce::int64 exportedAt);
    juce::String memoId (const juce::String& psalmistSongId, const juce::String& kind, const juce::String& part, juce::int64 exportedAt);

    // The newest file made for Psalmist
    juce::File newestExport();

    //==========================================================================
    //  The outbox (1.42): finished songs waiting for Psalmist's Studio remote over Wi-Fi
    //==========================================================================
    struct OutboxItem { juce::String id, title; juce::File file; juce::int64 size = 0, createdAt = 0; };
    juce::String addToOutbox (const juce::File& zip, const juce::String& title);    // returns the id
    std::vector<OutboxItem> outbox();                                                // newest first; files that are gone are left out
    juce::File outboxFile (const juce::String& id);
    bool removeFromOutbox (const juce::String& id);                                  // the file stays in the export folder
    juce::File outboxIndexFile();
    // How many songs a Psalmist file holds (0: not a Psalmist file)
    int countSongs (const juce::File&);
    // Set by the app: saves the open song first, so its finished work is current
    extern std::function<void()> beforeExport;

    //==========================================================================
    //  Tracks to rehearse with (1.41): which tracks each one is made from
    //==========================================================================
    struct Rehearsal
    {
        juce::String kind, part, label;                  // label: "Backing track (no lead voice)"
        juce::Array<te::Track*> tracks;                  // what plays
        bool isMix = true;                               // with the Master's mastering
    };
    std::vector<Rehearsal> rehearsalChoices (te::Edit&);
    bool isVocalTrack (te::AudioTrack&);                 // a voice: no instrument, a vocal name or a harmony part
    bool isLeadVocal (te::AudioTrack&);

    juce::File defaultExportFolder();
    juce::String keyToPsalmist (const juce::String& studioKey);     // "G major" -> "G", "E minor" -> "Em"
    juce::String lyricsToPsalmist (const Song&);                     // sections with their labels
}
