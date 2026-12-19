#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Vocal echo (1.35): the echo used on professional vocals.
//
//  - In time with the song: the echo time is a note value (1/4, dotted 1/8...)
//    and follows the tempo, also when it changes.
//  - Softer and darker each time it comes back, so the echoes never fight the
//    words (the lowest and highest frequencies are taken out of them).
//  - Ducking: the echoes are quieter while you sing and open up in the gaps,
//    so the words stay clear and the echo fills the spaces between lines.
//  - Width: the echoes go left and right in turn (ping-pong).
//
//  On a track: "Echo level" is how much echo is added. As the shared Delay of
//  the mix it is all echo ("Dry" off) and the vocal chains send to it.
//==============================================================================
class VocalDelayPlugin final : public te::Plugin,
                               private juce::Timer
{
public:
    explicit VocalDelayPlugin (te::PluginCreationInfo);
    ~VocalDelayPlugin() override;

    static const char* getPluginName()                           { return "Vocal echo"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "V-Echo"; }
    juce::String getSelectableDescription() override             { return getName(); }
    bool takesMidiInput() override                               { return false; }
    bool takesAudioInput() override                              { return true; }
    bool producesAudioWhenNoAudioInput() override                { return true; }    // the echoes go on after the voice stops
    double getTailLength() const override                        { return 6.0; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

    te::ParameterWithStateValue timeIndex, feedback, toneHz, ducking, width, wetDb, dryDb;

    static juce::StringArray timeNames()   { return { "1/4 note", "Dotted 1/8", "1/8 note", "1/2 note", "Triplet 1/4", "1/16 note" }; }
    static double beatsFor (int index);
    double getDelaySeconds() const         { return beatsFor (juce::roundToInt (timeIndex.getCurrentValue())) * 60.0 / juce::jmax (20.0, bpm.load()); }
    void setTempoForTests (double b)       { bpm = b; fixedTempo = true; }

private:
    void timerCallback() override;          // follows the song's tempo

    double sampleRate = 44100.0;
    std::atomic<double> bpm { 120.0 };
    bool fixedTempo = false;
    std::vector<float> lineL, lineR;
    int writePos = 0;
    float delaySmoothed = -1.0f;
    float hpL = 0.0f, hpR = 0.0f, hpInL = 0.0f, hpInR = 0.0f, lpL = 0.0f, lpR = 0.0f;
    float env = 0.0f, duckGain = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalDelayPlugin)
};
