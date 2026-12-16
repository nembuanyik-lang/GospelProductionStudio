#include "RoomReverbPlugin.h"

const char* RoomReverbPlugin::xmlTypeName = "gpsRoomReverb";

const std::vector<RoomReverbPlugin::Room>& RoomReverbPlugin::rooms()
{
    //  name              decay low  high (s)  first echoes: spread ms, level, how many   build ms  pre-delay ms
    static const std::vector<Room> list {
        { "Vocal plate",   1.7f, 1.4f,   0.0f, 0.0f,  0,   2.0f,  12.0f },
        { "Studio room",   0.6f, 0.38f, 28.0f, 0.55f, 12,  8.0f,   2.0f },
        { "Chapel",        1.5f, 0.95f, 48.0f, 0.5f,  12, 18.0f,   8.0f },
        { "Church",        2.8f, 1.7f,  80.0f, 0.45f, 14, 32.0f,  18.0f },
        { "Concert hall",  2.2f, 1.5f,  70.0f, 0.4f,  16, 28.0f,  20.0f },
        { "Cathedral",     5.0f, 2.8f, 120.0f, 0.35f, 12, 55.0f,  30.0f },
    };
    return list;
}

juce::String RoomReverbPlugin::roomName (int i)
{
    return rooms()[(size_t) juce::jlimit (0, (int) rooms().size() - 1, i)].name;
}

RoomReverbPlugin::RoomReverbPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    const float lastRoom = (float) rooms().size() - 1.0f;
    room       = { *this, "room", "roomType", "Room", 3.0f, { 0.0f, lastRoom },
                   [] (float v) { return roomName (juce::roundToInt (v)); },
                   [] (const juce::String& s)
                   {
                       for (int i = 0; i < (int) rooms().size(); ++i) if (s.equalsIgnoreCase (rooms()[(size_t) i].name)) return (float) i;
                       return s.getFloatValue();
                   } };
    length     = { *this, "length", "roomLength", "Length", 1.0f, { 0.4f, 2.0f },
                   [] (float v) { return "x" + juce::String (v, 2); },
                   [] (const juce::String& s) { return s.retainCharacters ("0123456789.").getFloatValue(); } };
    preDelayMs = { *this, "pre-delay", "roomPreDelay", "Pre-delay", 20.0f, { 0.0f, 150.0f },
                   [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; },
                   [] (const juce::String& s) { return s.getFloatValue(); } };
    tone       = { *this, "tone", "roomTone", "Tone", 0.5f, { 0.0f, 1.0f },
                   [] (float v) { return v < 0.34f ? "dark" : v < 0.67f ? "natural" : "bright"; },
                   [] (const juce::String& s) { return s.getFloatValue(); } };
    width      = { *this, "width", "roomWidth", "Width", 1.0f, { 0.0f, 1.0f },
                   [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; },
                   [] (const juce::String& s) { return s.getFloatValue() / 100.0f; } };
    lowCutHz   = { *this, "low cut freq", "roomLowCut", "Low cut", 150.0f, { 20.0f, 600.0f },
                   [] (float v) { return juce::String (juce::roundToInt (v)) + " Hz"; },
                   [] (const juce::String& s) { return s.getFloatValue(); } };
    wetDb      = { *this, "room level", "roomWet", "Room level", 0.0f, { -40.0f, 6.0f },
                   [] (float v) { return juce::String (v, 1) + " dB"; },
                   [] (const juce::String& s) { return s.getFloatValue(); } };
    dryDb      = { *this, "dry level", "roomDry", "Dry level", -60.0f, { -60.0f, 0.0f },
                   [] (float v) { return v <= -59.9f ? juce::String ("off") : juce::String (v, 1) + " dB"; },
                   [] (const juce::String& s) { return s.containsIgnoreCase ("off") ? -60.0f : s.getFloatValue(); } };
    roomFile.referTo (state, "roomFile", getUndoManager(), {});
}

RoomReverbPlugin::~RoomReverbPlugin()
{
    builder.removeAllJobs (true, 10000);
    notifyListenersOfDeletion();
    for (auto* p : { &room, &length, &preDelayMs, &tone, &width, &lowCutHz, &wetDb, &dryDb })
        p->reset();
}

void RoomReverbPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto* p : { &room, &length, &preDelayMs, &tone, &width, &lowCutHz, &wetDb, &dryDb })
        p->setFromValueTree (v);
    if (v.hasProperty ("roomFile"))
        roomFile = v["roomFile"].toString();
    scheduleRebuild();
}

void RoomReverbPlugin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
    {
        static const juce::Identifier ids[] = { "roomType", "roomLength", "roomPreDelay", "roomTone", "roomFile" };
        for (auto& i : ids)
            if (id == i) { scheduleRebuild(); break; }
    }
    te::Plugin::valueTreePropertyChanged (v, id);
}

//==============================================================================
juce::AudioBuffer<float> RoomReverbPlugin::makeRoom (int roomIndex, float lengthScale, float toneAmount, float preDelay, double sr)
{
    const auto& r = rooms()[(size_t) juce::jlimit (0, (int) rooms().size() - 1, roomIndex)];
    lengthScale = juce::jlimit (0.3f, 3.0f, lengthScale);
    toneAmount = juce::jlimit (0.0f, 1.0f, toneAmount);
    const float rtLow = r.rtLow * lengthScale;
    const float rtHigh = juce::jmin (rtLow, r.rtHigh * lengthScale * (0.65f + 0.7f * toneAmount));
    const float rtMid = 0.5f * (rtLow + rtHigh);
    const float pre = juce::jmax (0.0f, preDelay) / 1000.0f;
    const int n = (int) (juce::jmin (9.0f, pre + rtLow * 1.15f + 0.05f) * sr);

    juce::AudioBuffer<float> ir (2, n);
    ir.clear();
    const auto pi = juce::MathConstants<float>::pi;

    // Two-pole filters for splitting the noise into low, middle and high bands
    auto onePole = [&] (float hz) { return 1.0f - std::exp (-2.0f * pi * hz / (float) sr); };
    const float aLow = onePole (420.0f), aHigh = onePole (3200.0f), aAir = onePole (5000.0f + 11000.0f * toneAmount);
    const float build = juce::jmax (0.001f, r.buildMs / 1000.0f);

    for (int ch = 0; ch < 2; ++ch)
    {
        juce::Random rng (1234 + roomIndex * 31 + ch * 977);      // the same room every time, a different one per ear
        float l1 = 0, l2 = 0, h1 = 0, h2 = 0, air1 = 0, air2 = 0;
        auto* d = ir.getWritePointer (ch);
        const int start = (int) (pre * sr);
        for (int i = start; i < n; ++i)
        {
            const float t = (float) (i - start) / (float) sr;
            const float x = rng.nextFloat() * 2.0f - 1.0f;
            l1 += aLow * (x - l1);   l2 += aLow * (l1 - l2);           // low band
            h1 += aHigh * (x - h1);  h2 += aHigh * (h1 - h2);          // below the high band
            const float low = l2, high = x - h2, mid = h2 - l2;
            const float eLow = std::exp (-6.9078f * t / rtLow), eMid = std::exp (-6.9078f * t / rtMid), eHigh = std::exp (-6.9078f * t / rtHigh);
            float y = low * eLow + mid * eMid + high * eHigh;
            y *= 1.0f - std::exp (-t / build);                         // the echoes thicken into a tail
            air1 += aAir * (y - air1); air2 += aAir * (air1 - air2);   // the room's top end
            d[i] = air2;
        }

        // The first echoes off the walls: separate taps, louder in one ear or the other
        juce::Random taps (99 + roomIndex * 7);
        for (int k = 0; k < r.earlyTaps; ++k)
        {
            const float when = r.earlySpreadMs / 1000.0f * std::pow ((k + 0.5f + 0.4f * (taps.nextFloat() - 0.5f)) / (float) r.earlyTaps, 1.4f);
            const float side = taps.nextFloat() * 2.0f - 1.0f;
            const float g = r.earlyGain * (0.6f + 0.4f * taps.nextFloat()) * std::exp (-2.5f * when / juce::jmax (0.001f, r.earlySpreadMs / 1000.0f))
                            * (ch == 0 ? 0.5f + 0.5f * side : 0.5f - 0.5f * side);
            const int at = start + (int) (when * sr);
            for (int j = -2; j <= 2; ++j)                               // a short, slightly soft tap
                if (at + j >= 0 && at + j < n)
                    d[at + j] += g * (1.0f - (float) std::abs (j) / 3.0f) * 0.5f;
        }
    }

    // The same loudness for every room: the energy of the answer is fixed
    double e = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < n; ++i) e += (double) ir.getSample (ch, i) * ir.getSample (ch, i);
    if (e > 0.0)
        ir.applyGain ((float) (0.7 / std::sqrt (e / 2.0)));
    return ir;
}

//==============================================================================
void RoomReverbPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    maxBlock = juce::jmax (512, info.blockSizeSamples);
    wet.setSize (2, maxBlock, false, false, true);
    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 2 };
    rebuildNow();                              // before prepare: the room is ready for the very first block
    convolution.prepare (spec);
    prepared = true;
    lastLowCut = -1.0f;
    reset();
}

void RoomReverbPlugin::reset()
{
    convolution.reset();
    for (int c = 0; c < 2; ++c) hpX1[c] = hpX2[c] = hpY1[c] = hpY2[c] = 0.0f;
}

void RoomReverbPlugin::rebuildNow()
{
    const juce::ScopedLock sl (buildLock);
    const juce::String file = roomFile.get();
    if (file.isNotEmpty())
    {
        const juce::File f (file);
        if (f.existsAsFile())
        {
            convolution.loadImpulseResponse (f, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::yes, 0,
                                             juce::dsp::Convolution::Normalise::yes);
            ready = true;
            return;
        }
    }
    auto ir = makeRoom (juce::roundToInt (room.getCurrentValue()), length.getCurrentValue(), tone.getCurrentValue(),
                        preDelayMs.getCurrentValue(), sampleRate);
    convolution.loadImpulseResponse (std::move (ir), sampleRate, juce::dsp::Convolution::Stereo::yes,
                                     juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    ready = true;
}

void RoomReverbPlugin::scheduleRebuild()
{
    if (! prepared.load())
        return;                                // initialise() builds it
    dirty = true;
    if (building.exchange (true))
        return;                                // the running job will see 'dirty'
    builder.addJob ([this]
    {
        while (dirty.exchange (false))
            rebuildNow();
        building = false;
        if (dirty.load()) scheduleRebuild();
    });
}

juce::String RoomReverbPlugin::loadRoomFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr)
        return "This file is not a sound file the app can read (use a WAV impulse response).";
    if (r->lengthInSamples > (juce::int64) (r->sampleRate * 12.0))
        return "This file is longer than 12 seconds: a room recording (impulse response) is usually a few seconds long.";
    roomFile = f.getFullPathName();
    return {};
}

void RoomReverbPlugin::useBuiltInRoom()
{
    roomFile = juce::String();
}

//==============================================================================
void RoomReverbPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    auto& buffer = *fc.destBuffer;
    const int channels = juce::jmin (2, buffer.getNumChannels());
    if (channels == 0)
        return;

    // Low cut on the room (keeps the mix clear of a boomy tail)
    const auto cut = juce::jlimit (20.0f, 600.0f, lowCutHz.getCurrentValue());
    if (std::abs (cut - lastLowCut) > 0.5f)
    {
        const auto w = juce::MathConstants<double>::twoPi * cut / sampleRate, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
        const auto a0 = 1.0 + al;
        hb0 = (float) ((1.0 + c) / 2.0 / a0); hb1 = (float) (-(1.0 + c) / a0); hb2 = hb0;
        ha1 = (float) (-2.0 * c / a0); ha2 = (float) ((1.0 - al) / a0);
        lastLowCut = cut;
    }
    const auto targetWet = juce::Decibels::decibelsToGain (wetDb.getCurrentValue(), -40.0f);
    const auto targetDry = dryDb.getCurrentValue() <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (dryDb.getCurrentValue());
    const auto w = juce::jlimit (0.0f, 1.0f, width.getCurrentValue());

    for (int done = 0; done < fc.bufferNumSamples; )
    {
        const int num = juce::jmin (maxBlock, fc.bufferNumSamples - done);
        const int start = fc.bufferStartSample + done;
        for (int c = 0; c < 2; ++c)
            wet.copyFrom (c, 0, buffer, juce::jmin (c, channels - 1), start, num);

        juce::dsp::AudioBlock<float> block (wet.getArrayOfWritePointers(), 2, (size_t) num);
        convolution.process (juce::dsp::ProcessContextReplacing<float> (block));

        auto* L = wet.getWritePointer (0);
        auto* R = wet.getWritePointer (1);
        for (int c = 0; c < 2; ++c)
        {
            auto* d = wet.getWritePointer (c);
            for (int i = 0; i < num; ++i)
            {
                const auto x = d[i];
                const auto y = hb0 * x + hb1 * hpX1[c] + hb2 * hpX2[c] - ha1 * hpY1[c] - ha2 * hpY2[c];
                hpX2[c] = hpX1[c]; hpX1[c] = x; hpY2[c] = hpY1[c]; hpY1[c] = y;
                d[i] = y;
            }
        }
        for (int i = 0; i < num; ++i)
        {
            const auto m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]) * w;
            L[i] = m + s; R[i] = m - s;
        }

        // Smooth level changes over the block
        const auto wetStep = (targetWet - wetGain) / (float) num, dryStep = (targetDry - dryGain) / (float) num;
        for (int c = 0; c < channels; ++c)
        {
            auto* out = buffer.getWritePointer (c, start);
            const auto* in = wet.getReadPointer (channels == 1 ? 0 : c);
            float wg = wetGain, dg = dryGain;
            for (int i = 0; i < num; ++i)
            {
                wg += wetStep; dg += dryStep;
                out[i] = out[i] * dg + in[i] * wg;
            }
        }
        wetGain = targetWet;
        dryGain = targetDry;
        done += num;
    }
}
