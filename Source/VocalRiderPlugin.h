#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Vocal level rider (1.35): rides the volume of the voice the way an engineer
//  rides the fader, so soft words and strong lines sit at the same level and
//  every word of the lyrics is heard - before any compression.
//
//  - It only listens while you sing: in pauses it holds still, so breaths and
//    room noise are never turned up.
//  - "Range" is the most it moves (up or down); "Speed" how quickly it follows.
//  - It works on whole words and phrases, not single peaks (that is the
//    compressor's job, after it).
//==============================================================================
class VocalRiderPlugin final : public te::Plugin
{
public:
    explicit VocalRiderPlugin (te::PluginCreationInfo);
    ~VocalRiderPlugin() override;

    static const char* getPluginName()                           { return "Vocal level rider"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "Rider"; }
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

    te::ParameterWithStateValue targetDb, rangeDb, speedMs;

    float getRidingDb() const                                    { return riding.load(); }   // + up, - down, right now

private:
    double sampleRate = 44100.0;
    float hpState = 0.0f, hpPrev = 0.0f, power = 0.0f, fastPower = 0.0f, gainDb = 0.0f;
    std::atomic<float> riding { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalRiderPlugin)
};
