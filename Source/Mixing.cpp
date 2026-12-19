#include "Mixing.h"
#include "DeEsserPlugin.h"
#include "VocalEqPlugin.h"
#include "VocalCompPlugin.h"
#include "VocalDelayPlugin.h"
#include "VocalRiderPlugin.h"
#include "MixTools.h"
#include "RoomReverbPlugin.h"
#include "StudioLookAndFeel.h"
#include "MasterPlugin.h"
#include "VocalTunePlugin.h"
#include "AnalyserPlugin.h"

namespace Mixing
{
namespace
{
    const juce::Identifier returnFlag ("gpsReturn");     // -1 or absent: a song track

    te::AuxSendPlugin* findSendPlugin (te::AudioTrack& track, int bus)
    {
        for (auto* p : track.pluginList.getPlugins())
            if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p))
                if (s->getBusNumber() == bus)
                    return s;
        return nullptr;
    }

    double tempoAtStart (te::Edit& edit)
    {
        return edit.tempoSequence.getTempos().isEmpty() ? 90.0 : edit.tempoSequence.getTempos()[0]->getBpm();
    }
}

juce::String busName (int bus)
{
    return bus == reverbBus ? "Reverb" : bus == delayBus ? "Delay" : "Bus " + juce::String (bus + 1);
}

bool isReturnTrack (const te::AudioTrack& t)
{
    return getReturnBus (t) >= 0;
}

int getReturnBus (const te::AudioTrack& t)
{
    return (int) t.state.getProperty (returnFlag, -1);
}

juce::Array<te::AudioTrack*> getSongTracks (te::Edit& edit)
{
    juce::Array<te::AudioTrack*> result;
    for (auto* t : te::getAudioTracks (edit))
        if (! isReturnTrack (*t) && ! isGroupBus (*t))
            result.add (t);
    return result;
}

te::AudioTrack* findReturn (te::Edit& edit, int bus)
{
    for (auto* t : te::getAudioTracks (edit))
        if (getReturnBus (*t) == bus)
            return t;
    return nullptr;
}

// The shared reverb: a church, fully wet (the dry sound stays on each track)
static te::Plugin::Ptr makeSharedRoom (te::Edit& edit)
{
    auto p = edit.getPluginCache().createNewPlugin (RoomReverbPlugin::xmlTypeName, {});
    if (auto* r = dynamic_cast<RoomReverbPlugin*> (p.get()))
    {
        r->room.setParameter (3.0f, juce::dontSendNotification);          // Church
        r->length.setParameter (0.8f, juce::dontSendNotification);        // about 2.2 s: clear words in a warm room
        r->preDelayMs.setParameter (25.0f, juce::dontSendNotification);
        r->lowCutHz.setParameter (150.0f, juce::dontSendNotification);
        r->wetDb.setParameter (0.0f, juce::dontSendNotification);
        r->dryDb.setParameter (-60.0f, juce::dontSendNotification);
    }
    return p;
}

te::AudioTrack* ensureReturn (te::Edit& edit, int bus)
{
    if (auto* t = findReturn (edit, bus))
        return t;

    auto track = edit.insertNewAudioTrack (te::TrackInsertPoint::getEndOfTracks (edit), nullptr, true);
    if (track == nullptr)
        return nullptr;

    track->state.setProperty (returnFlag, bus, nullptr);
    track->setName (busName (bus) + " (shared)");
    track->setColour (bus == reverbBus ? juce::Colour (0xff7e8fe0) : juce::Colour (0xff5fb8b0));

    if (auto ret = edit.getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
    {
        if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (ret.get()))
            r->busNumber = bus;
        track->pluginList.insertPlugin (ret, 0, nullptr);
    }

    if (bus == reverbBus)
    {
        if (auto p = makeSharedRoom (edit))
            track->pluginList.insertPlugin (p, 1, nullptr);
    }
    else
    {
        // 1.35: the vocal echo, all echo (the dry voice stays on each track): in time with the
        // song, darker each time round, quieter while the voice sings
        if (auto p = edit.getPluginCache().createNewPlugin (VocalDelayPlugin::xmlTypeName, {}))
        {
            if (auto* d = dynamic_cast<VocalDelayPlugin*> (p.get()))
            {
                d->timeIndex.setParameter (1.0f, juce::dontSendNotification);     // dotted 1/8
                d->feedback.setParameter (25.0f, juce::dontSendNotification);
                d->wetDb.setParameter (0.0f, juce::dontSendNotification);
                d->dryDb.setParameter (-60.0f, juce::dontSendNotification);
                d->ducking.setParameter (60.0f, juce::dontSendNotification);
            }
            track->pluginList.insertPlugin (p, 1, nullptr);
        }
    }
    return track.get();
}

void prepareSong (te::Edit& edit)
{
    for (int bus = 0; bus < numBuses; ++bus)
        ensureReturn (edit, bus);

    // Songs made before 1.13: the shared reverb becomes a real room (once)
    if (auto* t = findReturn (edit, reverbBus))
    {
        auto& list = t->pluginList;
        for (int i = 0; i < list.size(); ++i)
            if (auto* old = dynamic_cast<te::ReverbPlugin*> (list[i]))
            {
                const bool wasOn = old->isEnabled();
                old->deleteFromParent();
                if (auto p = makeSharedRoom (edit))
                {
                    p->setEnabled (wasOn);
                    list.insertPlugin (p, i, nullptr);
                }
                break;
            }
    }

    bool haveMeter = false;
    for (auto* p : edit.getMasterPluginList().getPlugins())
        haveMeter = haveMeter || dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr;
    if (! haveMeter)
        if (auto p = edit.getPluginCache().createNewPlugin (te::LevelMeterPlugin::xmlTypeName, {}))
            edit.getMasterPluginList().insertPlugin (p, edit.getMasterPluginList().getPlugins().size(), nullptr);
}

float getSendDb (te::AudioTrack& track, int bus)
{
    if (auto* s = findSendPlugin (track, bus))
        return juce::jmax (sendOffDb, s->getGainDb());
    return sendOffDb;
}

void setSendDb (te::AudioTrack& track, int bus, float db)
{
    auto* send = findSendPlugin (track, bus);
    if (send == nullptr)
    {
        if (db <= sendOffDb)
            return;

        ensureReturn (track.edit, bus);
        auto p = track.edit.getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
        send = dynamic_cast<te::AuxSendPlugin*> (p.get());
        if (send == nullptr)
            return;
        send->busNumber = bus;

        // After the fader (post-fader send), before the meter
        int index = track.pluginList.getPlugins().size();
        const auto plugins = track.pluginList.getPlugins();
        for (int i = 0; i < plugins.size(); ++i)
            if (dynamic_cast<te::LevelMeterPlugin*> (plugins[i].get()) != nullptr)
                index = juce::jmin (index, i);
        track.pluginList.insertPlugin (p, index, nullptr);
    }
    send->setGainDb (db <= sendOffDb ? -100.0f : db);
}

bool isMixerPlugin (te::Plugin& p)
{
    return dynamic_cast<te::VolumeAndPanPlugin*> (&p) != nullptr
        || dynamic_cast<te::LevelMeterPlugin*> (&p) != nullptr
        || dynamic_cast<te::AuxSendPlugin*> (&p) != nullptr
        || dynamic_cast<te::AuxReturnPlugin*> (&p) != nullptr
        || dynamic_cast<AnalyserPlugin*> (&p) != nullptr;
}

const std::vector<BuiltIn>& builtInEffects()
{
    static const std::vector<BuiltIn> list {
        { VocalTunePlugin::xmlTypeName,      "Vocal tuning",    "gentle pitch correction for a voice" },
        { VocalEqPlugin::xmlTypeName,        "Vocal EQ",        "low cut, less mud, clear words, a little air" },
        { VocalCompPlugin::xmlTypeName,      "Vocal compressor", "two-stage, like the pros: even and warm" },
        { VocalRiderPlugin::xmlTypeName,     "Vocal level rider", "soft words and strong lines at one level" },
        { VocalDelayPlugin::xmlTypeName,     "Vocal echo",      "in time with the song, quieter while you sing" },
        { ChannelEqPlugin::xmlTypeName,      "Channel EQ",      "six bands with a curve: the everyday EQ for any track" },
        { ClassicCompPlugin::xmlTypeName,    "Classic compressor", "smooth, punchy or glue, with Mix for parallel" },
        { TapePlugin::xmlTypeName,           "Tape warmth",     "the soft, full sound of analogue tape" },
        { PunchPlugin::xmlTypeName,          "Punch",           "more or less attack and ring on each hit" },
        { WidthPlugin::xmlTypeName,          "Stereo width",    "wider or narrower, bass kept in the middle" },
        { te::EqualiserPlugin::xmlTypeName,  "EQ (4 bands)",    "shape the tone: less mud, more clarity" },
        { te::CompressorPlugin::xmlTypeName, "Compressor",      "even out loud and soft words" },
        { DeEsserPlugin::xmlTypeName,        "De-esser",        "soften harsh S and SH sounds in a voice" },
        { RoomReverbPlugin::xmlTypeName,     "Room reverb",     "a real room on this track only: plate, church, hall..." },
        { te::ReverbPlugin::xmlTypeName,     "Simple reverb",   "the older, lighter reverb" },
        { te::DelayPlugin::xmlTypeName,      "Delay (echo)",    "echoes" },
        { te::ChorusPlugin::xmlTypeName,     "Chorus",          "wider, shimmering keys and guitars" },
        { te::PhaserPlugin::xmlTypeName,     "Phaser",          "swirling sound" },
        { te::LowPassPlugin::xmlTypeName,    "Filter (low/high cut)", "cut rumble or harshness" },
    };
    return list;
}

te::Plugin::Ptr createBuiltIn (te::Edit& edit, const juce::String& type)
{
    auto p = edit.getPluginCache().createNewPlugin (type, {});
    if (auto* r = dynamic_cast<te::ReverbPlugin*> (p.get()))
    {
        r->setRoomSize (0.6f);
        r->setWet (0.1f);        // about -10 dB of room
        r->setDry (0.5f);        // dry sound unchanged (0 dB)
    }
    if (auto* d = dynamic_cast<te::DelayPlugin*> (p.get()))
    {
        d->lengthMs = juce::roundToInt (60000.0 / tempoAtStart (edit) * 0.75);
        d->mixValue = 0.25f;
        if (d->mixProportion != nullptr) d->mixProportion->setParameter (0.25f, juce::dontSendNotification);
    }
    if (auto* rr = dynamic_cast<RoomReverbPlugin*> (p.get()))
    {
        rr->room.setParameter (0.0f, juce::dontSendNotification);         // a vocal plate on one track
        rr->wetDb.setParameter (-12.0f, juce::dontSendNotification);
        rr->dryDb.setParameter (0.0f, juce::dontSendNotification);
    }
    return p;
}

std::vector<te::Plugin*> getMasterEffects (te::Edit& edit)
{
    std::vector<te::Plugin*> result;
    for (auto* p : edit.getMasterPluginList().getPlugins())
        if (! isMixerPlugin (*p))
            result.push_back (p);
    return result;
}

te::Plugin* addMasterEffect (te::Edit& edit, te::Plugin::Ptr p)
{
    if (p == nullptr)
        return nullptr;
    // Before the mastering and the meter: mastering is always the last polish
    auto& list = edit.getMasterPluginList();
    int index = list.getPlugins().size();
    for (int i = 0; i < list.getPlugins().size(); ++i)
    {
        auto* q = list.getPlugins()[i].get();
        if (dynamic_cast<MasterPlugin*> (q) != nullptr || dynamic_cast<te::LevelMeterPlugin*> (q) != nullptr
             || dynamic_cast<AnalyserPlugin*> (q) != nullptr)
        {
            index = i;
            break;
        }
    }
    list.insertPlugin (p, index, nullptr);
    return p.get();
}

//==============================================================================
//  Generic panel for built-in effects
//==============================================================================
namespace
{
    // Gospel starting points for the built-in effects: parameter ID -> value
    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };

    const std::vector<Preset>& presetsFor (const juce::String& type)
    {
        static const std::vector<Preset> none;
        static const std::vector<Preset> eq {
            { "Flat (no change)",       { { "Low-pass gain", 0 }, { "Mid gain 1", 0 }, { "Mid gain 2", 0 }, { "High-pass gain", 0 } } },
            { "Lead vocal: clear",      { { "Low-pass freq", 100 }, { "Low-pass gain", -4 }, { "Mid freq 1", 300 }, { "Mid gain 1", -2 }, { "Mid Q 1", 0.8f },
                                          { "Mid freq 2", 3500 }, { "Mid gain 2", 2.5f }, { "Mid Q 2", 0.7f }, { "High-pass freq", 10000 }, { "High-pass gain", 2 } } },
            { "Choir: warm and soft",   { { "Low-pass freq", 120 }, { "Low-pass gain", -3 }, { "Mid freq 1", 250 }, { "Mid gain 1", -1.5f }, { "Mid Q 1", 0.8f },
                                          { "Mid freq 2", 2500 }, { "Mid gain 2", 1.5f }, { "Mid Q 2", 0.6f }, { "High-pass freq", 9000 }, { "High-pass gain", 1.5f } } },
            { "Piano: bright",          { { "Low-pass freq", 150 }, { "Low-pass gain", -1 }, { "Mid freq 1", 400 }, { "Mid gain 1", -1.5f }, { "Mid Q 1", 0.8f },
                                          { "Mid freq 2", 4000 }, { "Mid gain 2", 1.5f }, { "Mid Q 2", 0.7f }, { "High-pass freq", 12000 }, { "High-pass gain", 2 } } },
            { "Organ: smooth",          { { "Low-pass freq", 100 }, { "Low-pass gain", -1 }, { "Mid freq 1", 500 }, { "Mid gain 1", 0 },
                                          { "Mid freq 2", 3000 }, { "Mid gain 2", -2 }, { "Mid Q 2", 0.7f }, { "High-pass freq", 8000 }, { "High-pass gain", -3 } } },
            { "Bass: tight",            { { "Low-pass freq", 60 }, { "Low-pass gain", 2 }, { "Mid freq 1", 250 }, { "Mid gain 1", -3 }, { "Mid Q 1", 1.0f },
                                          { "Mid freq 2", 800 }, { "Mid gain 2", 1.5f }, { "Mid Q 2", 0.8f }, { "High-pass freq", 5000 }, { "High-pass gain", -3 } } },
            { "Lead vocal: warm",       { { "Low-pass freq", 90 }, { "Low-pass gain", -4 }, { "Mid freq 1", 350 }, { "Mid gain 1", -1.5f }, { "Mid Q 1", 0.9f },
                                          { "Mid freq 2", 3000 }, { "Mid gain 2", 1.5f }, { "Mid Q 2", 0.7f }, { "High-pass freq", 11000 }, { "High-pass gain", 1 } } },
            { "Lead vocal: bright and airy", { { "Low-pass freq", 110 }, { "Low-pass gain", -5 }, { "Mid freq 1", 300 }, { "Mid gain 1", -2.5f }, { "Mid Q 1", 0.9f },
                                          { "Mid freq 2", 4000 }, { "Mid gain 2", 3 }, { "Mid Q 2", 0.7f }, { "High-pass freq", 11000 }, { "High-pass gain", 3.5f } } },
            { "Low voice: less boom",   { { "Low-pass freq", 75 }, { "Low-pass gain", -4 }, { "Mid freq 1", 220 }, { "Mid gain 1", -3 }, { "Mid Q 1", 1.0f },
                                          { "Mid freq 2", 3000 }, { "Mid gain 2", 2 }, { "Mid Q 2", 0.7f }, { "High-pass freq", 10000 }, { "High-pass gain", 1.5f } } },
            { "Speech: clear",          { { "Low-pass freq", 120 }, { "Low-pass gain", -6 }, { "Mid freq 1", 300 }, { "Mid gain 1", -2 }, { "Mid Q 1", 0.8f },
                                          { "Mid freq 2", 2500 }, { "Mid gain 2", 2.5f }, { "Mid Q 2", 0.7f }, { "High-pass freq", 9000 }, { "High-pass gain", 0 } } },
            { "Guitar: present",        { { "Low-pass freq", 120 }, { "Low-pass gain", -3 }, { "Mid freq 1", 350 }, { "Mid gain 1", -1.5f },
                                          { "Mid freq 2", 2500 }, { "Mid gain 2", 2 }, { "Mid Q 2", 0.7f }, { "High-pass freq", 9000 }, { "High-pass gain", 1 } } },
        };
        static const std::vector<Preset> comp {
            { "Lead vocal: gentle",     { { "threshold", 0.126f }, { "ratio", 1.0f / 3.0f }, { "attack", 10 }, { "release", 120 }, { "output gain", 3 } } },
            { "Lead vocal: strong",     { { "threshold", 0.063f }, { "ratio", 0.2f }, { "attack", 5 }, { "release", 100 }, { "output gain", 6 } } },
            { "Speech: steady",         { { "threshold", 0.1f }, { "ratio", 0.25f }, { "attack", 8 }, { "release", 150 }, { "output gain", 5 } } },
            { "Choir: glue",            { { "threshold", 0.18f }, { "ratio", 0.5f }, { "attack", 30 }, { "release", 200 }, { "output gain", 2 } } },
            { "Bass: steady",           { { "threshold", 0.13f }, { "ratio", 0.25f }, { "attack", 20 }, { "release", 150 }, { "output gain", 3 } } },
            { "Drums: punch",           { { "threshold", 0.2f }, { "ratio", 0.25f }, { "attack", 25 }, { "release", 80 }, { "output gain", 2 } } },
            { "Whole song: gentle",     { { "threshold", 0.35f }, { "ratio", 0.5f }, { "attack", 50 }, { "release", 250 }, { "output gain", 1.5f } } },
        };
        static const std::vector<Preset> deess {
            { "Lead vocal: high voice (women)", { { "split freq", 7500 }, { "sibilance level", -32 }, { "range", 8 } } },
            { "Lead vocal: low voice (men)",    { { "split freq", 5500 }, { "sibilance level", -32 }, { "range", 8 } } },
            { "Choir and backing vocals",       { { "split freq", 6500 }, { "sibilance level", -28 }, { "range", 6 } } },
            { "Lead vocal: any voice",          { { "split freq", 6500 }, { "sibilance level", -32 }, { "range", 8 } } },
            { "Lead vocal: bright (more control)", { { "split freq", 7000 }, { "sibilance level", -36 }, { "range", 10 } } },
            { "Strong (very harsh S)",          { { "split freq", 6000 }, { "sibilance level", -40 }, { "range", 12 } } },
        };
        static const std::vector<Preset> reverb {
            { "Small room",             { { "room size", 0.35f }, { "damping", 0.6f } } },
            { "Church",                 { { "room size", 0.72f }, { "damping", 0.45f } } },
            { "Big cathedral",          { { "room size", 0.9f },  { "damping", 0.3f } } },
        };
        static const std::vector<Preset> veq {
            { "Lead vocal: warm",              { { "low cut", 85 },  { "mud cut", 2.0f }, { "mud freq", 320 }, { "presence", 1.5f }, { "presence freq", 3000 }, { "air", 1.0f }, { "output", 0 } } },
            { "Lead vocal: clear",             { { "low cut", 100 }, { "mud cut", 2.5f }, { "mud freq", 300 }, { "presence", 3.0f }, { "presence freq", 3500 }, { "air", 2.5f }, { "output", 0 } } },
            { "Lead vocal: bright and airy",   { { "low cut", 110 }, { "mud cut", 3.0f }, { "mud freq", 300 }, { "presence", 3.5f }, { "presence freq", 4000 }, { "air", 4.5f }, { "output", -1 } } },
            { "Low voice (men): less boom",    { { "low cut", 75 },  { "mud cut", 3.5f }, { "mud freq", 230 }, { "presence", 2.5f }, { "presence freq", 3000 }, { "air", 2.0f }, { "output", 0 } } },
            { "High voice (women, children)",  { { "low cut", 120 }, { "mud cut", 2.0f }, { "mud freq", 350 }, { "presence", 2.0f }, { "presence freq", 3800 }, { "air", 2.5f }, { "output", 0 } } },
            { "Choir and backing: soft",       { { "low cut", 140 }, { "mud cut", 2.0f }, { "mud freq", 280 }, { "presence", 0.5f }, { "presence freq", 2800 }, { "air", 1.5f }, { "output", 0 } } },
            { "Spoken word: clear",            { { "low cut", 120 }, { "mud cut", 3.0f }, { "mud freq", 300 }, { "presence", 3.0f }, { "presence freq", 2500 }, { "air", 0.0f }, { "output", 0 } } },
            { "Laptop microphone: less boxy",  { { "low cut", 150 }, { "mud cut", 4.5f }, { "mud freq", 420 }, { "presence", 2.0f }, { "presence freq", 3000 }, { "air", 1.5f }, { "output", 1 } } },
            { "Flat (no change)",              { { "low cut", 30 },  { "mud cut", 0.0f }, { "presence", 0.0f }, { "air", 0.0f }, { "output", 0 } } },
        };
        static const std::vector<Preset> vcomp {
            { "Gentle (worship ballad)",            { { "peak control", 3 }, { "smoothing", 4 }, { "warmth", 2 }, { "output", 0 } } },
            { "Radio gospel (strong and up front)", { { "peak control", 6 }, { "smoothing", 7 }, { "warmth", 4 }, { "output", 0 } } },
            { "Powerful singer (big notes)",        { { "peak control", 7 }, { "smoothing", 5 }, { "warmth", 3 }, { "output", 0 } } },
            { "Soft singer (bring it up)",          { { "peak control", 2 }, { "smoothing", 7 }, { "warmth", 3 }, { "output", 1 } } },
            { "Choir glue",                         { { "peak control", 2 }, { "smoothing", 4 }, { "warmth", 2 }, { "output", 0 } } },
            { "Spoken word: steady",                { { "peak control", 5 }, { "smoothing", 6 }, { "warmth", 1 }, { "output", 0 } } },
            { "Clean (no warmth)",                  { { "peak control", 4 }, { "smoothing", 5 }, { "warmth", 0 }, { "output", 0 } } },
        };
        static const std::vector<Preset> rider {
            { "Lead vocal: gentle",                 { { "level", -20 }, { "range", 4 }, { "speed", 400 } } },
            { "Lead vocal: every word clear",       { { "level", -20 }, { "range", 8 }, { "speed", 250 } } },
            { "Choir and backing",                  { { "level", -22 }, { "range", 4 }, { "speed", 600 } } },
            { "Preaching and spoken word",          { { "level", -20 }, { "range", 10 }, { "speed", 200 } } },
        };
        static const std::vector<Preset> echo {
            { "Worship ballad: dotted 1/8, soft",   { { "echo time", 1 }, { "repeats", 25 }, { "tone", 4500 }, { "ducking", 60 }, { "width", 70 }, { "echo level", -16 } } },
            { "Praise: 1/8, short",                 { { "echo time", 2 }, { "repeats", 15 }, { "tone", 5000 }, { "ducking", 70 }, { "width", 60 }, { "echo level", -18 } } },
            { "Big ending: 1/4, long",              { { "echo time", 0 }, { "repeats", 45 }, { "tone", 4000 }, { "ducking", 50 }, { "width", 80 }, { "echo level", -12 } } },
            { "Slapback (1/16, one echo)",          { { "echo time", 5 }, { "repeats", 0 }, { "tone", 6000 }, { "ducking", 30 }, { "width", 20 }, { "echo level", -18 } } },
        };
        // 1.37: the mixing tools
        static const std::vector<Preset> classic {
            { "Vocal: smooth and even",           { { "style", 0 }, { "threshold db", -20 }, { "ratio", 3 },  { "attack", 10 }, { "release", 300 }, { "mix", 100 }, { "output", 0 } } },
            { "Bass: steady",                     { { "style", 0 }, { "threshold db", -18 }, { "ratio", 4 },  { "attack", 15 }, { "release", 250 }, { "mix", 100 }, { "output", 0 } } },
            { "Drums: punchy",                    { { "style", 1 }, { "threshold db", -16 }, { "ratio", 6 },  { "attack", 3 },  { "release", 120 }, { "mix", 100 }, { "output", 0 } } },
            { "Drums: parallel (big but natural)", { { "style", 1 }, { "threshold db", -30 }, { "ratio", 10 }, { "attack", 1 },  { "release", 100 }, { "mix", 40 },  { "output", 0 } } },
            { "Band or group: glue",              { { "style", 2 }, { "threshold db", -14 }, { "ratio", 2 },  { "attack", 30 }, { "release", 300 }, { "mix", 100 }, { "output", 0 } } },
            { "Piano or guitar: gentle",          { { "style", 0 }, { "threshold db", -16 }, { "ratio", 2.5f }, { "attack", 20 }, { "release", 200 }, { "mix", 100 }, { "output", 0 } } },
            { "Organ: keep it in its place",      { { "style", 2 }, { "threshold db", -18 }, { "ratio", 3 },  { "attack", 20 }, { "release", 250 }, { "mix", 100 }, { "output", 0 } } },
        };
        static const std::vector<Preset> tape {
            { "Subtle warmth",        { { "drive", 4 },  { "bump", 1 },   { "soft top", 18000 }, { "mix", 100 }, { "output", 0 } } },
            { "Warm keys",            { { "drive", 8 },  { "bump", 1.5f }, { "soft top", 14000 }, { "mix", 100 }, { "output", 0 } } },
            { "Drums: tape punch",    { { "drive", 10 }, { "bump", 2 },   { "soft top", 15000 }, { "mix", 100 }, { "output", 0 } } },
            { "Bass: round",          { { "drive", 9 },  { "bump", 2.5f }, { "soft top", 9000 },  { "mix", 100 }, { "output", 0 } } },
            { "Old record (lo-fi)",   { { "drive", 20 }, { "bump", 3 },   { "soft top", 7000 },  { "mix", 100 }, { "output", 0 } } },
        };
        static const std::vector<Preset> width {
            { "Wider keys and pads",  { { "width", 150 }, { "mono below", 150 } } },
            { "Wide choir",           { { "width", 160 }, { "mono below", 200 } } },
            { "A touch narrower",     { { "width", 80 },  { "mono below", 150 } } },
            { "Mono (check the mix)", { { "width", 0 },   { "mono below", 20 } } },
        };
        auto ce = [] (float lc, float lsf, float lsg, float b1f, float b1g, float b1q, float b2f, float b2g, float b2q, float hsf, float hsg, float hc)
        {
            return std::vector<std::pair<const char*, float>> {
                { "low cut", lc }, { "low shelf freq", lsf }, { "low shelf", lsg }, { "bell 1 freq", b1f }, { "bell 1", b1g }, { "bell 1 width", b1q },
                { "bell 2 freq", b2f }, { "bell 2", b2g }, { "bell 2 width", b2q }, { "high shelf freq", hsf }, { "high shelf", hsg }, { "high cut", hc }, { "output", 0 } };
        };
        static const std::vector<Preset> channelEq {
            { "Flat (no change)",                    ce (20,  100, 0,   400, 0,  1.0f,  2500, 0,   1.0f,  8000, 0,  20000) },
            { "Kick drum: thump and click",          ce (30,  60,  3,   350, -5, 1.2f,  4000, 3,   1.0f,  10000, 0, 20000) },
            { "Snare: body and crack",               ce (80,  100, 0,   200, 2.5f, 1.0f, 5000, 3,  0.8f,  10000, 1, 20000) },
            { "Bass guitar: clear",                  ce (35,  80,  2,   250, -3, 1.2f,  900,  2.5f, 1.2f, 8000, 0,  20000) },
            { "Piano: clear",                        ce (60,  100, 0,   300, -2, 1.0f,  3000, 2,   0.8f,  10000, 2, 20000) },
            { "Acoustic guitar: sparkle",            ce (90,  100, 0,   200, -3, 1.0f,  2500, 2,   1.0f,  10000, 3, 20000) },
            { "Organ: less mud",                     ce (60,  100, 0,   250, -3, 0.9f,  2000, 1.5f, 0.8f, 8000, 0,  20000) },
            { "Strings: silky",                      ce (80,  100, 0,   400, -2, 0.8f,  3500, -1.5f, 1.0f, 9000, 2, 20000) },
            { "Make room for the vocal (keys, guitars)", ce (20, 100, 0, 400, 0, 1.0f,  2500, -3,  0.7f,  8000, 0,  20000) },
            { "Telephone voice",                     ce (400, 100, 0,   400, 0,  1.0f,  1500, 4,   1.0f,  8000, 0,  3500) },
        };
        static const std::vector<Preset> punch {
            { "Drums: more attack",       { { "attack", 50 },  { "sustain", 0 },   { "output", 0 } } },
            { "Drums: tight (less ring)", { { "attack", 20 },  { "sustain", -50 }, { "output", 0 } } },
            { "Snare: crack",             { { "attack", 70 },  { "sustain", 10 },  { "output", 0 } } },
            { "Soften the hits",          { { "attack", -40 }, { "sustain", 0 },   { "output", 0 } } },
            { "Room drums: more ring",    { { "attack", 0 },   { "sustain", 50 },  { "output", 0 } } },
        };
        if (type == ClassicCompPlugin::xmlTypeName)    return classic;
        if (type == TapePlugin::xmlTypeName)           return tape;
        if (type == WidthPlugin::xmlTypeName)          return width;
        if (type == ChannelEqPlugin::xmlTypeName)      return channelEq;
        if (type == PunchPlugin::xmlTypeName)          return punch;
        if (type == VocalRiderPlugin::xmlTypeName)     return rider;
        if (type == VocalDelayPlugin::xmlTypeName)     return echo;
        if (type == VocalEqPlugin::xmlTypeName)        return veq;
        if (type == VocalCompPlugin::xmlTypeName)      return vcomp;
        if (type == te::EqualiserPlugin::xmlTypeName)  return eq;
        if (type == te::CompressorPlugin::xmlTypeName) return comp;
        if (type == te::ReverbPlugin::xmlTypeName)     return reverb;
        static const std::vector<Preset> rooms {
            { "Vocal plate (lead vocal)",       { { "room", 0 }, { "length", 1.0f }, { "pre-delay", 30 }, { "tone", 0.6f }, { "low cut freq", 200 } } },
            { "Studio room (tight, close)",     { { "room", 1 }, { "length", 1.0f }, { "pre-delay", 5 },  { "tone", 0.5f }, { "low cut freq", 120 } } },
            { "Chapel (small church)",          { { "room", 2 }, { "length", 1.0f }, { "pre-delay", 15 }, { "tone", 0.5f }, { "low cut freq", 150 } } },
            { "Church (warm, clear words)",     { { "room", 3 }, { "length", 0.8f }, { "pre-delay", 25 }, { "tone", 0.5f }, { "low cut freq", 150 } } },
            { "Concert hall (choir, strings)",  { { "room", 4 }, { "length", 1.0f }, { "pre-delay", 25 }, { "tone", 0.5f }, { "low cut freq", 120 } } },
            { "Cathedral (huge, slow songs)",   { { "room", 5 }, { "length", 1.0f }, { "pre-delay", 35 }, { "tone", 0.4f }, { "low cut freq", 180 } } },
        };
        if (type == RoomReverbPlugin::xmlTypeName)     return rooms;
        if (type == DeEsserPlugin::xmlTypeName)        return deess;
        return none;
    }

    class ParamRow final : public juce::Component, private juce::Timer
    {
    public:
        explicit ParamRow (te::AutomatableParameter& p) : param (&p)
        {
            name.setText (p.getParameterName(), juce::dontSendNotification);
            name.setFont (juce::FontOptions (13.0f));
            name.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.8f));
            addAndMakeVisible (name);

            const auto range = p.getValueRange();
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider.setRange (range.getStart(), range.getEnd(), 0.0);
            const auto id = p.paramID.toLowerCase();
            if (id.contains ("freq") || id == "frequency" || id == "low cut" || id == "tone"
                || id == "high cut" || id == "soft top" || id == "mono below")
            {
                // Hearing is logarithmic: the middle of the slider is the middle in octaves
                const auto mid = std::sqrt (juce::jmax (1.0f, range.getStart()) * range.getEnd());
                if (mid > range.getStart() && mid < range.getEnd())
                    slider.setSkewFactorFromMidPoint (mid);
            }
            else if (id.endsWith (" q") || id.contains (" q "))
                slider.setSkewFactorFromMidPoint (1.0);
            else if (id == "threshold")
                slider.setSkewFactorFromMidPoint (0.25);
            if (id == "room" || id == "echo time" || id == "style")
                slider.setRange (range.getStart(), range.getEnd(), 1.0);      // one room or the next, nothing between
            slider.setValue (p.getCurrentValue(), juce::dontSendNotification);
            slider.setDoubleClickReturnValue (true, p.getDefaultValue().value_or (range.getStart()));
            slider.onDragStart = [this] { param->getEdit().getUndoManager().beginNewTransaction(); };
            slider.onValueChange = [this] { param->setParameter ((float) slider.getValue(), juce::sendNotification); };
            addAndMakeVisible (slider);

            value.setFont (juce::FontOptions (12.5f));
            value.setJustificationType (juce::Justification::centredRight);
            value.setColour (juce::Label::textColourId, juce::Colour (0xffd4a843));
            addAndMakeVisible (value);
            timerCallback();
            startTimerHz (10);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            name.setBounds (r.removeFromLeft (130));
            value.setBounds (r.removeFromRight (90));
            slider.setBounds (r.reduced (4, 0));
        }

    private:
        void timerCallback() override
        {
            if (! slider.isMouseButtonDown())
                slider.setValue (param->getCurrentValue(), juce::dontSendNotification);
            value.setText (param->getCurrentValueAsString(), juce::dontSendNotification);
        }

        te::AutomatableParameter::Ptr param;
        juce::Label name, value;
        juce::Slider slider;
    };

    // De-esser: how much the "s" is being turned down right now
    class ReductionMeter final : public juce::Component, private juce::Timer
    {
    public:
        explicit ReductionMeter (DeEsserPlugin& p) : plugin (&p), keep (&p)  { startTimerHz (20); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Turning the S down", r.removeFromLeft (130), juce::Justification::centredLeft);
            auto bar = r.removeFromLeft (r.getWidth() - 90).reduced (4, 7);
            g.setColour (juce::Colour (0xff2a2e36));
            g.fillRoundedRectangle (bar, 3.0f);
            const auto maxDb = plugin != nullptr ? juce::jmax (1.0f, plugin->rangeDb.getCurrentValue()) : 10.0f;
            g.setColour (juce::Colour (0xffe07a4f));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, shown / maxDb)), 3.0f);
            g.setColour (juce::Colour (0xffd4a843));
            g.drawText (juce::String (shown, 1) + " dB", r, juce::Justification::centredRight);
        }

    private:
        void timerCallback() override
        {
            if (plugin == nullptr) return;
            const auto now = plugin->getReductionDb();
            shown = now > shown ? now : shown * 0.85f;
            repaint();
        }

        DeEsserPlugin* plugin = nullptr;
        te::Plugin::Ptr keep;                // the plugin stays alive while its panel is open
        float shown = 0.0f;
    };

    // Vocal compressor: how much each stage is turning the voice down right now
    class CompMeter final : public juce::Component, private juce::Timer
    {
    public:
        explicit CompMeter (VocalCompPlugin& p) : plugin (&p), keep (&p)  { startTimerHz (20); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            auto drawBar = [&g] (juce::Rectangle<float> row, const char* label, float db, juce::Colour c)
            {
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.setFont (juce::FontOptions (13.0f));
                g.drawText (label, row.removeFromLeft (130), juce::Justification::centredLeft);
                auto bar = row.removeFromLeft (row.getWidth() - 90).reduced (4, 6);
                g.setColour (juce::Colour (0xff2a2e36));
                g.fillRoundedRectangle (bar, 3.0f);
                g.setColour (c);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, db / 12.0f)), 3.0f);
                g.setColour (juce::Colour (0xffd4a843));
                g.drawText (juce::String (db, 1) + " dB", row, juce::Justification::centredRight);
            };
            drawBar (r.removeFromTop (r.getHeight() * 0.5f), "Catching peaks", shownPeak, juce::Colour (0xffe07a4f));
            drawBar (r, "Smoothing", shownSmooth, juce::Colour (0xff4caf7d));
        }

    private:
        void timerCallback() override
        {
            if (plugin == nullptr) return;
            const auto p = plugin->getPeakReductionDb(), s = plugin->getSmoothReductionDb();
            shownPeak = p > shownPeak ? p : shownPeak * 0.85f;
            shownSmooth = s > shownSmooth ? s : shownSmooth * 0.9f;
            repaint();
        }

        VocalCompPlugin* plugin = nullptr;
        te::Plugin::Ptr keep;
        float shownPeak = 0.0f, shownSmooth = 0.0f;
    };

    // A plain bar for any "how much right now" reading (dB)
    class ValueMeter final : public juce::Component, private juce::Timer
    {
    public:
        ValueMeter (juce::String l, std::function<float()> r, float range, te::Plugin* p) : label (std::move (l)), read (std::move (r)), full (range), keep (p)
        { startTimerHz (20); }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (label, r.removeFromLeft (130), juce::Justification::centredLeft);
            auto bar = r.removeFromLeft (r.getWidth() - 90).reduced (4, 7);
            g.setColour (juce::Colour (0xff2a2e36));
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (juce::Colour (0xffe07a4f));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, shown / full)), 3.0f);
            g.setColour (juce::Colour (0xffd4a843));
            g.drawText (juce::String (shown, 1) + " dB", r, juce::Justification::centredRight);
        }
    private:
        void timerCallback() override { const auto v = read(); shown = v > shown ? v : shown * 0.88f; repaint(); }
        juce::String label;
        std::function<float()> read;
        float full, shown = 0.0f;
        te::Plugin::Ptr keep;
    };

    // Vocal level rider: how far it is turning the voice up or down right now
    class RiderMeter final : public juce::Component, private juce::Timer
    {
    public:
        explicit RiderMeter (VocalRiderPlugin& p) : plugin (&p), keep (&p)  { startTimerHz (20); }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Riding the level", r.removeFromLeft (130), juce::Justification::centredLeft);
            auto bar = r.removeFromLeft (r.getWidth() - 90).reduced (4, 7);
            g.setColour (juce::Colour (0xff2a2e36));
            g.fillRoundedRectangle (bar, 3.0f);
            const auto range = plugin != nullptr ? juce::jmax (1.0f, plugin->rangeDb.getCurrentValue()) : 6.0f;
            const auto frac = juce::jlimit (-1.0f, 1.0f, shown / range);
            const auto mid = bar.getCentreX();
            g.setColour (frac >= 0.0f ? juce::Colour (0xff4caf7d) : juce::Colour (0xffe07a4f));
            g.fillRect (frac >= 0.0f ? juce::Rectangle<float> (mid, bar.getY(), bar.getWidth() * 0.5f * frac, bar.getHeight())
                                     : juce::Rectangle<float> (mid + bar.getWidth() * 0.5f * frac, bar.getY(), -bar.getWidth() * 0.5f * frac, bar.getHeight()));
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.drawVerticalLine ((int) mid, bar.getY(), bar.getBottom());
            g.setColour (juce::Colour (0xffd4a843));
            g.drawText ((shown > 0.05f ? "+" : "") + juce::String (shown, 1) + " dB", r, juce::Justification::centredRight);
        }
    private:
        void timerCallback() override   { if (plugin != nullptr) { shown = plugin->getRidingDb(); repaint(); } }
        VocalRiderPlugin* plugin = nullptr;
        te::Plugin::Ptr keep;
        float shown = 0.0f;
    };

    // Vocal EQ: the curve of the current settings, 20 Hz to 20 kHz
    class EqCurve final : public juce::Component, private juce::Timer
    {
    public:
        explicit EqCurve (VocalEqPlugin& p) : response ([&p] (double f) { return p.responseDb (f); }), keep (&p)  { startTimerHz (10); }
        explicit EqCurve (ChannelEqPlugin& p) : response ([&p] (double f) { return p.responseDb (f); }), keep (&p)  { startTimerHz (10); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (juce::Colour (0xff22262d));
            g.fillRoundedRectangle (r, 4.0f);
            auto xFor = [&r] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
            auto yFor = [&r] (float db) { return r.getCentreY() - r.getHeight() * 0.5f * juce::jlimit (-1.0f, 1.0f, db / 15.0f); };
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            for (double f : { 100.0, 1000.0, 10000.0 })
                g.drawVerticalLine ((int) xFor (f), r.getY(), r.getBottom());
            g.drawHorizontalLine ((int) yFor (0.0f), r.getX(), r.getRight());
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.setFont (juce::FontOptions (11.0f));
            g.drawText ("100 Hz", juce::Rectangle<float> (xFor (100.0) + 3, r.getBottom() - 15, 50, 14), juce::Justification::left);
            g.drawText ("1 kHz", juce::Rectangle<float> (xFor (1000.0) + 3, r.getBottom() - 15, 50, 14), juce::Justification::left);
            g.drawText ("10 kHz", juce::Rectangle<float> (xFor (10000.0) + 3, r.getBottom() - 15, 50, 14), juce::Justification::left);
            juce::Path p;
            for (int i = 0; i <= 120; ++i)
            {
                const auto f = 20.0 * std::pow (1000.0, i / 120.0);
                const auto pt = juce::Point<float> (xFor (f), yFor (response (f)));
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            g.setColour (juce::Colour (0xffd4a843));
            g.strokePath (p, juce::PathStrokeType (2.0f));
        }

    private:
        void timerCallback() override   { repaint(); }
        std::function<float (double)> response;
        te::Plugin::Ptr keep;
    };

    class GenericEditor final : public te::Plugin::EditorComponent
    {
    public:
        explicit GenericEditor (te::Plugin& p) : plugin (p)
        {
            title.setText (p.getName(), juce::dontSendNotification);
            title.setFont (juce::FontOptions (17.0f, juce::Font::bold));
            title.setColour (juce::Label::textColourId, juce::Colours::white);
            addAndMakeVisible (title);

            onOff.setButtonText ("On");
            onOff.setClickingTogglesState (true);
            onOff.setToggleState (p.isEnabled(), juce::dontSendNotification);
            onOff.onClick = [this] { plugin.setEnabled (onOff.getToggleState()); onOff.setButtonText (onOff.getToggleState() ? "On" : "Off"); };
            onOff.setButtonText (p.isEnabled() ? "On" : "Off");
            addAndMakeVisible (onOff);

            const auto& presets = presetsFor (p.getPluginType());
            if (! presets.empty())
            {
                for (size_t i = 0; i < presets.size(); ++i)
                    presetBox.addItem (presets[i].name, (int) i + 1);
                presetBox.setTextWhenNothingSelected ("Starting point...");
                presetBox.onChange = [this, &presets]
                {
                    const auto i = presetBox.getSelectedItemIndex();
                    if (i < 0) return;
                    plugin.edit.getUndoManager().beginNewTransaction();
                    for (auto& [id, value] : presets[(size_t) i].values)
                        if (auto param = plugin.getAutomatableParameterByID (id))
                            param->setParameter (value, juce::sendNotification);
                };
                addAndMakeVisible (presetBox);
            }

            for (auto* param : p.getAutomatableParameters())
                rows.add (new ParamRow (*param));
            for (auto* r : rows)
                addAndMakeVisible (r);

            // Delay: the echo time, also in step with the song's tempo
            if (auto* d = dynamic_cast<te::DelayPlugin*> (&p))
            {
                delayTime.setSliderStyle (juce::Slider::LinearHorizontal);
                delayTime.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 20);
                delayTime.setRange (10.0, 2000.0, 1.0);
                delayTime.setTextValueSuffix (" ms");
                delayTime.setValue (d->lengthMs.get(), juce::dontSendNotification);
                delayTime.onValueChange = [this, d] { d->lengthMs = (int) delayTime.getValue(); };
                addAndMakeVisible (delayTime);

                tempoNotes.addItemList ({ "1/4 note", "Dotted 1/8", "1/8 note", "1/2 note", "Triplet 1/4" }, 1);
                tempoNotes.setTextWhenNothingSelected ("In time with the song...");
                tempoNotes.onChange = [this, d]
                {
                    const double beats[] = { 1.0, 0.75, 0.5, 2.0, 2.0 / 3.0 };
                    const auto i = tempoNotes.getSelectedItemIndex();
                    if (i < 0) return;
                    const auto bpm = plugin.edit.tempoSequence.getTempos()[0]->getBpm();
                    d->lengthMs = juce::roundToInt (60000.0 / bpm * beats[i]);
                    delayTime.setValue (d->lengthMs.get(), juce::dontSendNotification);
                };
                addAndMakeVisible (tempoNotes);
            }

            if (auto* de = dynamic_cast<DeEsserPlugin*> (&p))
            {
                meter = std::make_unique<ReductionMeter> (*de);
                addAndMakeVisible (*meter);
            }
            if (auto* vc = dynamic_cast<VocalCompPlugin*> (&p))
            {
                compMeter = std::make_unique<CompMeter> (*vc);
                addAndMakeVisible (*compMeter);
            }
            if (auto* vr = dynamic_cast<VocalRiderPlugin*> (&p))
            {
                riderMeter = std::make_unique<RiderMeter> (*vr);
                addAndMakeVisible (*riderMeter);
            }
            if (auto* ceq = dynamic_cast<ChannelEqPlugin*> (&p))
            {
                eqCurve = std::make_unique<EqCurve> (*ceq);
                addAndMakeVisible (*eqCurve);
            }
            if (auto* cc = dynamic_cast<ClassicCompPlugin*> (&p))
            {
                classicMeter = std::make_unique<ValueMeter> ("Turning down", [cc] { return cc->getReductionDb(); }, 12.0f, &p);
                addAndMakeVisible (*classicMeter);
            }
            if (auto* veq = dynamic_cast<VocalEqPlugin*> (&p))
            {
                eqCurve = std::make_unique<EqCurve> (*veq);
                addAndMakeVisible (*eqCurve);
            }

            // Room reverb: a recording of a real room instead of the built-in one
            if (auto* rr = dynamic_cast<RoomReverbPlugin*> (&p))
            {
                roomPlugin = rr;
                loadRoom.setButtonText ("Load a room recording...");
                loadRoom.setTooltip ("A WAV impulse response: the recorded answer of a real church, hall or studio to one click");
                loadRoom.onClick = [this]
                {
                    chooser = std::make_unique<juce::FileChooser> ("Choose a room recording (WAV impulse response)", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
                    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
                    {
                        const auto f = fc.getResult();
                        if (f == juce::File() || roomPlugin == nullptr) return;
                        const auto problem = roomPlugin->loadRoomFile (f);
                        roomStatus.setText (problem.isNotEmpty() ? problem : "Room: " + f.getFileNameWithoutExtension(), juce::dontSendNotification);
                    });
                };
                builtInRoom.setButtonText ("Built-in room");
                builtInRoom.onClick = [this]
                {
                    if (roomPlugin == nullptr) return;
                    roomPlugin->useBuiltInRoom();
                    roomStatus.setText ("Room: the built-in one chosen above", juce::dontSendNotification);
                };
                const juce::String file = rr->roomFile.get();
                roomStatus.setText (file.isNotEmpty() ? "Room: " + juce::File (file).getFileNameWithoutExtension() + " (a recording)"
                                                      : juce::String ("Room: the built-in one chosen above"), juce::dontSendNotification);
                roomStatus.setFont (juce::FontOptions (12.5f));
                roomStatus.setColour (juce::Label::textColourId, juce::Colour (0xffd4a843));
                for (auto* c : std::initializer_list<juce::Component*> { &loadRoom, &builtInRoom, &roomStatus }) addAndMakeVisible (c);
            }

            const auto extra = (dynamic_cast<te::DelayPlugin*> (&p) != nullptr ? 70 : 0) + (meter != nullptr ? 36 : 0) + (roomPlugin != nullptr ? 66 : 0)
                              + (compMeter != nullptr ? 64 : 0) + (eqCurve != nullptr ? 130 : 0) + (riderMeter != nullptr ? 36 : 0)
                              + (classicMeter != nullptr ? 36 : 0);
            setSize (520, 70 + rows.size() * 30 + extra);
        }

        bool allowWindowResizing() override                          { return false; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

        void paint (juce::Graphics& g) override   { g.fillAll (juce::Colour (0xff1b1e24)); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 12);
            auto top = r.removeFromTop (30);
            onOff.setBounds (top.removeFromRight (60));
            if (presetBox.isVisible())
            {
                top.removeFromRight (8);
                presetBox.setBounds (top.removeFromRight (200));
            }
            title.setBounds (top);
            r.removeFromTop (12);
            if (eqCurve != nullptr)
            {
                eqCurve->setBounds (r.removeFromTop (120));
                r.removeFromTop (10);
            }
            if (delayTime.isVisible())
            {
                auto row = r.removeFromTop (28);
                delayTime.setBounds (row);
                r.removeFromTop (6);
                tempoNotes.setBounds (r.removeFromTop (28).removeFromLeft (220));
                r.removeFromTop (10);
            }
            for (auto* row : rows)
                row->setBounds (r.removeFromTop (30).reduced (0, 3));
            if (meter != nullptr)
            {
                r.removeFromTop (6);
                meter->setBounds (r.removeFromTop (28));
            }
            if (compMeter != nullptr)
            {
                r.removeFromTop (6);
                compMeter->setBounds (r.removeFromTop (56));
            }
            if (riderMeter != nullptr)
            {
                r.removeFromTop (6);
                riderMeter->setBounds (r.removeFromTop (28));
            }
            if (classicMeter != nullptr)
            {
                r.removeFromTop (6);
                classicMeter->setBounds (r.removeFromTop (28));
            }
            if (roomPlugin != nullptr)
            {
                r.removeFromTop (8);
                auto row = r.removeFromTop (28);
                loadRoom.setBounds (row.removeFromLeft (200));
                row.removeFromLeft (8);
                builtInRoom.setBounds (row.removeFromLeft (130));
                r.removeFromTop (4);
                roomStatus.setBounds (r.removeFromTop (24));
            }
        }

    private:
        te::Plugin& plugin;
        juce::Label title;
        juce::TextButton onOff;
        juce::OwnedArray<ParamRow> rows;
        juce::Slider delayTime;
        juce::ComboBox tempoNotes, presetBox;
        std::unique_ptr<ReductionMeter> meter;
        std::unique_ptr<CompMeter> compMeter;
        std::unique_ptr<RiderMeter> riderMeter;
        std::unique_ptr<ValueMeter> classicMeter;
        std::unique_ptr<EqCurve> eqCurve;
        RoomReverbPlugin* roomPlugin = nullptr;
        juce::TextButton loadRoom, builtInRoom;
        juce::Label roomStatus;
        std::unique_ptr<juce::FileChooser> chooser;
    };
}

std::unique_ptr<te::Plugin::EditorComponent> createGenericEditor (te::Plugin& p)
{
    return std::make_unique<GenericEditor> (p);
}

//==============================================================================
//  Presets by name, and vocal chains (Step 12)
//==============================================================================
juce::StringArray presetNames (const juce::String& type)
{
    juce::StringArray names;
    for (auto& p : presetsFor (type))
        names.add (p.name);
    return names;
}

bool applyPreset (te::Plugin& plugin, const juce::String& name)
{
    for (auto& p : presetsFor (plugin.getPluginType()))
        if (name == p.name)
        {
            for (auto& [id, value] : p.values)
                if (auto param = plugin.getAutomatableParameterByID (id))
                    param->setParameter (value, juce::sendNotification);
            return true;
        }
    return false;
}

const std::vector<VocalChain>& vocalChains()
{
    // 1.32: built from the vocal EQ and the two-stage vocal compressor (new chains go at the end)
    static const std::vector<VocalChain> list {
        { "Lead vocal: warm worship",       "smooth and close, a church room behind it",
          "Lead vocal: warm",              "Gentle (worship ballad)",            "Lead vocal: any voice", "Lead vocal: gentle",              -12.0f, -24.0f },
        { "Lead vocal: bright and modern",  "clear and up front, like a radio gospel single",
          "Lead vocal: bright and airy",   "Radio gospel (strong and up front)", "Lead vocal: bright (more control)", "Lead vocal: every word clear",  -16.0f, -20.0f },
        { "Lead vocal: low voice (men)",    "less boom, more words",
          "Low voice (men): less boom",    "Gentle (worship ballad)",            "Lead vocal: low voice (men)", "Lead vocal: gentle",        -13.0f, -26.0f },
        { "Lead vocal: high voice (women, children)", "clear top without harsh S",
          "High voice (women, children)",  "Gentle (worship ballad)",            "Lead vocal: high voice (women)", "Lead vocal: gentle",     -12.0f, -24.0f },
        { "Choir and backing vocals",       "soft, blended, further back in the room",
          "Choir and backing: soft",       "Choir glue",                         "Choir and backing vocals", "Choir and backing",           -8.0f,  sendOffDb },
        { "Preaching and spoken word",      "every word clear, almost dry",
          "Spoken word: clear",            "Spoken word: steady",                "Lead vocal: any voice", "Preaching and spoken word",              -26.0f, sendOffDb },
        { "Lead vocal: powerful singer",    "big notes held in, soft lines still heard",
          "Lead vocal: clear",             "Powerful singer (big notes)",        "Lead vocal: any voice", "Lead vocal: every word clear",              -14.0f, -22.0f },
        { "Recorded on a laptop microphone", "less boxy and thin, words brought forward",
          "Laptop microphone: less boxy",  "Soft singer (bring it up)",          "Lead vocal: any voice", "Lead vocal: every word clear",              -14.0f, -26.0f },
    };
    return list;
}

namespace
{
    const juce::Identifier chainId ("gpsVocalChain");

    int insertIndexForEffects (te::AudioTrack& track)
    {
        // At the end of the effects: before the volume, sends and meter
        const auto plugins = track.pluginList.getPlugins();
        for (int i = 0; i < plugins.size(); ++i)
            if (dynamic_cast<te::VolumeAndPanPlugin*> (plugins[i].get()) != nullptr
                 || dynamic_cast<te::LevelMeterPlugin*> (plugins[i].get()) != nullptr
                 || dynamic_cast<te::AuxSendPlugin*> (plugins[i].get()) != nullptr)
                return i;
        return plugins.size();
    }
}

void removeVocalChain (te::AudioTrack& track)
{
    for (auto* p : track.pluginList.getPlugins())
        if (p->state.hasProperty (chainId))
            p->deleteFromParent();
}

juce::String currentVocalChain (te::AudioTrack& track)
{
    for (auto* p : track.pluginList.getPlugins())
        if (p->state.hasProperty (chainId))
            return p->state[chainId].toString();
    return {};
}

bool applyVocalChain (te::AudioTrack& track, int index)
{
    if (! juce::isPositiveAndBelow (index, (int) vocalChains().size()))
        return false;
    const auto& chain = vocalChains()[(size_t) index];
    removeVocalChain (track);

    // 1.32: EQ (cut the mud first), de-esser (so the compressor does not react to the S),
    // then the compressor last: its soft safety ceiling keeps the chain from clipping
    const std::pair<const char*, const char*> steps[] = {
        { VocalEqPlugin::xmlTypeName,        chain.eq },
        { DeEsserPlugin::xmlTypeName,        chain.deEsser },
        { VocalRiderPlugin::xmlTypeName,     chain.rider },          // 1.35: every word at one level first
        { VocalCompPlugin::xmlTypeName,      chain.compressor },
    };
    for (auto& [type, preset] : steps)
    {
        auto p = createBuiltIn (track.edit, type);
        if (p == nullptr)
            return false;
        track.pluginList.insertPlugin (p, insertIndexForEffects (track), nullptr);
        applyPreset (*p, preset);
        p->state.setProperty (chainId, chain.name, nullptr);
    }

    setSendDb (track, reverbBus, chain.reverbDb);
    setSendDb (track, delayBus, chain.delayDb);
    return true;
}

//==============================================================================
//  Group buses and sidechain ducking (plan Step 14)
//==============================================================================
namespace
{
    const juce::Identifier groupBusFlag ("gpsGroupBus"), duckerId ("gpsDucker");
}

const std::vector<BusKind>& busKinds()
{
    static const std::vector<BusKind> list {
        { "Choir bus",  0xffb07ed8, "Choir: warm and soft", "Choir: glue",        "all the choir voices: one blend, one fader" },
        { "Vocal bus",  0xff4caf7d, "Flat (no change)",     "Lead vocal: gentle", "lead and harmony vocals together" },
        { "Band bus",   0xff5b8def, "Flat (no change)",     "Whole song: gentle", "keys, bass, guitar: glued together" },
        { "Drum bus",   0xffe07a4f, "Flat (no change)",     "Drums: punch",       "all drum and percussion tracks" },
        { "Bus",        0xff9097a3, "",                     "",                   "an empty bus" },
    };
    return list;
}

bool isGroupBus (const te::AudioTrack& t)        { return (bool) t.state.getProperty (groupBusFlag, false); }

juce::Array<te::AudioTrack*> getGroupBuses (te::Edit& edit)
{
    juce::Array<te::AudioTrack*> result;
    for (auto* t : te::getAudioTracks (edit))
        if (isGroupBus (*t))
            result.add (t);
    return result;
}

te::AudioTrack* createGroupBus (te::Edit& edit, int kindIndex)
{
    const auto& kind = busKinds()[(size_t) juce::jlimit (0, (int) busKinds().size() - 1, kindIndex)];

    // After the song tracks and the other buses, before the shared reverb and delay
    te::Track* after = nullptr;
    for (auto* t : te::getAudioTracks (edit))
        if (! isReturnTrack (*t))
            after = t;
    const auto insertPoint = after != nullptr ? te::TrackInsertPoint (*after, false) : te::TrackInsertPoint::getEndOfTracks (edit);
    auto bus = edit.insertNewAudioTrack (insertPoint, nullptr, true);
    if (bus == nullptr)
        return nullptr;

    // A unique name: "Choir bus", "Choir bus 2"
    juce::String name = kind.name;
    for (int n = 2; ; ++n)
    {
        bool taken = false;
        for (auto* t : getGroupBuses (edit))
            taken = taken || t->getName() == name;
        if (! taken) break;
        name = juce::String (kind.name) + " " + juce::String (n);
    }

    bus->state.setProperty (groupBusFlag, true, &edit.getUndoManager());
    bus->setName (name);
    bus->setColour (juce::Colour (kind.colour));

    if (juce::String (kind.eq).isNotEmpty() && juce::String (kind.eq) != "Flat (no change)")
        if (auto p = createBuiltIn (edit, te::EqualiserPlugin::xmlTypeName))
        {
            bus->pluginList.insertPlugin (p, 0, nullptr);
            applyPreset (*p, kind.eq);
        }
    if (juce::String (kind.compressor).isNotEmpty())
        if (auto p = createBuiltIn (edit, te::CompressorPlugin::xmlTypeName))
        {
            int index = 0;
            const auto plugins = bus->pluginList.getPlugins();
            for (int i = 0; i < plugins.size(); ++i)
                if (dynamic_cast<te::EqualiserPlugin*> (plugins[i].get()) != nullptr) index = i + 1;
            bus->pluginList.insertPlugin (p, index, nullptr);
            applyPreset (*p, kind.compressor);
        }
    return bus.get();
}

te::AudioTrack* getBusOf (te::AudioTrack& track)
{
    auto* dest = track.getOutput().getDestinationTrack();
    return dest != nullptr && isGroupBus (*dest) ? dest : nullptr;
}

juce::Array<te::AudioTrack*> getBusMembers (te::AudioTrack& bus)
{
    juce::Array<te::AudioTrack*> result;
    for (auto* t : te::getAudioTracks (bus.edit))
        if (t != &bus && t->getOutput().outputsToDestTrack (bus))
            result.add (t);
    return result;
}

void routeToBus (te::AudioTrack& track, te::AudioTrack* bus)
{
    if (bus == &track || isGroupBus (track) || isReturnTrack (track))
        return;                                        // buses and returns always go to the master
    if (bus != nullptr && isGroupBus (*bus))
        track.getOutput().setOutputToTrack (bus);
    else
        track.getOutput().setOutputToDefaultDevice (false);
}

void deleteGroupBus (te::AudioTrack& bus)
{
    for (auto* t : getBusMembers (bus))
        t->getOutput().setOutputToDefaultDevice (false);
    // Tracks that ducked under this bus stop ducking
    for (auto* t : te::getAudioTracks (bus.edit))
        if (getDuckingSource (*t) == &bus)
            setDucking (*t, nullptr, 0);
    bus.edit.deleteTrack (&bus);
}

const std::vector<DuckKind>& duckKinds()
{
    static const std::vector<DuckKind> list {
        { "Gentle",                             "a little room, hardly noticed",          0.25f, 0.5f,  15.0f, 250.0f },
        { "Kick pushes the bass (tight)",       "bass and kick stop fighting",            0.1f,  0.2f,  3.0f,  90.0f },
        { "Music dips under the voice (smooth)", "for preaching, announcements, a spoken part", 0.08f, 0.2f, 20.0f, 450.0f },
        { "Strong pump (dance praise)",         "the pumping effect, very audible",       0.08f, 0.1f,  2.0f,  160.0f },
    };
    return list;
}

te::Plugin* findDucker (te::AudioTrack& track)
{
    for (auto* p : track.pluginList.getPlugins())
        if (p->state.hasProperty (duckerId))
            return p;
    return nullptr;
}

te::AudioTrack* getDuckingSource (te::AudioTrack& track)
{
    if (auto* p = findDucker (track))
        for (auto* t : te::getAudioTracks (track.edit))
            if (t->itemID == p->getSidechainSourceID())
                return t;
    return nullptr;
}

int getDuckingKind (te::AudioTrack& track)
{
    if (auto* p = findDucker (track))
        return p->state.getProperty (duckerId, 0);
    return -1;
}

void setDucking (te::AudioTrack& track, te::AudioTrack* source, int kindIndex)
{
    if (source == nullptr || source == &track)
    {
        if (auto* p = findDucker (track))
            p->deleteFromParent();
        return;
    }

    auto* comp = dynamic_cast<te::CompressorPlugin*> (findDucker (track));
    if (comp == nullptr)
    {
        auto p = createBuiltIn (track.edit, te::CompressorPlugin::xmlTypeName);
        comp = dynamic_cast<te::CompressorPlugin*> (p.get());
        if (comp == nullptr)
            return;
        // Last of the effects, so it ducks the finished sound
        int index = track.pluginList.getPlugins().size();
        const auto plugins = track.pluginList.getPlugins();
        for (int i = 0; i < plugins.size(); ++i)
            if (dynamic_cast<te::VolumeAndPanPlugin*> (plugins[i].get()) != nullptr
                 || dynamic_cast<te::LevelMeterPlugin*> (plugins[i].get()) != nullptr
                 || dynamic_cast<te::AuxSendPlugin*> (plugins[i].get()) != nullptr)
            {
                index = i;
                break;
            }
        track.pluginList.insertPlugin (p, index, nullptr);
    }

    const auto& kind = duckKinds()[(size_t) juce::jlimit (0, (int) duckKinds().size() - 1, kindIndex)];
    comp->state.setProperty (duckerId, kindIndex, &track.edit.getUndoManager());
    comp->useSidechainTrigger = true;
    comp->setSidechainSourceID (source->itemID);
    if (comp->getNumWires() == 0)
        comp->guessSidechainRouting();
    comp->thresholdGain.setParameter (kind.thresholdGain, juce::sendNotification);
    comp->ratio.setParameter (kind.ratio, juce::sendNotification);
    comp->attackMs.setParameter (kind.attackMs, juce::sendNotification);
    comp->releaseMs.setParameter (kind.releaseMs, juce::sendNotification);
    comp->outputDb.setParameter (0.0f, juce::sendNotification);
}

} // namespace Mixing
