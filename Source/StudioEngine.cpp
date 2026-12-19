#include "AudioEdit.h"
#include "StudioEngine.h"
#include "StudioKeysPlugin.h"
#include "SamplerPlugin.h"
#include "OrganPlugin.h"
#include "RhodesPlugin.h"
#include "PadPlugin.h"
#include "SynthPlugin.h"
#include "BassPlugin.h"
#include "RoomReverbPlugin.h"
#include "SfzFiles.h"
#include "Backup.h"
#include "GuitarPlugin.h"
#include "Percussion.h"
#include "ClickSounds.h"
#include "Mixing.h"
#include "Automation.h"
#include "MasterPlugin.h"
#include "VocalTunePlugin.h"
#include "DeEsserPlugin.h"
#include "VocalEqPlugin.h"
#include "VocalCompPlugin.h"
#include "VocalDelayPlugin.h"
#include "VocalRiderPlugin.h"
#include "MixTools.h"
#include "PitchEditor.h"
#include "FlexEditor.h"
#include "AnalyserPlugin.h"
#include "Harmony.h"
#include "TempoFollow.h"
#include "TempoMap.h"
#include "CrashReport.h"
#include "SongFiles.h"
#include "SongSafety.h"
#include "BackgroundWork.h"
#include <map>

const char* StudioKeysPlugin::xmlTypeName = "GospelStudioKeys";

// Declared in the engine's ClickNode header, which is not part of its public include.
namespace tracktion::inline engine::Click
{
    void setClickWaveFile (Engine&, bool big, const juce::String& filename);
}

namespace
{
    const juce::String onScreenDeviceName ("On-screen Keyboard");

    std::unique_ptr<juce::PropertiesFile> openAppSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName     = "GospelProductionStudio";
        o.filenameSuffix      = ".settings";
        o.folderName          = "GospelProductionStudio";
        o.osxLibrarySubFolder = "Application Support";
        return std::make_unique<juce::PropertiesFile> (o);
    }

    bool isOursToUse (const te::InputDevice& d, const te::MidiInputDevice* onScreen)
    {
        return d.getDeviceType() == te::InputDevice::physicalMidiDevice || &d == onScreen;
    }
}

//==============================================================================
//  Extra audio alongside the engine: test tone, voice memo record and play.
//==============================================================================
struct StudioEngine::AuxCallback final : public juce::AudioIODeviceCallback
{
    explicit AuxCallback (StudioEngine& o) : owner (o) {}

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        sampleRate = device->getCurrentSampleRate();
        const auto block = device->getCurrentBufferSizeSamples();
        owner.memo.prepare (sampleRate, block);
        scratch.setSize (2, juce::jmax (block, 4096));
    }

    void audioDeviceStopped() override
    {
        owner.memo.release();
    }

    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs,
                                           float* const* outputs, int numOutputs, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        // The device manager mixes this callback with the engine's output,
        // so every output channel must be written here.
        for (int ch = 0; ch < numOutputs; ++ch)
            if (outputs[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputs[ch], numSamples);

        if (numSamples > scratch.getNumSamples())
            return;

        owner.overdub.audioTick();          // the clock for notes layered while the loop repeats

        // Voice memo recording from the first two inputs.
        if (numInputs > 0)
        {
            const auto n = juce::jmin (numInputs, 2);
            for (int ch = 0; ch < n; ++ch)
            {
                if (inputs[ch] != nullptr)
                    scratch.copyFrom (ch, 0, inputs[ch], numSamples);
                else
                    scratch.clear (ch, 0, numSamples);
            }

            juce::AudioBuffer<float> in (scratch.getArrayOfWritePointers(), n, numSamples);
            owner.memo.processInput (in, 0, numSamples);
        }

        // Voice memo playback and the test tone, built in stereo then copied out.
        scratch.clear (0, numSamples);
        owner.memo.renderPlayback (scratch, 0, numSamples);

        if (owner.toneOn.load() && sampleRate > 0.0)
        {
            const auto delta = juce::MathConstants<double>::twoPi * 440.0 / sampleRate;
            const auto gain  = juce::Decibels::decibelsToGain (-18.0f);

            for (int i = 0; i < numSamples; ++i)
            {
                const auto s = gain * (float) std::sin (tonePhase);
                tonePhase += delta;
                if (tonePhase >= juce::MathConstants<double>::twoPi)
                    tonePhase -= juce::MathConstants<double>::twoPi;

                scratch.addSample (0, i, s);
                scratch.addSample (1, i, s);
            }
        }

        for (int ch = 0; ch < numOutputs; ++ch)
            if (outputs[ch] != nullptr)
                juce::FloatVectorOperations::copy (outputs[ch], scratch.getReadPointer (ch % 2), numSamples);
    }

    StudioEngine& owner;
    juce::AudioBuffer<float> scratch;
    double sampleRate = 0.0, tonePhase = 0.0;
};

//==============================================================================
//  Copies the keys played on a hardware keyboard to the on-screen keyboard.
//==============================================================================
struct StudioEngine::Mirror final : public juce::MidiKeyboardState::Listener
{
    Mirror (StudioEngine& o, std::shared_ptr<te::MidiInputDevice> d)
        : owner (o), device (std::move (d))
    {
        device->keyboardState.addListener (this);
    }

    ~Mirror() override
    {
        device->keyboardState.removeListener (this);
    }

    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float velocity) override
    {
        owner.lastNote.store (note);
        owner.lastVelocity.store (juce::roundToInt (velocity * 127.0f));
        owner.midiCount.fetch_add (1);
        owner.displayKeyboard.noteOn (mirrorChannel, note, velocity);
    }

    void handleNoteOff (juce::MidiKeyboardState*, int, int note, float velocity) override
    {
        owner.midiCount.fetch_add (1);
        owner.displayKeyboard.noteOff (mirrorChannel, note, velocity);
    }

    StudioEngine& owner;
    std::shared_ptr<te::MidiInputDevice> device;
};

//==============================================================================
StudioEngine::StudioEngine()
{
    engine.getPluginManager().createBuiltInType<StudioKeysPlugin>();
    engine.getPluginManager().createBuiltInType<SamplerPlugin>();
    engine.getPluginManager().createBuiltInType<OrganPlugin>();
    engine.getPluginManager().createBuiltInType<RhodesPlugin>();
    engine.getPluginManager().createBuiltInType<PadPlugin>();
    engine.getPluginManager().createBuiltInType<SynthPlugin>();
    engine.getPluginManager().createBuiltInType<BassPlugin>();
    engine.getPluginManager().createBuiltInType<GuitarPlugin>();
    engine.getPluginManager().createBuiltInType<PercussionPlugin>();
    engine.getPluginManager().createBuiltInType<MasterPlugin>();
    engine.getPluginManager().createBuiltInType<VocalTunePlugin>();
    engine.getPluginManager().createBuiltInType<DeEsserPlugin>();
    engine.getPluginManager().createBuiltInType<VocalEqPlugin>();
    engine.getPluginManager().createBuiltInType<VocalCompPlugin>();
    engine.getPluginManager().createBuiltInType<VocalDelayPlugin>();
    engine.getPluginManager().createBuiltInType<VocalRiderPlugin>();
    engine.getPluginManager().createBuiltInType<ClassicCompPlugin>();
    engine.getPluginManager().createBuiltInType<TapePlugin>();
    engine.getPluginManager().createBuiltInType<WidthPlugin>();
    engine.getPluginManager().createBuiltInType<ChannelEqPlugin>();
    engine.getPluginManager().createBuiltInType<PunchPlugin>();
    engine.getPluginManager().createBuiltInType<RoomReverbPlugin>();
    engine.getPluginManager().createBuiltInType<AnalyserPlugin>();

    auto& dm = engine.getDeviceManager();

    bool haveOnScreen = false;
    for (auto& d : dm.getMidiInDevices())
        haveOnScreen = haveOnScreen || d->getName() == onScreenDeviceName;

    if (! haveOnScreen)
        [[maybe_unused]] auto result = dm.createVirtualMidiDevice (onScreenDeviceName);

    attachMirrors();
    dm.addChangeListener (this);
    displayKeyboard.addListener (this);

    aux = std::make_unique<AuxCallback> (*this);
    getAudioDeviceManager().addAudioCallback (aux.get());
    inputLevel  = getAudioDeviceManager().getInputLevelGetter();
    outputLevel = getAudioDeviceManager().getOutputLevelGetter();

    clickSound = openAppSettings()->getIntValue ("clickSound", 1);
    setClickSound (clickSound);

    scratchFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("GospelProductionStudio")
                      .getChildFile ("scratch.tracktionedit");
    scratchFile.getParentDirectory().createDirectory();
    scratchFile.deleteFile();
    loadEdit (scratchFile);
}

StudioEngine::~StudioEngine()
{
    alive->store (false);
    overdub.stop();
    PitchEditor::closeAll();
    FlexEditor::closeAll();
    tempoStretcher.reset();             // waits for a stretch in progress to stop
    PluginHost::closeManager();
    PluginHost::releaseScanner();
    if (edit != nullptr)
        PluginHost::closeAllWindows (*edit);
    displayKeyboard.removeListener (this);
    engine.getDeviceManager().removeChangeListener (this);
    for (auto& [device, client] : inputMeters)
        device->levelMeasurer.removeClient (*client);
    inputMeters.clear();
    for (auto& [device, client] : warnMeters)
        device->levelMeasurer.removeClient (*client);
    warnMeters.clear();

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    save();
    memo.stopRecording();
    memo.stopPlayback();
    getAudioDeviceManager().removeAudioCallback (aux.get());

    mirrors.clear();
    onScreenDevice.reset();
    patternSync.reset();
    edit.reset();
    engine.getDeviceManager().saveSettings();
}

//==============================================================================
//  Chord audition and settings
//==============================================================================
void StudioEngine::audition (const std::vector<int>& notes, bool arpeggio, int durationMs)
{
    if (onScreenDevice == nullptr || isRecording() || notes.empty())
        return;

    auto device = onScreenDevice;
    auto flag = alive;
    auto* display = &displayKeyboard;

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto note = notes[i];
        const auto delay = arpeggio ? (int) i * 110 : 0;
        const auto velocity = i == 0 ? 0.72f : 0.62f;

        juce::Timer::callAfterDelay (juce::jmax (1, delay), [device, flag, display, note, velocity]
        {
            if (! flag->load()) return;
            device->keyboardState.noteOn (1, note, velocity);
            display->noteOn (mirrorChannel, note, velocity);
        });

        juce::Timer::callAfterDelay (delay + durationMs, [device, flag, display, note]
        {
            if (! flag->load()) return;
            device->keyboardState.noteOff (1, note, 0.0f);
            display->noteOff (mirrorChannel, note, 0.0f);
        });
    }
}

int StudioEngine::getSetting (const juce::String& key, int defaultValue)
{
    return openAppSettings()->getIntValue (key, defaultValue);
}

void StudioEngine::setSetting (const juce::String& key, int value)
{
    auto settings = openAppSettings();
    settings->setValue (key, value);
    settings->saveIfNeeded();
}

juce::String StudioEngine::getTextSetting (const juce::String& key, const juce::String& defaultValue)
{
    return openAppSettings()->getValue (key, defaultValue);
}

void StudioEngine::setTextSetting (const juce::String& key, const juce::String& value)
{
    auto settings = openAppSettings();
    settings->setValue (key, value);
    settings->saveIfNeeded();
}

//==============================================================================
//  Devices
//==============================================================================
void StudioEngine::attachMirrors()
{
    mirrors.clear();
    onScreenDevice.reset();

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d->getDeviceType() == te::InputDevice::physicalMidiDevice)
            mirrors.push_back (std::make_unique<Mirror> (*this, d));
        else if (d->getName() == onScreenDeviceName)
            onScreenDevice = d;
    }
}

std::vector<StudioEngine::MidiInputInfo> StudioEngine::getPhysicalMidiInputs() const
{
    std::vector<MidiInputInfo> result;
    for (auto& d : engine.getDeviceManager().getMidiInDevices())
        if (d->getDeviceType() == te::InputDevice::physicalMidiDevice)
            result.push_back ({ d->getName(), d->isEnabled() });
    return result;
}

void StudioEngine::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // A keyboard was plugged in or out, or the audio device changed.
    attachMirrors();
    prepareAudioInputs();
    assignInputs();
}

void StudioEngine::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    // Only keys clicked on screen (channel 1) are sent to the engine;
    // mirrored hardware keys (channel 16) are for display only.
    if (channel != onScreenChannel || onScreenDevice == nullptr)
        return;

    lastNote.store (note);
    lastVelocity.store (juce::roundToInt (velocity * 127.0f));
    midiCount.fetch_add (1);
    onScreenDevice->keyboardState.noteOn (1, note, velocity);
}

void StudioEngine::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (channel != onScreenChannel || onScreenDevice == nullptr)
        return;

    midiCount.fetch_add (1);
    onScreenDevice->keyboardState.noteOff (1, note, velocity);
}

float StudioEngine::getInputLevel()    { return inputLevel  != nullptr ? (float) inputLevel->getCurrentLevel()  : 0.0f; }
float StudioEngine::getOutputLevel()   { return outputLevel != nullptr ? (float) outputLevel->getCurrentLevel() : 0.0f; }
float StudioEngine::getCpuUsage() const { return engine.getDeviceManager().getCpuUsage(); }

//==============================================================================
//  Projects
//==============================================================================
void StudioEngine::loadEdit (const juce::File& file)
{
    stopOverdub();
    PitchEditor::closeAll();            // its clip belongs to the song being closed
    FlexEditor::closeAll();
    if (edit != nullptr && onEditAboutToChange)
        onEditAboutToChange();

    if (edit != nullptr)
    {
        edit->getTransport().stop (false, true);
        PluginHost::closeAllWindows (*edit);
        if (! discardNextLoad)
        {
            save();
            if (openSongId.isNotEmpty())
                SongSafety::snapshot (getSongFile(), "closed");
        }
        discardNextLoad = false;
        patternSync.reset();
        edit.reset();
    }

    const auto isNew = ! file.existsAsFile();
    edit = isNew ? te::createEmptyEdit (engine, file)
                 : te::loadEditFromFile (engine, file);

    edit->editFileRetriever = [file] { return file; };
    edit->playInStopEnabled = true;
    patternSync = std::make_unique<Patterns::Sync> (*edit);

    if (isNew)
    {
        edit->clickTrackEnabled = true;
        edit->clickTrackEmphasiseBars = true;
        edit->setCountInMode (te::Edit::CountIn::oneBar);
        edit->getTransport().setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (8.0) });
    }

    prepareKeysTrack();

    if (isNew)
        createStarterLayout();

    // Songs from earlier versions: the built-in guitar, percussion and balafon play through the sampler
    // (Steps 30-31). They sound the same until their sound packs are downloaded.
    upgradeBuiltInInstruments (*edit);

    // Songs from earlier versions: "Instrument 6" becomes "Organ" (Step 26)
    for (auto* t : te::getAudioTracks (*edit))
    {
        const auto n = t->getName();
        if ((n.startsWith ("Instrument ") || n.startsWith ("Track ")) && n.fromFirstOccurrenceOf (" ", false, false).containsOnly ("0123456789"))
        {
            const auto id = getInstrumentId (*t);
            if (id.isNotEmpty() && id != "plugin")
                nameAfterInstrument (*t, trackNameFor (id));
            else if (auto* p = getInstrumentPlugin (*t))
                nameAfterInstrument (*t, p->getName());
        }
    }

    assignInputs();

    // Shared reverb and delay, master meter (Step 12). Not something to undo.
    Mixing::prepareSong (*edit);
    Automation::setWriting (*edit, false);      // play back automation; record only when "Write" is on
    edit->getUndoManager().clearUndoHistory();
}

te::AudioTrack* StudioEngine::getKeysTrack() const
{
    return edit != nullptr ? te::getAudioTracks (*edit)[0] : nullptr;
}

void StudioEngine::prepareKeysTrack()
{
    edit->ensureNumberOfAudioTracks (1);
    auto* track = getKeysTrack();
    if (track == nullptr)
        return;

    // Name it only when it is new: a name you gave the first track stays
    const auto isNew = ! isInstrumentTrack (*track);
    addInstrument (*track);
    if (isNew)
        track->setName ("Piano");
}

int StudioEngine::upgradeBuiltInInstruments (te::Edit& e)
{
    int changed = 0;
    for (auto* t : te::getAudioTracks (e))
    {
        auto* old = getInstrumentPlugin (*t);
        juce::String id;
        float volume = 0.0f;
        if (auto* g = dynamic_cast<GuitarPlugin*> (old))
        {
            id = g->sound.get() == 1 ? "guitarNylon" : "guitar";
            volume = g->volumeDb.get();
        }
        else if (auto* pc = dynamic_cast<PercussionPlugin*> (old))
        {
            id = pc->mode.get() == 1 ? "balafon" : "percussion";
            volume = pc->volumeDb.get();
        }
        if (id.isEmpty())
            continue;

        const bool wasEnabled = old->isEnabled();
        const int index = juce::jmax (0, t->pluginList.indexOf (old));
        if (auto p = e.getPluginCache().createNewPlugin (SamplerPlugin::xmlTypeName, {}))
        {
            if (auto* s = dynamic_cast<SamplerPlugin*> (p.get()))
            {
                s->instrumentId = id;
                s->volumeDb = volume;
            }
            p->setEnabled (wasEnabled);
            old->deleteFromParent();
            t->pluginList.insertPlugin (p, index, nullptr);
            ++changed;
        }
    }
    return changed;
}

juce::String StudioEngine::trackNameFor (const juce::String& id)
{
    if (id == "grand" || id == "grandFull" || id == "upright")  return "Piano";
    if (id == "organ")                                         return "Organ";
    if (id == "rhodes" || id == "dx7Piano")                     return "Electric Piano";
    if (id == "m1Piano")                                       return "Piano";
    if (id == "synth" || id == "synthPluck" || id == "synthLead") return "Synth";
    if (id == "synthBass")                                     return "Synth Bass";
    if (id == "logDrum")                                       return "Log Drum";
    if (id == "guitar" || id == "guitarNylon")                  return "Guitar";
    if (id == "bassFinger" || id == "bassPick" || id == "bassGospel") return "Bass";
    if (id == "drums")                                         return "Drums";
    if (id == "percussion")                                    return "Percussion";
    if (id == "balafon")                                       return "Balafon";
    if (id == "mysounds")                                      return "My Sounds";
    if (id == "studioKeys")                                    return "Keys";
    if (id == "sfz")                                           return "Instrument";
    if (auto* c = Instruments::find (id))                       return c->group;
    return "Instrument";
}

bool StudioEngine::hasAutomaticName (te::Track& track)
{
    auto name = track.getName().trim();
    // Strip a number on the end: "Organ 2" -> "Organ", "Instrument 6" -> "Instrument"
    const auto lastWord = name.fromLastOccurrenceOf (" ", false, false);
    if (lastWord.isNotEmpty() && lastWord.containsOnly ("0123456789") && name.contains (" "))
        name = name.upToLastOccurrenceOf (" ", false, false).trim();

    if (name.isEmpty())
        return true;
    for (auto* automatic : { "Piano", "Electric Piano", "Organ", "Guitar", "Bass", "Drums", "Percussion", "Balafon", "My Sounds",
                             "Keys", "Instrument", "Track", "Synth", "Synth Bass", "Log Drum" })
        if (name == automatic)
            return true;

    // Named after a plugin instrument: also automatic
    if (auto* at = dynamic_cast<te::AudioTrack*> (&track))
        if (auto* p = getInstrumentPlugin (*at))
            if (p->getName().isNotEmpty() && name == p->getName())
                return true;
    return false;
}

juce::String StudioEngine::uniqueTrackName (te::Edit& e, const juce::String& base, const te::Track* except)
{
    auto taken = [&] (const juce::String& n)
    {
        for (auto* t : te::getAudioTracks (e))
            if (t != except && t->getName().equalsIgnoreCase (n))
                return true;
        return false;
    };
    if (! taken (base))
        return base;
    for (int i = 2;; ++i)
        if (! taken (base + " " + juce::String (i)))
            return base + " " + juce::String (i);
}

void StudioEngine::nameAfterInstrument (te::AudioTrack& track, const juce::String& newName)
{
    if (! hasAutomaticName (track) || newName.isEmpty())
        return;
    // Already named for this kind of instrument (for example Bass, changing from one bass sound to another): keep it
    const auto current = track.getName();
    if (current.equalsIgnoreCase (newName)
         || (current.startsWithIgnoreCase (newName + " ") && current.substring (newName.length() + 1).containsOnly ("0123456789")))
        return;
    const auto unique = uniqueTrackName (track.edit, newName, &track);
    if (track.getName() != unique)
        track.setName (unique);
}

void StudioEngine::addInstrument (te::AudioTrack& track, const juce::String& instrumentId)
{
    // Only when the track has no instrument yet (songs from earlier versions keep theirs)
    if (getInstrumentPlugin (track) == nullptr)
        setInstrument (track, instrumentId);
}

namespace
{
    // A plugin instrument stays the track's instrument even when it is not
    // installed on this computer (then it cannot say it is a synth).
    const juce::Identifier gpsInstrumentFlag ("gpsInstrument");

    bool isInstrumentPlugin (te::Plugin& p)
    {
        return p.isSynth() || (PluginHost::isPlugin (&p) && (bool) p.state.getProperty (gpsInstrumentFlag, false));
    }

    bool isMixerPlugin (te::Plugin& p)   { return Mixing::isMixerPlugin (p); }
}

te::Plugin* StudioEngine::getInstrumentPlugin (te::AudioTrack& track)
{
    for (auto* p : track.pluginList.getPlugins())
        if (isInstrumentPlugin (*p))
            return p;
    return nullptr;
}

te::Plugin* StudioEngine::setPluginInstrument (te::AudioTrack& track, const juce::PluginDescription& desc)
{
    CrashReport::note ("plugin instrument: " + desc.name + " (" + desc.manufacturerName + ") on " + track.getName());
    if (edit == nullptr)
        return nullptr;

    for (auto* p : track.pluginList.getPlugins())
        if (isInstrumentPlugin (*p))
            p->deleteFromParent();

    auto plugin = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc);
    if (plugin == nullptr)
        return nullptr;

    plugin->state.setProperty (gpsInstrumentFlag, true, nullptr);
    nameAfterInstrument (track, desc.name);
    track.pluginList.insertPlugin (plugin, 0, nullptr);
    return plugin.get();
}

te::Plugin* StudioEngine::addEffect (te::AudioTrack& track, const juce::PluginDescription& desc)
{
    CrashReport::note ("plugin effect: " + desc.name + " (" + desc.manufacturerName + ") on " + track.getName());
    if (edit == nullptr)
        return nullptr;
    return addEffect (track, edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, desc));
}

te::Plugin* StudioEngine::addEffect (te::AudioTrack& track, te::Plugin::Ptr plugin)
{
    if (plugin == nullptr)
        return nullptr;

    // After the instrument and the other effects, before the track's volume and meter.
    // Vocal tuning goes first, so EQ, compression and reverb work on the tuned voice.
    int index = 0;
    const auto plugins = track.pluginList.getPlugins();
    const auto tuning = dynamic_cast<VocalTunePlugin*> (plugin.get()) != nullptr;
    for (int i = 0; i < plugins.size(); ++i)
    {
        if (isMixerPlugin (*plugins[i]) || (tuning && ! isInstrumentPlugin (*plugins[i])))
            break;
        index = i + 1;
    }
    track.pluginList.insertPlugin (plugin, index, nullptr);
    return plugin.get();
}

std::vector<te::Plugin*> StudioEngine::getEffects (te::AudioTrack& track)
{
    std::vector<te::Plugin*> result;
    for (auto* p : track.pluginList.getPlugins())
        if (! isInstrumentPlugin (*p) && ! isMixerPlugin (*p))
            result.push_back (p);
    return result;
}

void StudioEngine::removeEffect (te::Plugin& p)
{
    if (p.windowState != nullptr)
        p.windowState->closeWindowExplicitly();
    p.deleteFromParent();
}

void StudioEngine::moveEffect (te::Plugin& p, int delta)
{
    auto* track = dynamic_cast<te::AudioTrack*> (p.getOwnerTrack());
    if (track == nullptr)
        return;

    const auto effects = getEffects (*track);
    const auto it = std::find (effects.begin(), effects.end(), &p);
    if (it == effects.end())
        return;
    const auto pos = (int) (it - effects.begin()) + delta;
    if (pos < 0 || pos >= (int) effects.size())
        return;

    auto* other = effects[(size_t) pos];
    const auto plugins = track->pluginList.getPlugins();
    const auto target = plugins.indexOf (other);

    te::Plugin::Ptr keep (&p);
    p.removeFromParent();
    track->pluginList.insertPlugin (keep, target, nullptr);
}

juce::String StudioEngine::getInstrumentId (te::AudioTrack& track)
{
    auto* p = getInstrumentPlugin (track);
    if (auto* s = dynamic_cast<SamplerPlugin*> (p)) return s->instrumentId.get();
    if (dynamic_cast<OrganPlugin*> (p) != nullptr)  return "organ";
    if (dynamic_cast<RhodesPlugin*> (p) != nullptr) return "rhodes";
    if (dynamic_cast<PadPlugin*> (p) != nullptr)    return "pad";
    if (auto* sy = dynamic_cast<SynthPlugin*> (p))  return sy->instrumentId.get();
    if (dynamic_cast<BassPlugin*> (p) != nullptr)   return "bassGospel";
    if (auto* g = dynamic_cast<GuitarPlugin*> (p))    return g->sound.get() == 1 ? "guitarNylon" : "guitar";
    if (auto* pc = dynamic_cast<PercussionPlugin*> (p)) return pc->mode.get() == 1 ? "balafon" : "percussion";
    if (dynamic_cast<StudioKeysPlugin*> (p) != nullptr) return "studioKeys";
    if (PluginHost::isPlugin (p))                     return "plugin";
    return {};
}

juce::String StudioEngine::describeInstrument (te::AudioTrack& track)
{
    auto* p = getInstrumentPlugin (track);
    if (p == nullptr)
        return "Audio";
    if (auto* s = dynamic_cast<SamplerPlugin*> (p))
    {
        const auto st = s->getStatusText();
        return s->getName() + (st.isNotEmpty() ? " (" + st + ")" : juce::String());
    }
    if (auto* o = dynamic_cast<OrganPlugin*> (p))
        return "Gospel Organ  " + o->getRegistration();
    if (auto* g = dynamic_cast<GuitarPlugin*> (p))
        return g->sound.get() == 1 ? "Nylon Guitar" : "Clean Electric Guitar";
    if (auto* pc = dynamic_cast<PercussionPlugin*> (p))
        return pc->mode.get() == 1 ? "Balafon" : "African Percussion";
    if (auto* sy = dynamic_cast<SynthPlugin*> (p))
        return "Synth: " + sy->presetName.get();
    if (PluginHost::isPlugin (p))
        return PluginHost::describe (*p);
    return p->getName();
}

void StudioEngine::setInstrument (te::AudioTrack& track, const juce::String& instrumentId)
{
    // "sfz:<file>": one of your installed SFZ instruments (the band's organ player can use strings or choir, 1.23)
    if (instrumentId.startsWith ("sfz:"))
    {
        const juce::File f (instrumentId.fromFirstOccurrenceOf ("sfz:", false, false));
        if (f.existsAsFile()) setSfzInstrument (track, f);
        return;
    }
    const auto* choice = Instruments::find (instrumentId);
    if (choice == nullptr || edit == nullptr)
        return;

    nameAfterInstrument (track, trackNameFor (instrumentId));

    // Same kind of instrument already there: just switch the sound
    if (auto* s = dynamic_cast<SamplerPlugin*> (getInstrumentPlugin (track)))
        if (choice->kind == Instruments::Kind::sampler)
        {
            s->instrumentId = instrumentId;
            return;
        }
    if (auto* pc = dynamic_cast<PercussionPlugin*> (getInstrumentPlugin (track)))
        if (choice->kind == Instruments::Kind::percussion)
        {
            pc->mode = instrumentId == "balafon" ? 1 : 0;
            return;
        }
    if (auto* sy = dynamic_cast<SynthPlugin*> (getInstrumentPlugin (track)))
        if (choice->kind == Instruments::Kind::synth)
        {
            sy->chooseInstrument (instrumentId);
            return;
        }
    if (auto* g = dynamic_cast<GuitarPlugin*> (getInstrumentPlugin (track)))
        if (choice->kind == Instruments::Kind::guitar)
        {
            g->sound = instrumentId == "guitarNylon" ? 1 : 0;
            return;
        }

    for (auto* p : track.pluginList.getPlugins())
        if (isInstrumentPlugin (*p))
            p->deleteFromParent();

    const char* type = choice->kind == Instruments::Kind::organ   ? OrganPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::rhodes  ? RhodesPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::pad     ? PadPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::synth   ? SynthPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::bass    ? BassPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::guitar  ? GuitarPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::percussion ? PercussionPlugin::xmlTypeName
                     : choice->kind == Instruments::Kind::sampler ? SamplerPlugin::xmlTypeName
                                                                  : StudioKeysPlugin::xmlTypeName;

    if (auto plugin = edit->getPluginCache().createNewPlugin (type, {}))
    {
        if (auto* s = dynamic_cast<SamplerPlugin*> (plugin.get()))
            s->instrumentId = instrumentId;
        if (auto* g = dynamic_cast<GuitarPlugin*> (plugin.get()))
            g->sound = instrumentId == "guitarNylon" ? 1 : 0;
        if (auto* pc = dynamic_cast<PercussionPlugin*> (plugin.get()))
            pc->mode = instrumentId == "balafon" ? 1 : 0;
        if (auto* sy = dynamic_cast<SynthPlugin*> (plugin.get()))
            sy->chooseInstrument (instrumentId);
        track.pluginList.insertPlugin (plugin, 0, nullptr);
    }
}

void StudioEngine::setSfzInstrument (te::AudioTrack& track, const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    // Named after the instrument when the name was automatic (or the previous SFZ's name)
    auto* old = dynamic_cast<SamplerPlugin*> (getInstrumentPlugin (track));
    const bool autoName = hasAutomaticName (track)
                           || (old != nullptr && old->isSfzFile()
                                && track.getName().startsWith (SfzFiles::displayName (old->getSfzFile())));

    if (old == nullptr)
    {
        for (auto* p : track.pluginList.getPlugins())
            if (isInstrumentPlugin (*p))
                p->deleteFromParent();
        if (auto plugin = track.edit.getPluginCache().createNewPlugin (SamplerPlugin::xmlTypeName, {}))
        {
            if (auto* s = dynamic_cast<SamplerPlugin*> (plugin.get()))
            {
                s->sfzPath = file.getFullPathName();
                s->instrumentId = "sfz";
            }
            track.pluginList.insertPlugin (plugin, 0, nullptr);
        }
    }
    else
    {
        old->sfzPath = file.getFullPathName();
        old->instrumentId = "sfz";
    }

    if (autoName)
    {
        const auto unique = uniqueTrackName (track.edit, SfzFiles::displayName (file), &track);
        if (track.getName() != unique)
            track.setName (unique);
    }
}

bool StudioEngine::isInstrumentTrack (te::AudioTrack& track)
{
    return getInstrumentPlugin (track) != nullptr;
}

void StudioEngine::createStarterLayout()
{
    if (auto* keys = getKeysTrack())
        keys->setColour (juce::Colour (0xffd4a843));

    struct Starter { const char* name; bool instrument; juce::uint32 colour; const char* instrumentId; };
    const Starter starters[] = { { "Organ",      true,  0xffc9774a, "organ" },
                                 { "Bass",       true,  0xff5b8def, SoundPacks::isInstalled ("bass-electric") ? "bassFinger" : "bassGospel" },
                                 { "Drums",      true,  0xffe07a4f, "drums" },
                                 { "Lead Vocal", false, 0xff4caf7d, "" },
                                 { "Choir",      false, 0xffb07ee0, "" } };

    te::Track* previous = getKeysTrack();
    for (const auto& s : starters)
        previous = addTrack (s.instrument, s.name, juce::Colour (s.colour), previous, s.instrumentId);
}

te::AudioTrack* StudioEngine::addTrack (bool instrument, const juce::String& name, juce::Colour colour, te::Track* after,
                                        const juce::String& instrumentId)
{
    if (edit == nullptr)
        return nullptr;

    if (after == nullptr)
        after = Mixing::getSongTracks (*edit).getLast();     // before the shared reverb/delay
    const auto insertPoint = after != nullptr ? te::TrackInsertPoint (*after, false)
                                              : te::TrackInsertPoint::getEndOfTracks (*edit);

    auto track = edit->insertNewAudioTrack (insertPoint, nullptr, true);
    if (track == nullptr)
        return nullptr;

    track->setName (name);
    track->setColour (colour);

    if (instrument)
        addInstrument (*track, instrumentId);

    return track.get();
}

void StudioEngine::deleteTrack (te::AudioTrack& track)
{
    const auto wasArmed = getArmedTrack() == &track;
    edit->deleteTrack (&track);

    if (wasArmed || getArmedTrack() == nullptr)
    {
        te::AudioTrack* firstInstrument = nullptr;
        for (auto* t : te::getAudioTracks (*edit))
            if (firstInstrument == nullptr && isInstrumentTrack (*t))
                firstInstrument = t;
        setArmedTrack (firstInstrument);
    }
}

te::AudioTrack* StudioEngine::getArmedTrack() const
{
    if (edit == nullptr)
        return nullptr;

    for (auto* instance : edit->getAllInputDevices())
    {
        if (! isOursToUse (instance->getInputDevice(), onScreenDevice.get()))
            continue;

        for (auto id : instance->getTargets())
            if (auto* t = te::findAudioTrackForID (*edit, id))
                return t;
    }
    return nullptr;
}

void StudioEngine::setArmedTrack (te::AudioTrack* track)
{
    if (edit == nullptr)
        return;

    edit->getTransport().ensureContextAllocated();

    for (auto* instance : edit->getAllInputDevices())
    {
        if (! isOursToUse (instance->getInputDevice(), onScreenDevice.get()))
            continue;

        for (auto id : instance->getTargets())
            if (track == nullptr || id != track->itemID)
                [[maybe_unused]] auto r = instance->removeTarget (id, nullptr);

        if (track != nullptr)
        {
            if (! instance->getTargets().contains (track->itemID))
                [[maybe_unused]] auto result = instance->setTarget (track->itemID, false, nullptr, 0);

            instance->setRecordingEnabled (track->itemID, true);
        }
    }

    edit->restartPlayback();
}

void StudioEngine::ensureSections (const Song& song)
{
    if (edit == nullptr)
        return;

    auto* arranger = edit->getArrangerTrack();
    if (arranger == nullptr || ! arranger->getClips().isEmpty() || song.sections.empty())
        return;

    auto barsFor = [] (const juce::String& type)
    {
        if (type == "Verse" || type == "Chorus" || type == "Bridge" || type == "Vamp") return 8;
        return 4;
    };

    auto colourFor = [] (const juce::String& type)
    {
        if (type == "Verse")      return juce::Colour (0xff5b8def);
        if (type == "Chorus")     return juce::Colour (0xffd4a843);
        if (type == "Bridge")     return juce::Colour (0xffb07ee0);
        if (type == "Vamp")       return juce::Colour (0xffe07a4f);
        if (type == "Pre-Chorus") return juce::Colour (0xff4fb3c8);
        return juce::Colour (0xff8a93a3);
    };

    std::map<juce::String, int> totals, seen;
    for (const auto& s : song.sections)
        ++totals[s.type];

    int bar = 0;
    for (const auto& s : song.sections)
    {
        const auto n = ++seen[s.type];
        const auto name = totals[s.type] > 1 ? s.type + " " + juce::String (n) : s.type;
        const auto length = s.bars > 0 ? s.bars : barsFor (s.type);

        te::tempo::BarsAndBeats from, to;
        from.bars = bar;
        to.bars = bar + length;

        if (auto* clip = arranger->insertNewClip (te::TrackItem::Type::arranger, name,
                                                  te::TimeRange (edit->tempoSequence.toTime (from),
                                                                 edit->tempoSequence.toTime (to)),
                                                  nullptr))
            clip->setColour (colourFor (s.type));

        bar += length;
    }

    save();
}

void StudioEngine::assignInputs()
{
    if (edit == nullptr)
        return;

    prepareAudioInputs();

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (! isOursToUse (*d, onScreenDevice.get()))
            continue;

        d->setEnabled (true);
        d->setMonitorMode (te::InputDevice::MonitorMode::on);
    }

    edit->getTransport().ensureContextAllocated();

    // Keep the track the keyboard was armed to; otherwise use the Keys track.
    auto* target = getArmedTrack();
    if (target == nullptr)
        target = getKeysTrack();

    setArmedTrack (target);
}

void StudioEngine::openSong (const Song& song, const juce::File& editFile)
{
    CrashReport::setContext ("song", song.title + " (" + song.key + ", " + juce::String (song.tempo) + " BPM, " + song.timeSignature + ")");
    if (openSongId == song.id && edit != nullptr)
    {
        applySongSettings (song);
        return;
    }

    // A song file the app was saving when it stopped is repaired first (Step 43)
    const auto repair = SongSafety::prepareSongFile (editFile);
    editFile.getParentDirectory().createDirectory();
    loadEdit (editFile);
    openSongId = song.id;
    applySongSettings (song);
    if (edit != nullptr)
    {
        // Old harmony parts, stems, stretched copies and timing corrections nothing uses any more
        const auto tidied = SongFiles::tidy (*edit);
        if (tidied.files > 0)
        {
            const auto message = "Cleaned away " + juce::String (tidied.files) + (tidied.files == 1 ? " old file (" : " old files (")
                               + SongFiles::describeSize (tidied.bytes) + " freed)";
            auto aliveRef = alive;
            juce::MessageManager::callAsync ([this, aliveRef, message] { if (aliveRef->load() && onTempoStatus) onTempoStatus (message); });
            juce::Timer::callAfterDelay (6000, [this, aliveRef] { if (aliveRef->load() && onTempoStatus) onTempoStatus ({}); });
        }

        // Files left half-written when the app stopped suddenly (they are always written as .part first)
        for (auto& f : editFile.getParentDirectory().findChildFiles (juce::File::findFiles, true, "*.part"))
            f.deleteFile();
    }
    save();

    // A version of the song as it was opened, and the marker that says which song is open (Steps 43-44)
    SongSafety::snapshot (editFile, "opened");
    lastVersionMs = juce::Time::getMillisecondCounter();
    SongSafety::Session::songOpened (song.id, editFile);
    if (repair.message.isNotEmpty())
    {
        auto aliveRef = alive;
        const auto message = repair.message;
        juce::MessageManager::callAsync ([this, aliveRef, message] { if (aliveRef->load() && onTempoStatus) onTempoStatus (message); });
        juce::Timer::callAfterDelay (15000, [this, aliveRef] { if (aliveRef->load() && onTempoStatus) onTempoStatus ({}); });
    }
}

juce::File StudioEngine::getSongFile() const
{
    return edit != nullptr && openSongId.isNotEmpty() && edit->editFileRetriever ? edit->editFileRetriever() : juce::File();
}

void StudioEngine::discardSongWithoutSaving()
{
    discardNextLoad = true;
    loadEdit (scratchFile);
    openSongId = {};
}

void StudioEngine::songClosing()
{
    if (openSongId.isEmpty() || edit == nullptr)
        return;
    save();
    SongSafety::snapshot (getSongFile(), "closed");
}

void StudioEngine::closeSong()
{
    loadEdit (scratchFile);
    openSongId = {};
    SongSafety::Session::songClosed();
}

void StudioEngine::save()
{
    if (edit != nullptr && openSongId.isNotEmpty())
    {
        te::EditFileOperations (*edit).save (false, true, false);
        Backup::songSaved (getSongFile().getParentDirectory());
        if (onSaved) onSaved();
    }
}

void StudioEngine::autosaveIfChanged()
{
    if (edit != nullptr && openSongId.isNotEmpty() && ! isRecording() && edit->hasChangedSinceSaved())
    {
        save();
        // A version every 10 minutes of work (only when something changed)
        if (juce::Time::getMillisecondCounter() - lastVersionMs > 10u * 60u * 1000u)
        {
            SongSafety::snapshot (getSongFile(), "auto");
            lastVersionMs = juce::Time::getMillisecondCounter();
        }
    }
}

//==============================================================================
//  Recordings follow tempo changes (Step 23)
//==============================================================================
struct StudioEngine::TempoStretcher final : private juce::Timer
{
    explicit TempoStretcher (StudioEngine& e) : owner (e)    { startTimer (400); }
    ~TempoStretcher() override
    {
        stopTimer();
        generation->fetch_add (1);                     // a stretch still running stops; its result is ignored
    }

    void tempoChanged()
    {
        lastChange = juce::Time::getMillisecondCounter();
        generation->fetch_add (1);                     // a job still running for the old tempo stops
    }

    void timerCallback() override
    {
        auto* edit = owner.getEdit();
        if (edit == nullptr || running || ! owner.hasOpenSong())
            return;
        if (TempoFollow::getMode (*edit) != TempoFollow::Mode::stretch || TempoFollow::numWaiting (*edit) == 0)
            return;
        if (juce::Time::getMillisecondCounter() - lastChange < 1200)
            return;                                    // wait until the tempo stops changing

        auto jobs = std::make_shared<std::vector<TempoFollow::Job>> (TempoFollow::jobsFor (*edit));
        if (jobs->empty()) return;
        running = true;
        const auto gen = generation->load();
        const auto bpm = edit->tempoSequence.getTempoAt (te::TimePosition()).getBpm();
        if (owner.onTempoStatus)
            owner.onTempoStatus ("Stretching " + juce::String ((int) jobs->size()) + (jobs->size() == 1 ? " recording" : " recordings")
                                 + (TempoMap::hasChanges (*edit) ? juce::String (" to follow the tempo...") : " to " + juce::String (juce::roundToInt (bpm)) + " BPM..."));

        auto genRef = generation;
        auto aliveRef = owner.alive;
        te::SafeSelectable<te::Edit> safeEdit (*edit);
        auto* self = this;
        BackgroundWork::run ("Stretching recordings to the new tempo", [jobs, gen, genRef, aliveRef, safeEdit, self] (const std::atomic<bool>& stop)
        {
            auto keepGoing = [&] { return ! stop.load() && genRef->load() == gen; };
            auto ok = std::make_shared<std::vector<bool>>();
            for (auto& j : *jobs)
                ok->push_back (keepGoing() && TempoFollow::render (j, keepGoing));
            BackgroundWork::onMessageThread ([jobs, ok, gen, genRef, aliveRef, safeEdit, self]
            {
                if (! aliveRef->load()) return;
                self->running = false;
                auto* ed = safeEdit.get();
                if (ed != nullptr && genRef->load() == gen)
                {
                    ed->getUndoManager().beginNewTransaction ("Recordings follow the tempo");
                    for (size_t i = 0; i < jobs->size(); ++i)
                        if ((*ok)[i]) TempoFollow::finish (*ed, (*jobs)[i]);
                }
                if (self->owner.onTempoStatus) self->owner.onTempoStatus ({});
            });
        });
    }

    StudioEngine& owner;
    std::shared_ptr<std::atomic<int>> generation = std::make_shared<std::atomic<int>> (0);
    juce::uint32 lastChange = 0;
    bool running = false;
};

void StudioEngine::changeTempo (double bpm)
{
    if (edit == nullptr)
        return;
    if (tempoStretcher == nullptr)
        tempoStretcher = std::make_unique<TempoStretcher> (*this);

    const auto recordings = TempoFollow::recordings (*edit);
    if (recordings.isEmpty())
    {
        if (auto* tempo = edit->tempoSequence.getTempo (0))
            tempo->setBpm (bpm);
        return;
    }

    const auto mode = TempoFollow::getMode (*edit);
    if (mode != TempoFollow::Mode::keep)
        TempoFollow::prepareForChange (*edit);
    TempoFollow::setTempoKeepingRecordings (*edit, bpm);
    tempoStretcher->tempoChanged();

    if (mode == TempoFollow::Mode::keep)
        TempoFollow::forget (*edit);
    else if (mode == TempoFollow::Mode::ask && onAskTempoMode)
        onAskTempoMode();
}

void StudioEngine::changeTempoMap (const std::function<void()>& change)
{
    if (edit == nullptr)
        return;
    if (tempoStretcher == nullptr)
        tempoStretcher = std::make_unique<TempoStretcher> (*this);

    edit->getUndoManager().beginNewTransaction();
    const auto recordings = TempoFollow::recordings (*edit);
    if (recordings.isEmpty())
    {
        change();
        return;
    }

    const auto mode = TempoFollow::getMode (*edit);
    if (mode != TempoFollow::Mode::keep)
        TempoFollow::prepareForChange (*edit);
    TempoFollow::changeKeepingRecordings (*edit, change);
    tempoStretcher->tempoChanged();

    if (mode == TempoFollow::Mode::keep)
        TempoFollow::forget (*edit);
    else if (mode == TempoFollow::Mode::ask && onAskTempoMode)
        onAskTempoMode();
}

void StudioEngine::tempoModeChosen()
{
    if (edit == nullptr) return;
    if (TempoFollow::getMode (*edit) == TempoFollow::Mode::keep)
        TempoFollow::forget (*edit);
    if (tempoStretcher != nullptr)
        tempoStretcher->tempoChanged();
}

void StudioEngine::applySongSettings (const Song& song)
{
    if (edit == nullptr)
        return;

    auto& tempoSeq = edit->tempoSequence;
    bool changed = false;

    if (auto* sig = tempoSeq.getTimeSig (0))
    {
        const auto current = juce::String (sig->numerator.get()) + "/" + juce::String (sig->denominator.get());
        if (current != song.timeSignature)
        {
            sig->setStringTimeSig (song.timeSignature);
            changed = true;
        }
    }

    if (auto* tempo = tempoSeq.getTempo (0))
    {
        const auto bpm = song.getEngineBpm();
        if (std::abs (tempo->getBpm() - bpm) > 0.001)
        {
            changeTempo (bpm);
            changed = true;
        }
    }

    if (edit->pitchSequence.getNumPitches() > 0)
    {
        if (auto* pitch = edit->pitchSequence.getPitch (0))
        {
            const auto midiPitch = 60 + song.getKeyPitchClass();
            if (pitch->getPitch() != midiPitch)
            {
                pitch->setPitch (midiPitch);
                changed = true;
            }

            const auto scale = song.isMinorKey() ? te::Scale::minor : te::Scale::major;
            if (pitch->getScale() != scale)
            {
                pitch->setScaleID (scale);
                changed = true;
            }
        }
    }

    if (changed && song.id == openSongId)
        save();
}

//==============================================================================
//  Transport
//==============================================================================
void StudioEngine::togglePlay()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    if (overdub.isActive()) { stopOverdub(); return; }

    if (t.isPlaying())
        t.stop (false, false);
    else
        t.play (false);
}

void StudioEngine::stop()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    if (overdub.isActive()) { stopOverdub(); return; }

    if (t.isPlaying() || t.isRecording())
    {
        const auto wasRecording = t.isRecording();
        t.stop (false, false);
        if (wasRecording)
        {
            save();
            SongSafety::Session::recordingStopped();
        }
    }
    else
    {
        t.setPosition (te::TimePosition());
    }
}

void StudioEngine::toggleRecord()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();

    if (overdub.isActive()) { stopOverdub(); return; }
    if (! t.isRecording() && isOverdubEnabled() && startOverdub())
        return;

    if (t.isRecording())
    {
        t.stop (false, false);

        // New recordings crossfade with their neighbours automatically
        for (auto* track : te::getAudioTracks (*edit))
            for (auto* c : track->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    if (! ac->getAutoCrossfade())
                        AudioEdit::prepare (*ac);
        save();
        SongSafety::Session::recordingStopped();
    }
    else
    {
        recordStartSeconds = t.getPosition().inSeconds();
        // Where a cut-off recording would go if the power went (Step 43)
        const auto from = edit->recordingPunchInOut.get() ? t.getLoopRange().getStart().inSeconds() : recordStartSeconds;
        SongSafety::Session::recordingStarted (getSongFile(), from);
        t.record (false);
    }
}

void StudioEngine::returnToStart()
{
    if (edit != nullptr)
        edit->getTransport().setPosition (te::TimePosition());
}

bool StudioEngine::isPlaying() const   { return edit != nullptr && edit->getTransport().isPlaying(); }
bool StudioEngine::isRecording() const { return edit != nullptr && (edit->getTransport().isRecording() || overdub.isActive()); }

//==============================================================================
//  Overdub (1.33)
//==============================================================================
void StudioEngine::setOverdubEnabled (bool on)     { setSetting ("overdub", on ? 1 : 0); }
bool StudioEngine::isOverdubEnabled() const        { return getSetting ("overdub", 0) != 0; }
void StudioEngine::setOverdubLineUp (int index)    { setSetting ("overdubLineUp", juce::jlimit (0, 2, index)); }
int  StudioEngine::getOverdubLineUp() const        { return juce::jlimit (0, 2, getSetting ("overdubLineUp", 0)); }

bool StudioEngine::startOverdub()
{
    auto* track = getArmedTrack();
    auto say = [this] (const juce::String& m) { if (onOverdubMessage) onOverdubMessage (m); };

    // Singing is recorded as takes, never layered
    for (auto* t : te::getAudioTracks (*edit))
        if (isAudioArmed (*t))
        {
            say ("Overdub layers keyboard and drum parts. \"" + t->getName() + "\" records your voice, so this records takes as usual.");
            return false;
        }
    if (track == nullptr || ! isInstrumentTrack (*track))
    {
        say ("Overdub needs a keyboard or drum track to record on: press R on that track first. Recording as usual.");
        return false;
    }

    auto& t = edit->getTransport();
    // It layers inside the loop: switch the loop on (the gold band on the ruler)
    if (t.getLoopRange().getLength().inSeconds() < 0.1)
    {
        const auto bar = getPosition().bar;
        setLoopBars (bar, 4);
    }
    t.looping = true;

    std::vector<juce::MidiKeyboardState*> keyboards;
    for (auto& d : engine.getDeviceManager().getMidiInDevices())
        if (d->getDeviceType() == te::InputDevice::physicalMidiDevice || d == onScreenDevice)
            keyboards.push_back (&d->keyboardState);

    if (! overdub.start (*edit, *track, keyboards, getOverdubLineUp()))
        return false;

    // Start a little before the loop for the count-in (as long as the count-in chosen)
    const auto loop = t.getLoopRange();
    double before = 0.0;
    const auto beatSec = 60.0 / edit->tempoSequence.getTempoAt (loop.getStart()).getBpm();
    const auto beatsPerBar = edit->tempoSequence.getTimeSigAt (loop.getStart()).numerator.get();
    switch (getCountIn())
    {
        case 1: before = beatSec * beatsPerBar; break;
        case 2: before = beatSec * beatsPerBar * 2; break;
        case 3: before = beatSec; break;
        case 4: before = beatSec * 2; break;
        default: break;
    }
    t.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, loop.getStart().inSeconds() - before)));
    t.play (false);
    return true;
}

void StudioEngine::stopOverdub()
{
    if (! overdub.isActive())
        return;
    if (edit != nullptr)
        edit->getTransport().stop (false, false);
    overdub.stop();
    if (edit != nullptr)
        save();
}

bool StudioEngine::isInCountIn() const
{
    if (edit != nullptr && overdub.isActive())
        return edit->getTransport().getPosition() < edit->getTransport().getLoopRange().getStart();
    return edit != nullptr && edit->getTransport().isRecording()
           && edit->getTransport().getPosition() < te::TimePosition();
}

void StudioEngine::setLooping (bool shouldLoop)
{
    if (edit != nullptr)
        edit->getTransport().looping = shouldLoop;
}

bool StudioEngine::isLooping() const
{
    return edit != nullptr && edit->getTransport().looping.get();
}

void StudioEngine::setLoopBars (int firstBar, int numBars)
{
    if (edit == nullptr)
        return;

    te::tempo::BarsAndBeats start, end;
    start.bars = juce::jmax (0, firstBar - 1);
    end.bars   = start.bars + juce::jmax (1, numBars);

    edit->getTransport().setLoopRange ({ edit->tempoSequence.toTime (start),
                                         edit->tempoSequence.toTime (end) });
}

std::pair<int, int> StudioEngine::getLoopBars() const
{
    if (edit == nullptr)
        return { 1, 4 };

    const auto loop  = edit->getTransport().getLoopRange();
    const auto start = edit->tempoSequence.toBarsAndBeats (loop.getStart());
    const auto end   = edit->tempoSequence.toBarsAndBeats (loop.getEnd());
    const auto endBars = end.bars + (end.getWholeBeats() > 0 || end.getFractionalBeats().inBeats() > 0.01 ? 1 : 0);
    return { start.bars + 1, juce::jmax (1, endBars - start.bars) };
}

StudioEngine::Position StudioEngine::getPosition() const
{
    Position p;
    if (edit == nullptr)
        return p;

    const auto pos = edit->getTransport().getPosition();
    const auto bb  = edit->tempoSequence.toBarsAndBeats (pos);

    p.seconds    = pos.inSeconds();
    p.countIn    = p.seconds < 0.0 || (overdub.isActive() && pos < edit->getTransport().getLoopRange().getStart());
    p.bar        = bb.bars + 1;
    p.beat       = bb.getWholeBeats() + 1;
    p.beatsInBar = bb.numerator > 0 ? bb.numerator
                                    : edit->tempoSequence.getTimeSigAt (pos).numerator.get();
    return p;
}

int StudioEngine::getNumTakes() const
{
    int n = 0;
    if (edit != nullptr)
        for (auto* t : te::getAudioTracks (*edit))
            n += t->getClips().size();
    return n;
}

void StudioEngine::setPositionSeconds (double seconds)
{
    if (edit != nullptr)
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, seconds)));
}

void StudioEngine::clearTakes()
{
    if (auto* track = getKeysTrack())
    {
        const auto clips = track->getClips();
        for (int i = clips.size(); --i >= 0;)
            clips.getUnchecked (i)->removeFromParent();
        save();
    }
}

//==============================================================================
//  Metronome
//==============================================================================
void StudioEngine::setClickEnabled (bool b)   { if (edit != nullptr) edit->clickTrackEnabled = b; }
bool StudioEngine::isClickEnabled() const     { return edit != nullptr && edit->clickTrackEnabled.get(); }
void StudioEngine::setClickVolume (float v)   { if (edit != nullptr) edit->setClickTrackVolume (juce::jlimit (0.2f, 1.0f, v)); }
float StudioEngine::getClickVolume() const    { return edit != nullptr ? edit->getClickTrackVolume() : 0.6f; }
void StudioEngine::setClickAccent (bool b)    { if (edit != nullptr) edit->clickTrackEmphasiseBars = b; }
bool StudioEngine::isClickAccent() const      { return edit != nullptr && edit->clickTrackEmphasiseBars.get(); }

void StudioEngine::setClickSound (int index)
{
    clickSound = juce::jlimit (0, ClickSounds::getNames().size() - 1, index);
    const auto [accent, normal] = ClickSounds::ensureFiles (clickSound);

    te::Click::setClickWaveFile (engine, true,  accent.getFullPathName());
    te::Click::setClickWaveFile (engine, false, normal.getFullPathName());

    auto settings = openAppSettings();
    settings->setValue ("clickSound", clickSound);
    settings->saveIfNeeded();

    if (edit != nullptr)
        edit->restartPlayback();
}

namespace
{
    const te::Edit::CountIn countInModes[] = { te::Edit::CountIn::none, te::Edit::CountIn::oneBar,
                                               te::Edit::CountIn::twoBar, te::Edit::CountIn::oneBeat,
                                               te::Edit::CountIn::twoBeat };
}

void StudioEngine::setCountIn (int index)
{
    if (edit != nullptr && juce::isPositiveAndBelow (index, (int) std::size (countInModes)))
        edit->setCountInMode (countInModes[index]);
}

int StudioEngine::getCountIn() const
{
    if (edit == nullptr)
        return 1;

    const auto mode = edit->getCountInMode();
    for (int i = 0; i < (int) std::size (countInModes); ++i)
        if (countInModes[i] == mode)
            return i;
    return 0;
}

//==============================================================================
//  Audio recording (Step 9)
//==============================================================================
void StudioEngine::prepareAudioInputs()
{
    auto& dm = engine.getDeviceManager();

    for (auto* d : dm.getWaveInputDevices())
    {
        if (! d->isEnabled())
            dm.setDeviceEnabled (*d, true);
        d->setOutputFormat ("WAV");
        d->setBitDepth (24);

        if (inputMeters.find (d) == inputMeters.end())
        {
            auto client = std::make_unique<te::LevelMeasurer::Client>();
            d->levelMeasurer.addClient (*client);
            inputMeters[d] = std::move (client);
        }
        if (warnMeters.find (d) == warnMeters.end())
        {
            auto client = std::make_unique<te::LevelMeasurer::Client>();
            d->levelMeasurer.addClient (*client);
            warnMeters[d] = std::move (client);
        }
    }

    // Forget meters of inputs that went away
    const auto current = dm.getWaveInputDevices();
    for (auto it = inputMeters.begin(); it != inputMeters.end();)
        if (std::find (current.begin(), current.end(), it->first) == current.end()) it = inputMeters.erase (it);
        else ++it;
    for (auto it = warnMeters.begin(); it != warnMeters.end();)
        if (std::find (current.begin(), current.end(), it->first) == current.end()) it = warnMeters.erase (it);
        else ++it;
}

std::vector<te::WaveInputDevice*> StudioEngine::getAudioInputs() const
{
    std::vector<te::WaveInputDevice*> out;
    for (auto* d : engine.getDeviceManager().getWaveInputDevices())
        if (d->isEnabled() && d->getDeviceType() == te::InputDevice::waveDevice)
            out.push_back (d);
    return out;
}

juce::String StudioEngine::describeInput (te::WaveInputDevice* d)
{
    if (d == nullptr)
        return "No input";
    return d->getName();
}

te::InputDeviceInstance* StudioEngine::findInstance (te::InputDevice& device) const
{
    if (edit == nullptr)
        return nullptr;
    for (auto* instance : edit->getAllInputDevices())
        if (&instance->getInputDevice() == &device)
            return instance;
    return nullptr;
}

te::WaveInputDevice* StudioEngine::getTrackInput (te::AudioTrack& track) const
{
    for (auto* d : getAudioInputs())
        if (auto* inst = findInstance (*d))
            if (inst->getTargets().contains (track.itemID))
                return d;
    return nullptr;
}

void StudioEngine::setTrackInput (te::AudioTrack& track, te::WaveInputDevice* device)
{
    if (edit == nullptr)
        return;

    edit->getTransport().ensureContextAllocated();
    auto* um = &edit->getUndoManager();
    const auto wasArmed = isAudioArmed (track);

    // One input per track: take this track off any other input
    for (auto* d : getAudioInputs())
        if (auto* inst = findInstance (*d))
            if (d != device && inst->getTargets().contains (track.itemID))
                [[maybe_unused]] auto r = inst->removeTarget (track.itemID, um);

    if (device != nullptr)
        if (auto* inst = findInstance (*device))
        {
            // One track per input too: this input now feeds only this track
            [[maybe_unused]] auto r = inst->setTarget (track.itemID, true, um);
            inst->setRecordingEnabled (track.itemID, wasArmed);
        }

    edit->restartPlayback();
}

bool StudioEngine::isAudioArmed (te::AudioTrack& track) const
{
    if (auto* d = getTrackInput (track))
        if (auto* inst = findInstance (*d))
            return inst->isRecordingEnabled (track.itemID);
    return false;
}

void StudioEngine::setAudioArmed (te::AudioTrack& track, bool armed)
{
    if (armed && usingLaptopMicAndSpeakers() && getMonitorMode (track) != te::InputDevice::MonitorMode::off)
        setMonitorMode (track, te::InputDevice::MonitorMode::off);

    if (auto* d = getTrackInput (track))
        if (auto* inst = findInstance (*d))
            inst->setRecordingEnabled (track.itemID, armed);
}

bool StudioEngine::usingLaptopMicAndSpeakers() const
{
    auto& dm = engine.getDeviceManager().deviceManager;
    const auto setup = dm.getAudioDeviceSetup();
    auto in = setup.inputDeviceName, out = setup.outputDeviceName;
    if (auto* dev = dm.getCurrentAudioDevice(); dev != nullptr && in.isEmpty() && out.isEmpty())
        in = out = dev->getName();                  // one device for both (ASIO, Mac)
    return looksLikeLaptopSpeakers (in, out);
}

bool StudioEngine::looksLikeLaptopSpeakers (const juce::String& in, const juce::String& out)
{
    auto has = [] (const juce::String& s, std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (s.containsIgnoreCase (w)) return true;
        return false;
    };
    juce::ignoreUnused (in);
    // Headphones on the laptop's jack, or an audio interface (Windows names its output "Speakers (...)" too): fine
    if (has (out, { "headphone", "headset", "casque", "earphone", "ecouteur", "airpods", "buds", "usb", "focusrite", "scarlett", "behringer",
                    "umc", "asio", "presonus", "steinberg", "audient", "m-audio", "motu", "zoom", "tascam", "yamaha", "roland", "bluetooth" }))
        return false;
    // The laptop's own sound chip playing out of its speakers
    return has (out, { "realtek", "intel", "conexant", "smartaudio", "smartsound", "high definition audio", "internal", "built-in", "macbook" });
}

float StudioEngine::getTrackInputLevel (te::AudioTrack& track)
{
    auto* d = getTrackInput (track);
    if (d == nullptr)
        return 0.0f;
    auto it = inputMeters.find (d);
    if (it == inputMeters.end())
        return 0.0f;

    float db = -100.0f;
    for (int ch = 0; ch < 2; ++ch)
        db = juce::jmax (db, it->second->getAndClearAudioLevel (ch).dB);
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

float StudioEngine::takeArmedInputPeakDb()
{
    float db = -100.0f;
    if (edit == nullptr)
        return db;
    for (auto* t : te::getAudioTracks (*edit))
    {
        if (! isAudioArmed (*t)) continue;
        auto* d = getTrackInput (*t);
        if (d == nullptr) continue;
        auto it = warnMeters.find (d);
        if (it == warnMeters.end()) continue;
        for (int ch = 0; ch < 2; ++ch)
            db = juce::jmax (db, it->second->getAndClearAudioLevel (ch).dB);
    }
    return db;
}

bool StudioEngine::areInputsMono() const
{
    for (auto* d : getAudioInputs())
        if (d->getChannelSet().size() > 1)
            return false;
    return true;
}

void StudioEngine::setInputsMono (bool mono)
{
    engine.getDeviceManager().setAllWaveInputsToNumChannels (mono ? 1u : 2u);
    prepareAudioInputs();
    if (edit != nullptr)
    {
        edit->getTransport().ensureContextAllocated();
        edit->restartPlayback();
    }
}

te::InputDevice::MonitorMode StudioEngine::getMonitorMode (te::AudioTrack& track) const
{
    if (auto* d = getTrackInput (track))
        return d->getMonitorMode();
    return te::InputDevice::MonitorMode::automatic;
}

void StudioEngine::setMonitorMode (te::AudioTrack& track, te::InputDevice::MonitorMode mode)
{
    if (auto* d = getTrackInput (track))
        d->setMonitorMode (mode);
}

bool StudioEngine::isPunchEnabled() const
{
    return edit != nullptr && edit->recordingPunchInOut;
}

void StudioEngine::setPunchEnabled (bool shouldPunch)
{
    if (edit != nullptr)
        edit->recordingPunchInOut = shouldPunch;
}

juce::File StudioEngine::copyIntoSong (const juce::File& file, const juce::String& subfolder)
{
    if (edit == nullptr || ! edit->editFileRetriever)
        return file;
    const auto songFolder = edit->editFileRetriever().getParentDirectory();
    if (songFolder == juce::File() || file.isAChildOf (songFolder))
        return file;
    auto folder = songFolder.getChildFile (subfolder);
    folder.createDirectory();
    auto copy = folder.getNonexistentChildFile (file.getFileNameWithoutExtension(), file.getFileExtension(), false);
    return file.copyFileTo (copy) ? copy : file;
}

te::Clip* StudioEngine::importAudio (te::AudioTrack& track, const juce::File& file, double startSeconds)
{
    if (edit == nullptr || ! file.existsAsFile())
        return nullptr;

    // Keep a copy inside the song folder so the song never loses its audio
    const auto source = copyIntoSong (file, "Audio");

    const te::AudioFile audioFile (engine, source);
    if (! audioFile.isValid())
        return nullptr;

    const auto start = te::TimePosition::fromSeconds (juce::jmax (0.0, startSeconds));
    const te::ClipPosition position { { start, start + te::TimeDuration::fromSeconds (audioFile.getLength()) }, {} };
    auto clip = track.insertWaveClip (file.getFileNameWithoutExtension(), source, position, false);
    if (clip != nullptr)
        AudioEdit::prepare (*clip);
    return clip.get();
}

//==============================================================================
//  Recording delay correction (Step 28)
//==============================================================================
double StudioEngine::getRecordingCorrectionMs()
{
    for (auto* d : engine.getDeviceManager().getWaveInputDevices())
        if (d != nullptr && ! d->isTrackDevice())
            return d->getRecordAdjustmentMs();
    return 0.0;
}

void StudioEngine::setRecordingCorrectionMs (double ms)
{
    for (auto* d : engine.getDeviceManager().getWaveInputDevices())
        if (d != nullptr && ! d->isTrackDevice())
            d->setRecordAdjustmentMs (ms);           // Tracktion keeps it with the device's settings
}

double StudioEngine::getReportedLatencyMs()
{
    return engine.getDeviceManager().getRecordAdjustmentMs();
}

void StudioEngine::prepareForLatencyCheck (bool starting)
{
    if (edit == nullptr)
    {
        setTestTone (false);
        return;
    }
    if (starting)
    {
        if (isPlaying() || isRecording())
            stop();
        setTestTone (false);
        monitorsBeforeCheck.clear();
        for (auto* t : te::getAudioTracks (*edit))
        {
            monitorsBeforeCheck.push_back ({ t->itemID.toString(), getMonitorMode (*t) });
            setMonitorMode (*t, te::InputDevice::MonitorMode::off);
        }
    }
    else
    {
        for (auto& [id, mode] : monitorsBeforeCheck)
            for (auto* t : te::getAudioTracks (*edit))
                if (t->itemID.toString() == id)
                    setMonitorMode (*t, mode);
        monitorsBeforeCheck.clear();
    }
}
