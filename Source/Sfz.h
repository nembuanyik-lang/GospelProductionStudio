#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

//==============================================================================
//  SFZ instruments: parsing, sample loading and a shared cache.
//  Sound packs are folders of SFZ files with WAV, FLAC or OGG samples.
//==============================================================================
namespace Sfz
{
    enum class LoopMode { none, oneShot, continuous, sustain };
    enum class Trigger  { attack, release };

    struct Region
    {
        int sampleIndex = -1;
        int lokey = 0, hikey = 127, keycenter = 60;
        int lovel = 1, hivel = 127;
        float lorand = 0.0f, hirand = 1.0f;
        int seqLength = 1, seqPosition = 1;
        float tune = 0.0f;              // cents
        float transpose = 0.0f;         // semitones
        float keytrack = 100.0f;        // cents per key
        float volume = 0.0f;            // dB
        float pan = 0.0f;               // -100..100
        float ampVeltrack = 100.0f;     // %
        float attack = 0.0f, hold = 0.0f, decay = 0.0f, sustain = 100.0f, release = 0.001f;
        // How velocity changes the envelope (ampeg_vel2attack...): added at full velocity
        float vel2attack = 0.0f, vel2hold = 0.0f, vel2decay = 0.0f, vel2sustain = 0.0f, vel2release = 0.0f;
        float rtDecay = 0.0f;           // dB per second held (release samples)
        juce::int64 offset = 0, end = -1;
        LoopMode loopMode = LoopMode::none;
        bool loopModeGiven = false;     // loop_mode written in the file (no_loop then really means no loop)
        juce::int64 loopStart = 0, loopEnd = -1;
        Trigger trigger = Trigger::attack;
        int group = 0, offBy = 0;
        bool offFast = true;

        // Crossfades between velocity layers and key zones (0 = no fade in, 127 = no fade out)
        int xfinLoVel = 0, xfinHiVel = 0, xfoutLoVel = 127, xfoutHiVel = 127;
        int xfinLoKey = 0, xfinHiKey = 0, xfoutLoKey = 127, xfoutHiKey = 127;
        bool xfPower = true;            // xf_velcurve / xf_keycurve: power (equal loudness) or gain

        // Custom velocity curve (amp_velcurve_N): velocity -> 0..1, empty = amp_veltrack
        std::vector<std::pair<int, float>> velCurve;
        float ampKeytrack = 0.0f;       // dB per key from ampKeycenter
        int ampKeycenter = 60;

        // Filter (fil_type, cutoff...); cutoff 0 = no filter
        enum class Filter { none, lowpass1, lowpass2, highpass1, highpass2, bandpass };
        Filter filter = Filter::none;
        float cutoff = 0.0f, resonance = 0.0f;   // Hz, dB
        float filKeytrack = 0.0f, filVeltrack = 0.0f;  // cents per key, cents at full velocity
        int filKeycenter = 60;

        // Plays only while a controller is in range (loccN / hiccN), for example a mic position or articulation
        struct CcRange { int cc; int lo, hi; };
        std::vector<CcRange> ccRanges;
        // Crossfades on a controller (xfin_loccN...), set when the note starts
        struct CcFade { int cc; int lo, hi; bool fadeIn; };
        std::vector<CcFade> ccFades;
    };

    struct Sample
    {
        std::vector<std::vector<juce::int16>> channels;    // one or two channels
        double sampleRate = 44100.0;
        juce::int64 length = 0;
        juce::int64 loopStart = -1, loopEnd = -1;          // from the file's own loop points
    };

    struct Instrument
    {
        juce::String name;
        juce::File file;
        std::vector<Region> regions;
        std::vector<Sample> samples;
        juce::int64 memoryBytes = 0;
        juce::StringArray warnings;
        std::array<int, 128> ccDefaults {};       // set_ccN (controllers' starting values)
    };

    using InstrumentPtr = std::shared_ptr<const Instrument>;

    // Parses an SFZ file into regions with sample paths (samples are not loaded).
    struct ParsedRegion { Region region; juce::File sample; };
    std::vector<ParsedRegion> parse (const juce::File& sfzFile, juce::StringArray& warnings, std::array<int, 128>* ccDefaults = nullptr);

    // How much memory an SFZ instrument needs, read from its samples' headers (fast: no sound is read)
    struct Estimate { juce::int64 bytes = 0; int regions = 0, samples = 0, missing = 0; juce::StringArray warnings; };
    Estimate estimate (const juce::File& sfzFile);

    // Parses and loads all samples. Slow: call on a background thread.
    InstrumentPtr load (const juce::File& sfzFile, std::atomic<bool>* cancel = nullptr, std::atomic<float>* progress = nullptr);

    int noteNumberFromText (const juce::String&);   // "c4" = 60, "f#2", "61"

    // A copy of main plus the regions of extra for keys main has no region for.
    InstrumentPtr addMissingKeys (const InstrumentPtr& main, const InstrumentPtr& extra);

    //==========================================================================
    //  Shared cache: tracks using the same instrument share one copy in memory.
    //==========================================================================
    class Library final : private juce::DeletedAtShutdown
    {
    public:
        static Library& getInstance();

        // Calls back on the message thread with the loaded instrument (or nullptr).
        // With an extra file, its regions fill the keys the main instrument does not
        // play (Step 32: the Drum Kit plays the recorded African percussion).
        void request (const juce::File& sfzFile, std::function<void (InstrumentPtr)> onLoaded,
                      const juce::File& extraForMissingKeys = {});
        void forget (const juce::File& sfzFile);     // after a pack is removed

        juce::int64 getMemoryInUse();
        float getProgress (const juce::File& sfzFile);     // 0..1 while loading, -1 when not loading

    private:
        Library();
        ~Library() override;

        juce::CriticalSection lock;
        std::map<juce::String, std::weak_ptr<const Instrument>> cache;
        std::map<juce::String, std::vector<std::function<void (InstrumentPtr)>>> waiting;
        std::map<juce::String, std::shared_ptr<std::atomic<float>>> progress;
        juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (2).withThreadName ("Sample loader") };

        static Library* instance;
        JUCE_DECLARE_NON_COPYABLE (Library)
    };
}
