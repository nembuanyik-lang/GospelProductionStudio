#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Vocal EQ (1.32): the four moves an engineer makes on almost every voice,
//  each with a plain name instead of "band 2 gain":
//
//    Low cut   - removes rumble, handling noise and mic thumps below the voice
//                (a steep 24 dB per octave filter; the voice itself is untouched)
//    Mud       - takes out the boxy, "cardboard" sound (around 300 Hz)
//    Presence  - brings the words forward (around 3.5 kHz)
//    Air       - a soft shine on top (a gentle shelf from about 12 kHz)
//
//  It replaces the general 4-band EQ in the vocal chains.
//==============================================================================
class VocalEqPlugin final : public te::Plugin
{
public:
    explicit VocalEqPlugin (te::PluginCreationInfo);
    ~VocalEqPlugin() override;

    static const char* getPluginName()                           { return "Vocal EQ"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "V-EQ"; }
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

    te::ParameterWithStateValue lowCutHz, mudDb, mudHz, presenceDb, presenceHz, airDb, outputDb;

    // The response of the current settings at one frequency, in dB (for tests and the curve)
    float responseDb (double frequencyHz) const;

private:
    struct Settings { float lowCut, mud, mudF, pres, presF, air; bool operator!= (const Settings& o) const; };
    Settings current() const;
    void updateFilters (const Settings&);

    double sampleRate = 44100.0;
    Settings last { -1, 0, 0, 0, 0, 0 };
    using Coeffs = juce::dsp::IIR::Coefficients<float>;
    Coeffs::Ptr cut1, cut2, mud, presence, air;
    juce::dsp::IIR::Filter<float> f[2][5];
    juce::SmoothedValue<float> outGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalEqPlugin)
};
