#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include "Theory.h"
#include "ChordTrack.h"
#include <map>

namespace te = tracktion;

//==============================================================================
//  Backing players that follow your chords (plan Step 20).
//
//  A band (bass, piano, organ, guitar and drums) plays the Chord Track in a
//  gospel style. Each player has a rhythm for the style, a light version for
//  verses and a fuller one for choruses, pushes into the next chord like real
//  gospel players, plays a fill before each new section (bass walk-up, piano
//  run, drum fill) and everyone hits the last chord together. The parts are
//  written as MIDI clips on the right tracks, so every note can be edited.
//==============================================================================
namespace Backing
{
    enum Player { bass = 0, keys, organ, guitar, drums, numPlayers };
    /** 1.46: the strings a worship guitarist picks over this chord (A3..B4, with the key's open strings ringing) */
    std::vector<int> pickingStrings (const Theory::Chord&, const Theory::Key&);
    juce::String playerName (int player);

    struct Style
    {
        const char* name;
        const char* feel;               // one line for the user
        int numerator, denominator;     // the time signature it is written for
        int stepsPerBeat;               // pattern steps per song beat
        const char* groove;             // drum groove (Grooves.cpp)
        int guitarSound;                // 0 clean electric, 1 nylon
        // Patterns: [player][0 light, 1 full], one character per step for one bar
        //   bass:   R root, r soft root, 5 fifth, O octave, 3 third, A approach to the next chord
        //   keys:   C chord, c soft chord, T right hand only, B left hand only
        //   organ:  P held chord, s short chord
        //   guitar: D down strum, U up strum, m muted "chick", a picked note (arpeggio)
        //   any:    = keep holding, - rest
        const char* patterns[4][2];
    };

    const std::vector<Style>& styles();
    bool fits (const Style&, int numerator, int denominator);
    // The tempo range a style is written for, read from its feel line ("95-120 BPM"); false if it has none (1.38)
    bool tempoRange (const Style&, double& low, double& high);
    // The first style that fits the time signature and whose tempo range holds the song's tempo;
    // otherwise the first that fits; -1 when none fits (1.38)
    int suggestedStyle (int numerator, int denominator, double bpm);

    struct Settings
    {
        int style = 0;
        bool players[numPlayers] { true, true, true, true, true };
        bool followSections = true;     // lighter verses, fuller choruses
        bool fills = true;              // before each new section
        bool ending = true;             // everyone hits the last chord
        float humanise = 0.5f;          // 0..1

        // A livelier band (Step 34)
        bool answer = true;             // keys, guitar or bass answer when the singer rests
        bool drumVariation = true;      // open hi-hat at phrase ends, ghost notes, crash on each new section
        bool growth = true;             // a sparer first verse, a lifted last chorus, a build into each section
        std::vector<std::pair<double, double>> singing;     // where the melody sings (beats); empty: phrase ends

        // Your control over the band (version 1.6)
        enum Level { simple = 0, normal = 1, busy = 2 };
        int level[numPlayers] { normal, normal, normal, normal, normal };   // how much each player plays
        juce::String sound[numPlayers];                 // an instrument id for the player's track; empty: keep its sound
        std::map<juce::String, juce::String> sectionPlayers;   // section name -> "10111": who plays there (missing: everyone)
        bool keepEdited = true;                         // never replace a band part you have edited
        bool aroundMe = true;                           // 1.31: leave out a player whose track holds a part you played yourself
        int onlyPlayer = -1;                            // >= 0: remake only this player (the others are left as they are)

        // The melody player (1.25): a sax, flute or violin in the intro and between the sung lines
        bool lead = false;
        juce::String leadSound;                         // an instrument id ("sfz:<file>" too); empty: the best installed
        bool leadIntro = true, leadAnswers = true;

        juce::String toString() const;                  // saved with the song, so the band can be remade the same way
        static Settings fromString (const juce::String&);
        /** 1.46: a song that never had a band: no player ticked, the extras (lighter sections, fills, ending, answers, drum variety, growth) off */
        static Settings firstChoice();
        void justMyChords();                            // no runs, fills, answers, growth or drum variety
    };

    struct Note { int pitch = 60; double start = 0.0, length = 1.0; int velocity = 90; };     // song beats
    struct Part { int player = 0; std::vector<Note> notes; };
    struct SectionSpan { double start = 0.0, end = 0.0; juce::String name; int band = 0; };    // band (1.29): 0 automatic, 1 soft, 2 full, 3 stops
    void applyBandStrength (std::vector<Part>&, const std::vector<SectionSpan>&);

    // Pure: the parts for these chords and sections (beats). Used by the tests too.
    std::vector<Part> arrange (const std::vector<ChordTrack::Event>&, const std::vector<SectionSpan>&,
                               const Theory::Key&, double beatsPerBar, const Settings&);

    bool isFullSection (const juce::String& sectionName);
    std::vector<SectionSpan> getSections (te::Edit&);

    // Where the lead vocal or melody sings (beats): from a track named Lead / Vocal / Melody... (Step 34)
    std::vector<std::pair<double, double>> findSinging (te::Edit&);
    // The places where the band answers the singer: the singer's rests, or the ends of 4-bar phrases
    std::vector<std::pair<double, double>> answerWindows (const std::vector<std::pair<double, double>>& singing,
                                                          const std::vector<SectionSpan>&, double first, double end, double bpb);

    // The track each player uses (nullptr: none yet)
    te::AudioTrack* findTrackFor (te::Edit&, int player);
    juce::String instrumentFor (int player, const Style&);       // the built-in instrument for a new track

    using TrackMaker = std::function<te::AudioTrack* (int player, const juce::String& name, juce::Colour, const juce::String& instrumentId)>;

    // Writes the band into the song (replacing an earlier band). Returns a short report.
    juce::String apply (te::Edit&, const Theory::Key&, double beatsPerBar, const Settings&, TrackMaker = {});
    int remove (te::Edit&);                                     // removes the band's clips
    bool isBandClip (const te::Clip&);
    bool isEditedBandClip (const te::Clip&);                    // a band clip you have changed since the band wrote it
    int playerOfClip (const te::Clip&);                         // which player wrote this band clip (-1: not a band clip)
    void applyLevel (std::vector<Part>&, const std::vector<ChordTrack::Event>&, const Theory::Key&, int player, int level, double beatsPerBar);
    void applySections (std::vector<Part>&, const std::vector<SectionSpan>&, const std::map<juce::String, juce::String>&);
    std::vector<juce::String> soundsFor (int player);           // instrument ids that suit the player

    Settings savedSettings (te::Edit&);                         // the settings the band was last made with
    // The right-click menu of a band clip: play it simpler or busier, change its sound, remake it
    void addClipMenu (juce::PopupMenu&, te::Clip&, int firstItemId);
    juce::String handleClipMenu (int itemId, int firstItemId, te::Clip&, const Theory::Key&, double beatsPerBar,
                                 std::function<void (te::AudioTrack&, const juce::String&)> setSound);

    using SoundSetter = std::function<void (te::AudioTrack&, const juce::String& instrumentId)>;
    juce::String apply (te::Edit&, const Theory::Key&, double beatsPerBar, const Settings&, TrackMaker, SoundSetter);

    std::unique_ptr<juce::Component> createPanel (te::Edit&, std::function<Theory::Key()> getKey, std::function<double()> getBeatsPerBar,
                                                  TrackMaker, std::function<void()> onChanged, SoundSetter = {});
}
