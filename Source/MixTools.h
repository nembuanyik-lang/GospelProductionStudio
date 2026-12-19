#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Mixing tools (1.37): the everyday effects of a professional mix.
//
//  Classic compressor - three characters engineers reach for:
//      Smooth (opto)   slow and musical, for voices, bass and strings
//      Punchy (FET)    very fast, grabs every hit, adds a little bite: drums, guitars
//      Glue (bus)      gentle, holds a group or the whole band together
//    with "Mix" for parallel compression (the squashed sound under the natural one).
//  Tape warmth - the soft, full sound of analogue tape: rounded peaks, a little
//    low-end "bump", the top gently softened.
//  Stereo width - wider or narrower, with the bass kept in the middle.
//  Channel EQ - six bands with a curve: low cut, low shelf, two bells, high shelf, high cut.
//  Punch - shapes each hit: more or less attack, more or less ring after it.
//==============================================================================

#define GPS_SIMPLE_PLUGIN_BOILERPLATE(Class, displayName, shortName)                              \
    static const char* getPluginName()                           { return displayName; }           \
    static const char* xmlTypeName;                                                                \
    juce::String getName() const override                        { return getPluginName(); }       \
    juce::String getPluginType() override                        { return xmlTypeName; }           \
    juce::String getShortName (int) override                     { return shortName; }             \
    juce::String getSelectableDescription() override             { return getName(); }             \
    bool takesMidiInput() override                               { return false; }                 \
    bool takesAudioInput() override                              { return true; }                  \
    bool producesAudioWhenNoAudioInput() override                { return false; }                 \
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }                     \
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }

//==============================================================================
class ClassicCompPlugin final : public te::Plugin
{
public:
    explicit ClassicCompPlugin (te::PluginCreationInfo);
    ~ClassicCompPlugin() override;
    GPS_SIMPLE_PLUGIN_BOILERPLATE (ClassicCompPlugin, "Classic compressor", "Comp")

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue style, thresholdDb, ratio, attackMs, releaseMs, mix, outputDb;
    static juce::StringArray styleNames()   { return { "Smooth (opto)", "Punchy (FET)", "Glue (bus)" }; }
    float getReductionDb() const            { return reduction.load(); }
    float getMaxReductionDb() const         { return maxReduction.load(); }
    float makeUpDb() const;

private:
    double sampleRate = 44100.0;
    float env = 0.0f, gr = 0.0f, held = 0.0f;
    juce::SmoothedValue<float> outGain;
    std::atomic<float> reduction { 0.0f }, maxReduction { 0.0f };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClassicCompPlugin)
};

//==============================================================================
class TapePlugin final : public te::Plugin
{
public:
    explicit TapePlugin (te::PluginCreationInfo);
    ~TapePlugin() override;
    GPS_SIMPLE_PLUGIN_BOILERPLATE (TapePlugin, "Tape warmth", "Tape")

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue drive, bump, softTop, mix, outputDb;

private:
    double sampleRate = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int maxBlock = 512;
    juce::dsp::IIR::Filter<float> bumpFilter[2], topFilter[2];
    float lastBump = -100.0f, lastTop = -100.0f, dcIn[2] {}, dcOut[2] {};
    juce::AudioBuffer<float> dry;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapePlugin)
};

//==============================================================================
class WidthPlugin final : public te::Plugin
{
public:
    explicit WidthPlugin (te::PluginCreationInfo);
    ~WidthPlugin() override;
    GPS_SIMPLE_PLUGIN_BOILERPLATE (WidthPlugin, "Stereo width", "Width")

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue width, monoBelowHz;

private:
    double sampleRate = 44100.0;
    juce::dsp::IIR::Filter<float> sideHigh1, sideHigh2;
    float lastFreq = -1.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WidthPlugin)
};

//==============================================================================
class ChannelEqPlugin final : public te::Plugin
{
public:
    explicit ChannelEqPlugin (te::PluginCreationInfo);
    ~ChannelEqPlugin() override;
    GPS_SIMPLE_PLUGIN_BOILERPLATE (ChannelEqPlugin, "Channel EQ", "EQ")

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue lowCut, lowShelfHz, lowShelfDb, bell1Hz, bell1Db, bell1Q, bell2Hz, bell2Db, bell2Q,
                                highShelfHz, highShelfDb, highCut, outputDb;
    float responseDb (double frequencyHz) const;

private:
    using Coeffs = juce::dsp::IIR::Coefficients<float>;
    std::array<Coeffs::Ptr, 8> design() const;           // the filters for the current settings
    std::array<float, 13> current() const;
    double sampleRate = 44100.0;
    std::array<float, 13> last {};
    juce::dsp::IIR::Filter<float> f[2][8];
    juce::SmoothedValue<float> outGain;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChannelEqPlugin)
};

//==============================================================================
class PunchPlugin final : public te::Plugin
{
public:
    explicit PunchPlugin (te::PluginCreationInfo);
    ~PunchPlugin() override;
    GPS_SIMPLE_PLUGIN_BOILERPLATE (PunchPlugin, "Punch", "Punch")

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue attack, sustain, outputDb;

private:
    double sampleRate = 44100.0;
    float fast = 0.0f, slow = 0.0f, gainDb = 0.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PunchPlugin)
};
