#include "SynthPlugin.h"

const char* SynthPlugin::xmlTypeName = "GospelSynth";

//==============================================================================
//  The starting points. Each category is a group in the preset list.
//==============================================================================
const std::vector<SynthPlugin::Preset>& SynthPlugin::presets()
{
    static const std::vector<Preset> list {
        // ---- Pads ------------------------------------------------------------
        { .name = "Supersaw Praise Pad", .category = "Pads", .wave1 = saw, .unison = 7, .detune = 0.45f, .sub = 0.2f,
          .cutoff = 0.62f, .resonance = 0.1f, .filterEnv = 0.15f, .fAttack = 0.3f, .fDecay = 1.5f, .fSustain = 0.6f, .fRelease = 1.5f,
          .attack = 0.25f, .release = 1.8f, .chorus = 0.5f, .space = 0.55f, .volumeDb = -1.0f },
        { .name = "Warm Analog Pad", .category = "Pads", .wave1 = saw, .wave2 = square, .osc2Semis = -12.0f, .osc2Mix = 0.3f, .unison = 3, .detune = 0.25f,
          .cutoff = 0.45f, .resonance = 0.15f, .filterEnv = 0.1f, .fAttack = 0.8f, .fDecay = 2.0f, .fSustain = 0.7f, .fRelease = 2.0f,
          .attack = 0.8f, .release = 2.5f, .lfoRate = 0.2f, .lfoFilter = 0.15f, .chorus = 0.6f, .space = 0.6f, .volumeDb = 0.0f },
        { .name = "Glass Pad", .category = "Pads", .wave1 = triangle, .wave2 = sine, .osc2Semis = 12.0f, .osc2Mix = 0.5f, .unison = 3, .detune = 0.2f,
          .cutoff = 0.85f, .attack = 1.2f, .release = 3.0f, .chorus = 0.5f, .space = 0.75f, .volumeDb = -1.0f },
        { .name = "String Machine", .category = "Pads", .wave1 = saw, .unison = 5, .detune = 0.35f,
          .cutoff = 0.55f, .attack = 0.35f, .release = 1.2f, .lfoRate = 5.0f, .vibrato = 0.05f, .chorus = 0.8f, .space = 0.45f },
        { .name = "Dark Prayer Synth", .category = "Pads", .wave1 = saw, .unison = 3, .detune = 0.3f, .sub = 0.3f,
          .cutoff = 0.3f, .resonance = 0.2f, .attack = 1.5f, .release = 3.0f, .chorus = 0.4f, .space = 0.7f, .volumeDb = 4.0f },

        // ---- Plucks ----------------------------------------------------------
        { .name = "Worship Pluck (echo)", .category = "Plucks", .wave1 = saw, .unison = 3, .detune = 0.2f,
          .cutoff = 0.3f, .resonance = 0.2f, .filterEnv = 0.6f, .fDecay = 0.3f, .fSustain = 0.05f, .fRelease = 0.4f,
          .decay = 1.2f, .sustain = 0.0f, .release = 0.4f, .chorus = 0.3f, .echo = 0.4f, .echoBeats = 0.75f, .space = 0.5f, .volumeDb = 5.0f },
        { .name = "Afro Pluck", .category = "Plucks", .wave1 = square, .unison = 2, .detune = 0.15f,
          .cutoff = 0.35f, .resonance = 0.3f, .filterEnv = 0.55f, .fDecay = 0.18f, .fSustain = 0.0f, .fRelease = 0.2f,
          .attack = 0.002f, .decay = 0.45f, .sustain = 0.0f, .release = 0.2f, .echo = 0.25f, .echoBeats = 0.5f, .space = 0.3f, .volumeDb = 2.0f },
        { .name = "Arp Pluck", .category = "Plucks", .wave1 = saw,
          .cutoff = 0.4f, .resonance = 0.35f, .filterEnv = 0.5f, .fDecay = 0.12f, .fSustain = 0.0f, .fRelease = 0.12f,
          .decay = 0.25f, .sustain = 0.0f, .release = 0.1f, .echo = 0.2f, .echoBeats = 0.75f, .space = 0.25f, .volumeDb = 6.0f },
        { .name = "Bell Pluck", .category = "Plucks", .engine = fmPiano, .cutoff = 1.0f,
          .decay = 1.6f, .sustain = 0.0f, .release = 0.5f, .fmIndex = 0.25f, .bell = 1.0f, .chorus = 0.3f, .echo = 0.25f, .space = 0.45f },

        // ---- Keys --------------------------------------------------------------
        { .name = "Bright Electric Piano (DX7 style)", .category = "Keys", .engine = fmPiano, .cutoff = 1.0f,
          .decay = 7.0f, .sustain = 0.0f, .release = 0.35f, .fmIndex = 0.55f, .bell = 0.7f, .chorus = 0.45f, .space = 0.3f },
        { .name = "Soft DX Ballad Piano", .category = "Keys", .engine = fmPiano, .cutoff = 1.0f,
          .decay = 8.0f, .sustain = 0.0f, .release = 0.45f, .fmIndex = 0.3f, .bell = 0.35f, .chorus = 0.55f, .space = 0.45f },
        { .name = "Bell Electric Piano", .category = "Keys", .engine = fmPiano, .cutoff = 1.0f,
          .decay = 6.0f, .sustain = 0.0f, .release = 0.35f, .fmIndex = 0.45f, .bell = 1.0f, .chorus = 0.4f, .space = 0.35f },
        { .name = "Bright Piano (M1 style)", .category = "Keys", .engine = brightPiano, .cutoff = 1.0f,
          .decay = 5.0f, .sustain = 0.0f, .release = 0.3f, .fmIndex = 0.75f, .chorus = 0.3f, .space = 0.3f },
        { .name = "House Piano (M1 style, punchy)", .category = "Keys", .engine = brightPiano, .cutoff = 1.0f,
          .decay = 3.0f, .sustain = 0.0f, .release = 0.2f, .fmIndex = 0.95f, .chorus = 0.2f, .space = 0.2f, .volumeDb = 1.5f },

        // ---- Leads -------------------------------------------------------------
        { .name = "Smooth Lead", .category = "Leads", .wave1 = saw, .unison = 2, .detune = 0.1f,
          .cutoff = 0.55f, .resonance = 0.2f, .attack = 0.01f, .release = 0.25f, .glide = 0.06f, .mono = true,
          .lfoRate = 5.5f, .vibrato = 0.25f, .echo = 0.2f, .space = 0.3f, .volumeDb = 3.0f },
        { .name = "Whistle Lead", .category = "Leads", .wave1 = sine, .wave2 = sine, .osc2Semis = 12.0f, .osc2Mix = 0.15f,
          .cutoff = 1.0f, .attack = 0.02f, .release = 0.3f, .glide = 0.08f, .mono = true, .lfoRate = 5.0f, .vibrato = 0.3f,
          .echo = 0.2f, .space = 0.35f, .volumeDb = 2.0f },
        { .name = "Square Lead", .category = "Leads", .wave1 = square,
          .cutoff = 0.6f, .resonance = 0.2f, .attack = 0.005f, .release = 0.2f, .glide = 0.05f, .mono = true,
          .lfoRate = 5.5f, .vibrato = 0.2f, .echo = 0.15f, .space = 0.25f },

        // ---- Brass -------------------------------------------------------------
        { .name = "Synth Brass", .category = "Brass", .wave1 = saw, .unison = 3, .detune = 0.2f,
          .cutoff = 0.35f, .resonance = 0.15f, .filterEnv = 0.5f, .fAttack = 0.06f, .fDecay = 0.4f, .fSustain = 0.4f, .fRelease = 0.3f,
          .attack = 0.03f, .release = 0.3f, .chorus = 0.2f, .space = 0.3f, .volumeDb = 0.0f },
        { .name = "Brass Stab", .category = "Brass", .wave1 = saw, .unison = 3, .detune = 0.2f,
          .cutoff = 0.35f, .resonance = 0.15f, .filterEnv = 0.6f, .fAttack = 0.01f, .fDecay = 0.25f, .fSustain = 0.2f, .fRelease = 0.15f,
          .attack = 0.005f, .decay = 0.35f, .sustain = 0.3f, .release = 0.15f, .space = 0.25f, .volumeDb = 6.0f },

        // ---- Bass --------------------------------------------------------------
        { .name = "Gospel Synth Bass", .category = "Bass", .wave1 = saw, .wave2 = square, .osc2Semis = -12.0f, .osc2Mix = 0.4f, .sub = 0.3f,
          .cutoff = 0.3f, .resonance = 0.25f, .filterEnv = 0.35f, .fDecay = 0.25f, .fSustain = 0.2f, .fRelease = 0.15f,
          .sustain = 0.9f, .release = 0.12f, .glide = 0.03f, .mono = true, .space = 0.0f, .volumeDb = 2.0f },
        { .name = "Deep Sub Bass", .category = "Bass", .wave1 = sine, .cutoff = 0.4f,
          .release = 0.15f, .mono = true, .space = 0.0f, .drive = 0.2f, .volumeDb = 2.0f },
        { .name = "Afro Synth Bass", .category = "Bass", .wave1 = square,
          .cutoff = 0.35f, .resonance = 0.35f, .filterEnv = 0.5f, .fDecay = 0.15f, .fSustain = 0.15f, .fRelease = 0.1f,
          .decay = 0.5f, .sustain = 0.5f, .release = 0.1f, .mono = true, .space = 0.0f, .volumeDb = 3.0f },
        { .name = "808 Bass", .category = "Bass", .engine = logDrum, .cutoff = 1.0f,
          .decay = 1.5f, .sustain = 0.0f, .release = 0.25f, .glide = 0.08f, .mono = true, .bell = 0.0f, .space = 0.0f, .drive = 0.4f, .volumeDb = 2.0f },

        // ---- Log drum (amapiano) -------------------------------------------------
        { .name = "Log Drum (amapiano)", .category = "Log drum", .engine = logDrum, .cutoff = 1.0f,
          .decay = 0.45f, .sustain = 0.0f, .release = 0.12f, .glide = 0.02f, .mono = true, .bell = 0.6f, .space = 0.08f, .drive = 0.35f, .volumeDb = 6.0f },
        { .name = "Log Drum (deep and long)", .category = "Log drum", .engine = logDrum, .cutoff = 1.0f,
          .decay = 0.9f, .sustain = 0.0f, .release = 0.2f, .glide = 0.03f, .mono = true, .bell = 0.35f, .space = 0.1f, .drive = 0.25f, .volumeDb = 4.0f },
    };
    return list;
}

const SynthPlugin::Preset* SynthPlugin::findPreset (const juce::String& name)
{
    for (auto& p : presets())
        if (name == p.name) return &p;
    return nullptr;
}

const char* SynthPlugin::defaultPresetFor (const juce::String& id)
{
    if (id == "dx7Piano")   return "Bright Electric Piano (DX7 style)";
    if (id == "m1Piano")    return "Bright Piano (M1 style)";
    if (id == "synthPluck") return "Worship Pluck (echo)";
    if (id == "synthLead")  return "Smooth Lead";
    if (id == "synthBass")  return "Gospel Synth Bass";
    if (id == "logDrum")    return "Log Drum (amapiano)";
    return "Supersaw Praise Pad";
}

void SynthPlugin::chooseInstrument (const juce::String& id)
{
    instrumentId = id;
    if (auto* p = findPreset (defaultPresetFor (id)))
        applyPreset (*p);
}

//==============================================================================
SynthPlugin::SynthPlugin (te::PluginCreationInfo info)
    : te::Plugin (info)
{
    auto* um = getUndoManager();
    const Preset& p = *findPreset ("Supersaw Praise Pad");
    instrumentId.referTo (state, "instrument", um, "synth");
    presetName.referTo (state, "preset", um, p.name);
    engine.referTo (state, "engine", um, p.engine);
    wave1.referTo (state, "wave1", um, p.wave1);
    wave2.referTo (state, "wave2", um, p.wave2);
    unison.referTo (state, "unison", um, p.unison);
    octave.referTo (state, "octave", um, p.octave);
    osc2Semis.referTo (state, "osc2Semis", um, p.osc2Semis);
    osc2Mix.referTo (state, "osc2Mix", um, p.osc2Mix);
    detune.referTo (state, "detune", um, p.detune);
    sub.referTo (state, "sub", um, p.sub);
    noise.referTo (state, "noise", um, p.noise);
    cutoff.referTo (state, "cutoff", um, p.cutoff);
    resonance.referTo (state, "resonance", um, p.resonance);
    filterEnv.referTo (state, "filterEnv", um, p.filterEnv);
    fAttack.referTo (state, "fAttack", um, p.fAttack);
    fDecay.referTo (state, "fDecay", um, p.fDecay);
    fSustain.referTo (state, "fSustain", um, p.fSustain);
    fRelease.referTo (state, "fRelease", um, p.fRelease);
    attack.referTo (state, "attack", um, p.attack);
    decay.referTo (state, "decay", um, p.decay);
    sustain.referTo (state, "sustain", um, p.sustain);
    release.referTo (state, "release", um, p.release);
    glide.referTo (state, "glide", um, p.glide);
    mono.referTo (state, "mono", um, p.mono);
    lfoRate.referTo (state, "lfoRate", um, p.lfoRate);
    vibrato.referTo (state, "vibrato", um, p.vibrato);
    lfoFilter.referTo (state, "lfoFilter", um, p.lfoFilter);
    fmIndex.referTo (state, "fmIndex", um, p.fmIndex);
    bell.referTo (state, "bell", um, p.bell);
    chorus.referTo (state, "chorus", um, p.chorus);
    echo.referTo (state, "echo", um, p.echo);
    echoBeats.referTo (state, "echoBeats", um, p.echoBeats);
    space.referTo (state, "space", um, p.space);
    drive.referTo (state, "drive", um, p.drive);
    volumeDb.referTo (state, "volumeDb", um, p.volumeDb);
    refreshSettings();
    startTimerHz (4);
}

SynthPlugin::~SynthPlugin()
{
    stopTimer();
    notifyListenersOfDeletion();
}

void SynthPlugin::timerCallback()
{
    bpm = juce::jlimit (30.0, 300.0, edit.tempoSequence.getTempoAt (edit.getTransport().getPosition()).getBpm());
}

void SynthPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
        refreshSettings();
    te::Plugin::valueTreePropertyChanged (v, id);
}

void SynthPlugin::refreshSettings()
{
    Live l;
    l.engine = juce::jlimit (0, 3, engine.get());
    l.wave1 = juce::jlimit (0, 3, wave1.get());
    l.wave2 = juce::jlimit (0, 3, wave2.get());
    l.unison = juce::jlimit (1, maxUnison, unison.get());
    l.octave = juce::jlimit (-2, 2, octave.get());
    l.osc2Semis = juce::jlimit (-24.0f, 24.0f, osc2Semis.get());
    l.osc2Mix = juce::jlimit (0.0f, 1.0f, osc2Mix.get());
    l.detune = juce::jlimit (0.0f, 1.0f, detune.get());
    l.sub = juce::jlimit (0.0f, 1.0f, sub.get());
    l.noise = juce::jlimit (0.0f, 1.0f, noise.get());
    l.cutoff = juce::jlimit (0.0f, 1.0f, cutoff.get());
    l.resonance = juce::jlimit (0.0f, 1.0f, resonance.get());
    l.filterEnv = juce::jlimit (-1.0f, 1.0f, filterEnv.get());
    l.fAttack = juce::jlimit (0.001f, 10.0f, fAttack.get());
    l.fDecay = juce::jlimit (0.01f, 20.0f, fDecay.get());
    l.fSustain = juce::jlimit (0.0f, 1.0f, fSustain.get());
    l.fRelease = juce::jlimit (0.01f, 20.0f, fRelease.get());
    l.attack = juce::jlimit (0.001f, 10.0f, attack.get());
    l.decay = juce::jlimit (0.01f, 20.0f, decay.get());
    l.sustain = juce::jlimit (0.0f, 1.0f, sustain.get());
    l.release = juce::jlimit (0.01f, 20.0f, release.get());
    l.glide = juce::jlimit (0.0f, 2.0f, glide.get());
    l.mono = mono.get();
    l.lfoRate = juce::jlimit (0.05f, 20.0f, lfoRate.get());
    l.vibrato = juce::jlimit (0.0f, 1.0f, vibrato.get());
    l.lfoFilter = juce::jlimit (0.0f, 1.0f, lfoFilter.get());
    l.fmIndex = juce::jlimit (0.0f, 1.0f, fmIndex.get());
    l.bell = juce::jlimit (0.0f, 1.0f, bell.get());
    l.chorus = juce::jlimit (0.0f, 1.0f, chorus.get());
    l.echo = juce::jlimit (0.0f, 1.0f, echo.get());
    l.echoBeats = juce::jlimit (0.125f, 2.0f, echoBeats.get());
    l.space = juce::jlimit (0.0f, 1.0f, space.get());
    l.drive = juce::jlimit (0.0f, 1.0f, drive.get());
    l.gain = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 12.0f, volumeDb.get()));
    const juce::SpinLock::ScopedLockType sl (liveLock);
    live = l;
}

void SynthPlugin::applyPreset (const Preset& p)
{
    engine = p.engine; wave1 = p.wave1; wave2 = p.wave2; unison = p.unison; octave = p.octave;
    osc2Semis = p.osc2Semis; osc2Mix = p.osc2Mix; detune = p.detune; sub = p.sub; noise = p.noise;
    cutoff = p.cutoff; resonance = p.resonance; filterEnv = p.filterEnv;
    fAttack = p.fAttack; fDecay = p.fDecay; fSustain = p.fSustain; fRelease = p.fRelease;
    attack = p.attack; decay = p.decay; sustain = p.sustain; release = p.release; glide = p.glide; mono = p.mono;
    lfoRate = p.lfoRate; vibrato = p.vibrato; lfoFilter = p.lfoFilter; fmIndex = p.fmIndex; bell = p.bell;
    chorus = p.chorus; echo = p.echo; echoBeats = p.echoBeats; space = p.space; drive = p.drive; volumeDb = p.volumeDb;
    presetName = p.name;
}

void SynthPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    bpm = juce::jlimit (30.0, 300.0, edit.tempoSequence.getTempoAt (edit.getTransport().getPosition()).getBpm());
    chorusL.assign ((size_t) (sampleRate * 0.04) + 4, 0.0f);
    chorusR.assign ((size_t) (sampleRate * 0.04) + 4, 0.0f);
    echoL.assign ((size_t) (sampleRate * 4.2) + 4, 0.0f);      // up to two beats at 30 BPM
    echoR.assign ((size_t) (sampleRate * 4.2) + 4, 0.0f);
    const double ms[numLines] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.7, 73.1 };
    for (int i = 0; i < numLines; ++i)
        lines[(size_t) i].assign ((size_t) (ms[i] * 1.7 * sampleRate / 1000.0) + 4, 0.0f);
    reset();
}

void SynthPlugin::reset()
{
    for (auto& v : voices) v = Voice();
    held.clear();
    pedal = false;
    bend = 0.0f;
    modWheel = 0.0f;
    for (auto* b : { &chorusL, &chorusR, &echoL, &echoR }) std::fill (b->begin(), b->end(), 0.0f);
    for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
    lineWrite.fill (0);
    lineDamp.fill (0.0f);
    chorusWrite = echoWrite = 0;
    echoLpL = echoLpR = 0.0f;
    dcL = dcR = dcInL = dcInR = 0.0f;
}

//==============================================================================
namespace
{
    inline float blep (double t, double dt)
    {
        if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }

    // One cycle of a wave at phase t (0..1), smoothed against harsh aliasing
    inline float wave (int shape, double t, double dt)
    {
        switch (shape)
        {
            case SynthPlugin::square:
            {
                auto t2 = t + 0.5; if (t2 >= 1.0) t2 -= 1.0;
                return (t < 0.5 ? 1.0f : -1.0f) + blep (t, dt) - blep (t2, dt);
            }
            case SynthPlugin::triangle:  return (float) (t < 0.5 ? 4.0 * t - 1.0 : 3.0 - 4.0 * t);
            case SynthPlugin::sine:      return (float) std::sin (juce::MathConstants<double>::twoPi * t);
            default:                     return (float) (2.0 * t - 1.0) - blep (t, dt);
        }
    }

    inline float readFrac (const std::vector<float>& buf, int write, float delay)
    {
        const auto size = (int) buf.size();
        auto pos = (float) write - delay;
        while (pos < 0.0f) pos += (float) size;
        const auto i = (int) pos;
        const auto f = pos - (float) i;
        return buf[(size_t) (i % size)] + (buf[(size_t) ((i + 1) % size)] - buf[(size_t) (i % size)]) * f;
    }

    inline float noiseFrom (juce::uint32& seed)
    {
        seed = seed * 1664525u + 1013904223u;
        return (float) (seed >> 8) / 8388608.0f - 1.0f;
    }

    inline double hzOf (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
}

void SynthPlugin::startVoice (Voice& v, int note, float velocity, bool legato)
{
    const auto& l = audioLive;
    const double played = note + 12.0 * l.octave;
    v.targetHz = hzOf (played);
    v.velocity = juce::jlimit (0.0f, 1.0f, velocity);
    v.note = note;
    v.down = true;
    v.sustained = false;
    v.age = ++ageCounter;

    if (legato && v.active)
    {
        // Mono legato: the pitch glides to the new note, the sound carries on
        if (l.glide <= 0.0f) v.hz = v.targetHz;
        return;
    }

    const bool glideFrom = l.mono && l.glide > 0.0f && v.active;
    if (! glideFrom) v.hz = v.targetHz;
    v.active = true;
    v.t = 0.0;
    v.amp.start();
    v.filt.start();
    if (! glideFrom)
    {
        v.amp.value = 0.0f;
        v.filt.value = 0.0f;
        for (int ch = 0; ch < 2; ++ch) v.ic1[ch] = v.ic2[ch] = 0.0f;
    }
    juce::Random r ((juce::int64) note * 7919 + ageCounter);
    v.noiseSeed = (juce::uint32) r.nextInt() | 1u;
    for (int u = 0; u < maxUnison; ++u)
    {
        v.ph1[(size_t) u] = l.unison > 1 ? r.nextDouble() : 0.0;
        v.ph2[(size_t) u] = l.unison > 1 ? r.nextDouble() : 0.0;
        v.spread[(size_t) u] = l.unison > 1 ? -1.0f + 2.0f * (float) u / (float) (l.unison - 1) : 0.0f;
    }
    v.subPh = 0.0;
    v.lfoPh = r.nextDouble();
    for (int i = 0; i < 3; ++i) v.fmC[i] = v.fmM[i] = 0.0;
    v.drumPh = 0.0;

    if (l.engine == brightPiano)
    {
        // Tuned partials, a little stretched like real piano strings; higher ones fade sooner.
        // Brighter (and harder) playing keeps more of the top.
        const auto f0 = v.targetHz;
        const auto tilt = 1.7f - 1.0f * l.fmIndex - 0.45f * v.velocity;
        const auto keyFade = std::pow (2.0f, -(float) (played - 60.0) / 24.0f);
        const auto stretch = 0.00025 + 0.00002 * juce::jlimit (0.0, 40.0, played - 48.0);
        float total = 0.0f;
        for (int n = 0; n < numPartials; ++n)
        {
            const auto k = (double) (n + 1);
            const auto f = f0 * k * std::sqrt (1.0 + stretch * k * k) * (n == 1 ? 1.0007 : 1.0);    // the 2nd partial a hair sharp: the chorused M1 shimmer
            const auto w = juce::MathConstants<double>::twoPi * juce::jmin (f, sampleRate * 0.45) / sampleRate;
            v.pCos[n] = (float) std::cos (w);
            v.pSin[n] = (float) std::sin (w);
            const auto phase = r.nextFloat() * juce::MathConstants<float>::twoPi;
            v.pRe[n] = std::cos (phase);
            v.pIm[n] = std::sin (phase);
            v.pAmp[n] = f < sampleRate * 0.45 ? std::pow ((float) k, -tilt) : 0.0f;
            total += v.pAmp[n];
            const auto tau = juce::jmax (0.08f, l.decay * 0.45f * keyFade / (1.0f + 0.55f * (float) n));
            v.pDecay[n] = std::exp (-1.0f / (tau * (float) sampleRate));
        }
        for (int n = 0; n < numPartials; ++n) v.pAmp[n] /= juce::jmax (0.5f, total);
        v.hammer = 1.0f;
        v.hammerLp = 0.0f;
    }
}

void SynthPlugin::noteOn (int note, float velocity)
{
    const auto& l = audioLive;
    if (l.mono)
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        held.push_back (note);
        auto& v = voices[0];
        for (size_t i = 1; i < voices.size(); ++i) voices[i].active = false;
        const bool legato = v.active && v.down;
        startVoice (v, note, velocity, legato);
        return;
    }

    Voice* v = nullptr;
    for (auto& x : voices) if (x.active && x.note == note) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices)
        {
            const bool xr = x.amp.stage == Env::rel, vr = v->amp.stage == Env::rel;
            if ((xr && ! vr) || (xr == vr && x.age < v->age)) v = &x;
        }
    }
    if (v->active && v->note != note) v->active = false;      // a stolen voice starts afresh
    startVoice (*v, note, velocity, false);
}

void SynthPlugin::noteOff (int note)
{
    const auto& l = audioLive;
    if (l.mono)
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        auto& v = voices[0];
        if (! v.active || v.note != note) return;
        if (! held.empty())
        {
            startVoice (v, held.back(), v.velocity, true);     // back to the key still held
            return;
        }
        v.down = false;
        if (pedal) v.sustained = true;
        else { v.amp.release(); v.filt.release(); }
        return;
    }
    for (auto& v : voices)
        if (v.active && v.down && v.note == note)
        {
            v.down = false;
            if (pedal) v.sustained = true;
            else { v.amp.release(); v.filt.release(); }
        }
}

void SynthPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr)
        return;

    {
        const juce::SpinLock::ScopedTryLockType sl (liveLock);
        if (sl.isLocked())
        {
            if (live.mono != audioLive.mono)
            {
                for (auto& v : voices) { v.amp.release(); v.filt.release(); }
                held.clear();
            }
            audioLive = live;
        }
    }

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
    auto allOff = [this]
    {
        for (auto& v : voices) if (v.active) { v.down = false; v.sustained = false; v.amp.release(); v.filt.release(); }
        held.clear();
    };

    if (fc.bufferForMidiMessages != nullptr)
    {
        if (fc.bufferForMidiMessages->isAllNotesOff)
            allOff();

        for (auto& m : *fc.bufferForMidiMessages)
        {
            const auto offset = juce::jlimit (0, juce::jmax (0, num - 1), juce::roundToInt (m.getTimeStamp() * sampleRate));
            renderTo (offset);
            if (m.isNoteOn())
                noteOn (m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff())
                noteOff (m.getNoteNumber());
            else if (m.isPitchWheel())
                bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
            else if (m.isControllerOfType (1))
                modWheel = (float) m.getControllerValue() / 127.0f;
            else if (m.isSustainPedalOn())
                pedal = true;
            else if (m.isSustainPedalOff())
            {
                pedal = false;
                for (auto& v : voices)
                    if (v.active && v.sustained && ! v.down) { v.sustained = false; v.amp.release(); v.filt.release(); }
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                allOff();
        }
    }
    renderTo (num);
}

//==============================================================================
void SynthPlugin::renderBlock (float* outL, float* outR, int num)
{
    const auto& l = audioLive;
    const auto sr = (float) sampleRate;
    const auto pi = juce::MathConstants<float>::pi;
    const auto twoPi = juce::MathConstants<double>::twoPi;

    // Envelopes: rise over 'attack', fall about 60 dB over 'decay'/'release'
    auto mulFor = [sr] (float seconds) { return std::exp (std::log (0.001f) / (juce::jmax (0.001f, seconds) * sr)); };
    const auto keys = l.engine == fmPiano || l.engine == brightPiano;
    const auto ampAtt = 1.0f / (juce::jmax (keys ? 0.002f : 0.001f, l.attack) * sr);
    const auto ampRel = mulFor (l.release);
    const auto fAtt = 1.0f / (l.fAttack * sr), fDec = mulFor (l.fDecay), fRel = mulFor (l.fRelease);
    const auto glideMul = l.glide > 0.0f ? std::exp (-1.0f / (l.glide * 0.35f * sr)) : 0.0f;
    const auto unisonGain = 1.0f / std::sqrt ((float) l.unison);
    const auto detuneCents = 4.0f + l.detune * 46.0f;
    const auto driveAmt = 1.0f + l.drive * 5.0f;
    const auto k = 2.0f - 1.85f * l.resonance;                    // filter damping: lower rings more
    const auto bendMul = std::pow (2.0, bend / 12.0);

    constexpr int controlRate = 16;
    for (int start = 0; start < num; start += controlRate)
    {
        const int n = juce::jmin (controlRate, num - start);
        for (auto& v : voices)
        {
            if (! v.active) continue;

            // Keys fade while held (like a real piano); higher notes sooner
            auto decaySec = l.decay;
            if (keys) decaySec *= std::pow (2.0f, -(float) (v.note - 60) / 24.0f);
            if (l.engine == brightPiano) decaySec *= 1.6f;          // the partials do most of the fading
            const auto ampDec = mulFor (decaySec);

            // Pitch: glide, bend, vibrato (grows in after the note starts, more with the mod wheel)
            if (glideMul > 0.0f) v.hz = v.targetHz + (v.hz - v.targetHz) * std::pow ((double) glideMul, (double) n);
            else v.hz = v.targetHz;
            v.lfoPh += l.lfoRate * n / sampleRate;
            if (v.lfoPh >= 1.0) v.lfoPh -= 1.0;
            const auto lfo = (float) std::sin (twoPi * v.lfoPh);
            const auto vibDepth = (l.vibrato * juce::jmin (1.0f, (float) v.t / 0.45f) + modWheel * 0.6f) * 0.5f;    // up to half a semitone
            const auto hz = v.hz * bendMul * std::pow (2.0, lfo * vibDepth / 12.0);

            // Filter for this short stretch
            const auto fEnvNow = v.filt.value;
            const auto keytrack = std::pow (2.0f, (float) (v.note - 60) / 24.0f);
            const auto base = 30.0f * std::pow (2.0f, l.cutoff * 9.4f);
            const auto fc = juce::jlimit (25.0f, sr * 0.45f, base * keytrack * std::pow (2.0f, l.filterEnv * fEnvNow * 6.0f)
                                                         * std::pow (2.0f, lfo * l.lfoFilter * 1.5f) * (0.8f + 0.4f * v.velocity));
            const bool filterOn = l.cutoff < 0.999f || l.filterEnv != 0.0f || l.lfoFilter > 0.0f;
            const auto g = std::tan (pi * fc / sr);
            const auto a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;

            const auto level = (keys ? 0.25f + 0.75f * v.velocity : 0.55f + 0.45f * v.velocity) * 0.5f;
            const auto dt1 = hz / sampleRate;
            const auto dt2 = dt1 * std::pow (2.0, l.osc2Semis / 12.0);

            for (int i = 0; i < n; ++i)
            {
                float s[2] = { 0.0f, 0.0f };
                switch (l.engine)
                {
                    case fmPiano:
                    {
                        // Three operator pairs (the DX7 electric piano's recipe):
                        //   body: carrier and modulator at the same pitch; the "bark" fades after the attack
                        //   tine: a modulator 14 times higher, gone in a moment: the bell-like ding
                        //   a second body slightly detuned, on the other side: the shimmer
                        const auto t = (float) v.t;
                        const auto barkEnv = 0.3f + 0.7f * std::exp (-t / 0.35f);
                        const auto idxA = (0.4f + 3.2f * l.fmIndex) * (0.35f + 0.9f * v.velocity) * barkEnv;
                        const auto idxB = l.bell * (1.0f + 2.5f * v.velocity) * std::exp (-t / 0.07f);
                        const double inc[3] = { dt1, dt1 * 1.0023, dt1 * 0.9977 };
                        const double modRatio[3] = { 1.0, 14.0, 1.0 };
                        float o[3];
                        for (int p = 0; p < 3; ++p)
                        {
                            const auto idx = p == 0 ? idxA : p == 1 ? idxB : idxA * 0.6f;
                            const auto m = std::sin (twoPi * v.fmM[p]);
                            o[p] = (float) std::sin (twoPi * v.fmC[p] + idx * m);
                            v.fmC[p] += inc[p];
                            v.fmM[p] += inc[p] * modRatio[p];
                            if (v.fmC[p] >= 1.0) v.fmC[p] -= 1.0;
                            if (v.fmM[p] >= 1.0) v.fmM[p] -= std::floor (v.fmM[p]);
                        }
                        const auto ding = o[1] * 0.45f * juce::jmin (1.0f, l.bell * 1.5f);
                        s[0] = o[0] * 0.62f + o[2] * 0.28f + ding;
                        s[1] = o[0] * 0.28f + o[2] * 0.62f + ding;
                        break;
                    }
                    case brightPiano:
                    {
                        float x = 0.0f, y = 0.0f;
                        for (int p = 0; p < numPartials; ++p)
                        {
                            const auto re = v.pRe[p] * v.pCos[p] - v.pIm[p] * v.pSin[p];
                            const auto im = v.pRe[p] * v.pSin[p] + v.pIm[p] * v.pCos[p];
                            v.pRe[p] = re; v.pIm[p] = im;
                            v.pAmp[p] *= v.pDecay[p];
                            if (p & 1) y += im * v.pAmp[p]; else x += im * v.pAmp[p];
                        }
                        // The hammer: a short knock of filtered noise when the key goes down
                        float knock = 0.0f;
                        if (v.hammer > 1.0e-4f)
                        {
                            const auto nz = noiseFrom (v.noiseSeed);
                            v.hammerLp += 0.35f * (nz - v.hammerLp);
                            knock = (nz - v.hammerLp) * v.hammer * 0.12f * (0.3f + v.velocity);
                            v.hammer *= std::exp (-1.0f / (0.004f * sr));
                        }
                        s[0] = (x * 1.25f + y * 0.75f) * 2.2f + knock;
                        s[1] = (x * 0.75f + y * 1.25f) * 2.2f + knock;
                        break;
                    }
                    case logDrum:
                    {
                        // A sine whose pitch drops fast after the hit (the "slide"), a knock on top, then warmth
                        const auto t = (float) v.t;
                        const auto drop = 1.0 + 1.2 * std::exp (-t / 0.03f);
                        v.drumPh += dt1 * drop;
                        if (v.drumPh >= 1.0) v.drumPh -= 1.0;
                        auto x = (float) std::sin (twoPi * v.drumPh) + 0.15f * (float) std::sin (2.0 * twoPi * v.drumPh);
                        const auto knockEnv = std::exp (-t / 0.006f);
                        x += l.bell * knockEnv * 1.2f * (float) std::sin (twoPi * v.drumPh * 3.01);
                        x = std::tanh (x * driveAmt) / std::tanh (driveAmt);
                        s[0] = s[1] = x * 0.9f;
                        break;
                    }
                    default:
                    {
                        float L = 0.0f, R = 0.0f;
                        for (int u = 0; u < l.unison; ++u)
                        {
                            const auto sp = v.spread[(size_t) u];
                            const auto mul = std::pow (2.0, sp * detuneCents / 1200.0);
                            const auto d1 = dt1 * mul;
                            auto& p1 = v.ph1[(size_t) u];
                            auto x = wave (l.wave1, p1, d1);
                            p1 += d1; if (p1 >= 1.0) p1 -= 1.0;
                            if (l.osc2Mix > 0.0f)
                            {
                                const auto d2 = dt2 * mul;
                                auto& p2 = v.ph2[(size_t) u];
                                x = x * (1.0f - 0.5f * l.osc2Mix) + wave (l.wave2, p2, d2) * l.osc2Mix;
                                p2 += d2; if (p2 >= 1.0) p2 -= 1.0;
                            }
                            const auto panR = 0.5f + 0.45f * sp, panL = 1.0f - panR;
                            L += x * panL; R += x * panR;
                        }
                        L *= unisonGain * 1.4f; R *= unisonGain * 1.4f;
                        if (l.sub > 0.0f)
                        {
                            const auto sb = (float) std::sin (twoPi * v.subPh) * l.sub * 0.8f;
                            v.subPh += dt1 * 0.5; if (v.subPh >= 1.0) v.subPh -= 1.0;
                            L += sb; R += sb;
                        }
                        if (l.noise > 0.0f)
                        {
                            const auto nz = noiseFrom (v.noiseSeed) * l.noise * 0.4f;
                            L += nz; R += nz;
                        }
                        if (l.drive > 0.0f) { L = std::tanh (L * driveAmt) / driveAmt * 1.5f; R = std::tanh (R * driveAmt) / driveAmt * 1.5f; }
                        s[0] = L; s[1] = R;
                        break;
                    }
                }

                if (filterOn)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const auto v0 = s[ch];
                        const auto v3 = v0 - v.ic2[ch];
                        const auto v1 = a1 * v.ic1[ch] + a2 * v3;
                        const auto v2 = v.ic2[ch] + a2 * v.ic1[ch] + a3 * v3;
                        v.ic1[ch] = 2.0f * v1 - v.ic1[ch];
                        v.ic2[ch] = 2.0f * v2 - v.ic2[ch];
                        s[ch] = v2;
                    }

                v.filt.next (fAtt, fDec, l.fSustain, fRel);
                const auto e = v.amp.next (ampAtt, ampDec, l.sustain, ampRel);
                outL[start + i] += s[0] * e * level;
                outR[start + i] += s[1] * e * level;
                v.t += 1.0 / sampleRate;
            }
            if (v.amp.stage == Env::idle || (keys && v.amp.value < 1.0e-4f && v.amp.stage != Env::att)
                || (v.amp.stage == Env::sus && v.amp.value <= 0.0f))
                v.active = false;
        }
    }

    // ---- Chorus, echo, space -------------------------------------------------
    const auto chorusInc = 0.33 / sampleRate;
    const auto echoSamples = juce::jlimit (1.0f, (float) echoL.size() - 4.0f, (float) (60.0 / bpm.load() * l.echoBeats * sampleRate));
    const auto echoFb = 0.25f + 0.35f * l.echo;
    const auto echoLpA = 1.0f - std::exp (-2.0f * pi * 3500.0f / sr);
    const auto wet = l.space * 0.55f, dry = 1.0f - l.space * 0.25f;
    const auto rt = 1.6f + l.space * 4.5f;
    const double ms[numLines] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.7, 73.1 };
    float lineGain[numLines];
    int lineLen[numLines];
    for (int j = 0; j < numLines; ++j)
    {
        lineLen[j] = juce::jmin ((int) lines[(size_t) j].size() - 2, (int) (ms[j] * (1.0 + l.space * 0.6) * sampleRate / 1000.0));
        lineGain[j] = std::pow (10.0f, -3.0f * (float) lineLen[j] / (rt * sr));
    }
    const auto dcCoef = 1.0f - 2.0f * pi * 12.0f / sr;
    const auto gain = l.gain;

    for (int i = 0; i < num; ++i)
    {
        auto L = outL[i] * gain, R = outR[i] * gain;

        if (l.chorus > 0.001f)
        {
            chorusL[(size_t) chorusWrite] = L;
            chorusR[(size_t) chorusWrite] = R;
            const auto m1 = (float) std::sin (twoPi * chorusPhase), m2 = (float) std::cos (twoPi * chorusPhase);
            chorusPhase += chorusInc;
            if (chorusPhase >= 1.0) chorusPhase -= 1.0;
            const auto cl = readFrac (chorusL, chorusWrite, (0.012f + 0.004f * m1) * sr);
            const auto cr = readFrac (chorusR, chorusWrite, (0.014f + 0.004f * m2) * sr);
            chorusWrite = (chorusWrite + 1) % (int) chorusL.size();
            L = L * (1.0f - 0.2f * l.chorus) + cr * 0.5f * l.chorus;
            R = R * (1.0f - 0.2f * l.chorus) + cl * 0.5f * l.chorus;
        }

        if (l.echo > 0.001f)
        {
            // Ping-pong: each repeat crosses to the other side, a little darker
            const auto el = readFrac (echoL, echoWrite, echoSamples);
            const auto er = readFrac (echoR, echoWrite, echoSamples);
            echoLpL += echoLpA * (el - echoLpL);
            echoLpR += echoLpA * (er - echoLpR);
            echoL[(size_t) echoWrite] = 0.5f * (L + R) + echoLpR * echoFb;
            echoR[(size_t) echoWrite] = echoLpL * echoFb;
            echoWrite = (echoWrite + 1) % (int) echoL.size();
            L += echoLpL * l.echo * 0.6f;
            R += echoLpR * l.echo * 0.6f;
        }

        if (l.space > 0.001f)
        {
            const auto in = 0.5f * (L + R);
            float outs[numLines], sum = 0.0f;
            for (int j = 0; j < numLines; ++j)
            {
                const auto& buf = lines[(size_t) j];
                const auto size = (int) buf.size();
                outs[j] = buf[(size_t) ((lineWrite[(size_t) j] - lineLen[j] + size) % size)];
                sum += outs[j];
            }
            const auto mix = sum * (2.0f / (float) numLines);
            float wl = 0.0f, wr = 0.0f;
            for (int j = 0; j < numLines; ++j)
            {
                auto fb = (outs[j] - mix) * lineGain[j];
                lineDamp[(size_t) j] += 0.65f * (fb - lineDamp[(size_t) j]);
                auto& buf = lines[(size_t) j];
                buf[(size_t) lineWrite[(size_t) j]] = lineDamp[(size_t) j] + in * ((j & 1) ? -0.35f : 0.35f);
                lineWrite[(size_t) j] = (lineWrite[(size_t) j] + 1) % (int) buf.size();
                if (j & 1) wr += outs[j]; else wl += outs[j];
            }
            L = L * dry + wl * wet * 0.5f;
            R = R * dry + wr * wet * 0.5f;
        }

        const auto ol = L - dcInL + dcCoef * dcL; dcInL = L; dcL = ol;
        const auto orr = R - dcInR + dcCoef * dcR; dcInR = R; dcR = orr;
        // A soft ceiling: the sharp first instant of a pluck or a hard chord is rounded, never clipped
        auto ceiling = [] (float x)
        {
            const auto a = std::abs (x);
            if (a <= 0.75f) return x;
            return std::copysign (0.75f + 0.2f * std::tanh ((a - 0.75f) / 0.2f), x);
        };
        outL[i] = ceiling (ol);
        outR[i] = ceiling (orr);
    }
}
