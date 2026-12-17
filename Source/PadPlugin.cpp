#include "PadPlugin.h"

const char* PadPlugin::xmlTypeName = "GospelPad";

const std::vector<PadPlugin::Preset>& PadPlugin::presets()
{
    static const std::vector<Preset> list {
        //  name                     bright warmth move  attack release air   space
        { "Warm Worship Pad",        0.38f, 0.55f, 0.30f, 1.2f,  3.0f, 0.20f, 0.55f },
        { "Air Pad (shimmer)",       0.66f, 0.45f, 0.40f, 1.8f,  4.5f, 0.80f, 0.75f },
        { "Soft Strings Pad",        0.50f, 0.75f, 0.20f, 0.6f,  1.8f, 0.10f, 0.40f },
        { "Deep Swell",              0.26f, 0.35f, 0.60f, 3.0f,  5.0f, 0.30f, 0.70f },
        { "Dark Prayer Pad",         0.16f, 0.40f, 0.25f, 2.0f,  4.0f, 0.00f, 0.60f },
        { "Bright Praise Pad",       0.80f, 0.60f, 0.20f, 0.15f, 1.2f, 0.30f, 0.35f },
    };
    return list;
}

PadPlugin::PadPlugin (te::PluginCreationInfo info)
    : te::Plugin (info)
{
    auto* um = getUndoManager();
    const auto& p = presets().front();
    brightness.referTo (state, "brightness", um, p.brightness);
    warmth.referTo (state, "warmth", um, p.warmth);
    movement.referTo (state, "movement", um, p.movement);
    attack.referTo (state, "attack", um, p.attack);
    release.referTo (state, "release", um, p.release);
    air.referTo (state, "air", um, p.air);
    space.referTo (state, "space", um, p.space);
    volumeDb.referTo (state, "volumeDb", um, 0.0f);
    presetName.referTo (state, "preset", um, p.name);
    refreshSettings();
}

PadPlugin::~PadPlugin()
{
    notifyListenersOfDeletion();
}

void PadPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
        refreshSettings();
    te::Plugin::valueTreePropertyChanged (v, id);
}

void PadPlugin::refreshSettings()
{
    aBright = juce::jlimit (0.0f, 1.0f, brightness.get());
    aWarmth = juce::jlimit (0.0f, 1.0f, warmth.get());
    aMove = juce::jlimit (0.0f, 1.0f, movement.get());
    aAttack = juce::jlimit (0.005f, 8.0f, attack.get());
    aRelease = juce::jlimit (0.05f, 12.0f, release.get());
    aAir = juce::jlimit (0.0f, 1.0f, air.get());
    aSpace = juce::jlimit (0.0f, 1.0f, space.get());
    aGain = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 12.0f, volumeDb.get()));
}

void PadPlugin::applyPreset (const Preset& p)
{
    brightness = p.brightness; warmth = p.warmth; movement = p.movement;
    attack = p.attack; release = p.release; air = p.air; space = p.space;
    presetName = p.name;
}

void PadPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    chorusL.assign ((size_t) (sampleRate * 0.04) + 4, 0.0f);
    chorusR.assign ((size_t) (sampleRate * 0.04) + 4, 0.0f);
    chorusWrite = 0;
    // The space: eight lines of different lengths (none a multiple of another), up to 1.6x for a large hall
    const double ms[numLines] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.7, 73.1 };
    for (int i = 0; i < numLines; ++i)
    {
        lines[(size_t) i].assign ((size_t) (ms[i] * 1.7 * sampleRate / 1000.0) + 4, 0.0f);
        lineWrite[(size_t) i] = 0;
        lineDamp[(size_t) i] = 0.0f;
    }
    preDelay.assign ((size_t) (sampleRate * 0.03) + 4, 0.0f);
    preWrite = 0;
}

void PadPlugin::reset()
{
    for (auto& v : voices) v = Voice();
    pedal = false;
    for (auto* b : { &chorusL, &chorusR, &preDelay }) std::fill (b->begin(), b->end(), 0.0f);
    for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
    for (auto& d : lineDamp) d = 0.0f;
    dcL = dcR = dcInL = dcInR = 0.0f;
}

//==============================================================================
namespace
{
    // A saw wave without the harsh fizz of a plain one (its corners smoothed: polyBLEP)
    inline float blep (double t, double dt)
    {
        if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    inline float saw (double t, double dt)  { return (float) (2.0 * t - 1.0) - blep (t, dt); }

    inline float readFrac (const std::vector<float>& buf, int write, float delay)
    {
        const auto size = (int) buf.size();
        auto pos = (float) write - delay;
        while (pos < 0.0f) pos += (float) size;
        const auto i = (int) pos;
        const auto f = pos - (float) i;
        return buf[(size_t) i] + (buf[(size_t) ((i + 1) % size)] - buf[(size_t) i]) * f;
    }

    // Where each of the five saws sits between left and right
    constexpr float panL[5] = { 1.00f, 0.35f, 0.75f, 0.60f, 0.15f };
    constexpr float panR[5] = { 0.15f, 0.60f, 0.75f, 0.35f, 1.00f };
    constexpr float spreadPos[5] = { -1.0f, -0.5f, 0.0f, 0.55f, 1.0f };
}

void PadPlugin::noteOn (int note, float velocity)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (x.active && x.note == note) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr)
    {
        // The oldest fading voice, else the oldest
        v = &voices[0];
        for (auto& x : voices)
            if ((x.releasing && ! v->releasing) || (x.releasing == v->releasing && x.age < v->age)) v = &x;
    }

    const bool same = v->active && v->note == note;
    juce::Random r ((juce::int64) note * 7919 + ++ageCounter);
    const auto hz = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    const auto cents = 3.0 + aWarmth.load() * 22.0;
    for (int s = 0; s < numSaws; ++s)
    {
        const auto c = spreadPos[s] * cents + (r.nextFloat() - 0.5f) * 1.5f;
        v->inc[(size_t) s] = hz * std::pow (2.0, c / 1200.0) / sampleRate;
        if (! same) v->phase[(size_t) s] = r.nextDouble();
    }
    for (int a = 0; a < 2; ++a)
    {
        v->airInc[(size_t) a] = 2.0 * hz * std::pow (2.0, (a == 0 ? -1.0 : 1.0) * cents * 1.4 / 1200.0) / sampleRate;
        if (! same) v->airPhase[(size_t) a] = r.nextDouble();
    }
    v->subInc = 0.5 * hz / sampleRate;
    if (! same)
    {
        v->subPhase = 0.0;
        v->env = 0.0f;
        v->swell = 0.0f;
        for (int ch = 0; ch < 2; ++ch) { v->ic1[ch] = v->ic2[ch] = 0.0f; v->hp[ch] = 0.0f; }
        v->lfoPhase = r.nextFloat();
    }
    v->active = true;
    v->down = true;
    v->sustained = false;
    v->releasing = false;
    v->note = note;
    v->velocity = juce::jlimit (0.0f, 1.0f, velocity);
    v->age = ageCounter;
}

void PadPlugin::noteOff (int note)
{
    for (auto& v : voices)
        if (v.active && v.down && v.note == note)
        {
            v.down = false;
            if (pedal) v.sustained = true;
            else v.releasing = true;
        }
}

void PadPlugin::applyToBuffer (const te::PluginRenderContext& fc)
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

    if (fc.bufferForMidiMessages != nullptr)
    {
        if (fc.bufferForMidiMessages->isAllNotesOff)
            for (auto& v : voices) if (v.active) { v.down = false; v.sustained = false; v.releasing = true; }

        for (auto& m : *fc.bufferForMidiMessages)
        {
            const auto offset = juce::jlimit (0, juce::jmax (0, num - 1), juce::roundToInt (m.getTimeStamp() * sampleRate));
            renderTo (offset);
            if (m.isNoteOn())
                noteOn (m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff())
                noteOff (m.getNoteNumber());
            else if (m.isSustainPedalOn())
                pedal = true;
            else if (m.isSustainPedalOff())
            {
                pedal = false;
                for (auto& v : voices)
                    if (v.active && v.sustained && ! v.down) { v.sustained = false; v.releasing = true; }
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                for (auto& v : voices) if (v.active) { v.down = false; v.sustained = false; v.releasing = true; }
        }
    }
    renderTo (num);
}

void PadPlugin::renderBlock (float* outL, float* outR, int num)
{
    const auto sr = (float) sampleRate;
    const auto pi = juce::MathConstants<float>::pi;
    const auto bright = aBright.load(), moveAmt = aMove.load(), airAmt = aAir.load(), spaceAmt = aSpace.load();
    // The envelope: rises to full over 'attack' seconds, falls by 60 dB over 'release' seconds
    const auto attackStep = 1.0f / (aAttack.load() * sr);
    const auto releaseMul = std::exp (std::log (0.001f) / (aRelease.load() * sr));
    // The filter swells open a little slower than the sound itself
    const auto swellStep = 1.0f / ((aAttack.load() * 1.6f + 0.25f) * sr);
    const auto baseCutoff = 250.0f * std::pow (64.0f, std::pow (bright, 1.15f));     // ~250 Hz .. 16 kHz
    const auto airHpA = std::exp (-2.0f * pi * 1800.0f / sr);
    const auto gain = aGain.load() * 0.18f;

    constexpr int controlRate = 32;
    for (int start = 0; start < num; start += controlRate)
    {
        const int n = juce::jmin (controlRate, num - start);
        for (auto& v : voices)
        {
            if (! v.active) continue;

            // The filter for this short stretch: brightness, the swell, the note's height, how hard, the drift
            v.lfoPhase += (0.11f + 0.07f * (float) (v.note % 5) / 4.0f) * (float) n / sr;
            if (v.lfoPhase >= 1.0f) v.lfoPhase -= 1.0f;
            const auto drift = std::pow (2.0f, moveAmt * 0.45f * std::sin (2.0f * pi * v.lfoPhase));
            const auto keytrack = std::pow (2.0f, (float) (v.note - 60) / 24.0f);
            const auto swellGain = 0.45f + 0.55f * v.swell;
            const auto fc = juce::jlimit (60.0f, sr * 0.45f, baseCutoff * keytrack * swellGain * drift * (0.75f + 0.45f * v.velocity));
            const auto g = std::tan (pi * fc / sr);
            const auto k = 1.35f;                                      // gentle: no ringing peak
            const auto a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const auto subLevel = v.note >= 48 ? 0.22f : 0.10f;
            const auto level = 0.55f + 0.45f * v.velocity;

            for (int i = 0; i < n; ++i)
            {
                float l = 0.0f, r = 0.0f;
                for (int s = 0; s < numSaws; ++s)
                {
                    auto& ph = v.phase[(size_t) s];
                    const auto x = saw (ph, v.inc[(size_t) s]);
                    l += x * panL[s];
                    r += x * panR[s];
                    ph += v.inc[(size_t) s];
                    if (ph >= 1.0) ph -= 1.0;
                }
                // The sub, an octave down: a round floor under the chord
                const auto sub = std::sin (2.0f * pi * (float) v.subPhase) * subLevel;
                v.subPhase += v.subInc;
                if (v.subPhase >= 1.0) v.subPhase -= 1.0;

                float out[2] = { l * 0.42f + sub, r * 0.42f + sub };
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto v0 = out[ch];
                    const auto v3 = v0 - v.ic2[ch];
                    const auto v1 = a1 * v.ic1[ch] + a2 * v3;
                    const auto v2 = v.ic2[ch] + a2 * v.ic1[ch] + a3 * v3;
                    v.ic1[ch] = 2.0f * v1 - v.ic1[ch];
                    v.ic2[ch] = 2.0f * v2 - v.ic2[ch];
                    out[ch] = v2;
                }

                // The air: two saws an octave up, only their brightness (high-passed), one each side
                if (airAmt > 0.001f)
                    for (int a = 0; a < 2; ++a)
                    {
                        auto& ph = v.airPhase[(size_t) a];
                        const auto x = saw (ph, v.airInc[(size_t) a]);
                        ph += v.airInc[(size_t) a];
                        if (ph >= 1.0) ph -= 1.0;
                        const auto hpOut = x - v.hp[a];
                        v.hp[a] = x + airHpA * (v.hp[a] - x);
                        out[a] += hpOut * airAmt * 0.16f * (0.6f + 0.4f * v.swell);
                    }

                // The envelope
                if (v.releasing) v.env *= releaseMul;
                else if (v.env < 1.0f) v.env = juce::jmin (1.0f, v.env + attackStep);
                if (v.swell < 1.0f) v.swell = juce::jmin (1.0f, v.swell + swellStep);
                const auto e = v.env * v.env * (3.0f - 2.0f * v.env);     // a smooth S-shaped swell
                outL[start + i] += out[0] * e * level;
                outR[start + i] += out[1] * e * level;
            }
            if (v.releasing && v.env < 1.0e-4f) v.active = false;
        }
    }

    // ---- Chorus, then the space, for the whole pad ----
    const auto chorusInc = 0.27 / sampleRate;
    const auto wet = spaceAmt * 0.55f, dry = 1.0f - spaceAmt * 0.3f;
    const auto rt = 2.5f + spaceAmt * 5.5f;                                   // seconds to fade 60 dB
    const auto lineScale = 1.0f + spaceAmt * 0.6f;
    const double ms[numLines] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.7, 73.1 };
    float lineGain[numLines];
    int lineLen[numLines];
    for (int j = 0; j < numLines; ++j)
    {
        lineLen[j] = juce::jmin ((int) lines[(size_t) j].size() - 2, (int) (ms[j] * lineScale * sampleRate / 1000.0));
        lineGain[j] = std::pow (10.0f, -3.0f * (float) lineLen[j] / (rt * sr));
    }
    const auto damp = 0.42f - 0.12f * bright;            // darker repeats for darker sounds
    const auto preLen = (int) (0.022 * sampleRate);
    const auto dcR_ = 1.0f - 2.0f * pi * 15.0f / sr;

    for (int i = 0; i < num; ++i)
    {
        auto l = outL[i] * gain, r = outR[i] * gain;

        // Chorus: two moving delays, a quarter-turn apart, for width and shimmer
        chorusL[(size_t) chorusWrite] = l;
        chorusR[(size_t) chorusWrite] = r;
        const auto m1 = (float) std::sin (juce::MathConstants<double>::twoPi * chorusPhase);
        const auto m2 = (float) std::cos (juce::MathConstants<double>::twoPi * chorusPhase);
        chorusPhase += chorusInc;
        if (chorusPhase >= 1.0) chorusPhase -= 1.0;
        const auto cl = readFrac (chorusL, chorusWrite, (0.014f + 0.004f * m1) * sr);
        const auto cr = readFrac (chorusR, chorusWrite, (0.016f + 0.004f * m2) * sr);
        chorusWrite = (chorusWrite + 1) % (int) chorusL.size();
        l = l * 0.82f + cr * 0.38f;
        r = r * 0.82f + cl * 0.38f;

        if (spaceAmt > 0.001f)
        {
            // Into the space after a short pause (the size of the room)
            preDelay[(size_t) preWrite] = 0.5f * (l + r);
            const auto in = preDelay[(size_t) ((preWrite - preLen + (int) preDelay.size()) % (int) preDelay.size())];
            preWrite = (preWrite + 1) % (int) preDelay.size();

            float outs[numLines], sum = 0.0f;
            for (int j = 0; j < numLines; ++j)
            {
                const auto& buf = lines[(size_t) j];
                const auto size = (int) buf.size();
                outs[j] = buf[(size_t) ((lineWrite[(size_t) j] - lineLen[j] + size) % size)];
                sum += outs[j];
            }
            // Every line feeds every other (a "Householder" mix), a little darker and quieter each time round
            const auto mix = sum * (2.0f / (float) numLines);
            float wl = 0.0f, wr = 0.0f;
            for (int j = 0; j < numLines; ++j)
            {
                auto fb = (outs[j] - mix) * lineGain[j];
                lineDamp[(size_t) j] += (1.0f - damp) * (fb - lineDamp[(size_t) j]);
                fb = lineDamp[(size_t) j];
                auto& buf = lines[(size_t) j];
                buf[(size_t) lineWrite[(size_t) j]] = fb + in * ((j & 1) ? -0.35f : 0.35f);
                lineWrite[(size_t) j] = (lineWrite[(size_t) j] + 1) % (int) buf.size();
                if (j & 1) wr += outs[j]; else wl += outs[j];
            }
            l = l * dry + wl * wet * 0.5f;
            r = r * dry + wr * wet * 0.5f;
        }

        // Keep it centred on zero
        const auto ol = l - dcInL + dcR_ * dcL; dcInL = l; dcL = ol;
        const auto orr = r - dcInR + dcR_ * dcR; dcInR = r; dcR = orr;
        outL[i] = juce::jlimit (-1.5f, 1.5f, ol);
        outR[i] = juce::jlimit (-1.5f, 1.5f, orr);
    }
}
