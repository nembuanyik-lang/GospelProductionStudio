#include "MixTools.h"

const char* ClassicCompPlugin::xmlTypeName = "gpsClassicComp";
const char* TapePlugin::xmlTypeName        = "gpsTape";
const char* WidthPlugin::xmlTypeName       = "gpsWidth";
const char* ChannelEqPlugin::xmlTypeName   = "gpsChannelEq";
const char* PunchPlugin::xmlTypeName       = "gpsPunch";

namespace
{
    juce::String db (float v)              { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }
    float parse (const juce::String& s)    { return s.getFloatValue(); }
    juce::String pct (float v)             { return juce::String (juce::roundToInt (v)) + " %"; }
    juce::String hz (float v)              { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
    float parseHz (const juce::String& s)  { return s.getFloatValue() * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }
    juce::String ms (float v)              { return juce::String (v < 10.0f ? v : (float) juce::roundToInt (v), v < 10.0f ? 1 : 0) + " ms"; }

    float softKneeGain (float x, float threshold, float ratio, float knee)
    {
        const auto over = x - threshold;
        const auto slope = 1.0f / ratio - 1.0f;
        if (2.0f * over < -knee) return 0.0f;
        if (2.0f * std::abs (over) <= knee) { const auto t = over + knee * 0.5f; return slope * t * t / (2.0f * knee); }
        return slope * over;
    }

    template <typename P> void resetAll (std::initializer_list<P*> ps) { for (auto* p : ps) p->reset(); }
    template <typename P> void restoreAll (std::initializer_list<P*> ps, const juce::ValueTree& v) { for (auto* p : ps) p->setFromValueTree (v); }
}

//==============================================================================
//  Classic compressor
//==============================================================================
ClassicCompPlugin::ClassicCompPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    style       = { *this, "style",     "ccStyle",     "Character", 0.0f, { 0.0f, 2.0f },
                    [] (float v) { return styleNames()[juce::jlimit (0, 2, juce::roundToInt (v))]; },
                    [] (const juce::String& s) { return (float) juce::jmax (0, styleNames().indexOf (s)); } };
    thresholdDb = { *this, "threshold db", "ccThreshold", "Threshold", -18.0f, { -40.0f, 0.0f }, db, parse };
    ratio       = { *this, "ratio",     "ccRatio",     "Ratio",      4.0f, { 1.2f, 20.0f },
                    [] (float v) { return juce::String (v, 1) + " : 1"; }, parse };
    attackMs    = { *this, "attack",    "ccAttack",    "Attack",    10.0f, { 0.1f, 80.0f }, ms, parse };
    releaseMs   = { *this, "release",   "ccRelease",   "Release",  150.0f, { 20.0f, 1500.0f }, ms, parse };
    mix         = { *this, "mix",       "ccMix",       "Mix",      100.0f, { 0.0f, 100.0f }, pct, parse };
    outputDb    = { *this, "output",    "ccOutput",    "Output",     0.0f, { -12.0f, 12.0f }, db, parse };
}

ClassicCompPlugin::~ClassicCompPlugin()
{
    notifyListenersOfDeletion();
    resetAll ({ &style, &thresholdDb, &ratio, &attackMs, &releaseMs, &mix, &outputDb });
}

void ClassicCompPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    restoreAll ({ &style, &thresholdDb, &ratio, &attackMs, &releaseMs, &mix, &outputDb }, v);
}

float ClassicCompPlugin::makeUpDb() const
{
    // About what a typical part loses (its body around -12 dB), given back by half
    const auto knee = juce::roundToInt (style.getCurrentValue()) == 1 ? 2.0f : juce::roundToInt (style.getCurrentValue()) == 0 ? 10.0f : 4.0f;
    return -0.5f * softKneeGain (-10.0f, thresholdDb.getCurrentValue(), ratio.getCurrentValue(), knee);
}

void ClassicCompPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    outGain.reset (sampleRate, 0.05);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue() + makeUpDb()));
    reset();
}

void ClassicCompPlugin::reset()
{
    env = gr = held = 0.0f;
    reduction = 0.0f;
}

void ClassicCompPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr) return;
    auto& buffer = *fc.destBuffer;
    const int start = fc.bufferStartSample, num = fc.bufferNumSamples;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || num <= 0) return;

    const auto sr = (float) sampleRate;
    auto coef = [sr] (float seconds) { return std::exp (-1.0f / (juce::jmax (1.0e-5f, seconds) * sr)); };
    const int st = juce::jlimit (0, 2, juce::roundToInt (style.getCurrentValue()));
    const auto thr = thresholdDb.getCurrentValue(), rat = ratio.getCurrentValue();
    const auto knee = st == 1 ? 2.0f : st == 0 ? 10.0f : 4.0f;
    // The character: how the level is heard and how fast it lets go
    const auto att = coef ((st == 1 ? 0.25f : 1.0f) * attackMs.getCurrentValue() * 0.001f);
    const auto relBase = releaseMs.getCurrentValue() * 0.001f;
    const auto detA = coef (st == 1 ? 0.0002f : 0.012f);     // FET hears peaks, the others the body
    const auto wet = mix.getCurrentValue() / 100.0f;
    const auto dt = 1.0f / sr;
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue() + makeUpDb()));

    float* d[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (channels > 1 ? 1 : 0, start) };
    float most = 0.0f;
    for (int n = 0; n < num; ++n)
    {
        float x = 0.0f;
        for (int c = 0; c < channels; ++c) x = juce::jmax (x, std::abs (d[c][n]));
        env = st == 1 ? (x > env ? x : detA * env + (1.0f - detA) * x)
                      : std::sqrt (detA * env * env + (1.0f - detA) * x * x);
        const auto want = -softKneeGain (juce::Decibels::gainToDecibels (env, -120.0f), thr, rat, knee);
        // Smooth and Glue let go faster after a short peak, slower after a long passage
        held = gr > 1.0f ? juce::jmin (2.0f, held + dt) : juce::jmax (0.0f, held - 2.0f * dt);
        const auto rel = coef (st == 1 ? relBase : relBase * (0.5f + 0.8f * juce::jmin (1.0f, held / 1.2f)));
        gr = want > gr ? att * gr + (1.0f - att) * want : rel * gr + (1.0f - rel) * want;
        const auto g = juce::Decibels::decibelsToGain (-gr);
        const auto og = outGain.getNextValue();
        for (int c = 0; c < channels; ++c)
        {
            const auto in = d[c][n];
            auto y = in * g;
            if (st == 1 && gr > 0.5f)                        // the FET's bite when it works hard
                y = std::tanh (y * (1.0f + 0.03f * gr)) / (1.0f + 0.03f * gr);
            d[c][n] = in * (1.0f - wet) + y * og * wet;     // Mix: the natural sound under the compressed one
        }
        most = juce::jmax (most, gr);
    }
    reduction = most;
    if (most > maxReduction.load()) maxReduction = most;
}

//==============================================================================
//  Tape warmth
//==============================================================================
TapePlugin::TapePlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    drive    = { *this, "drive",    "tpDrive",  "Drive",     6.0f, { 0.0f, 24.0f }, db, parse };
    bump     = { *this, "bump",     "tpBump",   "Low bump",  1.5f, { 0.0f, 4.0f }, db, parse };
    softTop  = { *this, "soft top", "tpTop",    "Soft top", 16000.0f, { 6000.0f, 20000.0f }, hz, parseHz };
    mix      = { *this, "mix",      "tpMix",    "Mix",     100.0f, { 0.0f, 100.0f }, pct, parse };
    outputDb = { *this, "output",   "tpOutput", "Output",    0.0f, { -12.0f, 12.0f }, db, parse };
}

TapePlugin::~TapePlugin()
{
    notifyListenersOfDeletion();
    resetAll ({ &drive, &bump, &softTop, &mix, &outputDb });
}

void TapePlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    restoreAll ({ &drive, &bump, &softTop, &mix, &outputDb }, v);
}

void TapePlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    maxBlock = juce::jmax (64, info.blockSizeSamples);
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
    oversampling->initProcessing ((size_t) maxBlock);
    dry.setSize (2, maxBlock);
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 1 };
    for (int c = 0; c < 2; ++c) { bumpFilter[c].prepare (spec); topFilter[c].prepare (spec); }
    lastBump = lastTop = -100.0f;
    reset();
}

void TapePlugin::reset()
{
    if (oversampling) oversampling->reset();
    for (int c = 0; c < 2; ++c) { bumpFilter[c].reset(); topFilter[c].reset(); dcIn[c] = dcOut[c] = 0.0f; }
}

void TapePlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || oversampling == nullptr) return;
    auto& buffer = *fc.destBuffer;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0 || fc.bufferNumSamples <= 0) return;

    if (std::abs (bump.getCurrentValue() - lastBump) > 0.01f || std::abs (softTop.getCurrentValue() - lastTop) > 1.0f)
    {
        lastBump = bump.getCurrentValue();
        lastTop = softTop.getCurrentValue();
        auto b = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, 85.0, 0.9f, juce::Decibels::decibelsToGain (lastBump));
        auto t = juce::dsp::IIR::Coefficients<float>::makeLowPass (sampleRate, juce::jmin ((double) lastTop, sampleRate * 0.45), 0.6f);
        for (int c = 0; c < 2; ++c) { *bumpFilter[c].coefficients = *b; *topFilter[c].coefficients = *t; }
    }

    // Drive into a soft, slightly uneven curve (tape's gentle even harmonics); the level is matched after it
    const auto k = juce::Decibels::decibelsToGain (drive.getCurrentValue());
    constexpr float bias = 0.08f;
    const auto tb = std::tanh (k * bias);
    const auto norm = k * (1.0f - tb * tb);                       // slope 1 at silence
    const auto wet = mix.getCurrentValue() / 100.0f;
    // Driven harder, the loud parts are squashed: given back so the level stays about the same
    const auto out = juce::Decibels::decibelsToGain (outputDb.getCurrentValue()) * (1.0f + 0.035f * drive.getCurrentValue());
    const auto dcA = std::exp (-2.0f * juce::MathConstants<float>::pi * 8.0f / (float) sampleRate);

    for (int pos = 0; pos < fc.bufferNumSamples; pos += maxBlock)
    {
        const int num = juce::jmin (maxBlock, fc.bufferNumSamples - pos);
        const int start = fc.bufferStartSample + pos;
        for (int c = 0; c < channels; ++c) dry.copyFrom (c, 0, buffer, c, start, num);

        float* chans[2] = { buffer.getWritePointer (0, start), buffer.getWritePointer (channels > 1 ? 1 : 0, start) };
        juce::dsp::AudioBlock<float> block (chans, (size_t) channels, (size_t) num);
        auto up = oversampling->processSamplesUp (block);
        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            auto* p = up.getChannelPointer (c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                p[i] = (std::tanh (k * (p[i] + bias)) - tb) / norm;
        }
        oversampling->processSamplesDown (block);

        for (int c = 0; c < channels; ++c)
        {
            auto* p = chans[c];
            for (int i = 0; i < num; ++i)
            {
                auto y = topFilter[c].processSample (bumpFilter[c].processSample (p[i]));
                dcOut[c] = dcA * (dcOut[c] + y - dcIn[c]);           // remove the offset the uneven curve adds
                dcIn[c] = y;
                y = dcOut[c];
                p[i] = (dry.getSample (c, i) * (1.0f - wet) + y * wet) * out;
            }
        }
    }
}

//==============================================================================
//  Stereo width
//==============================================================================
WidthPlugin::WidthPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    width       = { *this, "width",      "wdWidth", "Width", 130.0f, { 0.0f, 200.0f },
                    [] (float v) { return v < 1.0f ? juce::String ("mono") : juce::String (juce::roundToInt (v)) + " %"; }, parse };
    monoBelowHz = { *this, "mono below", "wdMono",  "Bass in the middle below", 150.0f, { 20.0f, 400.0f },
                    [] (float v) { return v <= 21.0f ? juce::String ("off") : hz (v); }, parseHz };
}

WidthPlugin::~WidthPlugin()
{
    notifyListenersOfDeletion();
    resetAll ({ &width, &monoBelowHz });
}

void WidthPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v) { restoreAll ({ &width, &monoBelowHz }, v); }

void WidthPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, info.blockSizeSamples), 1 };
    sideHigh1.prepare (spec);
    sideHigh2.prepare (spec);
    lastFreq = -1.0f;
    reset();
}

void WidthPlugin::reset()   { sideHigh1.reset(); sideHigh2.reset(); }

void WidthPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() < 2 || fc.bufferNumSamples <= 0) return;
    auto& b = *fc.destBuffer;
    const auto f = monoBelowHz.getCurrentValue();
    if (std::abs (f - lastFreq) > 0.5f)
    {
        lastFreq = f;
        auto c1 = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate, juce::jmax (20.0f, f), 0.5412f);
        auto c2 = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate, juce::jmax (20.0f, f), 1.3066f);
        *sideHigh1.coefficients = *c1;
        *sideHigh2.coefficients = *c2;
    }
    const auto w = width.getCurrentValue() / 100.0f;
    const bool monoBass = f > 21.0f;
    auto* l = b.getWritePointer (0, fc.bufferStartSample);
    auto* r = b.getWritePointer (1, fc.bufferStartSample);
    for (int i = 0; i < fc.bufferNumSamples; ++i)
    {
        const auto mid = 0.5f * (l[i] + r[i]);
        auto side = 0.5f * (l[i] - r[i]);
        if (monoBass) side = sideHigh2.processSample (sideHigh1.processSample (side));
        side *= w;
        l[i] = mid + side;
        r[i] = mid - side;
    }
}

//==============================================================================
//  Channel EQ
//==============================================================================
ChannelEqPlugin::ChannelEqPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    auto q = [] (float v) { return "Q " + juce::String (v, 2); };
    lowCut      = { *this, "low cut",         "ceLowCut",  "Low cut",           20.0f,   { 20.0f, 500.0f },
                    [] (float v) { return v <= 20.5f ? juce::String ("off") : hz (v); }, parseHz };
    lowShelfHz  = { *this, "low shelf freq",  "ceLsF",     "Low shelf at",     100.0f,   { 30.0f, 400.0f }, hz, parseHz };
    lowShelfDb  = { *this, "low shelf",       "ceLsG",     "Low shelf",          0.0f,   { -12.0f, 12.0f }, db, parse };
    bell1Hz     = { *this, "bell 1 freq",     "ceB1F",     "Bell 1 at",        400.0f,   { 60.0f, 4000.0f }, hz, parseHz };
    bell1Db     = { *this, "bell 1",          "ceB1G",     "Bell 1",             0.0f,   { -15.0f, 15.0f }, db, parse };
    bell1Q      = { *this, "bell 1 width",    "ceB1Q",     "Bell 1 width",       1.0f,   { 0.3f, 8.0f }, q, parse };
    bell2Hz     = { *this, "bell 2 freq",     "ceB2F",     "Bell 2 at",       2500.0f,   { 300.0f, 16000.0f }, hz, parseHz };
    bell2Db     = { *this, "bell 2",          "ceB2G",     "Bell 2",             0.0f,   { -15.0f, 15.0f }, db, parse };
    bell2Q      = { *this, "bell 2 width",    "ceB2Q",     "Bell 2 width",       1.0f,   { 0.3f, 8.0f }, q, parse };
    highShelfHz = { *this, "high shelf freq", "ceHsF",     "High shelf at",   8000.0f,   { 2000.0f, 18000.0f }, hz, parseHz };
    highShelfDb = { *this, "high shelf",      "ceHsG",     "High shelf",         0.0f,   { -12.0f, 12.0f }, db, parse };
    highCut     = { *this, "high cut",        "ceHighCut", "High cut",       20000.0f,   { 2000.0f, 20000.0f },
                    [] (float v) { return v >= 19900.0f ? juce::String ("off") : hz (v); }, parseHz };
    outputDb    = { *this, "output",          "ceOutput",  "Output",             0.0f,   { -12.0f, 12.0f }, db, parse };
}

ChannelEqPlugin::~ChannelEqPlugin()
{
    notifyListenersOfDeletion();
    resetAll ({ &lowCut, &lowShelfHz, &lowShelfDb, &bell1Hz, &bell1Db, &bell1Q, &bell2Hz, &bell2Db, &bell2Q, &highShelfHz, &highShelfDb, &highCut, &outputDb });
}

void ChannelEqPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    restoreAll ({ &lowCut, &lowShelfHz, &lowShelfDb, &bell1Hz, &bell1Db, &bell1Q, &bell2Hz, &bell2Db, &bell2Q, &highShelfHz, &highShelfDb, &highCut, &outputDb }, v);
}

std::array<float, 13> ChannelEqPlugin::current() const
{
    return { lowCut.getCurrentValue(), lowShelfHz.getCurrentValue(), lowShelfDb.getCurrentValue(), bell1Hz.getCurrentValue(), bell1Db.getCurrentValue(),
             bell1Q.getCurrentValue(), bell2Hz.getCurrentValue(), bell2Db.getCurrentValue(), bell2Q.getCurrentValue(), highShelfHz.getCurrentValue(),
             highShelfDb.getCurrentValue(), highCut.getCurrentValue(), outputDb.getCurrentValue() };
}

std::array<ChannelEqPlugin::Coeffs::Ptr, 8> ChannelEqPlugin::design() const
{
    const auto s = current();
    const auto sr = sampleRate;
    const auto nyq = (float) (sr * 0.45);
    auto lim = [nyq] (float f) { return juce::jlimit (20.0f, nyq, f); };
    return {
        Coeffs::makeHighPass (sr, lim (s[0]), 0.5412f), Coeffs::makeHighPass (sr, lim (s[0]), 1.3066f),
        Coeffs::makeLowShelf (sr, lim (s[1]), 0.7f, juce::Decibels::decibelsToGain (s[2])),
        Coeffs::makePeakFilter (sr, lim (s[3]), s[5], juce::Decibels::decibelsToGain (s[4])),
        Coeffs::makePeakFilter (sr, lim (s[6]), s[8], juce::Decibels::decibelsToGain (s[7])),
        Coeffs::makeHighShelf (sr, lim (s[9]), 0.7f, juce::Decibels::decibelsToGain (s[10])),
        Coeffs::makeLowPass (sr, lim (s[11]), 0.5412f), Coeffs::makeLowPass (sr, lim (s[11]), 1.3066f)
    };
}

float ChannelEqPlugin::responseDb (double freq) const
{
    const auto s = current();
    const auto c = design();
    double mag = 1.0;
    for (size_t i = 0; i < c.size(); ++i)
    {
        if ((i <= 1 && s[0] <= 20.5f) || (i >= 6 && s[11] >= 19900.0f)) continue;
        mag *= c[i]->getMagnitudeForFrequency (freq, sampleRate);
    }
    return (float) juce::Decibels::gainToDecibels (mag, -120.0) + s[12];
}

void ChannelEqPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, info.blockSizeSamples), 1 };
    for (auto& ch : f) for (auto& x : ch) x.prepare (spec);
    last.fill (-12345.0f);
    outGain.reset (sampleRate, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputDb.getCurrentValue()));
    reset();
}

void ChannelEqPlugin::reset()   { for (auto& ch : f) for (auto& x : ch) x.reset(); }

void ChannelEqPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr) return;
    auto& b = *fc.destBuffer;
    const int channels = juce::jmin (2, b.getNumChannels()), num = fc.bufferNumSamples;
    if (channels == 0 || num <= 0) return;
    const auto s = current();
    if (s != last)
    {
        const auto c = design();
        for (auto& ch : f) for (size_t i = 0; i < 8; ++i) *ch[i].coefficients = *c[i];
        last = s;
    }
    outGain.setTargetValue (juce::Decibels::decibelsToGain (s[12]));
    for (int c = 0; c < channels; ++c)
    {
        auto* d = b.getWritePointer (c, fc.bufferStartSample);
        for (int i = 0; i < 8; ++i)
        {
            if ((i <= 1 && s[0] <= 20.5f) || (i == 2 && std::abs (s[2]) < 0.01f) || (i == 3 && std::abs (s[4]) < 0.01f)
                || (i == 4 && std::abs (s[7]) < 0.01f) || (i == 5 && std::abs (s[10]) < 0.01f) || (i >= 6 && s[11] >= 19900.0f))
                continue;                                    // a band left flat is not used at all
            for (int n = 0; n < num; ++n) d[n] = f[c][i].processSample (d[n]);
        }
    }
    for (int n = 0; n < num; ++n)
    {
        const auto g = outGain.getNextValue();
        for (int c = 0; c < channels; ++c) b.getWritePointer (c, fc.bufferStartSample)[n] *= g;
    }
}

//==============================================================================
//  Punch (transient shaper)
//==============================================================================
PunchPlugin::PunchPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    auto signedPct = [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " %"; };
    attack   = { *this, "attack",  "puAttack",  "Attack",   30.0f, { -100.0f, 100.0f }, signedPct, parse };
    sustain  = { *this, "sustain", "puSustain", "Ring",      0.0f, { -100.0f, 100.0f }, signedPct, parse };
    outputDb = { *this, "output",  "puOutput",  "Output",    0.0f, { -12.0f, 12.0f }, db, parse };
}

PunchPlugin::~PunchPlugin()
{
    notifyListenersOfDeletion();
    resetAll ({ &attack, &sustain, &outputDb });
}

void PunchPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v) { restoreAll ({ &attack, &sustain, &outputDb }, v); }

void PunchPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    reset();
}

void PunchPlugin::reset()   { fast = slow = 0.0f; gainDb = 0.0f; }

void PunchPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr) return;
    auto& b = *fc.destBuffer;
    const int channels = juce::jmin (2, b.getNumChannels()), num = fc.bufferNumSamples;
    if (channels == 0 || num <= 0) return;
    const auto sr = (float) sampleRate;
    auto coef = [sr] (float s) { return std::exp (-1.0f / (s * sr)); };
    const auto fUp = coef (0.0005f), fDown = coef (0.04f), sUp = coef (0.02f), sDown = coef (0.25f), gA = coef (0.002f);
    const auto atk = attack.getCurrentValue() / 100.0f, sus = sustain.getCurrentValue() / 100.0f;
    const auto out = juce::Decibels::decibelsToGain (outputDb.getCurrentValue());
    float* d[2] = { b.getWritePointer (0, fc.bufferStartSample), b.getWritePointer (channels > 1 ? 1 : 0, fc.bufferStartSample) };
    for (int n = 0; n < num; ++n)
    {
        float x = 0.0f;
        for (int c = 0; c < channels; ++c) x = juce::jmax (x, std::abs (d[c][n]));
        fast = x > fast ? fUp * fast + (1.0f - fUp) * x : fDown * fast + (1.0f - fDown) * x;
        slow = x > slow ? sUp * slow + (1.0f - sUp) * x : sDown * slow + (1.0f - sDown) * x;
        const auto fd = juce::Decibels::gainToDecibels (fast, -100.0f), sd = juce::Decibels::gainToDecibels (slow, -100.0f);
        // The moment of the hit: fast above slow. The ring after it: slow above fast.
        const auto want = juce::jlimit (-12.0f, 12.0f, atk * 0.8f * juce::jmax (0.0f, fd - sd) + sus * 0.8f * juce::jmax (0.0f, sd - fd));
        gainDb = gA * gainDb + (1.0f - gA) * want;
        const auto g = juce::Decibels::decibelsToGain (gainDb) * out;
        for (int c = 0; c < channels; ++c) d[c][n] *= g;
    }
}
