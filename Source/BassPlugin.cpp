#include "BassPlugin.h"

const char* BassPlugin::xmlTypeName = "GospelBass";

const std::vector<BassPlugin::Preset>& BassPlugin::presets()
{
    static const std::vector<Preset> list {
        //  name                        tone   pickup pluck  slap   mute   sub    drive  punch  sustain
        { "Gospel Finger (warm)",       0.45f, 0.25f, 0.00f, 0.00f, 0.10f, 0.35f, 0.10f, 0.50f, 1.0f },
        { "Old-School (flatwound)",     0.30f, 0.00f, 0.00f, 0.00f, 0.40f, 0.20f, 0.15f, 0.45f, 0.8f },
        { "Bridge Growl",               0.65f, 0.85f, 0.15f, 0.00f, 0.05f, 0.15f, 0.25f, 0.55f, 1.0f },
        { "Pick (punchy)",              0.70f, 0.50f, 1.00f, 0.00f, 0.10f, 0.10f, 0.20f, 0.65f, 1.0f },
        { "Slap (praise break)",        0.80f, 0.70f, 0.30f, 1.00f, 0.00f, 0.20f, 0.10f, 0.70f, 0.9f },
        { "Muted Thump",                0.35f, 0.20f, 0.00f, 0.00f, 0.90f, 0.30f, 0.10f, 0.50f, 1.0f },
        { "Modern Gospel Sub",          0.35f, 0.30f, 0.00f, 0.00f, 0.20f, 0.90f, 0.05f, 0.60f, 1.2f },
        { "Makossa / Highlife",         0.70f, 0.60f, 0.40f, 0.20f, 0.15f, 0.15f, 0.10f, 0.60f, 0.9f },
    };
    return list;
}

BassPlugin::BassPlugin (te::PluginCreationInfo info)
    : te::Plugin (info)
{
    auto* um = getUndoManager();
    const auto& p = presets().front();
    tone.referTo (state, "tone", um, p.tone);
    pickupPos.referTo (state, "pickup", um, p.pickupPos);
    pluck.referTo (state, "pluck", um, p.pluck);
    slap.referTo (state, "slap", um, p.slap);
    mute.referTo (state, "mute", um, p.mute);
    sub.referTo (state, "sub", um, p.sub);
    drive.referTo (state, "drive", um, p.drive);
    punch.referTo (state, "punch", um, p.punch);
    sustain.referTo (state, "sustain", um, p.sustain);
    volumeDb.referTo (state, "volumeDb", um, 0.0f);
    presetName.referTo (state, "preset", um, p.name);
    refreshSettings();
}

BassPlugin::~BassPlugin()
{
    notifyListenersOfDeletion();
}

void BassPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
        refreshSettings();
    te::Plugin::valueTreePropertyChanged (v, id);
}

void BassPlugin::refreshSettings()
{
    aTone = juce::jlimit (0.0f, 1.0f, tone.get());
    aPickup = juce::jlimit (0.0f, 1.0f, pickupPos.get());
    aPluck = juce::jlimit (0.0f, 1.0f, pluck.get());
    aSlap = juce::jlimit (0.0f, 1.0f, slap.get());
    aMute = juce::jlimit (0.0f, 1.0f, mute.get());
    aSub = juce::jlimit (0.0f, 1.0f, sub.get());
    aDrive = juce::jlimit (0.0f, 1.0f, drive.get());
    aPunch = juce::jlimit (0.0f, 1.0f, punch.get());
    aSustain = juce::jlimit (0.5f, 2.0f, sustain.get());
    aGain = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 12.0f, volumeDb.get()));
}

void BassPlugin::applyPreset (const Preset& p)
{
    tone = p.tone; pickupPos = p.pickupPos; pluck = p.pluck; slap = p.slap; mute = p.mute;
    sub = p.sub; drive = p.drive; punch = p.punch; sustain = p.sustain;
    presetName = p.name;
}

void BassPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
}

void BassPlugin::reset()
{
    for (auto& v : voices) v = Voice();
    bend = appliedBend = 0.0f;
    lp1 = lp2 = bx1 = bx2 = by1 = by2 = env = dcIn = dcOut = 0.0f;
}

//==============================================================================
namespace
{
    constexpr double stiffness = 0.00012;      // bass strings are stiff: high harmonics sit a little sharp
}

void BassPlugin::retune (Voice& v)
{
    const auto f0 = v.hz * std::pow (2.0, appliedBend / 12.0);
    const auto twoPi = juce::MathConstants<double>::twoPi;
    for (int k = 0; k < v.partials; ++k)
    {
        const double n = k + 1;
        const double w = twoPi * n * f0 * std::sqrt (1.0 + stiffness * n * n) / sampleRate;
        v.c[(size_t) k] = v.decay[(size_t) k] * std::cos (w);
        v.s[(size_t) k] = v.decay[(size_t) k] * std::sin (w);
    }
}

void BassPlugin::noteOn (int note, float velocity)
{
    // The same note again: the string is stopped (quickly, without a click) and plucked afresh on a free voice
    for (auto& x : voices)
        if (x.active && x.note == note)
        {
            x.down = false;
            x.releasing = true;
            x.releaseMul = juce::jmin (x.releaseMul, (float) std::exp (std::log (0.001) / (0.012 * sampleRate)));
        }

    Voice* v = nullptr;
    for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices) if (x.age < v->age) v = &x;
    }

    const auto sr = sampleRate;
    const auto vel = juce::jlimit (0.0f, 1.0f, velocity);
    const auto pl = aPluck.load(), sl = aSlap.load(), mu = aMute.load();

    v->active = true;
    v->down = true;
    v->releasing = false;
    v->release = 1.0f;
    v->note = note;
    v->velocity = vel;
    v->age = ++ageCounter;
    v->hz = 440.0 * std::pow (2.0, (note - 69) / 12.0);

    // Where the string is struck (from the bridge), and where the pickup listens
    const double p = juce::jmap ((double) sl, juce::jmap ((double) pl, 0.20, 0.12), 0.09);
    const double q = 0.22 - 0.14 * aPickup.load();
    // How sharp the pluck is: harder = brighter; a pick and a slap are brighter still
    const double fingerFc = 200.0 + 3000.0 * std::pow (vel, 1.5);
    const double pickFc = 1400.0 + 5200.0 * vel;
    const double slapFc = 3500.0 + 8000.0 * vel;
    const double fc = juce::jmap ((double) sl, juce::jmap ((double) pl, fingerFc, pickFc), slapFc);

    // How long it rings: long on the low strings; a palm on the strings shortens it, the highs most of all
    const double ring = aSustain.load() * 8.0 * std::pow (2.0, -(note - 28) / 30.0) * (1.0 - 0.85 * mu);
    const double hiDamp = 300.0 + 900.0 * (1.0 - 0.7 * mu);

    const double limit = juce::jmin (0.45 * sr, 9000.0);
    int count = 0;
    double base2 = 0.0;
    const auto pi = juce::MathConstants<double>::pi;
    for (int k = 0; k < maxPartials; ++k)
    {
        const double n = k + 1, fk = n * v->hz * std::sqrt (1.0 + stiffness * n * n);
        if (fk >= limit) break;
        const double base = std::sin (n * pi * p) / n * std::sin (n * pi * q);
        base2 += base * base;
        const double excite = 1.0 / (1.0 + (fk / fc) * (fk / fc));
        double a = base * excite;
        if (k == 0) a *= 1.0 + 1.5 * aSub.load();
        const double t60 = ring / (1.0 + std::pow (fk / hiDamp, 1.6));
        v->decay[(size_t) k] = std::exp (std::log (0.001) / (juce::jmax (0.02, t60) * sr));
        v->re[(size_t) k] = a;          // the string starts from where it was pulled: a cosine
        v->im[(size_t) k] = 0.0;
        ++count;
    }
    v->partials = count;
    const double level = (0.12 + 0.88 * std::pow (vel, 1.5)) / std::sqrt (juce::jmax (1.0e-9, base2));
    for (int k = 0; k < count; ++k) v->re[(size_t) k] *= level;
    retune (*v);

    // The first moment: fingers are soft, a pick and a slap are instant
    const double attackSecs = juce::jmap ((double) sl, juce::jmap ((double) pl, 0.003, 0.0008), 0.0003);
    v->attack = 0.0f;
    v->attackInc = (float) (1.0 / juce::jmax (1.0, attackSecs * sr));

    // The noise of the strike: a soft thump (fingers), a click (pick), the clack on the frets (slap)
    v->noise = vel * (0.05f + 0.10f * pl + 0.60f * sl);
    v->noiseMul = (float) std::exp (std::log (0.001) / ((0.004 + 0.010 * sl) * sr));
    v->noiseBright = juce::jmin (0.95f, 0.12f + 0.45f * pl + 0.6f * sl);
    v->noiseLp = v->noiseHp = 0.0f;
}

void BassPlugin::noteOff (int note)
{
    for (auto& v : voices)
        if (v.active && v.down && v.note == note)
        {
            v.down = false;
            v.releasing = true;
            // The fingers stop the string quickly
            const auto secs = 0.05 + 0.06 * (1.0 - aMute.load());
            v.releaseMul = (float) std::exp (std::log (0.001) / (secs * sampleRate));
        }
}

void BassPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr)
        return;

    auto& buffer = *fc.destBuffer;
    buffer.clear (fc.bufferStartSample, fc.bufferNumSamples);
    auto* outL = buffer.getWritePointer (0, fc.bufferStartSample);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, fc.bufferStartSample) : nullptr;
    std::vector<float> scratch;
    if (outR == nullptr) { scratch.assign ((size_t) fc.bufferNumSamples, 0.0f); outR = scratch.data(); }

    const int num = fc.bufferNumSamples;
    int pos = 0;
    auto renderTo = [&] (int until)
    {
        if (until > pos) renderBlock (outL + pos, outR + pos, until - pos);
        pos = juce::jmax (pos, until);
    };
    auto stopAll = [this]
    {
        for (auto& v : voices)
            if (v.active) { v.down = false; v.releasing = true; v.releaseMul = (float) std::exp (std::log (0.001) / (0.05 * sampleRate)); }
    };

    if (fc.bufferForMidiMessages != nullptr)
    {
        if (fc.bufferForMidiMessages->isAllNotesOff)
            stopAll();

        for (auto& m : *fc.bufferForMidiMessages)
        {
            const auto offset = juce::jlimit (0, juce::jmax (0, num - 1), juce::roundToInt (m.getTimeStamp() * sampleRate));
            renderTo (offset);
            if (m.isNoteOn())
                noteOn (m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff())
                noteOff (m.getNoteNumber());
            else if (m.isPitchWheel())
                bend = 2.0f * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                stopAll();
        }
    }
    renderTo (num);
}

void BassPlugin::renderBlock (float* outL, float* outR, int num)
{
    // Slides: follow the pitch wheel (smoothly, a little each block)
    if (std::abs (bend - appliedBend) > 1.0e-4f)
    {
        appliedBend += juce::jlimit (-0.25f, 0.25f, bend - appliedBend);
        for (auto& v : voices) if (v.active) retune (v);
    }

    const auto sr = (float) sampleRate;
    const auto pi = juce::MathConstants<float>::pi;

    // Tone: two gentle low-pass stages from about 700 Hz (dark) to 10 kHz (bright)
    const auto cutoff = 700.0f * std::pow (10000.0f / 700.0f, aTone.load());
    const auto toneA = 1.0f - std::exp (-2.0f * pi * cutoff / sr);

    // Slap scoops the mids (a dip around 500 Hz)
    const auto sl = aSlap.load();
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    if (sl > 0.001f)
    {
        const auto A = std::pow (10.0f, (-10.0f * sl) / 40.0f), w = 2.0f * pi * 500.0f / sr, alpha = std::sin (w) / (2.0f * 0.9f);
        const auto a0 = 1.0f + alpha / A;
        b0 = (1.0f + alpha * A) / a0; b1 = -2.0f * std::cos (w) / a0; b2 = (1.0f - alpha * A) / a0;
        a1 = -2.0f * std::cos (w) / a0; a2 = (1.0f - alpha / A) / a0;
    }

    const auto drv = aDrive.load();
    const auto driveGain = 1.0f + 5.0f * drv;
    const auto pu = aPunch.load();
    const auto threshold = 0.45f * (1.0f - 0.5f * pu), ratio = 1.0f + 3.0f * pu, makeup = 1.0f + 0.6f * pu;
    const auto envAttack = 1.0f - std::exp (-1.0f / (0.004f * sr)), envRelease = std::exp (-1.0f / (0.12f * sr));
    const auto dcR = 1.0f - 2.0f * pi * 10.0f / sr;
    const auto gain = aGain.load() * 0.9f;

    for (int i = 0; i < num; ++i)
    {
        float s = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;

            double x = 0.0;
            auto* re = v.re.data(); auto* im = v.im.data();
            const auto* c = v.c.data(); const auto* sn = v.s.data();
            for (int k = 0; k < v.partials; ++k)
            {
                const double r = re[k], m = im[k];
                x += r;
                re[k] = c[k] * r - sn[k] * m;
                im[k] = sn[k] * r + c[k] * m;
            }

            auto y = (float) x;
            if (v.attack < 1.0f) { y *= v.attack; v.attack = juce::jmin (1.0f, v.attack + v.attackInc); }

            if (v.noise > 1.0e-5f)
            {
                const auto n = random.nextFloat() * 2.0f - 1.0f;
                v.noiseLp += v.noiseBright * (n - v.noiseLp);
                v.noiseHp += 0.02f * (v.noiseLp - v.noiseHp);
                y += v.noise * (v.noiseLp - v.noiseHp) * 2.0f;
                v.noise *= v.noiseMul;
            }

            s += y * v.release;

            if (v.releasing) v.release *= v.releaseMul;
            if (v.release < 1.0e-4f || (v.partials == 0 && v.noise < 1.0e-5f))
                v.active = false;
            else if ((++v.tick & 255) == 0)
            {
                double e = 0.0;
                for (int k = 0; k < juce::jmin (4, v.partials); ++k) e += v.re[(size_t) k] * v.re[(size_t) k] + v.im[(size_t) k] * v.im[(size_t) k];
                if (e < 1.0e-10 && v.noise < 1.0e-5f) v.active = false;
            }
        }

        s *= 0.5f;

        // Tone
        lp1 += toneA * (s - lp1);
        lp2 += toneA * (lp1 - lp2);
        s = lp2;

        // Slap scoop
        if (sl > 0.001f)
        {
            const auto y = b0 * s + b1 * bx1 + b2 * bx2 - a1 * by1 - a2 * by2;
            bx2 = bx1; bx1 = s; by2 = by1; by1 = y;
            s = y;
        }

        // The amp: drive rounds off the peaks (warm), more makes it growl
        if (drv > 0.001f)
            s = std::tanh (s * driveGain) / driveGain * (1.0f + 0.8f * drv);

        // Punch: a compressor holds the notes even
        if (pu > 0.001f)
        {
            const auto a = std::abs (s);
            env = a > env ? env + envAttack * (a - env) : env * envRelease;
            auto g = makeup;
            if (env > threshold) g *= std::pow (threshold / env, 1.0f - 1.0f / ratio);
            s *= g;
        }

        // Remove any slow offset
        const auto dc = s - dcIn + dcR * dcOut;
        dcIn = s; dcOut = dc;
        s = std::tanh (dc * gain);       // a soft ceiling: never harsh clipping

        outL[i] += s;
        outR[i] += s;
    }
}
