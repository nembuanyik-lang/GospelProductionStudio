#include "VocalRiderPlugin.h"

const char* VocalRiderPlugin::xmlTypeName = "gpsVocalRider";

VocalRiderPlugin::VocalRiderPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    auto db = [] (float v) { return juce::String (v, 1) + " dB"; };
    auto parse = [] (const juce::String& s) { return s.getFloatValue(); };
    targetDb = { *this, "level",  "vrTarget", "Level",  -20.0f, { -32.0f, -10.0f }, db, parse };
    rangeDb  = { *this, "range",  "vrRange",  "Range",    6.0f, { 0.0f, 12.0f },
                 [] (float v) { return "+/- " + juce::String (v, 1) + " dB"; }, parse };
    speedMs  = { *this, "speed",  "vrSpeed",  "Speed",  300.0f, { 60.0f, 1500.0f },
                 [] (float v) { return v < 150.0f ? juce::String ("fast (") + juce::String (juce::roundToInt (v)) + " ms)"
                                      : v > 700.0f ? juce::String ("slow (") + juce::String (juce::roundToInt (v)) + " ms)"
                                                   : juce::String (juce::roundToInt (v)) + " ms"; }, parse };
}

VocalRiderPlugin::~VocalRiderPlugin()
{
    notifyListenersOfDeletion();
    for (auto* p : { &targetDb, &rangeDb, &speedMs })
        p->reset();
}

void VocalRiderPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto* p : { &targetDb, &rangeDb, &speedMs })
        p->setFromValueTree (v);
}

void VocalRiderPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    reset();
}

void VocalRiderPlugin::reset()
{
    hpState = hpPrev = power = fastPower = 0.0f;
    gainDb = 0.0f;
    riding = 0.0f;
}

void VocalRiderPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr)
        return;
    auto& buffer = *fc.destBuffer;
    const int start = fc.bufferStartSample, num = fc.bufferNumSamples;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || num <= 0)
        return;

    const auto sr = (float) sampleRate;
    const auto hpA = std::exp (-2.0f * juce::MathConstants<float>::pi * 120.0f / sr);
    const auto pA = std::exp (-1.0f / (0.04f * sr));                        // the level of a syllable (40 ms)
    const auto speed = juce::jlimit (60.0f, 1500.0f, speedMs.getCurrentValue()) * 0.001f;
    const auto gUp = std::exp (-1.0f / (speed * sr)), gDown = std::exp (-1.0f / (speed * 0.25f * sr));   // calms a strong line faster
    const auto fastA = std::exp (-1.0f / (0.004f * sr));
    const auto target = targetDb.getCurrentValue(), range = rangeDb.getCurrentValue();
    constexpr float singingFrom = -45.0f;                                    // quieter than this: a pause, hold still

    float* d[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (channels > 1 ? 1 : 0, start) };
    for (int n = 0; n < num; ++n)
    {
        const auto x = channels > 1 ? 0.5f * (d[0][n] + d[1][n]) : d[0][n];
        hpState = hpA * (hpState + x - hpPrev);
        hpPrev = x;
        power = pA * power + (1.0f - pA) * hpState * hpState;
        fastPower = fastA * fastPower + (1.0f - fastA) * x * x;
        const auto levelDb = 10.0f * std::log10 (power + 1.0e-12f) + 3.0f;   // RMS, sine-referenced
        if (levelDb > singingFrom)
        {
            const auto want = juce::jlimit (-range, range, target - levelDb);
            const auto k = want < gainDb ? gDown : gUp;
            gainDb = k * gainDb + (1.0f - k) * want;
        }
        // A strong line straight after a soft one: never more than 10 dB above the level, at once
        const auto fastDb = 10.0f * std::log10 (fastPower + 1.0e-12f) + 3.0f;
        if (fastDb + gainDb > target + 10.0f)
            gainDb = target + 10.0f - fastDb;
        const auto g = juce::Decibels::decibelsToGain (gainDb);
        for (int c = 0; c < channels; ++c)
            d[c][n] *= g;
    }
    riding = gainDb;
}
