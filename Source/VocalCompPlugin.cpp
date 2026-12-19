#include "VocalCompPlugin.h"

const char* VocalCompPlugin::xmlTypeName = "gpsVocalComp";

namespace
{
    juce::String amountText (float v)  { return v < 0.05f ? juce::String ("off") : juce::String (v, 1); }
    float parseAmount (const juce::String& s) { return s.getFloatValue(); }
}

VocalCompPlugin::VocalCompPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    peaks     = { *this, "peak control", "vcPeaks",   "Peak control", 4.0f, { 0.0f, 10.0f }, amountText, parseAmount };
    smoothing = { *this, "smoothing",    "vcSmooth",  "Smoothing",    5.0f, { 0.0f, 10.0f }, amountText, parseAmount };
    warmth    = { *this, "warmth",       "vcWarmth",  "Warmth",       3.0f, { 0.0f, 10.0f }, amountText, parseAmount };
    outputDb  = { *this, "output",       "vcOutput",  "Output",       0.0f, { -12.0f, 12.0f },
                  [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; },
                  [] (const juce::String& s) { return s.getFloatValue(); } };
}

VocalCompPlugin::~VocalCompPlugin()
{
    notifyListenersOfDeletion();
    for (auto* p : { &peaks, &smoothing, &warmth, &outputDb })
        p->reset();
}

void VocalCompPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto* p : { &peaks, &smoothing, &warmth, &outputDb })
        p->setFromValueTree (v);
}

VocalCompPlugin::Stage VocalCompPlugin::peakStage (float a)
{
    a = juce::jlimit (0.0f, 10.0f, a);
    return { -3.0f - 1.7f * a, 8.0f, 4.0f };             // 0: only above -3 dB, 10: above -20 dB
}

VocalCompPlugin::Stage VocalCompPlugin::smoothStage (float a)
{
    a = juce::jlimit (0.0f, 10.0f, a);
    return { -12.0f - 2.0f * a, 2.0f + 0.2f * a, 10.0f }; // 0: from -12 dB at 2:1, 10: from -32 dB at 4:1
}

float VocalCompPlugin::gainComputerDb (float x, const Stage& s)
{
    const auto over = x - s.thresholdDb;
    const auto slope = 1.0f / s.ratio - 1.0f;
    if (2.0f * over < -s.kneeDb) return 0.0f;
    if (2.0f * std::abs (over) <= s.kneeDb)
    {
        const auto t = over + s.kneeDb * 0.5f;
        return slope * t * t / (2.0f * s.kneeDb);
    }
    return slope * over;
}

float VocalCompPlugin::makeUpDb() const
{
    // About what a sung line at a normal recording level loses: its loud notes
    // (-8 dB peaks) in the first stage, its body (-16 dB) in the second
    const auto p = peaks.getCurrentValue(), s = smoothing.getCurrentValue();
    float db = 0.0f;
    if (p >= 0.05f) db -= 0.5f * gainComputerDb (-8.0f, peakStage (p));
    if (s >= 0.05f) db -= 0.8f * gainComputerDb (-16.0f, smoothStage (s));
    return db;
}

void VocalCompPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    outGain.reset (sampleRate, 0.05);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue() + makeUpDb()));
    reset();
}

void VocalCompPlugin::reset()
{
    for (int c = 0; c < 2; ++c) { hpState[c] = hpPrev[c] = dcIn[c] = dcOut[c] = 0.0f; }
    env1 = gr1 = rms2 = gr2 = held = 0.0f;
    peakNow = smoothNow = 0.0f;
}

void VocalCompPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr)
        return;
    auto& buffer = *fc.destBuffer;
    const int start = fc.bufferStartSample, num = fc.bufferNumSamples;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || num <= 0)
        return;

    const auto sr = (float) sampleRate;
    auto coef = [sr] (float seconds) { return std::exp (-1.0f / (seconds * sr)); };

    const auto pAmount = peaks.getCurrentValue(), sAmount = smoothing.getCurrentValue(), wAmount = warmth.getCurrentValue();
    const bool usePeaks = pAmount >= 0.05f, useSmooth = sAmount >= 0.05f, useWarmth = wAmount >= 0.05f;
    const auto st1 = peakStage (pAmount), st2 = smoothStage (sAmount);

    const auto hpA   = coef (1.0f / (2.0f * juce::MathConstants<float>::pi * 120.0f));   // detector low cut at 120 Hz
    const auto att1  = coef (0.0008f), rel1 = coef (0.080f);
    const auto gAtt1 = coef (0.0005f), gRel1 = coef (0.060f);
    const auto rmsA  = coef (0.010f);
    const auto gAtt2 = coef (0.012f);
    const auto dcA   = coef (1.0f / (2.0f * juce::MathConstants<float>::pi * 8.0f));
    const auto dt    = 1.0f / sr;
    constexpr float safeFrom = 0.708f, safeCeiling = 0.944f;     // -3 dB, never above -0.5 dB

    // Warmth: a soft, slightly uneven curve (even harmonics, like a tube), mixed in
    const auto drive = 1.0f + 0.15f * wAmount;
    const auto bias  = 0.12f;
    const auto tb    = std::tanh (drive * bias);
    const auto norm  = drive * (1.0f - tb * tb);                 // slope 1 at silence: quiet sounds unchanged
    const auto wet   = 0.05f * wAmount;                          // 10: half of the coloured sound

    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue() + makeUpDb()));

    float* d[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (channels > 1 ? 1 : 0, start) };
    float most1 = 0.0f, most2 = 0.0f;

    for (int n = 0; n < num; ++n)
    {
        // Detector: the louder channel, without the lowest frequencies
        float det = 0.0f;
        for (int c = 0; c < channels; ++c)
        {
            const auto x = d[c][n];
            hpState[c] = hpA * (hpState[c] + x - hpPrev[c]);
            hpPrev[c] = x;
            det = juce::jmax (det, std::abs (hpState[c]));
        }

        // Stage 1: fast peak catcher
        float g1 = 1.0f;
        if (usePeaks)
        {
            env1 = det > env1 ? att1 * env1 + (1.0f - att1) * det : rel1 * env1 + (1.0f - rel1) * det;
            const auto want = -gainComputerDb (juce::Decibels::gainToDecibels (env1, -120.0f), st1);
            gr1 = want > gr1 ? gAtt1 * gr1 + (1.0f - gAtt1) * want : gRel1 * gr1 + (1.0f - gRel1) * want;
            g1 = juce::Decibels::decibelsToGain (-gr1);
        }

        // Stage 2: slow, smooth levelling of what the first stage lets through
        float g2 = 1.0f;
        if (useSmooth)
        {
            const auto x2 = det * g1;
            rms2 = rmsA * rms2 + (1.0f - rmsA) * x2 * x2;
            const auto levelDb = 0.5f * juce::Decibels::gainToDecibels (rms2, -240.0f) + 3.0f;   // RMS to about peak scale
            const auto want = -gainComputerDb (levelDb, st2);
            // Lets go fast after a short loud word, slowly after a long strong passage
            held = gr2 > 1.0f ? juce::jmin (2.0f, held + dt) : juce::jmax (0.0f, held - 2.0f * dt);
            const auto rel2 = coef (0.06f + 0.35f * juce::jmin (1.0f, held / 1.5f));
            gr2 = want > gr2 ? gAtt2 * gr2 + (1.0f - gAtt2) * want : rel2 * gr2 + (1.0f - rel2) * want;
            g2 = juce::Decibels::decibelsToGain (-gr2);
        }

        const auto og = outGain.getNextValue();
        for (int c = 0; c < channels; ++c)
        {
            auto y = d[c][n] * g1 * g2;
            if (useWarmth)
            {
                const auto sat = (std::tanh (drive * (y + bias)) - tb) / norm;
                const auto mixed = y + wet * (sat - y);
                // Remove the small offset the uneven curve adds
                dcOut[c] = dcA * (dcOut[c] + mixed - dcIn[c]);
                dcIn[c] = mixed;
                y = dcOut[c];
            }
            y *= og;
            // Safety: the very first instant of a sudden shout (before the fast stage has
            // reacted) is rounded off softly instead of clipping; below -3 dB nothing changes
            const auto a = std::abs (y);
            if (a > safeFrom)
                y = std::copysign (safeFrom + (safeCeiling - safeFrom) * std::tanh ((a - safeFrom) / (safeCeiling - safeFrom)), y);
            d[c][n] = y;
        }
        most1 = juce::jmax (most1, gr1);
        most2 = juce::jmax (most2, gr2);
    }

    peakNow = usePeaks ? most1 : 0.0f;
    smoothNow = useSmooth ? most2 : 0.0f;
    if (peakNow.load() > peakMax.load())     peakMax = peakNow.load();
    if (smoothNow.load() > smoothMax.load()) smoothMax = smoothNow.load();
}
