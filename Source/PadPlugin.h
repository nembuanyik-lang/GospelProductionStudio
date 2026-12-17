#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <array>

namespace te = tracktion;

//==============================================================================
//  Worship Pad (1.24): the soft carpet of sound under a worship song.
//  Each note is five slightly detuned saw waves spread across left and right
//  (warmth), a sub an octave down, and an "air" layer an octave up. A gentle
//  filter opens slowly as the note swells and drifts a little (movement).
//  Then a stereo chorus and a large, soft space around it.
//  Pads are made from synthesis in every studio, so nothing is downloaded.
//==============================================================================
class PadPlugin final : public te::Plugin
{
public:
    explicit PadPlugin (te::PluginCreationInfo);
    ~PadPlugin() override;

    static const char* getPluginName()                           { return "Worship Pad"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "Pad"; }
    juce::String getSelectableDescription() override             { return getName(); }

    bool isSynth() override                                      { return true; }
    bool takesMidiInput() override                               { return true; }
    bool takesAudioInput() override                              { return false; }
    bool producesAudioWhenNoAudioInput() override                { return true; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override                        { return 8.0; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

    // ---- Settings (stored in the song) --------------------------------------
    juce::CachedValue<float> brightness;     // 0 dark .. 1 bright (the filter)
    juce::CachedValue<float> warmth;         // 0 clean .. 1 wide and lush (detune)
    juce::CachedValue<float> movement;       // 0 still .. 1 slowly drifting
    juce::CachedValue<float> attack;         // seconds to swell in
    juce::CachedValue<float> release;        // seconds to fade out
    juce::CachedValue<float> air;            // 0 .. 1: the shimmering octave above
    juce::CachedValue<float> space;          // 0 dry .. 1 a large hall
    juce::CachedValue<float> volumeDb;
    juce::CachedValue<juce::String> presetName;

    struct Preset
    {
        const char* name;
        float brightness, warmth, movement, attack, release, air, space;
    };
    static const std::vector<Preset>& presets();
    void applyPreset (const Preset&);

private:
    void refreshSettings();
    void renderBlock (float* outL, float* outR, int num);
    void noteOn (int note, float velocity);
    void noteOff (int note);

    static constexpr int numSaws = 5;
    struct Voice
    {
        bool active = false, down = false, sustained = false;
        int note = 0, age = 0;
        float velocity = 0.0f;
        std::array<double, numSaws> phase {}, inc {};
        std::array<double, 2> airPhase {}, airInc {};
        double subPhase = 0.0, subInc = 0.0;
        float env = 0.0f;                    // the amplitude envelope, 0..1
        bool releasing = false;
        float swell = 0.0f;                  // the filter's slow opening, 0..1
        float lfoPhase = 0.0f;
        float ic1[2] {}, ic2[2] {};          // the filter (left, right)
        float hp[2] {};                      // the air layer's high-pass
    };

    double sampleRate = 44100.0;
    std::array<Voice, 16> voices;
    bool pedal = false;
    int ageCounter = 0;

    // Chorus
    std::vector<float> chorusL, chorusR;
    int chorusWrite = 0;
    double chorusPhase = 0.0;

    // Space: eight delay lines feeding back through a mixing matrix, darker each time round
    static constexpr int numLines = 8;
    std::array<std::vector<float>, numLines> lines;
    std::array<int, numLines> lineWrite {}, lineLength {};
    std::array<float, numLines> lineDamp {};
    std::vector<float> preDelay;
    int preWrite = 0;
    float dcL = 0.0f, dcR = 0.0f, dcInL = 0.0f, dcInR = 0.0f;

    std::atomic<float> aBright { 0.4f }, aWarmth { 0.5f }, aMove { 0.3f }, aAttack { 1.0f }, aRelease { 3.0f },
                       aAir { 0.2f }, aSpace { 0.5f }, aGain { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadPlugin)
};
