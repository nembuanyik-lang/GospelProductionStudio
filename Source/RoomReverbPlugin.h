#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Room reverb: the sound of a real space (a convolution reverb).
//
//  A room is described by how it answers one short click (its "impulse
//  response"): the first echoes off the walls, then a dense tail that dies
//  away, the high frequencies sooner than the low ones. The app builds that
//  answer for six spaces (vocal plate, studio room, chapel, church, concert
//  hall, cathedral) so nothing has to be downloaded, or loads a recording of
//  a real room (a WAV impulse response). Every sound sent to it is played
//  "through" that room.
//==============================================================================
class RoomReverbPlugin final : public te::Plugin
{
public:
    explicit RoomReverbPlugin (te::PluginCreationInfo);
    ~RoomReverbPlugin() override;

    static const char* getPluginName()                           { return "Room reverb"; }
    static const char* xmlTypeName;

    juce::String getName() const override                        { return getPluginName(); }
    juce::String getPluginType() override                        { return xmlTypeName; }
    juce::String getShortName (int) override                     { return "Room"; }
    juce::String getSelectableDescription() override             { return getName(); }
    bool takesMidiInput() override                               { return false; }
    bool takesAudioInput() override                              { return true; }
    bool producesAudioWhenNoAudioInput() override                { return false; }
    int  getNumOutputChannelsGivenInputs (int) override          { return 2; }
    BusLayout getBusses() const override                         { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override                        { return 8.0; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

    te::ParameterWithStateValue room, length, preDelayMs, tone, width, lowCutHz, wetDb, dryDb;
    juce::CachedValue<juce::String> roomFile;       // a recorded room (WAV impulse response); empty = the built-in room

    struct Room { const char* name; float rtLow, rtHigh, earlySpreadMs, earlyGain; int earlyTaps; float buildMs, basePreDelayMs; };
    static const std::vector<Room>& rooms();
    static juce::String roomName (int);

    /** The room's answer to one click (stereo). length scales the decay, tone 0 dark .. 1 bright. */
    static juce::AudioBuffer<float> makeRoom (int room, float length, float tone, float preDelayMs, double sampleRate);

    /** Use a recording of a real room. Returns an error for the user, or empty. */
    juce::String loadRoomFile (const juce::File&);
    void useBuiltInRoom();

    /** True once the current room is in use (for tests that render straight away). */
    bool isRoomReady() const                                     { return ready.load(); }

private:
    void scheduleRebuild();
    void rebuildNow();

    double sampleRate = 44100.0;
    int maxBlock = 512;
    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 512 } };
    juce::AudioBuffer<float> wet;
    float hpX1[2] {}, hpX2[2] {}, hpY1[2] {}, hpY2[2] {};
    float hb0 = 1, hb1 = 0, hb2 = 0, ha1 = 0, ha2 = 0, lastLowCut = -1.0f;
    float wetGain = 1.0f, dryGain = 0.0f;
    std::atomic<bool> ready { false }, prepared { false };

    juce::ThreadPool builder { 1 };
    std::atomic<bool> dirty { false }, building { false };
    juce::CriticalSection buildLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RoomReverbPlugin)
};
