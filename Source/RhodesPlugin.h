#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <array>

namespace te = tracktion;

//==============================================================================
//  Electric Piano (Rhodes style), built from synthesis, no samples.
//  A hammer strikes a tine; the tine rings near a magnetic pickup. The pickup
//  is not linear: played softly the sound is round and bell-like, played hard
//  it "barks" (growls). A short metallic bell sits on top of each attack.
//  Then the Suitcase amp: tone, a stereo tremolo and a little drive.
//  The sustain pedal (CC64) works.
//==============================================================================
class RhodesPlugin final : public te::Plugin
{
public:
    explicit RhodesPlugin (te::PluginCreationInfo);
    ~RhodesPlugin() override;

    static const char* getPluginName()                           { return "Electric Piano"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "EPiano"; }
    juce::String getSelectableDescription() override             { return getName(); }

    bool isSynth() override                                      { return true; }
    bool takesMidiInput() override                               { return true; }
    bool takesAudioInput() override                              { return false; }
    bool producesAudioWhenNoAudioInput() override                { return true; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override                        { return 2.0; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

    // ---- Settings (stored in the song) --------------------------------------
    juce::CachedValue<float> tone;           // 0 dark .. 1 bright
    juce::CachedValue<float> bell;           // the metallic "ding" on each note, 0..1
    juce::CachedValue<float> bark;           // how much the pickup growls when played hard, 0..1
    juce::CachedValue<float> tremRate;       // Hz
    juce::CachedValue<float> tremDepth;      // 0..1 (stereo: left and right swap)
    juce::CachedValue<float> drive;          // the amplifier, 0..1
    juce::CachedValue<float> decay;          // how long notes ring, 0.5x .. 2x
    juce::CachedValue<float> volumeDb;
    juce::CachedValue<juce::String> presetName;

    struct Preset
    {
        const char* name;
        float tone, bell, bark, tremRate, tremDepth, drive, decay;
    };
    static const std::vector<Preset>& presets();
    void applyPreset (const Preset&);

private:
    void refreshSettings();
    void renderBlock (float* outL, float* outR, int num);
    void noteOn (int note, float velocity);
    void noteOff (int note);

    struct Voice
    {
        bool active = false, down = false, sustained = false;
        int note = 0;
        float velocity = 0.0f;
        double phase = 0.0, inc = 0.0, bellPhase = 0.0, bellInc = 0.0;
        float amp = 0.0f, ampMul = 1.0f;      // the tine: level and its decay per sample
        float bellAmp = 0.0f, bellMul = 1.0f;
        float thump = 0.0f, thumpMul = 1.0f, thumpFilter = 0.0f;
        float release = 1.0f, releaseMul = 1.0f;
        bool releasing = false;
        float bias = 0.2f, drive = 1.0f, norm = 1.0f, offset = 0.0f;
        float dcIn = 0.0f, dcOut = 0.0f;
        int age = 0;
    };

    double sampleRate = 44100.0;
    std::array<Voice, 24> voices;
    bool pedal = false;
    int ageCounter = 0;
    juce::Random noise;

    float toneState[2] {};
    double tremPhase = 0.0;

    std::atomic<float> aTone { 0.6f }, aBell { 0.5f }, aBark { 0.5f }, aTremRate { 4.5f }, aTremDepth { 0.0f },
                       aDrive { 0.1f }, aDecay { 1.0f }, aGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhodesPlugin)
};
