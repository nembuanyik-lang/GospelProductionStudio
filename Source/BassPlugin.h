#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <array>

namespace te = tracktion;

//==============================================================================
//  Electric Bass, built from synthesis, no samples.
//  A plucked string is a set of harmonics: where it is plucked (finger, pick,
//  a slapping thumb) and where the pickup sits decide how strong each one is.
//  The high ones fade first; a palm on the strings (Mute) makes them die fast.
//  Harder playing is louder and brighter. Then the amp: tone, drive and a
//  compressor (Punch). Pitch bend works for slides.
//==============================================================================
class BassPlugin final : public te::Plugin
{
public:
    explicit BassPlugin (te::PluginCreationInfo);
    ~BassPlugin() override;

    static const char* getPluginName()                           { return "Electric Bass"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "Bass"; }
    juce::String getSelectableDescription() override             { return getName(); }

    bool isSynth() override                                      { return true; }
    bool takesMidiInput() override                               { return true; }
    bool takesAudioInput() override                              { return false; }
    bool producesAudioWhenNoAudioInput() override                { return true; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override                        { return 1.0; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

    // ---- Settings (stored in the song) --------------------------------------
    juce::CachedValue<float> tone;           // 0 dark .. 1 bright
    juce::CachedValue<float> pickupPos;      // 0 neck (round, deep) .. 1 bridge (tight, growly)
    juce::CachedValue<float> pluck;          // 0 fingers .. 1 pick
    juce::CachedValue<float> slap;           // 0 off .. 1 full slap: bright, clacky, scooped mids
    juce::CachedValue<float> mute;           // 0 open strings .. 1 palm muted (short thump)
    juce::CachedValue<float> sub;            // extra deep fundamental, 0..1
    juce::CachedValue<float> drive;          // the amp, 0..1
    juce::CachedValue<float> punch;          // compression, 0..1
    juce::CachedValue<float> sustain;        // how long notes ring, 0.5x .. 2x
    juce::CachedValue<float> volumeDb;
    juce::CachedValue<juce::String> presetName;

    struct Preset
    {
        const char* name;
        float tone, pickupPos, pluck, slap, mute, sub, drive, punch, sustain;
    };
    static const std::vector<Preset>& presets();
    void applyPreset (const Preset&);

    static constexpr int maxPartials = 72;

private:
    void refreshSettings();
    void renderBlock (float* outL, float* outR, int num);
    void noteOn (int note, float velocity);
    void noteOff (int note);

    struct Voice
    {
        bool active = false, down = false, releasing = false;
        int note = 0, partials = 0, age = 0, tick = 0;
        float velocity = 0.0f;
        double hz = 0.0;
        std::array<double, maxPartials> re {}, im {}, c {}, s {}, decay {};
        float attack = 0.0f, attackInc = 1.0f;
        float release = 1.0f, releaseMul = 1.0f;
        float noise = 0.0f, noiseMul = 1.0f, noiseLp = 0.0f, noiseHp = 0.0f, noiseBright = 0.5f;
    };

    void retune (Voice&);

    double sampleRate = 44100.0;
    std::array<Voice, 8> voices;
    int ageCounter = 0;
    float bend = 0.0f, appliedBend = 0.0f;         // semitones, -2 .. +2
    juce::Random random;

    // The amp: tone (two low-pass stages), a mid scoop for slap, drive, compressor
    float lp1 = 0.0f, lp2 = 0.0f;
    float bx1 = 0.0f, bx2 = 0.0f, by1 = 0.0f, by2 = 0.0f;
    float env = 0.0f, dcIn = 0.0f, dcOut = 0.0f;

    std::atomic<float> aTone { 0.5f }, aPickup { 0.3f }, aPluck { 0.0f }, aSlap { 0.0f }, aMute { 0.1f }, aSub { 0.3f },
                       aDrive { 0.1f }, aPunch { 0.5f }, aSustain { 1.0f }, aGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassPlugin)
};
