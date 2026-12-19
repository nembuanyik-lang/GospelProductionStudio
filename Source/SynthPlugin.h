#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <array>

namespace te = tracktion;

//==============================================================================
//  Gospel Synth (1.40): the synthesizer for modern worship, Afro-gospel and
//  amapiano. Built in, nothing to download. Four sound engines:
//    0 Analog:  up to 7 detuned oscillators (supersaw), a second oscillator,
//               a sub, noise, a resonant filter with its own envelope, glide.
//               Pads, plucks, leads, brass, synth bass.
//    1 FM electric piano: the bright, bell-like DX7 electric piano heard on
//               so many gospel, makossa and highlife records.
//    2 Bright piano: the thin, cutting workstation piano of praise music
//               (the Korg M1 style), made from tuned partials and a hammer.
//    3 Log drum: the sliding, knocking bass drum of amapiano (and an 808).
//  Then chorus, an echo that follows the song's tempo, and a space.
//==============================================================================
class SynthPlugin final : public te::Plugin,
                          private juce::Timer
{
public:
    explicit SynthPlugin (te::PluginCreationInfo);
    ~SynthPlugin() override;

    static const char* getPluginName()                           { return "Gospel Synth"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "Synth"; }
    juce::String getSelectableDescription() override             { return getName(); }

    bool isSynth() override                                      { return true; }
    bool takesMidiInput() override                               { return true; }
    bool takesAudioInput() override                              { return false; }
    bool producesAudioWhenNoAudioInput() override                { return true; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override                        { return 6.0; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

    // ---- Settings (stored in the song) --------------------------------------
    juce::CachedValue<juce::String> instrumentId;     // which entry of the instrument list ("synth", "dx7Piano"...)
    juce::CachedValue<juce::String> presetName;
    juce::CachedValue<int> engine, wave1, wave2, unison, octave;
    juce::CachedValue<float> osc2Semis, osc2Mix, detune, sub, noise;
    juce::CachedValue<float> cutoff, resonance, filterEnv, fAttack, fDecay, fSustain, fRelease;
    juce::CachedValue<float> attack, decay, sustain, release, glide;
    juce::CachedValue<bool> mono;
    juce::CachedValue<float> lfoRate, vibrato, lfoFilter, fmIndex, bell;
    juce::CachedValue<float> chorus, echo, echoBeats, space, drive, volumeDb;

    enum Engine { analog = 0, fmPiano = 1, brightPiano = 2, logDrum = 3 };
    enum Wave { saw = 0, square = 1, triangle = 2, sine = 3 };

    struct Preset
    {
        const char* name = "";
        const char* category = "";
        int engine = analog;
        int wave1 = saw, wave2 = saw;
        float osc2Semis = 0.0f, osc2Mix = 0.0f;
        int unison = 1;
        float detune = 0.2f, sub = 0.0f, noise = 0.0f;
        float cutoff = 0.7f, resonance = 0.1f, filterEnv = 0.0f;
        float fAttack = 0.005f, fDecay = 0.5f, fSustain = 0.5f, fRelease = 0.5f;
        float attack = 0.005f, decay = 1.0f, sustain = 1.0f, release = 0.4f;
        float glide = 0.0f;
        bool mono = false;
        float lfoRate = 5.0f, vibrato = 0.0f, lfoFilter = 0.0f;
        float fmIndex = 0.5f, bell = 0.5f;
        float chorus = 0.0f, echo = 0.0f, echoBeats = 0.75f, space = 0.2f, drive = 0.0f;
        int octave = 0;
        float volumeDb = 0.0f;
    };
    static const std::vector<Preset>& presets();
    static const Preset* findPreset (const juce::String& name);
    void applyPreset (const Preset&);

    // The instrument-list entries this synth plays, each starting on its own preset
    static const char* defaultPresetFor (const juce::String& instrumentId);
    void chooseInstrument (const juce::String& id);       // sets instrumentId and loads its preset

private:
    void timerCallback() override;
    void refreshSettings();
    void renderBlock (float* outL, float* outR, int num);
    void noteOn (int note, float velocity);
    void noteOff (int note);

    struct Env
    {
        enum Stage { idle, att, dec, sus, rel };
        Stage stage = idle;
        float value = 0.0f;
        void start() { stage = att; }
        void release() { if (stage != idle) stage = rel; }
        float next (float attStep, float decMul, float susLevel, float relMul)
        {
            switch (stage)
            {
                case att:  value += attStep; if (value >= 1.0f) { value = 1.0f; stage = dec; } break;
                case dec:  value = susLevel + (value - susLevel) * decMul; if (std::abs (value - susLevel) < 1.0e-4f) { value = susLevel; stage = sus; } break;
                case sus:  value = susLevel; break;
                case rel:  value *= relMul; if (value < 1.0e-5f) { value = 0.0f; stage = idle; } break;
                case idle: value = 0.0f; break;
            }
            return value;
        }
    };

    static constexpr int maxUnison = 7, numPartials = 10;
    struct Voice
    {
        bool active = false, down = false, sustained = false;
        int note = 0, age = 0;
        float velocity = 0.0f;
        double hz = 440.0, targetHz = 440.0;
        double t = 0.0;                                   // seconds since the note started
        std::array<double, maxUnison> ph1 {}, ph2 {};
        std::array<float, maxUnison> spread {};          // each unison voice's detune (-1..1)
        double subPh = 0.0, lfoPh = 0.0;
        Env amp, filt;
        float ic1[2] {}, ic2[2] {};                      // the filter
        // FM electric piano
        double fmC[3] {}, fmM[3] {};
        // Bright piano: tuned partials as turning pointers (cheap sine waves)
        float pRe[numPartials] {}, pIm[numPartials] {}, pCos[numPartials] {}, pSin[numPartials] {}, pAmp[numPartials] {}, pDecay[numPartials] {};
        float hammer = 0.0f, hammerLp = 0.0f;
        // Log drum
        double drumPh = 0.0;
        juce::uint32 noiseSeed = 1;
    };

    double sampleRate = 44100.0;
    std::array<Voice, 16> voices;
    void startVoice (Voice&, int note, float velocity, bool legato);
    std::vector<int> held;                               // keys down, in order (mono mode)
    bool pedal = false;
    int ageCounter = 0;
    float bend = 0.0f, modWheel = 0.0f;                  // pitch bend in semitones, mod wheel 0..1

    // Effects
    std::vector<float> chorusL, chorusR, echoL, echoR;
    int chorusWrite = 0, echoWrite = 0;
    double chorusPhase = 0.0;
    float echoLpL = 0.0f, echoLpR = 0.0f;
    static constexpr int numLines = 8;
    std::array<std::vector<float>, numLines> lines;
    std::array<int, numLines> lineWrite {};
    std::array<float, numLines> lineDamp {};
    float dcL = 0.0f, dcR = 0.0f, dcInL = 0.0f, dcInR = 0.0f;

    // Settings the audio thread reads
    struct Live
    {
        int engine = 0, wave1 = 0, wave2 = 0, unison = 1, octave = 0;
        float osc2Semis = 0, osc2Mix = 0, detune = 0.2f, sub = 0, noise = 0;
        float cutoff = 0.7f, resonance = 0.1f, filterEnv = 0, fAttack = 0.005f, fDecay = 0.5f, fSustain = 0.5f, fRelease = 0.5f;
        float attack = 0.005f, decay = 1, sustain = 1, release = 0.4f, glide = 0;
        bool mono = false;
        float lfoRate = 5, vibrato = 0, lfoFilter = 0, fmIndex = 0.5f, bell = 0.5f;
        float chorus = 0, echo = 0, echoBeats = 0.75f, space = 0.2f, drive = 0, gain = 1;
    };
    juce::SpinLock liveLock;
    Live live, audioLive;
    std::atomic<double> bpm { 100.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthPlugin)
};
