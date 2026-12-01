#include "RhodesPlugin.h"

const char* RhodesPlugin::xmlTypeName = "GospelRhodes";

const std::vector<RhodesPlugin::Preset>& RhodesPlugin::presets()
{
    static const std::vector<Preset> list {
        //  name                    tone   bell   bark   rate  depth  drive  decay
        { "Classic Suitcase",       0.60f, 0.50f, 0.50f, 4.5f, 0.45f, 0.10f, 1.0f },
        { "Gospel Ballad",          0.50f, 0.40f, 0.35f, 3.5f, 0.20f, 0.05f, 1.2f },
        { "Neo-Soul",               0.45f, 0.35f, 0.60f, 5.0f, 0.55f, 0.15f, 1.0f },
        { "Bright Bark",            0.80f, 0.55f, 0.90f, 4.5f, 0.00f, 0.35f, 0.9f },
        { "Worship Shimmer",        0.70f, 0.80f, 0.30f, 2.5f, 0.35f, 0.00f, 1.6f },
        { "Mellow (no tremolo)",    0.30f, 0.15f, 0.25f, 4.5f, 0.00f, 0.00f, 1.1f },
        { "Old-School Funk",        0.75f, 0.45f, 0.80f, 6.0f, 0.30f, 0.30f, 0.8f },
    };
    return list;
}

RhodesPlugin::RhodesPlugin (te::PluginCreationInfo info)
    : te::Plugin (info)
{
    auto* um = getUndoManager();
    const auto& p = presets().front();
    tone.referTo (state, "tone", um, p.tone);
    bell.referTo (state, "bell", um, p.bell);
    bark.referTo (state, "bark", um, p.bark);
    tremRate.referTo (state, "tremRate", um, p.tremRate);
    tremDepth.referTo (state, "tremDepth", um, p.tremDepth);
    drive.referTo (state, "drive", um, p.drive);
    decay.referTo (state, "decay", um, p.decay);
    volumeDb.referTo (state, "volumeDb", um, 0.0f);
    presetName.referTo (state, "preset", um, p.name);
    refreshSettings();
}

RhodesPlugin::~RhodesPlugin()
{
    notifyListenersOfDeletion();
}

void RhodesPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
        refreshSettings();
    te::Plugin::valueTreePropertyChanged (v, id);
}

void RhodesPlugin::refreshSettings()
{
    aTone = juce::jlimit (0.0f, 1.0f, tone.get());
    aBell = juce::jlimit (0.0f, 1.0f, bell.get());
    aBark = juce::jlimit (0.0f, 1.0f, bark.get());
    aTremRate = juce::jlimit (0.5f, 10.0f, tremRate.get());
    aTremDepth = juce::jlimit (0.0f, 1.0f, tremDepth.get());
    aDrive = juce::jlimit (0.0f, 1.0f, drive.get());
    aDecay = juce::jlimit (0.5f, 2.0f, decay.get());
    aGain = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 12.0f, volumeDb.get()));
}

void RhodesPlugin::applyPreset (const Preset& p)
{
    tone = p.tone; bell = p.bell; bark = p.bark;
    tremRate = p.tremRate; tremDepth = p.tremDepth; drive = p.drive; decay = p.decay;
    presetName = p.name;
}

void RhodesPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
}

void RhodesPlugin::reset()
{
    for (auto& v : voices) v = Voice();
    pedal = false;
}

//==============================================================================
namespace
{
    // The pickup: the tine moves in a magnetic field that is strongest near the pole.
    // Small movements give a clean sine; big ones are squashed unevenly (the bark).
    inline float pickup (float x, float bias, float drive)
    {
        const auto u = (x + bias) * drive;
        return u / std::sqrt (1.0f + u * u);
    }
}

void RhodesPlugin::noteOn (int note, float velocity)
{
    // A free voice, or the same note again (a real tine is struck again), or the oldest quietest one
    Voice* v = nullptr;
    for (auto& x : voices) if (x.active && x.note == note) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices)
            if (x.amp * x.release < v->amp * v->release) v = &x;
    }

    const auto sr = sampleRate;
    const auto hz = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    const auto vel = juce::jlimit (0.0f, 1.0f, velocity);
    const bool retrigger = v->active && v->note == note;

    v->active = true;
    v->down = true;
    v->sustained = false;
    v->releasing = false;
    v->release = 1.0f;
    v->note = note;
    v->velocity = vel;
    v->age = ++ageCounter;
    if (! retrigger) { v->phase = 0.0; v->dcIn = v->dcOut = 0.0f; }
    v->inc = hz / sr;

    // How long a tine rings: long in the bass, short in the treble
    const auto ringSeconds = aDecay.load() * 13.0 * std::pow (2.0, -(note - 36) / 18.0);   // C2 ~13 s, C4 ~4 s, C6 ~1.3 s
    v->ampMul = (float) std::exp (std::log (0.001) / (juce::jmax (0.4, ringSeconds) * sr));
    // Harder playing moves the tine further: louder, and further into the pickup's bend
    v->amp = 0.18f + 0.82f * std::pow (vel, 1.4f);

    // The bell: the tine's high overtone, about 7 times the note, gone in a moment
    const auto bellHz = hz * 7.04;
    v->bellInc = bellHz < sr * 0.45 ? bellHz / sr : 0.0;
    v->bellPhase = 0.0;
    v->bellAmp = aBell.load() * 0.32f * std::pow (vel, 1.2f) * (float) std::pow (2.0, -(note - 60) / 30.0);
    v->bellMul = (float) std::exp (std::log (0.001) / (0.22 * std::pow (2.0, -(note - 60) / 36.0) * sr));

    // The hammer's soft thump
    v->thump = 0.04f * vel;
    v->thumpMul = (float) std::exp (std::log (0.001) / (0.006 * sr));

    // The pickup: more bark = the tine sits closer to the pole (uneven), and a harder squeeze
    const auto b = aBark.load();
    v->bias = 0.10f + 0.35f * b;
    v->drive = 0.8f + 3.4f * b;
    v->offset = pickup (0.0f, v->bias, v->drive);
    v->norm = 1.0f / (pickup (1.0f, v->bias, v->drive) - v->offset);
}

void RhodesPlugin::noteOff (int note)
{
    for (auto& v : voices)
        if (v.active && v.down && v.note == note)
        {
            v.down = false;
            if (pedal) v.sustained = true;
            else
            {
                v.releasing = true;
                // The felt damper stops the tine quickly; bass notes a little slower
                const auto secs = 0.09 + 0.12 * juce::jlimit (0.0, 1.0, (60.0 - note) / 36.0);
                v.releaseMul = (float) std::exp (std::log (0.001) / (secs * sampleRate));
            }
        }
}

void RhodesPlugin::applyToBuffer (const te::PluginRenderContext& fc)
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
            for (auto& v : voices) if (v.active) { v.down = false; v.sustained = false; v.releasing = true;
                                                   v.releaseMul = (float) std::exp (std::log (0.001) / (0.1 * sampleRate)); }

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
                    if (v.active && v.sustained && ! v.down)
                    {
                        v.sustained = false;
                        v.releasing = true;
                        v.releaseMul = (float) std::exp (std::log (0.001) / (0.12 * sampleRate));
                    }
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                for (auto& v : voices) if (v.active) { v.down = false; v.sustained = false; v.releasing = true;
                                                       v.releaseMul = (float) std::exp (std::log (0.001) / (0.1 * sampleRate)); }
        }
    }
    renderTo (num);
}

void RhodesPlugin::renderBlock (float* outL, float* outR, int num)
{
    const auto twoPi = juce::MathConstants<double>::twoPi;
    const auto sr = (float) sampleRate;
    // Tone: a gentle low-pass from about 1.8 kHz (dark) to 12 kHz (bright)
    const auto cutoff = 1800.0f * std::pow (12000.0f / 1800.0f, aTone.load());
    const auto toneA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * cutoff / sr);
    const auto depth = aTremDepth.load();
    const auto tremInc = aTremRate.load() / sampleRate;
    const auto drv = aDrive.load();
    const auto driveGain = 1.0f + drv * 4.0f, driveNorm = 1.0f / std::tanh (driveGain * 0.6f);
    const auto gain = aGain.load() * 0.35f;
    const auto dcR = 1.0f - 2.0f * juce::MathConstants<float>::pi * 12.0f / sr;

    for (int i = 0; i < num; ++i)
    {
        float s = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;

            // The tine (with a touch of its second partial) through the pickup
            const auto x = v.amp * (float) (std::sin (twoPi * v.phase) + 0.06 * std::sin (2.0 * twoPi * v.phase));
            auto y = (pickup (x, v.bias, v.drive) - v.offset) * v.norm;
            // Remove the slow offset the uneven pickup leaves behind
            const auto dc = y - v.dcIn + dcR * v.dcOut;
            v.dcIn = y; v.dcOut = dc;
            y = dc;

            if (v.bellAmp > 1.0e-5f && v.bellInc > 0.0)
            {
                y += v.bellAmp * (float) std::sin (twoPi * v.bellPhase);
                v.bellPhase += v.bellInc;
                if (v.bellPhase >= 1.0) v.bellPhase -= 1.0;
                v.bellAmp *= v.bellMul;
            }
            if (v.thump > 1.0e-5f)
            {
                v.thumpFilter += 0.08f * ((noise.nextFloat() * 2.0f - 1.0f) - v.thumpFilter);
                y += v.thump * v.thumpFilter * 6.0f;
                v.thump *= v.thumpMul;
            }

            s += y * v.release;

            v.phase += v.inc;
            if (v.phase >= 1.0) v.phase -= 1.0;
            v.amp *= v.ampMul;
            if (v.releasing) v.release *= v.releaseMul;
            if (v.release < 1.0e-4f || v.amp < 1.0e-4f) v.active = false;
        }

        // The amplifier: a little drive warms it, more makes it growl
        s *= 0.5f;
        if (drv > 0.001f)
            s = std::tanh (s * driveGain * 0.6f) * driveNorm * 0.6f;

        // Tone
        toneState[0] += toneA * (s - toneState[0]);
        s = toneState[0];

        // Suitcase tremolo: the sound moves between left and right
        float l = s, r = s;
        if (depth > 0.001f)
        {
            const auto m = (float) std::sin (twoPi * tremPhase);
            tremPhase += tremInc;
            if (tremPhase >= 1.0) tremPhase -= 1.0;
            l = s * (1.0f - depth * 0.5f * (1.0f + m));
            r = s * (1.0f - depth * 0.5f * (1.0f - m));
            l *= 1.0f + depth * 0.35f;      // keep the average level about the same
            r *= 1.0f + depth * 0.35f;
        }

        outL[i] += l * gain;
        outR[i] += r * gain;
    }
}
