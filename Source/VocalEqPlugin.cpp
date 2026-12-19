#include "VocalEqPlugin.h"

const char* VocalEqPlugin::xmlTypeName = "gpsVocalEq";

namespace
{
    juce::String hz (float v)    { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
    float parseHz (const juce::String& s) { return s.getFloatValue() * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }
    juce::String db (float v)    { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }
    float parseDb (const juce::String& s) { return s.getFloatValue(); }
}

bool VocalEqPlugin::Settings::operator!= (const Settings& o) const
{
    return std::abs (lowCut - o.lowCut) > 0.01f || std::abs (mud - o.mud) > 0.001f || std::abs (mudF - o.mudF) > 0.01f
        || std::abs (pres - o.pres) > 0.001f || std::abs (presF - o.presF) > 0.01f || std::abs (air - o.air) > 0.001f;
}

VocalEqPlugin::VocalEqPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    lowCutHz   = { *this, "low cut",        "veqLowCut",   "Low cut",        90.0f,   { 30.0f, 300.0f },     hz, parseHz };
    mudDb      = { *this, "mud cut",        "veqMud",      "Mud cut",        2.0f,    { 0.0f, 9.0f },
                   [] (float v) { return v < 0.05f ? juce::String ("off") : "-" + juce::String (v, 1) + " dB"; },
                   [] (const juce::String& s) { return std::abs (s.getFloatValue()); } };
    mudHz      = { *this, "mud freq",       "veqMudFreq",  "Mud at",         300.0f,  { 150.0f, 700.0f },    hz, parseHz };
    presenceDb = { *this, "presence",       "veqPresence", "Presence",       2.0f,    { -6.0f, 9.0f },       db, parseDb };
    presenceHz = { *this, "presence freq",  "veqPresFreq", "Presence at",    3500.0f, { 1800.0f, 7000.0f },  hz, parseHz };
    airDb      = { *this, "air",            "veqAir",      "Air",            2.0f,    { 0.0f, 9.0f },        db, parseDb };
    outputDb   = { *this, "output",         "veqOutput",   "Output",         0.0f,    { -12.0f, 12.0f },     db, parseDb };
}

VocalEqPlugin::~VocalEqPlugin()
{
    notifyListenersOfDeletion();
    for (auto* p : { &lowCutHz, &mudDb, &mudHz, &presenceDb, &presenceHz, &airDb, &outputDb })
        p->reset();
}

void VocalEqPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto* p : { &lowCutHz, &mudDb, &mudHz, &presenceDb, &presenceHz, &airDb, &outputDb })
        p->setFromValueTree (v);
}

VocalEqPlugin::Settings VocalEqPlugin::current() const
{
    return { lowCutHz.getCurrentValue(), mudDb.getCurrentValue(), mudHz.getCurrentValue(),
             presenceDb.getCurrentValue(), presenceHz.getCurrentValue(), airDb.getCurrentValue() };
}

void VocalEqPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, info.blockSizeSamples), 1 };
    for (auto& ch : f)
        for (auto& x : ch)
            x.prepare (spec);
    last = { -1, 0, 0, 0, 0, 0 };
    updateFilters (current());
    outGain.reset (sampleRate, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue()));
    reset();
}

void VocalEqPlugin::reset()
{
    for (auto& ch : f)
        for (auto& x : ch)
            x.reset();
}

void VocalEqPlugin::updateFilters (const Settings& s)
{
    const auto sr = sampleRate;
    const auto nyq = (float) (sr * 0.45);
    // 4th-order Butterworth high-pass: two sections with Q 0.541 and 1.307
    cut1     = Coeffs::makeHighPass (sr, juce::jlimit (20.0f, nyq, s.lowCut), 0.5412f);
    cut2     = Coeffs::makeHighPass (sr, juce::jlimit (20.0f, nyq, s.lowCut), 1.3066f);
    mud      = Coeffs::makePeakFilter (sr, juce::jlimit (50.0f, nyq, s.mudF), 1.1f, juce::Decibels::decibelsToGain (-s.mud));
    presence = Coeffs::makePeakFilter (sr, juce::jlimit (500.0f, nyq, s.presF), 0.8f, juce::Decibels::decibelsToGain (s.pres));
    air      = Coeffs::makeHighShelf (sr, juce::jmin (12000.0f, nyq * 0.9f), 0.5f, juce::Decibels::decibelsToGain (s.air));
    Coeffs::Ptr all[5] = { cut1, cut2, mud, presence, air };
    for (auto& ch : f)
        for (int i = 0; i < 5; ++i)
            *ch[i].coefficients = *all[i];
    last = s;
}

float VocalEqPlugin::responseDb (double frequencyHz) const
{
    // Worked out from the settings (not the filters the audio is using right now)
    const auto s = current();
    const auto sr = sampleRate;
    const auto nyq = (float) (sr * 0.45);
    double mag = Coeffs::makeHighPass (sr, juce::jlimit (20.0f, nyq, s.lowCut), 0.5412f)->getMagnitudeForFrequency (frequencyHz, sr)
               * Coeffs::makeHighPass (sr, juce::jlimit (20.0f, nyq, s.lowCut), 1.3066f)->getMagnitudeForFrequency (frequencyHz, sr);
    if (s.mud >= 0.01f)
        mag *= Coeffs::makePeakFilter (sr, juce::jlimit (50.0f, nyq, s.mudF), 1.1f, juce::Decibels::decibelsToGain (-s.mud))->getMagnitudeForFrequency (frequencyHz, sr);
    if (std::abs (s.pres) >= 0.01f)
        mag *= Coeffs::makePeakFilter (sr, juce::jlimit (500.0f, nyq, s.presF), 0.8f, juce::Decibels::decibelsToGain (s.pres))->getMagnitudeForFrequency (frequencyHz, sr);
    if (s.air >= 0.01f)
        mag *= Coeffs::makeHighShelf (sr, juce::jmin (12000.0f, nyq * 0.9f), 0.5f, juce::Decibels::decibelsToGain (s.air))->getMagnitudeForFrequency (frequencyHz, sr);
    return (float) juce::Decibels::gainToDecibels (mag, -120.0) + outputDb.getCurrentValue();
}

void VocalEqPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr)
        return;
    auto& buffer = *fc.destBuffer;
    const int start = fc.bufferStartSample, num = fc.bufferNumSamples;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || num <= 0)
        return;

    const auto s = current();
    if (s != last)
        updateFilters (s);
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue()));

    for (int c = 0; c < channels; ++c)
    {
        auto* d = buffer.getWritePointer (c, start);
        for (int i = 0; i < 5; ++i)
        {
            if (i == 2 && s.mud < 0.01f) continue;          // switched off: no filter at all
            if (i == 3 && std::abs (s.pres) < 0.01f) continue;
            if (i == 4 && s.air < 0.01f) continue;
            for (int n = 0; n < num; ++n)
                d[n] = f[c][i].processSample (d[n]);
        }
    }

    for (int n = 0; n < num; ++n)
    {
        const auto g = outGain.getNextValue();
        for (int c = 0; c < channels; ++c)
            buffer.getWritePointer (c, start)[n] *= g;
    }
}
