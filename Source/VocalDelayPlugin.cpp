#include "VocalDelayPlugin.h"

const char* VocalDelayPlugin::xmlTypeName = "gpsVocalDelay";

namespace
{
    juce::String pct (float v)                 { return juce::String (juce::roundToInt (v)) + " %"; }
    float parsePct (const juce::String& s)     { return s.getFloatValue(); }
    juce::String db (float v)                  { return v <= -59.5f ? juce::String ("off") : juce::String (v, 1) + " dB"; }
    float parseDb (const juce::String& s)      { return s.getFloatValue(); }
}

double VocalDelayPlugin::beatsFor (int index)
{
    const double beats[] = { 1.0, 0.75, 0.5, 2.0, 2.0 / 3.0, 0.25 };
    return beats[juce::jlimit (0, 5, index)];
}

VocalDelayPlugin::VocalDelayPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    timeIndex = { *this, "echo time", "vdTime", "Echo time", 1.0f, { 0.0f, 5.0f },
                  [] (float v) { return timeNames()[juce::jlimit (0, 5, juce::roundToInt (v))]; },
                  [] (const juce::String& s) { return (float) juce::jmax (0, timeNames().indexOf (s)); } };
    feedback  = { *this, "repeats",   "vdFeedback", "Repeats",    25.0f,   { 0.0f, 80.0f },  pct, parsePct };
    toneHz    = { *this, "tone",      "vdTone",     "Tone",       4500.0f, { 1500.0f, 12000.0f },
                  [] (float v) { return juce::String (v / 1000.0f, 1) + " kHz"; },
                  [] (const juce::String& s) { return s.getFloatValue() * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); } };
    ducking   = { *this, "ducking",   "vdDucking",  "Ducking",    60.0f,   { 0.0f, 100.0f }, pct, parsePct };
    width     = { *this, "width",     "vdWidth",    "Width",      70.0f,   { 0.0f, 100.0f }, pct, parsePct };
    wetDb     = { *this, "echo level", "vdWet",     "Echo level", -14.0f,  { -40.0f, 0.0f }, db, parseDb };
    dryDb     = { *this, "dry",       "vdDry",      "Dry voice",  0.0f,    { -60.0f, 0.0f }, db, parseDb };
    startTimer (250);
}

VocalDelayPlugin::~VocalDelayPlugin()
{
    stopTimer();
    notifyListenersOfDeletion();
    for (auto* p : { &timeIndex, &feedback, &toneHz, &ducking, &width, &wetDb, &dryDb })
        p->reset();
}

void VocalDelayPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto* p : { &timeIndex, &feedback, &toneHz, &ducking, &width, &wetDb, &dryDb })
        p->setFromValueTree (v);
}

void VocalDelayPlugin::timerCallback()
{
    if (fixedTempo) return;
    const auto pos = edit.getTransport().getPosition();
    bpm = edit.tempoSequence.getTempoAt (pos).getBpm();
}

void VocalDelayPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    if (! fixedTempo)
        bpm = edit.tempoSequence.getTempoAt (edit.getTransport().getPosition()).getBpm();
    const auto size = (size_t) (sampleRate * 4.5) + 4;      // up to a half note at 30 BPM
    lineL.assign (size, 0.0f);
    lineR.assign (size, 0.0f);
    reset();
}

void VocalDelayPlugin::reset()
{
    std::fill (lineL.begin(), lineL.end(), 0.0f);
    std::fill (lineR.begin(), lineR.end(), 0.0f);
    writePos = 0;
    delaySmoothed = -1.0f;
    hpL = hpR = hpInL = hpInR = lpL = lpR = 0.0f;
    env = 0.0f;
    duckGain = 1.0f;
}

void VocalDelayPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || lineL.empty())
        return;
    auto& buffer = *fc.destBuffer;
    const int start = fc.bufferStartSample, num = fc.bufferNumSamples;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || num <= 0)
        return;

    const auto sr = (float) sampleRate;
    const int size = (int) lineL.size();
    const auto target = (float) juce::jlimit (1.0, (double) size - 4.0, getDelaySeconds() * sampleRate);
    if (delaySmoothed < 0.0f) delaySmoothed = target;
    const auto glide = std::exp (-1.0f / (0.05f * sr));              // a tempo change glides over 50 ms

    const auto fb = juce::jlimit (0.0f, 0.8f, feedback.getCurrentValue() / 100.0f);
    const auto cross = juce::jlimit (0.0f, 1.0f, width.getCurrentValue() / 100.0f);
    const auto wet = juce::Decibels::decibelsToGain (wetDb.getCurrentValue(), -40.0f);
    const auto dry = dryDb.getCurrentValue() <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (dryDb.getCurrentValue());
    const auto duck = juce::jlimit (0.0f, 1.0f, ducking.getCurrentValue() / 100.0f);
    const auto hpA = std::exp (-2.0f * juce::MathConstants<float>::pi * 280.0f / sr);       // echoes without the low boom
    const auto lpA = std::exp (-2.0f * juce::MathConstants<float>::pi * juce::jlimit (500.0f, sr * 0.45f, toneHz.getCurrentValue()) / sr);
    const auto envUp = std::exp (-1.0f / (0.005f * sr)), envDown = std::exp (-1.0f / (0.08f * sr));
    const auto duckDown = std::exp (-1.0f / (0.03f * sr)), duckUp = std::exp (-1.0f / (0.15f * sr));   // ducks fast, opens over 150 ms

    float* d[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (channels > 1 ? 1 : 0, start) };
    auto readAt = [size] (const std::vector<float>& line, float pos)
    {
        while (pos < 0.0f) pos += (float) size;
        const int i0 = (int) pos % size, i1 = (i0 + 1) % size;
        const auto f = pos - std::floor (pos);
        return line[(size_t) i0] + (line[(size_t) i1] - line[(size_t) i0]) * f;
    };

    for (int n = 0; n < num; ++n)
    {
        const auto inL = d[0][n], inR = channels > 1 ? d[1][n] : inL;
        const auto in = 0.5f * (inL + inR);

        delaySmoothed = glide * delaySmoothed + (1.0f - glide) * target;
        auto yL = readAt (lineL, (float) writePos - delaySmoothed);
        auto yR = readAt (lineR, (float) writePos - delaySmoothed);

        // Darker and without the boom, each time round
        hpL = hpA * (hpL + yL - hpInL); hpInL = yL;
        hpR = hpA * (hpR + yR - hpInR); hpInR = yR;
        lpL = lpA * lpL + (1.0f - lpA) * hpL;
        lpR = lpA * lpR + (1.0f - lpA) * hpR;
        yL = lpL; yR = lpR;

        // Left and right in turn (width), fed back softer
        const auto toL = in + fb * ((1.0f - cross) * yL + cross * yR);
        const auto toR = in * (1.0f - cross) + fb * ((1.0f - cross) * yR + cross * yL);
        lineL[(size_t) writePos] = toL;
        lineR[(size_t) writePos] = toR;
        writePos = (writePos + 1) % size;

        // Ducking: quieter while the voice sings, open in the gaps
        const auto a = std::abs (in);
        env = a > env ? envUp * env + (1.0f - envUp) * a : envDown * env + (1.0f - envDown) * a;
        const auto levelDb = juce::Decibels::gainToDecibels (env, -100.0f);
        const auto singing = juce::jlimit (0.0f, 1.0f, (levelDb + 42.0f) / 18.0f);
        const auto want = 1.0f - duck * 0.85f * singing;
        const auto k = want < duckGain ? duckDown : duckUp;
        duckGain = k * duckGain + (1.0f - k) * want;

        const auto g = wet * duckGain;
        d[0][n] = dry * inL + g * yL;
        if (channels > 1) d[1][n] = dry * inR + g * yR;
    }
}
