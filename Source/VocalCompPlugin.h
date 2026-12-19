#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Vocal compressor (1.32): how professional gospel vocals are compressed,
//  in one effect with three plain controls.
//
//    Peak control - a fast first stage (like a studio "FET" compressor) that
//                   catches only the sudden loud notes and shouts, very quickly
//    Smoothing    - a slow, gentle second stage (like an "opto" compressor) that
//                   evens out soft and strong lines. It lets go quickly after a
//                   short loud word, and slowly after a long strong passage, so
//                   it never pumps
//    Warmth       - a little tube-like colour: soft rounding of the loudest
//                   moments, adding the gentle harmonics that make a voice full
//
//  The level lost to compression is given back automatically, so turning the
//  controls up changes how even the voice is, not how loud it is.
//  The detector ignores the lowest frequencies, so a "p" pop or a thump does
//  not make the whole voice duck.
//==============================================================================
class VocalCompPlugin final : public te::Plugin
{
public:
    explicit VocalCompPlugin (te::PluginCreationInfo);
    ~VocalCompPlugin() override;

    static const char* getPluginName()                           { return "Vocal compressor"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "V-Comp"; }
    juce::String getSelectableDescription() override             { return getName(); }
    bool takesMidiInput() override                               { return false; }
    bool takesAudioInput() override                              { return true; }
    bool producesAudioWhenNoAudioInput() override                { return false; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue peaks, smoothing, warmth, outputDb;

    // How much each stage is turning the voice down right now (dB, for the meter and tests)
    float getPeakReductionDb() const                             { return peakNow.load(); }
    float getSmoothReductionDb() const                           { return smoothNow.load(); }
    float getMaxPeakReductionDb() const                          { return peakMax.load(); }
    float getMaxSmoothReductionDb() const                        { return smoothMax.load(); }
    void  resetMaxReduction()                                    { peakMax = 0.0f; smoothMax = 0.0f; }

    // The level given back for the current settings (dB)
    float makeUpDb() const;

    // The two stages' settings for an amount 0-10 (shared with the tests)
    struct Stage { float thresholdDb, ratio, kneeDb; };
    static Stage peakStage (float amount);
    static Stage smoothStage (float amount);
    static float gainComputerDb (float levelDb, const Stage&);     // 0 or negative

private:
    double sampleRate = 44100.0;
    float hpState[2] {}, hpPrev[2] {};      // detector low cut
    float env1 = 0.0f, gr1 = 0.0f;          // peak stage: level, reduction (dB, >= 0)
    float rms2 = 0.0f, gr2 = 0.0f, held = 0.0f;
    float dcIn[2] {}, dcOut[2] {};          // after the warmth
    juce::SmoothedValue<float> outGain;
    std::atomic<float> peakNow { 0.0f }, smoothNow { 0.0f }, peakMax { 0.0f }, smoothMax { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalCompPlugin)
};
