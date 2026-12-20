#include "AudioEdit.h"
#include "SmoothScroll.h"
#include "TempoMap.h"
#include "MidiFiles.h"
#include "Folders.h"
#include "CrashReport.h"
#include "RangeEdit.h"
#include "TrackTools.h"
#include "PlayFeel.h"
#include "SectionMix.h"
#include "WavFiles.h"
#include "Takes.h"
#include "RenderTest.h"
#include "Learn.h"
#include "Psalmist.h"
#include "Loops.h"
#include "Timing.h"
#include "Harmony.h"
#include "Backing.h"
#include "ChordPlayer.h"
#include "SongHealth.h"
#include "GuitarPlugin.h"
#include "Percussion.h"
#include "ChordDetect.h"
#include "Stems.h"
#include "Help.h"
#include "TempoFollow.h"
#include "BackgroundWork.h"
#include "SongFiles.h"
#include "RealFeel.h"
#include "LatencyCheck.h"
#include "SongSafety.h"
#include "Sfz.h"
#include "StudioEngine.h"
#include "ChordTrack.h"
#include "DeEsserPlugin.h"
#include "VocalEqPlugin.h"
#include "VocalCompPlugin.h"
#include "VocalDelayPlugin.h"
#include "VocalRiderPlugin.h"
#include "MixTools.h"
#include "Overdub.h"
#include "PitchEdit.h"
#include "Flex.h"
#include "AnalyserPlugin.h"
#include "Analysis.h"
#include "Release.h"
#include "Mp3Encoder.h"
#include "MySounds.h"
#include "OrganPlugin.h"
#include "RhodesPlugin.h"
#include "BassPlugin.h"
#include "KeyChanges.h"
#include "Denoise.h"
#include "Leak.h"
#include "RoomReverbPlugin.h"
#include "SfzFiles.h"
#include "Arrange.h"
#include "Breaths.h"
#include "Backup.h"
#include "PadPlugin.h"
#include "SynthPlugin.h"
#include "MelodyTools.h"
#include "Remote.h"
#include "Markers.h"
#include "QrCode.h"
#include "SongLibrary.h"
#include "SamplerPlugin.h"
#include "RollTools.h"
#include "Patterns.h"
#include "Slicer.h"
#include "StudioKeysPlugin.h"
#include "Grooves.h"
#include "PluginHost.h"
#include "Mixing.h"
#include "Automation.h"
#include "Exporter.h"
#include "MasterPlugin.h"
#include "VocalTunePlugin.h"
#include "Loudness.h"

namespace RenderTest
{
    namespace
    {
        void addChord (te::MidiList& seq, std::initializer_list<int> notes, double start, double length, int velocity = 96)
        {
            for (auto n : notes)
                seq.addNote (n, te::BeatPosition::fromBeats (start), te::BeatDuration::fromBeats (length), velocity, 0, nullptr);
        }

        bool render (te::Engine& engine, const juce::File& out, const juce::String& pluginType,
                     std::function<void (te::Plugin&)> configure,
                     std::function<void (te::MidiList&)> notes, double seconds)
        {
            auto edit = te::createEmptyEdit (engine, out.withFileExtension ("tracktionedit"));
            edit->tempoSequence.getTempos()[0]->setBpm (90.0);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];

            auto plugin = edit->getPluginCache().createNewPlugin (pluginType, {});
            if (plugin == nullptr)
                return false;
            track->pluginList.insertPlugin (plugin, 0, nullptr);
            configure (*plugin);

            // Wait for samples to load
            if (auto* s = dynamic_cast<SamplerPlugin*> (plugin.get()))
                for (int i = 0; i < 3000 && s->getStatus() == SamplerPlugin::Status::loading; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            auto clip = track->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (seconds)), nullptr);
            notes (clip->getSequence());

            out.deleteFile();
            const auto ok = te::Renderer::renderToFile (*edit, out, false);
            std::cout << out.getFileName() << (ok ? " rendered" : " FAILED");
            if (auto* s = dynamic_cast<SamplerPlugin*> (plugin.get()))
                std::cout << "  (sampler: " << s->getStatusText() << ", " << s->getMemoryBytes() / 1024 << " KB)";
            std::cout << std::endl;
            return ok;
        }
    }

    namespace
    {
        void waitForPlugin (te::Plugin& p)
        {
            if (auto* ep = dynamic_cast<te::ExternalPlugin*> (&p))
                for (int i = 0; i < 250 && ep->isInitialisingAsync(); ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }

        // Like turning a knob in the plugin's own window
        void turnKnob (te::Plugin& p, const juce::String& name, float normalised)
        {
            if (auto* ep = dynamic_cast<te::ExternalPlugin*> (&p))
                if (auto* pi = ep->getAudioPluginInstance())
                    for (auto* param : pi->getParameters())
                        if (param->getName (64).equalsIgnoreCase (name))
                            param->setValueNotifyingHost (normalised);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);   // the host hears about it
        }

        void pluginTests (te::Engine& engine, const juce::File& dir, const juce::File& folder)
        {
            auto& scanner = PluginHost::getScanner (engine);
            const auto start = juce::Time::getMillisecondCounter();
            const auto found = scanner.scanFolderNow (dir);
            std::cout << "plugin scan: " << found << " files ok in " << (juce::Time::getMillisecondCounter() - start) << " ms, "
                      << PluginHost::getInstruments (engine).size() << " instruments, "
                      << PluginHost::getEffects (engine).size() << " effects" << std::endl;
            for (auto& f : scanner.getLastFailures())
                std::cout << "  failed: " << f << std::endl;

            const auto instruments = PluginHost::getInstruments (engine);
            const auto effects = PluginHost::getEffects (engine);
            if (instruments.isEmpty() || effects.isEmpty())
            {
                PluginHost::releaseScanner();
                return;
            }

            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "plugin*.wav"))
                f.deleteFile();      // the renderer adds to an existing file
            const auto editFile = folder.getChildFile ("plugins.tracktionedit");
            editFile.deleteFile();
            {
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];

                auto synth = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, instruments.getReference (0));
                synth->state.setProperty ("gpsInstrument", true, nullptr);
                track->pluginList.insertPlugin (synth, 0, nullptr);
                waitForPlugin (*synth);
                std::cout << "instrument: " << PluginHost::describe (*synth) << "  synth " << (int) synth->isSynth() << std::endl;

                auto clip = track->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (2.0)), nullptr);
                clip->getSequence().addNote (69, te::BeatPosition(), te::BeatDuration::fromBeats (3.0), 100, 0, nullptr);

                auto out = folder.getChildFile ("plugin_synth.wav");
                std::cout << out.getFileName() << (te::Renderer::renderToFile (*edit, out, false) ? " rendered" : " FAILED") << std::endl;

                auto gain = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, effects.getReference (0));
                track->pluginList.insertPlugin (gain, 1, nullptr);
                waitForPlugin (*gain);
                std::cout << "effect: " << PluginHost::describe (*gain) << std::endl;
                out = folder.getChildFile ("plugin_synth_gain.wav");
                std::cout << out.getFileName() << (te::Renderer::renderToFile (*edit, out, false) ? " rendered" : " FAILED") << std::endl;

                // Gain to 1.5 (normalised 0.75), then save the song
                turnKnob (*gain, "Gain", 0.75f);
                out = folder.getChildFile ("plugin_knob.wav");
                std::cout << out.getFileName() << (te::Renderer::renderToFile (*edit, out, false) ? " rendered" : " FAILED") << std::endl;
                te::EditFileOperations (*edit).save (true, true, false);
            }
            {
                // Reopen: the plugin settings come back from the song
                auto edit = te::loadEditFromFile (engine, editFile);
                for (auto* p : te::getAllPlugins (*edit, false))
                    waitForPlugin (*p);
                auto out = folder.getChildFile ("plugin_reload.wav");
                std::cout << out.getFileName() << (te::Renderer::renderToFile (*edit, out, false) ? " rendered" : " FAILED") << std::endl;
            }
            {
                // A song made on another computer: the plugin is not installed here
                auto text = editFile.loadFileAsString();
                text = text.replace (instruments.getReference (0).fileOrIdentifier, "/nowhere/Missing Synth.vst3")
                           .replace (instruments.getReference (0).name, "Missing Synth")
                           .replace (juce::String::toHexString (instruments.getReference (0).uniqueId), "1234abcd")
                           .replace (juce::String::toHexString (instruments.getReference (0).deprecatedUid), "4321dcba");
                auto missingFile = folder.getChildFile ("plugins_missing.tracktionedit");
                missingFile.replaceWithText (text);
                auto edit = te::loadEditFromFile (engine, missingFile);
                auto* track = te::getAudioTracks (*edit)[0];
                for (auto* p : track->pluginList.getPlugins())
                {
                    waitForPlugin (*p);
                    if (PluginHost::isPlugin (p))
                        std::cout << "missing test: " << PluginHost::describe (*p) << "  flagged instrument "
                                  << (int) (bool) p->state.getProperty ("gpsInstrument", false) << std::endl;
                }
                auto out = folder.getChildFile ("plugin_missing.wav");
                const auto ok = te::Renderer::renderToFile (*edit, out, false);
                std::cout << "missing test: song opened and played without the plugin (" << (ok ? "rendered" : "silent, as expected") << ")" << std::endl;
            }
            PluginHost::releaseScanner();
        }
    }

    namespace
    {
        void mixerTests (te::Engine& engine, const juce::File& folder)
        {
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "mix_*.wav"))
                f.deleteFile();

            auto editFile = folder.getChildFile ("mixer.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            Mixing::prepareSong (*edit);
            std::cout << "mixer: song tracks " << Mixing::getSongTracks (*edit).size()
                      << ", all tracks " << te::getAudioTracks (*edit).size() << std::endl;

            auto organ = edit->getPluginCache().createNewPlugin (OrganPlugin::xmlTypeName, {});
            track->pluginList.insertPlugin (organ, 0, nullptr);
            auto clip = track->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (4.0)), nullptr);
            addChord (clip->getSequence(), { 60, 64, 67 }, 0.0, 0.5);     // short chord, then silence

            auto render = [&] (const char* name)
            {
                auto out = folder.getChildFile (name);
                std::cout << out.getFileName() << (te::Renderer::renderToFile (*edit, out, false) ? " rendered" : " FAILED") << std::endl;
            };

            render ("mix_dry.wav");
            Mixing::setSendDb (*track, Mixing::reverbBus, 0.0f);
            std::cout << "  send now " << Mixing::getSendDb (*track, Mixing::reverbBus) << " dB" << std::endl;
            render ("mix_reverb.wav");
            Mixing::setSendDb (*track, Mixing::reverbBus, Mixing::sendOffDb);
            Mixing::setSendDb (*track, Mixing::delayBus, -3.0f);
            render ("mix_delay.wav");
            Mixing::setSendDb (*track, Mixing::delayBus, Mixing::sendOffDb);

            // Fader and pan
            track->getVolumePlugin()->setVolumeDb (-6.0f);
            track->getVolumePlugin()->setPan (-1.0f);
            render ("mix_fader_left.wav");
            track->getVolumePlugin()->setVolumeDb (0.0f);
            track->getVolumePlugin()->setPan (0.0f);

            // Every built-in effect can be created; EQ and compressor in the chain
            for (auto& b : Mixing::builtInEffects())
                std::cout << "  built-in " << b.name << (Mixing::createBuiltIn (*edit, b.type) != nullptr ? " ok" : " MISSING") << std::endl;
            for (auto* type : { te::EqualiserPlugin::xmlTypeName, te::CompressorPlugin::xmlTypeName })
                track->pluginList.insertPlugin (Mixing::createBuiltIn (*edit, type), 1, nullptr);
            render ("mix_eq_comp.wav");

            // Master effect
            Mixing::addMasterEffect (*edit, Mixing::createBuiltIn (*edit, te::ReverbPlugin::xmlTypeName));
            std::cout << "  master effects " << Mixing::getMasterEffects (*edit).size() << std::endl;
        }
    }

    namespace
    {
        // A held organ chord: volume fades out over 4 s, pan sweeps left to right,
        // and an EQ setting changes half way through
        void automationTests (te::Engine& engine, const juce::File& folder)
        {
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "auto_*.wav"))
                f.deleteFile();

            auto editFile = folder.getChildFile ("automation.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            Mixing::prepareSong (*edit);

            track->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (OrganPlugin::xmlTypeName, {}), 0, nullptr);
            auto clip = track->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (4.0)), nullptr);
            addChord (clip->getSequence(), { 60, 64, 67 }, 0.0, 6.0);

            auto* vol = Automation::resolve (*track, "vol");
            auto& vc = vol->getCurve();
            vc.addPoint (te::TimePosition::fromSeconds (0.5), te::decibelsToVolumeFaderPosition (0.0f), 0.0f, nullptr);
            vc.addPoint (te::TimePosition::fromSeconds (3.5), te::decibelsToVolumeFaderPosition (-30.0f), 0.0f, nullptr);
            std::cout << "automation: volume points " << vc.getNumPoints()
                      << ", at 2 s " << vol->valueToString (vc.getValueAt (te::TimePosition::fromSeconds (2.0), 0.0f)) << std::endl;

            auto render = [&] (const char* name)
            {
                auto out = folder.getChildFile (name);
                std::cout << out.getFileName() << (te::Renderer::renderToFile (*edit, out, false) ? " rendered" : " FAILED") << std::endl;
            };
            render ("auto_fade.wav");

            vc.clear (nullptr);
            auto* pan = Automation::resolve (*track, "pan");
            pan->getCurve().addPoint (te::TimePosition::fromSeconds (0.0), -1.0f, 0.0f, nullptr);
            pan->getCurve().addPoint (te::TimePosition::fromSeconds (4.0), 1.0f, 0.0f, nullptr);
            render ("auto_pan.wav");

            // A send that only opens in the second half
            pan->getCurve().clear (nullptr);
            if (auto* send = Automation::resolve (*track, "send0", true))
            {
                send->getCurve().addPoint (te::TimePosition::fromSeconds (1.9), 0.0f, 0.0f, nullptr);
                send->getCurve().addPoint (te::TimePosition::fromSeconds (2.0), te::decibelsToVolumeFaderPosition (0.0f), 0.0f, nullptr);
                std::cout << "  send automated: " << Automation::describe (*track, "send0") << std::endl;
            }
            std::cout << "  automated settings on the track: " << Automation::countAutomated (*track) << std::endl;

            // Saved and reloaded with the song
            te::EditFileOperations (*edit).save (true, true, false);
            auto reloaded = te::loadEditFromFile (engine, editFile);
            auto* t2 = te::getAudioTracks (*reloaded)[0];
            std::cout << "  after reopening: " << Automation::countAutomated (*t2) << " automated" << std::endl;
        }
    }

    namespace
    {
        // A short song (organ chord + piano notes, reverb on the organ), exported three ways, then frozen
        void exportTests (te::Engine& engine, const juce::File& folder)
        {
            auto out = folder.getChildFile ("exports");
            out.deleteRecursively();

            auto editFile = folder.getChildFile ("export.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->ensureNumberOfAudioTracks (3);
            Mixing::prepareSong (*edit);
            auto tracks = Mixing::getSongTracks (*edit);
            tracks[0]->setName ("Organ");
            tracks[1]->setName ("Keys");
            tracks[2]->setName ("Empty");

            tracks[0]->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (OrganPlugin::xmlTypeName, {}), 0, nullptr);
            tracks[1]->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (StudioKeysPlugin::xmlTypeName, {}), 0, nullptr);
            auto c0 = tracks[0]->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (4.0)), nullptr);
            addChord (c0->getSequence(), { 60, 64, 67 }, 0.0, 6.0);
            auto c1 = tracks[1]->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (4.0)), nullptr);
            for (int b = 0; b < 8; ++b)
                addChord (c1->getSequence(), { 72 + (b % 4) * 2 }, b, 0.5);
            Mixing::setSendDb (*tracks[0], Mixing::reverbBus, 0.0f);
            edit->getTransport().setLoopRange (te::TimeRange (te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0)));

            std::cout << "export: song length " << Exporter::songRange (*edit).getLength().inSeconds()
                      << " s, stem tracks " << Exporter::stemTracks (*edit).size() << std::endl;

            auto run = [&] (Exporter::What what, Exporter::Format format, const char* name, bool fx = true, bool loud = true)
            {
                Exporter::Options o;
                o.stemsWithSharedFx = fx;
                o.loudForSharing = loud;
                o.what = what;
                o.format = format;
                o.title = "Test Song";
                o.artist = "Test Choir";
                o.folder = out;
                bool done = false;
                Exporter::Job::Callbacks cb;
                cb.finished = [&] (juce::Result r, const juce::Array<juce::File>& files, const juce::StringArray& warnings)
                {
                    for (auto& w : warnings)
                        std::cout << "  WARNING: " << w << std::endl;
                    std::cout << "  " << name << ": " << (r.wasOk() ? "ok" : r.getErrorMessage());
                    for (auto& f : files)
                        std::cout << "  [" << f.getFileName() << " " << f.getSize() << " bytes]";
                    std::cout << std::endl;
                    done = true;
                };
                Exporter::Job job (*edit, o, cb);
                const auto t0 = juce::Time::getMillisecondCounter();
                job.start();
                while (! done && juce::Time::getMillisecondCounter() - t0 < 60000)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            };

            run (Exporter::What::mix, Exporter::Format::mp3High, "mix mp3");
            run (Exporter::What::mix, Exporter::Format::wav24, "mix wav24");
            run (Exporter::What::stems, Exporter::Format::wav24, "stems wav24");
            run (Exporter::What::loop, Exporter::Format::wav16, "loop wav16");
            if (juce::SystemStats::getEnvironmentVariable ("GPS_LEVELS", {}).isNotEmpty())
            {
                out = folder.getChildFile ("exports_dry");
                run (Exporter::What::stems, Exporter::Format::wav24, "stems without shared fx", false);
                run (Exporter::What::mix, Exporter::Format::wav24, "mix as mixed", true, false);
                tracks[0]->getVolumePlugin()->setVolumeDb (6.0f);
                tracks[0]->getVolumePlugin()->setVolumeDb (6.0f);
                Mixing::setSendDb (*tracks[0], Mixing::reverbBus, 6.0f);
                run (Exporter::What::stems, Exporter::Format::wav24, "stems too loud");
                tracks[0]->getVolumePlugin()->setVolumeDb (0.0f);
                Mixing::setSendDb (*tracks[0], Mixing::reverbBus, 0.0f);
                out = folder.getChildFile ("exports");
            }

            // Cancel half way
            {
                Exporter::Options o;
                o.what = Exporter::What::stems; o.format = Exporter::Format::mp3Small; o.title = "Cancelled"; o.folder = out;
                bool done = false;
                Exporter::Job::Callbacks cb;
                cb.finished = [&] (juce::Result r, const juce::Array<juce::File>&, const juce::StringArray&) { std::cout << "  cancel: " << r.getErrorMessage() << std::endl; done = true; };
                Exporter::Job job (*edit, o, cb);
                job.start();
                job.cancel();
                const auto t0 = juce::Time::getMillisecondCounter();
                while (! done && juce::Time::getMillisecondCounter() - t0 < 20000)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                std::cout << "  files named Cancelled left: " << out.findChildFiles (juce::File::findFiles, false, "Cancelled*").size() << std::endl;
            }

            // Freeze the organ track and render again: should sound the same
            te::EditFileOperations (*edit).save (true, true, false);
            const auto t0 = juce::Time::getMillisecondCounter();
            const auto r = tracks[0]->setFrozen (true, te::Track::individualFreeze);
            std::cout << "  freeze: " << (r.wasOk() ? juce::String ("ok") : r.getErrorMessage())
                      << " in " << (int) (juce::Time::getMillisecondCounter() - t0) << " ms, frozen "
                      << (int) tracks[0]->isFrozen (te::Track::individualFreeze) << std::endl;
            run (Exporter::What::mix, Exporter::Format::wav24, "mix after freeze");
            const auto r2 = tracks[0]->setFrozen (false, te::Track::individualFreeze);
            std::cout << "  unfreeze: " << (r2.wasOk() ? "ok" : r2.getErrorMessage()) << std::endl;
        }
    }

    namespace
    {
        void masteringTests (te::Engine& engine, const juce::File& folder)
        {
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "master_*.wav"))
                f.deleteFile();

            auto editFile = folder.getChildFile ("mastering.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->ensureNumberOfAudioTracks (2);
            Mixing::prepareSong (*edit);
            auto tracks = Mixing::getSongTracks (*edit);
            tracks[0]->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (OrganPlugin::xmlTypeName, {}), 0, nullptr);
            tracks[1]->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (StudioKeysPlugin::xmlTypeName, {}), 0, nullptr);
            auto c0 = tracks[0]->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (12.0)), nullptr);
            for (int b = 0; b < 24; b += 4)
                addChord (c0->getSequence(), { 48, 55, 60, 64, 67 }, b, 4.0);
            auto c1 = tracks[1]->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (12.0)), nullptr);
            for (int b = 0; b < 24; ++b)
                addChord (c1->getSequence(), { 72 + (b % 5) * 2 }, b, 0.5, 70 + (b % 4) * 15);
            edit->getMasterVolumePlugin()->setVolumeDb (0.0f);

            auto render = [&] (const char* name)
            {
                te::Renderer::Parameters p (*edit);
                p.time = Exporter::songRange (*edit);
                p.endAllowance = te::TimeDuration::fromSeconds (2.0);
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 32;
                p.useMasterPlugins = true;
                p.canRenderInMono = false;
                p.destFile = folder.getChildFile (name);
                p.destFile.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                handle.reset();
                const auto written = p.destFile;
                if (! written.existsAsFile())
                {
                    std::cout << "  " << name << ": FAILED to render" << std::endl;
                    return -100.0f;
                }
                // Measure with our own meter (compared with ffmpeg afterwards)
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (p.destFile));
                LoudnessMeter m; m.prepare (r->sampleRate, 60.0);
                juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                m.process (b.getReadPointer (0), b.getReadPointer (1), b.getNumSamples());
                std::cout << "  " << name << ": " << juce::String (m.getIntegrated(), 1) << " LUFS (our meter), peak "
                          << juce::String (juce::Decibels::gainToDecibels (b.getMagnitude (0, b.getNumSamples())), 2) << " dB" << std::endl;
                return m.getIntegrated();
            };

            std::cout << "mastering:" << std::endl;
            tracks[0]->setMute (true);
            render ("master_keys_off.wav");
            tracks[0]->setMute (false);
            render ("master_off.wav");

            auto* mp = MasterPlugin::addTo (*edit);
            mp->warmth = 0.0f; mp->clarity = 0.0f; mp->air = 0.0f; mp->glue = 0.0f; mp->width = 1.0f; mp->push = 0.0f; mp->lowCut = false;
            render ("master_flat.wav");                       // should match "off" (no added delay)
            tracks[0]->setMute (true);
            render ("master_keys_flat.wav");
            tracks[0]->setMute (false);

            mp->push = 18.0f;
            render ("master_push18.wav");                     // peaks must stay under -1 dB

            mp->applyPreset (MasterPlugin::presets()[1]);     // Uptempo praise
            mp->push = 0.0f;
            // What "Set loudness" does: measure, adjust Push, again
            for (int pass = 0; pass < 3; ++pass)
            {
                const auto measured = render ("master_auto.wav");
                const auto diff = mp->targetLufs.get() - measured;
                std::cout << "    pass " << pass + 1 << ": aim " << mp->targetLufs.get() << ", off by " << juce::String (diff, 2) << " dB" << std::endl;
                if (std::abs (diff) <= 0.4f) break;
                mp->push = juce::jlimit (-12.0f, 18.0f, mp->push.get() + diff);
            }

            te::EditFileOperations (*edit).save (true, true, false);
            auto reloaded = te::loadEditFromFile (engine, editFile);
            if (auto* m2 = MasterPlugin::findIn (*reloaded))
                std::cout << "  after reopening: preset " << m2->presetName.get() << ", push " << juce::String (m2->push.get(), 1) << " dB" << std::endl;
        }
    }

    namespace
    {
        // A sung line that is a little out of tune (A major), through vocal tuning
        void vocalTuneTests (te::Engine& engine, const juce::File& folder, const juce::File& voice)
        {
            std::cout << "vocal tuning:" << std::endl;
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "tune_*.wav"))
                f.deleteFile();

            auto editFile = folder.getChildFile ("tune.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);      // so the voice file is found next to it
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            auto copy = folder.getChildFile ("tune_source.wav");
            voice.copyFileTo (copy);
            track->insertWaveClip ("voice", copy, { { te::TimePosition(), te::TimePosition::fromSeconds (3.35) }, {} }, false);

            auto render = [&] (const char* name)
            {
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (3.35) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = folder.getChildFile (name);
                p.destFile.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                std::cout << "  " << name << (p.destFile.existsAsFile() ? " rendered" : " FAILED") << std::endl;
            };

            render ("tune_off.wav");
            auto p = edit->getPluginCache().createNewPlugin (VocalTunePlugin::xmlTypeName, {});
            track->pluginList.insertPlugin (p, 0, nullptr);
            auto* vt = dynamic_cast<VocalTunePlugin*> (p.get());
            vt->keyOverride = 9;          // A major
            vt->minorOverride = false;
            vt->scaleMode = 0;
            vt->strength = 1.0f;
            vt->speedMs = 25.0f;
            vt->range = 1;
            std::cout << "  key " << vt->describeKey() << ", latency " << juce::String (vt->getLatencySeconds() * 1000.0, 1) << " ms" << std::endl;
            render ("tune_on.wav");
            vt->speedMs = 200.0f;
            vt->strength = 0.5f;
            render ("tune_gentle.wav");
        }
    }

    //==========================================================================
    //  Step 18: loops follow the tempo, and My Sounds play
    //==========================================================================
    namespace
    {
        void writeClickLoop (const juce::File& f, double bpm, int beats, double sr = 44100.0)
        {
            const auto len = (int) std::round (beats * 60.0 / bpm * sr);
            juce::AudioBuffer<float> b (2, len);
            b.clear();
            for (int beat = 0; beat < beats; ++beat)
            {
                const int start = (int) std::round (beat * 60.0 / bpm * sr);
                const double freq = beat % 4 == 0 ? 1760.0 : 880.0;
                for (int i = 0; i < (int) (0.03 * sr) && start + i < len; ++i)
                {
                    const auto v = (float) (0.8 * std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / sr) * std::exp (-i / (0.008 * sr)));
                    b.setSample (0, start + i, v);
                    b.setSample (1, start + i, v);
                }
            }
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, (int) (2), 24).release());
            w->writeFromAudioSampleBuffer (b, 0, len);
        }

        void writeTone (const juce::File& f, double freq, double seconds, double sr = 44100.0)
        {
            const auto len = (int) (seconds * sr);
            juce::AudioBuffer<float> b (1, len);
            for (int i = 0; i < len; ++i)
            {
                const auto t = i / sr;
                double v = 0.0;
                for (int h = 1; h <= 4; ++h) v += std::sin (2.0 * juce::MathConstants<double>::pi * freq * h * t) / h;
                b.setSample (0, i, (float) (0.3 * v * std::min (1.0, t * 50.0) * std::exp (-t * 0.8)));
            }
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, (int) (1), 24).release());
            w->writeFromAudioSampleBuffer (b, 0, len);
        }

        // Times (seconds) where the sound jumps up from silence
        std::vector<double> onsets (const juce::File& f)
        {
            std::vector<double> out;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr) return out;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            const int hop = 64;
            bool quiet = true;
            int quietRun = 0;
            for (int i = 0; i + hop < b.getNumSamples(); i += hop)
            {
                const auto m = b.getMagnitude (0, i, hop);
                if (quiet && m > 0.1f) { out.push_back ((i + b.getNumSamples() * 0) / r->sampleRate); quiet = false; quietRun = 0; }
                else if (! quiet) { quietRun = m < 0.02f ? quietRun + 1 : 0; if (quietRun > 40) quiet = true; }
            }
            return out;
        }

        void loopTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "loops:" << std::endl;

            // Names
            auto nameCheck = [] (const char* n, double bpm, int root)
            {
                const auto t = Loops::tempoFromName (n);
                const auto r = Loops::rootFromName (n);
                const bool ok = (juce::exactlyEqual (bpm, 0.0) ? ! t.has_value() : (t.has_value() && std::abs (*t - bpm) < 0.01)) && r == root;
                std::cout << "  name \"" << n << "\": " << (t ? juce::String (*t) : juce::String ("?")) << " BPM, root " << r
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            };
            nameCheck ("Shaker Loop 96bpm", 96.0, -1);
            nameCheck ("Gospel_Guitar_Riff_G_88_BPM", 88.0, 7);
            nameCheck ("Organ swell Ebm 72", 72.0, 3);
            nameCheck ("Clap loop", 0.0, -1);
            nameCheck ("Bass_F#min_100bpm", 100.0, 6);

            // A 2-bar click loop at 90 BPM, played in a song at 120 BPM, repeated twice
            const auto src = folder.getChildFile ("loop_clicks_90bpm.wav");
            writeClickLoop (src, 90.0, 8);
            auto editFile = folder.getChildFile ("loops.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->tempoSequence.getTempos()[0]->setBpm (120.0);
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];

            const auto g = Loops::guess (engine, src, 120.0, 4, true);
            std::cout << "  guess: " << g.bpm << " BPM, " << g.beats << " beats (" << g.how << ")"
                      << (std::abs (g.bpm - 90.0) < 0.1 && std::abs (g.beats - 8.0) < 0.01 ? "  ok" : "  FAILED") << std::endl;

            // Length only (no tempo in the name): 5.33 s in a 120 BPM song -> 2 bars at 90
            const auto plain = folder.getChildFile ("loop_plain.wav");
            src.copyFileTo (plain);
            const auto g2 = Loops::guess (engine, plain, 100.0, 4, true);
            std::cout << "  guess from length: " << g2.bpm << " BPM, " << g2.beats << " beats"
                      << (std::abs (g2.bpm - 90.0) < 0.1 ? "  ok" : "  FAILED") << std::endl;

            const te::ClipPosition pos { { te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (0.5 + 16.0 / 3.0) }, {} };
            auto clip = track->insertWaveClip ("loop", src, pos, false);
            const bool followed = Loops::follow (*clip, g, 2);
            std::cout << "  follow: " << (followed ? "yes" : "no") << ", clip " << juce::String (clip->getPosition().getLength().inSeconds(), 3)
                      << " s (want 8.000)" << (std::abs (clip->getPosition().getLength().inSeconds() - 8.0) < 0.01 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  " << Loops::describe (*clip) << std::endl;
            std::cout << "  start " << clip->getPosition().getStart().inSeconds() << " offset " << clip->getPosition().getOffset().inSeconds()
                      << " loop " << clip->getLoopRange().getStart().inSeconds() << ".." << clip->getLoopRange().getEnd().inSeconds()
                      << " file " << clip->getOriginalFile().getFileName() << std::endl;

            auto renderTo = [&] (const juce::File& out, double seconds)
            {
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = out;
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string> r)
                {
                    if (! r) std::cout << "  render error: " << r.error() << std::endl;
                    finished = true;
                });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            };

            const auto out = folder.getChildFile ("loop_follow_120.wav");
            renderTo (out, 9.0);
            auto inClip = [&] (std::vector<double> o)
            {
                // Onsets inside the clip (a stretched click can start a hair before the end)
                const auto end = clip->getPosition().getEnd().inSeconds() - 0.02;
                o.erase (std::remove_if (o.begin(), o.end(), [end] (double t) { return t > end; }), o.end());
                return o;
            };
            auto on = inClip (onsets (out));
            double worst = 0.0;
            for (size_t i = 0; i < on.size(); ++i)
                worst = std::max (worst, std::abs (on[i] - (0.5 + 0.5 * (double) i)));
            std::cout << "  played at 120: " << on.size() << " clicks (want 16), worst timing error "
                      << juce::String (worst * 1000.0, 1) << " ms" << (on.size() == 16 && worst < 0.015 ? "  ok" : "  FAILED") << std::endl;

            // Tempo change: the loop keeps following
            edit->tempoSequence.getTempos()[0]->setBpm (100.0);
            const auto remade = Loops::refreshAll (*edit);
            std::cout << "  tempo changed to 100: " << remade << " loop remade, clip " << juce::String (clip->getPosition().getLength().inSeconds(), 3)
                      << " s (want 9.600)" << (remade == 1 && std::abs (clip->getPosition().getLength().inSeconds() - 9.6) < 0.01 ? "  ok" : "  FAILED") << std::endl;
            const auto out2 = folder.getChildFile ("loop_follow_100.wav");
            renderTo (out2, 11.0);
            on = inClip (onsets (out2));
            worst = 0.0;
            const auto start100 = clip->getPosition().getStart().inSeconds();      // the clip stays on its beat: 0.6 s
            for (size_t i = 0; i < on.size(); ++i)
                worst = std::max (worst, std::abs (on[i] - (start100 + 0.6 * (double) i)));
            std::cout << "  played at 100: " << on.size() << " clicks (want 16), worst timing error "
                      << juce::String (worst * 1000.0, 1) << " ms" << (on.size() == 16 && worst < 0.015 ? "  ok" : "  FAILED") << std::endl;

            // Key: a riff in G, in a song in Ab, follows the key (+1 semitone)
            {
                const auto riff = folder.getChildFile ("Riff G 100bpm.wav");
                {
                    const double sr = 44100.0;
                    const int len = (int) (2.4 * sr);
                    juce::AudioBuffer<float> b (1, len);
                    for (int i = 0; i < len; ++i)
                        b.setSample (0, i, (float) (0.4 * std::sin (2.0 * juce::MathConstants<double>::pi * 196.0 * i / sr)));
                    riff.deleteFile();
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (riff, sr, (int) (1), 24).release());
                    w->writeFromAudioSampleBuffer (b, 0, len);
                }
                edit->tempoSequence.getTempos()[0]->setBpm (100.0);
                edit->pitchSequence.getPitch (0)->setPitch (68);       // Ab
                edit->ensureNumberOfAudioTracks (2);
                auto* t2 = te::getAudioTracks (*edit)[1];
                auto rc = t2->insertWaveClip ("riff", riff, { { te::TimePosition(), te::TimePosition::fromSeconds (2.4) }, {} }, false);
                auto rg = Loops::guess (engine, riff, 100.0, 4, true);
                std::cout << "  riff: " << rg.bpm << " BPM, root " << rg.root << (rg.root == 7 ? "  ok" : "  FAILED") << std::endl;
                Loops::follow (*rc, rg, 1);
                Loops::setFollowKey (*rc, true);
                clip->setMuted (true);
                const auto keyOut = folder.getChildFile ("loop_key.wav");
                renderTo (keyOut, 2.4);
                clip->setMuted (false);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (keyOut));
                double freq = 0.0;
                if (r != nullptr)
                {
                    juce::AudioBuffer<float> b (1, 8192);
                    r->read (&b, 0, 8192, 22050, true, false);
                    int crossings = 0;
                    for (int i = 1; i < 8192; ++i)
                        if (b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f) ++crossings;
                    freq = crossings * r->sampleRate / 8192.0;
                }
                std::cout << "  follows the key: " << juce::String (freq, 1) << " Hz (want 207.7)"
                          << (std::abs (freq - 207.65) < 3.0 ? "  ok" : "  FAILED") << "  " << Loops::describe (*rc) << std::endl;
                rc->removeFromParent();
            }

            // Stop following: back to 90 BPM, played once
            Loops::stopFollowing (*clip);
            std::cout << "  stop following: clip " << juce::String (clip->getPosition().getLength().inSeconds(), 3) << " s (want 5.333)"
                      << (std::abs (clip->getPosition().getLength().inSeconds() - 16.0 / 3.0) < 0.01 ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  Step 12: de-esser and vocal chains
        //======================================================================
        double bandDb (const juce::File& f, double fromSec, double toSec, double lowHz, double highHz)
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr) return -200.0;
            const int a = (int) (fromSec * r->sampleRate), n = (int) ((toSec - fromSec) * r->sampleRate);
            juce::AudioBuffer<float> b (1, a + n);
            r->read (&b, 0, a + n, 0, true, false);
            juce::IIRFilter hp1, hp2, lp1, lp2;
            hp1.setCoefficients (juce::IIRCoefficients::makeHighPass (r->sampleRate, lowHz));
            hp2.setCoefficients (juce::IIRCoefficients::makeHighPass (r->sampleRate, lowHz));
            lp1.setCoefficients (juce::IIRCoefficients::makeLowPass (r->sampleRate, highHz));
            lp2.setCoefficients (juce::IIRCoefficients::makeLowPass (r->sampleRate, highHz));
            auto* d = b.getWritePointer (0);
            hp1.processSamples (d, a + n); hp2.processSamples (d, a + n);
            lp1.processSamples (d, a + n); lp2.processSamples (d, a + n);
            double sum = 0.0;
            for (int i = a; i < a + n; ++i) sum += d[i] * d[i];
            return 10.0 * std::log10 (sum / juce::jmax (1, n) + 1.0e-20);
        }

        void deEsserTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "de-esser and vocal chain:" << std::endl;

            // A "voice": a vowel (200 Hz with harmonics), with a hissing "s" from 1.0 to 1.3 s
            const auto src = folder.getChildFile ("deess_source.wav");
            {
                const double sr = 44100.0;
                const int len = (int) (2.0 * sr);
                juce::AudioBuffer<float> b (1, len);
                juce::Random rnd (7);
                juce::IIRFilter hp1, hp2;
                hp1.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5500.0));
                hp2.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5500.0));
                for (int i = 0; i < len; ++i)
                {
                    const auto t = i / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 12; ++h) v += std::sin (2.0 * juce::MathConstants<double>::pi * 200.0 * h * t) / (h * h);
                    float hiss = (rnd.nextFloat() * 2.0f - 1.0f);
                    hiss = hp2.processSingleSampleRaw (hp1.processSingleSampleRaw (hiss));
                    const bool s = t >= 1.0 && t < 1.3;
                    b.setSample (0, i, (float) (0.3 * v) + (s ? 0.6f * hiss : 0.0f));
                }
                src.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, (int) (1), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            }

            auto editFile = folder.getChildFile ("deess.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            track->insertWaveClip ("voice", src, { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);

            auto renderTo = [&] (const juce::File& out)
            {
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (2.0) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = out;
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            };

            const auto dry = folder.getChildFile ("deess_off.wav");
            renderTo (dry);

            auto p = edit->getPluginCache().createNewPlugin (DeEsserPlugin::xmlTypeName, {});
            track->pluginList.insertPlugin (p, 0, nullptr);
            auto* de = dynamic_cast<DeEsserPlugin*> (p.get());
            Mixing::applyPreset (*p, "Lead vocal: any voice");
            const auto wet = folder.getChildFile ("deess_on.wav");
            renderTo (wet);

            const auto sBefore = bandDb (dry, 1.05, 1.25, 6000.0, 16000.0), sAfter = bandDb (wet, 1.05, 1.25, 6000.0, 16000.0);
            const auto vBefore = bandDb (dry, 0.3, 0.9, 80.0, 3000.0),      vAfter = bandDb (wet, 0.3, 0.9, 80.0, 3000.0);
            const auto sBody   = bandDb (wet, 1.05, 1.25, 80.0, 3000.0) - bandDb (dry, 1.05, 1.25, 80.0, 3000.0);
            std::cout << "  the S: " << juce::String (sAfter - sBefore, 1) << " dB (want -5 or less)"
                      << (sAfter - sBefore <= -5.0 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  the vowel: " << juce::String (vAfter - vBefore, 2) << " dB (want about 0)"
                      << (std::abs (vAfter - vBefore) < 0.5 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  the voice under the S: " << juce::String (sBody, 2) << " dB (want about 0)"
                      << (std::abs (sBody) < 0.5 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  most turned down: " << juce::String (de->getMaxReductionDb(), 1) << " dB (range 8)" << std::endl;

            // Vocal chain: the three effects in order, with the sends
            track->pluginList.getPlugins()[0]->deleteFromParent();
            const bool ok = Mixing::applyVocalChain (*track, 0);
            juce::StringArray names;
            for (auto* q : track->pluginList.getPlugins())
                if (! Mixing::isMixerPlugin (*q))
                    names.add (q->getName());
            std::cout << "  chain \"" << Mixing::currentVocalChain (*track) << "\": " << names.joinIntoString (", ")
                      << ", reverb send " << Mixing::getSendDb (*track, Mixing::reverbBus) << " dB"
                      << (ok && names.size() == 4 ? "  ok" : "  FAILED") << std::endl;
            Mixing::applyVocalChain (*track, 4);    // choir: replaces it, no second set
            int count = 0;
            for (auto* q : track->pluginList.getPlugins())
                if (! Mixing::isMixerPlugin (*q)) ++count;
            std::cout << "  changed to \"" << Mixing::currentVocalChain (*track) << "\": " << count << " effects, delay send "
                      << Mixing::getSendDb (*track, Mixing::delayBus) << " dB" << (count == 4 ? "  ok" : "  FAILED") << std::endl;
            const auto chainOut = folder.getChildFile ("deess_chain.wav");
            renderTo (chainOut);
            std::cout << "  chain renders: " << juce::String (bandDb (chainOut, 0.3, 0.9, 80.0, 3000.0), 1) << " dB in the voice band" << std::endl;
            Mixing::removeVocalChain (*track);
            std::cout << "  removed: " << (Mixing::currentVocalChain (*track).isEmpty() ? "ok" : "FAILED") << std::endl;
        }

        //======================================================================
        //  Plan Step 13: timing correction
        //======================================================================
        void timingTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "timing correction:" << std::endl;
            const double sr = 44100.0, bpm = 120.0, eighth = 0.25;
            const double offsMs[] = { 30, -25, 18, -35, 40, 0, -15, 22, 0, 28, -20, 12, -30, 35, 0, -10 };
            const int count = (int) std::size (offsMs);
            std::vector<double> actual;

            const auto src = folder.getChildFile ("timing_source.wav");
            {
                const int len = (int) ((1.0 + count * eighth + 1.0) * sr);
                juce::AudioBuffer<float> b (1, len);
                b.clear();
                for (int k = 0; k < count; ++k)
                {
                    const double start = 1.0 + k * eighth + offsMs[k] / 1000.0;
                    actual.push_back (start);
                    const double f0 = k % 3 == 0 ? 220.0 : (k % 3 == 1 ? 247.0 : 196.0);
                    const int s0 = (int) (start * sr);
                    for (int i = 0; i < (int) (0.2 * sr) && s0 + i < len; ++i)
                    {
                        const double t = i / sr;
                        double v = 0.0;
                        for (int h = 1; h <= 8; ++h) v += std::sin (2.0 * juce::MathConstants<double>::pi * f0 * h * t) / h;
                        const double env = std::min (1.0, t / 0.008) * std::exp (-t * 6.0) * std::min (1.0, (0.2 - t) / 0.04);
                        b.addSample (0, s0 + i, (float) (0.25 * v * env));
                    }
                }
                src.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, (int) (1), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            }

            auto compare = [&] (const std::vector<double>& found, const std::vector<double>& want, double& worst)
            {
                int matched = 0;
                worst = 0.0;
                for (auto w : want)
                {
                    double best = 1.0e9;
                    for (auto f : found) best = std::min (best, std::abs (f - w));
                    if (best < 0.03) { ++matched; worst = std::max (worst, best); }
                }
                return matched;
            };

            const auto found = Timing::findNoteStarts (src, 1);
            if (juce::SystemStats::getEnvironmentVariable ("GPS_TIMING_DEBUG", {}).isNotEmpty())
            {
                std::cout << "  actual:";
                for (auto t : actual) std::cout << " " << juce::String (t, 3);
                std::cout << std::endl << "  found: ";
                for (auto t : found) std::cout << " " << juce::String (t, 3);
                std::cout << std::endl;
            }
            double worst = 0.0;
            const auto matched = compare (found, actual, worst);
            std::cout << "  note starts found: " << found.size() << " (want " << count << "), matched " << matched
                      << ", worst " << juce::String (worst * 1000.0, 1) << " ms"
                      << (matched == count && (int) found.size() == count && worst < 0.006 ? "  ok" : "  FAILED") << std::endl;

            auto editFile = folder.getChildFile ("timing.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->tempoSequence.getTempos()[0]->setBpm (bpm);
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            const auto lenSec = (1.0 + count * eighth + 1.0);
            auto clip = track->insertWaveClip ("voice", src, { { te::TimePosition(), te::TimePosition::fromSeconds (lenSec) }, {} }, false);

            auto check = [&] (float strength, const char* name)
            {
                Timing::Settings s;
                s.gridBeats = 0.5;          // 1/8 at 120 BPM = 0.25 s
                s.strength = strength;
                s.toleranceMs = 0.0;
                juce::String problem;
                if (juce::SystemStats::getEnvironmentVariable ("GPS_TIMING_DEBUG", {}).isNotEmpty())
                {
                    std::cout << "  plan:";
                    for (auto& nn : Timing::analyse (*clip, s).notes)
                        std::cout << " " << juce::String (nn.sourceSec, 3) << ">" << juce::String (nn.newSourceSec, 3) << (nn.moves ? "" : "(stay)");
                    std::cout << std::endl;
                }
                const bool ok = Timing::apply (*clip, s, problem);
                // Measure where each note now starts: the biggest jump in loudness near where it should be
                std::vector<double> now;
                {
                    juce::AudioFormatManager fm2; fm2.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> rr (fm2.createReaderFor (clip->getOriginalFile()));
                    juce::AudioBuffer<float> bb (1, (int) rr->lengthInSamples);
                    rr->read (&bb, 0, (int) rr->lengthInSamples, 0, true, false);
                    auto energy = [&] (int at) { double e = 1.0e-9; for (int j = 0; j < 64; ++j) e += bb.getSample (0, at + j) * bb.getSample (0, at + j); return e; };
                    for (int k = 0; k < count; ++k)
                    {
                        const double w0 = actual[(size_t) k] + (1.0 + k * eighth - actual[(size_t) k]) * strength;
                        double best = 0.0; int at = 0;
                        for (int i = (int) ((w0 - 0.045) * sr); i < (int) ((w0 + 0.045) * sr); i += 16)
                        {
                            const auto rise = energy (i) / energy (i - 64);
                            if (rise > best) { best = rise; at = i; }
                        }
                        now.push_back (at / sr);
                    }
                }
                std::vector<double> want;
                for (int k = 0; k < count; ++k)
                    want.push_back (actual[(size_t) k] + (1.0 + k * eighth - actual[(size_t) k]) * strength);
                double w = 0.0;
                const auto m = compare (now, want, w);
                if (juce::SystemStats::getEnvironmentVariable ("GPS_TIMING_DEBUG", {}).isNotEmpty())
                {
                    std::cout << "  want:";
                    for (auto t : want) std::cout << " " << juce::String (t, 3);
                    std::cout << std::endl << "  got: ";
                    for (auto t : now) std::cout << " " << juce::String (t, 3);
                    std::cout << std::endl;
                }
                std::cout << "  " << name << ": " << (ok ? "applied" : problem) << ", " << m << " of " << count
                          << " where they should be, worst " << juce::String (w * 1000.0, 1) << " ms"
                          << (ok && m == count && w < 0.006 ? "  ok" : "  FAILED") << std::endl;
            };
            check (1.0f, "strength 100 % (on the grid)");
            check (0.5f, "strength 50 % (half way)");

            // Length unchanged, sound unchanged between note starts (level of the 1st note)
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> a (fm.createReaderFor (src)), b (fm.createReaderFor (clip->getOriginalFile()));
            std::cout << "  length kept: " << (a != nullptr && b != nullptr && a->lengthInSamples == b->lengthInSamples ? "ok" : "FAILED") << std::endl;

            Timing::remove (*clip);
            std::cout << "  removed: " << (clip->getOriginalFile() == src && ! Timing::isCorrected (*clip) ? "ok" : "FAILED") << std::endl;

            // A clip played faster is refused with a clear reason
            clip->setSpeedRatio (1.5);
            const auto refused = Timing::analyse (*clip, {});
            std::cout << "  sped-up clip refused: " << (! refused.ok && refused.problem.isNotEmpty() ? "ok" : "FAILED") << std::endl;
        }


        //======================================================================
        //  Plan Step 19: harmony generator and choir stacks
        //======================================================================
        //======================================================================
        //  1.20: repeat a section, instruments out of Documents, backups
        //======================================================================
        void safetyTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "repeat a section, instrument folder, backups:" << std::endl;
            // 1. Repeat the chorus: everything in it is played again, the rest moves later
            {
                auto editFile = folder.getChildFile ("repeat.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);
                auto& ts = edit->tempoSequence;
                ts.getTempos()[0]->setBpm (90.0);
                auto T = [&] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };
                auto B = [&] (te::TimePosition t) { return ts.toBeats (t).inBeats(); };
                auto* arr = edit->getArrangerTrack();
                arr->insertNewClip (te::TrackItem::Type::arranger, "Verse", te::TimeRange (T (0), T (32)), nullptr);
                auto chorusClip = arr->insertNewClip (te::TrackItem::Type::arranger, "Chorus", te::TimeRange (T (32), T (64)), nullptr);
                arr->insertNewClip (te::TrackItem::Type::arranger, "Outro", te::TimeRange (T (64), T (80)), nullptr);
                auto chordOf = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
                ChordTrack::add (*edit, chordOf (0, ""), 0, 32);
                for (int i = 0; i < 8; ++i) ChordTrack::add (*edit, chordOf (i % 2 == 0 ? 5 : 7, ""), 32 + i * 4, 4);
                ChordTrack::add (*edit, chordOf (0, ""), 64, 16);
                KeyChanges::add (*edit, Theory::Key { 0, false }, 40.0, 2, false);
                edit->ensureNumberOfAudioTracks (2);
                auto* band = te::getAudioTracks (*edit)[0];
                auto mclip = band->insertMIDIClip ("Band", te::TimeRange (T (0), T (80)), nullptr);
                for (double nb : { 1.0, 33.0, 45.0, 65.0 })
                    mclip->getSequence().addNote (60, te::BeatPosition::fromBeats (nb), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
                const auto wav = folder.getChildFile ("repeat_voice.wav");
                {
                    juce::AudioBuffer<float> b (1, 44100 * 6);
                    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.3f * std::sin (i * 0.0627f));
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (wav, 44100.0, 1, 24).release());
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
                auto* voice = te::getAudioTracks (*edit)[1];
                voice->insertWaveClip ("Lead", wav, { { T (36), T (44) - T (36) }, te::TimeDuration() }, false);
                auto& vol = voice->getVolumePlugin()->volParam->getCurve();
                vol.addPoint (T (50), 0.4f, 0.0f, nullptr);

                edit->getUndoManager().beginNewTransaction();
                auto* copy = Arrange::repeatSection (*edit, *chorusClip);

                juce::String sections;
                for (auto* c : arr->getClips())
                    sections << c->getName() << " " << juce::roundToInt (B (c->getPosition().getStart())) << "-" << juce::roundToInt (B (c->getPosition().getEnd())) << ", ";
                juce::String notes;
                std::vector<double> nb;
                for (auto* c : band->getClips())
                    if (auto* m = dynamic_cast<te::MidiClip*> (c))
                        for (auto* n : m->getSequence().getNotes())
                        {
                            const auto at = B (m->getPosition().getStart()) + n->getStartBeat().inBeats() - m->getOffsetInBeats().inBeats();
                            if (at >= B (m->getPosition().getStart()) - 1.0e-6 && at < B (m->getPosition().getEnd()) - 1.0e-6)
                                nb.push_back (at);
                        }
                std::sort (nb.begin(), nb.end());
                for (auto x : nb) notes << juce::roundToInt (x) << " ";
                juce::String voices;
                for (auto* c : voice->getClips())
                    voices << juce::roundToInt (B (c->getPosition().getStart())) << "-" << juce::roundToInt (B (c->getPosition().getEnd())) << " ";
                int chordsInCopy = 0;
                for (auto& e : ChordTrack::getEvents (*edit))
                    if (e.start >= 64 - 1.0e-6 && e.start < 96 - 1.0e-6) ++chordsInCopy;
                juce::String keyBeats;
                for (auto& k : KeyChanges::get (*edit)) keyBeats << juce::roundToInt (k.beat) << " ";
                juce::String volBeats;
                for (int i = 0; i < vol.getNumPoints(); ++i) volBeats << juce::roundToInt (te::toBeats (vol.getPointPosition (i), ts).inBeats()) << " ";

                const bool ok = copy != nullptr && sections == "Verse 0-32, Chorus 32-64, Outro 96-112, Chorus 64-96, "
                                && notes.trim() == "1 33 45 65 77 97" && voices.trim() == "36-44 68-76" && chordsInCopy == 8
                                && keyBeats.trim() == "40 72" && volBeats.trim() == "50 82";
                std::cout << "  repeat the chorus: " << sections << "notes " << notes.trim() << ", voice " << voices.trim() << ", chords copied "
                          << chordsInCopy << ", key changes " << keyBeats.trim() << ", volume moves " << volBeats.trim() << (ok ? "  ok" : "  FAILED") << std::endl;

                edit->getUndoManager().undo();
                int sectionsAfterUndo = arr->getClips().size();
                std::cout << "  undo: " << sectionsAfterUndo << " sections, outro back at "
                          << juce::roundToInt (B (arr->getClips().getLast()->getPosition().getStart()))
                          << (sectionsAfterUndo == 3 ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Downloaded instruments live outside Documents; songs pointing at the old place still find them
            {
                const auto root = SfzFiles::Installer::getRootFolder();
                const auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
                const auto f = root.getChildFile ("Resolve Test").getChildFile ("Piano.sfz");
                f.getParentDirectory().createDirectory();
                f.replaceWithText ("<region> sample=x.wav\n");
                const auto oldPath = SfzFiles::Installer::getOldRootFolder().getChildFile ("Resolve Test").getChildFile ("Piano.sfz");
                const bool ok = ! root.isAChildOf (docs) && SfzFiles::resolve (oldPath) == f && ! oldPath.existsAsFile();
                std::cout << "  instruments now in " << root.getFullPathName() << " (not in Documents); an old song's path finds them"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
                f.getParentDirectory().deleteRecursively();
            }

            // 3. Backups: copies a song, then only what changed; a missing USB drive is reported; nothing deleted
            {
                const auto songs = folder.getChildFile ("backup_songs");
                const auto usb = folder.getChildFile ("backup_usb");
                songs.deleteRecursively(); usb.deleteRecursively();
                const auto song = songs.getChildFile ("a1b2c3d4-0000-1111");
                song.getChildFile ("Recordings").createDirectory();
                song.getChildFile ("song.json").replaceWithText ("{\"title\": \"Here I Am to Worship\"}");
                song.getChildFile ("project.tracktionedit").replaceWithText ("<EDIT/>");
                song.getChildFile ("Recordings/lead.wav").replaceWithText (juce::String::repeatedString ("x", 5000));
                const int missing = Backup::backupSong (song, usb);
                usb.createDirectory();
                const int first = Backup::backupSong (song, usb);
                const int again = Backup::backupSong (song, usb);
                juce::Thread::sleep (1100);
                song.getChildFile ("project.tracktionedit").replaceWithText ("<EDIT changed='1'/>");
                const int changed = Backup::backupSong (song, usb);
                song.getChildFile ("Recordings/lead.wav").deleteFile();
                Backup::backupSong (song, usb);
                const auto dest = Backup::destinationFor (usb, song);
                const bool kept = dest.getChildFile ("Recordings/lead.wav").existsAsFile()
                                  && dest.getChildFile ("project.tracktionedit").loadFileAsString().contains ("changed");
                std::cout << "  backup: USB not plugged in " << missing << "; first time " << first << " files, again " << again << ", after a change " << changed
                          << "; deleted on the laptop but kept in the backup: " << (kept ? "yes" : "no") << "; folder \"" << dest.getFileName() << "\""
                          << (missing == -1 && first == 3 && again == 0 && changed == 1 && kept && dest.getFileName() == "Here I Am to Worship (a1b2c3d4)" ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  How heavy a full song is (GPS_LOAD_REPORT=1; GPS_LOAD_SFZ=piano.sfz optional)
        //======================================================================
        void loadReport (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "full song load:" << std::endl;
            const double bpm = 75.0, sr = 44100.0;
            auto editFile = folder.getChildFile ("load.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->tempoSequence.getTempos()[0]->setBpm (bpm);
            auto& ts = edit->tempoSequence;
            auto chordOf = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            // Intro, Verse, Chorus, Verse, Chorus, Bridge, Chorus, Chorus: 8 bars each = 64 bars = 3:25 at 75 BPM
            const char* names[] = { "Intro", "Verse 1", "Chorus", "Verse 2", "Chorus", "Bridge", "Chorus", "Chorus" };
            for (int sct = 0; sct < 8; ++sct)
            {
                const double b0 = sct * 32.0;
                edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, names[sct],
                    te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (b0)), ts.toTime (te::BeatPosition::fromBeats (b0 + 32))), nullptr);
                if (juce::String (names[sct]).startsWith ("Verse"))
                    for (int rep = 0; rep < 2; ++rep)
                    {
                        const double b = b0 + rep * 16;
                        ChordTrack::add (*edit, chordOf (0, ""), b, 2); ChordTrack::add (*edit, chordOf (7, ""), b + 2, 2); ChordTrack::add (*edit, chordOf (2, "m"), b + 4, 4);
                        ChordTrack::add (*edit, chordOf (0, ""), b + 8, 2); ChordTrack::add (*edit, chordOf (7, ""), b + 10, 2); ChordTrack::add (*edit, chordOf (5, ""), b + 12, 4);
                    }
                else
                    for (int i = 0; i < 8; ++i) ChordTrack::add (*edit, chordOf (i % 4 == 0 ? 0 : i % 4 == 1 ? 7 : i % 4 == 2 ? 9 : 5, i % 4 == 2 ? "m" : ""), b0 + i * 4, 4);
            }
            Mixing::prepareSong (*edit);
            Backing::Settings set;
            for (int i = 0; i < (int) Backing::styles().size(); ++i)
                if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") set.style = i;
            for (auto& pl : set.players) pl = true;
            std::cout << "  band: " << Backing::apply (*edit, Theory::Key { 0, false }, 4.0, set).upToFirstOccurrenceOf ("\n", false, false) << std::endl;

            // The real piano if given
            const auto sfz = juce::SystemStats::getEnvironmentVariable ("GPS_LOAD_SFZ", {});
            if (sfz.isNotEmpty())
                if (auto* t = Backing::findTrackFor (*edit, Backing::keys))
                    StudioEngine::setSfzInstrument (*t, juce::File (sfz));

            // Three vocal tracks (lead and two harmonies), each with a vocal chain and the reverb send
            const double songSec = ts.toTime (te::BeatPosition::fromBeats (256)).inSeconds();
            const auto wav = folder.getChildFile ("load_vocal.wav");
            {
                juce::AudioBuffer<float> b (1, (int) (sr * songSec));
                double ph = 0.0;
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const double t = i / sr;
                    const bool sing = std::fmod (t, 4.0) < 3.2;
                    ph += juce::MathConstants<double>::twoPi * 220.0 * std::pow (2.0, 0.2 / 12.0 * std::sin (t * 31.4)) / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 6; ++h) v += std::sin (ph * h) / h;
                    b.setSample (0, i, sing ? (float) (0.2 * v) : 0.0f);
                }
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (wav, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            const int before = (int) te::getAudioTracks (*edit).size();
            edit->ensureNumberOfAudioTracks (before + 3);
            for (int v = 0; v < 3; ++v)
            {
                auto* t = te::getAudioTracks (*edit)[before + v];
                t->setName (v == 0 ? "Lead" : "Harmony " + juce::String (v));
                t->insertWaveClip ("Vocal", wav, { { te::TimePosition(), te::TimeDuration::fromSeconds (songSec) }, te::TimeDuration() }, false);
                Mixing::applyVocalChain (*t, 0);
                Mixing::setSendDb (*t, Mixing::reverbBus, -8.0f);
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            for (int i = 0; i < 3000; ++i)
            {
                bool loading = false;
                for (auto* t : te::getAudioTracks (*edit))
                    for (auto* pl : t->pluginList)
                        if (auto* smp = dynamic_cast<SamplerPlugin*> (pl)) loading = loading || smp->getStatus() == SamplerPlugin::Status::loading;
                if (! loading) break;
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            }

            int tracks = 0, plugins = 0;
            juce::String lineup;
            for (auto* t : te::getAudioTracks (*edit))
            {
                ++tracks;
                plugins += t->pluginList.size();
                if (auto* ip = StudioEngine::getInstrumentPlugin (*t)) lineup << t->getName() << " = " << ip->getName() << "; ";
            }
            std::cout << "  " << tracks << " tracks, " << plugins << " plugins: " << lineup << std::endl;

            const auto out = folder.getChildFile ("load_song.wav");
            out.deleteFile();
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            te::Renderer::renderToFile ("load", out, *edit, { te::TimePosition(), te::TimePosition::fromSeconds (songSec) }, te::toBitSet (te::getAllTracks (*edit)), true, false, {}, false);
            const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
            const double load = ms / (songSec * 1000.0) * 100.0;
            std::cout << "  " << juce::roundToInt (songSec) << " s of song rendered in " << juce::String (ms / 1000.0, 1) << " s on one core of this machine: "
                      << juce::String (load, 1) << " % of one core while playing" << std::endl;
            // Memory in use by samples
            std::cout << "  samples in memory: " << Sfz::Library::getInstance().getMemoryInUse() / (1024 * 1024) << " MB" << std::endl;
        }

        //======================================================================
        //  1.19: softer breaths between the sung lines
        //======================================================================
        void breathTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "softer breaths:" << std::endl;
            const double sr = 44100.0;
            const int n = (int) (sr * 12.0);
            juce::AudioBuffer<float> b (1, n);
            b.clear();
            juce::Random rnd (99);
            // The room: a little hiss everywhere
            for (int i = 0; i < n; ++i) b.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.0035f);
            // Sung lines: a voice-like tone with vibrato, soft edges
            const double notes[][2] = { { 0.5, 2.5 }, { 3.3, 5.3 }, { 6.1, 8.1 }, { 9.0, 11.0 } };
            for (auto& nt : notes)
            {
                double ph = 0.0;
                const int s0 = (int) (nt[0] * sr), s1 = (int) (nt[1] * sr);
                for (int i = s0; i < s1; ++i)
                {
                    const double t = (i - s0) / sr;
                    const double f = 220.0 * std::pow (2.0, 0.2 / 12.0 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * t));
                    ph += juce::MathConstants<double>::twoPi * f / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 5; ++h) v += std::sin (ph * h) / h;
                    const double edge = juce::jmin (1.0, juce::jmin ((i - s0) / (0.03 * sr), (s1 - i) / (0.03 * sr)));
                    b.addSample (0, i, (float) (0.25 * v * edge));
                }
            }
            // Breaths: airy noise between the lines, much quieter than the singing
            auto airy = [&] (double from, double to, float amp, double lowHz, double highHz)
            {
                const int s0 = (int) (from * sr), s1 = (int) (to * sr);
                const float a1 = (float) std::exp (-juce::MathConstants<double>::twoPi * highHz / sr);
                const float a2 = (float) std::exp (-juce::MathConstants<double>::twoPi * lowHz / sr);
                float l1 = 0.0f, l2 = 0.0f;
                for (int i = s0; i < s1; ++i)
                {
                    const float w = rnd.nextFloat() * 2.0f - 1.0f;
                    l1 = (1.0f - a1) * w + a1 * l1;           // under highHz
                    l2 = (1.0f - a2) * l1 + a2 * l2;          // under lowHz
                    const float band = l1 - l2;               // between lowHz and highHz
                    const double edge = std::sin (juce::MathConstants<double>::pi * (i - s0) / (double) (s1 - s0));
                    b.addSample (0, i, (float) (amp * band * edge));
                }
            };
            const double breaths[][2] = { { 2.70, 3.12 }, { 5.48, 5.90 }, { 8.30, 8.72 } };
            for (auto& br : breaths) airy (br[0], br[1], 0.10f, 400.0, 3000.0);
            airy (8.88, 8.985, 0.35f, 4500.0, 15000.0);      // an "s" right before the last line

            auto rmsDb = [&] (const juce::AudioBuffer<float>& x, double from, double to)
            {
                const int s0 = (int) (from * sr), cnt = (int) ((to - from) * sr);
                return juce::Decibels::gainToDecibels (x.getRMSLevel (0, s0, cnt), -200.0f);
            };
            const auto found = Breaths::find (b, sr);
            juce::AudioBuffer<float> after;
            after.makeCopyOf (b);
            const int count = Breaths::soften (after, sr, 10.0f);

            double breathDrop = 0.0;
            for (auto& br : breaths) breathDrop += (rmsDb (b, br[0] + 0.1, br[1] - 0.1) - rmsDb (after, br[0] + 0.1, br[1] - 0.1)) / 3.0;
            double singChange = 0.0, tailChange = 0.0;
            for (auto& nt : notes)
            {
                singChange = juce::jmax (singChange, (double) std::abs (rmsDb (b, nt[0] + 0.2, nt[1] - 0.2) - rmsDb (after, nt[0] + 0.2, nt[1] - 0.2)));
                tailChange = juce::jmax (tailChange, (double) std::abs (rmsDb (b, nt[1] - 0.03, nt[1]) - rmsDb (after, nt[1] - 0.03, nt[1])));
            }
            const auto sChange = std::abs (rmsDb (b, 8.89, 8.98) - rmsDb (after, 8.89, 8.98));
            const auto roomChange = std::abs (rmsDb (b, 11.3, 11.9) - rmsDb (after, 11.3, 11.9));
            std::cout << "  found " << found.size() << " breaths (3 taken), softened " << count << "; breaths " << juce::String (breathDrop, 1) << " dB softer (asked 10)"
                      << (found.size() == 3 && count == 3 && std::abs (breathDrop - 10.0) < 2.5 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  left alone: singing changed " << juce::String (singChange, 2) << " dB, the last 30 ms of each note " << juce::String (tailChange, 2)
                      << " dB, the \"s\" before a word " << juce::String (sChange, 2) << " dB, the quiet room " << juce::String (roomChange, 2) << " dB"
                      << (singChange < 0.2 && tailChange < 0.5 && sChange < 1.5 && roomChange < 0.5 ? "  ok" : "  FAILED") << std::endl;

            // A very soft, noisy sung note (laptop microphone in a noisy room) between two lines is singing, not a breath
            {
                juce::AudioBuffer<float> soft;
                soft.makeCopyOf (b);
                double ph = 0.0;
                const int s0 = (int) (5.45 * sr), s1 = (int) (5.95 * sr);
                for (int i = s0; i < s0 + (s1 - s0); ++i)
                {
                    soft.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.02f);              // loud room noise
                    ph += juce::MathConstants<double>::twoPi * 247.0 / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 4; ++h) v += std::sin (ph * h) / h;
                    soft.addSample (0, i, (float) (0.05 * v * std::sin (juce::MathConstants<double>::pi * (i - s0) / (double) (s1 - s0))));
                }
                juce::AudioBuffer<float> softAfter;
                softAfter.makeCopyOf (soft);
                Breaths::soften (softAfter, sr, 10.0f);
                const auto keep = std::abs (rmsDb (soft, 5.55, 5.85) - rmsDb (softAfter, 5.55, 5.85));
                std::cout << "  a very soft sung note in a noisy room is left alone (" << juce::String (keep, 2) << " dB change)"
                          << (keep < 0.5 ? "  ok" : "  FAILED") << std::endl;
            }

            // Singing with no breaths in it: nothing changes
            juce::AudioBuffer<float> clean (1, n);
            clean.clear();
            for (int i = 0; i < n; ++i) clean.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.0035f);
            for (auto& nt : notes)
                for (int i = (int) (nt[0] * sr); i < (int) (nt[1] * sr); ++i) clean.addSample (0, i, b.getSample (0, i));
            for (auto& br : breaths) for (int i = (int) (br[0] * sr); i < (int) (br[1] * sr); ++i) clean.setSample (0, i, (rnd.nextFloat() - 0.5f) * 0.0035f);
            std::cout << "  a recording without breaths: " << Breaths::find (clean, sr).size() << " found" << (Breaths::find (clean, sr).empty() ? "  ok" : "  FAILED") << std::endl;

            // On a clip in a song: a softened copy plays, "back" restores, noise reduction afterwards forgets it
            const auto wav = folder.getChildFile ("breaths_take.wav");
            wav.deleteFile();
            {
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (wav, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, n);
            }
            auto editFile = folder.getChildFile ("breaths.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (1);
            auto clipRef = te::getAudioTracks (*edit)[0]->insertWaveClip ("Vocal", wav, { { te::TimePosition(), te::TimeDuration::fromSeconds (12.0) }, te::TimeDuration() }, false);
            auto* wc = dynamic_cast<te::WaveAudioClip*> (clipRef.get());
            juce::String report;
            const bool ok = wc != nullptr && Breaths::apply (*wc, 10.0f, report);
            const auto playing = wc != nullptr ? wc->getOriginalFile() : juce::File();
            const bool softened = wc != nullptr && Breaths::isSoftened (*wc) && playing != wav && playing.getParentDirectory().getFileName() == "Breaths";
            if (wc != nullptr) Breaths::restore (*wc);
            const bool back = wc != nullptr && ! Breaths::isSoftened (*wc) && wc->getOriginalFile() == wav;
            bool forgotten = false;
            if (wc != nullptr)
            {
                juce::String r2;
                Breaths::apply (*wc, 6.0f, r2);
                Denoise::apply (*wc, 0.45f, r2);
                forgotten = ! Breaths::isSoftened (*wc);
            }
            std::cout << "  on a clip: softened copy plays (" << playing.getFileName() << "), back to the recording " << (back ? "yes" : "no")
                      << ", noise reduction afterwards starts again from the recording " << (forgotten ? "yes" : "no")
                      << (ok && softened && back && forgotten ? "  ok" : "  FAILED " + report) << std::endl;
        }

        //======================================================================
        //  1.18: the band plays like session players (smooth chords, own spaces, a human drummer)
        //======================================================================
        void bandQualityTests()
        {
            std::cout << "band like session players:" << std::endl;
            auto chordOf = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            std::vector<ChordTrack::Event> events;
            auto add = [&] (Theory::Chord c, double start, double len) { ChordTrack::Event e; e.chord = c; e.start = start; e.length = len; events.push_back (e); };
            for (int s = 0; s < 4; ++s)
            {
                const double b0 = s * 32.0;
                if (s % 2 == 0)
                    for (int rep = 0; rep < 2; ++rep)
                    {
                        const double b = b0 + rep * 16;
                        add (chordOf (0, ""), b, 2); add (chordOf (7, ""), b + 2, 2); add (chordOf (2, "m"), b + 4, 4);
                        add (chordOf (0, ""), b + 8, 2); add (chordOf (7, ""), b + 10, 2); add (chordOf (5, ""), b + 12, 4);
                    }
                else
                    for (int i = 0; i < 8; ++i) add (chordOf (i % 4 == 0 ? 0 : i % 4 == 1 ? 7 : i % 4 == 2 ? 9 : 5, i % 4 == 2 ? "m" : ""), b0 + i * 4, 4);
            }
            std::vector<Backing::SectionSpan> spans { { 0, 32, "Verse 1" }, { 32, 64, "Chorus" }, { 64, 96, "Verse 2" }, { 96, 128, "Chorus" } };
            int ballad = 0;
            for (int i = 0; i < (int) Backing::styles().size(); ++i)
                if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") ballad = i;

            Backing::Settings set;
            set.style = ballad;
            set.justMyChords();
            const auto parts = Backing::arrange (events, spans, Theory::Key { 0, false }, 4.0, set);
            auto jumpsAndMean = [&] (int player, int& jumps, double& mean)
            {
                std::map<int, std::vector<int>> perBar;
                double sum = 0; int n = 0;
                for (auto& pt : parts)
                    if (pt.player == player)
                        for (auto& note : pt.notes) { perBar[(int) (note.start / 4.0)].push_back (note.pitch); sum += note.pitch; ++n; }
                mean = n > 0 ? sum / n : 0.0;
                jumps = 0;
                int prevTop = -1;
                for (auto& [bar, ps] : perBar)
                {
                    const int top = *std::max_element (ps.begin(), ps.end());
                    if (prevTop >= 0 && std::abs (top - prevTop) > 7) ++jumps;
                    prevTop = top;
                }
            };
            int pj, oj; double pm, om;
            jumpsAndMean (Backing::keys, pj, pm);
            jumpsAndMean (Backing::organ, oj, om);
            std::cout << "  smooth chords (Worship ballad, just my chords): piano top note leaps " << pj << ", organ " << oj
                      << (pj == 0 && oj == 0 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  own spaces: organ pad around note " << juce::roundToInt (om) << ", piano (both hands) around " << juce::roundToInt (pm)
                      << (om >= 53 && om <= 62 ? "  ok" : "  FAILED") << std::endl;

            // The drummer: hi-hats and snare are not glued to the grid; the ballad snare sits behind the beat
            double snareLate = 0.0; int snares = 0, offGrid = 0, drumsN = 0;
            for (auto& pt : parts)
                if (pt.player == Backing::drums)
                    for (auto& note : pt.notes)
                    {
                        const double off = note.start * 4.0 - std::round (note.start * 4.0);
                        ++drumsN;
                        if (std::abs (off) > 0.004) ++offGrid;
                        if ((note.pitch == 38 || note.pitch == 37 || note.pitch == 40) && std::abs (off) < 0.3) { snareLate += off / 4.0; ++snares; }
                    }
            const double lateMs = snares > 0 ? snareLate / snares * 60000.0 / 75.0 : 0.0;
            std::cout << "  human drummer: " << (drumsN > 0 ? 100 * offGrid / drumsN : 0) << " % of hits off the exact grid, ballad snare (cross-stick) "
                      << juce::String (lateMs, 1) << " ms behind the beat at 75 BPM" << (offGrid * 2 > drumsN && lateMs > 5.0 && lateMs < 25.0 ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  The band's notes for a song like "Here I Am to Worship" (GPS_BAND_REPORT=folder): CSV for study
        //======================================================================
        void bandReport (te::Engine& engine, const juce::File& out)
        {
            auto editFile = out.getChildFile ("band.tracktionedit");
            auto edit = te::createEmptyEdit (engine, editFile);
            auto chordOf = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            // Verse: | C  G | Dm | C  G | F | x2 ; Chorus: | C | G | Am | F | x2
            std::vector<std::pair<double, double>> secs { { 0, 32 }, { 32, 64 }, { 64, 96 }, { 96, 128 } };
            const char* names[] = { "Verse 1", "Chorus", "Verse 2", "Chorus" };
            std::vector<ChordTrack::Event> events;
            auto add = [&] (Theory::Chord c, double start, double len) { ChordTrack::Event e; e.chord = c; e.start = start; e.length = len; events.push_back (e); };
            for (int s = 0; s < 4; ++s)
            {
                const double b0 = secs[(size_t) s].first;
                if (s % 2 == 0)
                    for (int rep = 0; rep < 2; ++rep)
                    {
                        const double b = b0 + rep * 16;
                        add (chordOf (0, ""), b, 2); add (chordOf (7, ""), b + 2, 2); add (chordOf (2, "m"), b + 4, 4);
                        add (chordOf (0, ""), b + 8, 2); add (chordOf (7, ""), b + 10, 2); add (chordOf (5, ""), b + 12, 4);
                    }
                else
                    for (int i = 0; i < 8; ++i) add (chordOf (i % 4 == 0 ? 0 : i % 4 == 1 ? 7 : i % 4 == 2 ? 9 : 5, i % 4 == 2 ? "m" : ""), b0 + i * 4, 4);
            }
            std::vector<Backing::SectionSpan> spans;
            for (int s = 0; s < 4; ++s) spans.push_back ({ secs[(size_t) s].first, secs[(size_t) s].second, names[s] });

            for (const auto& variant : { juce::String ("default"), juce::String ("justchords") })
                for (int st = 0; st < (int) Backing::styles().size(); ++st)
                {
                    const juce::String styleName = Backing::styles()[(size_t) st].name;
                    if (! (styleName.containsIgnoreCase ("ballad") || styleName.containsIgnoreCase ("praise"))) continue;
                    Backing::Settings set;
                    set.style = st;
                    if (variant == "justchords") set.justMyChords();
                    const auto parts = Backing::arrange (events, spans, Theory::Key { 0, false }, 4.0, set);
                    juce::String csv ("player,pitch,start,length,velocity\n");
                    for (const auto& part : parts)
                        for (const auto& n : part.notes)
                            csv << Backing::playerName (part.player) << "," << n.pitch << "," << n.start << "," << n.length << "," << n.velocity << "\n";
                    out.getChildFile ("band_" + styleName.replaceCharacters (" /()", "____") + "_" + variant + ".csv").replaceWithText (csv);
                    std::cout << "band report: " << styleName << " (" << variant << ")" << std::endl;
                }
            juce::ignoreUnused (edit);
        }

        //======================================================================
        //  1.16: one-click install of a free instrument (from a zip like GitHub makes)
        //======================================================================
        void sfzInstallTests (te::Engine&, const juce::File& folder)
        {
            std::cout << "installing a free instrument:" << std::endl;
            // A small instrument laid out like a GitHub download: one top folder "Name-master"
            const auto src = folder.getChildFile ("install_src").getChildFile ("TestPiano-master");
            src.getParentDirectory().deleteRecursively();
            src.getChildFile ("Samples").createDirectory();
            {
                juce::AudioBuffer<float> b (1, 22050);
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.4f * std::sin (i * 0.0627f));
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (src.getChildFile ("Samples/c4.wav").createOutputStream().release());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            }
            src.getChildFile ("Test Piano.sfz").replaceWithText ("<control> default_path=Samples/\n<region> sample=c4.wav pitch_keycenter=60\n");
            src.getChildFile ("Extra/Other Sound.sfz").create();
            src.getChildFile ("Extra/Other Sound.sfz").replaceWithText ("<region> sample=../Samples/c4.wav pitch_keycenter=60\n");

            const auto zip = folder.getChildFile ("TestPiano.zip");
            zip.deleteFile();
            {
                juce::ZipFile::Builder builder;
                for (const auto& f : src.findChildFiles (juce::File::findFiles, true))
                    builder.addFile (f, 6, "TestPiano-master/" + f.getRelativePathFrom (src).replaceCharacter ('\\', '/'));
                juce::FileOutputStream out (zip);
                builder.writeToStream (out, nullptr);
            }

            SfzFiles::FreeInstrument fi { "Test Piano", "", "", "", "", "https://example.invalid/x.zip", "Test Piano.sfz", "Test Piano (install test)", 1 };
            auto& inst = SfzFiles::Installer::getInstance();
            SfzFiles::Installer::getRootFolder().getChildFile (fi.folder).deleteRecursively();
            const bool before = inst.installedFile (fi) == juce::File();
            const auto error = SfzFiles::Installer::installFromZip (fi, zip);
            const auto installed = inst.installedFile (fi);
            const bool where = installed.getParentDirectory() == SfzFiles::Installer::getRootFolder().getChildFile (fi.folder)
                               && installed.getSiblingFile ("Samples").getChildFile ("c4.wav").existsAsFile();
            const auto e = Sfz::estimate (installed);
            std::cout << "  unpacked into " << installed.getParentDirectory().getFullPathName() << " (the \"-master\" folder removed), plays: "
                      << e.samples << " recording" << (before && error.isEmpty() && where && e.samples == 1 && e.missing == 0 ? "  ok" : "  FAILED " + error) << std::endl;
            std::cout << "  status after install: " << (inst.getStatus (fi).state == SfzFiles::Installer::State::installed ? "installed" : "not installed")
                      << (inst.getStatus (fi).state == SfzFiles::Installer::State::installed ? "  ok" : "  FAILED") << std::endl;

            // A download that is not a zip, and a zip without the instrument, are refused with a clear message
            const auto notZip = folder.getChildFile ("notzip.zip");
            notZip.replaceWithText ("<html>Not found</html>");
            const auto e1 = SfzFiles::Installer::installFromZip (fi, notZip);
            SfzFiles::FreeInstrument wrong = fi;
            wrong.sfzInZip = "Missing.sfz";
            wrong.folder = "Wrong (install test)";
            const auto e2 = SfzFiles::Installer::installFromZip (wrong, zip);
            std::cout << "  a broken download: \"" << e1 << "\"; the wrong zip: \"" << e2.substring (0, 50) << "...\""
                      << (e1.isNotEmpty() && e2.isNotEmpty() && ! SfzFiles::Installer::getRootFolder().getChildFile (wrong.folder).exists() ? "  ok" : "  FAILED") << std::endl;

            // The real list: four one-click pianos with their .sfz names
            int oneClick = 0;
            for (const auto& f : SfzFiles::freeInstruments())
                oneClick += f.zipUrl != nullptr && f.sfzInZip != nullptr && f.folder != nullptr ? 1 : 0;
            std::cout << "  free list: " << oneClick << " instruments install in one click" << (oneClick == 6 ? "  ok" : "  FAILED") << std::endl;
            SfzFiles::Installer::getRootFolder().getChildFile (fi.folder).deleteRecursively();

            // A collection (the orchestra): one download, several instruments offered by name in the menus
            {
                const SfzFiles::FreeInstrument* orchestra = nullptr;
                for (const auto& f : SfzFiles::freeInstruments())
                    if (! f.picks.empty() && juce::String (f.name).startsWith ("Orchestra")) orchestra = &f;
                const auto osrc = folder.getChildFile ("install_src2").getChildFile ("sso-master");
                osrc.getParentDirectory().deleteRecursively();
                const auto base = osrc.getChildFile ("Sonatina Symphonic Orchestra");
                base.getChildFile ("Samples").createDirectory();
                src.getChildFile ("Samples/c4.wav").copyFileTo (base.getChildFile ("Samples/c4.wav"));
                for (auto* name : { "Brass - Notation/All Brass Marcato.sfz", "Brass - Notation/Trumpets Sustain.sfz" })
                {
                    base.getChildFile (name).create();
                    base.getChildFile (name).replaceWithText ("<region> sample=..\\Samples\\c4.wav pitch_keycenter=60\n");
                }
                const auto ozip = folder.getChildFile ("sso.zip");
                ozip.deleteFile();
                {
                    juce::ZipFile::Builder builder;
                    for (const auto& f : osrc.findChildFiles (juce::File::findFiles, true))
                        builder.addFile (f, 6, "sso-master/" + f.getRelativePathFrom (osrc).replaceCharacter ('\\', '/'));
                    juce::FileOutputStream out (ozip);
                    builder.writeToStream (out, nullptr);
                }
                const auto root = SfzFiles::Installer::getRootFolder().getChildFile (orchestra != nullptr ? orchestra->folder : "x");
                const bool wasThere = root.exists();
                juce::String err = "no orchestra in the list";
                std::vector<SfzFiles::Choice> choices;
                juce::String trumpetName;
                if (orchestra != nullptr && ! wasThere)
                {
                    err = SfzFiles::Installer::installFromZip (*orchestra, ozip);
                    for (const auto& c : SfzFiles::installedChoices())
                        if (c.file.isAChildOf (root)) choices.push_back (c);
                    for (const auto& c : choices)
                        if (c.name.startsWith ("Trumpets")) trumpetName = SfzFiles::displayName (c.file) + " (" + juce::String (Sfz::estimate (c.file).samples) + " recording)";
                    root.deleteRecursively();
                }
                std::cout << "  the orchestra: " << choices.size() << " of its instruments offered (the test zip holds 2), a track would be called '" << trumpetName << "'"
                          << (wasThere ? "  (skipped: really installed here)" : err.isEmpty() && choices.size() == 2 && trumpetName == "Trumpets (long notes) (1 recording)" ? "  ok" : "  FAILED " + err) << std::endl;
            }
        }

        //======================================================================
        //  A real downloaded SFZ instrument (GPS_REAL_SFZ=path): does it load, play in tune, follow touch?
        //======================================================================
        void realSfzTest (te::Engine& engine, const juce::File& folder, const juce::File& sfz)
        {
            std::cout << "real SFZ: " << sfz.getFileName() << std::endl;
            const double sr = 44100.0, beat = 60.0 / 90.0;
            const auto e = Sfz::estimate (sfz);
            std::cout << "  " << e.regions << " regions, " << e.samples << " recordings, " << e.missing << " missing, "
                      << e.bytes / (1024 * 1024) << " MB in memory" << (e.regions > 0 && e.missing == 0 ? "  ok" : "  FAILED") << std::endl;
            for (const auto& w : e.warnings) std::cout << "    note: " << w << std::endl;

            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto inst = Sfz::load (sfz);
            std::cout << "  loaded in " << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0) << " ms" << (inst != nullptr ? "  ok" : "  FAILED") << std::endl;

            // Middle C at four strengths, then C3 C4 C5
            const int vels[] = { 30, 60, 90, 120 };
            const int keys[] = { 48, 60, 72 };
            const auto out = folder.getChildFile ("real_sfz.wav");
            render (engine, out, SamplerPlugin::xmlTypeName, [&] (te::Plugin& p)
            {
                auto& smp = dynamic_cast<SamplerPlugin&> (p);
                smp.sfzPath = sfz.getFullPathName();
                smp.instrumentId = "sfz";
            }, [&] (te::MidiList& seq)
            {
                for (int i = 0; i < 4; ++i) seq.addNote (60, te::BeatPosition::fromBeats (i * 3), te::BeatDuration::fromBeats (2), vels[i], 0, nullptr);
                for (int i = 0; i < 3; ++i) seq.addNote (keys[i], te::BeatPosition::fromBeats (12 + i * 3), te::BeatDuration::fromBeats (2), 90, 0, nullptr);
            }, 22.0 * beat);
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
            if (rd == nullptr) { std::cout << "  no sound rendered  FAILED" << std::endl; return; }
            juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
            rd->read (&b, 0, b.getNumSamples(), 0, true, true);

            auto levelDb = [&] (double from, double to)
            {
                const int a = (int) (from * sr), n = juce::jmin (b.getNumSamples() - a, (int) ((to - from) * sr));
                return n > 0 ? juce::Decibels::gainToDecibels (juce::jmax (b.getRMSLevel (0, a, n), b.getRMSLevel (1, a, n)), -200.0f) : -200.0f;
            };
            auto toneDb = [&] (double from, double to, double hz)
            {
                const int a = (int) (from * sr), e2 = juce::jmin (b.getNumSamples(), (int) (to * sr));
                double re = 0.0, im = 0.0;
                for (int i = a; i < e2; ++i)
                {
                    const double ph = juce::MathConstants<double>::twoPi * hz * i / sr, x = b.getSample (0, i) + b.getSample (1, i);
                    re += x * std::cos (ph); im += x * std::sin (ph);
                }
                return 20.0 * std::log10 (std::sqrt (re * re + im * im) / juce::jmax (1, e2 - a) + 1.0e-12);
            };
            juce::String line;
            float prev = -300.0f;
            bool rising = true;
            for (int i = 0; i < 4; ++i)
            {
                const auto l = levelDb (i * 3 * beat + 0.05, i * 3 * beat + 0.8);
                rising = rising && l > prev + 1.0f;
                prev = l;
                line << "vel " << vels[i] << ": " << juce::String (l, 1) << " dB  ";
            }
            std::cout << "  touch: " << line << (rising ? "  ok" : "  FAILED") << std::endl;

            // In tune: the fundamental is the strongest of note, a quarter-tone flat, a quarter-tone sharp
            bool inTune = true;
            line = {};
            for (int i = 0; i < 3; ++i)
            {
                const double start = (12 + i * 3) * beat + 0.15, end = start + 0.8;
                const double hz = 440.0 * std::pow (2.0, (keys[i] - 69) / 12.0);
                double best = -1.0, bestDb = -1000.0;
                for (double cents = -50.0; cents <= 50.0; cents += 5.0)
                {
                    const auto d = toneDb (start, end, hz * std::pow (2.0, cents / 1200.0));
                    if (d > bestDb) { bestDb = d; best = cents; }
                }
                inTune = inTune && std::abs (best) <= 15.0;
                line << "note " << keys[i] << " " << (best >= 0 ? "+" : "") << juce::roundToInt (best) << " cents  ";
            }
            std::cout << "  pitch: " << line << (inTune ? "  ok" : "  FAILED") << std::endl;

            // Rings on after the key is held (a piano does not stop at once), and is not clipped
            const auto ring = levelDb (11 * beat + 0.1, 11 * beat + 0.4) - levelDb (9 * beat + 0.05, 9 * beat + 0.8);
            float peak = 0.0f;
            for (int c = 0; c < 2; ++c) peak = juce::jmax (peak, b.getMagnitude (c, 0, b.getNumSamples()));
            std::cout << "  after letting go of a loud note it still rings " << juce::String (ring, 1) << " dB under the note, loudest peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dBFS"
                      << (ring > -40.0f && peak < 1.0f ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.15: making room (an Intro before the song, a section in between)
        //======================================================================
        void arrangeTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "making room in a song:" << std::endl;
            auto editFile = folder.getChildFile ("arrange.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            auto& ts = edit->tempoSequence;
            ts.getTempos()[0]->setBpm (90.0);
            auto beatT = [&] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };
            auto toB = [&] (te::TimePosition t) { return ts.toBeats (t).inBeats(); };

            ts.insertTempo (te::BeatPosition::fromBeats (32), 100.0, 0.0f);     // the chorus is faster

            // Verse (bars 1-8) and Chorus (bars 9-16)
            auto* arr = edit->getArrangerTrack();
            arr->insertNewClip (te::TrackItem::Type::arranger, "Verse", te::TimeRange (beatT (0), beatT (32)), nullptr);
            arr->insertNewClip (te::TrackItem::Type::arranger, "Chorus", te::TimeRange (beatT (32), beatT (64)), nullptr);
            auto chordOf = [] (juce::String n)
            {
                Theory::Chord c;
                const juce::String roots[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                const bool minor = n.endsWith ("m");
                if (minor) n = n.dropLastCharacters (1);
                for (int i = 0; i < 12; ++i) if (roots[i] == n) c.root = i;
                c.quality = minor ? "m" : "";
                return c;
            };
            const char* verse[] = { "C", "G", "Dm", "C", "G", "F" };
            const double vLen[] = { 2, 2, 4, 2, 2, 4 };
            double b = 0.0;
            for (int rep = 0; rep < 2; ++rep)
                for (int i = 0; i < 6; ++i) { ChordTrack::add (*edit, chordOf (verse[i]), b, vLen[i]); b += vLen[i]; }
            const char* chorus[] = { "C", "G", "Am", "F", "C", "G", "Am", "F" };
            for (int i = 0; i < 8; ++i) ChordTrack::add (*edit, chordOf (chorus[i]), 32 + i * 4, 4);
            KeyChanges::add (*edit, Theory::Key { 0, false }, 48.0, 2, false);

            // A piano part (notes at beats 0 and 33) and a volume move at beat 40
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            auto clip = track->insertMIDIClip ("Piano", te::TimeRange (beatT (0), beatT (64)), nullptr);
            clip->getSequence().addNote (60, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
            clip->getSequence().addNote (64, te::BeatPosition::fromBeats (33), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
            auto& vol = track->getVolumePlugin()->volParam->getCurve();
            vol.addPoint (beatT (40), 0.5f, 0.0f, nullptr);

            auto sectionAt = [&] (const juce::String& name)
            {
                for (auto* c : arr->getClips())
                    if (c->getName() == name) return std::make_pair (toB (c->getPosition().getStart()), toB (c->getPosition().getEnd()));
                return std::make_pair (-1.0, -1.0);
            };
            auto chordAt = [&] (double beat)
            {
                for (auto& e : ChordTrack::getEvents (*edit))
                    if (std::abs (e.start - beat) < 1.0e-6) return Theory::nameLabel (e.chord, Theory::Key {}) + "/" + juce::String (juce::roundToInt (e.length));
                return juce::String ("-");
            };
            auto noteBeats = [&]
            {
                juce::String out;
                for (auto* mc : track->getClips())
                    if (auto* m = dynamic_cast<te::MidiClip*> (mc))
                        for (auto* n : m->getSequence().getNotes())
                            out << juce::String (toB (m->getPosition().getStart()) + n->getStartBeat().inBeats() - m->getOffsetInBeats().inBeats(), 0) << " ";
                return out.trim();
            };
            const auto before = edit->state.toXmlString();

            // 1. An Intro before the song, chords from the end of the chorus
            edit->getUndoManager().beginNewTransaction();
            const auto report = Arrange::addIntroBeforeSong (*edit, 4, true, juce::Colours::gold);
            const auto intro = sectionAt ("Intro"), vs = sectionAt ("Verse"), ch = sectionAt ("Chorus");
            const juce::String introChords = chordAt (0) + " " + chordAt (4) + " " + chordAt (8) + " " + chordAt (12);
            const auto keys = KeyChanges::get (*edit);
            const auto tempoBeat = ts.getNumTempos() > 1 ? ts.getTempo (1)->getStartBeat().inBeats() : -1.0;
            const auto volBeat = vol.getNumPoints() > 0 ? te::toBeats (vol.getPointPosition (0), ts).inBeats() : -1.0;
            const bool sectionsOk = intro.first == 0 && intro.second == 16 && vs.first == 16 && vs.second == 48 && ch.first == 48 && ch.second == 80;
            const bool chordsOk = introChords == "C/4 G/4 Am/4 F/4" && chordAt (16) == "C/2" && chordAt (20) == "Dm/4" && chordAt (48) == "C/4" && chordAt (76) == "F/4";
            const bool restOk = keys.size() == 1 && std::abs (keys[0].beat - 64) < 1.0e-6 && noteBeats() == "16 49"
                                 && std::abs (tempoBeat - 48) < 0.01 && std::abs (volBeat - 56) < 0.01;
            std::cout << "  intro before the song: Intro " << intro.first << "-" << intro.second << ", Verse " << vs.first << "-" << vs.second
                      << ", Chorus " << ch.first << "-" << ch.second << (sectionsOk ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  intro chords (end of the chorus): " << introChords << "; verse and chorus chords moved 16 beats" << (chordsOk ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  moved with it: key change at beat " << (keys.empty() ? -1.0 : keys[0].beat) << " (64), notes at " << noteBeats() << " (16 49), tempo change at "
                      << juce::String (tempoBeat, 1) << " (48), volume move at " << juce::String (volBeat, 1) << " (56)" << (restOk ? "  ok" : "  FAILED") << std::endl;
            std::cout << "    (" << report << ")" << std::endl;

            // 2. A Bridge before the chorus: the chorus and everything after it move 8 bars
            edit->getUndoManager().beginNewTransaction();
            Arrange::insertSection (*edit, 48, "Bridge", 8, juce::Colours::orange);
            const auto br = sectionAt ("Bridge"), ch2 = sectionAt ("Chorus");
            const bool bridgeOk = br.first == 48 && br.second == 80 && ch2.first == 80 && chordAt (80) == "C/4" && chordAt (44) == "F/4" && chordAt (48) == "-";
            std::cout << "  bridge before the chorus: Bridge " << br.first << "-" << br.second << ", Chorus now " << ch2.first << "-" << ch2.second
                      << ", the verse stays" << (bridgeOk ? "  ok" : "  FAILED") << std::endl;

            // 3. A new section on empty space at the end moves nothing
            edit->getUndoManager().beginNewTransaction();
            Arrange::insertSection (*edit, 112, "Outro", 4, juce::Colours::grey);
            const auto out = sectionAt ("Outro");
            std::cout << "  outro on empty space: " << out.first << "-" << out.second << ", chorus still at " << sectionAt ("Chorus").first
                      << (out.first == 112 && sectionAt ("Chorus").first == 80 ? "  ok" : "  FAILED") << std::endl;

            // 4. A chord crossing the point is cut in two
            edit->getUndoManager().beginNewTransaction();
            Arrange::insertBars (*edit, 22, 1);       // inside the Dm (beats 20-24)
            std::cout << "  a chord across the point is cut: " << chordAt (20) << " then " << chordAt (26)
                      << (chordAt (20) == "Dm/2" && chordAt (26) == "Dm/2" ? "  ok" : "  FAILED") << std::endl;

            // 5. Undo takes everything back
            for (int i = 0; i < 4; ++i) edit->getUndoManager().undo();
            const bool undone = sectionAt ("Intro").first < 0 && sectionAt ("Verse").first == 0 && sectionAt ("Chorus").first == 32
                                 && chordAt (0) == "C/2" && chordAt (32) == "C/4" && noteBeats() == "0 33" && KeyChanges::get (*edit)[0].beat == 48;
            std::cout << "  undo four times: the song is back as it was" << (undone ? "  ok" : "  FAILED") << std::endl;
            juce::ignoreUnused (before);
        }

        //======================================================================
        //  1.14: your own SFZ instruments
        //======================================================================
        void sfzFileTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "SFZ instruments:" << std::endl;
            const double sr = 44100.0;
            const auto lib = folder.getChildFile ("sfz_lib");
            lib.deleteRecursively();
            lib.getChildFile ("samples").createDirectory();

            auto writeWav = [&] (const juce::String& name, std::function<float (int)> fn, int length, juce::StringPairArray meta = {})
            {
                juce::AudioBuffer<float> b (1, length);
                for (int i = 0; i < length; ++i) b.setSample (0, i, fn (i));
                const auto f = lib.getChildFile ("samples").getChildFile (name);
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 1, 16, meta, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, length); }
            };
            auto sine = [sr] (double hz) { return [hz, sr] (int i) { return 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr); }; };
            writeWav ("tone220.wav", sine (220.0), (int) (sr * 2));
            writeWav ("tone660.wav", sine (660.0), (int) (sr * 2));
            writeWav ("tone1000.wav", sine (1000.0), (int) (sr * 2));
            juce::Random rnd (7);
            writeWav ("noise.wav", [&rnd] (int) { return rnd.nextFloat() - 0.5f; }, (int) (sr * 2));
            {
                juce::StringPairArray meta;
                meta.set ("MidiUnityNote", "69");
                meta.set ("NumSampleLoops", "1");
                meta.set ("Loop0Type", "0");
                meta.set ("Loop0Start", "2000");
                meta.set ("Loop0End", "6000");
                writeWav ("looped.wav", [&] (int i) { return 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 441.0 * i / sr); }, (int) (sr * 0.3), meta);
            }

            // Plays notes (beat, key, velocity) on an SFZ file and returns the sound
            auto play = [&] (const juce::String& sfzText, const juce::String& name, std::vector<std::array<int, 3>> notes,
                             std::vector<std::array<double, 3>> controllers = {}, double seconds = 8.0)
            {
                const auto sfz = lib.getChildFile (name + ".sfz");
                sfz.replaceWithText (sfzText);
                Sfz::Library::getInstance().forget (sfz);
                const auto out = folder.getChildFile ("sfz_" + name + ".wav");
                render (engine, out, SamplerPlugin::xmlTypeName, [&] (te::Plugin& p)
                {
                    auto& s = dynamic_cast<SamplerPlugin&> (p);
                    s.sfzPath = sfz.getFullPathName();
                    s.instrumentId = "sfz";
                }, [&] (te::MidiList& seq)
                {
                    for (auto& n : notes)
                        seq.addNote (n[1], te::BeatPosition::fromBeats (n[0]), te::BeatDuration::fromBeats (2.0), n[2], 0, nullptr);
                    for (auto& c : controllers)
                        seq.addControllerEvent (te::BeatPosition::fromBeats (c[0]), (int) c[1], (int) c[2] << 7, nullptr);
                }, seconds);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                juce::AudioBuffer<float> b;
                if (std::unique_ptr<juce::AudioFormatReader> rd { fm.createReaderFor (out) })
                {
                    b.setSize (2, (int) rd->lengthInSamples);
                    rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                }
                return b;
            };
            const double beat = 60.0 / 90.0;
            // Strength of one frequency in a part of the sound (dB)
            auto toneDb = [&] (const juce::AudioBuffer<float>& b, double fromSec, double toSec, double hz)
            {
                const int a = (int) (fromSec * sr), e = juce::jmin (b.getNumSamples(), (int) (toSec * sr));
                if (e <= a) return -200.0;
                double re = 0.0, im = 0.0;
                for (int i = a; i < e; ++i)
                {
                    const double ph = juce::MathConstants<double>::twoPi * hz * i / sr;
                    re += b.getSample (0, i) * std::cos (ph);
                    im += b.getSample (0, i) * std::sin (ph);
                }
                return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / (e - a) + 1.0e-12);
            };
            auto levelDb = [&] (const juce::AudioBuffer<float>& b, double fromSec, double toSec)
            {
                const int a = (int) (fromSec * sr), e = juce::jmin (b.getNumSamples(), (int) (toSec * sr));
                return e > a ? juce::Decibels::gainToDecibels (b.getRMSLevel (0, a, e - a), -200.0f) : -200.0f;
            };

            // 1. Loudness layers that cross-fade, a controller that switches sounds, #define and default_path,
            //    and a region switched off with hikey=-1
            {
                const juce::String text = "#define $SAMPLES samples\n"
                                          "<control> default_path=$SAMPLES/ set_cc20=0\n"
                                          "<global> ampeg_release=0.05\n"
                                          "<group> lokey=50 hikey=70 pitch_keycenter=57\n"
                                          "<region> sample=tone220.wav xfout_lovel=40 xfout_hivel=90 locc20=0 hicc20=63\n"
                                          "<region> sample=tone660.wav xfin_lovel=40 xfin_hivel=90 locc20=0 hicc20=63\n"
                                          "<region> sample=tone1000.wav locc20=64 hicc20=127\n"
                                          "<region> sample=tone1000.wav hikey=-1\n";
                const auto b = play (text, "layers", { { 0, 57, 20 }, { 3, 57, 65 }, { 6, 57, 110 }, { 9, 57, 100 } }, { { 8.5, 20, 100 } }, 12.0 * beat);
                auto at = [&] (int noteBeat, double hz) { return toneDb (b, noteBeat * beat + 0.2, noteBeat * beat + 1.0, hz); };
                const double soft220 = at (0, 220), soft660 = at (0, 660), soft1k = at (0, 1000);
                const double mid220 = at (3, 220), mid660 = at (3, 660);
                const double loud220 = at (6, 220), loud660 = at (6, 660);
                const double cc220 = at (9, 220), cc1k = at (9, 1000);
                const bool layers = soft220 > soft660 + 30.0 && soft220 > soft1k + 30.0 && std::abs (mid220 - mid660) < 1.0 && loud660 > loud220 + 30.0;
                const bool controller = cc1k > cc220 + 30.0;
                std::cout << "  soft note: low layer only (" << juce::String (juce::roundToInt (juce::jmin (120.0, (double) (soft220 - soft660)))) << " dB over the loud layer); middle: both, "
                          << juce::String (std::abs (mid220 - mid660), 1) << " dB apart; loud: loud layer only (" << juce::String (juce::roundToInt (juce::jmin (120.0, (double) (loud660 - loud220)))) << " dB)"
                          << (layers ? "  ok" : "  FAILED") << std::endl;
                std::cout << "  controller 20 moved up: the other sound plays (" << juce::String (juce::roundToInt (juce::jmin (120.0, (double) (cc1k - cc220)))) << " dB); hikey=-1 region silent ("
                          << juce::String (juce::roundToInt (juce::jmin (120.0, (double) (soft220 - soft1k)))) << " dB under)" << (controller ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. The file's own velocity curve; 3. its filter
            {
                const auto curve = play ("<region> sample=samples/tone220.wav key=57 amp_velcurve_1=0.5 amp_velcurve_127=0.5 ampeg_release=0.05\n",
                                         "curve", { { 0, 57, 20 }, { 3, 57, 120 } }, {}, 6.0 * beat);
                const auto plain = play ("<region> sample=samples/tone220.wav key=57 ampeg_release=0.05\n",
                                         "plain", { { 0, 57, 20 }, { 3, 57, 120 } }, {}, 6.0 * beat);
                const auto curveGap = levelDb (curve, 3 * beat + 0.2, 3 * beat + 1.0) - levelDb (curve, 0.2, 1.0);
                const auto plainGap = levelDb (plain, 3 * beat + 0.2, 3 * beat + 1.0) - levelDb (plain, 0.2, 1.0);
                std::cout << "  amp_velcurve flat: soft and hard " << juce::String (curveGap, 1) << " dB apart (without it " << juce::String (plainGap, 1) << " dB)"
                          << (std::abs (curveGap) < 0.5 && plainGap > 10.0 ? "  ok" : "  FAILED") << std::endl;

                auto highShare = [&] (const juce::AudioBuffer<float>& b)
                {
                    double all = 0.0, hi = 0.0;
                    for (int i = (int) (0.2 * sr); i < (int) (1.0 * sr) && i < b.getNumSamples(); ++i)
                    {
                        const double x = b.getSample (0, i), d = x - b.getSample (0, i - 1);
                        all += x * x; hi += d * d;
                    }
                    return 10.0 * std::log10 (hi / juce::jmax (1.0e-30, all));
                };
                const auto open  = play ("<region> sample=samples/noise.wav key=60 pitch_keycenter=60\n", "noise_open", { { 0, 60, 100 } }, {}, 3.0 * beat);
                const auto dark  = play ("<region> sample=samples/noise.wav key=60 pitch_keycenter=60 fil_type=lpf_2p cutoff=500\n", "noise_lpf", { { 0, 60, 100 } }, {}, 3.0 * beat);
                const auto thin  = play ("<region> sample=samples/noise.wav key=60 pitch_keycenter=60 fil_type=hpf_2p cutoff=4000\n", "noise_hpf", { { 0, 60, 100 } }, {}, 3.0 * beat);
                auto lowShare = [&] (const juce::AudioBuffer<float>& b)
                {
                    double all = 0.0, lo = 0.0, lp = 0.0;
                    const double c = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * 300.0 / sr);
                    for (int i = (int) (0.2 * sr); i < (int) (1.0 * sr) && i < b.getNumSamples(); ++i)
                    {
                        const double x = b.getSample (0, i);
                        lp += c * (x - lp);
                        all += x * x; lo += lp * lp;
                    }
                    return 10.0 * std::log10 (lo / juce::jmax (1.0e-30, all));
                };
                const auto darker = highShare (open) - highShare (dark), thinner = lowShare (open) - lowShare (thin);
                std::cout << "  filter: low-pass 500 Hz takes " << juce::String (darker, 1) << " dB of the highs away; high-pass 4 kHz takes "
                          << juce::String (thinner, 1) << " dB of the lows away" << (darker > 15.0 && thinner > 10.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. loop_mode=no_loop really does not loop, even when the WAV has its own loop
            {
                const auto noLoop = play ("<region> sample=samples/looped.wav key=69 loop_mode=no_loop ampeg_release=0.05\n", "noloop", { { 0, 69, 100 } }, {}, 3.0 * beat);
                const auto looped = play ("<region> sample=samples/looped.wav key=69 ampeg_release=0.05\n", "loop", { { 0, 69, 100 } }, {}, 3.0 * beat);
                const auto after1 = levelDb (noLoop, 0.5, 1.0), loops = levelDb (looped, 0.5, 1.0);
                std::cout << "  loop_mode=no_loop stops at the end of the recording (" << juce::String (juce::roundToInt (juce::jmin (120.0, (double) (after1)))) << " dB); without it the WAV's loop holds the note ("
                          << juce::String (juce::roundToInt (juce::jmin (120.0, (double) (loops)))) << " dB)" << (after1 < -90.0 && loops > -20.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Before loading: how much memory, and what is missing
            {
                const auto sfz = lib.getChildFile ("estimate.sfz");
                sfz.replaceWithText ("<region> sample=samples/tone220.wav key=57\n<region> sample=samples/tone660.wav key=58\n"
                                     "<region> sample=samples/tone220.wav key=59\n<region> sample=samples/missing.wav key=60\n");
                const auto e = Sfz::estimate (sfz);
                const juce::int64 expected = 2 * (juce::int64) (sr * 2) * 2;
                std::cout << "  memory check before loading: " << e.bytes / 1024 << " KB for " << e.samples << " recordings, " << e.missing << " missing"
                          << (e.bytes == expected && e.samples == 2 && e.missing == 1 && e.regions == 4 ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. On a track: named after the file, kept in the song, the recent list; a moved file is reported
            {
                const auto sfz = lib.getChildFile ("Splendid_Test_Piano.sfz");
                sfz.replaceWithText ("<region> sample=samples/tone220.wav lokey=0 hikey=127 pitch_keycenter=57\n");
                const auto editFile = folder.getChildFile ("sfz_song.tracktionedit");
                editFile.deleteFile();
                juce::String name, nameAfter, statusMoved;
                bool kept = false;
                {
                    auto edit = te::createEmptyEdit (engine, editFile);
                    edit->editFileRetriever = [editFile] { return editFile; };
                    edit->ensureNumberOfAudioTracks (1);
                    auto* t = te::getAudioTracks (*edit)[0];
                    t->setName ("Piano");
                    StudioEngine::setSfzInstrument (*t, sfz);
                    name = t->getName();
                    SfzFiles::remember (sfz);
                    te::EditFileOperations (*edit).save (true, true, false);
                }
                {
                    auto edit = te::loadEditFromFile (engine, editFile);
                    auto* t = te::getAudioTracks (*edit)[0];
                    auto* s = dynamic_cast<SamplerPlugin*> (StudioEngine::getInstrumentPlugin (*t));
                    for (int i = 0; s != nullptr && i < 300 && s->getStatus() == SamplerPlugin::Status::loading; ++i)
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    kept = s != nullptr && s->isSfzFile() && s->getSfzFile() == sfz && s->getStatus() == SamplerPlugin::Status::ready
                           && s->getName() == "Splendid Test Piano";
                    nameAfter = t->getName();

                    // The folder was moved: the window says so, the track plays Studio Keys meanwhile
                    const auto moved = lib.getChildFile ("Moved_Piano.sfz");
                    s->sfzPath = moved.getFullPathName();
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                    statusMoved = s->getStatusText();
                }
                const bool recentOk = SfzFiles::recent().getFirst() == sfz;
                std::cout << "  on a track: \"" << name << "\", kept after saving and opening (" << nameAfter << "), recent list first: "
                          << (recentOk ? "yes" : "no") << "; moved file: " << statusMoved
                          << (name == "Splendid Test Piano" && kept && recentOk && statusMoved == "file not found" ? "  ok" : "  FAILED") << std::endl;
            }

            // 8. Downloaded-library habits: #define and #include in the middle of a line, includes found from the
            //    main file's folder, settings moved by a controller (with its curve) and by the note number (133)
            {
                lib.getChildFile ("Data").createDirectory();
                lib.getChildFile ("Data/region.txt").replaceWithText ("sample=$NAME pitch_keycenter=$KEY\n");
                lib.getChildFile ("Data/group.txt").replaceWithText ("<region> #define $KEY 57 lokey=50 hikey=60 #include \"Data/region.txt\"\n");
                const auto sfz = lib.getChildFile ("habits.sfz");
                sfz.replaceWithText ("#define $NAME samples/tone220.wav\n"
                                     "<control> set_hdcc99=1 set_cc72=127\n"
                                     "<global> amp_veltrack_oncc99=-100 amp_veltrack_curvecc99=2 ampeg_release_oncc72=3 ampeg_hold_oncc133=-6 ampeg_hold=8\n"
                                     "<group> lovel=1 hivel=127\n"
                                     "#include \"Data/group.txt\"\n");
                juce::StringArray w;
                const auto parsed = Sfz::parse (sfz, w);
                const bool one = parsed.size() == 1;
                const auto& r = one ? parsed[0].region : Sfz::Region {};
                const auto holdExpected = 8.0f - 6.0f * 57.0f / 127.0f;
                std::cout << "  library habits: " << parsed.size() << " region, key " << r.lokey << "-" << r.hikey << " centre " << r.keycenter
                          << ", touch " << r.ampVeltrack << " % (curve 2 keeps it), release " << juce::String (r.release, 2) << " s, hold " << juce::String (r.hold, 2) << " s"
                          << (one && parsed[0].sample.existsAsFile() && r.lokey == 50 && r.hikey == 60 && r.keycenter == 57
                              && std::abs (r.ampVeltrack - 100.0f) < 0.01f && std::abs (r.release - 3.0f) < 0.01f && std::abs (r.hold - holdExpected) < 0.01f ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. Our own sound packs sound the same as before (no controller or crossfade in them: nothing changes)
            {
                const auto b = play ("<region> sample=samples/tone220.wav key=57 ampeg_release=0.05\n", "pack_like", { { 0, 57, 100 } }, {}, 3.0 * beat);
                const auto lvl = levelDb (b, 0.2, 1.0);
                // sine at 0.5 (rms -9 dB), velocity 100 (amp_veltrack 100 %), and the track's centre pan (-3 dB)
                const auto expected = juce::Decibels::gainToDecibels (0.5f / std::sqrt (2.0f)) + juce::Decibels::gainToDecibels (std::pow (100.0f / 127.0f, 2.0f)) - 3.0f;
                std::cout << "  a plain region plays at " << juce::String (lvl, 1) << " dB (expected " << juce::String (expected, 1) << ")"
                          << (std::abs (lvl - expected) < 0.6 ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.13: the room reverb (real rooms, built or recorded)
        //======================================================================
        void roomReverbTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "room reverb:" << std::endl;
            const double sr = 44100.0;

            // How long a room takes to die away by 60 dB (from the -5 to -35 dB part of its decay)
            auto decaySeconds = [&] (const juce::AudioBuffer<float>& ir)
            {
                const int n = ir.getNumSamples();
                std::vector<double> e ((size_t) n + 1, 0.0);
                for (int i = n - 1; i >= 0; --i)
                {
                    double v = 0.0;
                    for (int c = 0; c < ir.getNumChannels(); ++c) v += (double) ir.getSample (c, i) * ir.getSample (c, i);
                    e[(size_t) i] = e[(size_t) i + 1] + v;
                }
                const double total = e[0];
                int a = -1, b = -1;
                for (int i = 0; i < n; ++i)
                {
                    const double db = 10.0 * std::log10 (e[(size_t) i] / total + 1.0e-30);
                    if (a < 0 && db <= -5.0) a = i;
                    if (b < 0 && db <= -35.0) { b = i; break; }
                }
                return a >= 0 && b > a ? 2.0 * (b - a) / sr : 0.0;
            };

            // 1. Six rooms, each with its own decay, in a sensible order
            const double expect[] = { 1.55, 0.49, 1.22, 2.25, 1.85, 3.9 };
            bool inRange = true, ordered = true;
            juce::String line;
            std::vector<double> got;
            for (int r = 0; r < (int) RoomReverbPlugin::rooms().size(); ++r)
            {
                const auto t = decaySeconds (RoomReverbPlugin::makeRoom (r, 1.0f, 0.5f, 0.0f, sr));
                got.push_back (t);
                inRange = inRange && t > expect[r] * 0.65 && t < expect[r] * 1.35;
                line << RoomReverbPlugin::roomName (r) << " " << juce::String (t, 2) << " s, ";
            }
            ordered = got[1] < got[2] && got[2] < got[4] && got[4] < got[3] && got[3] < got[5];
            std::cout << "  " << line.dropLastCharacters (2) << (inRange && ordered ? "  ok" : "  FAILED") << std::endl;

            // 2. Length and tone do what they say
            const auto church = RoomReverbPlugin::makeRoom (3, 1.0f, 0.5f, 0.0f, sr);
            const auto longer = decaySeconds (RoomReverbPlugin::makeRoom (3, 1.6f, 0.5f, 0.0f, sr)) / decaySeconds (church);
            auto highShare = [&] (const juce::AudioBuffer<float>& ir)
            {
                double all = 0.0, hi = 0.0;
                for (int i = 1; i < ir.getNumSamples(); ++i)
                {
                    const double x = ir.getSample (0, i), d = x - ir.getSample (0, i - 1);
                    all += x * x; hi += d * d;
                }
                return 10.0 * std::log10 (hi / juce::jmax (1.0e-30, all));
            };
            const auto brighter = highShare (RoomReverbPlugin::makeRoom (3, 1.0f, 1.0f, 0.0f, sr)) - highShare (RoomReverbPlugin::makeRoom (3, 1.0f, 0.0f, 0.0f, sr));
            const auto withPre = RoomReverbPlugin::makeRoom (3, 1.0f, 0.5f, 40.0f, sr);
            int firstSound = 0;
            while (firstSound < withPre.getNumSamples() && std::abs (withPre.getSample (0, firstSound)) < 1.0e-6f && std::abs (withPre.getSample (1, firstSound)) < 1.0e-6f) ++firstSound;
            std::cout << "  length x1.6: " << juce::String (longer, 2) << "x longer; bright tone " << juce::String (brighter, 1) << " dB brighter than dark; pre-delay 40 ms: starts at "
                      << juce::roundToInt (firstSound * 1000.0 / sr) << " ms" << (longer > 1.4 && longer < 1.8 && brighter > 4.0 && std::abs (firstSound * 1000.0 / sr - 40.0) < 2.0 ? "  ok" : "  FAILED") << std::endl;

            // A song: one track playing a click into the shared reverb
            const auto clickFile = folder.getChildFile ("room_click.wav");
            {
                juce::AudioBuffer<float> b (1, (int) (sr * 0.5));
                b.clear();
                for (int i = 0; i < 64; ++i) b.setSample (0, 100 + i, 0.8f * std::sin (i * 0.4f) * (1.0f - i / 64.0f));
                clickFile.deleteFile();
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (clickFile, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            auto editFile = folder.getChildFile ("room.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            track->insertWaveClip ("Click", clickFile, { { te::TimePosition::fromSeconds (0.5), te::TimeDuration::fromSeconds (0.5) }, te::TimeDuration() }, false);
            Mixing::prepareSong (*edit);
            Mixing::setSendDb (*track, Mixing::reverbBus, 0.0f);
            edit->getTransport().setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (5.0) });
            RoomReverbPlugin* shared = nullptr;
            for (auto* t : te::getAudioTracks (*edit))
                for (auto* pl : t->pluginList)
                    if (auto* rr = dynamic_cast<RoomReverbPlugin*> (pl)) shared = rr;

            auto renderTo = [&] (const char* name)
            {
                const auto out = folder.getChildFile (name);
                out.deleteFile();
                te::Renderer::renderToFile ("room", out, *edit, { te::TimePosition(), te::TimePosition::fromSeconds (5.0) }, te::toBitSet (te::getAllTracks (*edit)), true, false, {}, false);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                juce::AudioBuffer<float> b (2, rd != nullptr ? (int) rd->lengthInSamples : 1);
                b.clear();
                if (rd != nullptr) rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                return b;
            };
            auto tailDb = [&] (const juce::AudioBuffer<float>& b, double from, double to)
            {
                double e = 0.0; int n = 0;
                for (int c = 0; c < b.getNumChannels(); ++c)
                    for (int i = (int) (from * sr); i < juce::jmin (b.getNumSamples(), (int) (to * sr)); ++i) { e += b.getSample (c, i) * b.getSample (c, i); ++n; }
                return 10.0 * std::log10 (e / juce::jmax (1, n) + 1.0e-20);
            };
            auto correlation = [&] (const juce::AudioBuffer<float>& b, double from, double to)
            {
                double lr = 0.0, ll = 0.0, rr = 0.0;
                for (int i = (int) (from * sr); i < juce::jmin (b.getNumSamples(), (int) (to * sr)); ++i)
                {
                    const double l = b.getSample (0, i), r = b.getSample (1, i);
                    lr += l * r; ll += l * l; rr += r * r;
                }
                return lr / juce::jmax (1.0e-30, std::sqrt (ll * rr));
            };

            // 3. The shared reverb is the room reverb (a church); the click rings on, in stereo; no send, no ring
            const auto wide = renderTo ("room_send.wav");
            const auto ring = tailDb (wide, 1.2, 2.2);
            const auto corr = correlation (wide, 0.7, 2.5);
            Mixing::setSendDb (*track, Mixing::reverbBus, Mixing::sendOffDb);
            const auto dry = renderTo ("room_dry.wav");
            const auto noRing = tailDb (dry, 1.2, 2.2);
            Mixing::setSendDb (*track, Mixing::reverbBus, 0.0f);
            if (shared != nullptr) shared->width.setParameter (0.0f, juce::sendNotification);
            const auto narrow = renderTo ("room_narrow.wav");
            const auto corrNarrow = correlation (narrow, 0.7, 2.5);
            if (shared != nullptr) shared->width.setParameter (1.0f, juce::sendNotification);
            std::cout << "  in a song: shared reverb is " << (shared != nullptr ? juce::String (shared->getName()) + " (" + RoomReverbPlugin::roomName (juce::roundToInt (shared->room.getCurrentValue())) + ")" : juce::String ("MISSING"))
                      << "; ring after the click " << juce::String (ring, 1) << " dB (no send: " << juce::String (noRing, 1) << "); left/right alike: wide "
                      << juce::String (corr, 2) << ", width 0 " << juce::String (corrNarrow, 2)
                      << (shared != nullptr && ring > -70.0 && noRing < ring - 40.0 && std::abs (corr) < 0.5 && corrNarrow > 0.95 ? "  ok" : "  FAILED") << std::endl;

            // 4. A song from before 1.13 (the old reverb) gets the room when it opens
            {
                te::Plugin::Ptr oldOne;
                for (auto* t : te::getAudioTracks (*edit))
                    for (int i = 0; i < t->pluginList.size(); ++i)
                        if (dynamic_cast<RoomReverbPlugin*> (t->pluginList[i]) != nullptr)
                        {
                            t->pluginList[i]->deleteFromParent();
                            oldOne = edit->getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {});
                            t->pluginList.insertPlugin (oldOne, i, nullptr);
                            break;
                        }
                Mixing::prepareSong (*edit);
                int rooms = 0, olds = 0;
                for (auto* t : te::getAudioTracks (*edit))
                    for (auto* pl : t->pluginList)
                    {
                        rooms += dynamic_cast<RoomReverbPlugin*> (pl) != nullptr ? 1 : 0;
                        olds += dynamic_cast<te::ReverbPlugin*> (pl) != nullptr ? 1 : 0;
                    }
                std::cout << "  older song opened: room reverbs " << rooms << ", old reverbs " << olds << (oldOne != nullptr && rooms == 1 && olds == 0 ? "  ok" : "  FAILED") << std::endl;
                shared = nullptr;
                for (auto* t : te::getAudioTracks (*edit))
                    for (auto* pl : t->pluginList)
                        if (auto* rr = dynamic_cast<RoomReverbPlugin*> (pl)) shared = rr;
            }

            // 5. A recorded room (a WAV impulse response): here a hall with one clear echo 150 ms after the sound
            {
                const auto irFile = folder.getChildFile ("room_recorded.wav");
                juce::AudioBuffer<float> ir (2, (int) (sr * 0.4));
                ir.clear();
                for (int c = 0; c < 2; ++c) { ir.setSample (c, 0, 1.0f); ir.setSample (c, (int) (0.15 * sr), 0.6f); }
                irFile.deleteFile();
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (irFile, sr, 2, 24).release());
                w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
                w.reset();
                const auto problem = shared != nullptr ? shared->loadRoomFile (irFile) : juce::String ("no reverb");
                if (shared != nullptr) shared->lowCutHz.setParameter (20.0f, juce::sendNotification);
                juce::Thread::sleep (300);
                const auto echo = renderTo ("room_recorded_out.wav");
                // Where is the strongest sound after the click itself? (click at 0.5 s + 100 samples)
                const int clickAt = (int) (0.5 * sr) + 100;
                int best = 0; float bestV = 0.0f;
                for (int i = clickAt + (int) (0.05 * sr); i < clickAt + (int) (0.3 * sr) && i < echo.getNumSamples(); ++i)
                    if (std::abs (echo.getSample (0, i)) > bestV) { bestV = std::abs (echo.getSample (0, i)); best = i; }
                const auto ms = (best - clickAt) * 1000.0 / sr;
                std::cout << "  recorded room loaded" << (problem.isEmpty() ? "" : " (" + problem + ")") << ": its echo comes " << juce::roundToInt (ms) << " ms after the sound (150)"
                          << (problem.isEmpty() && std::abs (ms - 150.0) < 6.0 ? "  ok" : "  FAILED") << std::endl;
                if (shared != nullptr) { shared->useBuiltInRoom(); shared->lowCutHz.setParameter (150.0f, juce::sendNotification); }
                juce::Thread::sleep (300);
            }

            // 6. Fast enough: 20 s through the cathedral
            {
                if (shared != nullptr) shared->room.setParameter (5.0f, juce::sendNotification);
                juce::Thread::sleep (300);
                edit->getTransport().setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (20.0) });
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                const auto out = folder.getChildFile ("room_speed.wav");
                te::Renderer::renderToFile ("room", out, *edit, { te::TimePosition(), te::TimePosition::fromSeconds (20.0) }, te::toBitSet (te::getAllTracks (*edit)), true, false, {}, false);
                const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
                std::cout << "  20 s through the cathedral in " << juce::roundToInt (ms) << " ms" << (ms < 6000.0 ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.11: the band that leaked in (recorded with the laptop's speakers on)
        //======================================================================
        void leakTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "the band that leaked into a recording:" << std::endl;
            const double sr = 44100.0;
            const int len = (int) (10.0 * sr);
            const double beat = 60.0 / 105.0;
            auto tone = [] (double f, double t) { return std::sin (juce::MathConstants<double>::twoPi * f * t); };

            // The band: chord pads, a bass line and a kick, as the speakers played it
            juce::AudioBuffer<float> band (1, len);
            for (int i = 0; i < len; ++i)
            {
                const double t = i / sr, inBeat = std::fmod (t, beat);
                const int bar = (int) (t / (4 * beat)) % 4;
                const double roots[] = { 130.81, 174.61, 196.0, 130.81 };
                const double r = roots[bar];
                double v = 0.12 * (tone (r * 2, t) + tone (r * 2.52, t) + tone (r * 3.0, t)) + 0.25 * tone (r / 2, t) * std::exp (-inBeat * 3.0);
                v += 0.5 * tone (55.0 * std::exp (-inBeat * 20.0) + 45.0, t) * std::exp (-inBeat * 18.0);
                band.setSample (0, i, (float) v);
            }
            // The voice: three phrases with gaps
            juce::AudioBuffer<float> voice (1, len);
            voice.clear();
            double ph = 0.0;
            for (int i = 0; i < len; ++i)
            {
                const double t = i / sr;
                const bool singing = (t > 2.0 && t < 3.6) || (t > 4.2 && t < 5.8) || (t > 6.4 && t < 8.0);
                const double f = 196.0 * std::pow (2.0, ((int) (t * 2.0) % 5) / 12.0) * (1.0 + 0.006 * tone (5.3, t));
                ph += juce::MathConstants<double>::twoPi * f / sr;
                if (! singing) continue;
                double v = 0.0;
                for (int h = 1; h <= 20; ++h) v += std::sin (ph * h) * (1.0 + 2.0 * std::exp (-std::pow ((f * h - 700.0) / 200.0, 2.0))) / h;
                voice.setSample (0, i, (float) (0.12 * v));
            }
            // What the laptop microphone heard: the voice, plus the band from the speakers (thin, a little room, 137 ms late), plus hiss
            const int lateBy = (int) (0.137 * sr);
            auto withLeak = [&] (float leakGain)
            {
                juce::AudioBuffer<float> rec (1, len);
                float lp = 0.0f, hp = 0.0f, hpIn = 0.0f;
                const float lpA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 5000.0f / (float) sr);
                const float hpA = std::exp (-2.0f * juce::MathConstants<float>::pi * 300.0f / (float) sr);
                juce::Random rng (5);
                for (int i = 0; i < len; ++i)
                {
                    const int j = i - lateBy;
                    float b = j >= 0 ? band.getSample (0, j) : 0.0f;
                    const int k = j - (int) (0.019 * sr);
                    if (k >= 0) b += 0.3f * band.getSample (0, k);                 // the room
                    lp += lpA * (b - lp);
                    hp = hpA * (hp + lp - hpIn); hpIn = lp;
                    rec.setSample (0, i, voice.getSample (0, i) + leakGain * hp + 0.0008f * (rng.nextFloat() * 2.0f - 1.0f));
                }
                return rec;
            };
            auto db = [&] (const juce::AudioBuffer<float>& b, double from, double to)
            {
                double e = 0.0; int n = 0;
                for (int i = (int) (from * sr); i < (int) (to * sr); ++i) { e += b.getSample (0, i) * b.getSample (0, i); ++n; }
                return 10.0 * std::log10 (e / juce::jmax (1, n) + 1.0e-20);
            };
            auto errDb = [&] (const juce::AudioBuffer<float>& b)          // how far from the pure voice, where singing
            {
                double e = 0.0, v = 0.0;
                for (int i = (int) (2.1 * sr); i < (int) (7.9 * sr); ++i)
                {
                    const double d = b.getSample (0, i) - voice.getSample (0, i);
                    e += d * d; v += voice.getSample (0, i) * voice.getSample (0, i);
                }
                return 10.0 * std::log10 (v / juce::jmax (1.0e-20, e));
            };

            // 1. The band is found (and how late), and its copy is taken out; the voice stays
            auto rec = withLeak (0.45f);
            const auto rec0 = rec;
            const auto res = Leak::removeKnown (rec, band, sr, 0.8f);
            const auto leakDrop = (db (rec0, 0.5, 1.9) - db (rec, 0.5, 1.9) + db (rec0, 8.3, 9.6) - db (rec, 8.3, 9.6)) / 2.0;
            const auto voiceBefore = errDb (rec0), voiceAfter = errDb (rec);
            const auto voiceLevel = db (rec, 2.1, 7.9) - db (voice, 2.1, 7.9);
            std::cout << "  found: " << (res.found ? "yes" : "no") << ", " << juce::roundToInt (res.delaySec * 1000.0) << " ms late (137); band "
                      << juce::String (leakDrop, 1) << " dB lower where nobody sings (reported " << juce::String (res.loweredDb, 1) << "); voice clearer: "
                      << juce::String (voiceBefore, 1) << " -> " << juce::String (voiceAfter, 1) << " dB, level " << juce::String (voiceLevel, 1) << " dB"
                      << (res.found && std::abs (res.delaySec - 0.137) < 0.003 && leakDrop > 15.0 && voiceAfter > voiceBefore + 8.0 && std::abs (voiceLevel) < 2.5 ? "  ok" : "  FAILED") << std::endl;

            // 2. Recorded with headphones (no band in it): nothing is found, nothing changes
            auto clean = withLeak (0.0f);
            const auto none = Leak::removeKnown (clean, band, sr, 0.8f);
            std::cout << "  recorded with headphones: band found " << (none.found ? "yes" : "no") << (! none.found ? "  ok" : "  FAILED") << std::endl;

            // 2b. Laptop speakers are recognised from the device names (Windows' usual names)
            {
                struct Case { const char* in; const char* out; bool risky; };
                const Case cases[] = {
                    { "Microphone Array (Realtek(R) Audio)", "Speakers (Realtek(R) Audio)", true },
                    { "Microphone (Intel Smart Sound Technology)", "Speakers (Intel SST)", true },
                    { "Microphone Array (Realtek(R) Audio)", "Headphones (Realtek(R) Audio)", false },
                    { "Microphone (Scarlett Solo USB)", "Speakers (Scarlett Solo USB)", false },
                    { "Focusrite USB ASIO", "Focusrite USB ASIO", false },
                    { "Microphone (UMC202HD 192k)", "Speakers (UMC202HD 192k)", false },
                    { "MacBook Pro Microphone", "MacBook Pro Speakers", true },
                };
                int right = 0;
                for (auto& c : cases) right += StudioEngine::looksLikeLaptopSpeakers (c.in, c.out) == c.risky ? 1 : 0;
                std::cout << "  laptop speakers recognised: " << right << "/" << (int) std::size (cases) << " device pairs" << (right == (int) std::size (cases) ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. In a song: the band on one track, the recording on another, both from 2 s; the clip then plays the cleaned copy
            {
                const auto bandFile = folder.getChildFile ("leak_band.wav"), recFile = folder.getChildFile ("leak_rec.wav");
                for (auto [f, b] : { std::pair<juce::File, const juce::AudioBuffer<float>*> { bandFile, &band }, { recFile, &rec0 } })
                {
                    f.deleteFile();
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, 1, 24).release());
                    w->writeFromAudioSampleBuffer (*b, 0, len);
                }
                auto editFile = folder.getChildFile ("leak.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);      // so the audio files are found next to it
                edit->ensureNumberOfAudioTracks (2);
                auto* bt = te::getAudioTracks (*edit)[0];
                auto* vt = te::getAudioTracks (*edit)[1];
                const te::ClipPosition at { { te::TimePosition::fromSeconds (2.0), te::TimeDuration::fromSeconds (10.0) }, te::TimeDuration() };
                bt->insertWaveClip ("Band", bandFile, at, false);
                auto vc = vt->insertWaveClip ("Lead", recFile, at, false);
                auto* wc = dynamic_cast<te::WaveAudioClip*> (vc.get());
                bool finished = false, ok = false;
                juce::String report;
                Leak::remove (*wc, [&] (bool good, const juce::String& r) { finished = true; ok = good; report = r; });
                for (int k = 0; k < 600 && ! finished; ++k)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                double drop = 0.0;
                const auto made = folder.getChildFile ("Cleaned").getChildFile ("leak_rec - no band.wav");
                if (ok && made.existsAsFile())
                {
                    double r2 = sr;
                    juce::AudioFormatManager fm; fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (made));
                    juce::AudioBuffer<float> got (1, (int) rd->lengthInSamples);
                    rd->read (&got, 0, got.getNumSamples(), 0, true, false);
                    r2 = rd->sampleRate;
                    juce::ignoreUnused (r2);
                    drop = (db (rec0, 0.5, 1.9) - db (got, 0.5, 1.9) + db (rec0, 8.3, 9.6) - db (got, 8.3, 9.6)) / 2.0;
                }
                const bool playing = Leak::isRemoved (*wc) && wc->state.getProperty (te::IDs::source).toString().contains ("no band");
                Leak::restore (*wc);
                const bool back = ! Leak::isRemoved (*wc) && ! wc->state.getProperty (te::IDs::source).toString().contains ("no band");
                std::cout << "  in a song: " << (finished ? (ok ? "done" : "refused") : "TIMED OUT") << ", band " << juce::String (drop, 1) << " dB lower, clip "
                          << (playing ? "plays the cleaned copy" : "NOT changed") << ", back " << (back ? "ok" : "no") << "; says: " << report.upToFirstOccurrenceOf (".", true, false)
                          << (ok && drop > 12.0 && playing && back ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.11: harmonies from a laptop-microphone recording
        //  A legato male lead, a little sharp or flat on some notes, recorded
        //  through a laptop mic: fan noise, mains hum, room echo, no low end.
        //======================================================================
        void harmonyLaptopTests (te::Engine& engine, const juce::File& folder)
        {
            juce::ignoreUnused (engine);
            std::cout << "harmonies from a laptop recording:" << std::endl;
            const double sr = 44100.0, noteSec = 0.5, lead = 0.5;
            const int melody[] = { 60, 64, 62, 60, 59, 60, 64, 67, 65, 64, 62, 60 };
            const int roots[]  = {  0,  0,  7,  0,  7,  0,  0,  0,  5,  0,  7,  0 };
            const float offCents[] = { 30, -35, 15, -45, 40, -20, 25, -30, 35, -40, 20, -25 };
            const int count = 12;
            const auto src = folder.getChildFile ("laptop_lead.wav");
            const int len = (int) ((lead + count * noteSec + 0.8) * sr);
            {
                juce::AudioBuffer<float> b (1, len);
                b.clear();
                juce::Random rng (11);
                double phase = 0.0;
                const double startT = lead, endT = lead + count * noteSec;
                for (int i = (int) (startT * sr); i < (int) (endT * sr); ++i)
                {
                    const double t = i / sr, local = t - startT;
                    const int k = juce::jlimit (0, count - 1, (int) (local / noteSec));
                    const double inNote = local - k * noteSec;
                    double pitch = melody[k] + offCents[k] / 100.0;
                    if (k > 0 && inNote < 0.06)                     // a legato glide from the last note
                    {
                        const double prev = melody[k - 1] + offCents[k - 1] / 100.0;
                        pitch = prev + (pitch - prev) * (inNote / 0.06);
                    }
                    pitch += 0.35 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.2 * t) * juce::jmin (1.0, inNote / 0.25);
                    const double f = 440.0 * std::pow (2.0, (pitch - 69.0) / 12.0);
                    phase += 2.0 * juce::MathConstants<double>::pi * f / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 30 && f * h < 9000.0; ++h)
                    {
                        const double fh = f * h;
                        const double formant = 1.0 + 3.0 * std::exp (-std::pow ((fh - 600.0) / 160.0, 2.0)) + 2.5 * std::exp (-std::pow ((fh - 1100.0) / 220.0, 2.0))
                                               + 1.2 * std::exp (-std::pow ((fh - 2600.0) / 300.0, 2.0));
                        v += std::sin (phase * h) * formant / h;
                    }
                    const double env = juce::jmin (1.0, local / 0.04) * juce::jmin (1.0, (endT - t) / 0.08);
                    b.addSample (0, i, (float) (0.10 * v * env));
                }
                // The room: two short echoes
                for (int i = len - 1; i >= 0; --i)
                {
                    float add = 0.0f;
                    for (auto [ms, g] : { std::pair<double, float> { 23.0, 0.30f }, { 41.0, 0.22f }, { 67.0, 0.15f } })
                    {
                        const int j = i - (int) (ms * sr / 1000.0);
                        if (j >= 0) add += g * b.getSample (0, j);
                    }
                    b.addSample (0, i, add);
                }
                // Fan noise (soft, rumbly) and mains hum, then a laptop mic: nothing under ~180 Hz
                float pink = 0.0f, hp = 0.0f, hpIn = 0.0f;
                const float hpA = std::exp (-2.0f * juce::MathConstants<float>::pi * 180.0f / (float) sr);
                for (int i = 0; i < len; ++i)
                {
                    const double t = i / sr;
                    pink = 0.97f * pink + 0.03f * (rng.nextFloat() * 2.0f - 1.0f);
                    const float hum = (float) (0.006 * std::sin (2.0 * juce::MathConstants<double>::pi * 50.0 * t) + 0.004 * std::sin (2.0 * juce::MathConstants<double>::pi * 150.0 * t)
                                               + 0.002 * std::sin (2.0 * juce::MathConstants<double>::pi * 250.0 * t));
                    const float x = b.getSample (0, i) + 0.05f * pink + 0.004f * (rng.nextFloat() * 2.0f - 1.0f) + hum;
                    hp = hpA * (hp + x - hpIn); hpIn = x;
                    b.setSample (0, i, hp);
                }
                src.deleteFile();
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            }

            Harmony::Context ctx;
            ctx.key = Theory::Key();      // C major
            Harmony::Melody truth;
            for (int k = 0; k < count; ++k)
            {
                Harmony::ChordSpan c;
                c.start = lead + k * noteSec; c.end = c.start + noteSec;
                c.upper = { roots[k], (roots[k] + 4) % 12, (roots[k] + 7) % 12 };
                c.bass = roots[k];
                ctx.chords.push_back (c);
                Harmony::Note n; n.start = c.start; n.end = c.end; n.note = melody[k]; n.sung = (float) melody[k];
                truth.notes.push_back (n);
            }

            auto readFile = [] (const juce::File& f, double& rate)
            {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                juce::AudioBuffer<float> bb ((int) rd->numChannels, (int) rd->lengthInSamples);
                rd->read (&bb, 0, bb.getNumSamples(), 0, true, true);
                rate = rd->sampleRate;
                return bb;
            };
            auto pitchNear = [] (const Harmony::Melody& m, double mid)
            {
                std::vector<float> v;
                for (size_t fr = 0; fr < m.pitch.size(); ++fr)
                {
                    const auto t = m.firstFrameSec + (double) fr * m.frameSec;
                    if (std::abs (t - mid) < 0.12 && m.pitch[fr] > 0.0f) v.push_back (m.pitch[fr]);
                }
                if (v.empty()) return 0.0f;
                std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                return v[v.size() / 2];
            };
            auto voicedRms = [&] (const juce::AudioBuffer<float>& bb)
            {
                double e = 0.0; int n = 0;
                for (int c = 0; c < bb.getNumChannels(); ++c)
                    for (int i = (int) ((lead + 0.1) * sr); i < (int) ((lead + count * noteSec - 0.1) * sr) && i < bb.getNumSamples(); ++i) { e += bb.getSample (c, i) * bb.getSample (c, i); ++n; }
                return 10.0 * std::log10 (e / juce::jmax (1, n) + 1.0e-20);
            };

            // 1. The sung notes are found (the note that was meant), fitted to the chords
            const auto found = Harmony::fitToSong (Harmony::findMelody (src), ctx);
            int rightNotes = 0;
            for (int k = 0; k < count; ++k)
            {
                const double mid = lead + (k + 0.6) * noteSec;
                for (auto& n : found.notes)
                    if (n.start <= mid && n.end >= mid && n.note == melody[k]) { ++rightNotes; break; }
            }
            if (juce::SystemStats::getEnvironmentVariable ("GPS_DEBUG_LAPTOP", {}).isNotEmpty())
                for (auto& n : found.notes) std::cout << "    found " << juce::String (n.start, 2) << "-" << juce::String (n.end, 2) << " sung " << juce::String (n.sung, 2) << " note " << n.note << std::endl;
            std::cout << "  notes found: " << found.notes.size() << " pieces, " << rightNotes << "/" << count << " notes right" << (rightNotes >= count - 1 ? "  ok" : "  FAILED") << std::endl;

            // 2. Each harmony part lands on its note (within a quarter of a semitone), and is heard
            double leadRate = sr;
            const auto leadBuf = readFile (src, leadRate);
            const auto leadDb = voicedRms (leadBuf);
            for (int part : { 0, 1, 2, 4, 5 })
            {
                const auto dest = folder.getChildFile ("laptop_part" + juce::String (part) + ".wav");
                Harmony::renderPart (src, found, ctx, part, 2, 0.5f, dest, {}, {});
                double rate = sr;
                const auto bb = readFile (dest, rate);
                const auto got = Harmony::findMelody (bb, rate);
                const auto want = Harmony::planPart (part, truth, ctx);
                int inTune = 0;
                double worst = 0.0;
                for (int k = 0; k < count; ++k)
                {
                    const auto p = pitchNear (got, lead + (k + 0.6) * noteSec);
                    // the harmony is placed exactly on its note (the lead's own error is not copied)
                    const double cents = p > 0.0f ? std::abs (p - want[(size_t) k]) * 100.0 : 999.0;
                    if (juce::SystemStats::getEnvironmentVariable ("GPS_DEBUG_LAPTOP", {}).isNotEmpty())
                        std::cout << "    note " << k << ": want " << want[(size_t) k] << " got " << juce::String (p, 2) << std::endl;
                    if (cents <= 30.0) ++inTune;
                    worst = juce::jmax (worst, cents);
                }
                const auto level = voicedRms (bb) + Harmony::parts()[(size_t) part].levelDb - leadDb;
                std::cout << "  " << Harmony::parts()[(size_t) part].name << ": " << inTune << "/" << count << " notes in tune (worst " << juce::roundToInt (worst)
                          << " cents), level " << juce::String (level, 1) << " dB against the lead"
                          << (inTune >= count - 1 && level > -6.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Reduce background noise: the noise between phrases drops a lot, the voice keeps its level
            {
                const auto cleanF = folder.getChildFile ("laptop_clean.wav");
                juce::String problem;
                const bool ok = Denoise::cleanFile (src, cleanF, 0.7f, problem);
                double rate = sr;
                const auto before = readFile (src, rate), after = readFile (cleanF, rate);
                auto rmsDbOf = [&] (const juce::AudioBuffer<float>& bb, double from, double to)
                {
                    double e = 0.0; int n = 0;
                    for (int i = (int) (from * sr); i < (int) (to * sr) && i < bb.getNumSamples(); ++i) { e += bb.getSample (0, i) * bb.getSample (0, i); ++n; }
                    return 10.0 * std::log10 (e / juce::jmax (1, n) + 1.0e-20);
                };
                const double tailFrom = lead + count * noteSec + 0.25, tailTo = tailFrom + 0.5;
                const auto noiseDrop = rmsDbOf (before, 0.05, 0.45) - rmsDbOf (after, 0.05, 0.45);
                const auto tailDrop = rmsDbOf (before, tailFrom, tailTo) - rmsDbOf (after, tailFrom, tailTo);
                const auto voiceChange = voicedRms (after) - voicedRms (before);
                const auto snr = Denoise::voiceOverNoiseDb (before, sr);
                std::cout << "  reduce background noise: noise " << juce::String (noiseDrop, 1) << " dB lower (end: " << juce::String (tailDrop, 1)
                          << "), voice " << juce::String (voiceChange, 1) << " dB; noise was " << juce::roundToInt (snr) << " dB under the voice"
                          << (ok && noiseDrop > 10.0 && tailDrop > 10.0 && std::abs (voiceChange) < 2.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. On a recording in a song: the clip plays the cleaned copy; "back to the original" and Undo restore it
            {
                auto editFile = folder.getChildFile ("denoise.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->ensureNumberOfAudioTracks (1);
                auto* t = te::getAudioTracks (*edit)[0];
                auto clipRef = t->insertWaveClip ("Lead", src, { { te::TimePosition(), te::TimeDuration::fromSeconds (5.0) }, te::TimeDuration() }, false);
                auto* wc = dynamic_cast<te::WaveAudioClip*> (clipRef.get());
                juce::String report;
                if (wc != nullptr && juce::SystemStats::getEnvironmentVariable ("GPS_DEBUG_LAPTOP", {}).isNotEmpty())
                    std::cout << "    clip file: [" << wc->getOriginalFile().getFullPathName() << "] ref [" << wc->getSourceFileReference().getFile().getFullPathName()
                              << "] src [" << src.getFullPathName() << "] exists " << (int) src.existsAsFile() << std::endl;
                edit->getUndoManager().beginNewTransaction();
                const bool ok = wc != nullptr && Denoise::apply (*wc, 0.7f, report);
                auto playing = [&] { return wc->state.getProperty (te::IDs::source).toString(); };
                const bool cleaned = ok && Denoise::isCleaned (*wc) && playing().contains ("Cleaned") && folder.getChildFile ("Cleaned").getNumberOfChildFiles (juce::File::findFiles) > 0;
                Denoise::remove (*wc);
                const bool back = ! Denoise::isCleaned (*wc) && ! playing().contains ("Cleaned") && playing().contains ("laptop_lead");
                edit->getUndoManager().beginNewTransaction();
                Denoise::apply (*wc, 0.7f, report);
                edit->getUndoManager().undo();
                const bool undone = ! Denoise::isCleaned (*wc);
                std::cout << "  on a clip: cleaned copy " << (cleaned ? "playing" : "NOT playing") << ", back to the original " << (back ? "ok" : "no")
                          << ", undo " << (undone ? "ok" : "no") << ", says: " << report.upToFirstOccurrenceOf ("\n", false, false)
                          << (cleaned && back && undone ? "  ok" : "  FAILED") << std::endl;
            }
        }

        void harmonyTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "harmony and choir:" << std::endl;

            // 1. Choosing notes (C major; C, C/E, F and G chords)
            {
                Theory::Key c;                           // C major
                auto span = [] (std::vector<int> pcs, int bass) { Harmony::ChordSpan s; s.upper = pcs; s.bass = bass; return s; };
                const auto C = span ({ 0, 4, 7 }, 0), CoverE = span ({ 0, 4, 7 }, 4), F = span ({ 5, 9, 0 }, 5), G = span ({ 7, 11, 2 }, 7);
                struct Case { int part, melody; const Harmony::ChordSpan* chord; int want; const char* what; };
                const Case cases[] = {
                    { 0, 67, &C, 64, "alto under G over C = E" },
                    { 1, 67, &C, 60, "tenor = C" },
                    { 2, 67, &C, 48, "bass = C an octave+ below" },
                    { 2, 67, &CoverE, 52, "bass follows the slash chord C/E = E" },
                    { 3, 67, &C, 72, "soprano above G = C" },
                    { 4, 64, &C, 67, "third above E = G" },
                    { 4, 67, &C, 72, "third above G over C = C (not the clashing B)" },
                    { 5, 72, &C, 67, "third below C over C = G (not A)" },
                    { 6, 64, &C, 55, "sixth below E = G" },
                    { 0, 69, &F, 65, "alto under A over F = F" },
                    { 1, 69, &F, 60, "tenor = C" },
                    { 0, 74, &G, 71, "alto under D over G = B" },
                    { 0, 74, &C, 71, "passing note D over C: a third below = B" },
                    { 0, 67, nullptr, 64, "no chords: a third below in the key" },
                    { 7, 67, &C, 55, "octave below" },
                };
                int bad = 0;
                for (auto& k : cases)
                {
                    const auto got = Harmony::harmonyNote (k.part, k.melody, k.chord, c, 0);
                    if (got != k.want) { ++bad; std::cout << "  " << k.what << ": got " << got << " want " << k.want << "  FAILED" << std::endl; }
                }
                Theory::Key am; am.tonic = 9; am.minor = true;
                const auto Am = span ({ 9, 0, 4 }, 9);
                if (Harmony::harmonyNote (0, 72, &Am, am, 0) != 69 || Harmony::harmonyNote (1, 72, &Am, am, 0) != 64) { ++bad; std::cout << "  A minor  FAILED" << std::endl; }
                std::cout << "  choosing notes: " << (int) std::size (cases) + 1 << " cases" << (bad == 0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. A sung melody (with vibrato and vowels), 8 notes at 120 BPM over C C F F C C G C
            const double sr = 44100.0;
            const int melody[] = { 67, 64, 69, 65, 67, 72, 74, 72 };
            const int chordRoots[] = { 0, 0, 5, 5, 0, 0, 7, 0 };
            const int count = 8;
            const auto src = folder.getChildFile ("harmony_lead.wav");
            {
                const int len = (int) ((0.5 + count + 0.5) * sr);
                juce::AudioBuffer<float> b (1, len);
                b.clear();
                juce::Random rng (7);
                for (int k = 0; k < count; ++k)
                {
                    const int s0 = (int) ((0.5 + k) * sr), sl = (int) (0.9 * sr);
                    const double f0 = 440.0 * std::pow (2.0, (melody[k] - 69) / 12.0);
                    double phase = 0.0;
                    for (int i = 0; i < sl; ++i)
                    {
                        const double t = i / sr;
                        const double f = f0 * std::pow (2.0, 0.3 / 12.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t) * std::min (1.0, t / 0.3));
                        phase += 2.0 * juce::MathConstants<double>::pi * f / sr;
                        double v = 0.0;
                        for (int h = 1; h <= 20 && f * h < 10000.0; ++h)
                        {
                            const double fh = f * h;
                            const double formant = 1.0 + 3.0 * std::exp (-std::pow ((fh - 700.0) / 150.0, 2.0)) + 2.0 * std::exp (-std::pow ((fh - 1200.0) / 200.0, 2.0));
                            v += std::sin (phase * h) * formant / h;
                        }
                        const double env = std::min (1.0, t / 0.03) * std::min (1.0, (0.9 - t) / 0.05);
                        b.addSample (0, s0 + i, (float) (0.12 * v * env + 0.002 * rng.nextFloat()));
                    }
                }
                src.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, (int) (1), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            }

            const auto found = Harmony::findMelody (src);
            {
                int right = 0;
                double worstStart = 0.0;
                for (int k = 0; k < count && k < (int) found.notes.size(); ++k)
                {
                    if (found.notes[(size_t) k].note == melody[k]) ++right;
                    worstStart = std::max (worstStart, std::abs (found.notes[(size_t) k].start - (0.5 + k)));
                }
                std::cout << "  melody found: " << found.notes.size() << " notes (want " << count << "), " << right << " right, starts within "
                          << juce::roundToInt (worstStart * 1000.0) << " ms"
                          << ((int) found.notes.size() == count && right == count && worstStart < 0.04 ? "  ok" : "  FAILED") << std::endl;
            }

            Harmony::Context ctx;
            for (int k = 0; k < count; ++k)
            {
                Harmony::ChordSpan s;
                s.start = 0.5 + k; s.end = 1.5 + k;
                const int r = chordRoots[k];
                s.upper = { r, (r + 4) % 12, (r + 7) % 12 };
                s.bass = r;
                ctx.chords.push_back (s);
            }

            // Measure the pitch and start of each note in a rendered part
            auto measure = [&] (const juce::File& f, int part, int singers, double& worstCents, double& worstMs, int& right)
            {
                const auto plan = Harmony::planPart (part, found, ctx);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                juce::AudioBuffer<float> bb ((int) rd->numChannels, (int) rd->lengthInSamples);
                rd->read (&bb, 0, bb.getNumSamples(), 0, true, true);
                bool finite = true;
                for (int c = 0; c < bb.getNumChannels(); ++c)
                    for (int i = 0; i < bb.getNumSamples(); ++i)
                        finite = finite && std::isfinite (bb.getSample (c, i));
                const auto got = Harmony::findMelody (bb, rd->sampleRate);
                worstCents = 0.0; worstMs = 0.0; right = 0;
                for (int k = 0; k < count; ++k)
                {
                    const double mid = 0.95 + k;
                    // pitch: median of frames in the middle of the note
                    std::vector<float> v;
                    for (size_t fr = 0; fr < got.pitch.size(); ++fr)
                    {
                        const auto t = got.firstFrameSec + (double) fr * got.frameSec;
                        if (std::abs (t - mid) < 0.25 && got.pitch[fr] > 0.0f) v.push_back (got.pitch[fr]);
                    }
                    if (v.empty()) continue;
                    std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                    const double cents = std::abs (v[v.size() / 2] - plan[(size_t) k]) * 100.0;
                    if (cents < 40.0) ++right;
                    worstCents = std::max (worstCents, cents);
                    for (auto& n : got.notes)
                        if (n.start < mid && n.end > mid)
                            worstMs = std::max (worstMs, std::abs (n.start - (0.5 + k)) * 1000.0);
                }
                juce::ignoreUnused (singers);
                return finite;
            };

            // Step 33: notes moved by hand
            {
                Harmony::Edits e;
                e.set (0, found.notes[3], Harmony::planPart (0, found, ctx)[3] + 2);       // alto, 4th note, up a tone
                e.set (2, found.notes[1], 40);                                             // bass, 2nd note
                const auto again = Harmony::Edits::fromString (e.toString());
                Harmony::Note nearly = found.notes[3];
                nearly.start += 0.003;                                                      // found again 3 ms later: still the same note
                const bool stored = again.count() == 2 && again.find (0, nearly).has_value() && ! again.find (1, found.notes[3]).has_value();

                const auto autoPlan = Harmony::planPart (0, found, ctx);
                const auto edited = Harmony::planPart (0, found, ctx, again);
                int differ = 0;
                for (size_t i = 0; i < autoPlan.size(); ++i) differ += autoPlan[i] != edited[i] ? 1 : 0;
                const bool planned = differ == 1 && edited[3] == autoPlan[3] + 2;

                Harmony::ChordSpan cMajor; cMajor.upper = { 0, 4, 7 }; cMajor.bass = 0;
                Theory::Key keyC;
                const bool steps = Harmony::chordToneStep (64, &cMajor, keyC, 1) == 67 && Harmony::chordToneStep (64, &cMajor, keyC, -1) == 60
                                && Harmony::chordToneStep (64, nullptr, keyC, 1) == 65 && Harmony::chordToneStep (60, nullptr, keyC, -1) == 59;
                std::cout << "  moved notes: kept with the clip (\"" << e.toString() << "\"), only that note changes, chord-note steps E4 -> G4 / C4"
                          << (stored && planned && steps ? "  ok" : "  FAILED") << std::endl;

                // Sung with the change: the moved note comes out at its new pitch, the others as before
                const auto out = folder.getChildFile ("harmony_edited_alto.wav");
                const bool ok = Harmony::renderPart (src, found, ctx, 0, 1, 0.0f, out, {}, again);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (ok ? fm.createReaderFor (out) : nullptr);
                int right = 0;
                double movedCents = 1000.0;
                if (rd != nullptr)
                {
                    juce::AudioBuffer<float> bb ((int) rd->numChannels, (int) rd->lengthInSamples);
                    rd->read (&bb, 0, bb.getNumSamples(), 0, true, true);
                    const auto got = Harmony::findMelody (bb, rd->sampleRate);
                    for (int k = 0; k < count; ++k)
                    {
                        std::vector<float> v;
                        for (size_t fr = 0; fr < got.pitch.size(); ++fr)
                        {
                            const auto t = got.firstFrameSec + (double) fr * got.frameSec;
                            if (std::abs (t - (0.95 + k)) < 0.25 && got.pitch[fr] > 0.0f) v.push_back (got.pitch[fr]);
                        }
                        if (v.empty()) continue;
                        std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                        const double cents = std::abs (v[v.size() / 2] - edited[(size_t) k]) * 100.0;
                        if (cents < 40.0) ++right;
                        if (k == 3) movedCents = cents;
                    }
                }
                std::cout << "  sung with the change: moved note " << juce::roundToInt (movedCents) << " cents from its new pitch, "
                          << right << " of " << count << " notes right" << (ok && movedCents < 30.0 && right >= count - 1 ? "  ok" : "  FAILED") << std::endl;
            }

            struct PartCase { int part, singers; float loose; const char* name; double maxCents, maxMs; int minRight; };
            const PartCase pcs[] = {
                { 0, 1, 0.0f, "alto",  25.0, 40.0, 8 },
                { 1, 1, 0.0f, "tenor", 25.0, 40.0, 8 },
                { 2, 1, 0.0f, "bass (shifted down up to 19 semitones)", 30.0, 45.0, 8 },
                { 4, 1, 0.0f, "third above", 25.0, 40.0, 8 },
                { 0, 3, 1.0f, "alto, choir of 3 singers (loose)", 1000.0, 1000.0, 7 },
            };
            for (auto& pc : pcs)
            {
                const auto out = folder.getChildFile (juce::String ("harmony_part_") + juce::String (pc.part) + "_" + juce::String (pc.singers) + ".wav");
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                const bool ok = Harmony::renderPart (src, found, ctx, pc.part, pc.singers, pc.loose, out);
                const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
                double cents = 0.0, startMs = 0.0;
                int right = 0;
                const bool finite = ok && measure (out, pc.part, pc.singers, cents, startMs, right);
                std::cout << "  " << pc.name << ": " << right << " of " << count << " notes in tune, worst " << juce::roundToInt (cents)
                          << " cents, starts within " << juce::roundToInt (startMs) << " ms, " << juce::String (9.5 * pc.singers * 1000.0 / ms, 1) << "x real time"
                          << (finite && right >= pc.minRight && cents <= pc.maxCents && startMs <= pc.maxMs ? "  ok" : "  FAILED") << std::endl;

                if (pc.singers > 1)
                {
                    juce::AudioFormatManager fm; fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                    juce::AudioBuffer<float> bb (2, (int) rd->lengthInSamples);
                    rd->read (&bb, 0, bb.getNumSamples(), 0, true, true);
                    double lr = 0.0, ll = 0.0, rr = 0.0;
                    for (int i = 0; i < bb.getNumSamples(); ++i)
                    {
                        const double l = bb.getSample (0, i), r = bb.getSample (1, i);
                        lr += l * r; ll += l * l; rr += r * r;
                    }
                    const auto corr = lr / std::sqrt (ll * rr + 1.0e-12);
                    const auto peak = bb.getMagnitude (0, bb.getNumSamples());
                    std::cout << "  choir stack: stereo " << rd->numChannels << " ch, left/right likeness " << juce::String (corr, 2)
                              << ", peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB"
                              << (rd->numChannels == 2 && corr < 0.97 && corr > 0.3 && peak < 1.0f ? "  ok" : "  FAILED") << std::endl;
                }
            }

            // 3. In a song: tracks under the lead, a Choir bus, again = same tracks, remove
            {
                auto editFile = folder.getChildFile ("harmony.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->tempoSequence.getTempos()[0]->setBpm (120.0);
                te::EditFileOperations (*edit).save (true, true, false);
                edit->ensureNumberOfAudioTracks (2);
                auto* lead = te::getAudioTracks (*edit)[0];
                lead->setName ("Lead");
                lead->getVolumePlugin()->setVolumeDb (-8.0f);
                te::getAudioTracks (*edit)[1]->setName ("Keys");
                auto clip = lead->insertWaveClip ("lead", src, { { te::TimePosition(), te::TimePosition::fromSeconds (9.5) }, {} }, false);
                for (int k = 0; k < count; ++k)
                {
                    Theory::Chord ch; ch.root = chordRoots[k];
                    ChordTrack::add (*edit, ch, 1.0 + 2.0 * k, 2.0);
                }
                const auto info = Harmony::prepare (*clip, Theory::Key());
                bool chordsOk = info.ok && info.context.chords.size() == (size_t) count
                                && std::abs (info.context.chords[2].start - 2.5) < 0.001 && info.context.chords[2].bass == 5;

                Harmony::Settings s;
                s.parts = { 0, 1, 2 };
                const auto problem = Harmony::generate (*clip, Theory::Key(), s);
                auto tracks = te::getAudioTracks (*edit);
                juce::StringArray names;
                for (auto* t : tracks) names.add (t->getName());
                auto* bus = Mixing::getBusOf (*tracks[1]);
                const bool placed = problem.isEmpty() && names[1] == "Alto" && names[2] == "Tenor" && names[3] == "Bass" && names[4] == "Keys"
                                    && bus != nullptr && Mixing::getBusOf (*tracks[3]) == bus && Mixing::getBusOf (*lead) == nullptr
                                    && tracks[1]->getClips().size() == 1 && Harmony::findHarmonyTracks (*clip).size() == 3;
                std::cout << "  in a song: chords read " << (chordsOk ? "ok" : "FAILED") << ", tracks " << names.joinIntoString (", ")
                          << (placed ? "  ok" : "  FAILED") << (problem.isNotEmpty() ? " (" + problem + ")" : juce::String()) << std::endl;

                // Again, after changing a chord: the same tracks are used, the new chord is followed
                ChordTrack::clearRange (*edit, 1.0, 3.0);
                { Theory::Chord ch; ch.root = 9; ch.quality = "m"; ChordTrack::add (*edit, ch, 1.0, 2.0); }     // Am under the first G
                s.parts = { 0, 1, 2, 4 };
                Harmony::generate (*clip, Theory::Key(), s);
                const auto again = Harmony::findHarmonyTracks (*clip);
                int clipsOnAlto = 0;
                for (auto* t : again) if (t->getName() == "Alto") clipsOnAlto = t->getClips().size();
                int buses = 0;
                for (auto* t : te::getAudioTracks (*edit)) if (Mixing::isGroupBus (*t)) ++buses;
                const auto plan = Harmony::planPart (0, found, Harmony::prepare (*clip, Theory::Key()).context);
                std::cout << "  again: " << again.size() << " harmony tracks (want 4), " << clipsOnAlto << " clip on the alto, " << buses << " choir bus, "
                          << "alto under G over Am = " << Theory::midiNoteName (plan[0], {})
                          << (again.size() == 4 && clipsOnAlto == 1 && buses == 1 && plan[0] == 64 ? "  ok" : "  FAILED") << std::endl;

                // The song plays with the harmonies (not silent, no clipping)
                auto out = folder.getChildFile ("harmony_song.wav");
                out.deleteFile();
                te::Renderer::renderToFile (*edit, out, false);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                float lo = 0, hi = 0, lo2 = 0, hi2 = 0;
                if (rd != nullptr) rd->readMaxLevels (0, rd->lengthInSamples, lo, hi, lo2, hi2);
                const auto peak = juce::jmax (std::abs (lo), hi, std::abs (lo2), hi2);
                std::cout << "  song with the choir: peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB"
                          << (peak > 0.05f && peak < 1.0f ? "  ok" : "  FAILED") << std::endl;

                // Opening the song again tidies up parts from the first run (nothing uses them now)
                {
                    const auto removedFiles = Harmony::tidyUp (*edit);
                    bool kept = true;
                    for (auto* t : Harmony::findHarmonyTracks (*clip))
                        for (auto* c : t->getClips())
                            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) kept = kept && w->getOriginalFile().existsAsFile();
                    const auto left = Harmony::folderFor (src).findChildFiles (juce::File::findFiles, false, "*.wav").size();
                    std::cout << "  tidy up: " << removedFiles << " old part files deleted, " << left << " in use kept"
                              << (removedFiles >= 3 && left == 4 && kept ? "  ok" : "  FAILED") << std::endl;
                }

                Harmony::removeHarmonies (*clip);
                std::cout << "  removed: " << (Harmony::findHarmonyTracks (*clip).isEmpty() ? "ok" : "FAILED") << std::endl;

                clip->setSpeedRatio (1.5);
                const auto refused = Harmony::prepare (*clip, Theory::Key());
                std::cout << "  sped-up clip refused: " << (! refused.ok && refused.problem.isNotEmpty() ? "ok" : "FAILED") << std::endl;
            }
        }


        //======================================================================
        //  Plan Step 20: backing players and the guitar
        //======================================================================
        void backingTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "backing band:" << std::endl;

            // 1. The guitar is in tune, and letting go mutes the string
            {
                const auto out = folder.getChildFile ("guitar_notes.wav");
                const int notes[] = { 45, 64, 76 };
                render (engine, out, GuitarPlugin::xmlTypeName, [] (te::Plugin&) {},
                        [&] (te::MidiList& seq)
                        {
                            for (int i = 0; i < 3; ++i)
                                seq.addNote (notes[i], te::BeatPosition::fromBeats (i * 1.5), te::BeatDuration::fromBeats (1.2), 100, 0, nullptr);
                            seq.addNote (57, te::BeatPosition::fromBeats (4.5), te::BeatDuration::fromBeats (0.15), 100, 0, nullptr);    // a short "chick"
                        }, 5.0);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                const double sr = rd->sampleRate;
                const auto mel = Harmony::findMelody (b, sr);
                double worst = 0.0;
                int found = 0;
                for (int i = 0; i < 3; ++i)
                {
                    std::vector<float> v;
                    for (size_t f = 0; f < mel.pitch.size(); ++f)
                    {
                        const auto t = mel.firstFrameSec + (double) f * mel.frameSec;
                        if (t > i * 1.0 + 0.15 && t < i * 1.0 + 0.6 && mel.pitch[f] > 0.0f) v.push_back (mel.pitch[f]);
                    }
                    if (v.empty()) continue;
                    std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                    worst = std::max (worst, std::abs (v[v.size() / 2] - notes[i]) * 100.0);
                    ++found;
                }
                auto rms = [&] (double from, double to)
                {
                    double e = 1.0e-12; int n = 0;
                    for (int i = (int) (from * sr); i < (int) (to * sr) && i < b.getNumSamples(); ++i, ++n) e += b.getSample (0, i) * b.getSample (0, i);
                    return juce::Decibels::gainToDecibels ((float) std::sqrt (e / juce::jmax (1, n)));
                };
                const auto ring = rms (3.02, 3.1), muted = rms (3.35, 3.45), peak = b.getMagnitude (0, b.getNumSamples());
                bool finite = true;
                for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (0, i));
                std::cout << "  guitar: " << found << " of 3 notes in tune (worst " << juce::roundToInt (worst) << " cents), muted after letting go: "
                          << juce::roundToInt (ring - muted) << " dB quieter, peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB"
                          << (finite && found == 3 && worst < 15.0 && ring - muted > 25.0 && peak < 1.0f && peak > 0.05f ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Every style: patterns fit their bar, the drum groove exists
            {
                int bad = 0;
                for (auto& st : Backing::styles())
                {
                    const int steps = st.numerator * st.stepsPerBeat;
                    bool grooveOk = false;
                    for (auto& g : Grooves::all()) grooveOk = grooveOk || juce::String (g.name) == st.groove;
                    bool ok = grooveOk;
                    for (int p = 0; p < 4; ++p)
                        for (int v = 0; v < 2; ++v)
                            ok = ok && (int) std::strlen (st.patterns[p][v]) == steps;
                    if (! ok) { ++bad; std::cout << "  style " << st.name << ": FAILED" << std::endl; }
                }
                std::cout << "  styles: " << Backing::styles().size() << " checked" << (bad == 0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Praise in C: Verse (bars 1-4), Chorus (bars 5-8); C F G Am | C F G7 C(ending)
            Theory::Key key;
            auto chord = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            std::vector<ChordTrack::Event> events;
            const Theory::Chord prog[] = { chord (0, ""), chord (5, ""), chord (7, ""), chord (9, "m"), chord (0, ""), chord (5, ""), chord (7, "7"), chord (0, "") };
            for (int i = 0; i < 8; ++i) { ChordTrack::Event e; e.chord = prog[i]; e.start = i * 4.0; e.length = 4.0; events.push_back (e); }
            std::vector<Backing::SectionSpan> sections { { 0.0, 16.0, "Verse" }, { 16.0, 32.0, "Chorus" } };
            Backing::Settings s;
            s.humanise = 0.0f;
            const auto parts = Backing::arrange (events, sections, key, 4.0, s);

            auto chordAt = [&] (double beat) { int i = 0; for (int k = 0; k < 8; ++k) if (events[(size_t) k].start <= beat + 1.0e-6) i = k; return i; };
            auto inChord = [&] (int pitch, int ci, bool gospelColours)
            {
                auto u = events[(size_t) ci].chord; u.bass = -1;
                auto pcs = Theory::chordPitchClasses (u, key);
                if (gospelColours)          // the piano's gospel voicing adds 9ths and 6ths on purpose
                    for (auto v : Theory::voice (events[(size_t) ci].chord, key, Theory::Voicing::gospel, Theory::LeftHand::root, 0))
                        pcs.push_back (v % 12);
                return std::find (pcs.begin(), pcs.end(), ((pitch % 12) + 12) % 12) != pcs.end();
            };
            const char* names[] = { "bass", "piano", "organ", "guitar", "drums" };
            const int lo[] = { 28, 36, 48, 52, 35 }, hi[] = { 52, 96, 90, 96, 60 };
            for (auto& part : parts)
            {
                int wrong = 0, outOfRange = 0, rootsOk = 0, roots = 0, verse = 0, chorus = 0;
                double verseVel = 0.0, chorusVel = 0.0;
                for (auto& n : part.notes)
                {
                    if (n.pitch < lo[part.player] || n.pitch > hi[part.player]) ++outOfRange;
                    if (n.start >= 14.0 - 1.0e-6 && n.start < 16.0) continue;       // the fill
                    if (n.start < 16.0) { ++verse; verseVel += n.velocity; } else if (n.start < 28.0) { ++chorus; chorusVel += n.velocity; }
                    if (part.player == Backing::drums) continue;
                    const int ci = chordAt (n.start + 0.02), cn = juce::jmin (7, ci + 1);
                    if (part.player == Backing::bass)
                    {
                        if (std::abs (n.start - events[(size_t) ci].start) < 0.02)
                        {
                            ++roots;
                            if (((n.pitch % 12) + 12) % 12 == (events[(size_t) ci].chord.root % 12)) ++rootsOk;
                        }
                        continue;
                    }
                    const bool g = part.player == Backing::keys;
                    if (! inChord (n.pitch, ci, g) && ! inChord (n.pitch, cn, g)) ++wrong;
                }
                const bool ok = part.notes.size() > 10 && wrong == 0 && outOfRange == 0 && (part.player != Backing::bass || (roots >= 7 && rootsOk == roots))
                                && (part.player == Backing::organ || part.player == Backing::drums || chorus * 12 > verse * 12 * 1)
                                && (part.player != Backing::drums || chorusVel / juce::jmax (1, chorus) > verseVel / juce::jmax (1, verse) + 8.0);
                std::cout << "  " << names[part.player] << ": " << part.notes.size() << " notes, " << wrong << " outside the chord, " << outOfRange << " out of range"
                          << (part.player == Backing::bass ? ", roots on chord changes " + juce::String (rootsOk) + "/" + juce::String (roots) : juce::String())
                          << ", verse " << verse << " / chorus " << chorus << " notes" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // Fill before the chorus, crash on it; the ending
            {
                auto find = [&] (int player) -> const Backing::Part* { for (auto& p : parts) if (p.player == player) return &p; return nullptr; };
                std::vector<int> walk, run;
                bool toms = false, crash = false;
                for (auto& n : find (Backing::bass)->notes)  if (n.start >= 14.0 - 1.0e-6 && n.start < 16.0) walk.push_back (n.pitch);
                for (auto& n : find (Backing::keys)->notes)  if (n.start >= 14.0 - 1.0e-6 && n.start < 16.0) run.push_back (n.pitch);
                for (auto& n : find (Backing::drums)->notes)
                {
                    if (n.start >= 14.0 && n.start < 16.0 && (n.pitch == 50 || n.pitch == 47 || n.pitch == 45 || n.pitch == 43)) toms = true;
                    if (std::abs (n.start - 16.0) < 0.01 && n.pitch == 49) crash = true;
                }
                const bool walkUp = walk.size() == 4 && std::is_sorted (walk.begin(), walk.end()) && walk.back() < 40 && (36 - walk.back()) <= 2;
                const bool runUp = run.size() == 8 && std::is_sorted (run.begin(), run.end());
                std::cout << "  fill before the chorus: bass walk-up " << (walkUp ? "yes" : "no") << ", piano run " << (runUp ? "yes" : "no")
                          << ", drum fill " << (toms ? "yes" : "no") << ", crash on the chorus " << (crash ? "yes" : "no")
                          << (walkUp && runUp && toms && crash ? "  ok" : "  FAILED") << std::endl;

                int together = 0;
                for (auto& p : parts)
                    for (auto& n : p.notes)
                        if (std::abs (n.start - 28.0) < 0.05 && (p.player == Backing::drums || n.length > 3.5)) { ++together; break; }
                std::cout << "  ending: " << together << " of 5 players on the last chord" << (together == 5 ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Every style in its own time signature: notes for all players, inside the chords
            {
                int bad = 0;
                for (int si = 0; si < (int) Backing::styles().size(); ++si)
                {
                    const auto& st = Backing::styles()[(size_t) si];
                    const double bpb = st.numerator;
                    std::vector<ChordTrack::Event> ev;
                    for (int i = 0; i < 6; ++i) { ChordTrack::Event e; e.chord = prog[i]; e.start = i * bpb; e.length = bpb; ev.push_back (e); }
                    Backing::Settings ss;
                    ss.style = si;
                    const auto pp = Backing::arrange (ev, { { 0.0, 3 * bpb, "Verse" }, { 3 * bpb, 6 * bpb, "Chorus" } }, key, bpb, ss);
                    bool ok = pp.size() == 5;
                    for (auto& p : pp)
                    {
                        ok = ok && ! p.notes.empty();
                        for (auto& n : p.notes)
                            ok = ok && n.start >= 0.0 && n.start < 6 * bpb && n.length > 0.0 && n.start + n.length <= 6 * bpb + 2.05;   // 1.46: the last chord fades on up to 2 beats
                    }
                    if (! ok) { ++bad; std::cout << "  " << st.name << ": FAILED" << std::endl; }
                }
                std::cout << "  every style plays: " << (bad == 0 ? "ok" : "FAILED") << std::endl;
            }

            // 5. In a song: the right tracks, again = replaced, remove; it plays
            {
                auto editFile = folder.getChildFile ("band.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->tempoSequence.getTempos()[0]->setBpm (110.0);
                edit->ensureNumberOfAudioTracks (1);
                auto* keysTrack = te::getAudioTracks (*edit)[0];
                keysTrack->setName ("Keys");
                if (auto p = edit->getPluginCache().createNewPlugin (StudioKeysPlugin::xmlTypeName, {}))
                    keysTrack->pluginList.insertPlugin (p, 0, nullptr);
                keysTrack->insertMIDIClip ("Chords (from Chord Track)", te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (4.0)), nullptr);
                for (int i = 0; i < 8; ++i) ChordTrack::add (*edit, prog[i], i * 4.0, 4.0);
                edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, "Verse",
                    te::TimeRange (te::TimePosition(), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0))), nullptr);
                edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, "Chorus",
                    te::TimeRange (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (32.0))), nullptr);

                const auto report = Backing::apply (*edit, key, 4.0, s);
                auto countBand = [&]
                {
                    int n = 0, chordsToNotes = 0;
                    for (auto* t : te::getAudioTracks (*edit))
                        for (auto* c : t->getClips())
                        {
                            if (Backing::isBandClip (*c)) ++n;
                            if (c->getName() == "Chords (from Chord Track)") ++chordsToNotes;
                        }
                    return std::make_pair (n, chordsToNotes);
                };
                juce::StringArray trackNames;
                for (auto* t : te::getAudioTracks (*edit)) trackNames.add (t->getName());
                const auto first = countBand();
                const bool keysUsed = Backing::findTrackFor (*edit, Backing::keys) == keysTrack;
                std::cout << "  in a song: tracks " << trackNames.joinIntoString (", ") << "; " << first.first << " band clips"
                          << (trackNames.size() == 5 && first.first == 5 && first.second == 0 && keysUsed ? "  ok" : "  FAILED") << std::endl;

                Backing::Settings s2 = s;
                s2.style = 4;                 // Makossa
                Backing::apply (*edit, key, 4.0, s2);
                const auto again = countBand();
                std::cout << "  again with another style: " << te::getAudioTracks (*edit).size() << " tracks, " << again.first << " band clips"
                          << (te::getAudioTracks (*edit).size() == 5 && again.first == 5 ? "  ok" : "  FAILED") << std::endl;

                auto out = folder.getChildFile ("band_song.wav");
                out.deleteFile();
                te::Renderer::renderToFile (*edit, out, false);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                float l1 = 0, h1 = 0, l2 = 0, h2 = 0;
                if (rd != nullptr) rd->readMaxLevels (0, rd->lengthInSamples, l1, h1, l2, h2);
                const auto peak = juce::jmax (std::abs (l1), h1, std::abs (l2), h2);
                std::cout << "  the band plays: " << juce::String (rd != nullptr ? rd->lengthInSamples / rd->sampleRate : 0.0, 1) << " s, peak "
                          << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB" << (peak > 0.02f ? "  ok" : "  FAILED") << std::endl;

                // Chords to notes after the band: it replaces the band's bass and keys, never plays on top of them
                // (two bass lines at once dragged and blurred, reported in a Makossa song)
                {
                    ChordTrack::NotesOptions o;
                    const auto msg = ChordTrack::chordsToNotes (*edit, key, o);
                    auto clipsOn = [&] (const juce::String& name)
                    {
                        int n = 0;
                        for (auto* t : te::getAudioTracks (*edit)) if (t->getName() == name) n += t->getClips().size();
                        return n;
                    };
                    const auto after = countBand();
                    const bool ok = clipsOn ("Bass") == 1 && clipsOn ("Keys") == 1 && after.first == 3 && after.second == 2 && msg.contains ("replace the band");
                    std::cout << "  Chords to notes after the band: one part each on Bass (" << clipsOn ("Bass") << ") and Keys (" << clipsOn ("Keys")
                              << "), the drums, organ and guitar stay (" << after.first << ")" << (ok ? "  ok" : "  FAILED") << std::endl;
                    Backing::apply (*edit, key, 4.0, s2);
                    const auto back = countBand();
                    std::cout << "  Make the band again: " << back.first << " band clips, " << back.second << " Chords to notes clips"
                              << (back.first == 5 && back.second == 0 ? "  ok" : "  FAILED") << std::endl;
                }

                const auto removed = Backing::remove (*edit);
                std::cout << "  removed: " << removed << (removed == 5 && countBand().first == 0 ? "  ok" : "  FAILED") << std::endl;
                std::cout << "  report: " << report << std::endl;
            }
        }


        //======================================================================
        //  1.8: the electric piano (Rhodes), built from synthesis
        //======================================================================
        juce::AudioBuffer<float> readWav (const juce::File& f, double& sr)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            juce::AudioBuffer<float> b;
            if (r == nullptr) return b;
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            return b;
        }

        double rmsDb (const juce::AudioBuffer<float>& b, int ch, double sr, double from, double to)
        {
            const int s0 = juce::jlimit (0, b.getNumSamples(), (int) (from * sr)), s1 = juce::jlimit (0, b.getNumSamples(), (int) (to * sr));
            if (s1 <= s0) return -200.0;
            return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (ch, s0, s1 - s0), -200.0);
        }

        // The level of one frequency (a Goertzel filter with a Hann window), in dB
        double toneDb (const juce::AudioBuffer<float>& b, double sr, double hz, double from, double to)
        {
            const int s0 = (int) (from * sr), n = (int) ((to - from) * sr);
            if (n <= 0 || s0 + n > b.getNumSamples()) return -200.0;
            const double w = 2.0 * juce::MathConstants<double>::pi * hz / sr, c = 2.0 * std::cos (w);
            double q1 = 0.0, q2 = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double win = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (n - 1));
                const double x = 0.5 * (b.getSample (0, s0 + i) + (b.getNumChannels() > 1 ? b.getSample (1, s0 + i) : b.getSample (0, s0 + i))) * win;
                const double q0 = c * q1 - q2 + x;
                q2 = q1; q1 = q0;
            }
            const double mag = std::sqrt (q1 * q1 + q2 * q2 - c * q1 * q2) / (n * 0.25);
            return juce::Decibels::gainToDecibels (mag, -200.0);
        }

        void rhodesTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "electric piano (Rhodes):" << std::endl;
            const double beat = 60.0 / 90.0;          // render() plays at 90 BPM
            auto beats = [&] (double seconds) { return te::BeatPosition::fromBeats (seconds / beat); };
            auto len = [&] (double seconds) { return te::BeatDuration::fromBeats (seconds / beat); };
            auto plain = [] (float tremDepth) { return [tremDepth] (te::Plugin& p) { auto& r = dynamic_cast<RhodesPlugin&> (p); r.tremDepth = tremDepth; r.drive = 0.0f; }; };

            // 1. Soft is round, hard barks: more harmonics (2nd and 3rd) next to the note when played hard
            double sr = 44100.0;
            const auto soft = folder.getChildFile ("rhodes_soft.wav"), hard = folder.getChildFile ("rhodes_hard.wav");
            render (engine, soft, RhodesPlugin::xmlTypeName, plain (0.0f), [&] (te::MidiList& m) { m.addNote (60, beats (0.0), len (2.0), 25, 0, nullptr); }, 2.5);
            render (engine, hard, RhodesPlugin::xmlTypeName, plain (0.0f), [&] (te::MidiList& m) { m.addNote (60, beats (0.0), len (2.0), 125, 0, nullptr); }, 2.5);
            const auto a = readWav (soft, sr), b = readWav (hard, sr);
            const double f0 = 261.63;
            auto harmonics = [&] (const juce::AudioBuffer<float>& x)
            {
                const auto h1 = toneDb (x, sr, f0, 0.3, 0.8), h2 = toneDb (x, sr, 2 * f0, 0.3, 0.8), h3 = toneDb (x, sr, 3 * f0, 0.3, 0.8);
                const auto sum = juce::Decibels::gainToDecibels (std::sqrt (std::pow (10.0, h2 / 10.0) + std::pow (10.0, h3 / 10.0)), -200.0);
                return std::pair<double, double> { h1, sum - h1 };
            };
            const auto hs = harmonics (a), hh = harmonics (b);
            const bool ok1 = hh.second > hs.second + 6.0 && hh.first > hs.first + 6.0 && hs.second < -12.0;
            std::cout << "  middle C soft: harmonics " << juce::String (hs.second, 1) << " dB under the note; hard: " << juce::String (hh.second, 1)
                      << " dB (the bark), " << juce::String (hh.first - hs.first, 1) << " dB louder" << (ok1 ? "  ok" : "  FAILED") << std::endl;

            // 2. The bell: high overtone (7x) at the start, gone a moment later
            const auto bellStart = toneDb (b, sr, 7.04 * f0, 0.005, 0.06), bellLater = toneDb (b, sr, 7.04 * f0, 1.0, 1.3);
            std::cout << "  the bell at 7x: " << juce::String (bellStart, 1) << " dB at the strike, " << juce::String (bellLater, 1) << " dB after 1 s"
                      << (bellStart > bellLater + 20.0 ? "  ok" : "  FAILED") << std::endl;

            // 3. It rings and fades like a tine: bass notes ring longer than treble notes; the damper stops it
            const auto ring = folder.getChildFile ("rhodes_ring.wav");
            render (engine, ring, RhodesPlugin::xmlTypeName, plain (0.0f), [&] (te::MidiList& m)
            {
                m.addNote (40, beats (0.0), len (4.0), 100, 0, nullptr);       // E2
                m.addNote (88, beats (5.0), len (4.0), 100, 0, nullptr);       // E6
                m.addNote (64, beats (10.0), len (0.5), 100, 0, nullptr);      // E4, released after 0.5 s
            }, 12.0);
            const auto r = readWav (ring, sr);
            const auto bassDrop = rmsDb (r, 0, sr, 0.1, 0.4) - rmsDb (r, 0, sr, 3.0, 3.3);
            const auto trebleDrop = rmsDb (r, 0, sr, 5.1, 5.4) - rmsDb (r, 0, sr, 8.0, 8.3);
            const auto afterRelease = rmsDb (r, 0, sr, 10.1, 10.4) - rmsDb (r, 0, sr, 11.0, 11.3);
            const bool ok3 = bassDrop > 6.0 && bassDrop < 22.0 && trebleDrop > bassDrop + 15.0 && afterRelease > 40.0;
            std::cout << "  fades in 3 s: bass E2 " << juce::String (bassDrop, 1) << " dB, treble E6 " << juce::String (trebleDrop, 1)
                      << " dB; let go: " << juce::String (afterRelease, 1) << " dB down in half a second" << (ok3 ? "  ok" : "  FAILED") << std::endl;

            // 4. The sustain pedal holds the note after the key is let go
            const auto ped = folder.getChildFile ("rhodes_pedal.wav");
            render (engine, ped, RhodesPlugin::xmlTypeName, plain (0.0f), [&] (te::MidiList& m)
            {
                m.addControllerEvent (beats (0.02), 64, 127 << 7, nullptr);     // Tracktion keeps 14-bit values
                m.addNote (60, beats (0.05), len (0.3), 100, 0, nullptr);
                m.addControllerEvent (beats (2.0), 64, 0, nullptr);
            }, 3.0);
            const auto pd = readWav (ped, sr);
            const auto held = rmsDb (pd, 0, sr, 1.2, 1.5), afterPedal = rmsDb (pd, 0, sr, 2.6, 2.9);
            std::cout << "  sustain pedal: still sounding 1 s after the key is let go (" << juce::String (held, 1) << " dB), stops with the pedal ("
                      << juce::String (afterPedal, 1) << " dB)" << (held > -40.0 && afterPedal < held - 35.0 ? "  ok" : "  FAILED") << std::endl;

            // 5. Tremolo: the sound moves between left and right
            const auto trem = folder.getChildFile ("rhodes_trem.wav");
            render (engine, trem, RhodesPlugin::xmlTypeName, [] (te::Plugin& p) { auto& rp = dynamic_cast<RhodesPlugin&> (p); rp.tremDepth = 0.8f; rp.tremRate = 4.0f; },
                    [&] (te::MidiList& m) { m.addNote (48, beats (0.0), len (2.0), 100, 0, nullptr); }, 2.2);
            const auto t = readWav (trem, sr);
            // The level difference between left and right swings back and forth about 4 times a second
            std::vector<double> diff;
            for (double x = 0.2; x < 1.7; x += 0.01) diff.push_back (rmsDb (t, 0, sr, x, x + 0.01) - rmsDb (t, 1, sr, x, x + 0.01));
            const auto [lo, hi] = std::minmax_element (diff.begin(), diff.end());
            int crossings = 0;
            for (size_t i = 1; i < diff.size(); ++i) if ((diff[i - 1] < 0.0) != (diff[i] < 0.0)) ++crossings;
            const auto swing = *hi - *lo;
            std::cout << "  tremolo: left and right swing " << juce::String (swing, 1) << " dB apart, " << crossings << " crossings in 1.5 s (4 Hz: about 12)"
                      << (swing > 10.0 && crossings >= 9 && crossings <= 15 ? "  ok" : "  FAILED") << std::endl;

            // 6. A big chord played hard: loud enough, no clipping; 24 voices of fast playing stay well under real time
            const auto chord = folder.getChildFile ("rhodes_chord.wav");
            const auto start = juce::Time::getMillisecondCounterHiRes();
            render (engine, chord, RhodesPlugin::xmlTypeName, [] (te::Plugin&) {}, [&] (te::MidiList& m)
            {
                const int notes[] = { 36, 48, 55, 59, 62, 64, 67, 71 };
                for (int k = 0; k < 16; ++k)
                    for (auto n : notes) m.addNote (n, beats (k * 1.0), len (1.5), 127, 0, nullptr);
            }, 18.0);
            const auto ms = juce::Time::getMillisecondCounterHiRes() - start;
            const auto c = readWav (chord, sr);
            const auto peak = c.getMagnitude (0, c.getNumSamples());
            bool finite = true;
            for (int ch = 0; ch < c.getNumChannels(); ++ch)
                for (int i = 0; i < c.getNumSamples(); i += 7) finite = finite && std::isfinite (c.getSample (ch, i));
            std::cout << "  8-note chord played hard 16 times: peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB, 18 s rendered in "
                      << juce::roundToInt (ms) << " ms" << (finite && peak < 0.99f && peak > 0.1f && ms < 9000.0 ? "  ok" : "  FAILED") << std::endl;

            // 8. The organ's tube preamp: driving it adds warmth (even harmonics), and a big chord keeps the same loudness range
            auto organCase = [&] (const char* name, float drv, std::vector<int> notes)
            {
                const auto f = folder.getChildFile (name);
                render (engine, f, OrganPlugin::xmlTypeName, [drv] (te::Plugin& p)
                {
                    auto& o = dynamic_cast<OrganPlugin&> (p);
                    for (int d = 0; d < 9; ++d) o.drawbars[(size_t) d] = d == 2 ? 8 : 0;     // 8' only: a near-pure tone
                    o.leslie = 0; o.vibrato = 0; o.click = 0.0f; o.percOn = false; o.drive = drv;
                }, [&] (te::MidiList& m) { for (auto n : notes) m.addNote (n, beats (0.0), len (1.5), 110, 0, nullptr); }, 1.7);
                return readWav (f, sr);
            };
            const auto clean = organCase ("organ_tube_clean.wav", 0.0f, { 48, 52, 55, 60, 64, 67 });
            const auto driven = organCase ("organ_tube_driven.wav", 1.0f, { 48, 52, 55, 60, 64, 67 });
            // Difference tones and even harmonics: the octave above the low C (C4 is played, so measure 2x of G3: 392 Hz -> D5 587 is not played)
            const auto evenClean = toneDb (clean, sr, 2.0 * 196.0 * 1.5, 0.3, 1.2), evenDriven = toneDb (driven, sr, 2.0 * 196.0 * 1.5, 0.3, 1.2);
            const auto loudClean = rmsDb (clean, 0, sr, 0.3, 1.2), loudDriven = rmsDb (driven, 0, sr, 0.3, 1.2);
            std::cout << "  organ tube drive: new tones from the chord " << juce::String (evenClean, 1) << " -> " << juce::String (evenDriven, 1)
                      << " dB; loudness " << juce::String (loudClean, 1) << " -> " << juce::String (loudDriven, 1) << " dB"
                      << (evenDriven > evenClean + 12.0 && loudDriven - loudClean > 0.0 && loudDriven - loudClean < 12.0 && loudClean > -40.0 ? "  ok" : "  FAILED") << std::endl;

            // 7. Presets are distinct and saved with the song
            std::cout << "  presets: " << (int) RhodesPlugin::presets().size() << ", the band can use it: "
                      << (std::find (Backing::soundsFor (Backing::keys).begin(), Backing::soundsFor (Backing::keys).end(), juce::String ("rhodes")) != Backing::soundsFor (Backing::keys).end() ? "yes  ok" : "no  FAILED")
                      << std::endl;
        }

        //======================================================================
        //  1.25: sing to notes, and the band's melody player
        //======================================================================
        void tempoMapTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "tempo and time-signature changes (1.27):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            auto near = [] (double a, double b, double tol = 0.01) { return std::abs (a - b) < tol; };
            auto editFile = folder.getChildFile ("tempomap.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            auto& ts = edit->tempoSequence;
            ts.getTempos()[0]->setBpm (90.0);
            auto T = [&] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)).inSeconds(); };
            edit->ensureNumberOfAudioTracks (2);
            auto* keys = te::getAudioTracks (*edit)[0];
            auto clip = keys->insertMIDIClip ("Chorus keys", te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (40.0)), ts.toTime (te::BeatPosition::fromBeats (48.0))), nullptr);

            // A jump to 120 BPM at bar 9 (beat 32); the change lands on the bar even when asked mid-bar
            TempoMap::setTempoChange (*edit, 33.5, 120.0, 0);
            const auto list = TempoMap::tempos (*edit);
            ok (list.size() == 2 && near (list[1].beat, 32.0) && near (list[1].bpm, 120.0),
                "jump: 120 BPM from bar " + juce::String (list.size() > 1 ? TempoMap::barIndexAt (*edit, list[1].beat) + 1 : 0) + " (asked at beat 33.5, moved to the bar)");
            ok (near (T (32.0), 32.0 * 60.0 / 90.0) && near (T (36.0) - T (32.0), 2.0),
                "before the change a beat lasts 0.667 s, after it 0.5 s (" + juce::String ((T (36.0) - T (32.0)) / 4.0, 3) + ")");
            const auto clipBeat = ts.toBeats (clip->getPosition().getStart()).inBeats();
            ok (near (clipBeat, 40.0), "a MIDI clip in the faster part keeps its bar (beat " + juce::String (clipBeat, 2) + ")");

            // Gradual: down to 60 BPM at bar 17 (beat 64), over the 2 bars before
            TempoMap::setTempoChange (*edit, 64.0, 60.0, 2);
            const auto l2 = TempoMap::tempos (*edit);
            const auto mid = TempoMap::bpmAt (*edit, 60.0);
            ok (l2.size() == 3 && l2[2].gradual && near (l2[2].rampFrom, 56.0) && near (TempoMap::bpmAt (*edit, 55.0), 120.0, 0.5)
                    && mid < 115.0 && mid > 65.0 && near (TempoMap::bpmAt (*edit, 64.0), 60.0, 0.5),
                "gradual: 120 until bar 15, " + juce::String (mid, 1) + " BPM in between, 60 at bar 17 (the hidden start point is not listed)");
            TempoMap::removeTempoChange (*edit, 64.0);
            ok (ts.getNumTempos() == 2 && TempoMap::tempos (*edit).size() == 2 && near (TempoMap::bpmAt (*edit, 80.0), 120.0),
                "removing the gradual change removes its hidden start point too (" + juce::String (ts.getNumTempos()) + " points)");

            // Time signature: 3/4 from bar 5 (beat 16); bars after it are 3 beats long, and the engine counts the same bars
            TempoMap::setTimeSigChange (*edit, 16.0, 3, 4);
            const auto b5 = TempoMap::barStart (*edit, 4), b6 = TempoMap::barStart (*edit, 5), b7 = TempoMap::barStart (*edit, 6);
            const auto engineBar = ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (b7))).bars;
            ok (near (b5, 16.0) && near (b6, 19.0) && near (b7, 22.0) && engineBar == 6 && TempoMap::barIndexAt (*edit, 23.0) == 6,
                "3/4 from bar 5: bars start at beats 16, 19, 22; the engine agrees (bar " + juce::String (engineBar + 1) + ")");
            ok (near (TempoMap::nearestBarStart (*edit, 20.2), 19.0) && near (TempoMap::barStartAt (*edit, 21.9), 19.0),
                "snapping to the bar follows 3/4");

            // The 3/4 bars moved the tempo change at beat 32 inside a bar: it can still be changed and removed
            TempoMap::setTempoChange (*edit, 32.0, 110.0, 0);
            const auto inside = TempoMap::tempos (*edit);
            const bool keptPlace = inside.size() == 2 && near (inside[1].beat, 32.0) && near (inside[1].bpm, 110.0);
            TempoMap::removeTempoChange (*edit, 32.0);
            ok (keptPlace && TempoMap::tempos (*edit).size() == 1, "a change left inside a bar by a time-signature change can be edited and removed");

            // One 2/4 bar inside 4/4, then back (bar 3)
            auto edit2 = te::createEmptyEdit (engine, folder.getChildFile ("tempomap2.tracktionedit"));
            TempoMap::setTimeSigChange (*edit2, 8.0, 2, 4);
            TempoMap::setTimeSigChange (*edit2, 10.0, 4, 4);
            ok (near (TempoMap::barStart (*edit2, 3), 10.0) && near (TempoMap::barStart (*edit2, 4), 14.0) && TempoMap::sigs (*edit2).size() == 3,
                "a single 2/4 bar: bar 4 starts at beat 10, bar 5 at 14");
            TempoMap::setTimeSigChange (*edit2, 8.0, 4, 4);
            ok (TempoMap::sigs (*edit2).size() == 1, "changing it back to 4/4 leaves no changes (" + juce::String ((int) TempoMap::sigs (*edit2).size()) + " time signature)");

            // Undo puts the tempo map back
            {
                auto edit3 = te::createEmptyEdit (engine, folder.getChildFile ("tempomap3.tracktionedit"));
                edit3->getUndoManager().beginNewTransaction();
                TempoMap::setTempoChange (*edit3, 16.0, 140.0, 0);
                const auto before = TempoMap::tempos (*edit3).size();
                edit3->getUndoManager().undo();
                ok (before == 2 && TempoMap::tempos (*edit3).size() == 1, "undo removes the change");
            }

            // A recording after the change: its stretch follows the tempo where it is (90 -> 120 = 0.75)
            {
                const double sr = 44100.0;
                auto wav = folder.getChildFile ("tempomap_take.wav");
                juce::AudioBuffer<float> b (1, (int) sr * 2);
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (i * 0.05));
                { std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (wav, sr, 1, 24).release()); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
                const auto file4 = folder.getChildFile ("tempomap4.tracktionedit");
                auto edit4 = te::createEmptyEdit (engine, file4);
                edit4->editFileRetriever = [file4] { return file4; };
                edit4->tempoSequence.getTempos()[0]->setBpm (90.0);
                edit4->ensureNumberOfAudioTracks (1);
                auto* vt = te::getAudioTracks (*edit4)[0];
                auto early = vt->insertWaveClip ("early", wav, { { edit4->tempoSequence.toTime (te::BeatPosition::fromBeats (4.0)), te::TimeDuration::fromSeconds (2.0) } }, false);
                auto late = vt->insertWaveClip ("late", wav, { { edit4->tempoSequence.toTime (te::BeatPosition::fromBeats (40.0)), te::TimeDuration::fromSeconds (2.0) } }, false);
                for (auto* c : { early.get(), late.get() })
                    c->state.setProperty (te::IDs::source, wav.getFullPathName(), nullptr);     // the engine stores test files relative to another folder
                TempoFollow::setMode (*edit4, TempoFollow::Mode::stretch);
                TempoFollow::prepareForChange (*edit4);
                TempoFollow::changeKeepingRecordings (*edit4, [&] { TempoMap::setTempoChange (*edit4, 32.0, 120.0, 0); });
                const auto jobs = TempoFollow::jobsFor (*edit4);
                if (jobs.empty())
                    std::cout << "    (recordings " << TempoFollow::recordings (*edit4).size() << ", file " << (int) wav.existsAsFile() << " " << wav.getSize()
                              << ", clip file " << late->getOriginalFile().getFullPathName() << " " << (int) late->getOriginalFile().existsAsFile()
                              << ", takes " << Takes::count (*late) << ", auto " << (int) late->getAutoTempo() << ")" << std::endl;
                double lateRatio = 0.0, earlyRatio = 0.0;
                for (auto& j : jobs)
                {
                    if (j.clip == late->itemID) lateRatio = j.ratio;
                    if (j.clip == early->itemID) earlyRatio = j.ratio;
                }
                const auto n = TempoFollow::refreshNow (*edit4);
                const auto lateBeat = edit4->tempoSequence.toBeats (late->getPosition().getStart()).inBeats();
                ok (near (lateRatio, 0.75) && (earlyRatio == 0.0 || near (earlyRatio, 1.0)) && n >= 1 && near (lateBeat, 40.0, 0.02)
                        && near (late->getPosition().getLength().inSeconds(), 1.5, 0.02),
                    "a vocal after the change is stretched to 120 (x" + juce::String (lateRatio, 2) + ", 2 s -> "
                        + juce::String (late->getPosition().getLength().inSeconds(), 2) + " s, still on beat " + juce::String (lateBeat, 1) + "); one before it is untouched");
            }

            // The band plays 3/4 bars in the 3/4 part: a bass note on each 3/4 bar's first beat
            {
                auto edit5 = te::createEmptyEdit (engine, folder.getChildFile ("tempomap5.tracktionedit"));
                edit5->tempoSequence.getTempos()[0]->setBpm (100.0);
                const Theory::Key key { 0, false };
                Theory::Chord c; c.root = 0;
                Theory::Chord f; f.root = 5;
                for (int i = 0; i < 4; ++i) ChordTrack::add (*edit5, i % 2 ? f : c, i * 4.0, 4.0);            // bars 1-4 in 4/4
                TempoMap::setTimeSigChange (*edit5, 16.0, 3, 4);
                for (int i = 0; i < 4; ++i) ChordTrack::add (*edit5, i % 2 ? f : c, 16.0 + i * 3.0, 3.0);     // bars 5-8 in 3/4
                Backing::Settings set;
                set.style = 0;
                Backing::apply (*edit5, key, 4.0, set);
                std::set<int> bassStarts;
                if (auto* bt = Backing::findTrackFor (*edit5, Backing::bass))
                    for (auto* cl : bt->getClips())
                        if (auto* mc = dynamic_cast<te::MidiClip*> (cl))
                            for (auto* nt : mc->getSequence().getNotes())
                            {
                                const auto at = mc->getStartBeat().inBeats() + nt->getStartBeat().inBeats() - mc->getOffsetInBeats().inBeats();
                                bassStarts.insert ((int) std::round (at * 4.0));
                            }
                int onBars = 0;
                for (double bar : { 16.0, 19.0, 22.0, 25.0 }) if (bassStarts.count ((int) std::round (bar * 4.0))) ++onBars;
                ok (onBars == 4, "band in 3/4 from bar 5: the bass starts each 3/4 bar (" + juce::String (onBars) + " of 4 bars)");
            }
        }

        void folderTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "track folders (1.27):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            const auto file = folder.getChildFile ("folders.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->editFileRetriever = [file] { return file; };
            edit->ensureNumberOfAudioTracks (6);
            const char* names[] = { "Lead", "Alto", "Tenor", "Piano", "Bass", "Drums" };
            for (int i = 0; i < 6; ++i) te::getAudioTracks (*edit)[i]->setName (names[i]);
            auto T = [&] (const char* n) { for (auto* t : te::getAudioTracks (*edit)) if (t->getName() == n) return t; return (te::AudioTrack*) nullptr; };
            auto view = [&] (bool hide)
            {
                juce::StringArray out;
                for (auto& r : Folders::rows (*edit, hide))
                {
                    Folders::Folder f;
                    if (r.track == nullptr) { Folders::find (*edit, r.folder, f); out.add ("[" + f.name + "]"); }
                    else out.add (r.track->getName());
                }
                return out.joinIntoString (" ");
            };

            const auto choir = Folders::create (*edit, "Choir", { T ("Alto"), T ("Tenor") });
            ok (view (false) == "Lead [Choir] Alto Tenor Piano Bass Drums", "a Choir folder: " + view (false));
            const auto band = Folders::create (*edit, "Band", { T ("Piano"), T ("Drums") });
            ok (view (false) == "Lead [Choir] Alto Tenor [Band] Piano Drums Bass", "tracks apart are brought together: " + view (false));
            Folders::setOpen (*edit, choir, false);
            ok (view (true) == "Lead [Choir] [Band] Piano Drums Bass", "the Choir folder shut: " + view (true));
            Folders::setOpen (*edit, choir, true);

            Folders::setMuted (*edit, band, true);
            ok (T ("Piano")->isMuted (false) && T ("Drums")->isMuted (false) && ! T ("Bass")->isMuted (false) && Folders::allMuted (*edit, band),
                "the folder's M mutes its two tracks only");
            Folders::setMuted (*edit, band, false);

            Folders::moveTrack (*edit, *T ("Bass"), -1);
            ok (view (false) == "Lead [Choir] Alto Tenor Bass [Band] Piano Drums", "Bass moved up jumps over the whole Band folder: " + view (false));
            Folders::moveTrack (*edit, *T ("Piano"), -1);
            ok (view (false) == "Lead [Choir] Alto Tenor Bass Piano [Band] Drums", "the first track of a folder moved up leaves it: " + view (false));
            Folders::moveFolder (*edit, choir, 1);
            ok (view (false) == "Lead Bass [Choir] Alto Tenor Piano [Band] Drums", "the Choir folder moved down as one block: " + view (false));

            Folders::takeOut (*edit, *T ("Drums"));
            ok (view (false) == "Lead Bass [Choir] Alto Tenor Piano Drums" && Folders::get (*edit).size() == 1, "the last track out: the empty folder is gone");

            // Undo, and kept in the song
            edit->getUndoManager().beginNewTransaction();
            Folders::create (*edit, "Rhythm", { T ("Piano"), T ("Drums") });
            edit->getUndoManager().beginNewTransaction();
            edit->getUndoManager().undo();
            ok (Folders::get (*edit).size() == 1 && Folders::folderOf (*T ("Piano")).isEmpty(), "undo takes a new folder away");
            Folders::setOpen (*edit, choir, false);
            te::EditFileOperations (*edit).save (true, true, false);
            auto again = te::loadEditFromFile (engine, file);
            juce::StringArray reopened;
            for (auto& r : Folders::rows (*again, true)) reopened.add (r.track == nullptr ? "[folder]" : r.track->getName());
            ok (reopened.joinIntoString (" ") == "Lead Bass [folder] Piano Drums", "saved and opened again, still shut: " + reopened.joinIntoString (" "));
        }

        void crashReportTests (const juce::File&)
        {
            std::cout << "problem reports (1.27):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            CrashReport::setContext ("song", "Test Song (C major, 65 BPM, 4/4)");
            CrashReport::note ("click: 'Record' button");
            const auto r = CrashReport::buildReport ("A test report");
            ok (r.contains ("A test report") && r.contains ("Test Song") && r.contains ("'Record' button") && r.contains ("Computer:"),
                "a report says the version, the computer, the song and the last clicks");

            const auto before = CrashReport::folder().findChildFiles (juce::File::findFiles, false, "Crash *.txt");
            CrashReport::writeNow ("A test problem");
            auto after = CrashReport::folder().findChildFiles (juce::File::findFiles, false, "Crash *.txt");
            juce::File made;
            for (auto& f : after) if (! before.contains (f)) made = f;
            const auto text = made.loadFileAsString();
            ok (made.existsAsFile() && text.contains ("A test problem") && text.contains ("Where it failed") && text.contains ("'Record' button"),
                "written to " + made.getFileName() + ", saying where it went wrong");
            const auto unseen = CrashReport::newestUnseenCrash();
            CrashReport::markSeen (unseen);
            ok (unseen == made && CrashReport::newestUnseenCrash() == juce::File(), "offered once at the next start, then not again");
            made.deleteFile();
        }

        void rangeTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "copying bars and sections (1.28):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            auto near = [] (double a, double b, double tol = 0.01) { return std::abs (a - b) < tol; };
            const auto file = folder.getChildFile ("range.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->editFileRetriever = [file] { return file; };
            auto& ts = edit->tempoSequence;
            auto T = [&] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };
            auto B = [&] (te::TimePosition t) { return ts.toBeats (t).inBeats(); };
            edit->ensureNumberOfAudioTracks (1);
            auto* keys = te::getAudioTracks (*edit)[0];
            auto* arr = edit->getArrangerTrack();
            arr->insertNewClip (te::TrackItem::Type::arranger, "Verse", te::TimeRange (T (0), T (32)), nullptr);
            arr->insertNewClip (te::TrackItem::Type::arranger, "Chorus", te::TimeRange (T (32), T (64)), nullptr);
            for (int bar = 0; bar < 16; ++bar)
            {
                Theory::Chord c; c.root = bar < 8 ? (bar % 2 ? 7 : 0) : (bar % 2 ? 5 : 9);
                ChordTrack::add (*edit, c, bar * 4.0, 4.0);
            }
            auto clip = keys->insertMIDIClip ("keys", te::TimeRange (T (0), T (64)), nullptr);
            for (int bar = 0; bar < 16; ++bar) clip->getSequence().addNote (bar < 8 ? 60 : 65, te::BeatPosition::fromBeats (bar * 4.0), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr);
            Markers::add (*edit, 8.0, "Lift");
            auto& vol = keys->getVolumePlugin()->volParam->getCurve();
            vol.addPoint (T (4), 0.3f, 0.0f, nullptr);
            vol.addPoint (T (36), 0.9f, 0.0f, nullptr);

            auto sections = [&]
            {
                juce::StringArray out;
                for (auto* c : arr->getClips()) out.add (c->getName() + "@" + juce::String (B (c->getPosition().getStart()), 0));
                out.sort (false);
                return out.joinIntoString (" ");
            };
            auto notesAt = [&] (double from, double to, int pitch)
            {
                int n = 0;
                for (auto* c : keys->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                        for (auto* nt : mc->getSequence().getNotes())
                        {
                            const auto at = mc->getStartBeat().inBeats() + nt->getStartBeat().inBeats() - mc->getOffsetInBeats().inBeats();
                            if (at >= mc->getStartBeat().inBeats() - 1.0e-6 && at < mc->getEndBeat().inBeats() - 1.0e-6
                                && at >= from - 1.0e-6 && at < to - 1.0e-6 && nt->getNoteNumber() == pitch) ++n;
                        }
                return n;
            };
            auto chordRoots = [&] (double from, double to)
            {
                juce::String r;
                for (auto& e : ChordTrack::getEvents (*edit)) if (e.start >= from - 1.0e-6 && e.start < to - 1.0e-6) r << e.chord.root << ",";
                return r;
            };

            // Copy the verse to the end: Verse, Chorus, Verse (with its chords, notes, marker and volume moves)
            const auto verse = RangeEdit::copy (*edit, 0.0, 32.0);
            RangeEdit::insertAt (*edit, verse, RangeEdit::songEnd (*edit));
            int volPoints = 0;
            for (int i = 0; i < vol.getNumPoints(); ++i) if (near (te::toBeats (vol.getPointPosition (i), ts).inBeats(), 68.0)) ++volPoints;
            ok (sections() == "Chorus@32 Verse@0 Verse@64" && chordRoots (64, 96) == chordRoots (0, 32) && notesAt (64, 96, 60) == 8
                    && Markers::get (*edit).size() == 2 && volPoints == 1,
                "Verse copied to the end: " + sections() + "; its 8 chords, 8 notes, the marker and the volume move came too");

            // Copy the chorus after the first verse (making room): Verse, Chorus, Chorus, Verse
            const auto chorus = RangeEdit::copy (*edit, 32.0, 64.0);
            RangeEdit::insertAt (*edit, chorus, 32.0);
            ok (sections() == "Chorus@32 Chorus@64 Verse@0 Verse@96" && notesAt (32, 64, 65) == 8 && notesAt (64, 96, 65) == 8 && notesAt (96, 128, 60) == 8,
                "Chorus pasted after Verse 1, the rest moved later: " + sections());

            // Delete the second chorus (the rest moves back): Verse, Chorus, Verse
            RangeEdit::remove (*edit, 64.0, 96.0);
            ok (sections() == "Chorus@32 Verse@0 Verse@64" && notesAt (64, 96, 60) == 8 && chordRoots (64, 96) == chordRoots (0, 32),
                "bars 17-24 deleted, the last verse moved back to bar 17: " + sections());

            // Empty bars 1-2: no chords or notes there, the rest untouched
            RangeEdit::clear (*edit, 0.0, 8.0, true);
            ok (chordRoots (0, 8).isEmpty() && notesAt (0, 8, 60) == 0 && notesAt (8, 32, 60) == 6 && sections() == "Chorus@32 Verse@0 Verse@64",
                "bars 1-2 emptied: their chords and notes gone, the rest of the verse kept");

            // Paste over: the chorus copied over the last verse replaces it, nothing moves
            RangeEdit::pasteOver (*edit, chorus, 64.0);
            ok (notesAt (64, 96, 65) == 8 && notesAt (64, 96, 60) == 0 && chordRoots (64, 96) == chordRoots (32, 64) && sections().contains ("Chorus@64"),
                "pasting over the last verse replaces it with the chorus");

            // Chords only: the chorus chords into the (now empty) first two bars
            const auto chords = RangeEdit::copyChords (*edit, 32.0, 40.0);
            RangeEdit::pasteChords (*edit, chords, 0.0, 8.0);
            ok (chordRoots (0, 8) == chordRoots (32, 40) && chords.size() == 2, "chords only: 2 chorus chords pasted into bars 1-2");

            // Undo puts it back
            edit->getUndoManager().beginNewTransaction();
            const auto before = sections();
            RangeEdit::insertAt (*edit, verse, 0.0);
            edit->getUndoManager().beginNewTransaction();
            edit->getUndoManager().undo();
            ok (sections() == before, "undo takes a paste away again");
        }

        void sectionMixTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "levels and band per section (1.29):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            const auto file = folder.getChildFile ("sectionmix.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->editFileRetriever = [file] { return file; };
            auto& ts = edit->tempoSequence;
            auto T = [&] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };
            edit->ensureNumberOfAudioTracks (2);
            auto* strings = te::getAudioTracks (*edit)[0];
            auto* piano = te::getAudioTracks (*edit)[1];
            auto* arr = edit->getArrangerTrack();
            auto verse = arr->insertNewClip (te::TrackItem::Type::arranger, "Verse", te::TimeRange (T (0), T (16)), nullptr);
            auto chorus = arr->insertNewClip (te::TrackItem::Type::arranger, "Chorus", te::TimeRange (T (16), T (32)), nullptr);
            auto dbAt = [&] (te::AudioTrack* t, double beat)
            {
                auto* st = SectionMix::levelsPlugin (*t);
                if (st == nullptr) return 0.0;
                const auto pos = st->volParam->getCurve().getValueAt (T (beat), st->volParam->getCurrentValue());
                return pos <= 0.0001f ? SectionMix::silentDb : (double) te::volumeFaderPositionToDB (pos);
            };

            SectionMix::setLevelDb (*verse, *strings, -6.0);
            SectionMix::setLevelDb (*chorus, *strings, 3.0);
            auto* stage = SectionMix::levelsPlugin (*strings);
            const auto plugins = strings->pluginList.getPlugins();
            const bool beforeFader = stage != nullptr && plugins.indexOf (stage) < plugins.indexOf (strings->getVolumePlugin()) && strings->getVolumePlugin() != stage;
            ok (beforeFader && std::abs (dbAt (strings, 8.0) + 6.0) < 0.2 && std::abs (dbAt (strings, 24.0) - 3.0) < 0.2 && std::abs (dbAt (strings, 40.0)) < 0.2,
                "strings: -6 dB in the verse (" + juce::String (dbAt (strings, 8.0), 1) + "), +3 dB in the chorus (" + juce::String (dbAt (strings, 24.0), 1)
                    + "), normal after; on a stage of their own before the fader");
            ok (strings->getVolumePlugin()->volParam->getCurve().getNumPoints() == 0 && SectionMix::levelsPlugin (*piano) == nullptr,
                "the fader has no automation (still free in the Mixer); the piano is untouched");

            SectionMix::setLevelDb (*verse, *piano, -40.0);
            ok (dbAt (piano, 8.0) <= SectionMix::silentDb + 1.0 && SectionMix::dbText (SectionMix::levelDb (*verse, *piano)) == "silent", "the piano silent in the verse");

            // The section moves later: its levels go with it
            verse->setStart (T (32), false, true);
            chorus->setStart (T (16), false, true);
            SectionMix::rebuildAll (*edit);
            ok (std::abs (dbAt (strings, 40.0) + 6.0) < 0.2 && std::abs (dbAt (strings, 8.0)) < 0.2, "the verse moved to bar 9: its -6 dB moved with it");

            SectionMix::setLevelDb (*verse, *strings, 0.0);
            SectionMix::setLevelDb (*chorus, *strings, 0.0);
            ok (SectionMix::levelsPlugin (*strings) == nullptr && ! SectionMix::hasLevels (*strings), "all back to normal: the stage is taken away");

            // The band per section: Soft, Full, Stops
            std::vector<ChordTrack::Event> events;
            for (int i = 0; i < 16; ++i)
            {
                ChordTrack::Event e; e.chord.root = (i % 4) * 2; e.start = i * 4.0; e.length = 4.0;
                events.push_back (e);
            }
            Backing::Settings set;
            set.justMyChords();
            std::vector<Backing::SectionSpan> spans { { 0, 16, "Verse" }, { 16, 32, "Chorus" }, { 32, 48, "Verse" }, { 48, 64, "Chorus" } };
            auto meanVel = [] (const std::vector<Backing::Part>& parts, double from, double to, int& count)
            {
                double sum = 0; count = 0;
                for (auto& p : parts) for (auto& n : p.notes) if (n.start >= from && n.start < to) { sum += n.velocity; ++count; }
                return count > 0 ? sum / count : 0.0;
            };
            int nAuto = 0, nSoft = 0, nStop = 0, nFull = 0;
            const auto autoParts = Backing::arrange (events, spans, Theory::Key { 0, false }, 4.0, set);
            const auto vAuto = meanVel (autoParts, 16, 32, nAuto);
            spans[1].band = 1;              // the first chorus: soft
            spans[2].band = 3;              // the second verse: the band rests
            spans[3].band = 2;              // the last chorus: full
            const auto parts = Backing::arrange (events, spans, Theory::Key { 0, false }, 4.0, set);
            const auto vSoft = meanVel (parts, 16, 32, nSoft);
            meanVel (parts, 32, 48, nStop);
            int nVerseAuto = 0, nVerseFull = 0;
            meanVel (autoParts, 0, 16, nVerseAuto);
            spans[0].band = 2;
            const auto fullVerse = Backing::arrange (events, spans, Theory::Key { 0, false }, 4.0, set);
            meanVel (fullVerse, 0, 16, nVerseFull);
            juce::ignoreUnused (nFull);
            ok (vSoft < vAuto - 5.0 && nStop == 0 && nVerseFull >= nVerseAuto,
                "band: soft chorus (velocity " + juce::String (vAuto, 0) + " -> " + juce::String (vSoft, 0) + "), the band rests in verse 2 (" + juce::String (nStop)
                    + " notes), a full verse plays like a chorus (" + juce::String (nVerseAuto) + " -> " + juce::String (nVerseFull) + " notes)");
        }

        void trackToolTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "track tools (1.30):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            const auto file = folder.getChildFile ("tracktools.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->editFileRetriever = [file] { return file; };
            edit->ensureNumberOfAudioTracks (3);
            auto tracks = te::getAudioTracks (*edit);
            auto* organ = tracks[0];
            auto* keys = tracks[1];
            auto* voice = tracks[2];
            organ->setName ("Organ");
            keys->setName ("Keys");
            voice->setName ("Lead Vocal");
            organ->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (OrganPlugin::xmlTypeName, {}), 0, nullptr);
            organ->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (te::ReverbPlugin::xmlTypeName, {}), 1, nullptr);
            keys->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (RhodesPlugin::xmlTypeName, {}), 0, nullptr);
            auto& ts = edit->tempoSequence;
            organ->insertMIDIClip ("organ part", te::TimeRange (ts.toTime (te::BeatPosition()), ts.toTime (te::BeatPosition::fromBeats (8.0))), nullptr);
            keys->insertMIDIClip ("keys part", te::TimeRange (ts.toTime (te::BeatPosition()), ts.toTime (te::BeatPosition::fromBeats (8.0))), nullptr);
            organ->getVolumePlugin()->setVolumeDb (-5.0f);
            auto countType = [] (te::AudioTrack& t, auto* typeTag)
            {
                using T = std::remove_pointer_t<decltype (typeTag)>;
                int n = 0;
                for (auto* p : t.pluginList.getPlugins()) if (dynamic_cast<T*> (p) != nullptr) ++n;
                return n;
            };

            auto* full = TrackTools::duplicate (*edit, *organ, true);
            const auto after = te::getAudioTracks (*edit);
            ok (full != nullptr && after.indexOf (full) == 1 && full->getName() == "Organ (copy)" && full->getClips().size() == 1
                    && countType (*full, (OrganPlugin*) nullptr) == 1 && countType (*full, (te::ReverbPlugin*) nullptr) == 1
                    && std::abs (full->getVolumePlugin()->getVolumeDb() + 5.0f) < 0.1f,
                "duplicate: \"Organ (copy)\" just below, with its part, the organ, the reverb and its -5 dB fader");
            auto* empty = TrackTools::duplicate (*edit, *organ, false);
            ok (empty != nullptr && empty->getClips().isEmpty() && countType (*empty, (OrganPlugin*) nullptr) == 1 && empty->getName() == "Organ (copy) 2",
                "duplicate empty: same sound and effects, no notes (\"" + (empty != nullptr ? empty->getName() : juce::String()) + "\")");

            const auto sound = TrackTools::copySound (*organ);
            const auto r1 = TrackTools::pasteSound (*keys, sound);
            ok (countType (*keys, (OrganPlugin*) nullptr) == 1 && countType (*keys, (RhodesPlugin*) nullptr) == 0 && countType (*keys, (te::ReverbPlugin*) nullptr) == 1
                    && keys->getClips().size() == 1 && StudioEngine::getInstrumentId (*keys) == "organ",
                "paste onto Keys: it plays the organ with the reverb, its own part kept (" + r1 + ")");
            const auto r2 = TrackTools::pasteSound (*voice, sound);
            ok (countType (*voice, (OrganPlugin*) nullptr) == 0 && countType (*voice, (te::ReverbPlugin*) nullptr) == 1 && ! StudioEngine::isInstrumentTrack (*voice),
                "paste onto a voice track: the reverb only (" + r2 + ")");
            edit->getUndoManager().beginNewTransaction();
            const auto n = te::getAudioTracks (*edit).size();
            TrackTools::duplicate (*edit, *keys, true);
            edit->getUndoManager().beginNewTransaction();
            edit->getUndoManager().undo();
            ok (te::getAudioTracks (*edit).size() == n, "undo takes a duplicated track away");
        }

        void playFeelTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "played parts flow (1.31):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
            const auto file = folder.getChildFile ("playfeel.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->editFileRetriever = [file] { return file; };
            edit->tempoSequence.getTempos()[0]->setBpm (65.0);
            edit->ensureNumberOfAudioTracks (2);
            auto* piano = te::getAudioTracks (*edit)[0];
            piano->setName ("Grand Piano");
            piano->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (RhodesPlugin::xmlTypeName, {}), 0, nullptr);
            auto& ts = edit->tempoSequence;
            auto clip = piano->insertMIDIClip ("played", te::TimeRange (ts.toTime (te::BeatPosition()), ts.toTime (te::BeatPosition::fromBeats (16.0))), nullptr);
            auto& seq = clip->getSequence();
            // "Here I Am to Worship" style: C, G, Am, F, a bar each, played by hand: a little early or late, lifted before the next chord
            const int chords[4][4] = { { 48, 60, 64, 67 }, { 43, 59, 62, 67 }, { 45, 57, 60, 64 }, { 41, 57, 60, 65 } };
            juce::Random rng (7);
            for (int bar = 0; bar < 4; ++bar)
                for (int k = 0; k < 4; ++k)
                {
                    const auto start = bar * 4.0 + (rng.nextFloat() - 0.5f) * 0.06;
                    seq.addNote (chords[bar][k], te::BeatPosition::fromBeats (juce::jmax (0.0, start)), te::BeatDuration::fromBeats (3.55 + rng.nextFloat() * 0.1), 80, 0, nullptr);
                }
            ok (PlayFeel::looksPlayed (*clip) && PlayFeel::isKeyboardSound (*piano) && ! PlayFeel::hasSustainPedal (*clip),
                "a played piano part is recognised (uneven timing, no pedal)");

            // A note "stops early" when it ends before the next chord's first note starts
            const auto gaps = [&]
            {
                std::vector<double> starts;
                for (auto* n : seq.getNotes()) starts.push_back (n->getStartBeat().inBeats());
                std::sort (starts.begin(), starts.end());
                int g = 0;
                for (auto* n : seq.getNotes())
                {
                    const auto st = n->getStartBeat().inBeats(), e = st + n->getLengthBeats().inBeats();
                    double next = -1.0;
                    for (auto x : starts) if (x > st + 0.08) { next = x; break; }
                    if (next > 0.0 && e < next - 0.001) ++g;
                }
                return g;
            };
            const auto before = gaps();
            const auto connected = PlayFeel::connectNotes (*clip);
            ok (before == 12 && connected == 12 && gaps() == 0, "connect: the 12 notes that stopped early now last to the next chord (" + juce::String (connected) + ")");

            const auto r = PlayFeel::addSustainPedal (*clip);
            std::vector<std::pair<double, int>> pedal;
            for (auto* e : seq.getControllerEvents()) if (e->getType() == 64) pedal.push_back ({ e->getBeatPosition().inBeats(), e->getControllerValue() >> 7 });
            std::sort (pedal.begin(), pedal.end());
            bool changesAtBars = r.changes == 3;
            for (int bar = 1; bar < 4; ++bar)
            {
                bool up = false, down = false;
                for (auto& [b, v] : pedal)
                {
                    if (v == 0 && b > bar * 4.0 - 0.1 && b <= bar * 4.0 + 0.04) up = true;
                    if (v == 127 && b > bar * 4.0 && b < bar * 4.0 + 0.2) down = true;
                }
                changesAtBars = changesAtBars && up && down;
            }
            const auto clipEnd = clip->getEndBeat().inBeats();
            ok (changesAtBars && ! pedal.empty() && pedal.back().second == 0 && pedal.back().first > 16.0 && clipEnd > pedal.back().first,
                "pedal: up and down again at each of the 3 chord changes, held after the last chord, the clip lengthened so it rings out (to beat "
                    + juce::String (clipEnd, 1) + ")");

            // The chords found from the playing go on the Chord Track
            const auto found = ChordDetect::detect (*clip, 4.0);
            Theory::Key c; c.tonic = 0;
            const auto written = ChordDetect::writeToChordTrack (*edit, found, c);
            juce::StringArray names;
            for (auto& e : ChordTrack::getEvents (*edit)) names.add (Theory::label (e.chord, c, Theory::Display::names));
            ok (written >= 4 && names.joinIntoString (" ").startsWith ("C G Am F"), "chords found from the played part: " + names.joinIntoString (" "));

            // Short chords held only by the pedal, with a run of passing notes on top: still C G Am F
            {
                auto* t2 = te::getAudioTracks (*edit)[1];
                auto c2 = t2->insertMIDIClip ("runs", te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (32.0)), ts.toTime (te::BeatPosition::fromBeats (48.0))), nullptr);
                auto& q = c2->getSequence();
                const int run[4][6] = { { 74, 77, 76, 74, 72, 71 }, { 69, 72, 71, 69, 67, 65 }, { 71, 74, 72, 71, 69, 67 }, { 67, 70, 69, 67, 65, 64 } };
                for (int bar = 0; bar < 4; ++bar)
                {
                    for (int k = 0; k < 4; ++k) q.addNote (chords[bar][k], te::BeatPosition::fromBeats (bar * 4.0), te::BeatDuration::fromBeats (0.9), 85, 0, nullptr);
                    for (int k = 0; k < 6; ++k) q.addNote (run[bar][k], te::BeatPosition::fromBeats (bar * 4.0 + 1.0 + k * 0.5), te::BeatDuration::fromBeats (0.4), 70, 0, nullptr);
                }
                PlayFeel::addSustainPedal (*c2);
                const auto res = ChordDetect::detect (*c2, 4.0);
                juce::StringArray got;
                for (auto& d : res.chords) got.add (ChordDetect::chordName (d, c));
                ok (got.joinIntoString (" ").startsWith ("C G Am F"), "short chords with runs of passing notes on top, held by the pedal: " + got.joinIntoString (" "));
                c2->removeFromParent();
            }

            // The band plays around you: your piano part keeps the band's piano out
            Backing::Settings set;
            set.style = 0;
            const auto report = Backing::apply (*edit, c, 4.0, set);
            int bandOnPiano = 0;
            for (auto* cl : piano->getClips()) if (Backing::isBandClip (*cl)) ++bandOnPiano;
            ok (bandOnPiano == 0 && report.contains ("Left to you"), "the band leaves the piano to you: " + report.fromFirstOccurrenceOf ("Left to you", true, false).upToFirstOccurrenceOf (".", true, false));
            auto other = Backing::findTrackFor (*edit, Backing::bass);
            ok (other != nullptr && ! other->getClips().isEmpty(), "and still plays the rest (bass on " + (other != nullptr ? other->getName() : juce::String ("?")) + ")");

            edit->getUndoManager().beginNewTransaction();
            PlayFeel::removeSustainPedal (*clip);
            ok (! PlayFeel::hasSustainPedal (*clip), "the pedal can be taken out again");
        }

        //======================================================================
        //  1.32: the vocal sound - vocal EQ, two-stage vocal compressor,
        //  the de-esser telling an S from a bright vowel, the new chains
        //======================================================================
        void vocalSoundTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "vocal sound (1.32):" << std::endl;
            const double sr = 44100.0;

            auto writeMono = [&] (const juce::File& f, double seconds, std::function<float (double)> gen)
            {
                const int len = (int) (seconds * sr);
                juce::AudioBuffer<float> b (1, len);
                for (int i = 0; i < len; ++i) b.setSample (0, i, gen (i / sr));
                f.deleteFile();
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            };
            // Render one file through effects set up by "setup"; returns the rendered buffer
            auto renderWith = [&] (const juce::File& src, double seconds, const juce::String& name,
                                   std::function<void (te::AudioTrack&)> setup, std::function<void()> afterRender = {}) -> juce::AudioBuffer<float>
            {
                auto editFile = folder.getChildFile (name + ".tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                track->insertWaveClip ("voice", src, { { te::TimePosition(), te::TimePosition::fromSeconds (seconds) }, {} }, false);
                if (setup) setup (*track);
                const auto out = folder.getChildFile (name + ".wav");
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = out;
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                if (afterRender) afterRender();               // while the song (and its effects) still exist
                double outSr = sr;
                auto result = readWav (out, outSr);
                if (result.getNumSamples() < (int) (seconds * sr) - 10)
                    result.setSize (1, (int) (seconds * sr), false, true);     // nothing rendered: silence, so the checks report it
                return result;
            };
            auto addEffect = [] (te::AudioTrack& t, const char* type, const char* preset) -> te::Plugin*
            {
                auto p = Mixing::createBuiltIn (t.edit, type);
                if (p == nullptr) return nullptr;
                t.pluginList.insertPlugin (p, 0, nullptr);
                if (preset != nullptr) Mixing::applyPreset (*p, preset);
                return p.get();
            };
            const auto twoPi = 2.0 * juce::MathConstants<double>::pi;
            auto vowel = [twoPi] (double t, double f0, int harmonics, double gain)
            {
                double v = 0.0;
                for (int h = 1; h <= harmonics; ++h) v += std::sin (twoPi * f0 * h * t) / h;
                return (float) (gain * v);
            };

            // 1. The vocal EQ's curve: rumble gone, mud a little lower, words and air up, the middle untouched
            {
                auto probeEdit = te::createEmptyEdit (engine, folder.getChildFile ("veq_probe.tracktionedit"));
                auto p = Mixing::createBuiltIn (*probeEdit, VocalEqPlugin::xmlTypeName);
                auto* eq = dynamic_cast<VocalEqPlugin*> (p.get());
                const bool have = eq != nullptr;
                const auto r40 = have ? eq->responseDb (40.0) : 0.0f, r300 = have ? eq->responseDb (300.0) : 0.0f, r1k = have ? eq->responseDb (1000.0) : 9.0f,
                           r35 = have ? eq->responseDb (3500.0) : 0.0f, r15 = have ? eq->responseDb (15000.0) : 0.0f;
                const bool ok = have && r40 < -20.0f && r300 < -1.0f && r300 > -3.0f && std::abs (r1k) < 1.0f && r35 > 1.0f && r15 > 1.0f;
                std::cout << "  vocal EQ curve: 40 Hz " << juce::String (r40, 1) << ", 300 Hz " << juce::String (r300, 1) << ", 1 kHz " << juce::String (r1k, 1)
                          << ", 3.5 kHz " << juce::String (r35, 1) << ", 15 kHz " << juce::String (r15, 1) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. The vocal EQ on a recording: a 40 Hz rumble under a 1 kHz note
            {
                const auto src = folder.getChildFile ("veq_src.wav");
                writeMono (src, 2.0, [twoPi] (double t) { return (float) (0.3 * std::sin (twoPi * 40.0 * t) + 0.2 * std::sin (twoPi * 1000.0 * t)); });
                const auto dry = renderWith (src, 2.0, "veq_off", {});
                const auto wet = renderWith (src, 2.0, "veq_on", [&] (te::AudioTrack& t) { addEffect (t, VocalEqPlugin::xmlTypeName, "Lead vocal: clear"); });
                const auto rumble = toneDb (wet, sr, 40.0, 0.5, 1.5) - toneDb (dry, sr, 40.0, 0.5, 1.5);
                const auto note = toneDb (wet, sr, 1000.0, 0.5, 1.5) - toneDb (dry, sr, 1000.0, 0.5, 1.5);
                const bool ok = rumble < -20.0 && std::abs (note) < 1.0;
                std::cout << "  vocal EQ on a recording: rumble " << juce::String (rumble, 1) << " dB, the note " << juce::String (note, 2) << " dB"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. The two stages' settings
            {
                const auto st = VocalCompPlugin::peakStage (4.0f);
                const auto g0 = VocalCompPlugin::gainComputerDb (0.0f, st), gQuiet = VocalCompPlugin::gainComputerDb (-30.0f, st);
                const auto sm = VocalCompPlugin::smoothStage (10.0f);
                const bool ok = std::abs (g0 - (1.0f / 8.0f - 1.0f) * 9.8f) < 0.05f && gQuiet == 0.0f && std::abs (sm.thresholdDb + 32.0f) < 0.01f && std::abs (sm.ratio - 4.0f) < 0.01f;
                std::cout << "  compressor stages: a 0 dB peak turned down " << juce::String (-g0, 1) << " dB at peak control 4, a quiet word untouched"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Soft and strong lines come closer; the soft line is not made quieter; a shout is caught
            const auto lines = folder.getChildFile ("vcomp_src.wav");
            writeMono (lines, 6.0, [&] (double t)
            {
                const double level = (t >= 2.0 && t < 4.0) ? 0.45 : 0.04;           // soft, strong, soft
                const double shout = (t >= 1.0 && t < 1.06) ? 0.8 : 0.0;
                return vowel (t, 220.0, 8, level) + (float) (shout * std::sin (twoPi * 330.0 * t));
            });
            {
                VocalCompPlugin* comp = nullptr;
                float caught = 0.0f;
                const auto dry = renderWith (lines, 6.0, "vcomp_off", {});
                const auto wet = renderWith (lines, 6.0, "vcomp_on", [&] (te::AudioTrack& t)
                                             { comp = dynamic_cast<VocalCompPlugin*> (addEffect (t, VocalCompPlugin::xmlTypeName, "Radio gospel (strong and up front)")); },
                                             [&] { if (comp != nullptr) caught = comp->getMaxPeakReductionDb(); });
                const auto gapDry = rmsDb (dry, 0, sr, 2.5, 3.8) - rmsDb (dry, 0, sr, 1.5, 1.95);
                const auto gapWet = rmsDb (wet, 0, sr, 2.5, 3.8) - rmsDb (wet, 0, sr, 1.5, 1.95);
                const auto softChange = rmsDb (wet, 0, sr, 1.5, 1.8) - rmsDb (dry, 0, sr, 1.5, 1.8);
                const bool ok = gapDry - gapWet >= 6.0 && softChange > -1.0;
                std::cout << "  soft and strong lines: " << juce::String (gapDry, 1) << " dB apart, now " << juce::String (gapWet, 1)
                          << " dB; the soft line " << juce::String (softChange, 1) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
                const auto shoutPeak = juce::Decibels::gainToDecibels (wet.getMagnitude (0, (int) (1.0 * sr), (int) (0.06 * sr)));
                std::cout << "  a sudden shout caught by the fast stage: " << juce::String (caught, 1) << " dB at most, peak "
                          << juce::String (shoutPeak, 1) << " dB" << (caught >= 3.0f && shoutPeak < 0.0f ? "  ok" : "  FAILED") << std::endl;
                // The slow stage lets go: the soft line after the strong one is back to its level within 1.5 s
                const auto backAfter = rmsDb (wet, 0, sr, 5.3, 5.9) - rmsDb (wet, 0, sr, 0.3, 0.9);
                std::cout << "  after the strong line the soft one comes back: " << juce::String (backAfter, 1) << " dB from where it was"
                          << (std::abs (backAfter) < 1.5 ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Warmth: gentle harmonics added, the note itself the same level
            {
                const auto src = folder.getChildFile ("warm_src.wav");
                writeMono (src, 2.0, [twoPi] (double t) { return (float) (0.5 * std::sin (twoPi * 220.0 * t)); });
                auto setWarmth = [&] (float w) { return [&, w] (te::AudioTrack& t)
                {
                    if (auto* c = dynamic_cast<VocalCompPlugin*> (addEffect (t, VocalCompPlugin::xmlTypeName, nullptr)))
                    {
                        c->peaks.setParameter (0.0f, juce::dontSendNotification);
                        c->smoothing.setParameter (0.0f, juce::dontSendNotification);
                        c->warmth.setParameter (w, juce::dontSendNotification);
                    }
                }; };
                const auto clean = renderWith (src, 2.0, "warm_off", setWarmth (0.0f));
                const auto warm  = renderWith (src, 2.0, "warm_on", setWarmth (10.0f));
                const auto h2Clean = toneDb (clean, sr, 440.0, 0.5, 1.5) - toneDb (clean, sr, 220.0, 0.5, 1.5);
                const auto h2Warm  = toneDb (warm, sr, 440.0, 0.5, 1.5) - toneDb (warm, sr, 220.0, 0.5, 1.5);
                const auto h3Warm  = toneDb (warm, sr, 660.0, 0.5, 1.5) - toneDb (warm, sr, 220.0, 0.5, 1.5);
                const auto fund = toneDb (warm, sr, 220.0, 0.5, 1.5) - toneDb (clean, sr, 220.0, 0.5, 1.5);
                const bool ok = h2Clean < -70.0 && h2Warm > -45.0 && h2Warm < -15.0 && h3Warm < -15.0 && std::abs (fund) < 1.5;
                std::cout << "  warmth: 2nd harmonic " << juce::String (h2Clean, 0) << " -> " << juce::String (h2Warm, 1) << " dB, 3rd "
                          << juce::String (h3Warm, 1) << " dB, the note " << juce::String (fund, 2) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. The de-esser leaves a bright sung vowel bright, and still softens a real S
            {
                const auto src = folder.getChildFile ("bright_src.wav");
                juce::Random rnd (11);
                juce::IIRFilter hp1, hp2;
                hp1.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5500.0));
                hp2.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 5500.0));
                writeMono (src, 3.0, [&] (double t)
                {
                    // A loud, bright "ee" (harmonics up to 13 kHz) for 2 s, then an S on its own
                    if (t < 2.0) return vowel (t, 330.0, 40, 0.18);
                    const auto hiss = hp2.processSingleSampleRaw (hp1.processSingleSampleRaw (rnd.nextFloat() * 2.0f - 1.0f));
                    return (t >= 2.2 && t < 2.5) ? 0.5f * hiss : 0.0f;
                });
                const auto dryFile = folder.getChildFile ("bright_off.wav"), wetFile = folder.getChildFile ("bright_on.wav");
                renderWith (src, 3.0, "bright_off", {});
                renderWith (src, 3.0, "bright_on", [&] (te::AudioTrack& t) { addEffect (t, DeEsserPlugin::xmlTypeName, "Lead vocal: bright (more control)"); });
                const auto topChange = bandDb (wetFile, 0.5, 1.8, 6000.0, 16000.0) - bandDb (dryFile, 0.5, 1.8, 6000.0, 16000.0);
                const auto sChange = bandDb (wetFile, 2.25, 2.45, 6000.0, 16000.0) - bandDb (dryFile, 2.25, 2.45, 6000.0, 16000.0);
                const bool ok = topChange > -1.0 && sChange <= -5.0;
                std::cout << "  de-esser: the bright vowel's top " << juce::String (topChange, 2) << " dB (want about 0), the S "
                          << juce::String (sChange, 1) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. The chains are built from the new tools; every chain's presets exist
            {
                auto editFile = folder.getChildFile ("vchain.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                Mixing::applyVocalChain (*track, 0);
                juce::StringArray names;
                for (auto* q : track->pluginList.getPlugins())
                    if (! Mixing::isMixerPlugin (*q)) names.add (q->getName());
                int missing = 0;
                for (auto& c : Mixing::vocalChains())
                {
                    if (! Mixing::presetNames (VocalEqPlugin::xmlTypeName).contains (c.eq)) ++missing;
                    if (! Mixing::presetNames (VocalCompPlugin::xmlTypeName).contains (c.compressor)) ++missing;
                    if (! Mixing::presetNames (DeEsserPlugin::xmlTypeName).contains (c.deEsser)) ++missing;
                    if (! Mixing::presetNames (VocalRiderPlugin::xmlTypeName).contains (c.rider)) ++missing;
                }
                const bool ok = names.joinIntoString (", ") == "Vocal EQ, De-esser, Vocal level rider, Vocal compressor" && missing == 0 && Mixing::vocalChains().size() == 8;
                std::cout << "  vocal chain: " << names.joinIntoString (", ") << "; " << (int) Mixing::vocalChains().size() << " chains, "
                          << missing << " missing starting points" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 8. The whole chain on the soft/strong lines: nothing clips, the lines are closer
            {
                const auto dry = renderWith (lines, 6.0, "vchain_off", {});
                const auto wet = renderWith (lines, 6.0, "vchain_on", [&] (te::AudioTrack& t) { Mixing::applyVocalChain (t, 1); });
                const auto gapDry = rmsDb (dry, 0, sr, 2.5, 3.8) - rmsDb (dry, 0, sr, 1.5, 1.95);
                const auto gapWet = rmsDb (wet, 0, sr, 2.5, 3.8) - rmsDb (wet, 0, sr, 1.5, 1.95);
                const auto peak = juce::Decibels::gainToDecibels (wet.getMagnitude (0, 0, wet.getNumSamples()));
                const bool ok = peak < 0.0f && gapDry - gapWet >= 6.0;
                std::cout << "  \"Lead vocal: bright and modern\" on a singer: lines " << juce::String (gapDry, 1) << " -> " << juce::String (gapWet, 1)
                          << " dB apart, loudest " << juce::String (peak, 1) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.33: Overdub - layers added on top of each other round the loop
        //======================================================================
        void overdubTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "overdub (1.33):" << std::endl;
            auto editFile = folder.getChildFile ("overdub.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->ensureNumberOfAudioTracks (3);
            auto* drums = te::getAudioTracks (*edit)[0];
            auto* keys = te::getAudioTracks (*edit)[1];
            auto* organ = te::getAudioTracks (*edit)[2];
            edit->tempoSequence.getTempos()[0]->setBpm (120.0);             // a beat is half a second
            auto& transport = edit->getTransport();
            auto secAt = [&] (double beat) { return edit->tempoSequence.toTime (te::BeatPosition::fromBeats (beat)).inSeconds(); };
            transport.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (secAt (8.0)) });   // two bars

            auto notesIn = [] (te::MidiClip* c)
            {
                std::vector<std::pair<int, double>> v;
                if (c != nullptr)
                    for (auto* n : c->getSequence().getNotes())
                        v.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats() });
                std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.second < b.second || (a.second == b.second && a.first < b.first); });
                return v;
            };
            auto clipsOn = [] (te::AudioTrack* t) { int n = 0; for (auto* c : t->getClips()) if (dynamic_cast<te::MidiClip*> (c)) ++n; return n; };

            Overdub od;
            const bool started = od.start (*edit, *drums, {}, Overdub::asPlayed);
            auto* clip = od.getClip();
            const bool ok1 = started && clip != nullptr && std::abs (clip->getEditTimeRange().getEnd().inSeconds() - 4.0) < 0.001
                             && clip->getEditTimeRange().getStart().inSeconds() < 0.001;
            std::cout << "  start on an empty drum track: a clip over the loop (0 to "
                      << (clip != nullptr ? juce::String (clip->getEditTimeRange().getEnd().inSeconds(), 2) : juce::String ("-")) << " s)"
                      << (ok1 ? "  ok" : "  FAILED") << std::endl;

            // Layer 1: kick on every 2 beats
            for (double b : { 0.0, 2.0, 4.0, 6.0 })
                od.notePlayed (36, 100, secAt (b), secAt (b) + 0.1);
            const auto afterKick = notesIn (clip).size();
            // Layer 2 (the loop went round): snare on 1 and 3, played in the second time round
            od.nextPass();
            for (double b : { 1.0, 3.0, 5.0, 7.0 })
                od.notePlayed (38, 90, 4.0 + secAt (b), 4.0 + secAt (b) + 0.1);
            const auto v = notesIn (clip);
            int snares = 0;
            for (auto& [n, b] : v) if (n == 38 && (std::abs (b - 1.0) < 0.01 || std::abs (b - 3.0) < 0.01 || std::abs (b - 5.0) < 0.01 || std::abs (b - 7.0) < 0.01)) ++snares;
            const bool ok2 = afterKick == 4 && v.size() == 8 && snares == 4 && od.getPass() == 2;
            std::cout << "  layer 1 kick (" << (int) afterKick << " notes), layer 2 snare played the next time round lands in the same bars: "
                      << (int) v.size() << " notes, " << snares << " snares on 2 and 4" << (ok2 ? "  ok" : "  FAILED") << std::endl;

            // Layer 3: hi-hat, then Undo takes back only that layer
            od.nextPass();
            for (int i = 0; i < 8; ++i)
                od.notePlayed (42, 70, 8.0 + secAt (i), 8.0 + secAt (i) + 0.05);
            const auto withHats = notesIn (clip).size();
            edit->getUndoManager().undo();
            const auto afterUndo = notesIn (clip).size();
            const bool ok3 = withHats == 16 && afterUndo == 8;
            std::cout << "  layer 3 hi-hats (" << (int) withHats << " notes), then Undo: " << (int) afterUndo << " (kick and snare stay)"
                      << (ok3 ? "  ok" : "  FAILED") << std::endl;

            // A note held over the end of the loop ends with the loop; one let go after the loop went round too
            od.nextPass();
            od.notePlayed (49, 100, secAt (7.5), secAt (8.0) + 0.3);
            double crashLen = -1.0;
            for (auto* n : clip->getSequence().getNotes()) if (n->getNoteNumber() == 49) crashLen = n->getLengthBeats().inBeats();
            std::cout << "  a cymbal held past the end of the loop: " << juce::String (crashLen, 2) << " beats (ends with the loop at 0.5)"
                      << (std::abs (crashLen - 0.5) < 0.01 ? "  ok" : "  FAILED") << std::endl;
            od.stop();

            // Line up to 1/16: a slightly late note moves onto the grid; one a hair before the loop counts as beat 1;
            // a note played in the count-in, well before the loop, is not kept
            transport.setLoopRange ({ te::TimePosition::fromSeconds (secAt (4.0)), te::TimePosition::fromSeconds (secAt (12.0)) });
            Overdub od2;
            od2.start (*edit, *keys, {}, Overdub::sixteenths);
            od2.notePlayed (60, 100, secAt (5.0) + 0.03, secAt (6.0));      // 0.06 beat late
            od2.notePlayed (64, 100, secAt (4.0) - 0.03, secAt (5.0));      // a hair early
            od2.notePlayed (67, 100, secAt (2.0), secAt (3.0));             // count-in
            const auto lined = notesIn (od2.getClip());
            const bool ok5 = lined.size() == 2 && lined[0].first == 64 && lined[1].first == 60
                             && std::abs (lined[1].second - lined[0].second - 1.0) < 0.001;
            std::cout << "  lined up to 1/16, the early note on beat 1, the count-in note left out: "
                      << (int) lined.size() << " notes" << (ok5 ? "  ok" : "  FAILED") << std::endl;
            od2.stop();

            // An existing clip shorter than the loop is stretched over it; its notes stay, new notes go in
            transport.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (secAt (8.0)) });
            auto existing = organ->insertMIDIClip ("My riff", te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (secAt (4.0))), nullptr);
            existing->getSequence().addNote (48, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
            const auto before = clipsOn (organ);
            Overdub od3;
            od3.start (*edit, *organ, {}, Overdub::asPlayed);
            od3.notePlayed (55, 100, secAt (6.0), secAt (6.5));
            const auto riff = notesIn (existing.get());
            const bool ok6 = od3.getClip() == existing.get() && clipsOn (organ) == before
                             && std::abs (existing->getEditTimeRange().getEnd().inSeconds() - 4.0) < 0.001
                             && riff.size() == 2 && riff[0].first == 48 && std::abs (riff[0].second - 1.0) < 0.001 && riff[1].first == 55;
            std::cout << "  your own clip under the loop is used and stretched to the loop end ("
                      << juce::String (existing->getEditTimeRange().getEnd().inSeconds(), 2) << " s); your note stays, the new one is added"
                      << (ok6 ? "  ok" : "  FAILED") << std::endl;
            od3.stop();
            std::cout << "  stopped: not layering any more" << (! od3.isActive() && od3.getClip() == nullptr ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.34: the pitch editor - the whole recording studied, notes moved,
        //  corrected to the key, straightened; untouched notes stay as sung
        //======================================================================
        void pitchEditTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "pitch editor (1.34):" << std::endl;
            const double sr = 44100.0;
            const int len = (int) (5.0 * sr);
            // A sung voice: harmonics shaped like a vowel, with vibrato on the first two notes
            struct Sung { double from, to; double midi; double vibrato; };
            const Sung sung[] = { { 1.0, 2.0, 56.7, 0.25 }, { 2.3, 3.3, 60.0, 0.25 }, { 3.6, 4.4, 63.2, 0.0 } };
            juce::AudioBuffer<float> voice (1, len);
            voice.clear();
            {
                double phase = 0.0;
                for (int i = 0; i < len; ++i)
                {
                    const double t = i / sr;
                    for (auto& n : sung)
                        if (t >= n.from && t < n.to)
                        {
                            const double env = juce::jlimit (0.0, 1.0, juce::jmin (t - n.from, n.to - t) / 0.03);
                            const double midi = n.midi + n.vibrato * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * (t - n.from));
                            const double f0 = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
                            phase += 2.0 * juce::MathConstants<double>::pi * f0 / sr;
                            double v = 0.0;
                            for (int h = 1; h <= 20; ++h)
                            {
                                const double f = f0 * h;
                                const double shape = std::exp (-std::pow ((f - 700.0) / 500.0, 2.0)) + 0.6 * std::exp (-std::pow ((f - 1200.0) / 600.0, 2.0)) + 0.15;
                                v += std::sin (phase * h) * shape / h;
                            }
                            voice.setSample (0, i, (float) (0.25 * env * v));
                        }
                }
            }
            auto spread = [] (const PitchEdit::Analysis& a, double from, double to)
            {
                std::vector<float> v;
                for (size_t f = 0; f < a.melody.pitch.size(); ++f)
                {
                    const auto t = a.melody.firstFrameSec + (double) f * a.melody.frameSec;
                    if (t >= from && t < to && a.melody.pitch[f] > 0.0f) v.push_back (a.melody.pitch[f]);
                }
                if (v.size() < 4) return std::pair<float, float> { 0.0f, 0.0f };
                double mean = 0.0; for (auto x : v) mean += x; mean /= (double) v.size();
                double var = 0.0; for (auto x : v) var += (x - mean) * (x - mean);
                std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                return std::pair<float, float> { v[v.size() / 2], (float) std::sqrt (var / (double) v.size()) };
            };

            // 1. The whole recording studied: three notes, where they were sung
            const auto a = PitchEdit::analyse (voice, sr);
            const bool ok1 = a.notes.size() == 3 && std::abs (a.notes[0].sung - 56.7f) < 0.1f && std::abs (a.notes[1].sung - 60.0f) < 0.1f
                             && std::abs (a.notes[2].sung - 63.2f) < 0.1f;
            std::cout << "  the recording studied: " << (int) a.notes.size() << " notes at";
            for (auto& n : a.notes) std::cout << " " << juce::String (n.sung, 2);
            std::cout << " (sung 56.70, 60.00, 63.20)" << (ok1 ? "  ok" : "  FAILED") << std::endl;
            if (a.notes.size() != 3) return;

            // 2. The key: A flat by 30 cents goes to A; a blue note stays blue when allowed
            Theory::Key cMajor;
            const auto n1 = PitchEdit::nearestInKey (56.7f, cMajor, true), blue = PitchEdit::nearestInKey (63.2f, cMajor, true),
                       noBlue = PitchEdit::nearestInKey (63.2f, cMajor, false);
            std::cout << "  nearest in C major: 56.7 -> " << n1 << ", a sung Eb with blue notes -> " << blue << ", without -> " << noBlue
                      << (n1 == 57 && blue == 63 && noBlue == 64 ? "  ok" : "  FAILED") << std::endl;

            // 3. Correct the flat note: it is on A now; the other notes are untouched, sample for sample
            auto notes = a.notes;
            PitchEdit::correct (notes[0], cMajor, true, 1.0f);
            juce::AudioBuffer<float> fixed;
            PitchEdit::render (voice, sr, a, notes, fixed);
            const auto af = PitchEdit::analyse (fixed, sr);
            const auto [p0, sd0] = spread (af, 1.2, 1.8);
            float untouched = 0.0f;
            for (int i = (int) (2.45 * sr); i < (int) (4.4 * sr); ++i) untouched = juce::jmax (untouched, std::abs (fixed.getSample (0, i) - voice.getSample (0, i)));
            const auto levelChange = juce::Decibels::gainToDecibels (fixed.getRMSLevel (0, (int) (1.2 * sr), (int) (0.6 * sr)))
                                   - juce::Decibels::gainToDecibels (voice.getRMSLevel (0, (int) (1.2 * sr), (int) (0.6 * sr)));
            const bool ok3 = std::abs (p0 - 57.0f) < 0.08f && untouched == 0.0f && std::abs (levelChange) < 2.0f;
            std::cout << "  the flat note corrected: heard at " << juce::String (p0, 2) << " (want 57.00), level " << juce::String (levelChange, 1)
                      << " dB; the other notes " << (untouched == 0.0f ? "exactly as sung" : "changed") << (ok3 ? "  ok" : "  FAILED") << std::endl;

            // 4. Drag the middle note up a whole step: it is heard there, with its vibrato
            notes = a.notes;
            notes[1].target = 62.0f;
            juce::AudioBuffer<float> moved;
            PitchEdit::render (voice, sr, a, notes, moved);
            const auto am = PitchEdit::analyse (moved, sr);
            const auto [pOrig, sdOrig] = spread (a, 2.5, 3.1);
            const auto [p1, sd1] = spread (am, 2.5, 3.1);
            const bool ok4 = std::abs (p1 - 62.0f) < 0.1f && sdOrig > 0.05f && sd1 > sdOrig * 0.6f && sd1 < sdOrig * 1.6f;
            std::cout << "  a note dragged to D: heard at " << juce::String (p1, 2) << ", its vibrato " << juce::String (sd1, 2)
                      << " (sung " << juce::String (sdOrig, 2) << ")" << (ok4 ? "  ok" : "  FAILED") << std::endl;

            // 5. Straighten it fully: the wobble goes, the note stays
            notes = a.notes;
            notes[1].straighten = 1.0f;
            juce::AudioBuffer<float> straight;
            PitchEdit::render (voice, sr, a, notes, straight);
            const auto as = PitchEdit::analyse (straight, sr);
            const auto [p2, sd2] = spread (as, 2.5, 3.1);
            const bool ok5 = std::abs (p2 - 60.0f) < 0.1f && sd2 < sdOrig * 0.4f;
            std::cout << "  straightened 100 %: wobble " << juce::String (sdOrig, 2) << " -> " << juce::String (sd2, 2) << ", the note at "
                      << juce::String (p2, 2) << (ok5 ? "  ok" : "  FAILED") << std::endl;

            // 6. In the song: the clip plays the corrected recording; the changes are kept with it; back to as sung
            {
                const auto src = folder.getChildFile ("pitch_voice.wav");
                src.deleteFile();
                {
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, 1, 24).release());
                    w->writeFromAudioSampleBuffer (voice, 0, len);
                }
                auto editFile = folder.getChildFile ("pitch.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                auto clip = track->insertWaveClip ("voice", src, { { te::TimePosition(), te::TimePosition::fromSeconds (5.0) }, {} }, false);
                auto* wc = dynamic_cast<te::WaveAudioClip*> (clip.get());
                notes = a.notes;
                PitchEdit::correct (notes[0], cMajor, true, 1.0f);
                juce::String report;
                const bool used = wc != nullptr && PitchEdit::use (*wc, fixed, sr, notes, report);
                const auto playing = wc != nullptr ? wc->getOriginalFile() : juce::File();
                const auto kept = wc != nullptr ? PitchEdit::savedNotes (*wc) : std::vector<PitchEdit::Note>();
                const bool ok6 = used && PitchEdit::isEdited (*wc) && playing != src && playing.existsAsFile()
                                 && PitchEdit::recordingAsSung (*wc) == src && kept.size() == 1 && std::abs (kept[0].target - 57.0f) < 0.01f;
                std::cout << "  in the song: the clip plays \"" << playing.getFileName() << "\", " << (int) kept.size()
                          << " changed note kept with it (" << report << ")" << (ok6 ? "  ok" : "  FAILED") << std::endl;
                if (wc != nullptr) PitchEdit::restore (*wc);
                const bool ok7 = wc != nullptr && ! PitchEdit::isEdited (*wc) && wc->getOriginalFile() == src && PitchEdit::savedNotes (*wc).empty();
                std::cout << "  back to the notes as sung: \"" << (wc != nullptr ? wc->getOriginalFile().getFileName() : juce::String()) << "\""
                          << (ok7 ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.35: harmonies that follow runs in the key and keep the words clear;
        //  the vocal echo; the vocal level rider
        //======================================================================
        void vocalPart3Tests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "harmonies, echo and level rider (1.35):" << std::endl;
            const double sr = 44100.0;
            const auto twoPi = 2.0 * juce::MathConstants<double>::pi;
            auto writeMono = [&] (const juce::File& f, const juce::AudioBuffer<float>& b)
            {
                f.deleteFile();
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            };
            // A sung vowel at a moving pitch (MIDI notes per sample)
            auto sing = [&] (juce::AudioBuffer<float>& b, int from, int to, std::function<double (double)> midiAt, double gain)
            {
                double phase = 0.0;
                for (int i = from; i < to; ++i)
                {
                    const double t = (i - from) / sr;
                    const double env = juce::jlimit (0.0, 1.0, juce::jmin (t, (to - i) / sr) / 0.02);
                    const double f0 = 440.0 * std::pow (2.0, (midiAt (t) - 69.0) / 12.0);
                    phase += twoPi * f0 / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 16; ++h)
                    {
                        const double f = f0 * h;
                        v += std::sin (phase * h) * (std::exp (-std::pow ((f - 700.0) / 500.0, 2.0)) + 0.6 * std::exp (-std::pow ((f - 1200.0) / 600.0, 2.0)) + 0.15) / h;
                    }
                    b.setSample (0, i, b.getSample (0, i) + (float) (gain * env * v));
                }
            };
            auto medianPitch = [] (const Harmony::Melody& m, double from, double to)
            {
                std::vector<float> v;
                for (size_t f = 0; f < m.pitch.size(); ++f)
                {
                    const auto t = m.firstFrameSec + (double) f * m.frameSec;
                    if (t >= from && t < to && m.pitch[f] > 0.0f) v.push_back (m.pitch[f]);
                }
                if (v.empty()) return 0.0f;
                std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                return v[v.size() / 2];
            };

            // 1. A fast gospel run in one breath, C D E F G (0.13 s each) over C: the third above stays in the key
            {
                juce::AudioBuffer<float> lead (1, (int) (2.5 * sr));
                lead.clear();
                const int run[] = { 60, 62, 64, 65, 67 };
                sing (lead, (int) (0.5 * sr), (int) (0.5 * sr + 5 * 0.13 * sr + 0.3 * sr), [&run] (double t)
                {
                    const int k = juce::jlimit (0, 4, (int) (t / 0.13));
                    return (double) run[k];
                }, 0.25);
                const auto src = folder.getChildFile ("run_lead.wav");
                writeMono (src, lead);
                Harmony::Context ctx;                                     // C major, no chords: follows the key
                const auto melody = Harmony::fitToSong (Harmony::findMelody (src), ctx);
                const auto dest = folder.getChildFile ("run_third_up.wav");
                dest.deleteFile();
                const bool rendered = Harmony::renderPart (src, melody, ctx, 4, 1, 0.0f, dest);
                const auto heard = Harmony::findMelody (dest);
                const int want[] = { 64, 65, 67, 69, 71 };               // E F G A B: in C major
                int inKey = 0;
                juce::String got;
                for (int k = 0; k < 5; ++k)
                {
                    const auto p = medianPitch (heard, 0.5 + k * 0.13 + 0.035, 0.5 + (k + 1) * 0.13 - 0.035);
                    got << " " << juce::String (p, 1);
                    if (std::abs (p - (float) want[k]) < 0.35f) ++inKey;
                }
                std::cout << "  a fast run C D E F G, third above:" << got << " (want 64 65 67 69 71): " << inKey << " of 5 in the key"
                          << (rendered && inKey >= 4 ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. The words stay clear: an "s" between two sung notes is in the harmony as sung (not moved), softer
            {
                juce::AudioBuffer<float> lead (1, (int) (3.0 * sr));
                lead.clear();
                sing (lead, (int) (0.5 * sr), (int) (1.3 * sr), [] (double) { return 64.0; }, 0.25);
                sing (lead, (int) (1.6 * sr), (int) (2.4 * sr), [] (double) { return 67.0; }, 0.25);
                juce::Random rnd (3);
                juce::IIRFilter hp;
                hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 4500.0));
                for (int i = (int) (1.38 * sr); i < (int) (1.52 * sr); ++i)
                    lead.setSample (0, i, hp.processSingleSampleRaw (0.4f * (rnd.nextFloat() * 2.0f - 1.0f)));
                const auto src = folder.getChildFile ("s_lead.wav");
                writeMono (src, lead);
                Harmony::Context ctx;
                const auto melody = Harmony::fitToSong (Harmony::findMelody (src), ctx);
                const auto dest = folder.getChildFile ("s_third_up.wav");
                dest.deleteFile();
                Harmony::renderPart (src, melody, ctx, 4, 1, 0.0f, dest);
                double hsr = sr;
                const auto h = readWav (dest, hsr);
                // How alike the harmony's "s" is to the lead's (1 = the same sound)
                double xy = 0.0, xx = 0.0, yy = 0.0;
                for (int i = (int) (1.41 * sr); i < (int) (1.49 * sr) && i < h.getNumSamples(); ++i)
                {
                    const double x = lead.getSample (0, i), y = h.getSample (0, i);
                    xy += x * y; xx += x * x; yy += y * y;
                }
                const auto alike = xy / std::sqrt (xx * yy + 1.0e-20);
                const auto softer = 10.0 * std::log10 ((yy + 1.0e-20) / (xx + 1.0e-20));
                std::cout << "  the \"s\" between two notes in the harmony: " << juce::String (alike, 2) << " alike the lead's (1 = the same), "
                          << juce::String (softer, 1) << " dB" << (alike > 0.9 && softer < -3.0 && softer > -20.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. The parts sing the plain chord: over Cmaj9 the alto under E is C (the 9th and 7th are left out)
            {
                Theory::Key c;
                Harmony::ChordSpan rich;
                rich.upper = { 0, 2, 4, 7, 11 };
                rich.bass = 0;
                rich.triad = { 0, 4, 7 };
                const auto alto = Harmony::harmonyNote (0, 65, &rich, c, 0);     // F over Cmaj9: not a chord note
                const auto plain = Harmony::harmonyNote (0, 67, &rich, c, 0);
                std::cout << "  over Cmaj9: under F the alto sings " << alto << ", under G " << plain << " (want 62 or 60, 64)"
                          << ((alto == 62 || alto == 60) && plain == 64 ? "  ok" : "  FAILED") << std::endl;
            }

            // Render helper for the effects
            auto render = [&] (const juce::AudioBuffer<float>& in, const juce::String& name, std::function<void (te::AudioTrack&)> setup)
            {
                const auto src = folder.getChildFile (name + "_src.wav");
                writeMono (src, in);
                auto editFile = folder.getChildFile (name + ".tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                const auto secs = in.getNumSamples() / sr;
                track->insertWaveClip ("v", src, { { te::TimePosition(), te::TimePosition::fromSeconds (secs) }, {} }, false);
                if (setup) setup (*track);
                const auto out = folder.getChildFile (name + ".wav");
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (secs) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = out;
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                double osr = sr;
                auto b = readWav (out, osr);
                if (b.getNumSamples() < in.getNumSamples() - 10) b.setSize (2, in.getNumSamples(), false, true);
                return b;
            };
            auto echoOn = [&] (te::AudioTrack& t, float duck, float fb, int timeIdx, float dry)
            {
                auto p = Mixing::createBuiltIn (t.edit, VocalDelayPlugin::xmlTypeName);
                t.pluginList.insertPlugin (p, 0, nullptr);
                if (auto* d = dynamic_cast<VocalDelayPlugin*> (p.get()))
                {
                    d->setTempoForTests (120.0);
                    d->timeIndex.setParameter ((float) timeIdx, juce::dontSendNotification);
                    d->feedback.setParameter (fb, juce::dontSendNotification);
                    d->ducking.setParameter (duck, juce::dontSendNotification);
                    d->width.setParameter (0.0f, juce::dontSendNotification);
                    d->wetDb.setParameter (0.0f, juce::dontSendNotification);
                    d->dryDb.setParameter (dry, juce::dontSendNotification);
                }
            };

            // 4. The echo comes back in time with the song (1/4 note at 120 BPM = 0.5 s), softer each time, darker
            {
                juce::AudioBuffer<float> burst (1, (int) (3.0 * sr));
                burst.clear();
                sing (burst, (int) (0.5 * sr), (int) (0.6 * sr), [] (double) { return 69.0; }, 0.3);
                const auto out = render (burst, "echo_time", [&] (te::AudioTrack& t) { echoOn (t, 0.0f, 30.0f, 0, -60.0f); });
                const auto first = rmsDb (out, 0, sr, 1.0, 1.1), second = rmsDb (out, 0, sr, 1.5, 1.6), before = rmsDb (out, 0, sr, 0.75, 0.95);
                const auto drop = first - second;
                const bool ok = first > before + 20.0 && drop > 7.0 && drop < 16.0;
                std::cout << "  the echo at 0.5 s (a 1/4 note at 120 BPM): " << juce::String (first, 1) << " dB, the next one "
                          << juce::String (drop, 1) << " dB softer, nothing between (" << juce::String (before, 1) << " dB)" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Ducking: the echo is much quieter while the voice sings and opens up after
            {
                juce::AudioBuffer<float> line (1, (int) (3.5 * sr));
                line.clear();
                sing (line, (int) (0.3 * sr), (int) (2.0 * sr), [] (double t) { return 64.0 + (t > 0.8 ? 3.0 : 0.0); }, 0.25);
                const auto open = render (line, "echo_noduck", [&] (te::AudioTrack& t) { echoOn (t, 0.0f, 30.0f, 1, -60.0f); });
                const auto ducked = render (line, "echo_duck", [&] (te::AudioTrack& t) { echoOn (t, 100.0f, 30.0f, 1, -60.0f); });
                const auto during = rmsDb (open, 0, sr, 1.0, 1.9) - rmsDb (ducked, 0, sr, 1.0, 1.9);
                const auto after = rmsDb (open, 0, sr, 2.5, 2.85) - rmsDb (ducked, 0, sr, 2.5, 2.85);   // it opens over about 0.4 s
                std::cout << "  ducking: the echo " << juce::String (during, 1) << " dB quieter while singing, " << juce::String (after, 1)
                          << " dB in the gap after" << (during > 8.0 && after < 3.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. The level rider brings a soft line and a strong line closer, before the compressor
            {
                juce::AudioBuffer<float> lines (1, (int) (5.0 * sr));
                lines.clear();
                sing (lines, (int) (0.3 * sr), (int) (2.0 * sr), [] (double) { return 62.0; }, 0.03);     // soft
                sing (lines, (int) (2.6 * sr), (int) (4.4 * sr), [] (double) { return 62.0; }, 0.3);      // strong (20 dB louder)
                const auto out = render (lines, "rider", [&] (te::AudioTrack& t)
                {
                    auto p = Mixing::createBuiltIn (t.edit, VocalRiderPlugin::xmlTypeName);
                    t.pluginList.insertPlugin (p, 0, nullptr);
                    Mixing::applyPreset (*p, "Lead vocal: every word clear");
                });
                const auto gapBefore = rmsDb (lines, 0, sr, 3.2, 4.2) - rmsDb (lines, 0, sr, 1.0, 1.9);
                const auto gapAfter = rmsDb (out, 0, sr, 3.2, 4.2) - rmsDb (out, 0, sr, 1.0, 1.9);
                const auto peak = juce::Decibels::gainToDecibels (out.getMagnitude (0, 0, out.getNumSamples()));
                std::cout << "  the level rider: a soft and a strong line " << juce::String (gapBefore, 1) << " dB apart, now "
                          << juce::String (gapAfter, 1) << " dB" << (gapBefore - gapAfter > 10.0 && peak < 0.0f ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. The shared Delay of a new song is the vocal echo, all echo
            {
                auto editFile = folder.getChildFile ("sharedecho.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->ensureNumberOfAudioTracks (1);
                auto* ret = Mixing::ensureReturn (*edit, Mixing::delayBus);
                VocalDelayPlugin* echo = nullptr;
                if (ret != nullptr)
                    for (auto* q : ret->pluginList.getPlugins())
                        if (auto* d = dynamic_cast<VocalDelayPlugin*> (q)) echo = d;
                const bool ok = echo != nullptr && echo->dryDb.getCurrentValue() <= -59.5f && echo->wetDb.getCurrentValue() > -0.5f;
                std::cout << "  the shared Delay is the vocal echo (all echo, the dry voice stays on the track)" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.36: Flex Time - the start of every note found, a note moved, its
        //  neighbours untouched, lined up to the grid, kept with the pitch editor
        //======================================================================
        void flexTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "flex time (1.36):" << std::endl;
            const double sr = 44100.0;
            const int len = (int) (3.5 * sr);
            const double starts[] = { 0.5, 1.0, 1.6, 2.1, 2.8 };
            const double pitches[] = { 220.0, 261.6, 329.6, 293.7, 246.9 };
            juce::AudioBuffer<float> played (1, len);
            played.clear();
            for (int k = 0; k < 5; ++k)
                for (int i = (int) (starts[k] * sr); i < len; ++i)
                {
                    const double t = i / sr - starts[k];
                    if (t > 0.45) break;
                    double v = 0.0;
                    for (int h = 1; h <= 6; ++h) v += std::sin (2.0 * juce::MathConstants<double>::pi * pitches[k] * h * t) / h;
                    played.setSample (0, i, played.getSample (0, i) + (float) (0.35 * std::exp (-t * 7.0) * juce::jmin (1.0, t / 0.002) * v));
                }

            auto near = [] (const std::vector<double>& v, double t, double tol)
            {
                for (auto x : v) if (std::abs (x - t) <= tol) return true;
                return false;
            };

            // 1. Every note start found
            const auto onsets = Flex::findOnsets (played, sr);
            int found = 0;
            for (auto t : starts) if (near (onsets, t, 0.012)) ++found;
            std::cout << "  note starts found: " << (int) onsets.size() << " (" << found << " of 5 within 12 ms)"
                      << (found == 5 && onsets.size() == 5 ? "  ok" : "  FAILED") << std::endl;
            if (onsets.size() != 5) return;

            // 2. The third note moved 100 ms earlier: heard there; everything else exactly as played
            auto markers = Flex::markersFor (onsets);
            markers[2].target = markers[2].source - 0.1;
            juce::AudioBuffer<float> moved;
            Flex::render (played, sr, markers, moved);
            const auto heard = Flex::findOnsets (moved, sr);
            const bool movedThere = near (heard, 1.5, 0.012) && ! near (heard, 1.6, 0.03);
            float before = 0.0f, after = 0.0f;
            for (int i = 0; i < (int) std::lround (markers[1].source * sr) - 64; ++i) before = juce::jmax (before, std::abs (moved.getSample (0, i) - played.getSample (0, i)));
            for (int i = (int) std::lround (markers[3].source * sr); i < len; ++i) after = juce::jmax (after, std::abs (moved.getSample (0, i) - played.getSample (0, i)));
            if (juce::SystemStats::getEnvironmentVariable ("GPS_DEBUG_FLEX", {}).isNotEmpty())
            {
                std::cout << "    markers:"; for (auto& mk : markers) std::cout << " " << mk.source << "->" << mk.target; std::cout << std::endl;
                std::cout << "    heard:"; for (auto t : heard) std::cout << " " << t; std::cout << std::endl;
                int firstDiff = -1, lastDiff = -1;
                for (int i = 0; i < len; ++i) if (moved.getSample (0, i) != played.getSample (0, i)) { if (firstDiff < 0) firstDiff = i; lastDiff = i; }
                std::cout << "    differs from " << firstDiff / sr << " to " << lastDiff / sr << std::endl;
            }
            const bool ok2 = movedThere && before == 0.0f && after == 0.0f && moved.getNumSamples() == len;
            std::cout << "  a note moved 100 ms earlier: heard at " << (movedThere ? "1.50 s" : "the wrong place")
                      << "; the notes before and after " << (before == 0.0f && after == 0.0f ? "exactly as played" : "changed")
                      << ", same length" << (ok2 ? "  ok" : "  FAILED") << std::endl;

            // 3. Its attack stays crisp (not smeared by the stretch)
            const auto peakNow = moved.getMagnitude (0, (int) (1.497 * sr), (int) (0.03 * sr));
            const auto peakThen = played.getMagnitude (0, (int) (1.597 * sr), (int) (0.03 * sr));
            const auto attackDb = juce::Decibels::gainToDecibels (peakNow) - juce::Decibels::gainToDecibels (peakThen);
            std::cout << "  the moved note's attack: " << juce::String (attackDb, 2) << " dB from the original"
                      << (std::abs (attackDb) < 1.0f ? "  ok" : "  FAILED") << std::endl;

            // 4. Line up: notes a little late go onto the grid (half way at 50 %), never past a neighbour
            {
                std::vector<Flex::Marker> m { { 0.48, 0.48 }, { 1.03, 1.03 }, { 1.52, 1.52 } };
                auto grid = [] (double t) { return std::round (t / 0.5) * 0.5; };
                auto full = m;
                Flex::lineUp (full, { 1, 2 }, grid, 1.0f, 3.0);
                auto half = m;
                Flex::lineUp (half, { 1, 2 }, grid, 0.5f, 3.0);
                const bool ok = std::abs (full[1].target - 1.0) < 1.0e-9 && std::abs (full[2].target - 1.5) < 1.0e-9 && full[0].target == 0.48
                                && std::abs (half[1].target - 1.015) < 1.0e-9 && std::abs (half[2].target - 1.51) < 1.0e-9;
                std::cout << "  line up to the grid: 1.03 -> " << juce::String (full[1].target, 3) << ", 1.52 -> " << juce::String (full[2].target, 3)
                          << "; at 50 %: " << juce::String (half[1].target, 3) << ", " << juce::String (half[2].target, 3) << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. In the song, with the pitch editor: the timing stays when the notes are corrected, and comes back off
            {
                const auto src = folder.getChildFile ("flex_played.wav");
                src.deleteFile();
                {
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, 1, 24).release());
                    w->writeFromAudioSampleBuffer (played, 0, len);
                }
                auto editFile = folder.getChildFile ("flex.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                auto clip = track->insertWaveClip ("keys", src, { { te::TimePosition(), te::TimePosition::fromSeconds (3.5) }, {} }, false);
                auto* wc = dynamic_cast<te::WaveAudioClip*> (clip.get());
                auto onsetsOf = [] (const juce::File& f)
                {
                    juce::AudioFormatManager fm;
                    fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                    if (r == nullptr) return std::vector<double>();
                    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                    r->read (&b, 0, b.getNumSamples(), 0, true, true);
                    return Flex::findOnsets (b, r->sampleRate);
                };
                juce::String report;
                const bool used = wc != nullptr && Flex::use (*wc, moved, sr, markers, report);
                const bool flexOn = used && Flex::isEdited (*wc) && wc->getOriginalFile() != src && Flex::recordingAsPlayed (*wc) == src;
                // Now the pitch editor changes a note: the clip must still have the moved timing
                PitchEdit::Note fake;
                fake.start = 0.5; fake.end = 0.9; fake.sung = 57.0f; fake.target = 57.3f;
                juce::String pr;
                const bool pitched = wc != nullptr && PitchEdit::use (*wc, played, sr, { fake }, pr);
                const auto afterPitch = wc != nullptr ? onsetsOf (wc->getOriginalFile()) : std::vector<double>();
                const bool timingKept = pitched && near (afterPitch, 1.5, 0.012) && ! near (afterPitch, 1.6, 0.03)
                                        && PitchEdit::recordingAsSung (*wc) == src && Flex::isEdited (*wc);
                std::cout << "  in the song: " << report << " The pitch editor then changes a note: the moved timing "
                          << (timingKept ? "stays" : "was lost") << (flexOn && timingKept ? "  ok" : "  FAILED") << std::endl;
                if (wc != nullptr) PitchEdit::restore (*wc);
                const auto afterRestore = wc != nullptr ? onsetsOf (wc->getOriginalFile()) : std::vector<double>();
                const bool stillMoved = wc != nullptr && Flex::isEdited (*wc) && near (afterRestore, 1.5, 0.012);
                if (wc != nullptr) Flex::restore (*wc);
                const bool backAsPlayed = wc != nullptr && ! Flex::isEdited (*wc) && wc->getOriginalFile() == src;
                std::cout << "  back to the notes as sung: the timing " << (stillMoved ? "stays moved" : "was lost")
                          << "; back to the timing as played: the recording as played" << (stillMoved && backAsPlayed ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.37: mixing tools - classic compressor, tape, width, channel EQ, punch
        //======================================================================
        void mixToolsTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "mixing tools (1.37):" << std::endl;
            const double sr = 44100.0;
            const auto twoPi = 2.0 * juce::MathConstants<double>::pi;
            // Render a stereo buffer through effects set up by "setup"
            auto render = [&] (const juce::AudioBuffer<float>& in, const juce::String& name, std::function<void (te::AudioTrack&)> setup)
            {
                const auto src = folder.getChildFile (name + "_src.wav");
                src.deleteFile();
                {
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, in.getNumChannels(), 24).release());
                    w->writeFromAudioSampleBuffer (in, 0, in.getNumSamples());
                }
                auto editFile = folder.getChildFile (name + ".tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                te::EditFileOperations (*edit).save (true, true, false);
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                const auto secs = in.getNumSamples() / sr;
                track->insertWaveClip ("v", src, { { te::TimePosition(), te::TimePosition::fromSeconds (secs) }, {} }, false);
                if (setup) setup (*track);
                const auto out = folder.getChildFile (name + ".wav");
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (secs) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = out;
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                double osr = sr;
                auto b = readWav (out, osr);
                if (b.getNumSamples() < in.getNumSamples() - 10) b.setSize (2, in.getNumSamples(), false, true);
                return b;
            };
            auto add = [] (te::AudioTrack& t, const char* type, const char* preset) -> te::Plugin*
            {
                auto p = Mixing::createBuiltIn (t.edit, type);
                if (p == nullptr) return nullptr;
                t.pluginList.insertPlugin (p, 0, nullptr);
                if (preset != nullptr) Mixing::applyPreset (*p, preset);
                return p.get();
            };
            auto tone = [&] (double seconds, std::function<float (double)> f, int channels = 1)
            {
                juce::AudioBuffer<float> b (channels, (int) (seconds * sr));
                for (int i = 0; i < b.getNumSamples(); ++i)
                    for (int c = 0; c < channels; ++c) b.setSample (c, i, f (i / sr));
                return b;
            };

            // 1. The classic compressor: each character brings soft and loud closer; Mix (parallel) less so
            {
                auto lines = tone (4.0, [&] (double t) { return (float) ((t >= 1.5 && t < 3.0 ? 0.5 : 0.05) * std::sin (twoPi * 220.0 * t)); });
                const auto gapDry = rmsDb (lines, 0, sr, 2.0, 2.9) - rmsDb (lines, 0, sr, 0.5, 1.4);
                juce::String txt;
                bool allCloser = true;
                const char* presets[] = { "Vocal: smooth and even", "Drums: punchy", "Band or group: glue" };
                for (auto* pr : presets)
                {
                    const auto out = render (lines, juce::String ("cc_") + pr[0], [&] (te::AudioTrack& t) { add (t, ClassicCompPlugin::xmlTypeName, pr); });
                    const auto gap = rmsDb (out, 0, sr, 2.0, 2.9) - rmsDb (out, 0, sr, 0.5, 1.4);
                    txt << " " << juce::String (gap, 1);
                    // Glue is meant to be gentle (1-3 dB): it only has to work a little
                    allCloser = allCloser && gapDry - gap >= (pr[0] == 'B' ? 2.0 : 4.0);
                }
                const auto full = render (lines, "cc_full", [&] (te::AudioTrack& t)
                { if (auto* p = dynamic_cast<ClassicCompPlugin*> (add (t, ClassicCompPlugin::xmlTypeName, "Drums: punchy"))) p->mix.setParameter (100.0f, juce::dontSendNotification); });
                const auto par = render (lines, "cc_par", [&] (te::AudioTrack& t)
                { if (auto* p = dynamic_cast<ClassicCompPlugin*> (add (t, ClassicCompPlugin::xmlTypeName, "Drums: punchy"))) p->mix.setParameter (40.0f, juce::dontSendNotification); });
                const auto gapFull = rmsDb (full, 0, sr, 2.0, 2.9) - rmsDb (full, 0, sr, 0.5, 1.4);
                const auto gapPar = rmsDb (par, 0, sr, 2.0, 2.9) - rmsDb (par, 0, sr, 0.5, 1.4);
                const bool ok = allCloser && gapPar > gapFull + 2.0;
                std::cout << "  classic compressor: " << juce::String (gapDry, 1) << " dB apart, smooth/punchy/glue:" << txt
                          << "; parallel at 40 %: " << juce::String (gapPar, 1) << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. The punchy (FET) character catches the start of a loud note faster than the smooth one
            {
                auto hit = tone (2.0, [&] (double t) { return (float) ((t >= 1.0 ? 0.6 : 0.02) * std::sin (twoPi * 200.0 * t)); });
                auto setStyle = [&] (int st) { return [&, st] (te::AudioTrack& t)
                {
                    if (auto* p = dynamic_cast<ClassicCompPlugin*> (add (t, ClassicCompPlugin::xmlTypeName, nullptr)))
                    {
                        p->style.setParameter ((float) st, juce::dontSendNotification);
                        p->thresholdDb.setParameter (-20.0f, juce::dontSendNotification);
                        p->ratio.setParameter (8.0f, juce::dontSendNotification);
                        p->attackMs.setParameter (10.0f, juce::dontSendNotification);
                    }
                }; };
                const auto opto = render (hit, "cc_opto", setStyle (0)), fet = render (hit, "cc_fet", setStyle (1));
                auto overshoot = [&] (const juce::AudioBuffer<float>& b)
                { return juce::Decibels::gainToDecibels (b.getMagnitude (0, (int) (1.0 * sr), (int) (0.01 * sr))) - juce::Decibels::gainToDecibels (b.getMagnitude (0, (int) (1.6 * sr), (int) (0.2 * sr))); };
                const auto o = overshoot (opto), f = overshoot (fet);
                std::cout << "  the first 10 ms of a loud note above its steady level: smooth " << juce::String (o, 1) << " dB, punchy "
                          << juce::String (f, 1) << " dB" << (f < o - 1.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Tape warmth: harmonics grow with drive, the level stays about the same, the low bump is there
            {
                auto sine = tone (2.0, [&] (double t) { return (float) (0.4 * std::sin (twoPi * 220.0 * t)); });
                auto driveAt = [&] (float d) { return [&, d] (te::AudioTrack& t)
                {
                    if (auto* p = dynamic_cast<TapePlugin*> (add (t, TapePlugin::xmlTypeName, nullptr)))
                    { p->drive.setParameter (d, juce::dontSendNotification); p->bump.setParameter (0.0f, juce::dontSendNotification); p->softTop.setParameter (20000.0f, juce::dontSendNotification); }
                }; };
                const auto soft = render (sine, "tape_lo", driveAt (4.0f)), hard = render (sine, "tape_hi", driveAt (18.0f));
                auto h2 = [&] (const juce::AudioBuffer<float>& b) { return toneDb (b, sr, 440.0, 0.5, 1.5) - toneDb (b, sr, 220.0, 0.5, 1.5); };
                auto h3 = [&] (const juce::AudioBuffer<float>& b) { return toneDb (b, sr, 660.0, 0.5, 1.5) - toneDb (b, sr, 220.0, 0.5, 1.5); };
                const auto level = rmsDb (hard, 0, sr, 0.5, 1.5) - rmsDb (sine, 0, sr, 0.5, 1.5);
                auto low = tone (2.0, [&] (double t) { return (float) (0.02 * std::sin (twoPi * 85.0 * t)); });
                const auto bumped = render (low, "tape_bump", [&] (te::AudioTrack& t)
                { if (auto* p = dynamic_cast<TapePlugin*> (add (t, TapePlugin::xmlTypeName, nullptr))) { p->drive.setParameter (0.0f, juce::dontSendNotification); p->bump.setParameter (2.0f, juce::dontSendNotification); } });
                const auto bumpDb = toneDb (bumped, sr, 85.0, 0.5, 1.5) - toneDb (low, sr, 85.0, 0.5, 1.5);
                const bool ok = h3 (hard) > h3 (soft) + 6.0 && h2 (hard) > -60.0 && std::abs (level) < 3.0 && std::abs (bumpDb - 2.0) < 0.7;
                std::cout << "  tape: 3rd harmonic " << juce::String (h3 (soft), 1) << " -> " << juce::String (h3 (hard), 1) << " dB with more drive, 2nd "
                          << juce::String (h2 (hard), 1) << " dB, level " << juce::String (level, 1) << " dB, low bump +" << juce::String (bumpDb, 1) << " dB"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Stereo width: 0 % is mono, 200 % doubles the sides above the bass, the bass stays in the middle
            {
                auto st = tone (2.0, [] (double) { return 0.0f; }, 2);
                for (int i = 0; i < st.getNumSamples(); ++i)
                {
                    const double t = i / sr;
                    const auto hi = 0.2 * std::sin (twoPi * 2000.0 * t), lo = 0.2 * std::sin (twoPi * 60.0 * t);
                    st.setSample (0, i, (float) (hi + lo));
                    st.setSample (1, i, (float) (0.5 * hi - lo));               // different left and right
                }
                auto widthAt = [&] (float w, float mono) { return [&, w, mono] (te::AudioTrack& t)
                { if (auto* p = dynamic_cast<WidthPlugin*> (add (t, WidthPlugin::xmlTypeName, nullptr))) { p->width.setParameter (w, juce::dontSendNotification); p->monoBelowHz.setParameter (mono, juce::dontSendNotification); } }; };
                const auto mono = render (st, "w_mono", widthAt (0.0f, 20.0f));
                float diff = 0.0f;
                for (int i = 0; i < mono.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (mono.getSample (0, i) - mono.getSample (1, i)));
                const auto wide = render (st, "w_wide", widthAt (200.0f, 150.0f));
                auto sideOf = [&] (const juce::AudioBuffer<float>& b, double f)
                {
                    juce::AudioBuffer<float> side (1, b.getNumSamples());
                    for (int i = 0; i < b.getNumSamples(); ++i) side.setSample (0, i, 0.5f * (b.getSample (0, i) - b.getSample (1, i)));
                    return toneDb (side, sr, f, 0.5, 1.5);
                };
                const auto hiGain = sideOf (wide, 2000.0) - sideOf (st, 2000.0), loGain = sideOf (wide, 60.0) - sideOf (st, 60.0);
                const bool ok = diff < 1.0e-4f && std::abs (hiGain - 6.02) < 0.4 && loGain < -12.0;
                std::cout << "  stereo width: mono at 0 %; at 200 % the sides +" << juce::String (hiGain, 1) << " dB, the bass sides "
                          << juce::String (loGain, 1) << " dB (in the middle)" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Channel EQ: the curve and the sound agree; the low cut cuts
            {
                auto probeEdit = te::createEmptyEdit (engine, folder.getChildFile ("ceq_probe.tracktionedit"));
                auto pp = Mixing::createBuiltIn (*probeEdit, ChannelEqPlugin::xmlTypeName);
                auto* ceq = dynamic_cast<ChannelEqPlugin*> (pp.get());
                bool ok = ceq != nullptr;
                float at1k = 0.0f, at50 = 0.0f, rendered = 0.0f;
                if (ceq != nullptr)
                {
                    ceq->bell1Hz.setParameter (1000.0f, juce::dontSendNotification);
                    ceq->bell1Db.setParameter (6.0f, juce::dontSendNotification);
                    ceq->lowCut.setParameter (100.0f, juce::dontSendNotification);
                    at1k = ceq->responseDb (1000.0);
                    at50 = ceq->responseDb (50.0);
                    auto sine = tone (1.5, [&] (double t) { return (float) (0.1 * std::sin (twoPi * 1000.0 * t)); });
                    const auto out = render (sine, "ceq", [&] (te::AudioTrack& t)
                    {
                        if (auto* p = dynamic_cast<ChannelEqPlugin*> (add (t, ChannelEqPlugin::xmlTypeName, nullptr)))
                        {
                            p->bell1Hz.setParameter (1000.0f, juce::dontSendNotification);
                            p->bell1Db.setParameter (6.0f, juce::dontSendNotification);
                            p->lowCut.setParameter (100.0f, juce::dontSendNotification);
                        }
                    });
                    rendered = (float) (toneDb (out, sr, 1000.0, 0.4, 1.2) - toneDb (sine, sr, 1000.0, 0.4, 1.2));
                    ok = std::abs (at1k - 6.0f) < 0.3f && at50 < -20.0f && std::abs (rendered - 6.0f) < 0.5f;
                }
                std::cout << "  channel EQ: bell +6 dB at 1 kHz -> curve " << juce::String (at1k, 1) << " dB, heard " << juce::String (rendered, 1)
                          << " dB; low cut at 100 Hz: 50 Hz at " << juce::String (at50, 1) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. Punch: more attack lifts each hit above its ring; less ring shortens it
            {
                auto hits = tone (2.0, [&] (double t)
                {
                    const auto local = std::fmod (t, 0.5);
                    return (float) (0.4 * std::exp (-local * 6.0) * std::sin (twoPi * 180.0 * t));
                });
                auto punchAt = [&] (float a, float s) { return [&, a, s] (te::AudioTrack& t)
                { if (auto* p = dynamic_cast<PunchPlugin*> (add (t, PunchPlugin::xmlTypeName, nullptr))) { p->attack.setParameter (a, juce::dontSendNotification); p->sustain.setParameter (s, juce::dontSendNotification); } }; };
                auto hitToRing = [&] (const juce::AudioBuffer<float>& b)
                { return juce::Decibels::gainToDecibels (b.getMagnitude (0, (int) (1.0 * sr), (int) (0.01 * sr))) - rmsDb (b, 0, sr, 1.2, 1.45); };
                const auto plain = render (hits, "p_plain", punchAt (0.0f, 0.0f));
                const auto more = render (hits, "p_attack", punchAt (100.0f, 0.0f));
                const auto tight = render (hits, "p_tight", punchAt (0.0f, -100.0f));
                const auto a0 = hitToRing (plain), a1 = hitToRing (more);
                const auto ringCut = rmsDb (tight, 0, sr, 1.2, 1.45) - rmsDb (plain, 0, sr, 1.2, 1.45);
                std::cout << "  punch: each hit " << juce::String (a0, 1) << " -> " << juce::String (a1, 1) << " dB above its ring with more attack; less ring: "
                          << juce::String (ringCut, 1) << " dB" << (a1 > a0 + 3.0 && ringCut < -3.0 ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.38: more band styles (modern worship, neo-soul, funk, reggae, two-step,
        //  South African, amapiano, zouk, and 3/4 for hymns like Amazing Grace)
        //======================================================================
        void bandStylesTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "More band styles (1.38)" << std::endl;
            auto chord = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            const Theory::Chord prog[] = { chord (0, ""), chord (5, ""), chord (7, ""), chord (9, "m"), chord (0, ""), chord (5, ""), chord (7, "7"), chord (0, "") };
            Theory::Key key;
            auto styleIndex = [] (const char* name)
            {
                for (int i = 0; i < (int) Backing::styles().size(); ++i)
                    if (juce::String (Backing::styles()[(size_t) i].name) == name) return i;
                return -1;
            };
            auto play = [&] (int si, double bpb, bool full)
            {
                std::vector<ChordTrack::Event> ev;
                for (int i = 0; i < 8; ++i) { ChordTrack::Event e; e.chord = prog[i]; e.start = i * bpb; e.length = bpb; ev.push_back (e); }
                Backing::Settings s;
                s.style = si;
                s.humanise = 0.0f;
                s.fills = false;
                s.ending = false;
                s.answer = false;
                s.drumVariation = false;
                s.growth = false;
                return Backing::arrange (ev, { { 0.0, 8 * bpb, full ? "Chorus" : "Verse" } }, key, bpb, s);
            };

            // 1. The new styles are there, each with its own groove, and every groove fills its bar
            {
                const char* names[] = { "Modern worship (driving 8ths)", "Worship build (toms)", "Neo-soul gospel", "Gospel funk (fast praise)",
                                        "Reggae praise (one drop)", "Gospel two-step (quartet)", "South African praise", "Amapiano worship",
                                        "Zouk praise", "Gospel waltz (3/4)", "3/4 hymn", "3/4 worship (driving)" };
                int found = 0;
                juce::StringArray grooves;
                for (auto* n : names)
                    if (const auto si = styleIndex (n); si >= 0)
                    {
                        ++found;
                        grooves.addIfNotAlreadyThere (Backing::styles()[(size_t) si].groove);
                    }
                int badGrooves = 0;
                for (auto& g : Grooves::all())
                    for (auto& l : g.lanes)
                        if ((int) std::strlen (l.steps) != g.numerator * g.stepsPerBeat) ++badGrooves;
                std::cout << "  new styles: " << found << " of 12, " << grooves.size() << " grooves of their own, " << Backing::styles().size()
                          << " styles in all; grooves that do not fill their bar: " << badGrooves
                          << (found == 12 && grooves.size() == 12 && Backing::styles().size() >= 33 && badGrooves == 0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. A song in 3/4 now has styles; the band plays in 3 (bass on each bar's first beat)
            {
                int fit34 = 0;
                for (auto& st : Backing::styles()) if (Backing::fits (st, 3, 4)) ++fit34;
                const auto parts = play (styleIndex ("Gospel waltz (3/4)"), 3.0, true);
                int bassOnOne = 0, bassNotes = 0, keysOnTwoThree = 0, keysNotes = 0, players = 0;
                for (auto& p : parts)
                {
                    if (! p.notes.empty()) ++players;
                    for (auto& n : p.notes)
                    {
                        const auto inBar = std::fmod (n.start, 3.0);
                        if (p.player == Backing::bass) { ++bassNotes; if (inBar < 0.01) ++bassOnOne; }
                        if (p.player == Backing::keys && n.pitch >= 60) { ++keysNotes; if (std::abs (inBar - 1.0) < 0.01 || std::abs (inBar - 2.0) < 0.01) ++keysOnTwoThree; }
                    }
                }
                std::cout << "  3/4: " << fit34 << " styles fit; the waltz: " << players << " players, bass on beat one " << bassOnOne << " of " << bassNotes
                          << ", right hand on beats two and three " << keysOnTwoThree << " of " << keysNotes
                          << (fit34 == 3 && players == 5 && bassOnOne >= 8 && keysOnTwoThree >= 12 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Reggae one drop: the kick only on beat three; off-beat piano skank
            {
                const auto parts = play (styleIndex ("Reggae praise (one drop)"), 4.0, true);
                int kicks = 0, kicksOnThree = 0, skank = 0, keysAll = 0;
                for (auto& p : parts)
                    for (auto& n : p.notes)
                    {
                        const auto inBar = std::fmod (n.start, 4.0);
                        if (p.player == Backing::drums && n.pitch == 36) { ++kicks; if (std::abs (inBar - 2.0) < 0.01) ++kicksOnThree; }
                        if (p.player == Backing::keys) { ++keysAll; const auto f = std::fmod (inBar, 1.0); if (std::abs (f - 0.5) < 0.01) ++skank; }
                    }
                std::cout << "  one drop: kick on beat three " << kicksOnThree << " of " << kicks << ", piano off the beat " << skank << " of " << keysAll
                          << (kicks == 8 && kicksOnThree == 8 && keysAll > 0 && skank == keysAll ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Two-step: triplet feel (notes on the thirds of the beat; the guitar's strums spread on purpose)
            {
                const auto parts = play (styleIndex ("Gospel two-step (quartet)"), 4.0, true);
                int triplet = 0, offGrid = 0;
                for (auto& p : parts)
                    for (auto& n : p.notes)
                    {
                        if (p.player == Backing::guitar) continue;
                        const auto f = std::fmod (n.start, 1.0);
                        const bool onTriplet = f < 0.01 || std::abs (f - 1.0 / 3.0) < 0.01 || std::abs (f - 2.0 / 3.0) < 0.01 || f > 0.99;
                        if (! onTriplet) ++offGrid;
                        else if (f > 0.01 && f < 0.99) ++triplet;
                    }
                std::cout << "  two-step: " << triplet << " notes on the triplet, " << offGrid << " off the triplet grid"
                          << (triplet > 20 && offGrid == 0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Verses lighter than choruses in the new styles
            {
                int lighter = 0, total = 0;
                for (auto* n : { "Modern worship (driving 8ths)", "Worship build (toms)", "Neo-soul gospel", "Gospel funk (fast praise)",
                                 "South African praise", "Amapiano worship", "Zouk praise", "Gospel waltz (3/4)", "3/4 hymn", "3/4 worship (driving)" })
                {
                    const auto si = styleIndex (n);
                    if (si < 0) continue;
                    const double bpb = Backing::styles()[(size_t) si].numerator;
                    size_t light = 0, full = 0;
                    for (auto& p : play (si, bpb, false)) light += p.notes.size();
                    for (auto& p : play (si, bpb, true)) full += p.notes.size();
                    ++total;
                    if (full > light) ++lighter;
                }
                std::cout << "  verses lighter than choruses: " << lighter << " of " << total << (total == 10 && lighter == total ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. The band picks a style that suits the song's tempo
            {
                auto name = [] (int i) { return i >= 0 ? juce::String (Backing::styles()[(size_t) i].name) : juce::String ("none"); };
                int ranged = 0;
                for (auto& st : Backing::styles()) { double lo = 0, hi = 0; if (Backing::tempoRange (st, lo, hi)) ++ranged; }
                const auto at65 = name (Backing::suggestedStyle (4, 4, 65.0));
                const auto at150 = name (Backing::suggestedStyle (4, 4, 150.0));
                const auto waltz = name (Backing::suggestedStyle (3, 4, 90.0));
                const auto fast3 = name (Backing::suggestedStyle (3, 4, 140.0));
                const auto none = Backing::suggestedStyle (5, 4, 100.0);
                double lo = 0, hi = 0;
                const bool parsed = Backing::tempoRange (Backing::styles()[0], lo, hi) && lo == 95.0 && hi == 120.0;
                std::cout << "  tempo picks: 65 BPM " << at65 << ", 150 BPM " << at150 << ", 3/4 at 90 " << waltz << ", 3/4 at 140 " << fast3
                          << "; " << ranged << " styles with a tempo range"
                          << (parsed && at65 == "Worship ballad" && at150 == "Gospel shout (fast)" && waltz == "Gospel waltz (3/4)"
                              && fast3 == "3/4 worship (driving)" && none == -1 && ranged >= 30 ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. In a 3/4 song: the band makes its five tracks and they sound
            {
                auto editFile = folder.getChildFile ("band34.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->tempoSequence.getTempos()[0]->setBpm (90.0);
                edit->tempoSequence.getTimeSig (0)->setStringTimeSig ("3/4");
                edit->ensureNumberOfAudioTracks (1);
                for (int i = 0; i < 8; ++i) ChordTrack::add (*edit, prog[i], i * 3.0, 3.0);
                Backing::Settings s;
                s.style = styleIndex ("Gospel waltz (3/4)");
                Backing::apply (*edit, key, 3.0, s);
                int clips = 0, notes = 0;
                for (auto* t : te::getAudioTracks (*edit))
                    for (auto* c : t->getClips())
                        if (Backing::isBandClip (*c))
                        {
                            ++clips;
                            if (auto* mc = dynamic_cast<te::MidiClip*> (c)) notes += mc->getSequence().getNumNotes();
                        }
                te::EditFileOperations (*edit).save (true, true, false);
                auto out = folder.getChildFile ("band34.wav");
                out.deleteFile();
                te::Renderer::renderToFile (*edit, out, false);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                float l1 = 0, h1 = 0, l2 = 0, h2 = 0;
                if (rd != nullptr) rd->readMaxLevels (0, rd->lengthInSamples, l1, h1, l2, h2);
                const auto peak = juce::jmax (std::abs (l1), h1, std::abs (l2), h2);
                std::cout << "  a 3/4 song: " << clips << " band clips, " << notes << " notes, peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB"
                          << (clips == 5 && notes > 60 && peak > 0.02f ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.39: the orchestra from VSCO 2 (sound packs): strings that hold a chord
        //======================================================================
        float pitchOf (const juce::AudioBuffer<float>& b, int from, int len, double sr);     // below, with the guitar tests

        void orchestraTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "Orchestra packs (1.39)" << std::endl;
            const double sr = 44100.0;

            // 1. The new instruments, each on its pack
            {
                const char* ids[] = { "strings", "stringsSwell", "pizzicato", "violins", "cellos", "brass", "brassStabs", "frenchHorn", "flute", "oboe", "clarinet" };
                int good = 0;
                for (auto* id : ids)
                    if (auto* c = Instruments::find (id))
                    {
                        const juce::String pack (c->pack);
                        if (c->kind == Instruments::Kind::sampler && juce::String (c->patch).endsWith (".sfz")
                            && (pack == "strings-vsco" || pack == "brass-vsco" || pack == "woodwinds-vsco")) ++good;
                    }
                juce::StringArray all;
                for (auto& c : Instruments::all()) all.add (c.id);
                juce::StringArray unique (all);
                unique.removeDuplicates (false);
                std::cout << "  orchestra instruments: " << good << " of 11 on the VSCO 2 packs; " << all.size() << " instruments, ids unique "
                          << (unique.size() == all.size() ? "yes" : "no") << (good == 11 && unique.size() == all.size() ? "  ok" : "  FAILED") << std::endl;
            }

            const bool realPack = SoundPacks::isInstalled ("strings-vsco");
            if (! realPack)
            {
                const auto before = MidiFiles::instrumentForProgram (48, false);
                std::cout << "  not downloaded: a string part in a MIDI file plays on " << before << (before != "strings" ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. A small test pack in the builder's form: a looped sustain, a held C4 sounds for 5 seconds
            const auto packFolder = SoundPacks::getPackFolder ("strings-vsco");
            if (! realPack)
            {
                packFolder.getChildFile ("samples").createDirectory();
                const int key = 60;
                const auto f0 = 440.0 * std::pow (2.0, (key - 69) / 12.0);
                const int len = (int) (sr * 2.0);
                juce::AudioBuffer<float> b (2, len);
                for (int i = 0; i < len; ++i)
                {
                    const double t = i / sr;
                    const double env = juce::jmin (1.0, t / 0.2);
                    double v = 0.0;
                    for (int k = 1; k <= 5; ++k) v += (0.3 / k) * std::sin (juce::MathConstants<double>::twoPi * f0 * k * t);
                    b.setSample (0, i, (float) (v * env)); b.setSample (1, i, (float) (v * env));
                }
                if (auto w = WavFiles::writer (packFolder.getChildFile ("samples").getChildFile ("sus60.wav"), sr, 2, 16))
                    w->writeFromAudioSampleBuffer (b, 0, len);
                // A loop of a whole number of periods, as the builder's crossfade makes seamless
                const int period = (int) std::round (sr / f0 * 50.0);
                const int loopEnd = (int) (sr * 1.8);
                const juce::String region = "<region> sample=samples/sus60.wav lokey=0 hikey=127 pitch_keycenter=60 lovel=1 hivel=127 amp_veltrack=60 "
                                            "ampeg_attack=0.08 ampeg_release=0.6 loop_mode=loop_continuous loop_start=" + juce::String (loopEnd - period)
                                            + " loop_end=" + juce::String (loopEnd - 1) + "\n";
                for (auto* file : { "StringSection.sfz", "StringsSwell.sfz", "Violins.sfz", "Cellos.sfz", "Pizzicato.sfz" })
                    packFolder.getChildFile (file).replaceWithText ("<control> default_path=\n" + region);
                packFolder.getChildFile ("pack.json").replaceWithText ("{ \"id\": \"strings-vsco\", \"version\": \"test\", \"instruments\": [ { \"name\": \"String Section (VSCO 2)\", \"sfz\": \"StringSection.sfz\" } ] }");
            }
            {
                const auto out = folder.getChildFile ("strings_held.wav");
                render (engine, out, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "strings"; },
                        [] (te::MidiList& seq) { seq.addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (7.5), 100, 0, nullptr); }, 7.0);
                juce::AudioBuffer<float> a;
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (out) })
                {
                    a.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                    r->read (&a, 0, (int) r->lengthInSamples, 0, true, true);
                }
                const double rate = sr;
                auto rms = [&] (double from, double to)
                {
                    const int s0 = (int) (from * rate), s1 = juce::jmin (a.getNumSamples(), (int) (to * rate));
                    return s1 > s0 ? juce::Decibels::gainToDecibels (a.getRMSLevel (0, s0, s1 - s0), -120.0f) : -120.0f;
                };
                // The render runs at 90 BPM: 7.5 beats = 5 s held
                const auto early = rms (0.5, 1.0), late = rms (4.0, 4.8), after = rms (6.3, 6.9);
                const auto f = a.getNumSamples() > 0 ? pitchOf (a, (int) (3.0 * rate), 8192, rate) : 0.0f;
                const bool ok = a.getNumSamples() > 0 && early > -40.0f && std::abs (late - early) < 6.0f && after < late - 20.0f
                             && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 261.63)) < 0.5;
                std::cout << "  held chord: " << juce::String (early, 1) << " dB at the start, " << juce::String (late, 1) << " dB after 4 s (the 2 s recording loops), "
                          << juce::String (after, 1) << " dB after the release, C4 heard at " << juce::String (f, 1) << " Hz" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Once downloaded: the band's organ can play the strings, the melody player the violins, MIDI strings use them
            {
                const auto organSounds = Backing::soundsFor (Backing::organ);
                const bool organ = std::find (organSounds.begin(), organSounds.end(), juce::String ("strings")) != organSounds.end()
                                && std::find (organSounds.begin(), organSounds.end(), juce::String ("pizzicato")) == organSounds.end();
                bool melody = false;
                for (auto& [id, name] : MelodyTools::melodyInstruments()) melody = melody || id == "violins";
                const auto midiStrings = MidiFiles::instrumentForProgram (48, false), midiViolin = MidiFiles::instrumentForProgram (40, false);
                std::cout << "  installed: organ player can use String Section " << (organ ? "yes" : "no") << ", melody player Violins " << (melody ? "yes" : "no")
                          << ", MIDI strings on " << midiStrings << ", violin on " << midiViolin
                          << (organ && melody && midiStrings == "strings" && midiViolin == "violins" ? "  ok" : "  FAILED") << std::endl;
            }
            if (! realPack)
            {
                Sfz::Library::getInstance().forget (packFolder.getChildFile ("StringSection.sfz"));
                packFolder.deleteRecursively();
            }
        }

        //======================================================================
        //  1.40: the synthesizer (pads, plucks, leads, brass, bass, log drum,
        //  the DX7-style electric piano and the M1-style bright piano)
        //======================================================================
        void synthTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "Synthesizer (1.40)" << std::endl;
            const double sr = 44100.0;
            auto load = [] (const juce::File& f)
            {
                juce::AudioBuffer<float> b;
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
                {
                    b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                }
                return b;
            };
            auto rms = [sr] (const juce::AudioBuffer<float>& b, double from, double to, int ch = 0)
            {
                const int s0 = (int) (from * sr), s1 = juce::jmin (b.getNumSamples(), (int) (to * sr));
                return s1 > s0 ? juce::Decibels::gainToDecibels (b.getRMSLevel (juce::jmin (ch, b.getNumChannels() - 1), s0, s1 - s0), -120.0f) : -120.0f;
            };
            // Zero crossings per second of a stretch: a rough "how bright" measure
            auto crossings = [sr] (const juce::AudioBuffer<float>& b, double from, double to)
            {
                const int s0 = (int) (from * sr), s1 = juce::jmin (b.getNumSamples(), (int) (to * sr));
                int n = 0;
                const auto* x = b.getReadPointer (0);
                for (int i = s0 + 1; i < s1; ++i) if ((x[i - 1] < 0.0f) != (x[i] < 0.0f)) ++n;
                return (double) n / juce::jmax (1.0e-9, to - from);
            };
            auto finite = [] (const juce::AudioBuffer<float>& b)
            {
                for (int c = 0; c < b.getNumChannels(); ++c)
                    for (int i = 0; i < b.getNumSamples(); ++i)
                        if (! std::isfinite (b.getSample (c, i))) return false;
                return true;
            };
            auto withPreset = [] (const char* name)
            {
                return [name] (te::Plugin& p) { if (auto* pr = SynthPlugin::findPreset (name)) dynamic_cast<SynthPlugin&> (p).applyPreset (*pr); };
            };
            const double beat = 60.0 / 90.0;      // the test renders run at 90 BPM

            // 1. The instrument list: seven entries play the same synth, each starting on its own sound
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                edit->ensureNumberOfAudioTracks (1);
                auto* t = te::getAudioTracks (*edit)[0];
                int good = 0;
                juce::StringArray trackNames;
                for (auto* id : { "dx7Piano", "m1Piano", "synth", "synthPluck", "synthLead", "synthBass", "logDrum" })
                {
                    auto* c = Instruments::find (id);
                    if (c == nullptr || c->kind != Instruments::Kind::synth) continue;
                    for (auto* p : t->pluginList.getPlugins()) if (p->isSynth()) p->deleteFromParent();
                    if (auto p = edit->getPluginCache().createNewPlugin (SynthPlugin::xmlTypeName, {}))
                    {
                        dynamic_cast<SynthPlugin&> (*p).chooseInstrument (id);
                        t->pluginList.insertPlugin (p, 0, nullptr);
                    }
                    auto* sy = dynamic_cast<SynthPlugin*> (StudioEngine::getInstrumentPlugin (*t));
                    if (sy != nullptr && StudioEngine::getInstrumentId (*t) == id && sy->presetName.get() == SynthPlugin::defaultPresetFor (id)
                        && SynthPlugin::findPreset (sy->presetName.get()) != nullptr) ++good;
                    trackNames.addIfNotAlreadyThere (StudioEngine::trackNameFor (id));
                }
                std::cout << "  instrument list: " << good << " of 7 synth sounds start on their own preset; tracks named " << trackNames.joinIntoString (", ")
                          << (good == 7 && trackNames.size() == 5 ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Every preset sounds, at a sensible level, never clipping
            {
                int sounded = 0, bad = 0;
                float quiet = 0.0f, loud = -120.0f;
                juce::String quietName, loudName;
                for (auto& pr : SynthPlugin::presets())
                {
                    const juce::String cat (pr.category);
                    const bool low = cat == "Bass" || cat == "Log drum";
                    const bool single = low || cat == "Leads";
                    const auto f = folder.getChildFile ("synth_preset.wav");
                    render (engine, f, SynthPlugin::xmlTypeName, withPreset (pr.name), [low, single] (te::MidiList& seq)
                    {
                        if (single) { seq.addNote (low ? 36 : 72, te::BeatPosition(), te::BeatDuration::fromBeats (3.0), 100, 0, nullptr); return; }
                        for (int n : { 60, 64, 67 }) seq.addNote (n, te::BeatPosition(), te::BeatDuration::fromBeats (3.0), 100, 0, nullptr);
                    }, 3.5);
                    const auto b = load (f);
                    const auto peak = b.getMagnitude (0, b.getNumSamples());
                    // The loudest third of a second while the note is held (plucks are short, pads swell in slowly)
                    float level = -120.0f;
                    for (double w = 0.0; w < 1.8; w += 0.15) level = juce::jmax (level, rms (b, w, w + 0.3));
                    if (std::getenv ("GPS_SYNTH_LEVELS") != nullptr) std::cout << "    level " << pr.name << " " << level << std::endl;
                    const bool ok = finite (b) && peak < 0.98f && level > -32.0f;
                    if (ok) ++sounded; else { ++bad; std::cout << "    " << pr.name << ": peak " << juce::Decibels::gainToDecibels (peak) << " dB, level " << level << " dB" << std::endl; }
                    if (quietName.isEmpty() || level < quiet) { quiet = level; quietName = pr.name; }
                    if (level > loud) { loud = level; loudName = pr.name; }
                }
                std::cout << "  presets: " << sounded << " of " << SynthPlugin::presets().size() << " sound cleanly; quietest " << quietName << " "
                          << juce::String (quiet, 1) << " dB, loudest " << loudName << " " << juce::String (loud, 1) << " dB"
                          << (bad == 0 && SynthPlugin::presets().size() >= 24 && loud - quiet < 16.0f ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. DX7-style electric piano: harder playing is brighter; a held note fades like a real one
            {
                const auto soft = folder.getChildFile ("dx7_soft.wav"), hard = folder.getChildFile ("dx7_hard.wav");
                auto note = [] (int vel) { return [vel] (te::MidiList& seq) { seq.addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (5.0), vel, 0, nullptr); }; };
                render (engine, soft, SynthPlugin::xmlTypeName, withPreset ("Bright Electric Piano (DX7 style)"), note (40), 4.0);
                render (engine, hard, SynthPlugin::xmlTypeName, withPreset ("Bright Electric Piano (DX7 style)"), note (127), 4.0);
                const auto a = load (soft), b = load (hard);
                const auto brightSoft = crossings (a, 0.02, 0.2), brightHard = crossings (b, 0.02, 0.2);
                const auto early = rms (b, 0.05, 0.3), later = rms (b, 2.8, 3.2);
                const auto f = pitchOf (b, (int) (1.0 * sr), 8192, sr);
                const bool ok = brightHard > brightSoft * 1.3 && early - later > 6.0f && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 261.63)) < 0.5;
                std::cout << "  DX7 piano: brightness soft " << juce::roundToInt (brightSoft) << ", hard " << juce::roundToInt (brightHard)
                          << " crossings/s; held note fades " << juce::String (early - later, 1) << " dB in 3 s; C4 at " << juce::String (f, 1) << " Hz"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. M1-style bright piano: in tune, bright, fades while held
            {
                const auto out = folder.getChildFile ("m1_piano.wav");
                render (engine, out, SynthPlugin::xmlTypeName, withPreset ("Bright Piano (M1 style)"),
                        [] (te::MidiList& seq) { seq.addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (5.0), 100, 0, nullptr); }, 4.0);
                const auto b = load (out);
                const auto f = pitchOf (b, (int) (0.5 * sr), 8192, sr);
                const auto bright = crossings (b, 0.02, 0.2);
                const auto early = rms (b, 0.05, 0.3), later = rms (b, 2.8, 3.2);
                const bool ok = finite (b) && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 261.63)) < 0.5 && bright > 261.63 * 2.5 && early - later > 6.0f;
                std::cout << "  M1 piano: C4 at " << juce::String (f, 1) << " Hz, " << juce::roundToInt (bright) << " crossings/s (bright), fades "
                          << juce::String (early - later, 1) << " dB in 3 s" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Log drum: the pitch slides down after the hit, and the hit is short
            {
                const auto out = folder.getChildFile ("log_drum.wav");
                render (engine, out, SynthPlugin::xmlTypeName, withPreset ("Log Drum (amapiano)"),
                        [] (te::MidiList& seq) { seq.addNote (45, te::BeatPosition(), te::BeatDuration::fromBeats (2.0), 110, 0, nullptr); }, 3.0);
                const auto b = load (out);
                const auto start = crossings (b, 0.005, 0.03), settledCross = crossings (b, 0.15, 0.35);
                const auto settled = 2.0 * pitchOf (b, (int) (0.15 * sr), 4096, sr);
                const auto hit = rms (b, 0.0, 0.1), after = rms (b, 1.4, 1.6);
                const bool ok = finite (b) && start > settledCross * 1.3 && hit - after > 30.0f && settled > 110.0 * 2 * 0.8 && settled < 110.0 * 2 * 1.25;
                std::cout << "  log drum: " << juce::roundToInt (start / 2) << " Hz at the hit sliding to " << juce::roundToInt (settled / 2) << " Hz (A2 110 Hz); "
                          << juce::String (hit - after, 1) << " dB quieter after 1.5 s" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. Lead: one note at a time; the second key glides from the first
            {
                const auto out = folder.getChildFile ("synth_lead.wav");
                render (engine, out, SynthPlugin::xmlTypeName, withPreset ("Smooth Lead"), [beat] (te::MidiList& seq)
                {
                    juce::ignoreUnused (beat);
                    seq.addNote (69, te::BeatPosition(), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr);
                    seq.addNote (81, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr);
                }, 3.0);
                const auto b = load (out);
                const auto f1 = pitchOf (b, (int) (0.3 * sr), 4096, sr);
                const auto f2 = pitchOf (b, (int) ((beat * 1.0 + 0.5) * sr), 4096, sr);
                const bool ok = std::abs (12.0 * std::log2 (juce::jmax (1.0f, f1) / 440.0)) < 0.6 && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f2) / 880.0)) < 0.6;
                std::cout << "  lead: A4 " << juce::String (f1, 1) << " Hz, then only A5 " << juce::String (f2, 1) << " Hz (not both)" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. The supersaw pad is wide (left and right differ); the echo follows the song's tempo
            {
                const auto out = folder.getChildFile ("synth_pad.wav");
                render (engine, out, SynthPlugin::xmlTypeName, withPreset ("Supersaw Praise Pad"),
                        [] (te::MidiList& seq) { for (int n : { 60, 64, 67 }) seq.addNote (n, te::BeatPosition(), te::BeatDuration::fromBeats (3.0), 100, 0, nullptr); }, 3.0);
                const auto b = load (out);
                double lr = 0.0, ll = 1.0e-12, rr = 1.0e-12;
                for (int i = (int) (0.5 * sr); i < (int) (1.5 * sr) && i < b.getNumSamples(); ++i)
                {
                    const auto l = b.getSample (0, i), r = b.getSample (1, i);
                    lr += l * r; ll += l * l; rr += r * r;
                }
                const auto corr = lr / std::sqrt (ll * rr);

                const auto echoFile = folder.getChildFile ("synth_echo.wav");
                render (engine, echoFile, SynthPlugin::xmlTypeName, [] (te::Plugin& p)
                {
                    auto& s = dynamic_cast<SynthPlugin&> (p);
                    s.applyPreset (*SynthPlugin::findPreset ("Arp Pluck"));
                    s.space = 0.0f; s.echo = 0.8f; s.echoBeats = 0.75f;
                }, [] (te::MidiList& seq) { seq.addNote (72, te::BeatPosition(), te::BeatDuration::fromBeats (0.1), 110, 0, nullptr); }, 2.0);
                const auto e = load (echoFile);
                // The loudest moment after the note has died away
                // (the first repeat is on the left; the next crosses to the right)
                const int from = (int) (0.35 * sr), to = juce::jmin (e.getNumSamples(), (int) (0.7 * sr));
                int at = from; float best = 0.0f;
                for (int i = from; i < to; ++i) { const auto v = std::abs (e.getSample (0, i)); if (v > best) { best = v; at = i; } }
                const auto echoAt = at / sr, expected = 0.75 * beat;
                const bool ok = corr < 0.95 && std::abs (echoAt - expected) < 0.03;
                std::cout << "  pad width: left/right alike " << juce::String (corr, 2) << " (1 = mono); echo after " << juce::String (echoAt, 3)
                          << " s (a dotted eighth at 90 BPM is " << juce::String (expected, 3) << " s)" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 8. Where the synth appears: the band's bass and organ, the melody player, MIDI files
            {
                const auto bass = Backing::soundsFor (Backing::bass), organ = Backing::soundsFor (Backing::organ), keys = Backing::soundsFor (Backing::keys);
                auto has = [] (const std::vector<juce::String>& v, const char* id) { return std::find (v.begin(), v.end(), juce::String (id)) != v.end(); };
                bool lead = false;
                for (auto& [id, name] : MelodyTools::melodyInstruments()) lead = lead || id == "synthLead";
                const auto ep = MidiFiles::instrumentForProgram (5, false), sb = MidiFiles::instrumentForProgram (38, false);
                const bool ok = has (bass, "synthBass") && has (bass, "logDrum") && has (organ, "synth") && has (keys, "dx7Piano") && has (keys, "m1Piano")
                             && lead && ep == "dx7Piano" && sb == "synthBass" && MidiFiles::programForInstrument ("dx7Piano", "Electric Piano") == 5;
                std::cout << "  in the band (bass: synth bass and log drum; organ: synth pad; piano: DX7 and M1), the melody player (lead), MIDI files (EP2 -> "
                          << ep << ", synth bass -> " << sb << ")" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.41: Psalmist v187 and the Studio: the Key & Chords reading coming in,
        //  the finished work going back (chords, release details, rehearsal tracks)
        //======================================================================
        void psalmistStudioTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "Psalmist v187 link (1.41)" << std::endl;
            auto str = [] (const juce::var& v) { return v.toString(); };
            const auto base = folder.getChildFile ("psalmist187");
            base.deleteRecursively();
            base.createDirectory();
            const double sr = 44100.0, bpm = 90.0, downbeat = 0.5;

            // ---- A "Send to Studio" file: the song, its recording, its Key & Chords reading ----
            // 16 bars in D major, then 8 bars in E major (the key change at beat 64); the recording has a click on every downbeat
            juce::StringArray chordJson;
            const char* inD[] = { "D", "G", "A", "Bm" };
            const char* inE[] = { "E", "A", "B", "C#m7" };
            for (int bar = 0; bar < 24; ++bar)
            {
                const auto beat = bar * 4.0;
                const auto name = bar < 16 ? inD[bar % 4] : inE[bar % 4];
                chordJson.add ("{ \"at\": " + juce::String (downbeat + beat * 60.0 / bpm, 4) + ", \"beat\": " + juce::String (beat) + ", \"beats\": 4, \"name\": \"" + name + "\""
                               + (bar == 5 ? ", \"mine\": true" : "") + " }");
            }
            const juce::String readingJson = "[ { \"songId\": \"songR1\", \"rec\": { \"res\": { \"anything\": 1 }, \"file\": \"grace.wav\", \"size\": 0, \"at\": 0 }, \"summary\": { \"v\": 1, \"bpm\": 90, \"meter\": 4, \"downbeatSec\": 0.5, \"key\": \"D major\", "
                                             "\"keys\": [ { \"at\": 0.5, \"beat\": 0, \"key\": \"D major\" }, { \"at\": 43.17, \"beat\": 64, \"key\": \"E major\" } ], "
                                             "\"chords\": [ " + chordJson.joinIntoString (", ") + " ], "
                                             "\"parts\": [ { \"name\": \"Verse\", \"guessed\": false, \"letter\": \"A\", \"fromBar\": 0, \"bars\": 8, \"barsEach\": 8, \"times\": 1, \"at\": 0.5, \"end\": 21.8 }, "
                                             "{ \"name\": \"Chorus\", \"guessed\": true, \"letter\": \"B\", \"fromBar\": 8, \"bars\": 8, \"barsEach\": 4, \"times\": 2, \"at\": 21.8, \"end\": 43.1 } ] } } ]";
            const juce::String backupJson = R"({ "app": "Psalmist", "schemaVersion": 2, "part": "studio", "songs": [
                { "id": "songR1", "title": "Grace Is Enough", "songKey": "C", "bpm": 72, "themes": ["worship"], "scriptures": ["2 Corinthians 12:9"],
                  "lyrics": "Verse\nYour grace is enough for me\nYour strength is made perfect\n\nChorus\nIt is enough", "chordChart": "[Verse]\n[C]Your grace is enough for me",
                  "createdAt": 1717200000000, "updatedAt": 1717300000000 } ] })";
            const juce::String manifestJson = R"({ "app": "Psalmist", "version": 1, "part": "studio", "memos": [],
                "audio": [ { "id": "songR1", "file": "recordings/audio-songR1.wav", "filename": "grace.wav", "type": "audio/wav", "addedAt": 1717200000000 } ] })";
            juce::MemoryBlock wav;
            {
                juce::AudioBuffer<float> b (1, (int) (sr * 20.0));
                b.clear();
                for (int bar = 0; bar < 30; ++bar)
                {
                    const int at = (int) ((downbeat + bar * 4 * 60.0 / bpm) * sr);
                    for (int i = 0; i < 400 && at + i < b.getNumSamples(); ++i) b.setSample (0, at + i, 0.8f * (1.0f - i / 400.0f));
                }
                const auto tmp = base.getChildFile ("grace.wav");
                if (auto w = WavFiles::writer (tmp, sr, 1, 16)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                tmp.loadFileAsData (wav);
                tmp.deleteFile();
            }
            const auto zipFile = base.getChildFile ("Grace Is Enough - Send to Studio.zip");
            {
                juce::ZipFile::Builder zb;
                auto add = [&zb] (const void* data, size_t size, const juce::String& name)
                { zb.addEntry (std::make_unique<juce::MemoryInputStream> (data, size, true), 0, name, juce::Time::getCurrentTime()); };
                add (backupJson.toRawUTF8(), backupJson.getNumBytesAsUTF8(), "psalmist-backup.json");
                add (manifestJson.toRawUTF8(), manifestJson.getNumBytesAsUTF8(), "recordings/index.json");
                add (wav.getData(), wav.getSize(), "recordings/audio-songR1.wav");
                add (readingJson.toRawUTF8(), readingJson.getNumBytesAsUTF8(), "chord-readings.json");
                juce::FileOutputStream out (zipFile);
                zb.writeToStream (out, nullptr);
            }
            SongLibrary library (base.getChildFile ("Songs"));

            // 1. Reading it: the reading and the song's recording are found
            auto package = Psalmist::read (zipFile, library);
            const auto reading = package->songs.empty() ? Psalmist::Reading() : Psalmist::parseReading (package->songs[0].reading);
            {
                const bool ok = package->error.isEmpty() && package->songs.size() == 1 && reading.valid && reading.chords.size() == 24 && reading.parts.size() == 2
                             && reading.keys.size() == 2 && reading.chords[5].mine && package->songs[0].readingAudio == "recordings/audio-songR1.wav"
                             && package->songs[0].summary.contains ("Key & Chords reading");
                std::cout << "  a Send to Studio file: " << (package->songs.empty() ? juce::String ("no song") : package->songs[0].summary)
                          << "; " << (int) reading.chords.size() << " chords, " << (int) reading.parts.size() << " parts, " << (int) reading.keys.size() << " keys"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Importing with the reading: the song takes the reading's key, tempo and meter; the recording is kept for the Studio
            juce::String studioId;
            {
                const auto r = Psalmist::importSong (*package, package->songs[0], library, true);
                studioId = r.studioId;
                const auto* s = library.find (studioId);
                const auto link = juce::JSON::parse (library.getSongFolder (studioId).getChildFile ("psalmist.json"));
                const auto rec = link["readingRecording"].toString();
                const bool ok = s != nullptr && s->key == "D major" && s->tempo == 90 && s->timeSignature == "4/4" && (bool) link["useReading"]
                             && rec.isNotEmpty() && library.getSongFolder (studioId).getChildFile (rec).existsAsFile();
                std::cout << "  imported with the reading: " << (s != nullptr ? s->key + ", " + juce::String (s->tempo) + " BPM" : juce::String ("?"))
                          << "; the recording kept for the Studio (" << rec << ")" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. In the Studio: chords by beat, the key change, markers for the parts, the recording lined up with bar 1
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                edit->tempoSequence.getTempos()[0]->setBpm (72.0);
                edit->ensureNumberOfAudioTracks (1);
                const auto* song = library.find (studioId);
                const auto key = Theory::keyFromSong (song->getKeyPitchClass(), song->isMinorKey(), song->key);
                const auto start = Psalmist::applyReading (*edit, reading, key);
                const auto events = ChordTrack::getEvents (*edit);
                const auto changes = KeyChanges::get (*edit);
                const auto markers = Markers::get (*edit);
                juce::StringArray markerNames;
                for (auto& m : markers) markerNames.add (m.name + "@" + juce::String (m.beat));
                const auto nameAt = [&] (int i) { return juce::isPositiveAndBelow (i, (int) events.size()) ? Psalmist::chordName (events[(size_t) i].chord, KeyChanges::keyAt (*edit, key, events[(size_t) i].start)) : juce::String(); };
                auto* t = te::getAudioTracks (*edit)[0];
                Psalmist::placeRecording (*t, library.getSongFolder (studioId).getChildFile (juce::JSON::parse (library.getSongFolder (studioId).getChildFile ("psalmist.json"))["readingRecording"].toString()), start);
                double offset = -1.0, clipStart = -1.0;
                if (! t->getClips().isEmpty()) { offset = t->getClips()[0]->getPosition().getOffset().inSeconds(); clipStart = t->getClips()[0]->getPosition().getStart().inSeconds(); }
                const auto tempo = edit->tempoSequence.getTempos()[0]->getBpm();
                const bool ok = events.size() == 24 && nameAt (0) == "D" && nameAt (3) == "Bm" && nameAt (16) == "E" && nameAt (19) == "C#m7"
                             && std::abs (events[16].start - 64.0) < 1.0e-6 && changes.size() == 1 && std::abs (changes[0].beat - 64.0) < 1.0e-6 && changes[0].shift == 2
                             && markerNames.joinIntoString (",") == "Verse@0,Chorus 1?@32,Chorus 2?@48"
                             && std::abs (tempo - 90.0) < 0.01 && std::abs (start - 0.5) < 0.005 && std::abs (offset - 0.5) < 0.005 && std::abs (clipStart) < 1.0e-6;
                std::cout << "  in the Studio: " << (int) events.size() << " chords (" << nameAt (0) << " " << nameAt (3) << " ... " << nameAt (16) << " " << nameAt (19)
                          << "), key change +" << (changes.empty() ? 0 : changes[0].shift) << " at beat " << (changes.empty() ? 0.0 : changes[0].beat) << ", markers "
                          << markerNames.joinIntoString (", ") << "; " << juce::String (tempo, 2) << " BPM; the recording starts " << juce::String (offset, 3)
                          << " s in, so its first downbeat is bar 1" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. A singer who slows down: the tempo follows the singer bar by bar, so the chords stay with the recording
            {
                auto drift = reading;
                double t = drift.downbeatSec;
                for (auto& c : drift.chords)
                {
                    c.at = t;
                    const auto barBpm = 90.0 - 12.0 * c.beat / 96.0;        // 90 slowing to 78
                    t += c.beats * 60.0 / barBpm;
                }
                auto edit = te::createEmptyEdit (engine, juce::File());
                Theory::Key key; key.tonic = 2;
                Psalmist::applyReading (*edit, drift, key);
                const auto tempos = TempoMap::tempos (*edit);
                // Where the engine puts the last chord, against where the singer sang it
                const auto& last = drift.chords.back();
                const auto when = edit->tempoSequence.toTime (te::BeatPosition::fromBeats (last.beat)).inSeconds() + drift.downbeatSec;
                const bool ok = tempos.size() > 3 && std::abs (when - last.at) < 0.12;
                std::cout << "  a singer slowing from 90 to 78 BPM: " << (int) tempos.size() << " tempo changes; the last chord lands "
                          << juce::String (std::abs (when - last.at) * 1000.0, 0) << " ms from where it was sung" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // ---- The finished song in the Studio: sections, chords, a key change for the last chorus ----
            auto song = *library.find (studioId);
            song.sections = { { "Verse", "Your grace is enough for me\nYour strength is made perfect\nIn my weakness\nYou are strong", 8 },
                              { "Chorus", "It is enough\nYour grace is enough", 4 },
                              { "Chorus", "It is enough\nYour grace is enough\nFor me", 4 } };
            song.tempo = 86;
            library.update (song);
            auto edit = te::createEmptyEdit (engine, juce::File());
            edit->tempoSequence.getTempos()[0]->setBpm (86.0);
            const auto key = Theory::keyFromSong (song.getKeyPitchClass(), song.isMinorKey(), song.key);
            auto section = [&] (const char* name, double from, double to)
            {
                edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, name,
                    te::TimeRange (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (from)), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (to))), nullptr);
            };
            section ("Verse", 0, 32);
            section ("Chorus", 32, 48);
            section ("Last Chorus", 48, 64);
            KeyChanges::add (*edit, key, 48.0, 2, false);
            auto chord = [] (int root, const char* q, int bass = -1) { Theory::Chord c; c.root = root; c.quality = q; c.bass = bass; return c; };
            // Verse: D at the start, G halfway through the first line, A, Bm, G (two bars a line)
            ChordTrack::add (*edit, chord (0, ""), 0, 4);
            ChordTrack::add (*edit, chord (5, ""), 4, 4);
            ChordTrack::add (*edit, chord (7, ""), 8, 8);
            ChordTrack::add (*edit, chord (9, "m7"), 16, 8);
            ChordTrack::add (*edit, chord (5, "maj7", 7), 24, 8);
            ChordTrack::add (*edit, chord (5, ""), 32, 8);       // Chorus: G, D/F#
            ChordTrack::add (*edit, chord (0, "", 4), 40, 8);
            ChordTrack::add (*edit, chord (5, ""), 48, 8);       // Last chorus, in E: A, E
            ChordTrack::add (*edit, chord (0, ""), 56, 8);

            // 5. The chord chart Psalmist shows: the chords in the words, the key change in the label
            const auto fin = Psalmist::collectFinished (*edit, song);
            const auto chart = Psalmist::chordChartFor (song, fin);
            {
                const auto lines = juce::StringArray::fromLines (chart);
                const bool ok = lines.size() >= 12 && lines[0] == "[Verse]" && lines[1].startsWith ("[D]Your grace ") && lines[1].contains ("[G]is enough")
                             && ! lines[1].startsWith ("[D][G]") && chart.contains ("[A]Your strength") && chart.contains ("[Bm7]") && chart.contains ("[Gmaj7/A]")
                             && chart.contains ("[Chorus]\n[G]It is enough") && chart.contains ("[D/F#]")
                             && chart.contains (juce::String::fromUTF8 ("[Last Chorus \xc2\xb7 key of E]\n[A]It is enough")) && chart.contains ("[E]");
                std::cout << "  chord chart from the Chord Track:" << std::endl;
                for (auto& l : lines) std::cout << "      " << l << std::endl;
                std::cout << "  ...chords placed in the words, \"key of E\" on the last chorus" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. Lines that do not fit two bars each: the chords go at the start of each line, never guessed into the words
            {
                auto odd = song;
                odd.sections[0].lyrics = "Your grace is enough for me\nYour strength is made perfect\nIn my weakness";      // 3 lines over 8 bars
                const auto c = Psalmist::chordChartFor (odd, fin);
                const auto lines = juce::StringArray::fromLines (c);
                const bool ok = lines.size() > 3 && lines[1].startsWith ("[D][G][A]Your grace") && lines[2].startsWith ("[Bm7]Your strength");
                std::cout << "  three lines over eight bars: chords at the start of each line (" << lines[1] << ")" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. Sending the finished work: key, tempo, chart, studio details, tracks with their kinds
            {
                auto tone = [&] (const juce::String& name, double hz)
                {
                    const auto f = base.getChildFile (name);
                    juce::AudioBuffer<float> b (1, (int) (sr * 1.5));
                    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) (0.2 * std::sin (juce::MathConstants<double>::twoPi * hz * i / sr)));
                    if (auto w = WavFiles::writer (f, sr, 1, 16)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                    return f;
                };
                const auto cover = base.getChildFile ("cover.jpg");
                cover.replaceWithText ("not checked here");
                auto rel = new juce::DynamicObject();
                rel->setProperty ("artist", "Minister Kemamah");
                rel->setProperty ("songwriters", "Minister Kemamah");
                rel->setProperty ("releaseDate", "2027-01-15");
                rel->setProperty ("coverPath", cover.getFullPathName());
                rel->setProperty ("isrc", "");
                song.release = juce::var (rel);
                library.update (song);
                auto f2 = fin;
                f2.hasArrangement = true; f2.hasVocals = true; f2.mastered = true;
                const juce::int64 now = 1797663062787;
                std::vector<Psalmist::Track> tracks { { tone ("master.wav", 440.0), "master", {} }, { tone ("backing.wav", 330.0), "backing", {} },
                                                      { tone ("alto.wav", 550.0), "part", "Alto" } };
                const auto r = Psalmist::exportSong (song, library, tracks, base.getChildFile ("out"), &f2, now);
                juce::var backup, manifest; juce::StringArray names;
                {
                    juce::ZipFile z (r.file);
                    for (int i = 0; i < z.getNumEntries(); ++i) names.add (z.getEntry (i)->filename);
                    auto read = [&z] (const juce::String& n) { std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (z.getIndexOfFileName (n))); return in != nullptr ? juce::JSON::parse (in->readEntireStreamAsString()) : juce::var(); };
                    backup = read ("psalmist-backup.json");
                    manifest = read ("recordings/index.json");
                }
                const auto& ps = backup["songs"][0];
                const auto& st = ps["studio"];
                juce::StringArray done, kinds, ids;
                if (auto* a = st["done"].getArray()) for (auto& d : *a) done.add (d.toString());
                bool idsOk = true, filesOk = true;
                if (auto* a = manifest["memos"].getArray())
                    for (auto& m : *a)
                    {
                        kinds.add (str (m["kind"]) + (m.hasProperty ("part") ? ":" + str (m["part"]) : juce::String()));
                        ids.add (str (m["id"]));
                        idsOk = idsOk && str (m["id"]).length() <= 64 && str (m["id"]).containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")
                                && str (m["songId"]) == "songR1" && str (m["from"]) == "studio" && str (m["type"]) == "audio/wav" && (int) m["seconds"] == 2;
                        filesOk = filesOk && names.contains (str (m["file"]));
                    }
                ids.removeDuplicates (false);
                const bool ok = r.error.isEmpty() && str (backup["part"]) == "studio-send" && str (manifest["part"]) == "studio-send"
                             && str (ps["id"]) == "songR1" && str (ps["songKey"]) == "D" && (int) ps["bpm"] == 86 && str (ps["chordChart"]) == chart
                             && (juce::int64) ps["updatedAt"] == now && ! st.hasProperty ("appliedAt") && str (st["app"]) == "Gospel Production Studio"
                             && str (st["version"]) == JUCE_APPLICATION_VERSION_STRING && (juce::int64) st["exportedAt"] == now
                             && done.joinIntoString (",") == "arrange,record,mix,art" && str (st["credits"]["artist"]) == "Minister Kemamah"
                             && ! st["credits"].hasProperty ("label") && str (st["release"]["key"]) == "D major" && str (st["release"]["tempo"]) == "86 BPM"
                             && str (st["release"]["releaseDate"]) == "2027-01-15" && ! st["release"].hasProperty ("isrc") && ! st["release"].hasProperty ("upc")
                             && kinds.joinIntoString (",") == "master,backing,part:Alto" && ids.size() == 3 && idsOk && filesOk
                             && str (ps["scriptures"][0]) == "2 Corinthians 12:9";
                std::cout << "  sent to Psalmist: key " << str (ps["songKey"]) << ", " << str (ps["bpm"]) << " BPM, the chart, done " << done.joinIntoString (" ")
                          << ", credits and release details (no codes invented), tracks " << kinds.joinIntoString (", ") << ", part studio-send, newer"
                          << (ok ? "  ok" : "  FAILED") << std::endl;

                // Not everything ticked when the song did not do it
                Psalmist::Finished plain = fin;
                plain.hasArrangement = false; plain.hasVocals = false; plain.mastered = true;
                auto noCover = song;
                noCover.release = juce::var();
                const auto st2 = Psalmist::studioDetails (noCover, plain, false, now);
                const bool ok2 = st2["done"].size() == 0 && ! st2["credits"].hasProperty ("artist");
                std::cout << "  nothing is ticked that the song did not do (no mastered MP3 sent, no cover, no vocals)" << (ok2 ? "  ok" : "  FAILED") << std::endl;
            }

            // 8. Track ids: always new, always valid, even for a long Psalmist id
            {
                const juce::String longId ("p" + juce::String::repeatedString ("x", 63));
                const auto a = Psalmist::memoId (longId, "part", "Soprano (above)", 1797663062787), b = Psalmist::memoId (longId, "part", "Soprano (above)", 1797663062788);
                const auto c = Psalmist::memoId ("songR1", "backing", {}, 1797663062787);
                const bool ok = a.length() <= 64 && b.length() <= 64 && a != b && c == "gps-songR1-backing-1797663062787"
                             && a.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
                std::cout << "  track ids: " << c << "; a long song id still gives " << a.length() << " characters, new each time" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 9. Tracks to rehearse with: what each is made from
            {
                const auto e2File = base.getChildFile ("rehearsal.tracktionedit");
                auto e2 = te::createEmptyEdit (engine, e2File);
                e2->editFileRetriever = [e2File] { return e2File; };
                te::EditFileOperations (*e2).save (true, true, false);      // so the voice files are found next to it
                e2->ensureNumberOfAudioTracks (4);
                auto tracks = te::getAudioTracks (*e2);
                tracks[0]->setName ("Keys");
                if (auto p = e2->getPluginCache().createNewPlugin (SynthPlugin::xmlTypeName, {})) tracks[0]->pluginList.insertPlugin (p, 0, nullptr);
                tracks[0]->insertMIDIClip ("Chords", te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (4.0)), nullptr);
                tracks[1]->setName ("Lead Vocal");
                tracks[2]->setName ("Alto");
                tracks[2]->state.setProperty ("gpsHarmonyPart", "alto", nullptr);
                tracks[3]->setName ("Soprano (above)");
                tracks[3]->state.setProperty ("gpsHarmonyPart", "soprano", nullptr);
                const auto voice = base.getChildFile ("master.wav");
                for (int i = 1; i < 4; ++i)
                    tracks[i]->insertWaveClip ("take", voice, { { te::TimePosition(), te::TimePosition::fromSeconds (1.5) }, te::TimeDuration() }, false);
                const auto choices = Psalmist::rehearsalChoices (*e2);
                juce::StringArray list;
                bool backingOk = false, instOk = false, altoOk = false, guideOk = false;
                for (auto& c : choices)
                {
                    list.add (c.kind + (c.part.isNotEmpty() ? ":" + c.part : juce::String()));
                    if (c.kind == "backing")      backingOk = ! c.tracks.contains (tracks[1]) && c.tracks.contains (tracks[0]) && c.tracks.contains (tracks[2]) && c.isMix;
                    if (c.kind == "instrumental") instOk = ! c.tracks.contains (tracks[1]) && ! c.tracks.contains (tracks[2]) && ! c.tracks.contains (tracks[3]) && c.tracks.contains (tracks[0]);
                    if (c.part == "Alto")         altoOk = c.tracks.contains (tracks[2]) && ! c.tracks.contains (tracks[0]) && ! c.tracks.contains (tracks[1]) && ! c.isMix;
                    if (c.kind == "guide")        guideOk = c.tracks.contains (tracks[1]) && ! c.tracks.contains (tracks[0]);
                }
                const bool ok = list.joinIntoString (",") == "backing,instrumental,part:Alto,part:Soprano,guide" && backingOk && instOk && altoOk && guideOk;
                std::cout << "  tracks to rehearse with: " << list.joinIntoString (", ") << " (backing leaves out the lead; instrumental every voice; a part alone; guide the lead alone)"
                          << (ok ? "  ok" : "  FAILED") << std::endl;

                // The backing track rendered: the lead's tone is gone, the alto's is there
                const auto out = base.getChildFile ("rehearsal");
                Exporter::Options o;
                o.what = Exporter::What::custom;
                o.format = Exporter::Format::wav16;
                o.folder = out;
                o.loudForSharing = false;
                tracks[1]->getClips()[0]->removeFromParent();
                tracks[1]->insertWaveClip ("take", base.getChildFile ("backing.wav"), { { te::TimePosition(), te::TimePosition::fromSeconds (1.5) }, te::TimeDuration() }, false);
                tracks[3]->getClips()[0]->removeFromParent();
                tracks[2]->getClips()[0]->removeFromParent();
                tracks[2]->insertWaveClip ("take", base.getChildFile ("alto.wav"), { { te::TimePosition(), te::TimePosition::fromSeconds (1.5) }, te::TimeDuration() }, false);
                for (auto& c : Psalmist::rehearsalChoices (*e2))
                    if (c.kind == "backing" || c.kind == "guide") o.custom.push_back ({ c.label, c.kind, c.tracks, c.isMix, ! c.isMix });
                te::EditFileOperations (*e2).save (true, true, false);
                bool done = false;
                juce::Array<juce::File> files;
                Exporter::Job::Callbacks cb;
                cb.finished = [&] (juce::Result, const juce::Array<juce::File>& f, const juce::StringArray&) { files = f; done = true; };
                Exporter::Job job (*e2, o, cb);
                job.start();
                const auto t0 = juce::Time::getMillisecondCounter();
                while (! done && juce::Time::getMillisecondCounter() - t0 < 60000)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                auto energyAt = [&] (const juce::File& f, double hz)
                {
                    juce::AudioFormatManager fm; fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                    if (rd == nullptr) return -120.0;
                    juce::AudioBuffer<float> b ((int) rd->numChannels, (int) juce::jmin ((juce::int64) (sr * 1.2), rd->lengthInSamples));
                    rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                    double re = 0, im = 0;
                    for (int i = (int) (0.2 * sr); i < b.getNumSamples(); ++i)
                    {
                        const auto ph = juce::MathConstants<double>::twoPi * hz * i / rd->sampleRate;
                        re += b.getSample (0, i) * std::cos (ph); im += b.getSample (0, i) * std::sin (ph);
                    }
                    return juce::Decibels::gainToDecibels (std::sqrt (re * re + im * im) / b.getNumSamples() + 1.0e-9);
                };
                const bool rendered = files.size() == 2;
                const auto leadInBacking = rendered ? energyAt (files[0], 330.0) : 0.0, altoInBacking = rendered ? energyAt (files[0], 550.0) : -120.0;
                const auto leadInGuide = rendered ? energyAt (files[1], 330.0) : -120.0, altoInGuide = rendered ? energyAt (files[1], 550.0) : 0.0;
                const bool ok2 = rendered && altoInBacking - leadInBacking > 30.0 && leadInGuide - altoInGuide > 30.0;
                std::cout << "  rendered: the backing track has the alto (" << juce::roundToInt (altoInBacking) << " dB) and not the lead (" << juce::roundToInt (leadInBacking)
                          << " dB); the guide vocal the lead (" << juce::roundToInt (leadInGuide) << " dB) and not the alto (" << juce::roundToInt (altoInGuide) << " dB)"
                          << (ok2 ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.46: the guitar on its own picks like a worship guitarist (Here I Am to Worship's intro)
        //======================================================================
        void soloGuitarTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "guitar on its own:" << std::endl;
            auto chordOf = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            int ballad = 0;
            for (int i = 0; i < (int) Backing::styles().size(); ++i)
                if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") ballad = i;
            const Theory::Key keyE { 4, false };
            auto names = [] (int n) { static const char* nm[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }; return juce::String (nm[n % 12]) + juce::String (n / 12 - 1); };

            // 1. The user's intro: E, B, F#m (1, 5, 2m), half a bar each, 72 BPM, only the guitar
            {
                std::vector<ChordTrack::Event> events;
                auto add = [&] (Theory::Chord c, double start, double len) { ChordTrack::Event e; e.chord = c; e.start = start; e.length = len; events.push_back (e); };
                const int roots[] = { 0, 7, 2, 0, 7, 5 };
                const char* q[] = { "", "", "m", "", "", "" };
                for (int i = 0; i < 6; ++i) add (chordOf (roots[i], q[i]), i * 2.0, 2.0);
                std::vector<Backing::SectionSpan> spans { { 0, 12, "Intro" } };
                Backing::Settings set; set.style = ballad;
                for (int pl = 0; pl < Backing::numPlayers; ++pl) set.players[pl] = pl == 3;
                set.ending = false;
                const auto parts = Backing::arrange (events, spans, keyE, 4.0, set);
                const Backing::Part* g = nullptr;
                for (auto& pt : parts) if (pt.player == 3) g = &pt;
                bool bassOk = g != nullptr, ringOk = true, rangeOk = true, droneOk = true, eighthsOk = true;
                int count = 0; double meanLen = 0;
                juce::String line;
                const int bassPcs[] = { 4, 11, 6, 4, 11, 9 };
                if (g != nullptr)
                    for (int ci = 0; ci < 6; ++ci)
                    {
                        std::vector<Backing::Note> in;
                        for (auto& n : g->notes) if (n.start >= ci * 2.0 - 0.1 && n.start < ci * 2.0 + 1.9) in.push_back (n);
                        std::sort (in.begin(), in.end(), [] (auto& x, auto& y) { return x.start < y.start; });
                        if (in.size() != 4) eighthsOk = false;
                        if (in.empty() || in.front().pitch > 52 || in.front().pitch % 12 != bassPcs[ci]) bassOk = false;
                        bool hasDrone = false;
                        for (size_t k = 0; k < in.size(); ++k)
                        {
                            ++count; meanLen += in[k].length;
                            if (in[k].start + in[k].length < ci * 2.0 + 1.7) ringOk = false;          // rings to the chord change
                            if (k > 0 && (in[k].pitch < 57 || in[k].pitch > 71)) rangeOk = false;
                            if (k > 0 && (in[k].pitch % 12 == 4 || in[k].pitch % 12 == 11)) hasDrone = true;
                        }
                        droneOk = droneOk && hasDrone;
                        if (ci < 3) { line << " |"; for (auto& n : in) line << " " << names (n.pitch); }
                    }
                if (count > 0) meanLen /= count;
                const bool ok = g != nullptr && bassOk && ringOk && rangeOk && droneOk && eighthsOk;
                std::cout << "  E B F#m, half a bar each, guitar alone:" << line << " (notes ring " << juce::String (meanLen, 2)
                          << " beats on average; a bass note starts each chord, E or B ringing over every chord)" << (ok ? "  ok" : "  FAILED") << std::endl;
                if (! ok) std::cout << "    bass " << (int) bassOk << " ring " << (int) ringOk << " range " << (int) rangeOk << " drone " << (int) droneOk << " eighths " << (int) eighthsOk << std::endl;

                // 2. With the piano, the guitar keeps its high picked line above it (the full band is unchanged)
                set.players[1] = true;
                const auto withPiano = Backing::arrange (events, spans, keyE, 4.0, set);
                bool high = false;
                for (auto& pt : withPiano) if (pt.player == 3) for (auto& n : pt.notes) high = high || n.pitch > 72;
                std::cout << "  with the piano the guitar stays above it as before" << (high ? "  ok" : "  FAILED") << std::endl;

                // 3. Heard: rendered at 72 BPM (the helper plays at 90, so the beats are stretched), the guitar
                //    sounds full: at any moment several strings ring together, and the low bass is there
                if (g != nullptr)
                {
                    const auto out = folder.getChildFile ("guitar_alone_intro.wav");
                    const double stretch = 90.0 / 72.0;
                    render (engine, out, GuitarPlugin::xmlTypeName, [] (te::Plugin&) {},
                            [&] (te::MidiList& seq)
                            {
                                for (auto& n : g->notes)
                                    seq.addNote (n.pitch, te::BeatPosition::fromBeats (n.start * stretch), te::BeatDuration::fromBeats (n.length * stretch), n.velocity, 0, nullptr);
                            }, 12.0 * 60.0 / 72.0 + 2.0);
                    juce::AudioFormatManager fm; fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (out));
                    bool heard = false;
                    double overlap = 0;
                    if (rd != nullptr)
                    {
                        float lo = 0, hi = 0, lo2 = 0, hi2 = 0;
                        rd->readMaxLevels (0, rd->lengthInSamples, lo, hi, lo2, hi2);
                        const float peak = juce::jmax (std::abs (lo), hi, std::abs (lo2), hi2);
                        // how many notes sound at once, on average, over the intro (from the part itself)
                        int samples = 0;
                        for (double t = 0.25; t < 11.75; t += 0.25, ++samples)
                            for (auto& n : g->notes) if (n.start <= t && n.start + n.length > t) overlap += 1.0;
                        overlap /= juce::jmax (1, samples);
                        heard = peak > 0.05f && peak < 1.0f && overlap >= 2.0;
                    }
                    std::cout << "  rendered on its own: " << juce::String (overlap, 1) << " strings ringing together on average" << (heard ? "  ok" : "  FAILED") << std::endl;
                }
            }
        }

        //======================================================================
        //  1.46: Play the Chord Track, the Band's rules, and the sound that connects
        //======================================================================
        void chordPlayerTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "play the chord track and the band's rules:" << std::endl;
            auto chordOf = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            const Theory::Key keyE { 4, false };
            auto keyAt = [keyE] (double) { return keyE; };
            std::vector<ChordTrack::Event> ev;
            {
                const int roots[] = { 0, 7, 2, 0, 7, 5 };
                const char* q[] = { "", "", "m", "", "", "" };
                for (int i = 0; i < 6; ++i) { ChordTrack::Event e; e.chord = chordOf (roots[i], q[i]); e.start = i * 2.0; e.length = 2.0; ev.push_back (e); }
            }
            const int bassPcs[] = { 4, 11, 6, 4, 11, 9 };
            auto inChord = [] (const std::vector<ChordPlayer::Note>& v, double a, double b)
            {
                std::vector<ChordPlayer::Note> o;
                for (auto& n : v) if (n.start >= a - 0.05 && n.start < b - 0.05) o.push_back (n);
                return o;
            };

            // 1. Worship picking on a guitar: a bass note starts each chord, the strings ring to the chord change, the last one fades
            {
                const auto v = ChordPlayer::notesFor (ev, keyAt, ChordPlayer::Pattern::worshipPicking, ChordPlayer::Role::guitar);
                bool ok = ! v.empty();
                for (int ci = 0; ci < 6; ++ci)
                {
                    const auto in = inChord (v, ci * 2.0, ci * 2.0 + 2.0);
                    ok = ok && in.size() == 4 && in.front().pitch <= 52 && in.front().pitch % 12 == bassPcs[ci];
                    for (size_t k = 0; k < in.size(); ++k)
                    {
                        const double end = in[k].start + in[k].length;
                        ok = ok && (ci < 5 ? end >= ci * 2.0 + 1.95 && end <= ci * 2.0 + 2.0 + 1.0e-6 : end >= 13.9);   // to the next chord; the last fades 2 beats
                        if (k > 0) ok = ok && in[k].pitch >= 57 && in[k].pitch <= 71;
                    }
                }
                std::cout << "  worship picking (guitar): bass note on each chord, strings ring to the change, the last chord fades on" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Held chords on keys: no gap between chords; a chord before a gap fades for 2 beats, not cut
            {
                auto gapped = ev;
                gapped.resize (3);
                ChordTrack::Event late; late.chord = chordOf (5, ""); late.start = 12.0; late.length = 4.0; gapped.push_back (late);   // a gap from 6 to 12
                const auto v = ChordPlayer::notesFor (gapped, keyAt, ChordPlayer::Pattern::held, ChordPlayer::Role::keys);
                bool ok = ! v.empty();
                for (auto& n : v)
                {
                    const double end = n.start + n.length;
                    if (n.start < 3.9)                       ok = ok && end >= n.start + 1.95 && end <= n.start + 2.0;       // rings into the next chord
                    else if (n.start < 5.9)                  ok = ok && std::abs (end - 8.0) < 0.01;                          // before the gap: 2 beats on
                    else                                     ok = ok && std::abs (end - 18.0) < 0.01;                         // the last: 2 beats on
                }
                const bool chordsFull = inChord (v, 0.0, 2.0).size() >= 4;
                std::cout << "  held chords (keys): full chords, joined; before a gap and at the end they fade on 2 beats" << (ok && chordsFull ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Bass roots and soft strum
            {
                const auto b = ChordPlayer::notesFor (ev, keyAt, ChordPlayer::Pattern::bassRoots, ChordPlayer::Role::bass);
                bool bassOk = b.size() == 6;
                for (size_t i = 0; i < b.size() && i < 6; ++i) bassOk = bassOk && b[i].pitch % 12 == bassPcs[i] && b[i].pitch >= 28 && b[i].pitch <= 43;
                const auto st = ChordPlayer::notesFor (ev, keyAt, ChordPlayer::Pattern::softStrum, ChordPlayer::Role::guitar);
                const auto first = inChord (st, 0.0, 2.0);
                int downs = 0, ups = 0;
                for (auto& n : first) { if (n.pitch <= 52) ++downs; if (n.start > 1.4 && n.start < 1.6) ++ups; }
                bool upNoBass = true;
                for (auto& n : first) if (n.start > 1.4 && n.start < 1.6 && n.pitch <= 52) upNoBass = false;
                const bool strumOk = downs == 2 && ups >= 3 && upNoBass;
                std::cout << "  bass roots: one held note per chord in the bass range; soft strum: downs on the beat, the up-strum misses the bass string"
                          << (bassOk && strumOk ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. In a song: on your own track, with your sound; your clip untouched; it follows chord changes; undo; stop
            {
                auto editFile = folder.getChildFile ("chord_player.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->tempoSequence.getTempos()[0]->setBpm (72.0);
                for (auto& e : ev) ChordTrack::add (*edit, e.chord, e.start, e.length);
                edit->ensureNumberOfAudioTracks (1);
                auto* gt = te::getAudioTracks (*edit)[0];
                gt->setName ("Electric guitar");
                if (auto pl = edit->getPluginCache().createNewPlugin (GuitarPlugin::xmlTypeName, {})) gt->pluginList.insertPlugin (pl, 0, nullptr);
                auto mine = gt->insertMIDIClip ("my riff", te::TimeRange (te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (24.0)), nullptr);
                mine->getSequence().addNote (64, te::BeatPosition(), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
                const auto soundBefore = StudioEngine::getInstrumentId (*gt);

                edit->getUndoManager().beginNewTransaction();
                const auto report = ChordPlayer::playOnTrack (*gt, keyAt, ChordPlayer::suggestedFor (soundBefore));
                te::MidiClip* clip = nullptr;
                for (auto* c : gt->getClips()) if (c->state.hasProperty (ChordPlayer::patternId)) clip = dynamic_cast<te::MidiClip*> (c);
                const bool placed = clip != nullptr && clip->getName() == "Chords: Worship picking (Here I Am to Worship)" && clip->getSequence().getNumNotes() == 24
                                 && StudioEngine::getInstrumentId (*gt) == soundBefore && mine->getSequence().getNumNotes() == 1 && gt->getClips().size() == 2
                                 && ChordPlayer::patternOn (*gt) == (int) ChordPlayer::Pattern::worshipPicking && report.contains ("own sound");
                std::cout << "  on your guitar track: \"" << (clip != nullptr ? clip->getName() : juce::String ("-")) << "\", your sound and your clip untouched"
                          << (placed ? "  ok" : "  FAILED") << std::endl;

                const int same = ChordPlayer::followChordTrack (*edit, keyAt);
                edit->getUndoManager().beginNewTransaction();
                const auto events = ChordTrack::getEvents (*edit);
                ChordTrack::setChord (*edit, events[2].node, chordOf (9, "m"));        // F#m -> C#m
                const int remade = ChordPlayer::followChordTrack (*edit, keyAt);
                te::MidiClip* after = nullptr;
                for (auto* c : gt->getClips()) if (c->state.hasProperty (ChordPlayer::patternId)) after = dynamic_cast<te::MidiClip*> (c);
                bool follows = same == 0 && remade == 1 && after != nullptr && ChordPlayer::followChordTrack (*edit, keyAt) == 0;
                if (after != nullptr)
                {
                    bool csharp = false;
                    for (auto* n : after->getSequence().getNotes())
                    {
                        const double b = n->getStartBeat().inBeats() + after->getStartBeat().inBeats();
                        if (b > 3.95 && b < 4.05 && n->getNoteNumber() % 12 == 1) csharp = true;
                    }
                    follows = follows && csharp;
                }
                std::cout << "  change a chord on the Chord Track: the track follows (C#m in the bass)" << (follows ? "  ok" : "  FAILED") << std::endl;

                edit->getUndoManager().undo();     // the chord change and its new notes
                edit->getUndoManager().undo();     // Play the Chord Track
                bool undone = true;
                for (auto* c : gt->getClips()) undone = undone && ! c->state.hasProperty (ChordPlayer::patternId);
                undone = undone && gt->getClips().size() == 1;
                edit->getUndoManager().redo();
                const bool stopped = ChordPlayer::stopOnTrack (*gt) && ChordPlayer::patternOn (*gt) < 0 && gt->getClips().size() == 1;
                std::cout << "  undo takes it away (your clip stays); Stop removes it" << (undone && stopped ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. The Band: a new song starts with nothing ticked and the extras off
            {
                auto editFile = folder.getChildFile ("band_rules.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                const auto s = Backing::savedSettings (*edit);
                bool none = true;
                for (auto p : s.players) none = none && ! p;
                const bool ok = none && ! s.followSections && ! s.fills && ! s.ending && ! s.answer && ! s.drumVariation && ! s.growth;
                std::cout << "  a new song: no player ticked, lighter sections, fills, ending, answers, drum variety and growth off" << (ok ? "  ok" : "  FAILED") << std::endl;

                // 6. Your electric guitar keeps its sound; your own notes are never written over
                for (auto& e : ev) ChordTrack::add (*edit, e.chord, e.start, e.length);
                edit->ensureNumberOfAudioTracks (1);
                auto* gt = te::getAudioTracks (*edit)[0];
                gt->setName ("Guitar");
                if (auto pl = edit->getPluginCache().createNewPlugin (GuitarPlugin::xmlTypeName, {})) gt->pluginList.insertPlugin (pl, 0, nullptr);
                auto set = Backing::Settings::firstChoice();
                set.players[Backing::guitar] = true;
                set.style = 0;
                for (int i = 0; i < (int) Backing::styles().size(); ++i) if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") set.style = i;
                set.sound[Backing::guitar] = "guitarNylon";
                juce::StringArray soundCalls;
                Backing::SoundSetter setter = [&] (te::AudioTrack& t, const juce::String& id) { soundCalls.add (t.getName() + "=" + id); };
                const auto r1 = Backing::apply (*edit, keyE, 4.0, set, {}, setter);
                int bandClips = 0, tracks = te::getAudioTracks (*edit).size();
                for (auto* c : gt->getClips()) if (Backing::isBandClip (*c)) ++bandClips;
                const bool soundOk = soundCalls.isEmpty() && StudioEngine::getInstrumentId (*gt) == "guitar" && bandClips == 1 && tracks == 1 && r1.contains ("Kept your sound");
                std::cout << "  your empty Guitar track: the band plays on it and keeps your electric guitar (not the style's nylon)" << (soundOk ? "  ok" : "  FAILED") << std::endl;
                if (! soundOk) std::cout << "    " << soundCalls.joinIntoString (",") << " id " << StudioEngine::getInstrumentId (*gt) << " clips " << bandClips << " tracks " << tracks << "\n    " << r1 << std::endl;

                // Now a few notes of your own on that track: the band moves to a track of its own, same sound
                for (auto* c : gt->getClips()) if (Backing::isBandClip (*c)) c->removeFromParent();
                auto mine = gt->insertMIDIClip ("my line", te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (3.0)), nullptr);
                for (int i = 0; i < 3; ++i) mine->getSequence().addNote (64 + i, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
                Backing::apply (*edit, keyE, 4.0, set, {}, setter);
                Backing::apply (*edit, keyE, 4.0, set, {}, setter);       // again: the same band track is used, no third track
                const auto all = te::getAudioTracks (*edit);
                te::AudioTrack* own = all.size() == 2 ? all[1] : nullptr;
                int ownBand = 0, onMine = 0;
                if (own != nullptr) for (auto* c : own->getClips()) if (Backing::isBandClip (*c)) ++ownBand;
                for (auto* c : gt->getClips()) if (Backing::isBandClip (*c)) ++onMine;
                const bool ownOk = own != nullptr && own->getName() == "Guitar (band)" && ownBand == 1 && onMine == 0 && mine->getSequence().getNumNotes() == 3
                                && StudioEngine::getInstrumentId (*own) == "guitar";
                std::cout << "  your notes on the track: the band plays on \"" << (own != nullptr ? own->getName() : juce::String ("-")) << "\" with your sound; your 3 notes untouched"
                          << (ownOk ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. The sound connects in the band: in Worship ballad the piano rings until its next chord; the last chord fades;
            //    in Praise the guitar's short chicks stay short
            {
                std::vector<ChordTrack::Event> four;
                const int roots[] = { 0, 7, 9, 5 };
                for (int i = 0; i < 4; ++i) { ChordTrack::Event e; e.chord = chordOf (roots[i], roots[i] == 9 ? "m" : ""); e.start = i * 4.0; e.length = 4.0; four.push_back (e); }
                Backing::Settings set;
                set.justMyChords();
                set.humanise = 0.0f;
                for (int i = 0; i < (int) Backing::styles().size(); ++i) if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") set.style = i;
                const auto parts = Backing::arrange (four, {}, keyE, 4.0, set);
                bool joined = true, fades = false;
                for (auto& pt : parts)
                {
                    if (pt.player != Backing::keys) continue;
                    std::vector<double> on;
                    for (auto& n : pt.notes) on.push_back (n.start);
                    std::sort (on.begin(), on.end());
                    for (auto& n : pt.notes)
                    {
                        const auto it = std::upper_bound (on.begin(), on.end(), n.start + 0.03);
                        if (it != on.end() && n.length >= 0.15 && n.start + n.length < *it - 0.05) joined = false;
                        if (n.start + n.length > 16.0 + 1.5) fades = true;
                    }
                }
                Backing::Settings praise = set;
                praise.style = 0;
                int shortChicks = 0;
                for (auto& pt : Backing::arrange (four, {}, keyE, 4.0, praise))
                    if (pt.player == Backing::guitar) for (auto& n : pt.notes) if (n.length < 0.15) ++shortChicks;
                std::cout << "  the band's sound connects: worship piano joined chord to chord, the last chord fades on; praise guitar chicks still short ("
                          << shortChicks << ")" << (joined && fades && shortChicks > 4 ? "  ok" : "  FAILED") << std::endl;
                if (! (joined && fades && shortChicks > 4))
                    for (auto& pt : parts)
                        if (pt.player == Backing::keys)
                        {
                            std::cout << "    joined " << (int) joined << " fades " << (int) fades << ":";
                            for (auto& n : pt.notes) std::cout << " " << n.pitch << "@" << juce::String (n.start, 2) << "/" << juce::String (n.length, 2);
                            std::cout << std::endl;
                        }
            }
        }

        //======================================================================
        //  1.48: what is missing in a song is found and said plainly; files you moved are found again
        //======================================================================
        void songHealthTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "missing sounds:" << std::endl;
            const auto dir = folder.getChildFile ("health");
            dir.deleteRecursively();
            dir.getChildFile ("moved/sounds").createDirectory();
            auto writeWav = [] (const juce::File& f, int length)
            {
                juce::AudioBuffer<float> b (1, length);
                for (int i = 0; i < length; ++i) b.setSample (0, i, 0.4f * (float) std::sin (i * 0.0627));
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (b, 0, length); }
            };
            // The "moved" folder holds the sound and the recording, under their old names
            writeWav (dir.getChildFile ("moved/sounds/c4.wav"), 22050);
            dir.getChildFile ("moved/sounds/Brass Marcato.sfz").replaceWithText ("<region> sample=c4.wav pitch_keycenter=60\n");
            writeWav (dir.getChildFile ("moved/take1.wav"), 44100);
            writeWav (dir.getChildFile ("take1.wav"), 44100);

            auto editFile = dir.getChildFile ("health.tracktionedit");
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->ensureNumberOfAudioTracks (3);
            auto tracks = te::getAudioTracks (*edit);
            tracks[0]->setName ("Brass Section");
            if (auto pl = edit->getPluginCache().createNewPlugin (SamplerPlugin::xmlTypeName, {}))
            {
                if (auto* sm = dynamic_cast<SamplerPlugin*> (pl.get()))
                {
                    sm->sfzPath = dir.getChildFile ("gone/Brass Marcato.sfz").getFullPathName();
                    sm->instrumentId = "sfz";
                }
                tracks[0]->pluginList.insertPlugin (pl, 0, nullptr);
            }
            tracks[1]->setName ("Lead Vocal");
            auto take = tracks[1]->insertWaveClip ("Lead take", dir.getChildFile ("take1.wav"),
                                                   te::ClipPosition { te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (1.0)) }, false);
            if (take != nullptr) take->getSourceFileReference().setToFile (dir.getChildFile ("take1.wav"), te::SourceFileReference::PathStyle::alwaysAbsolute, false);
            tracks[2]->setName ("Piano");
            if (auto pl = edit->getPluginCache().createNewPlugin (StudioKeysPlugin::xmlTypeName, {})) tracks[2]->pluginList.insertPlugin (pl, 0, nullptr);
            dir.getChildFile ("take1.wav").deleteFile();             // the recording was moved away

            for (int i = 0; i < 300 && SongHealth::stillLoading (*edit); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            auto problems = SongHealth::find (*edit);
            int sfz = 0, rec = 0;
            for (auto& pr : problems)
            {
                if (pr.kind == SongHealth::Problem::Kind::sfzMissing && pr.trackName == "Brass Section" && pr.what == "Brass Marcato.sfz") ++sfz;
                if (pr.kind == SongHealth::Problem::Kind::recordingMissing && pr.trackName == "Lead Vocal") ++rec;
            }
            const auto text = SongHealth::describe (problems);
            const bool foundOk = problems.size() == 2 && sfz == 1 && rec == 1 && text.contains ("Brass Section: the sound file \"Brass Marcato.sfz\" is not on this computer")
                              && text.contains ("Lead Vocal: the recording");
            std::cout << "  found: a missing sound file and a moved recording, said by track name (the piano is fine)" << (foundOk ? "  ok" : "  FAILED") << std::endl;
            if (! foundOk) std::cout << "    " << problems.size() << " problems:\n" << text << std::endl;
            if (! foundOk && take != nullptr) std::cout << "    take file " << take->getSourceFileReference().getFile().getFullPathName() << " exists " << (int) take->getSourceFileReference().getFile().existsAsFile()
                                                       << " original " << take->getOriginalFile().getFullPathName() << " clips on vocal " << tracks[1]->getClips().size() << std::endl;
            if (! foundOk && take == nullptr) std::cout << "    no take clip" << std::endl;

            // Find the files in the folder they were moved to
            const int recFound = SongHealth::relinkRecordings (*edit, dir.getChildFile ("moved"));
            bool sfzFound = false;
            for (auto& pr : problems)
                if (pr.kind == SongHealth::Problem::Kind::sfzMissing)
                {
                    const auto hits = dir.getChildFile ("moved").findChildFiles (juce::File::findFiles, true, pr.file.getFileName());
                    sfzFound = ! hits.isEmpty() && SongHealth::relinkSfz (pr, hits.getFirst());
                }
            for (int i = 0; i < 300 && SongHealth::stillLoading (*edit); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            const auto left = SongHealth::find (*edit);
            const bool relinked = recFound == 1 && sfzFound && left.empty() && take != nullptr && take->getSourceFileReference().getFile().existsAsFile();
            std::cout << "  \"Find the files\": the recording and the sound are found in the folder they were moved to; nothing missing after" << (relinked ? "  ok" : "  FAILED") << std::endl;
            if (! relinked) std::cout << "    rec " << recFound << " sfz " << (int) sfzFound << " left " << left.size() << "\n" << SongHealth::describe (left) << std::endl;
        }

        void scrollTests()
        {
            std::cout << "smooth scrolling (1.26):" << std::endl;
            auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };

            // A touchpad: 25 tiny movements adding up to about one notch give one step, not 25
            SmoothScroll::Stepper st;
            int steps = 0;
            for (int i = 0; i < 25; ++i) steps += st.take (-0.02f);
            ok (steps == -1, "touchpad: 25 small movements (one notch in total) = " + juce::String (steps) + " step (was 25)");

            // A mouse wheel: one notch is one step, three notches three steps
            SmoothScroll::Stepper wheel;
            int w1 = wheel.take (0.47f), w3 = w1 + wheel.take (0.47f) + wheel.take (0.47f);
            ok (w1 == 1 && w3 == 3, "mouse wheel: 1 notch = " + juce::String (w1) + " step, 3 notches = " + juce::String (w3));

            // One huge message (a fast flick) cannot jump more than two notches
            ok (std::abs (SmoothScroll::clampDelta (25.0f)) <= 0.95f, "a fast flick is held to two notches (" + juce::String (SmoothScroll::clampDelta (25.0f), 2) + ")");

            // Zoom grows with the movement: a tiny touch barely zooms, a notch zooms 15 %
            const auto small = SmoothScroll::zoomFactor (0.02f, 1.15), notch = SmoothScroll::zoomFactor (0.47f, 1.15);
            ok (small < 1.01 && std::abs (notch - 1.15) < 0.001, "zoom: tiny touch x" + juce::String (small, 4) + ", one notch x" + juce::String (notch, 3));

            // Scroll bar: a click beside the thumb moves half a page once; dragging the thumb still works
            SmoothScroll::GentleScrollBar bar (false);
            bar.setSize (600, 16);
            bar.setRangeLimits (0.0, 400.0);
            bar.setCurrentRange (0.0, 40.0);
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            auto press = [&] (float x)
            {
                const auto now = juce::Time::getCurrentTime();
                return juce::MouseEvent (src, { x, 8.0f }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                         &bar, &bar, now, { x, 8.0f }, now, 1, false);
            };
            const auto thumb = bar.thumbRange();
            bar.mouseDown (press (500.0f));
            bar.mouseUp (press (500.0f));
            const auto afterClick = bar.getCurrentRangeStart();
            ok (std::abs (afterClick - 20.0) < 0.01, "click far along the bar: moved half a page (" + juce::String (afterClick, 1) + " of 400), not to the end");

            const auto t2 = bar.thumbRange();
            const auto grabX = (float) t2.getStart() + 4.0f;
            bar.mouseDown (press (grabX));
            const auto now = juce::Time::getCurrentTime();
            juce::MouseEvent drag (src, { grabX + 50.0f, 8.0f }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                   &bar, &bar, now, { grabX, 8.0f }, now, 1, true);
            bar.mouseDrag (drag);
            bar.mouseUp (drag);
            ok (thumb.getLength() > 20 && bar.getCurrentRangeStart() > afterClick + 5.0, "dragging the thumb still moves the view (" + juce::String (bar.getCurrentRangeStart(), 1) + ")");
        }

        void melodyTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "melody: sing to notes and the melody player (1.25):" << std::endl;
            const double sr = 44100.0;
            // A singer: a voice-like tone with vibrato. C4 D4 E4 E4 (the same note twice, a breath between) G4, then
            // a note sung between D#4 and E4 (63.4) that should become E4 in C major. Each note 0.5 s at 120 BPM = 1 beat.
            struct Sung { double start, len; float midi; };
            const std::vector<Sung> sung { { 0.5, 0.45, 60.0f }, { 1.0, 0.45, 62.0f }, { 1.5, 0.40, 64.0f }, { 2.0, 0.45, 64.0f }, { 2.5, 0.9, 67.0f }, { 3.5, 0.45, 63.4f } };
            const auto wav = folder.getChildFile ("sung_melody.wav");
            {
                juce::AudioBuffer<float> b (1, (int) (4.5 * sr));
                b.clear();
                for (auto& n : sung)
                {
                    const int s0 = (int) (n.start * sr), len = (int) (n.len * sr);
                    double ph = 0.0;
                    for (int i = 0; i < len; ++i)
                    {
                        const double t = i / sr;
                        const double f = 440.0 * std::pow (2.0, (n.midi - 69.0 + 0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t)) / 12.0);
                        ph += f / sr;
                        const double env = juce::jmin (1.0, t / 0.03) * juce::jmin (1.0, (n.len - t) / 0.05);
                        const double x = 0.5 * std::sin (2 * juce::MathConstants<double>::pi * ph) + 0.25 * std::sin (4 * juce::MathConstants<double>::pi * ph) + 0.12 * std::sin (6 * juce::MathConstants<double>::pi * ph);
                        b.addSample (0, s0 + i, (float) (0.4 * env * x));
                    }
                }
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (wav, sr, 1, 24).release());
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            const auto melody = Harmony::findMelody (wav);
            double frameSec = 0.01;
            const auto energy = MelodyTools::energyOf (wav, frameSec);
            auto toBeat = [] (double sec) { return sec * 2.0; };              // 120 BPM
            auto cMajor = [] (double) { return Theory::Key { 0, false }; };
            MelodyTools::SingOptions o;
            o.keepToKey = true; o.lineUp = 0; o.octave = 1;
            auto notes = MelodyTools::notesFromSinging (melody, energy, frameSec, toBeat, cMajor, o, MelodyTools::Range { 40, 90 });
            juce::String got;
            for (auto& n : notes) got << n.pitch << "@" << juce::String (n.start, 2) << " ";
            bool exact = notes.size() == 6;
            const int wantP[] = { 60, 62, 64, 64, 67, 64 };
            for (size_t i = 0; exact && i < 6; ++i)
                exact = notes[i].pitch == wantP[i] && std::abs (notes[i].start - sung[i].start * 2.0) < 0.15;
            std::cout << "  sung C D E E G (and a note between D# and E): " << got.trim() << (exact ? "  ok" : "  FAILED") << std::endl;

            // Lined up to eighths, and moved up an octave for a flute
            o.lineUp = 2; o.octave = 0;
            auto flute = MelodyTools::notesFromSinging (melody, energy, frameSec, toBeat, cMajor, o, MelodyTools::rangeFor ("Flute (solo)"));
            bool lined = ! flute.empty() && flute.front().pitch == 72;
            for (auto& n : flute) lined = lined && std::abs (n.start * 2.0 - std::round (n.start * 2.0)) < 1.0e-6 && n.pitch >= 60 && n.pitch <= 96;
            std::cout << "  for a flute: an octave up (first note " << (flute.empty() ? 0 : flute.front().pitch) << "), every note on an eighth" << (lined ? "  ok" : "  FAILED") << std::endl;

            // The whole step in a song: a recording on a track becomes a melody track
            {
                auto editFile = folder.getChildFile ("melody_song.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                edit->tempoSequence.getTempos()[0]->setBpm (120.0);
                edit->ensureNumberOfAudioTracks (1);
                auto* voice = te::getAudioTracks (*edit)[0];
                voice->setName ("Lead vocal");
                auto clip = voice->insertWaveClip ("Voice", wav, { { te::TimePosition::fromSeconds (2.0), te::TimeDuration::fromSeconds (4.5) }, te::TimeDuration() }, false);
                clip->state.setProperty ("source", wav.getFullPathName(), nullptr);       // a full path, as for a song's own recordings
                te::AudioTrack* made = nullptr;
                const auto report = MelodyTools::singToNotes (*clip, cMajor, MelodyTools::SingOptions(), "rhodes",
                    [&] (const juce::String& name, juce::Colour, const juce::String& inst, te::Track* after) -> te::AudioTrack*
                    {
                        edit->insertNewAudioTrack (te::TrackInsertPoint (*after, false), nullptr, true);
                        made = te::getAudioTracks (*edit)[1];
                        made->setName (name);
                        juce::ignoreUnused (inst);
                        return made;
                    });
                int count = 0;
                double firstBeat = -1.0;
                if (made != nullptr)
                    for (auto* c : made->getClips())
                        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                            for (auto* n : mc->getSequence().getNotes())
                            {
                                ++count;
                                const auto b = mc->getStartBeat().inBeats() + n->getStartBeat().inBeats();
                                if (firstBeat < 0.0 || b < firstBeat) firstBeat = b;
                            }
                const bool ok = made != nullptr && made->getName().startsWith ("Melody (") && count == 6 && std::abs (firstBeat - 5.0) < 0.3;
                if (! ok) std::cout << "    " << report << " | file " << clip->getOriginalFile().getFullPathName() << " | " << clip->state.getProperty ("source").toString() << std::endl;
                std::cout << "  a recording at 2 s becomes \"" << (made != nullptr ? made->getName() : juce::String ("-")) << "\": " << count << " notes, the first at beat "
                          << juce::String (firstBeat, 2) << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // ---- The melody player ----
            std::vector<ChordTrack::Event> events;
            auto ch = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            const std::pair<int, const char*> prog[] = { { 0, "" }, { 7, "" }, { 9, "m" }, { 5, "" } };
            for (int i = 0; i < 10; ++i) { ChordTrack::Event e; e.chord = ch (prog[i % 4].first, prog[i % 4].second); e.start = i * 4.0; e.length = 4.0; events.push_back (e); }
            const std::vector<Backing::SectionSpan> secs { { 0, 8, "Intro" }, { 8, 24, "Verse 1" }, { 24, 40, "Chorus" } };
            // The singer sings 3 beats of every 4 in the verse and chorus
            std::vector<std::pair<double, double>> singing;
            std::vector<Backing::Note> mel;
            for (double b = 8; b < 40; b += 4) { singing.push_back ({ b, b + 3.0 }); if (b >= 24) for (int k = 0; k < 3; ++k) mel.push_back ({ 64 + k, b + k, 1.0, 90 }); }
            MelodyTools::LeadOptions lo;
            lo.range = MelodyTools::rangeFor ("Tenor Sax");
            int answers = 0; bool fromMel = false;
            auto key = [] (double) { return Theory::Key { 0, false }; };
            const auto part = MelodyTools::leadPart (events, secs, mel, singing, key, 4.0, lo, &answers, &fromMel);
            int intro = 0, clash = 0, outside = 0;
            for (auto& n : part)
            {
                if (n.start < 8.0) ++intro;
                for (auto& [s, e] : singing) if (n.start < e - 0.01 && n.start + n.length > s + 0.01 && n.start >= 8.0) ++clash;
                if (n.pitch < lo.range.low || n.pitch > lo.range.high) ++outside;
            }
            // The intro plays the end of the chorus melody: the chorus's last 8 beats moved to beats 0-8
            bool tag = fromMel && intro == 6;
            for (auto& n : part) if (n.start < 8.0) tag = tag && std::abs (std::fmod (n.start, 4.0) - std::round (std::fmod (n.start, 4.0))) < 1.0e-6;
            const bool ok = tag && answers >= 3 && clash == 0 && outside == 0;
            std::cout << "  melody player (tenor sax, ballad): the chorus's end in the intro (" << intro << " notes), " << answers
                      << " answers, none over the singing, all in the sax's range" << (ok ? "  ok" : "  FAILED") << std::endl;

            // No melody written yet: its own line in the intro, on the chords' notes
            const auto own = MelodyTools::leadPart (events, secs, {}, singing, key, 4.0, lo, &answers, &fromMel);
            int ownIntro = 0, inChord = 0;
            for (auto& n : own)
                if (n.start < 8.0)
                {
                    ++ownIntro;
                    const auto* ev = &events[(size_t) (n.start / 4.0)];
                    for (int pc : Theory::chordPitchClasses (ev->chord, Theory::Key { 0, false })) if (pc % 12 == n.pitch % 12) { ++inChord; break; }
                }
            std::cout << "  with no melody yet: its own intro line (" << ownIntro << " notes, " << inChord << " on the chord's notes)"
                      << (! fromMel && ownIntro >= 2 && inChord >= 2 ? "  ok" : "  FAILED") << std::endl;

            // In the band: a Lead track, the piano leaves the answers to it, "Remove the band" removes it too
            {
                auto editFile = folder.getChildFile ("lead_band.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                for (int i = 0; i < 18; ++i) ChordTrack::add (*edit, ch (prog[i % 4].first, prog[i % 4].second), i * 4.0, 4.0);
                auto* arr = edit->getArrangerTrack();
                auto& ts = edit->tempoSequence;
                const std::vector<Backing::SectionSpan> songSecs { { 0, 8, "Intro" }, { 8, 40, "Verse 1" }, { 40, 72, "Chorus" } };
                for (auto& s : songSecs)
                    arr->insertNewClip (te::TrackItem::Type::arranger, s.name, te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (s.start)), ts.toTime (te::BeatPosition::fromBeats (s.end))), nullptr);
                Backing::Settings set;
                for (int i = 0; i < (int) Backing::styles().size(); ++i)
                    if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") set.style = i;
                set.lead = true;
                set.leadSound = "rhodes";
                const auto report = Backing::apply (*edit, Theory::Key { 0, false }, 4.0, set);
                te::AudioTrack* lead = nullptr;
                int leadNotes = 0;
                for (auto* t : te::getAudioTracks (*edit))
                    if (t->state.getProperty ("gpsBandLead", false))
                    {
                        lead = t;
                        for (auto* c : t->getClips()) if (auto* mc = dynamic_cast<te::MidiClip*> (c)) leadNotes += mc->getSequence().getNumNotes();
                    }
                const auto saved = Backing::Settings::fromString (Backing::Settings (set).toString());
                const int removed = Backing::remove (*edit);
                int left = 0;
                if (lead != nullptr) left = lead->getClips().size();
                const bool ok2 = lead != nullptr && lead->getName() == "Lead (Electric Piano (Rhodes))" && leadNotes > 4 && report.contains ("Melody player")
                                 && saved.lead && saved.leadSound == "rhodes" && removed >= 6 && left == 0;
                if (! ok2) std::cout << "    " << report << std::endl;
                std::cout << "  in the band: \"" << (lead != nullptr ? lead->getName() : juce::String ("-")) << "\", " << leadNotes << " notes; saved with the song; removed with the band"
                          << (ok2 ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.24: the Worship Pad, and long notes from looped FLAC recordings (the saxophones)
        //======================================================================
        void padTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "worship pad and saxophones (1.24):" << std::endl;
            const double beat = 60.0 / 90.0;
            auto beats = [&] (double seconds) { return te::BeatPosition::fromBeats (seconds / beat); };
            auto len = [&] (double seconds) { return te::BeatDuration::fromBeats (seconds / beat); };
            double sr = 44100.0;
            auto rms = [] (const juce::AudioBuffer<float>& b, int ch, double sr2, double t0, double t1)
            {
                double s = 0.0; int n = 0;
                for (int i = (int) (t0 * sr2); i < (int) (t1 * sr2) && i < b.getNumSamples(); ++i) { const auto x = b.getSample (ch, i); s += x * x; ++n; }
                return n > 0 ? juce::Decibels::gainToDecibels ((float) std::sqrt (s / n), -120.0f) : -120.0f;
            };
            auto chord = [&] (const char* name, int presetIndex)
            {
                const auto f = folder.getChildFile (name);
                render (engine, f, PadPlugin::xmlTypeName, [presetIndex] (te::Plugin& p)
                {
                    auto& pad = dynamic_cast<PadPlugin&> (p);
                    pad.applyPreset (PadPlugin::presets()[(size_t) presetIndex]);
                }, [&] (te::MidiList& m)
                {
                    for (int n : { 48, 55, 60, 64, 67 }) m.addNote (n, beats (0.0), len (4.0), 90, 0, nullptr);
                }, 9.0);
                return readWav (f, sr);
            };
            const auto warm = chord ("pad_warm.wav", 0);
            // 1. It swells in (attack 1.2 s), holds, and fades out slowly after the chord ends (release 3 s)
            const auto early = rms (warm, 0, sr, 0.0, 0.12), held = rms (warm, 0, sr, 2.0, 3.5), after = rms (warm, 0, sr, 4.8, 5.3), gone = rms (warm, 0, sr, 8.6, 9.0);
            const bool shape = held - early > 12.0 && after > held - 24.0 && after < held - 3.0 && gone < held - 30.0;
            std::cout << "  swells in (" << juce::String (early - held, 1) << " dB at the start), holds, fades out slowly ("
                      << juce::String (after - held, 1) << " dB one second after)" << (shape ? "  ok" : "  FAILED") << std::endl;
            // 2. Wide: left and right differ (detuned layers, chorus, space)
            double lr = 0.0, ll = 0.0, rr = 0.0;
            for (int i = (int) (2.0 * sr); i < (int) (3.5 * sr); ++i) { const double l = warm.getSample (0, i), r = warm.getSample (1, i); lr += l * r; ll += l * l; rr += r * r; }
            const auto corr = lr / std::sqrt (ll * rr + 1.0e-12);
            // 3. Safe level, nothing broken
            const auto peak = warm.getMagnitude (0, warm.getNumSamples());
            bool finite = true;
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < warm.getNumSamples(); i += 7) finite = finite && std::isfinite (warm.getSample (ch, i));
            const bool wideOk = corr < 0.9 && corr > 0.0 && finite && peak > 0.05f && peak < 0.95f;
            std::cout << "  wide stereo (left/right match " << juce::String (corr, 2) << "), peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB" << (wideOk ? "  ok" : "  FAILED") << std::endl;
            // 4. Dark against bright: the high part of the sound
            const auto dark = chord ("pad_dark.wav", 4), bright = chord ("pad_bright.wav", 5);
            auto highShare = [&] (const juce::AudioBuffer<float>& b) { return toneDb (b, sr, 3000.0, 1.5, 3.5) - toneDb (b, sr, 261.6, 1.5, 3.5); };
            const auto dh = highShare (dark), bh = highShare (bright);
            std::cout << "  Dark Prayer Pad against Bright Praise Pad: highs " << juce::String (dh - bh, 1) << " dB" << (dh < bh - 10.0 ? "  ok" : "  FAILED") << std::endl;

            // 5. Saxophones: a note held for 8 seconds keeps sounding (the loop inside the FLAC recording)
            const juce::File sax ("/home/claude/eval/MTG.SoloSax/MTG Solo Saxophones/MTG Tenor Sax.sfz");
            if (! sax.existsAsFile())
            {
                std::cout << "  long saxophone note: (saxophones not on this computer, skipped)  ok" << std::endl;
                return;
            }
            const auto f = folder.getChildFile ("sax_long.wav");
            render (engine, f, SamplerPlugin::xmlTypeName, [sax] (te::Plugin& p)
            {
                auto& s = dynamic_cast<SamplerPlugin&> (p);
                s.sfzPath = sax.getFullPathName();
                s.instrumentId = "sfz";
            }, [&] (te::MidiList& m) { m.addNote (60, beats (0.0), len (8.0), 100, 0, nullptr); }, 8.5);
            const auto b = readWav (f, sr);
            const auto s1 = rms (b, 0, sr, 1.0, 2.0), s7 = rms (b, 0, sr, 6.5, 7.5);
            const bool sustains = s1 > -50.0 && s7 > s1 - 12.0;
            std::cout << "  tenor sax held 8 s: " << juce::String (s1, 1) << " dB at 1 s, " << juce::String (s7, 1) << " dB at 7 s (still sounding)" << (sustains ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.23: the organ (real tonewheel tuning, leakage, cabinet) and the band's organ setting
        //======================================================================
        void organTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "organ (1.23):" << std::endl;
            const double beat = 60.0 / 90.0;
            auto beats = [&] (double seconds) { return te::BeatPosition::fromBeats (seconds / beat); };
            auto len = [&] (double seconds) { return te::BeatDuration::fromBeats (seconds / beat); };
            double sr = 44100.0;
            auto one = [&] (const char* name, int note, int bar, bool leslieOn)
            {
                const auto f = folder.getChildFile (name);
                render (engine, f, OrganPlugin::xmlTypeName, [bar, leslieOn] (te::Plugin& p)
                {
                    auto& o = dynamic_cast<OrganPlugin&> (p);
                    for (int d = 0; d < 9; ++d) o.drawbars[(size_t) d] = d == bar ? 8 : 0;
                    o.leslie = leslieOn ? 1 : 0; o.vibrato = 0; o.click = 0.0f; o.percOn = false; o.drive = 0.0f;
                }, [&] (te::MidiList& m) { m.addNote (note, beats (0.0), len (4.0), 100, 0, nullptr); }, 4.3);
                return readWav (f, sr);
            };
            // 1. Tuning: count the waves of a held note over three seconds
            auto pitch = [&] (const juce::AudioBuffer<float>& b)
            {
                const int from = (int) (0.5 * sr), to = (int) (3.5 * sr);
                double first = -1.0, last = -1.0;
                int n = 0;
                for (int i = from + 1; i < to; ++i)
                {
                    const auto a = b.getSample (0, i - 1), c = b.getSample (0, i);
                    if (a < 0.0f && c >= 0.0f)
                    {
                        const auto t = (i - 1) + a / (a - c);
                        if (first < 0.0) first = t;
                        last = t;
                        ++n;
                    }
                }
                return n > 1 ? (n - 1) / ((last - first) / sr) : 0.0;
            };
            const auto a4 = pitch (one ("organ_a4.wav", 69, 2, false));
            const auto c4 = pitch (one ("organ_c4.wav", 60, 2, false));
            const auto c4Hammond = 20.0 * 85.0 / 104.0 * 2.0 * 8.0;     // 261.54 Hz (equal tuning: 261.63)
            const bool tuned = std::abs (a4 - 440.0) < 0.05 && std::abs (c4 - c4Hammond) < 0.03 && std::abs (c4 - 261.626) > 0.06;
            std::cout << "  tonewheel tuning (gears): A4 " << juce::String (a4, 2) << " Hz, C4 " << juce::String (c4, 2) << " Hz (a real Hammond: "
                      << juce::String (c4Hammond, 2) << "; equal tuning 261.63)" << (tuned ? "  ok" : "  FAILED") << std::endl;

            // 2. Leakage: the compartment partner (four octaves up) sounds faintly under a single 8' tone
            const auto c4buf = readWav (folder.getChildFile ("organ_c4.wav"), sr);
            const auto main = toneDb (c4buf, sr, c4Hammond, 0.5, 3.5);
            const auto leak = toneDb (c4buf, sr, c4Hammond * 16.0, 0.5, 3.5);
            const auto quiet = toneDb (c4buf, sr, c4Hammond * 16.0 * 1.06, 0.5, 3.5);
            const bool leaks = main - leak > 30.0 && main - leak < 60.0 && leak > quiet + 6.0;
            std::cout << "  tonewheel leakage: partner wheel " << juce::String (leak - main, 1) << " dB under the note" << (leaks ? "  ok" : "  FAILED") << std::endl;

            // 3. The cabinet in a room: clean, sensible level, sound continues briefly after the key (reflections)
            const auto les = one ("organ_leslie.wav", 60, 2, true);
            const auto peak = les.getMagnitude (0, les.getNumSamples());
            bool finite = true;
            for (int ch = 0; ch < les.getNumChannels(); ++ch)
                for (int i = 0; i < les.getNumSamples(); i += 5) finite = finite && std::isfinite (les.getSample (ch, i));
            float tail = 0.0f;
            const int rel = (int) (4.0 * sr);
            for (int i = rel + (int) (0.012 * sr); i < rel + (int) (0.02 * sr) && i < les.getNumSamples(); ++i) tail = juce::jmax (tail, std::abs (les.getSample (0, i)));
            std::cout << "  Leslie cabinet and room: peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB"
                      << (finite && peak > 0.004f && peak < 0.99f && tail > 0.0f ? "  ok" : "  FAILED") << std::endl;

            // 4. The band's organ under a worship ballad: the soft pad, not the loud "Gospel Full"
            {
                auto editFile = folder.getChildFile ("organ_band.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                auto chord = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
                ChordTrack::add (*edit, chord (0, ""), 0, 16);
                ChordTrack::add (*edit, chord (5, ""), 16, 16);
                auto* arr = edit->getArrangerTrack();
                auto& ts = edit->tempoSequence;
                arr->insertNewClip (te::TrackItem::Type::arranger, "Verse 1", te::TimeRange (ts.toTime (te::BeatPosition()), ts.toTime (te::BeatPosition::fromBeats (16))), nullptr);
                arr->insertNewClip (te::TrackItem::Type::arranger, "Chorus", te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (16)), ts.toTime (te::BeatPosition::fromBeats (32))), nullptr);
                Backing::Settings set;
                for (int i = 0; i < (int) Backing::styles().size(); ++i)
                    if (juce::String (Backing::styles()[(size_t) i].name) == "Worship ballad") set.style = i;
                for (auto& pl : set.players) pl = true;
                Backing::apply (*edit, Theory::Key { 0, false }, 4.0, set);
                juce::String preset, mine;
                for (auto* t : te::getAudioTracks (*edit))
                    if (auto* o = dynamic_cast<OrganPlugin*> (StudioEngine::getInstrumentPlugin (*t))) preset = o->presetName.get();
                // An organ setting you chose yourself is left alone
                for (auto* t : te::getAudioTracks (*edit))
                    if (auto* o = dynamic_cast<OrganPlugin*> (StudioEngine::getInstrumentPlugin (*t))) o->applyPreset (OrganPlugin::presets()[2]);
                Backing::apply (*edit, Theory::Key { 0, false }, 4.0, set);
                for (auto* t : te::getAudioTracks (*edit))
                    if (auto* o = dynamic_cast<OrganPlugin*> (StudioEngine::getInstrumentPlugin (*t))) mine = o->presetName.get();
                const bool ok = preset == "Soft Worship Pad" && mine == OrganPlugin::presets()[2].name;
                std::cout << "  the band's organ under a worship ballad: \"" << preset << "\"; one you set yourself stays \"" << mine << "\"" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  1.10: key changes (the last chorus a step higher)
        //======================================================================
        void keyChangeTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "key changes:" << std::endl;
            auto editFile = folder.getChildFile ("keychange.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->ensureNumberOfAudioTracks (2);
            auto* keysTrack = te::getAudioTracks (*edit)[0];
            keysTrack->setName ("Keys");
            if (auto p = edit->getPluginCache().createNewPlugin (StudioKeysPlugin::xmlTypeName, {}))
                keysTrack->pluginList.insertPlugin (p, 0, nullptr);
            auto* drumTrack = te::getAudioTracks (*edit)[1];
            drumTrack->setName ("Drums");
            if (auto p = edit->getPluginCache().createNewPlugin (SamplerPlugin::xmlTypeName, {}))
            {
                dynamic_cast<SamplerPlugin&> (*p).instrumentId = "drums";
                drumTrack->pluginList.insertPlugin (p, 0, nullptr);
            }
            auto toTime = [&] (double b) { return edit->tempoSequence.toTime (te::BeatPosition::fromBeats (b)); };

            // 1 4 5 1 in the verse and again in the chorus; the song is in G major
            const auto key = Theory::keyFromSong (7, false, "G");
            const int roots[] = { 0, 5, 7, 0, 0, 5, 7, 0 };
            for (int i = 0; i < 8; ++i) { Theory::Chord c; c.root = roots[i]; ChordTrack::add (*edit, c, i * 4.0, 4.0); }
            edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, "Verse", te::TimeRange (toTime (0.0), toTime (16.0)), nullptr);
            edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, "Chorus", te::TimeRange (toTime (16.0), toTime (32.0)), nullptr);

            // My own notes: one in the verse, one in the chorus; and a drum hit in the chorus
            auto mine = keysTrack->insertMIDIClip ("My part", te::TimeRange (toTime (0.0), toTime (32.0)), nullptr);
            mine->getSequence().addNote (60, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
            mine->getSequence().addNote (64, te::BeatPosition::fromBeats (18.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
            auto kick = drumTrack->insertMIDIClip ("Beat", te::TimeRange (toTime (0.0), toTime (32.0)), nullptr);
            kick->getSequence().addNote (36, te::BeatPosition::fromBeats (18.0), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
            auto pitchAt = [] (te::MidiClip& c, double beat)
            {
                for (auto* n : c.getSequence().getNotes()) if (std::abs (n->getStartBeat().inBeats() - beat) < 0.01) return n->getNoteNumber();
                return -1;
            };

            // 1. The chorus a whole step up: G major to A major from bar 5
            const auto report = KeyChanges::add (*edit, key, 16.0, 2);
            const auto kBefore = KeyChanges::keyAt (*edit, key, 15.0), kAfter = KeyChanges::keyAt (*edit, key, 16.0);
            const bool ok1 = kBefore.tonic == 7 && kAfter.tonic == 9 && KeyChanges::regions (*edit).size() == 2 && report.contains ("A major")
                             && report.contains ("bar 5");
            std::cout << "  up a whole step at bar 5: " << KeyChanges::keyName (kBefore) << " then " << KeyChanges::keyName (kAfter) << (ok1 ? "  ok" : "  FAILED") << std::endl;

            // 2. My notes after the change moved up 2; before it, and the drums, did not
            const bool ok2 = pitchAt (*mine, 2.0) == 60 && pitchAt (*mine, 18.0) == 66 && pitchAt (*kick, 18.0) == 36 && report.contains ("Moved 1 notes");
            std::cout << "  my notes: verse " << pitchAt (*mine, 2.0) << " (stays 60), chorus " << pitchAt (*mine, 18.0) << " (64 -> 66), kick "
                      << pitchAt (*kick, 18.0) << " (stays 36)" << (ok2 ? "  ok" : "  FAILED") << std::endl;

            // 3. The band plays the verse in G and the chorus in A
            Backing::Settings s;
            Backing::apply (*edit, key, 4.0, s);
            auto partNotes = [&] (int player)
            {
                std::vector<std::pair<double, int>> out;
                if (auto* t = Backing::findTrackFor (*edit, player))
                    for (auto* c : t->getClips())
                        if (auto* mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && Backing::isBandClip (*c))
                            for (auto* n : mc->getSequence().getNotes())
                                out.push_back ({ mc->getContentStartBeat().inBeats() + n->getStartBeat().inBeats(), n->getNoteNumber() });
                return out;
            };
            auto bassAt = [&] (double beat)
            {
                for (auto& [b, p] : partNotes (Backing::bass)) if (std::abs (b - beat) < 0.05) return p % 12;
                return -1;
            };
            auto inScale = [] (int pc, int tonic) { const int r = ((pc - tonic) % 12 + 12) % 12; return r == 0 || r == 2 || r == 4 || r == 5 || r == 7 || r == 9 || r == 11; };
            int verseIn = 0, verseAll = 0, chorusIn = 0, chorusAll = 0;
            for (auto& [b, p] : partNotes (Backing::keys))
            {
                if (b < 15.0)                 { ++verseAll; if (inScale (p % 12, 7)) ++verseIn; }
                else if (b >= 16.0 && b < 31.0) { ++chorusAll; if (inScale (p % 12, 9)) ++chorusIn; }
            }
            const bool ok3 = bassAt (0.0) == 7 && bassAt (4.0) == 0 && bassAt (16.0) == 9 && bassAt (20.0) == 2 && bassAt (24.0) == 4
                             && verseAll > 4 && chorusAll > 4 && verseIn * 100 >= verseAll * 90 && chorusIn * 100 >= chorusAll * 90;
            std::cout << "  the band: bass on G, C in the verse (" << bassAt (0.0) << ", " << bassAt (4.0) << "), on A, D, E in the chorus ("
                      << bassAt (16.0) << ", " << bassAt (20.0) << ", " << bassAt (24.0) << "); piano notes in the key: verse " << verseIn << "/" << verseAll
                      << " in G, chorus " << chorusIn << "/" << chorusAll << " in A" << (ok3 ? "  ok" : "  FAILED") << std::endl;

            // 4. Chords to notes: the chorus chords sound in A
            ChordTrack::NotesOptions o;
            ChordTrack::chordsToNotes (*edit, key, o);
            int chorusSharp = 0, chorusNatural = 0;
            for (auto* c : keysTrack->getClips())
                if (auto* mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && c->getName().startsWith ("Chords"))
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        const auto b = mc->getContentStartBeat().inBeats() + n->getStartBeat().inBeats();
                        if (std::abs (b - 16.0) < 0.3) { if (n->getNoteNumber() % 12 == 1) ++chorusSharp; if (n->getNoteNumber() % 12 == 11) ++chorusNatural; }
                    }
            std::cout << "  Chords to notes: the first chorus chord has C# (" << chorusSharp << ") as A major does" << (chorusSharp > 0 ? "  ok" : "  FAILED") << std::endl;

            // 5. Remove it: the song is in G again, my chorus note moves back
            const auto back = KeyChanges::remove (*edit, key, 16.0);
            const bool ok5 = KeyChanges::get (*edit).empty() && KeyChanges::keyAt (*edit, key, 20.0).tonic == 7 && pitchAt (*mine, 18.0) == 64 && back.contains ("G major");
            std::cout << "  removed: " << KeyChanges::keyName (KeyChanges::keyAt (*edit, key, 20.0)) << " again, my chorus note " << pitchAt (*mine, 18.0)
                      << (ok5 ? "  ok" : "  FAILED") << std::endl;

            // 6. Two changes, then undo: up a half step at bar 5, up another at bar 7 (G, Ab, A); undo removes the last one
            KeyChanges::add (*edit, key, 16.0, 1);
            KeyChanges::add (*edit, key, 24.0, 1);
            const bool two = KeyChanges::keyAt (*edit, key, 20.0).tonic == 8 && KeyChanges::keyAt (*edit, key, 26.0).tonic == 9
                             && Theory::noteName (KeyChanges::keyAt (*edit, key, 20.0).tonic, KeyChanges::keyAt (*edit, key, 20.0).flats) == "Ab";
            edit->getUndoManager().undo();
            const bool undone = KeyChanges::get (*edit).size() == 1 && KeyChanges::keyAt (*edit, key, 26.0).tonic == 8;
            std::cout << "  two half steps: G, Ab, A; undo takes back the last" << (two && undone ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.9: the electric bass, built from synthesis
        //======================================================================
        void bassTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "electric bass (built-in):" << std::endl;
            const double beat = 60.0 / 90.0;
            auto beats = [&] (double seconds) { return te::BeatPosition::fromBeats (seconds / beat); };
            auto len = [&] (double seconds) { return te::BeatDuration::fromBeats (seconds / beat); };
            auto preset = [] (const char* name)
            {
                return [n = juce::String (name)] (te::Plugin& p)
                {
                    auto& b = dynamic_cast<BassPlugin&> (p);
                    for (auto& pr : BassPlugin::presets()) if (n == pr.name) b.applyPreset (pr);
                };
            };
            auto play = [&] (const char* file, const char* presetName, std::function<void (te::MidiList&)> notes, double secs)
            {
                const auto f = folder.getChildFile (file);
                render (engine, f, BassPlugin::xmlTypeName, preset (presetName), std::move (notes), secs);
                double sr = 44100.0;
                return readWav (f, sr);
            };
            const double sr = 44100.0;
            // The level of the high part of the sound compared to all of it (a simple slope filter)
            auto brightness = [&] (const juce::AudioBuffer<float>& b, double from, double to)
            {
                const int s0 = (int) (from * sr), s1 = juce::jmin (b.getNumSamples(), (int) (to * sr));
                double all = 0.0, hi = 0.0;
                for (int i = s0 + 1; i < s1; ++i)
                {
                    const double x = b.getSample (0, i), d = x - b.getSample (0, i - 1);
                    all += x * x; hi += d * d;
                }
                return 10.0 * std::log10 ((hi + 1.0e-20) / (all + 1.0e-20));
            };

            // 1. In tune, with a strong note: A1 (55 Hz)
            const auto a1 = play ("bass_a1.wav", "Gospel Finger (warm)", [&] (te::MidiList& m) { m.addNote (33, beats (0.0), len (2.0), 100, 0, nullptr); }, 2.2);
            const auto at = toneDb (a1, sr, 55.0, 0.2, 1.4), flat = toneDb (a1, sr, 51.9, 0.2, 1.4), sharp = toneDb (a1, sr, 58.3, 0.2, 1.4), oct = toneDb (a1, sr, 110.0, 0.2, 1.4);
            std::cout << "  A1 in tune: 55 Hz " << juce::String (at, 1) << " dB, a semitone either side " << juce::String (juce::jmax (flat, sharp), 1)
                      << " dB, octave " << juce::String (oct, 1) << " dB" << (at > juce::jmax (flat, sharp) + 20.0 && oct > at - 30.0 && at > -40.0 ? "  ok" : "  FAILED") << std::endl;

            // 2. Soft is round and quiet, hard is louder and brighter
            const auto soft = play ("bass_soft.wav", "Gospel Finger (warm)", [&] (te::MidiList& m) { m.addNote (40, beats (0.0), len (1.0), 30, 0, nullptr); }, 1.2);
            const auto hard = play ("bass_hard.wav", "Gospel Finger (warm)", [&] (te::MidiList& m) { m.addNote (40, beats (0.0), len (1.0), 125, 0, nullptr); }, 1.2);
            const auto louder = rmsDb (hard, 0, sr, 0.02, 0.5) - rmsDb (soft, 0, sr, 0.02, 0.5);
            // The 9th harmonic (stiff strings sit a little sharp) compared with the note itself
            const double f9 = 9.0 * 82.407 * std::sqrt (1.0 + 0.00012 * 81.0);
            auto ninth = [&] (const juce::AudioBuffer<float>& x) { return toneDb (x, sr, f9, 0.02, 0.3) - toneDb (x, sr, 82.407, 0.02, 0.3); };
            const auto brighter = ninth (hard) - ninth (soft);
            std::cout << "  E2 played hard: " << juce::String (louder, 1) << " dB louder, " << juce::String (brighter, 1) << " dB brighter"
                      << (louder > 6.0 && brighter > 5.0 ? "  ok" : "  FAILED") << std::endl;

            // 3. Rings and fades like a string; letting go stops it; a palm mute is short
            const auto ring = play ("bass_ring.wav", "Gospel Finger (warm)", [&] (te::MidiList& m)
            {
                m.addNote (28, beats (0.0), len (4.0), 100, 0, nullptr);        // E1 held
                m.addNote (40, beats (5.0), len (0.5), 100, 0, nullptr);        // E2, let go after half a second
            }, 6.5);
            const auto muted = play ("bass_muted.wav", "Muted Thump", [&] (te::MidiList& m) { m.addNote (28, beats (0.0), len (4.0), 100, 0, nullptr); }, 4.0);
            const auto openDrop = rmsDb (ring, 0, sr, 0.1, 0.4) - rmsDb (ring, 0, sr, 1.5, 1.8);
            const auto heldDrop = rmsDb (ring, 0, sr, 0.1, 0.4) - rmsDb (ring, 0, sr, 3.0, 3.3);
            const auto mutedDrop = rmsDb (muted, 0, sr, 0.1, 0.4) - rmsDb (muted, 0, sr, 1.5, 1.8);
            const auto letGo = rmsDb (ring, 0, sr, 5.1, 5.4) - rmsDb (ring, 0, sr, 6.0, 6.3);
            std::cout << "  E1 held: " << juce::String (heldDrop, 1) << " dB down after 3 s; palm muted: " << juce::String (mutedDrop, 1) << " dB after 1.5 s (open: "
                      << juce::String (openDrop, 1) << "); let go: " << juce::String (letGo, 1) << " dB down"
                      << (heldDrop > 4.0 && heldDrop < 30.0 && mutedDrop > openDrop + 10.0 && letGo > 40.0 ? "  ok" : "  FAILED") << std::endl;

            // 4. Slap is much brighter than fingers; a pick is in between
            auto attack = [&] (const char* file, const char* name)
            {
                return brightness (play (file, name, [&] (te::MidiList& m) { m.addNote (40, beats (0.0), len (0.8), 110, 0, nullptr); }, 1.0), 0.0, 0.15);
            };
            const auto bFinger = attack ("bass_finger.wav", "Gospel Finger (warm)"), bPick = attack ("bass_pick.wav", "Pick (punchy)"), bSlap = attack ("bass_slap.wav", "Slap (praise break)");
            std::cout << "  attack brightness: fingers " << juce::String (bFinger, 1) << ", pick " << juce::String (bPick, 1) << ", slap " << juce::String (bSlap, 1) << " dB"
                      << (bPick > bFinger + 3.0 && bSlap > bPick + 2.0 ? "  ok" : "  FAILED") << std::endl;

            // 5. Pitch bend slides the note up (2 semitones at full)
            const auto bent = play ("bass_bend.wav", "Gospel Finger (warm)", [&] (te::MidiList& m)
            {
                m.addNote (33, beats (0.0), len (2.0), 100, 0, nullptr);
                m.addControllerEvent (beats (0.6), te::MidiControllerEvent::pitchWheelType, 16383, nullptr);
            }, 2.0);
            const auto before = toneDb (bent, sr, 55.0, 0.1, 0.55), afterAt = toneDb (bent, sr, 55.0, 0.9, 1.6), afterUp = toneDb (bent, sr, 61.74, 0.9, 1.6);
            std::cout << "  pitch bend: A1 slides up to B1 (" << juce::String (afterUp, 1) << " dB at B1, " << juce::String (afterAt, 1) << " dB left at A1)"
                      << (afterUp > afterAt + 15.0 && before > -40.0 ? "  ok" : "  FAILED") << std::endl;

            // 6. A busy gospel bass line: no clipping, fast
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto line = play ("bass_line.wav", "Slap (praise break)", [&] (te::MidiList& m)
            {
                const int notes[] = { 28, 40, 31, 43, 33, 45, 35, 47, 36, 48, 38, 50, 40, 52, 43, 31 };
                for (int k = 0; k < 108; ++k) m.addNote (notes[k % 16], beats (k * 0.166), len (0.15), 70 + (k * 37) % 58, 0, nullptr);
            }, 18.0);
            const auto ms = juce::Time::getMillisecondCounterHiRes() - start;
            const auto peak = line.getMagnitude (0, line.getNumSamples());
            bool finite = true;
            for (int i = 0; i < line.getNumSamples(); i += 5) finite = finite && std::isfinite (line.getSample (0, i));
            std::cout << "  busy slap line, 108 notes: peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB, 18 s rendered in "
                      << juce::roundToInt (ms) << " ms" << (finite && peak < 0.99f && peak > 0.1f && ms < 9000.0 ? "  ok" : "  FAILED") << std::endl;

            // 7. The same note played fast again and again: no clicks between the notes
            auto maxStep = [] (const juce::AudioBuffer<float>& x)
            {
                float m = 0.0f;
                for (int i = 1; i < x.getNumSamples(); ++i) m = juce::jmax (m, std::abs (x.getSample (0, i) - x.getSample (0, i - 1)));
                return m;
            };
            const auto once = play ("bass_once.wav", "Gospel Finger (warm)", [&] (te::MidiList& m) { m.addNote (28, beats (0.0), len (2.0), 110, 0, nullptr); }, 2.0);
            const auto again = play ("bass_again.wav", "Gospel Finger (warm)", [&] (te::MidiList& m)
            {
                for (int k = 0; k < 16; ++k) m.addNote (28, beats (k * 0.12), len (0.2), 110, 0, nullptr);     // overlapping, as a band part can be
            }, 2.0);
            const auto stepOnce = maxStep (once), stepAgain = maxStep (again);
            std::cout << "  E1 repeated 16 times: largest jump " << juce::String (stepAgain, 4) << " (one note: " << juce::String (stepOnce, 4) << ")"
                      << (stepAgain < stepOnce * 2.0f + 0.002f ? "  ok" : "  FAILED") << std::endl;

            // 8. Presets, and the band can use it
            const auto ids = Backing::soundsFor (Backing::bass);
            const bool inBand = std::find (ids.begin(), ids.end(), juce::String ("bassGospel")) != ids.end();
            std::cout << "  presets: " << (int) BassPlugin::presets().size() << ", the band can use it: " << (inBand ? "yes" : "no")
                      << ", track name: " << StudioEngine::trackNameFor ("bassGospel")
                      << (inBand && BassPlugin::presets().size() >= 8 && StudioEngine::trackNameFor ("bassGospel") == "Bass" ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.7: the slicer (from FL Studio's Slicex)
        //======================================================================
        void slicerTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "slicer:" << std::endl;
            const double sr = 44100.0;

            // A drum-like loop: 8 hits at known places (a burst of noise that dies away), 2 seconds
            const double hitsAt[] = { 0.0, 0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 1.75 };
            juce::AudioBuffer<float> loop (2, (int) (sr * 2.0));
            loop.clear();
            juce::Random rng (7);
            for (auto t : hitsAt)
                for (int i = 0; i < (int) (sr * 0.12); ++i)
                {
                    const auto v = (rng.nextFloat() * 2.0f - 1.0f) * 0.7f * std::exp (-i / (float) (sr * 0.025));
                    for (int ch = 0; ch < 2; ++ch) loop.setSample (ch, (int) (t * sr) + i, v);
                }

            // 1. Hits found where they are (within 10 ms)
            const auto cuts = Slicer::findHits (loop, sr);
            bool near = cuts.size() == 8;
            for (size_t i = 0; near && i < cuts.size(); ++i) near = std::abs (cuts[i] - hitsAt[i]) < 0.01;
            std::cout << "  hits found: " << (int) cuts.size() << " of 8, each within 10 ms" << (near ? "  ok" : "  FAILED") << std::endl;

            // 2. Even pieces
            const auto beats = Slicer::evenly (2.0, 0.5), halves = Slicer::evenly (2.0, 0.25);
            std::cout << "  even pieces: " << (int) beats.size() << " beats, " << (int) halves.size() << " half beats in 2 s at 120 BPM"
                      << (beats.size() == 4 && halves.size() == 8 ? "  ok" : "  FAILED") << std::endl;

            // 3. In a song: chop a clip, a new My Sounds track plays the pieces, the original is muted
            auto songFolder = folder.getChildFile ("slicer_song");
            songFolder.deleteRecursively();
            songFolder.createDirectory();
            const auto wavFile = songFolder.getChildFile ("Audio").getChildFile ("slicer_loop.wav");
            wavFile.getParentDirectory().createDirectory();
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream());
                auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
                w->writeFromAudioSampleBuffer (loop, 0, loop.getNumSamples());
            }
            auto editFile = songFolder.getChildFile ("song.tracktionedit");
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->tempoSequence.getTempos()[0]->setBpm (120.0);
            edit->ensureNumberOfAudioTracks (1);
            auto* audioTrack = te::getAudioTracks (*edit)[0];
            auto clip = audioTrack->insertWaveClip ("Drum loop", wavFile, { { te::TimePosition::fromSeconds (2.0), te::TimeDuration::fromSeconds (2.0) }, {} }, false);
            auto* wc = dynamic_cast<te::WaveAudioClip*> (clip.get());
            auto maker = [&] (const juce::String& name, te::Track* after) -> te::AudioTrack*
            {
                auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (after != nullptr ? after->getParentTrack() : nullptr, after), nullptr, true);
                if (t == nullptr) return nullptr;
                t->setName (name);
                if (auto p = edit->getPluginCache().createNewPlugin (SamplerPlugin::xmlTypeName, {}))
                {
                    if (auto* s = dynamic_cast<SamplerPlugin*> (p.get())) s->instrumentId = "mysounds";
                    t->pluginList.insertPlugin (p, 0, nullptr);
                }
                return t.get();
            };
            const auto report = wc != nullptr ? Slicer::chop (*edit, *wc, Slicer::Mode::hits, maker) : juce::String ("no clip");
            te::AudioTrack* slices = nullptr;
            for (auto* t : te::getAudioTracks (*edit)) if (t->getName().startsWith ("Slices")) slices = t;
            int notes = 0, slots = 0;
            bool inOrder = true;
            if (slices != nullptr)
            {
                for (auto* c : slices->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                    {
                        int k = 0;
                        for (auto* n : mc->getSequence().getNotes()) { inOrder = inOrder && n->getNoteNumber() == 48 + k++; ++notes; }
                        inOrder = inOrder && std::abs ((mc->getPosition().getStart() - te::TimePosition::fromSeconds (2.0)).inSeconds()) < 0.001;
                    }
                for (auto* p : slices->pluginList.getPlugins())
                    if (auto* s = dynamic_cast<SamplerPlugin*> (p)) slots = (int) MySounds::read (s->state).size();
            }
            const auto pieceFolder = songFolder.getChildFile ("Sounds").getChildFile ("Slices Drum loop");
            const int files = pieceFolder.getNumberOfChildFiles (juce::File::findFiles, "*.wav");
            const bool ok3 = slices != nullptr && notes == 8 && slots == 8 && files == 8 && inOrder && wc->isMuted();
            std::cout << "  chopped into a new track: " << slots << " pieces on keys, " << notes << " notes in order, " << files
                      << " files in the song, original muted" << (ok3 ? "  ok" : "  FAILED") << std::endl;

            // 4. The pieces play: render the new track alone, it sounds where the hits were
            audioTrack->setMute (true);
            if (slices != nullptr)
                for (auto* p : slices->pluginList.getPlugins())
                    if (auto* s = dynamic_cast<SamplerPlugin*> (p))
                        for (int i = 0; i < 300 && s->getStatus() != SamplerPlugin::Status::ready; ++i)
                            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            auto out = folder.getChildFile ("slicer_render.wav");
            out.deleteFile();
            te::Renderer::renderToFile (*edit, out, false);
            std::unique_ptr<juce::AudioFormatReader> rd (MySounds::formats().createReaderFor (out));
            bool loud = false;
            if (rd != nullptr)
            {
                juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                const int s0 = (int) (2.5 * rd->sampleRate);
                loud = s0 + 2000 < b.getNumSamples() && b.getMagnitude (s0, 2000) > 0.1f;
            }
            std::cout << "  the slices play (the 3rd hit sounds at 2.5 s)" << (loud ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  report: " << report << std::endl;
        }

        //======================================================================
        //  1.7: patterns (linked copies, from FL Studio)
        //======================================================================
        void patternTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "patterns:" << std::endl;
            auto editFile = folder.getChildFile ("patterns.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->ensureNumberOfAudioTracks (2);
            auto* track = te::getAudioTracks (*edit)[0];
            auto& ts = edit->tempoSequence;
            auto bar = [&] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b * 4.0)); };
            auto clip = track->insertMIDIClip ("Bass riff", te::TimeRange (bar (0), bar (1)), nullptr);
            for (int i = 0; i < 4; ++i)
                clip->getSequence().addNote (36 + (i % 2) * 12, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
            Patterns::Sync sync (*edit);

            // 1. Make it a pattern and repeat it 4 times
            const auto name = Patterns::makePattern (*clip);
            const int made = Patterns::repeat (*clip, 4);
            auto copies = Patterns::copiesOf (*edit, Patterns::idOf (*clip));
            bool placed = copies.size() == 5;
            for (auto* c : copies) placed = placed && c->getSequence().getNotes().size() == 4;
            std::cout << "  \"" << name << "\", repeated: " << made << " copies after it, " << (int) copies.size() << " in all" << (placed && made == 4 && name == "Pattern 1" ? "  ok" : "  FAILED") << std::endl;

            // 2. Change one copy (add a note, move one): every copy changes
            auto* third = copies[2];
            third->getSequence().addNote (43, te::BeatPosition::fromBeats (3.5), te::BeatDuration::fromBeats (0.25), 90, 0, &edit->getUndoManager());
            third->getSequence().getNotes()[0]->setNoteNumber (38, &edit->getUndoManager());
            sync.flush();
            bool allSame = true;
            for (auto* c : Patterns::copiesOf (*edit, Patterns::idOf (*clip)))
            {
                const auto& ns = c->getSequence().getNotes();
                allSame = allSame && ns.size() == 5;
                bool has38 = false, has43 = false;
                for (auto* n : ns) { has38 = has38 || n->getNoteNumber() == 38; has43 = has43 || n->getNoteNumber() == 43; }
                allSame = allSame && has38 && has43;
            }
            std::cout << "  a note added and one changed in copy 3: all 5 copies changed" << (allSame ? "  ok" : "  FAILED") << std::endl;

            // 3. Make copy 4 unique, change it: the others stay
            auto* fourth = Patterns::copiesOf (*edit, Patterns::idOf (*clip))[3];
            Patterns::makeUnique (*fourth);
            fourth->getSequence().addNote (48, te::BeatPosition::fromBeats (2.5), te::BeatDuration::fromBeats (0.25), 90, 0, nullptr);
            sync.flush();
            const auto rest = Patterns::copiesOf (*edit, Patterns::idOf (*clip));
            bool othersStay = rest.size() == 4 && ! Patterns::isPattern (*fourth) && fourth->getSequence().getNotes().size() == 6;
            for (auto* c : rest) othersStay = othersStay && c->getSequence().getNotes().size() == 5;
            std::cout << "  copy 4 made unique and changed: the other 4 stay the same" << (othersStay ? "  ok" : "  FAILED") << std::endl;

            // 4. Ctrl+D (duplicate) of a pattern copy is a linked copy; a plain clip's duplicate is not
            auto dup = te::duplicateClip (*clip);
            dup->setStart (bar (8), false, true);
            auto plain = te::getAudioTracks (*edit)[1]->insertMIDIClip ("Chords", te::TimeRange (bar (0), bar (1)), nullptr);
            auto plainDup = te::duplicateClip (*plain);
            const bool dupOk = Patterns::idOf (*dup) == Patterns::idOf (*clip) && ! Patterns::isPattern (*plainDup)
                            && Patterns::copiesOf (*edit, Patterns::idOf (*clip)).size() == 5;
            // A second pattern gets the next number
            const auto second = Patterns::makePattern (*plain);
            std::cout << "  a duplicate of a pattern is linked; a new pattern is \"" << second << "\"" << (dupOk && second == "Pattern 2" ? "  ok" : "  FAILED") << std::endl;

            // 5. Moving a copy does not change the others (only notes are shared)
            auto all = Patterns::copiesOf (*edit, Patterns::idOf (*clip));
            all[1]->setStart (bar (20), false, true);
            sync.flush();
            std::cout << "  moving a copy leaves the others where they are" << (std::abs ((all[0]->getPosition().getStart() - bar (0)).inSeconds()) < 0.001 ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.7: piano roll helpers (chords, stay in key, strum, arpeggio)
        //======================================================================
        void rollToolsTests()
        {
            std::cout << "piano roll helpers:" << std::endl;
            using namespace RollTools;
            Theory::Key c;                       // C major
            Theory::Key am; am.tonic = 9; am.minor = true;
            auto same = [] (std::vector<int> a, std::vector<int> b) { return a == b; };

            // 1. One click: chords of the key
            const bool ok1 = same (stamp (60, Stamp::triad, false, c, nullptr), { 60, 64, 67 })          // C
                          && same (stamp (62, Stamp::triad, false, c, nullptr), { 62, 65, 69 })          // Dm
                          && same (stamp (71, Stamp::triad, false, c, nullptr), { 71, 74, 77 })          // Bdim
                          && same (stamp (67, Stamp::seventh, false, c, nullptr), { 67, 71, 74, 77 })    // G7
                          && same (stamp (61, Stamp::triad, false, c, nullptr), { 60, 64, 67 })          // C#: moves into the key
                          && same (stamp (69, Stamp::triad, false, am, nullptr), { 69, 72, 76 })         // Am in A minor
                          && same (stamp (64, Stamp::seventh, false, am, nullptr), { 64, 67, 71, 74 });  // Em7 in A minor
            std::cout << "  a chord of the key with one click (C, Dm, Bdim, G7, Am, Em7)" << (ok1 ? "  ok" : "  FAILED") << std::endl;

            // 2. The Chord Track's chord, from the clicked note; slash bass below
            Theory::Chord f; f.root = 5; f.quality = "maj7";
            Theory::Chord gOverB; gOverB.root = 7; gOverB.quality = ""; gOverB.bass = 11;
            const auto a = stamp (65, Stamp::chordTrack, false, c, &f);
            const auto b = stamp (68, Stamp::chordTrack, false, c, &gOverB);
            const bool ok2 = same (a, { 65, 69, 72, 76 }) && same (b, { 59, 67, 71, 74 });
            std::cout << "  the Chord Track's chord (Fmaj7 from F, G/B with B below)" << (ok2 ? "  ok" : "  FAILED") << std::endl;

            // 3. Stay in the key: single notes move to the nearest note of the key
            const bool ok3 = same (stamp (61, Stamp::note, true, c, nullptr), { 60 }) && same (stamp (61, Stamp::note, false, c, nullptr), { 61 })
                          && same (stamp (66, Stamp::note, true, c, nullptr), { 65 }) && same (stamp (68, Stamp::note, true, am, nullptr), { 68 });
            std::cout << "  stay in the key (C# -> C, F# -> F; G# stays in A minor, the leading note)"
                      << (ok3 ? "  ok" : "  FAILED") << std::endl;

            // 4. Strum: down goes low to high, up high to low; the ends stay
            std::vector<Note> chordNotes { { 60, 0.0, 2.0, 100 }, { 64, 0.0, 2.0, 100 }, { 67, 0.0, 2.0, 100 }, { 48, 4.0, 1.0, 90 } };
            auto down = chordNotes;
            const int d = strum (down, true, [] (double) { return 0.05; });
            auto up = chordNotes;
            strum (up, false, [] (double) { return 0.05; });
            const bool ok4 = d == 1 && std::abs (down[0].start - 0.0) < 1e-9 && std::abs (down[1].start - 0.05) < 1e-9 && std::abs (down[2].start - 0.1) < 1e-9
                          && std::abs (down[2].start + down[2].length - 2.0) < 1e-9 && std::abs (down[3].start - 4.0) < 1e-9
                          && std::abs (up[2].start) < 1e-9 && std::abs (up[0].start - 0.1) < 1e-9;
            std::cout << "  strum down (C E G one after another), up (G E C); single notes untouched" << (ok4 ? "  ok" : "  FAILED") << std::endl;

            // 5. Arpeggio: a 2-beat C chord in 8ths = C E G C (up), G E C G (down), C E G E (up and down)
            auto pitchesOf = [] (const std::vector<Note>& v) { std::vector<int> p; for (auto& n : v) p.push_back (n.pitch); return p; };
            auto u = chordNotes;  arpeggiate (u, 0, 0.5);
            auto dn = chordNotes; arpeggiate (dn, 1, 0.5);
            auto ud = chordNotes; arpeggiate (ud, 2, 0.5);
            auto sixteen = chordNotes; arpeggiate (sixteen, 0, 0.25);
            const bool ok5 = same (pitchesOf (u), { 60, 64, 67, 60, 48 }) && same (pitchesOf (dn), { 67, 64, 60, 67, 48 }) && same (pitchesOf (ud), { 60, 64, 67, 64, 48 })
                          && sixteen.size() == 9 && std::abs (u[1].start - 0.5) < 1e-9 && u[1].velocity == 88 && u[2].velocity == 100;
            std::cout << "  arpeggio up / down / up-and-down in 8ths, 8 notes in 16ths, accents on the beat" << (ok5 ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  1.6: your control over the band
        //======================================================================
        void bandControlTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "band control:" << std::endl;
            Theory::Key key;
            auto chord = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            const Theory::Chord prog[] = { chord (0, ""), chord (5, ""), chord (7, ""), chord (9, "m"), chord (0, ""), chord (5, ""), chord (7, "7"), chord (0, "") };
            std::vector<ChordTrack::Event> events;
            for (int i = 0; i < 8; ++i) { ChordTrack::Event e; e.chord = prog[i]; e.start = i * 4.0; e.length = 4.0; events.push_back (e); }
            std::vector<Backing::SectionSpan> sections { { 0.0, 16.0, "Verse 1" }, { 16.0, 32.0, "Chorus" } };
            auto partOf = [] (const std::vector<Backing::Part>& ps, int pl) -> const Backing::Part*
            {
                for (auto& x : ps) if (x.player == pl) return &x;
                return nullptr;
            };
            auto chordTone = [&] (int pitch, double beat, bool colours)
            {
                int ci = 0;
                for (int k = 0; k < 8; ++k) if (events[(size_t) k].start <= beat + 1.0e-6) ci = k;
                auto u = events[(size_t) ci].chord; u.bass = -1;
                auto pcs = Theory::chordPitchClasses (u, key);
                if (colours)
                    for (auto v : Theory::voice (events[(size_t) ci].chord, key, Theory::Voicing::gospel, Theory::LeftHand::root, 0)) pcs.push_back (v % 12);
                return std::find (pcs.begin(), pcs.end(), ((pitch % 12) + 12) % 12) != pcs.end();
            };

            for (int style : { 0, 4 })          // a church style and Makossa
            {
                Backing::Settings normal; normal.humanise = 0.0f; normal.style = style;
                const auto base = Backing::arrange (events, sections, key, 4.0, normal);

                // 1. Simple: every player holds the chords, struck only on chord changes and half bars, all chord tones, no fills
                auto simple = normal;
                for (auto& l : simple.level) l = Backing::Settings::simple;
                const auto sp = Backing::arrange (events, sections, key, 4.0, simple);
                bool onAnchors = true, tones = true, fewer = true;
                juce::String counts;
                for (int pl : { (int) Backing::bass, (int) Backing::keys, (int) Backing::guitar, (int) Backing::organ })
                {
                    auto* a = partOf (base, pl); auto* b = partOf (sp, pl);
                    if (a == nullptr || b == nullptr) continue;
                    for (auto& n : b->notes)
                    {
                        const double m = std::fmod (n.start, 2.0);
                        if (! (m < 0.001 || m > 1.999)) { if (onAnchors) std::cout << "    off the grid: " << Backing::playerName (pl) << " " << n.pitch << " at " << n.start << std::endl; onAnchors = false; }
                        if (! chordTone (n.pitch, n.start + 0.01, pl == Backing::keys || pl == Backing::guitar))
                        { if (tones) std::cout << "    not a chord tone: " << Backing::playerName (pl) << " " << n.pitch << " at " << n.start << std::endl; tones = false; }
                    }
                    fewer = fewer && b->notes.size() <= a->notes.size();
                    counts << Backing::playerName (pl) << " " << (int) a->notes.size() << ">" << (int) b->notes.size() << " ";
                }
                int toms = 0, ghosts = 0;
                if (auto* d = partOf (sp, Backing::drums))
                    for (auto& n : d->notes) { if (n.pitch == 41 || n.pitch == 43 || n.pitch == 45 || n.pitch == 47 || n.pitch == 48 || n.pitch == 50) ++toms;
                                               if (n.pitch == 38 && n.velocity < 50) ++ghosts; }
                const bool ok1 = onAnchors && tones && fewer && toms == 0 && ghosts == 0;
                std::cout << "  " << Backing::styles()[(size_t) style].name << ", simple: " << counts << "notes; on chord changes and half bars, chord tones, no fills"
                          << (ok1 ? "  ok" : "  FAILED") << std::endl;

                // 2. Busy: more notes for bass, piano and drums
                auto busy = normal;
                for (auto& l : busy.level) l = Backing::Settings::busy;
                const auto bp = Backing::arrange (events, sections, key, 4.0, busy);
                bool more = true;
                juce::String bc;
                for (int pl : { (int) Backing::bass, (int) Backing::keys, (int) Backing::drums })
                {
                    auto* a = partOf (base, pl); auto* b = partOf (bp, pl);
                    if (a == nullptr || b == nullptr) { more = false; continue; }
                    more = more && b->notes.size() > a->notes.size();
                    bc << Backing::playerName (pl) << " " << (int) a->notes.size() << "<" << (int) b->notes.size() << " ";
                }
                std::cout << "  busy: " << bc << (more ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Who plays where: no drums or organ in Verse 1, everyone in the chorus
            {
                Backing::Settings w; w.humanise = 0.0f;
                w.sectionPlayers["Verse 1"] = "11010";
                const auto ps = Backing::arrange (events, sections, key, 4.0, w);
                int inVerse[Backing::numPlayers] {}, inChorus[Backing::numPlayers] {};
                for (auto& pt : ps) for (auto& n : pt.notes) (n.start < 16.0 ? inVerse : inChorus)[pt.player]++;
                const bool ok = inVerse[Backing::drums] == 0 && inVerse[Backing::organ] == 0 && inVerse[Backing::bass] > 0 && inVerse[Backing::keys] > 0
                             && inChorus[Backing::drums] > 0 && inChorus[Backing::organ] > 0;
                std::cout << "  who plays where: Verse 1 has no drums (" << inVerse[Backing::drums] << ") or organ (" << inVerse[Backing::organ]
                          << "), the chorus has both" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Saved with the song
            {
                Backing::Settings a; a.style = 4; a.level[0] = 0; a.level[4] = 2; a.sound[1] = "upright"; a.fills = false; a.sectionPlayers["Verse 1"] = "10111"; a.humanise = 0.3f;
                const auto b = Backing::Settings::fromString (a.toString());
                const bool ok = b.style == 4 && b.level[0] == 0 && b.level[4] == 2 && b.level[1] == 1 && b.sound[1] == "upright" && ! b.fills && b.answer
                             && b.sectionPlayers.size() == 1 && b.sectionPlayers.at ("Verse 1") == "10111" && std::abs (b.humanise - 0.3f) < 0.001f;
                std::cout << "  settings saved and read back" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. In a song: an edited part is kept, one player remade, a new sound, a player removed
            {
                auto editFile = folder.getChildFile ("band_control.tracktionedit");
                editFile.deleteFile();
                auto edit = te::createEmptyEdit (engine, editFile);
                edit->editFileRetriever = [editFile] { return editFile; };
                for (int i = 0; i < 8; ++i) ChordTrack::add (*edit, prog[i], i * 4.0, 4.0);
                edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, "Verse 1",
                    te::TimeRange (te::TimePosition(), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0))), nullptr);
                edit->getArrangerTrack()->insertNewClip (te::TrackItem::Type::arranger, "Chorus",
                    te::TimeRange (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (32.0))), nullptr);
                juce::StringArray soundCalls;
                Backing::SoundSetter setter = [&] (te::AudioTrack& t, const juce::String& id)
                {
                    soundCalls.add (t.getName() + "=" + id);
                    for (auto* pl : t.pluginList.getPlugins()) if (auto* sm = dynamic_cast<SamplerPlugin*> (pl)) sm->instrumentId = id;
                };
                Backing::Settings s; s.humanise = 0.0f;
                Backing::apply (*edit, key, 4.0, s, {}, setter);
                auto bandClip = [&] (int pl) -> te::MidiClip*
                {
                    if (auto* t = Backing::findTrackFor (*edit, pl))
                        for (auto* c : t->getClips()) if (Backing::isBandClip (*c)) return dynamic_cast<te::MidiClip*> (c);
                    return nullptr;
                };
                auto* bass = bandClip (Backing::bass);
                const bool freshOk = bass != nullptr && ! Backing::isEditedBandClip (*bass) && Backing::playerOfClip (*bass) == Backing::bass;
                // Edit the bass: delete its first note
                int bassNotes = 0;
                if (bass != nullptr)
                {
                    auto& seq = bass->getSequence();
                    seq.removeNote (*seq.getNotes().getFirst(), nullptr);
                    bassNotes = seq.getNotes().size();
                }
                const bool editedOk = bass != nullptr && Backing::isEditedBandClip (*bass);
                const auto drumsBefore = bandClip (Backing::drums) != nullptr ? bandClip (Backing::drums)->itemID : te::EditItemID();
                s.style = 4;
                const auto report = Backing::apply (*edit, key, 4.0, s, {}, setter);
                auto* bassAfter = bandClip (Backing::bass);
                const bool keptOk = bassAfter == bass && bassAfter != nullptr && bassAfter->getSequence().getNotes().size() == bassNotes
                                 && bandClip (Backing::drums) != nullptr && bandClip (Backing::drums)->itemID != drumsBefore && report.contains ("Kept the part you edited: Bass");
                std::cout << "  a fresh band part is not 'edited' (" << (freshOk ? "yes" : "no") << "); after deleting a note it is (" << (editedOk ? "yes" : "no")
                          << "); Make the band keeps it and remakes the rest" << (freshOk && editedOk && keptOk ? "  ok" : "  FAILED") << std::endl;

                // Right-click the bass: play it simpler (replaces your edit, only the bass changes)
                const auto drumsNow = bandClip (Backing::drums)->itemID;
                const auto bassId = bassAfter->itemID;
                const auto r2 = Backing::handleClipMenu (900, 900, *bassAfter, key, 4.0, setter);
                auto* bassSimple = bandClip (Backing::bass);
                const auto saved = Backing::savedSettings (*edit);
                bool simpleOk = bassSimple != nullptr && bassSimple->itemID != bassId && bandClip (Backing::drums)->itemID == drumsNow && saved.level[Backing::bass] == 0 && saved.style == 4;
                if (! simpleOk) std::cout << "    simple: new clip " << (bassSimple != nullptr && bassSimple->itemID != bassId) << ", drums same " << (bandClip (Backing::drums)->itemID == drumsNow) << ", level " << saved.level[Backing::bass] << ", style " << saved.style << std::endl;
                if (bassSimple != nullptr)
                    for (auto* n : bassSimple->getSequence().getNotes())
                    {
                        const double m = std::fmod (n->getStartBeat().inBeats(), 2.0);
                        if (! (m < 0.001 || m > 1.999)) { if (simpleOk) std::cout << "    bass off the grid at " << n->getStartBeat().inBeats() << std::endl; simpleOk = false; }
                    }
                std::cout << "  right-click the bass, \"Play it simpler\": only the bass is remade, on chord changes and half bars" << (simpleOk ? "  ok" : "  FAILED") << std::endl;

                // Change the piano's sound: the notes stay
                auto* piano = bandClip (Backing::keys);
                const int pianoNotes = piano != nullptr ? piano->getSequence().getNotes().size() : 0;
                const auto ids = Backing::soundsFor (Backing::keys);
                int upright = -1;
                for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == "upright") upright = (int) i;
                const auto r3 = piano != nullptr && upright >= 0 ? Backing::handleClipMenu (900 + 20 + upright, 900, *piano, key, 4.0, setter) : juce::String();
                auto* pianoTrack = Backing::findTrackFor (*edit, Backing::keys);
                const bool soundOk = pianoTrack != nullptr && StudioEngine::getInstrumentId (*pianoTrack) == "upright" && bandClip (Backing::keys) == piano
                                  && piano->getSequence().getNotes().size() == pianoNotes && Backing::savedSettings (*edit).sound[Backing::keys] == "upright";
                std::cout << "  change the piano's sound to Upright: same notes, saved for next time" << (soundOk ? "  ok" : "  FAILED") << std::endl;

                // Make the band again: the piano keeps Upright, the bass stays simple
                Backing::apply (*edit, key, 4.0, Backing::savedSettings (*edit), {}, setter);
                const bool remembered = StudioEngine::getInstrumentId (*Backing::findTrackFor (*edit, Backing::keys)) == "upright" && Backing::savedSettings (*edit).level[Backing::bass] == 0;
                std::cout << "  made again from the saved settings: Upright piano, simple bass" << (remembered ? "  ok" : "  FAILED") << std::endl;

                // Remove the organ
                const auto r4 = Backing::handleClipMenu (904, 900, *bandClip (Backing::organ), key, 4.0, setter);
                const bool removedOk = bandClip (Backing::organ) == nullptr && ! Backing::savedSettings (*edit).players[Backing::organ] && bandClip (Backing::guitar) != nullptr;
                std::cout << "  right-click the organ, \"Remove this player\": " << r4 << (removedOk ? "  ok" : "  FAILED") << std::endl;
                std::cout << "  reports: " << r2 << " | " << r3 << std::endl;
            }
        }

        //======================================================================
        //  Plan Step 21: African percussion and the groove pack
        //======================================================================
        void africanTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "african groove pack:" << std::endl;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            auto load = [&] (const juce::File& f, double& sr)
            {
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                juce::AudioBuffer<float> b (2, rd != nullptr ? (int) rd->lengthInSamples : 0);
                if (rd != nullptr) rd->read (&b, 0, b.getNumSamples(), 0, true, true);
                sr = rd != nullptr ? rd->sampleRate : 44100.0;
                return b;
            };
            auto rmsDb = [] (const juce::AudioBuffer<float>& b, double sr, double from, double to)
            {
                double e = 1.0e-12; int n = 0;
                for (int i = (int) (from * sr); i < (int) (to * sr) && i < b.getNumSamples(); ++i, ++n) e += b.getSample (0, i) * b.getSample (0, i);
                return juce::Decibels::gainToDecibels ((float) std::sqrt (e / juce::jmax (1, n)));
            };
            // Strongest frequency between 'from' and 'to' seconds (in Hz), searched in [lo, hi]
            auto pitchHz = [] (const juce::AudioBuffer<float>& b, double sr, double from, double to, double lo, double hi)
            {
                double best = 0.0, bestF = 0.0;
                const int i0 = (int) (from * sr), i1 = juce::jmin (b.getNumSamples(), (int) (to * sr));
                for (double f = lo; f <= hi; f *= 1.002)
                {
                    double re = 0.0, im = 0.0;
                    for (int i = i0; i < i1; ++i)
                    {
                        const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (i - i0) / juce::jmax (1, i1 - i0));
                        re += b.getSample (0, i) * w * std::cos (2.0 * juce::MathConstants<double>::pi * f * i / sr);
                        im += b.getSample (0, i) * w * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / sr);
                    }
                    const auto m = re * re + im * im;
                    if (m > best) { best = m; bestF = f; }
                }
                return bestF;
            };

            // 1. Every percussion sound: heard, not too loud, dies away
            {
                int bad = 0;
                const auto out = folder.getChildFile ("percussion_all.wav");
                const auto& list = Percussion::sounds();
                render (engine, out, PercussionPlugin::xmlTypeName, [] (te::Plugin&) {},
                        [&] (te::MidiList& seq)
                        {
                            for (size_t i = 0; i < list.size(); ++i)          // one sound per 1.5 beats (1 s at 90 BPM)
                                seq.addNote (list[i].note, te::BeatPosition::fromBeats (i * 1.5), te::BeatDuration::fromBeats (0.2), 110, 0, nullptr);
                        }, (double) list.size() * 1.0 + 1.0);
                double sr = 44100.0;
                const auto b = load (out, sr);
                bool finite = true;
                for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (0, i)) && std::isfinite (b.getSample (1, i));
                for (size_t i = 0; i < list.size(); ++i)
                {
                    const double t = (double) i;
                    const auto hit = rmsDb (b, sr, t, t + 0.05), tail = rmsDb (b, sr, t + 0.9, t + 0.99);
                    juce::Range<float> range = b.findMinMax (0, (int) (t * sr), juce::jmin ((int) sr, b.getNumSamples() - (int) (t * sr)));
                    const auto peak = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));
                    if (hit < -36.0f || hit - tail < 12.0f || peak >= 0.9f)
                    {
                        ++bad;
                        std::cout << "  " << list[i].name << ": hit " << juce::String (hit, 1) << " dB, tail " << juce::String (tail, 1) << " dB, peak " << peak << "  FAILED" << std::endl;
                    }
                }
                std::cout << "  percussion sounds: " << list.size() << " heard and dying away" << (finite && bad == 0 ? "  ok" : "  FAILED") << std::endl;

                // Conga open around 330 Hz; the talking drum really rises and falls
                auto indexOf = [&] (int note) { for (size_t i = 0; i < list.size(); ++i) if (list[i].note == note) return (double) i; return 0.0; };
                const auto conga = pitchHz (b, sr, indexOf (Percussion::congaOpen) + 0.03, indexOf (Percussion::congaOpen) + 0.2, 200, 500);
                const auto riseA = pitchHz (b, sr, indexOf (Percussion::talkRise) + 0.0, indexOf (Percussion::talkRise) + 0.05, 120, 400);
                const auto riseB = pitchHz (b, sr, indexOf (Percussion::talkRise) + 0.25, indexOf (Percussion::talkRise) + 0.4, 120, 400);
                const auto fallA = pitchHz (b, sr, indexOf (Percussion::talkFall) + 0.0, indexOf (Percussion::talkFall) + 0.05, 120, 400);
                const auto fallB = pitchHz (b, sr, indexOf (Percussion::talkFall) + 0.25, indexOf (Percussion::talkFall) + 0.4, 120, 400);
                std::cout << "  conga " << juce::roundToInt (conga) << " Hz; talking drum rises " << juce::roundToInt (riseA) << " > " << juce::roundToInt (riseB)
                          << " Hz, falls " << juce::roundToInt (fallA) << " > " << juce::roundToInt (fallB) << " Hz"
                          << (std::abs (conga - 330.0) < 15.0 && riseB > riseA * 1.2 && fallB < fallA / 1.2 ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. The balafon is in tune
            {
                const auto out = folder.getChildFile ("balafon.wav");
                const int notes[] = { 55, 60, 67, 72 };
                render (engine, out, PercussionPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<PercussionPlugin&> (p).mode = 1; },
                        [&] (te::MidiList& seq) { for (int i = 0; i < 4; ++i) seq.addNote (notes[i], te::BeatPosition::fromBeats (i * 1.5), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr); }, 5.0);
                double sr = 44100.0;
                const auto b = load (out, sr);
                double worst = 0.0;
                for (int i = 0; i < 4; ++i)
                {
                    const double want = 440.0 * std::pow (2.0, (notes[i] - 69) / 12.0);
                    const auto f = pitchHz (b, sr, i + 0.02, i + 0.3, want * 0.8, want * 1.2);
                    worst = std::max (worst, std::abs (1200.0 * std::log2 (f / want)));
                }
                std::cout << "  balafon: 4 notes, worst " << juce::roundToInt (worst) << " cents" << (worst < 10.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. The Drum Kit plays the percussion notes it has no sample for
            {
                const auto out = folder.getChildFile ("kit_with_percussion.wav");
                render (engine, out, SamplerPlugin::xmlTypeName,
                        [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "drums"; },
                        [] (te::MidiList& seq)
                        {
                            seq.addNote (Percussion::congaOpen, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (0.3), 110, 0, nullptr);
                            seq.addNote (Percussion::shaker, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (0.3), 110, 0, nullptr);
                        }, 3.0);
                double sr = 44100.0;
                const auto b = load (out, sr);
                const auto conga = rmsDb (b, sr, 0.0, 0.1), shaker = rmsDb (b, sr, 1.0, 1.08), between = rmsDb (b, sr, 0.85, 0.95);
                const auto f = pitchHz (b, sr, 0.03, 0.2, 200, 500);
                std::cout << "  drum kit plays congas and shakers: conga " << juce::String (conga, 1) << " dB (" << juce::roundToInt (f) << " Hz), shaker "
                          << juce::String (shaker, 1) << " dB" << (conga > -36.0f && shaker > -40.0f && between < conga - 20.0f && std::abs (f - 330.0) < 15.0 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3b. Every row of the drum grid makes a sound, even before the Drum Kit pack is downloaded
            {
                const int rows[] = { 49, 51, 53, 46, 42, 44, 50, 47, 45, 43, 38, 37, 39, 36 };
                const auto out = folder.getChildFile ("kit_every_row.wav");
                render (engine, out, SamplerPlugin::xmlTypeName,
                        [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "drums"; },
                        [&] (te::MidiList& seq)
                        {
                            for (int i = 0; i < 14; ++i)          // one hit per 1.5 beats (1 s at 90 BPM)
                                seq.addNote (rows[i], te::BeatPosition::fromBeats (i * 1.5), te::BeatDuration::fromBeats (0.2), 110, 0, nullptr);
                        }, 15.0);
                double sr = 44100.0;
                const auto b = load (out, sr);
                juce::StringArray silent;
                float quietest = 0.0f;
                for (int i = 0; i < 14; ++i)
                {
                    const auto hit = rmsDb (b, sr, i, i + 0.08);
                    quietest = juce::jmin (quietest, hit);
                    if (hit < -42.0f) silent.add (juce::String (rows[i]));
                }
                std::cout << "  every drum-grid row sounds (kick, snare, toms, hi-hats, cymbals): quietest " << juce::String (quietest, 1) << " dB"
                          << (silent.isEmpty() ? juce::String() : ", silent: " + silent.joinIntoString (" ")) << (silent.isEmpty() ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. The groove pack: every groove has whole bars, the African ones use the percussion
            {
                int bad = 0, african = 0, cameroon = 0;
                for (auto& g : Grooves::all())
                {
                    const bool whole = Grooves::numSteps (g) == g.numerator * g.stepsPerBeat;
                    for (auto& l : g.lanes)
                        if ((int) std::strlen (l.steps) != Grooves::numSteps (g)) ++bad;
                    if (! whole) { ++bad; std::cout << "  groove " << g.name << ": not one bar  FAILED" << std::endl; }
                    const juce::String cat (g.category);
                    if (cat == "Cameroon" || cat == "West Africa" || cat == "Central Africa")
                    {
                        ++african;
                        if (cat == "Cameroon") ++cameroon;
                        if (! Grooves::usesPercussion (g) && cat != "Cameroon") { ++bad; std::cout << "  " << g.name << ": no percussion  FAILED" << std::endl; }
                    }
                }
                std::cout << "  groove pack: " << Grooves::all().size() << " grooves, " << african << " African (" << cameroon << " from Cameroon)"
                          << (bad == 0 && cameroon >= 7 && african >= 14 ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. A band style from home: fills use djembe and talking drum
            {
                int si = -1;
                for (int i = 0; i < (int) Backing::styles().size(); ++i)
                    if (juce::String (Backing::styles()[(size_t) i].name) == "Assiko praise") si = i;
                Theory::Key key;
                std::vector<ChordTrack::Event> ev;
                for (int i = 0; i < 8; ++i) { ChordTrack::Event e; e.chord.root = (i % 2) * 7; e.start = i * 4.0; e.length = 4.0; ev.push_back (e); }
                Backing::Settings s;
                s.style = si;
                s.humanise = 0.0f;
                const auto parts = Backing::arrange (ev, { { 0.0, 16.0, "Verse" }, { 16.0, 32.0, "Chorus" } }, key, 4.0, s);
                bool talking = false, bottle = false;
                for (auto& p : parts)
                    if (p.player == Backing::drums)
                        for (auto& n : p.notes)
                        {
                            if (n.start >= 14.0 && n.start < 16.0 && (n.pitch == 78 || n.pitch == 79)) talking = true;
                            if (n.pitch == Percussion::claves) bottle = true;
                        }
                int african = 0;
                for (auto& st : Backing::styles())
                    if (Grooves::find (st.groove) != nullptr && Grooves::usesPercussion (*Grooves::find (st.groove))) ++african;
                std::cout << "  band styles from home: " << african << " with African percussion; Assiko plays the bottle " << (bottle ? "yes" : "no")
                          << ", talking drum fill " << (talking ? "yes" : "no") << (si >= 0 && african >= 10 && talking && bottle ? "  ok" : "  FAILED") << std::endl;
            }
        }


        //======================================================================
        //  Plan Step 22: chord detection, stems and help
        //======================================================================
        void step22Tests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "chords, stems and help:" << std::endl;
            const double sr = 44100.0, bpm = 100.0, beatSec = 60.0 / bpm;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            auto writeWav = [] (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
            {
                f.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, rate, (int) (b.getNumChannels()), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            };
            // A piano-like note (harmonics, decaying) added into a buffer
            auto addNote = [&] (juce::AudioBuffer<float>& b, int midi, double start, double length, float level, float pan)
            {
                const double f0 = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
                const int s0 = (int) (start * sr), len = (int) (length * sr);
                for (int i = 0; i < len && s0 + i < b.getNumSamples(); ++i)
                {
                    const double t = i / sr;
                    double v = 0.0;
                    for (int h = 1; h <= 8 && f0 * h < 8000.0; ++h) v += std::sin (2.0 * juce::MathConstants<double>::pi * f0 * h * t) / (h * h * 0.7 + 0.3);
                    const double env = std::min (1.0, t / 0.005) * std::exp (-t * 1.2) * std::min (1.0, (length - t) / 0.03);
                    b.addSample (0, s0 + i, (float) (v * env * level * (1.0f - pan) ));
                    if (b.getNumChannels() > 1) b.addSample (1, s0 + i, (float) (v * env * level * (1.0f + pan)));
                }
            };

            // 1. Chords from a recording: C Am F G | C/E F G C7 | F Fm C G7 | C (key of C), 2 bars each... one bar each, 100 BPM
            struct Want { int root; const char* quality; int bass; };
            const Want prog[] = { { 0, "", -1 }, { 9, "m", -1 }, { 5, "", -1 }, { 7, "", -1 }, { 0, "", 4 }, { 5, "", -1 }, { 7, "", -1 }, { 0, "7", -1 },
                                  { 5, "", -1 }, { 5, "m", -1 }, { 0, "", -1 }, { 7, "7", -1 }, { 0, "", -1 } };
            const int bars = (int) std::size (prog);
            const auto src = folder.getChildFile ("chords_song.wav");
            {
                juce::AudioBuffer<float> b (2, (int) ((bars * 4 + 1) * beatSec * sr));
                b.clear();
                for (int k = 0; k < bars; ++k)
                {
                    const auto& w = prog[k];
                    std::vector<int> iv;
                    for (auto i : Theory::findQuality (w.quality).intervals) iv.push_back (i);
                    const double t0 = k * 4 * beatSec;
                    // Piano: the chord on beats 1 and 3 (a gospel-ish voicing around middle C)
                    for (int beat : { 0, 2 })
                        for (auto i : iv)
                        {
                            int note = 60 + ((w.root + i) % 12);
                            if (note > 67) note -= 12;
                            addNote (b, note, t0 + beat * beatSec, 2 * beatSec, 0.05f, 0.0f);
                        }
                    // Bass: root (or slash bass) on 1, fifth on 3
                    const int bassPc = w.bass >= 0 ? w.bass : w.root;
                    addNote (b, 36 + bassPc, t0, 2 * beatSec, 0.12f, 0.0f);
                    addNote (b, 36 + ((w.root + 7) % 12), t0 + 2 * beatSec, 2 * beatSec, 0.1f, 0.0f);
                }
                // A hi-hat on every eighth, for the tempo guess
                juce::Random rng (3);
                for (int e = 0; e < bars * 8; ++e)
                    for (int i = 0; i < (int) (0.03 * sr); ++i)
                    {
                        const int at = (int) (e * beatSec / 2.0 * sr) + i;
                        if (at >= b.getNumSamples()) break;
                        const float v = (rng.nextFloat() * 2.0f - 1.0f) * 0.08f * std::exp (-(float) i / (float) (0.006 * sr)) * (e % 2 == 0 ? 1.0f : 0.6f);
                        b.addSample (0, at, v); b.addSample (1, at, v);
                    }
                writeWav (src, b, sr);
            }

            auto editFile = folder.getChildFile ("chords.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->tempoSequence.getTempos()[0]->setBpm (bpm);
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (2);
            auto* track = te::getAudioTracks (*edit)[0];
            const auto lenSec = bars * 4 * beatSec;
            auto clip = track->insertWaveClip ("song", src, { { te::TimePosition(), te::TimePosition::fromSeconds (lenSec) }, {} }, false);

            const auto r = ChordDetect::detect (*clip, 4.0);
            Theory::Key c;
            int right = 0, total = 0;
            juce::StringArray got;
            for (int k = 0; k < bars; ++k)
            {
                for (int beat = 0; beat < 4; ++beat)
                {
                    const double at = k * 4 + beat + 0.5;
                    const ChordDetect::Detected* d = nullptr;
                    for (auto& x : r.chords) if (at >= x.start && at < x.start + x.length) d = &x;
                    ++total;
                    if (d != nullptr && d->rootPc == prog[k].root && d->quality == prog[k].quality && d->bassPc == prog[k].bass) ++right;
                }
            }
            for (auto& d : r.chords) got.add (ChordDetect::chordName (d, c));
            std::cout << "  recording: " << got.joinIntoString (" ") << (r.ok ? juce::String() : "  (" + r.problem + ")") << std::endl;
            std::cout << "  chords found: " << right << " of " << total << " beats right (" << juce::roundToInt (100.0 * right / total) << " %), key "
                      << Theory::noteName (r.key.tonic, true) << (r.key.minor ? " minor" : " major") << ", tempo about " << juce::String (r.tempoGuess, 1) << " BPM"
                      << (right >= total * 85 / 100 && r.key.tonic == 0 && ! r.key.minor && std::abs (r.tempoGuess - bpm) < 2.0 ? "  ok" : "  FAILED") << std::endl;

            // In another song key (Ab): the chord track stores numbers relative to the key, names stay right
            Theory::Key ab = Theory::keyFromSong (8, false, "Ab major");
            const auto n = ChordDetect::writeToChordTrack (*edit, r, ab);
            const auto events = ChordTrack::getEvents (*edit);
            bool namesOk = n == (int) events.size() && n > 0;
            for (size_t i = 0; i < events.size() && namesOk; ++i)
                namesOk = Theory::nameLabel (events[i].chord, ab) == ChordDetect::chordName (r.chords[i], ab);
            std::cout << "  on the Chord Track: " << n << " chords, first " << (events.empty() ? juce::String() : Theory::nameLabel (events[0].chord, ab))
                      << " = number " << (events.empty() ? juce::String() : Theory::numberLabel (events[0].chord)) << " in Ab" << (namesOk ? "  ok" : "  FAILED") << std::endl;

            // 2. From a MIDI clip (exact notes): every chord right
            {
                auto* mt = te::getAudioTracks (*edit)[1];
                auto mc = mt->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (lenSec)), nullptr);
                for (int k = 0; k < bars; ++k)
                {
                    for (auto i : Theory::findQuality (prog[k].quality).intervals)
                        mc->getSequence().addNote (60 + (prog[k].root + i) % 12, te::BeatPosition::fromBeats (k * 4.0), te::BeatDuration::fromBeats (3.9), 90, 0, nullptr);
                    mc->getSequence().addNote (36 + (prog[k].bass >= 0 ? prog[k].bass : prog[k].root), te::BeatPosition::fromBeats (k * 4.0), te::BeatDuration::fromBeats (3.9), 90, 0, nullptr);
                }
                const auto rm = ChordDetect::detect (*mc, 4.0);
                int ok = 0;
                for (int k = 0; k < bars; ++k)
                    for (auto& d : rm.chords)
                        if (d.start <= k * 4 + 0.5 && d.start + d.length > k * 4 + 0.5
                            && d.rootPc == prog[k].root && d.quality == prog[k].quality && d.bassPc == prog[k].bass) ++ok;
                juce::StringArray mnames;
                for (auto& d : rm.chords) mnames.add (juce::String (d.start) + ":" + ChordDetect::chordName (d, c));
                std::cout << "  midi: " << mnames.joinIntoString (" ") << std::endl;
                std::cout << "  from a MIDI clip: " << ok << " of " << bars << " chords right" << (ok == bars ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Stems: a mix of voice (middle), drums, bass and keys (wide) split back
            {
                const double secs = 8.0;
                const int len = (int) (secs * sr);
                juce::AudioBuffer<float> voice (2, len), drums (2, len), bassB (2, len), keys (2, len);
                for (auto* b : { &voice, &drums, &bassB, &keys }) b->clear();
                // Voice: a sung line in the middle, with vibrato
                {
                    double phase = 0.0;
                    const int melody[] = { 67, 69, 71, 72, 71, 69, 67, 64 };
                    for (int i = 0; i < len; ++i)
                    {
                        const double t = i / sr;
                        const int idx = juce::jmin (7, (int) t);
                        const double f = 440.0 * std::pow (2.0, (melody[idx] - 69) / 12.0) * std::pow (2.0, 0.25 / 12.0 * std::sin (2 * juce::MathConstants<double>::pi * 5.5 * t));
                        phase += 2 * juce::MathConstants<double>::pi * f / sr;
                        double v = 0;
                        for (int h = 1; h <= 10; ++h) v += std::sin (phase * h) * (h == 2 || h == 3 ? 0.8 : 1.0) / h;
                        const double tin = t - idx;
                        const float env = (float) (std::min (1.0, tin / 0.05) * std::min (1.0, (1.0 - tin) / 0.08));
                        voice.setSample (0, i, (float) v * 0.12f * env);
                        voice.setSample (1, i, (float) v * 0.12f * env);
                    }
                }
                // Drums: kick and snare-like hits
                {
                    juce::Random rng (5);
                    for (int hit = 0; hit < (int) (secs / 0.3); ++hit)
                    {
                        const int s0 = (int) (hit * 0.3 * sr);
                        const bool kickHit = hit % 2 == 0;
                        for (int i = 0; i < (int) (0.15 * sr) && s0 + i < len; ++i)
                        {
                            const double t = i / sr;
                            const float v = kickHit ? (float) (std::sin (2 * juce::MathConstants<double>::pi * (60 + 80 * std::exp (-t * 30)) * t) * std::exp (-t * 25) * 0.5)
                                                    : (rng.nextFloat() * 2 - 1) * (float) std::exp (-t * 40) * 0.3f;
                            drums.addSample (0, s0 + i, v); drums.addSample (1, s0 + i, v);
                        }
                    }
                }
                // Bass: long low notes
                for (int i = 0; i < len; ++i)
                {
                    const double t = i / sr;
                    const double f = ((int) (t / 2.0) % 2 == 0) ? 55.0 : 73.4;
                    const float v = (float) (std::sin (2 * juce::MathConstants<double>::pi * f * t) * 0.3 + std::sin (4 * juce::MathConstants<double>::pi * f * t) * 0.08);
                    bassB.setSample (0, i, v); bassB.setSample (1, i, v);
                }
                // Keys: chords spread wide (left and right different)
                for (int k = 0; k < 4; ++k)
                {
                    addNote (keys, 64, k * 2.0, 2.0, 0.05f, -0.8f);
                    addNote (keys, 67, k * 2.0, 2.0, 0.05f, 0.8f);
                    addNote (keys, 72, k * 2.0, 2.0, 0.04f, -0.6f);
                }
                juce::AudioBuffer<float> mix (2, len);
                mix.clear();
                for (auto* b : { &voice, &drums, &bassB, &keys })
                    for (int ch = 0; ch < 2; ++ch) mix.addFrom (ch, 0, *b, ch, 0, len);
                const auto mixFile = folder.getChildFile ("stems_mix.wav");
                writeWav (mixFile, mix, sr);

                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                const auto res = Stems::separate (mixFile, Stems::folderFor (mixFile));
                const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
                std::array<juce::AudioBuffer<float>, Stems::numStems> stems;
                bool loaded = res.ok;
                for (int s = 0; s < Stems::numStems && loaded; ++s)
                {
                    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (res.files[(size_t) s]));
                    loaded = rd != nullptr && rd->lengthInSamples == len;
                    if (loaded) { stems[(size_t) s].setSize (2, len); rd->read (&stems[(size_t) s], 0, len, 0, true, true); }
                }
                // The four add up to the mix
                double err = 0.0, ref = 1.0e-12;
                if (loaded)
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < len; ++i)
                        {
                            float sum = 0;
                            for (auto& st : stems) sum += st.getSample (ch, i);
                            err += (sum - mix.getSample (ch, i)) * (sum - mix.getSample (ch, i));
                            ref += mix.getSample (ch, i) * mix.getSample (ch, i);
                        }
                const auto nullDb = 10.0 * std::log10 (err / ref + 1.0e-30);
                // How much of each stem is its own part: correlation with the true part
                auto corr = [&] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
                {
                    double cross = 0, aa = 1.0e-12, bb = 1.0e-12;
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < len; ++i) { cross += a.getSample (ch, i) * b.getSample (ch, i); aa += a.getSample (ch, i) * a.getSample (ch, i); bb += b.getSample (ch, i) * b.getSample (ch, i); }
                    return cross / std::sqrt (aa * bb);
                };
                const double cv = loaded ? corr (stems[Stems::voice], voice) : 0, cd = loaded ? corr (stems[Stems::drums], drums) : 0,
                             cb = loaded ? corr (stems[Stems::bass], bassB) : 0, co = loaded ? corr (stems[Stems::other], keys) : 0;
                std::cout << "  stems: add up to the mix within " << juce::roundToInt (nullDb) << " dB; likeness to the real part: voice " << juce::String (cv, 2)
                          << ", drums " << juce::String (cd, 2) << ", bass " << juce::String (cb, 2) << ", other " << juce::String (co, 2)
                          << "; " << juce::String (secs * 1000.0 / ms, 1) << "x real time"
                          << (loaded && nullDb < -60.0 && cv > 0.7 && cd > 0.6 && cb > 0.9 && co > 0.5 ? "  ok" : "  FAILED") << std::endl;

                // On tracks under the clip; the original muted; again = same tracks
                auto* t3 = te::getAudioTracks (*edit)[0];
                auto mixClip = t3->insertWaveClip ("mix", mixFile, { { te::TimePosition::fromSeconds (100.0), te::TimePosition::fromSeconds (108.0) }, {} }, false);
                Stems::placeStems (*mixClip, res, true);
                Stems::placeStems (*mixClip, res, true);
                juce::StringArray names;
                for (auto* t : te::getAudioTracks (*edit)) names.add (t->getName());
                std::cout << "  stem tracks: " << names.joinIntoString (", ") << (t3->isMuted (false) ? " (original muted)" : "")
                          << (Stems::findStemTracks (*mixClip).size() == 4 && t3->isMuted (false) && names[1] == "Voice (stem)" ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Help: questions in everyday words (and French) find the right answer
            {
                struct Q { const char* question; const char* expect; };
                const Q qs[] = {
                    { "how do I record my voice", "record my voice" },
                    { "comment enregistrer ma voix", "record my voice" },
                    { "makossa", "makossa" },
                    { "find the chords of a song", "find the chords" },
                    { "accords", "chords" },
                    { "my voice is out of tune", "in tune" },
                    { "remove the vocals karaoke", "stems" },
                    { "distrokid", "DistroKid" },
                    { "there is a delay when I sing", "latency" },
                    { "backing band", "backing band" },
                    { "mp3", "MP3" },
                    { "talking drum", "talking drum" },
                };
                int ok = 0;
                for (auto& q : qs)
                {
                    const auto res = Help::search (q.question);
                    const bool hit = ! res.empty() && Help::topics()[(size_t) res[0]].question.containsIgnoreCase (q.expect);
                    if (hit) ++ok; else std::cout << "  help \"" << q.question << "\" gave: " << (res.empty() ? juce::String ("nothing") : Help::topics()[(size_t) res[0]].question) << std::endl;
                }
                std::cout << "  help: " << Help::topics().size() << " answers; " << ok << " of " << (int) std::size (qs) << " questions found the right one"
                          << (ok == (int) std::size (qs) ? "  ok" : "  FAILED") << std::endl;
            }
        }


        //======================================================================
        //  Plan Step 23: recordings follow tempo changes
        //======================================================================
        void tempoFollowTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "recordings and tempo changes:" << std::endl;
            const double sr = 44100.0;
            const auto src = folder.getChildFile ("tempo_take.wav");
            {
                juce::AudioBuffer<float> b (1, (int) (6.0 * sr));
                b.clear();
                for (double t : { 1.0, 2.0, 3.0, 4.0, 5.0 })                    // a sharp hit every second
                    for (int i = 0; i < 400; ++i)
                        b.setSample (0, (int) (t * sr) + i, (float) (0.8 * std::exp (-i / 60.0) * std::sin (i * 0.3)));
                src.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (src, sr, (int) (1), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            auto hits = [&] (const juce::File& f)
            {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                std::vector<double> out;
                if (rd == nullptr) return out;
                juce::AudioBuffer<float> b (1, (int) rd->lengthInSamples);
                rd->read (&b, 0, b.getNumSamples(), 0, true, false);
                float level = 0.0f;
                int last = -100000;
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    level = std::max (std::abs (b.getSample (0, i)), level * 0.999f);
                    if (level > 0.3f && i - last > (int) (0.3 * sr)) { out.push_back (i / sr); last = i; }
                }
                return out;
            };
            auto lengthOf = [&] (const juce::File& f)
            {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                return rd != nullptr ? rd->lengthInSamples / rd->sampleRate : 0.0;
            };

            auto editFile = folder.getChildFile ("tempo.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->tempoSequence.getTempos()[0]->setBpm (80.0);
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (2);
            auto take = te::getAudioTracks (*edit)[0]->insertWaveClip ("take", src, { { te::TimePosition::fromSeconds (24.0), te::TimePosition::fromSeconds (29.0) },
                                                                                         te::TimeDuration::fromSeconds (1.0) }, false);
            auto midi = te::getAudioTracks (*edit)[1]->insertMIDIClip (te::TimeRange (te::TimePosition::fromSeconds (24.0), te::TimePosition::fromSeconds (30.0)), nullptr);
            TempoFollow::setMode (*edit, TempoFollow::Mode::stretch);

            auto change = [&] (double bpm)
            {
                TempoFollow::prepareForChange (*edit);
                TempoFollow::setTempoKeepingRecordings (*edit, bpm);
            };
            auto pos = [&] { return take->getPosition(); };
            auto near = [] (double a, double b, double tol = 0.002) { return std::abs (a - b) <= tol; };

            // 80 -> 100 BPM: in between nothing drifts, then the take is stretched to 0.8 of its length
            change (100.0);
            const bool held = near (pos().getStart().inSeconds(), 24.0) && TempoFollow::numWaiting (*edit) == 1 && near (midi->getPosition().getStart().inSeconds(), 19.2);
            const auto made = TempoFollow::refreshNow (*edit);
            const auto file100 = take->getOriginalFile();
            const auto h = hits (file100);
            double worst = 0.0;
            for (size_t i = 0; i < 5 && i < h.size(); ++i) worst = std::max (worst, std::abs (h[i] - (i + 1) * 0.8));
            const bool ok100 = made == 1 && file100 != src && near (pos().getStart().inSeconds(), 19.2) && near (pos().getLength().inSeconds(), 4.0)
                               && near (pos().getOffset().inSeconds(), 0.8) && near (lengthOf (file100), 4.8, 0.01) && h.size() == 5 && worst < 0.005
                               && TempoFollow::numWaiting (*edit) == 0;
            std::cout << "  80 to 100 BPM: kept in place until stretched " << (held ? "yes" : "no") << "; now starts " << juce::String (pos().getStart().inSeconds(), 3)
                      << " s, " << juce::String (pos().getLength().inSeconds(), 3) << " s long, hits within " << juce::roundToInt (worst * 1000.0) << " ms of the beat"
                      << (held && ok100 ? "  ok" : "  FAILED") << std::endl;

            // On the beat with the MIDI: the take's first hit (1 s into the original = beat 33.33 at 80) is still on that beat
            const auto hitTime = pos().getStart().inSeconds() + (h.size() > 1 ? h[1] : 0.0) - pos().getOffset().inSeconds();
            const auto hitBeat = edit->tempoSequence.toBeats (te::TimePosition::fromSeconds (hitTime)).inBeats();
            // (the clip starts 1 s into the take, at 24 s = beat 32; the hit 2 s into the take plays at 25 s = beat 33.333)
            std::cout << "  the second hit stays on beat " << juce::String (hitBeat, 3) << " (want 33.333)" << (near (hitBeat, 33.333, 0.01) ? "  ok" : "  FAILED") << std::endl;

            // 100 -> 90 -> 95 quickly (no stretch in between), then the stretch: from the original, once
            change (90.0);
            change (95.0);
            TempoFollow::refreshNow (*edit);
            const bool ok95 = near (pos().getStart().inSeconds(), 24.0 * 80.0 / 95.0, 0.003) && near (pos().getLength().inSeconds(), 5.0 * 80.0 / 95.0, 0.003)
                              && near (lengthOf (take->getOriginalFile()), 6.0 * 80.0 / 95.0, 0.01);
            std::cout << "  100 to 90 to 95 BPM: starts " << juce::String (pos().getStart().inSeconds(), 3) << " s, "
                      << juce::String (pos().getLength().inSeconds(), 3) << " s long" << (ok95 ? "  ok" : "  FAILED") << std::endl;

            // Back to 80: the untouched original again
            change (80.0);
            TempoFollow::refreshNow (*edit);
            const bool back = take->getOriginalFile() == src && near (pos().getStart().inSeconds(), 24.0) && near (pos().getLength().inSeconds(), 5.0) && near (pos().getOffset().inSeconds(), 1.0);
            std::cout << "  back to 80 BPM: the original recording, at 24.000 s" << (back ? "  ok" : "  FAILED") << std::endl;

            // "Leave them": the take stays exactly where it is in time; the MIDI follows the beat
            TempoFollow::setMode (*edit, TempoFollow::Mode::keep);
            TempoFollow::setTempoKeepingRecordings (*edit, 120.0);
            TempoFollow::forget (*edit);
            TempoFollow::refreshNow (*edit);
            const bool kept = take->getOriginalFile() == src && near (pos().getStart().inSeconds(), 24.0) && near (pos().getLength().inSeconds(), 5.0)
                              && near (midi->getPosition().getStart().inSeconds(), 16.0);
            std::cout << "  \"leave them\" at 120 BPM: take still at " << juce::String (pos().getStart().inSeconds(), 3) << " s, MIDI moved to "
                      << juce::String (midi->getPosition().getStart().inSeconds(), 3) << " s" << (kept ? "  ok" : "  FAILED") << std::endl;

            // Loops that follow the tempo have their own way: not touched here
            take->setAutoTempo (true);
            const bool loopSkipped = ! TempoFollow::applies (*take);
            take->setAutoTempo (false);
            std::cout << "  tempo-following loops left alone: " << (loopSkipped ? "ok" : "FAILED") << std::endl;

            // A timing-corrected take, stretched, then "Remove timing correction": the uncorrected take, stretched
            {
                TempoFollow::setMode (*edit, TempoFollow::Mode::stretch);
                edit->tempoSequence.getTempos()[0]->setBpm (80.0);
                take->setPosition ({ { te::TimePosition::fromSeconds (24.0), te::TimePosition::fromSeconds (29.0) }, te::TimeDuration::fromSeconds (1.0) });
                Timing::Settings ts;
                ts.gridBeats = 0.5; ts.strength = 1.0f; ts.toleranceMs = 0.0;
                juce::String problem;
                const bool corrected = Timing::apply (*take, ts, problem);
                change (100.0);
                TempoFollow::refreshNow (*edit);
                const auto stretchedTimed = take->getOriginalFile();
                Timing::remove (*take);
                const bool waiting = TempoFollow::numWaiting (*edit) == 1;
                TempoFollow::refreshNow (*edit);
                const auto now = take->getOriginalFile();
                const bool ok = corrected && waiting && now != src && now != stretchedTimed && near (lengthOf (now), 4.8, 0.01)
                                && near (pos().getStart().inSeconds(), 19.2) && ! Timing::isCorrected (*take);
                std::cout << "  timing correction removed after a tempo change: the uncorrected take, stretched to 100 BPM"
                          << (ok ? "  ok" : "  FAILED") << (corrected ? juce::String() : "  (" + problem + ")") << std::endl;
            }

            // Stretched copies no clip uses are deleted when the song opens; the original never is
            TempoFollow::setMode (*edit, TempoFollow::Mode::stretch);
            const auto removed = TempoFollow::tidyUp (*edit);
            std::cout << "  tidy up: " << removed << " unused stretched copies deleted, original kept"
                      << (src.existsAsFile() && removed >= 1 ? "  ok" : "  FAILED") << std::endl;
        }


        //======================================================================
        //  Plan Step 24: background work listed, stopped and waited for
        //======================================================================
        void backgroundWorkTests (const juce::File& folder, bool alsoShutdown)
        {
            std::cout << "background work and closing:" << std::endl;
            auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

            // A long job is listed while it runs, and stops quickly when asked
            std::atomic<bool> finished { false }, sawStop { false };
            BackgroundWork::run ("Making the harmonies", [&] (const std::atomic<bool>& stop)
            {
                for (int i = 0; i < 500 && ! stop.load(); ++i) juce::Thread::sleep (10);
                sawStop = stop.load();
                finished = true;
            });
            pump (100);
            const auto busy = BackgroundWork::whatIsBusy();
            const auto t0 = juce::Time::getMillisecondCounter();
            BackgroundWork::stopAll();
            while (! finished && juce::Time::getMillisecondCounter() - t0 < 3000) pump (10);
            const auto stopMs = juce::Time::getMillisecondCounter() - t0;
            pump (50);
            std::cout << "  listed while working: \"" << busy.joinIntoString (", ") << "\", stopped in " << (int) stopMs << " ms, then idle "
                      << (BackgroundWork::isIdle() ? "yes" : "no")
                      << (busy.contains ("Making the harmonies") && sawStop && stopMs < 500 && BackgroundWork::isIdle() ? "  ok" : "  FAILED") << std::endl;

            // Quiet work (loading a reference song) is not asked about; tokens for exports and downloads are
            std::atomic<bool> quietDone { false };
            BackgroundWork::run ("Loading the reference song", [&] (const std::atomic<bool>& stop)
            {
                for (int i = 0; i < 30 && ! stop.load(); ++i) juce::Thread::sleep (10);
                quietDone = true;
            }, false);
            bool stopped = false;
            auto token = BackgroundWork::busy ("Exporting the song", [&] { stopped = true; });
            pump (50);
            const auto important = BackgroundWork::whatIsBusy (true), all = BackgroundWork::whatIsBusy (false);
            BackgroundWork::stopAll();
            token.reset();
            for (int i = 0; i < 100 && ! quietDone; ++i) pump (10);
            std::cout << "  asks about the export, not about loading a reference: "
                      << (important.contains ("Exporting the song") && ! important.contains ("Loading the reference song")
                          && all.contains ("Loading the reference song") && stopped ? "ok" : "FAILED") << std::endl;

            // Results come back on the message thread
            std::atomic<int> got { 0 };
            BackgroundWork::run ("Finding the chords", [&] (const std::atomic<bool>&) { BackgroundWork::onMessageThread ([&] { got = 42; }); }, false);
            for (int i = 0; i < 100 && got == 0; ++i) pump (10);
            std::cout << "  results come back to the studio: " << (got == 42 ? "ok" : "FAILED") << std::endl;

            if (! alsoShutdown)
                return;

            // Closing in the middle of splitting stems: waits, stops, no half-written file is left
            const auto src = folder.getChildFile ("stems_mix.wav");
            const auto out = folder.getChildFile ("ShutdownStems");
            out.deleteRecursively();
            std::atomic<bool> started { false };
            BackgroundWork::run ("Splitting into stems", [&] (const std::atomic<bool>& stop)
            {
                for (int round = 0; round < 50 && ! stop.load(); ++round)
                    Stems::separate (src, out, [&] (float) { started = true; return ! stop.load(); });
            });
            for (int i = 0; i < 300 && ! started; ++i) pump (10);
            const auto s0 = juce::Time::getMillisecondCounter();
            BackgroundWork::shutdown();
            const auto ms = juce::Time::getMillisecondCounter() - s0;
            bool lateCallRan = false;
            BackgroundWork::onMessageThread ([&] { lateCallRan = true; });
            BackgroundWork::run ("Too late", [&] (const std::atomic<bool>&) { lateCallRan = true; });
            pump (100);
            const auto parts = out.findChildFiles (juce::File::findFiles, true, "*.part").size();
            std::cout << "  closing while splitting stems: stopped and waited in " << (int) ms << " ms, " << parts
                      << " half-written files, nothing runs after closing" << (started && ms < 3000 && parts == 0 && ! lateCallRan ? "  ok" : "  FAILED") << std::endl;
        }








        //======================================================================
        //  Plan Step 34: a livelier band
        //======================================================================
        void livelyBandTests (te::Engine& engine)
        {
            std::cout << "livelier band:" << std::endl;
            Theory::Key key;                                                   // C major
            auto chord = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
            const Theory::Chord prog[] = { chord (0, ""), chord (5, ""), chord (7, ""), chord (9, "m") };
            std::vector<ChordTrack::Event> events;
            for (int i = 0; i < 32; ++i) { ChordTrack::Event e; e.chord = prog[i % 4]; e.start = i * 4.0; e.length = 4.0; events.push_back (e); }
            // Four sections of 8 bars
            std::vector<Backing::SectionSpan> sections { { 0.0, 32.0, "Verse 1" }, { 32.0, 64.0, "Chorus" }, { 64.0, 96.0, "Verse 2" }, { 96.0, 128.0, "Chorus" } };
            auto find = [] (const std::vector<Backing::Part>& parts, int player) -> const Backing::Part*
            {
                for (auto& p : parts) if (p.player == player) return &p;
                return nullptr;
            };
            auto count = [] (const Backing::Part* p, double from, double to, std::function<bool (const Backing::Note&)> what)
            {
                int c = 0;
                if (p != nullptr) for (auto& n : p->notes) if (n.start >= from && n.start < to && what (n)) ++c;
                return c;
            };
            auto meanVelocity = [] (const std::vector<Backing::Part>& parts, double from, double to)
            {
                double sum = 0.0; int c = 0;
                for (auto& p : parts) for (auto& n : p.notes) if (n.start >= from && n.start < to) { sum += n.velocity; ++c; }
                return c > 0 ? sum / c : 0.0;
            };
            auto any = [] (const Backing::Note&) { return true; };

            Backing::Settings s;
            s.humanise = 0.0f;
            const auto parts = Backing::arrange (events, sections, key, 4.0, s);
            Backing::Settings plain = s;
            plain.answer = plain.drumVariation = plain.growth = false;
            const auto plainParts = Backing::arrange (events, sections, key, 4.0, plain);

            // 0. The piano stays in its middle over a long song (it used to climb an octave every 8 bars)
            {
                int lo = 200, hi = 0;
                for (auto* pp : { &parts, &plainParts })
                    if (auto* k0 = find (*pp, Backing::keys))
                        for (auto& n : k0->notes)
                            if (n.start >= 96 && n.start < 124) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
                int hi1 = 0;
                if (auto* k0 = find (plainParts, Backing::keys))
                    for (auto& n : k0->notes) if (n.start < 28) hi1 = juce::jmax (hi1, n.pitch);
                const bool ok = hi <= 96 && hi1 >= 70 && lo >= 30;
                std::cout << "  the piano stays in the middle of the keyboard: last chorus " << lo << "-" << hi << ", first verse up to " << hi1
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }
            // 1. The song grows
            {
                const auto* g = find (parts, Backing::guitar);
                const auto* o = find (parts, Backing::organ);
                const auto* k = find (parts, Backing::keys);
                const int gV1 = count (g, 0, 30, any) + count (o, 0, 30, any), gV2 = count (g, 64, 94, any) + count (o, 64, 94, any);
                const auto v1 = meanVelocity (parts, 32, 62), v2 = meanVelocity (parts, 96, 126);
                int highest1 = 0, highest2 = 0;
                if (k != nullptr) for (auto& n : k->notes)
                {
                    if (n.start >= 32 && n.start < 62) highest1 = juce::jmax (highest1, n.pitch);
                    if (n.start >= 96 && n.start < 126) highest2 = juce::jmax (highest2, n.pitch);
                }
                const bool ok = gV1 == 0 && gV2 > 10 && v2 > v1 + 4.0 && highest2 >= highest1 + 5;
                std::cout << "  the song grows: guitar+organ notes verse 1 " << gV1 << " / verse 2 " << gV2 << ", choruses "
                          << juce::String (v1, 0) << " -> " << juce::String (v2, 0) << " loudness, piano reaches " << highest1 << " -> " << highest2
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Drum variety
            {
                const auto* d = find (parts, Backing::drums);
                bool crashes = true;
                for (double at : { 32.0, 64.0, 96.0 })
                    crashes = crashes && count (d, at - 0.01, at + 0.05, [] (const Backing::Note& n) { return n.pitch == 49; }) > 0;
                const int open = count (d, 0, 128, [] (const Backing::Note& n) { return n.pitch == 46; });
                auto ghost = [] (const Backing::Note& n) { return n.pitch == 38 && n.velocity < 45; };
                const auto* d0 = find (plainParts, Backing::drums);
                const int ghostChorus = count (d, 32, 64, ghost) + count (d, 96, 128, ghost) - count (d0, 32, 64, ghost) - count (d0, 96, 128, ghost),
                          ghostVerse  = count (d, 0, 32, ghost) + count (d, 64, 96, ghost) - count (d0, 0, 32, ghost) - count (d0, 64, 96, ghost);
                const bool ok = crashes && open >= 4 && ghostChorus > 0 && ghostVerse == 0;
                std::cout << "  drum variety: crash on every new section, " << open << " open hi-hats at phrase ends, ghost notes added chorus "
                          << ghostChorus << " / verse " << ghostVerse << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Answers at the ends of 4-bar phrases (no singer yet): a pentatonic run ending on a chord note
            {
                const auto windows = Backing::answerWindows ({}, sections, 0.0, 124.0, 4.0);
                const auto* k = find (parts, Backing::keys);
                const auto [ws, we] = windows.empty() ? std::pair<double, double> { 0.0, 0.0 } : windows.front();
                std::vector<int> run;
                if (k != nullptr) for (auto& n : k->notes) if (n.start >= ws - 1.0e-6 && n.start < we) run.push_back (n.pitch);
                bool penta = ! run.empty();
                for (auto pch : run) { const int pc = ((pch % 12) + 12) % 12; penta = penta && (pc == 0 || pc == 2 || pc == 4 || pc == 7 || pc == 9); }
                const int lastPc = run.empty() ? -1 : run.back() % 12;
                const bool chordNote = lastPc == 9 || lastPc == 0 || lastPc == 4;     // the chord there is A minor
                const bool ok = windows.size() == 4 && std::abs (ws - 14.5) < 1.0e-6 && run.size() >= 4 && penta && chordNote;
                std::cout << "  answers without a singer: " << windows.size() << " phrase ends, piano plays " << (int) run.size()
                          << " pentatonic notes at beat " << ws << ", ending on a chord note" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. Answers where the singer rests, and nowhere else
            {
                Backing::Settings sung = s;
                sung.singing = { { 0.0, 5.5 }, { 8.0, 13.5 }, { 16.0, 31.0 } };     // rests at 5.5-8 and 13.5-16
                const auto windows = Backing::answerWindows (sung.singing, sections, 0.0, 124.0, 4.0);
                const auto withSinger = Backing::arrange (events, sections, key, 4.0, sung);
                const auto* k = find (withSinger, Backing::keys);
                const auto* k0 = find (parts, Backing::keys);
                const int inRest = count (k, 5.5, 7.8, [] (const Backing::Note& n) { return n.pitch >= 70; });
                const bool ok = windows.size() == 2 && std::abs (windows[0].first - 5.5) < 1.0e-6 && std::abs (windows[0].second - 7.5) < 1.0e-6
                             && inRest >= 4 && count (k, 1.0, 5.0, any) == count (k0, 1.0, 5.0, any);
                std::cout << "  answers where the singer rests: " << windows.size() << " rests found (first at beat " << (windows.empty() ? 0.0 : windows[0].first)
                          << "), piano answers there with " << inRest << " notes, untouched while singing" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Finding the singer: a MIDI melody on a track called "Melody"
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                edit->ensureNumberOfAudioTracks (2);
                auto tracks = te::getAudioTracks (*edit);
                tracks[1]->setName ("Melody");
                const auto range = te::TimeRange (te::TimePosition(), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)));
                if (auto mc = tracks[1]->insertMIDIClip (range, nullptr))
                {
                    mc->getSequence().addNote (60, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (3.0), 100, 0, nullptr);
                    mc->getSequence().addNote (62, te::BeatPosition::fromBeats (6.0), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr);
                }
                const auto found = Backing::findSinging (*edit);
                const bool ok = found.size() == 2 && std::abs (found[1].first - 6.0) < 1.0e-3 && std::abs (found[1].second - 8.0) < 1.0e-3;
                std::cout << "  the singer is found on the Melody track: " << found.size() << " notes" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. All three switched off: none of it
            {
                const auto* d = find (plainParts, Backing::drums);
                const int open = count (d, 0, 128, [] (const Backing::Note& n) { return n.pitch == 46; });
                const bool ok = open == 0 && count (find (plainParts, Backing::guitar), 0, 30, any) > 0;
                std::cout << "  switched off: no open hi-hats, the guitar plays the first verse" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
        }



        //======================================================================
        //  Never silent: gaps in a sound pack, and samples that cannot be read
        //======================================================================
        void neverSilentTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "never silent:" << std::endl;
            const double sr = 44100.0;
            auto tone = [sr] (const juce::File& f, double hz)
            {
                juce::AudioBuffer<float> b (2, (int) (sr * 1.0));
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const auto v = (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * hz * i / sr) * std::exp (-i / sr * 2.0));
                    b.setSample (0, i, v); b.setSample (1, i, v);
                }
                if (auto w = WavFiles::writer (f, sr, 2, 16))
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            };
            auto load = [] (const juce::File& f)
            {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                juce::AudioBuffer<float> b;
                if (auto r = std::unique_ptr<juce::AudioFormatReader> (fm.createReaderFor (f)))
                {
                    b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                }
                return b;
            };
            auto levelAt = [sr] (const juce::AudioBuffer<float>& b, double t)
            {
                const int s0 = (int) (t * sr), n = (int) (0.2 * sr);
                if (b.getNumSamples() < s0 + n) return -100.0f;
                return juce::Decibels::gainToDecibels (b.getRMSLevel (0, s0, n), -100.0f);
            };

            // A piano pack with only middle C recorded (loud layer only) and a C5 whose sample is missing
            const bool realPiano = SoundPacks::isInstalled ("piano-grand"), realKit = SoundPacks::isInstalled ("drums-acoustic");
            if (realPiano || realKit)
            {
                std::cout << "  (real sound packs installed here: skipped)  ok" << std::endl;
                return;
            }
            const auto piano = SoundPacks::getPackFolder ("piano-grand");
            piano.getChildFile ("samples").createDirectory();
            tone (piano.getChildFile ("samples").getChildFile ("c4.wav"), 261.63);
            piano.getChildFile ("Grand.sfz").replaceWithText ("<control> default_path=\n"
                "<region> sample=samples/c4.wav lokey=60 hikey=60 pitch_keycenter=60 lovel=64 hivel=127\n"
                "<region> sample=samples/missing.wav lokey=72 hikey=72 pitch_keycenter=72\n");
            piano.getChildFile ("pack.json").replaceWithText ("{ \"id\": \"piano-grand\", \"version\": \"test\" }");
            Sfz::Library::getInstance().forget (piano.getChildFile ("Grand.sfz"));
            {
                const auto out = folder.getChildFile ("piano_gaps.wav");
                const int notes[] = { 36, 48, 60, 72 };
                const int vels[] = { 100, 40, 100, 100 };
                render (engine, out, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "grand"; },
                        [&] (te::MidiList& seq)
                        {
                            for (int i = 0; i < 4; ++i)
                                seq.addNote (notes[i], te::BeatPosition::fromBeats (1.5 + i * 1.5), te::BeatDuration::fromBeats (1.0), vels[i], 0, nullptr);
                        }, 6.0);
                const auto b = load (out);
                juce::String levels;
                bool ok = b.getNumSamples() > 0;
                for (int i = 0; i < 4; ++i)
                {
                    const auto l = levelAt (b, 1.0 + i * 1.0);
                    levels << (i ? ", " : "") << notes[i] << ": " << juce::String (l, 1) << " dB";
                    ok = ok && l > -40.0f;
                }
                std::cout << "  piano with gaps (only C4 recorded, soft layer and C5 missing): " << levels << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // A drum kit with a kick, and a floor tom whose sample cannot be read
            const auto kit = SoundPacks::getPackFolder ("drums-acoustic");
            kit.getChildFile ("samples").createDirectory();
            tone (kit.getChildFile ("samples").getChildFile ("kick.wav"), 60.0);
            kit.getChildFile ("Kit.sfz").replaceWithText ("<control> default_path=\n"
                "<region> sample=samples/kick.wav lokey=36 hikey=36 pitch_keycenter=36\n"
                "<region> sample=samples/missing_tom.wav lokey=43 hikey=43 pitch_keycenter=43\n");
            kit.getChildFile ("pack.json").replaceWithText ("{ \"id\": \"drums-acoustic\", \"version\": \"test\" }");
            Sfz::Library::getInstance().forget (kit.getChildFile ("Kit.sfz"));
            {
                const auto out = folder.getChildFile ("kit_gaps.wav");
                render (engine, out, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "drums"; },
                        [] (te::MidiList& seq)
                        {
                            seq.addNote (36, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (0.3), 110, 0, nullptr);
                            seq.addNote (43, te::BeatPosition::fromBeats (3.0), te::BeatDuration::fromBeats (0.3), 110, 0, nullptr);
                            seq.addNote (50, te::BeatPosition::fromBeats (4.5), te::BeatDuration::fromBeats (0.3), 110, 0, nullptr);
                        }, 5.0);
                const auto b = load (out);
                const auto kick = levelAt (b, 1.0), floorTom = levelAt (b, 2.0), highTom = levelAt (b, 3.0);
                const bool ok = kick > -40.0f && floorTom > -40.0f && highTom > -40.0f;
                std::cout << "  drum kit with a broken floor tom and no high tom: kick " << juce::String (kick, 1) << " dB, floor tom "
                          << juce::String (floorTom, 1) << " dB, high tom " << juce::String (highTom, 1) << " dB" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
            piano.deleteRecursively();
            kit.deleteRecursively();
            Sfz::Library::getInstance().forget (piano.getChildFile ("Grand.sfz"));
            Sfz::Library::getInstance().forget (kit.getChildFile ("Kit.sfz"));
        }


        //======================================================================
        //  Psalmist link (by file)
        //======================================================================
        void psalmistTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "psalmist link:" << std::endl;
            auto str = [] (const juce::var& v) { return v.toString(); };
            auto same = [] (double x, double y) { return std::abs (x - y) < 1.0e-6; };
            const auto base = folder.getChildFile ("psalmist");
            base.deleteRecursively();
            base.createDirectory();

            // ---- A Psalmist full backup, as Psalmist v138 writes it ----
            const juce::String songsJson = R"([
              { "id": "songA1", "title": "You Are Faithful", "author": "Minister Kemamah", "category": "worship", "songKey": "G", "bpm": "76",
                "themes": ["worship"], "scriptures": ["Lamentations 3:22-23"],
                "lyrics": "Verse 1\nMorning by morning\nNew mercies I see\n\nChorus\nYou are faithful",
                "story": { "when": "2024", "where": "Bamenda", "note": "Came in prayer", "how": "prayer" },
                "melody": { "key": { "pc": 7, "minor": false }, "bpm": 76, "meter": 4,
                            "notes": [[67,4],[69,4],[71,8],[null,8],[72,8],[71,8]],
                            "chart": [[0,16,"G",[]],[16,8,"C",[]],[24,8,"D/F#",[]]],
                            "sections": { "0": "Verse", "2": "Chorus" } },
                "stage": "melody", "createdAt": 1717200000000, "updatedAt": 1717300000000 },
              { "id": "songB2", "title": "Ebenezer", "category": "praise", "songKey": "D", "bpm": 68, "themes": [], "scriptures": [],
                "lyrics": "Verse 1\nThus far the Lord has helped us\nThus far He has brought us\n\nChorus\nEbenezer Ebenezer\nYou are faithful",
                "chordChart": "Verse 1\n[D]Thus far the [G]Lord has [A]helped us\n[Bm]Thus far [G]He has [A]brought us\n\nChorus\n[G]Ebenezer [D/F#]Ebenezer\n[Em7]You are [A7sus4]faithful",
                "createdAt": 1717200000000, "updatedAt": 1717300000000 },
              { "id": "songC3", "title": "Abba Father", "lyrics": "Abba Father, I adore You", "createdAt": 1717200000000, "updatedAt": 1717300000000 }
            ])";
            const juce::String backupJson = "{ \"app\": \"Psalmist\", \"schemaVersion\": 2, \"songs\": " + songsJson + " }";
            const juce::String manifestJson = R"({ "app": "Psalmist", "version": 1, "part": "everything",
                "memos": [ { "id": "m1", "songId": "songA1", "name": "Chorus idea", "seconds": 2, "createdAt": 1717200000000, "file": "recordings/memo-m1.wav", "type": "audio/wav" },
                           { "id": "m2", "songId": "songB2", "name": "Phone take", "seconds": 3, "createdAt": 1717200000000, "file": "recordings/memo-m2.webm", "type": "audio/webm" } ],
                "audio": [] })";
            const double sr = 44100.0;
            juce::MemoryBlock wavData;
            {
                juce::AudioBuffer<float> b (1, (int) (sr * 2));
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) (0.3 * std::sin (juce::MathConstants<double>::twoPi * 392.0 * i / sr)));
                const auto tmp = base.getChildFile ("tone.wav");
                if (auto w = WavFiles::writer (tmp, sr, 1, 16))
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                tmp.loadFileAsData (wavData);
                tmp.deleteFile();
            }
            const auto zipFile = base.getChildFile ("psalmist-full-backup-20260101.zip");
            {
                juce::ZipFile::Builder zb;
                auto add = [&zb] (const void* data, size_t size, const juce::String& name)
                { zb.addEntry (std::make_unique<juce::MemoryInputStream> (data, size, true), 0, name, juce::Time::getCurrentTime()); };
                add (backupJson.toRawUTF8(), backupJson.getNumBytesAsUTF8(), "psalmist-backup.json");
                add (wavData.getData(), wavData.getSize(), "recordings/memo-m1.wav");
                const char junk[] = "\x1a\x45\xdf\xa3 not audio Windows can read";
                add (junk, sizeof (junk), "recordings/memo-m2.webm");
                add (manifestJson.toRawUTF8(), manifestJson.getNumBytesAsUTF8(), "recordings/index.json");
                juce::FileOutputStream out (zipFile);
                zb.writeToStream (out, nullptr);
            }

            SongLibrary library (base.getChildFile ("Songs"));

            // 1. Reading the file
            auto package = Psalmist::read (zipFile, library);
            {
                const bool ok = package->error.isEmpty() && package->songs.size() == 3 && package->songs[0].recordings.size() == 1
                             && package->songs[0].summary.contains ("melody") && package->songs[1].summary.contains ("10 chords");
                std::cout << "  reading a Psalmist full backup: " << (int) package->songs.size() << " songs (" << package->songs[0].summary << " / "
                          << package->songs[1].summary << ")" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Chord names
            {
                Theory::Chord c;
                int fails = 0;
                auto expect = [&] (const char* name, int tonic, int root, const char* q, int bass)
                {
                    if (! Psalmist::parseChord (name, tonic, c) || c.root != root || c.quality != q || c.bass != bass) { ++fails; std::cout << "    chord " << name << " wrong" << std::endl; }
                };
                expect ("G", 7, 0, "", -1);           expect ("D/F#", 7, 7, "", 11);      expect ("Em7", 2, 2, "m7", -1);
                expect ("A7sus4", 2, 7, "7sus4", -1); expect ("Bbmaj7", 10, 0, "maj7", -1); expect ("F#m7b5", 0, 6, "m7b5", -1);
                expect ("C2", 0, 0, "add9", -1);      expect ("C6/9", 0, 0, "69", -1);     expect ("Bb/D", 10, 0, "", 4);
                expect ("Ebm", 3, 0, "m", -1);        expect ("Cdim7", 0, 0, "dim7", -1);  expect ("Abmaj9", 8, 0, "maj9", -1);
                const bool words = ! Psalmist::parseChord ("Amen", 0, c) && ! Psalmist::parseChord ("Chorus", 0, c) && ! Psalmist::parseChord ("Hallelujah", 0, c);
                int pc = 0; bool minor = false;
                const bool keys = Psalmist::parseKey ("F#m", pc, minor) && pc == 6 && minor && Psalmist::parseKey ("Bb", pc, minor) && pc == 10 && ! minor
                               && Psalmist::parseKey ("G major", pc, minor) && pc == 7;
                std::cout << "  chord names and keys (G, D/F#, Em7, A7sus4, Bbmaj7, F#m7b5, C2, 6/9, slash chords; \"Amen\" is not a chord)"
                          << (fails == 0 && words && keys ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. A song from the Melody Writer: exact chords and melody, sections from its marks
            const auto planA = Psalmist::planFor (package->songs[0].raw);
            {
                const auto& s = planA.song;
                const bool details = s.key == "G major" && s.tempo == 76 && s.timeSignature == "4/4" && s.theme == "Worship"
                                  && s.scripture == "Lamentations 3:22-23" && s.notes.contains ("Came in prayer") && s.notes.contains ("Minister Kemamah");
                const bool sections = s.sections.size() == 2 && s.sections[0].type == "Verse" && s.sections[0].bars == 2 && s.sections[1].type == "Chorus"
                                   && s.sections[1].bars == 3 && s.sections[0].lyrics.contains ("Morning") && s.sections[1].lyrics.contains ("faithful");
                const bool chords = planA.chords.size() == 3 && same (planA.chords[0].first, 0.0) && same (planA.chords[0].second.beats, 8.0)
                                 && same (planA.chords[1].first, 8.0) && same (planA.chords[2].first, 12.0) && planA.chords[2].second.chord.bass == 11;
                const bool melody = planA.melody.size() == 5 && planA.melody[0].pitch == 67 && same (planA.melody[0].start, 0.0)
                                 && planA.melody[3].pitch == 72 && same (planA.melody[3].start, 12.0) && same (planA.melody[3].length, 4.0);
                std::cout << "  Melody Writer song: G major, 76 BPM, Verse 2 bars + Chorus 3 bars, 3 chords where they were written, "
                          << (int) planA.melody.size() << " melody notes" << (details && sections && chords && melody ? "  ok" : "  FAILED") << std::endl;
                if (! (details && sections && chords && melody))
                    std::cout << "    details " << (int) details << " sections " << (int) sections << " chords " << (int) chords << " melody " << (int) melody
                              << " (" << s.key << ", " << s.tempo << ", " << s.theme << ", " << (int) s.sections.size() << " sections)" << std::endl;
            }

            // 4. A chord chart: two bars a line, chords along the words, sections from its labels
            {
                const auto plan = Psalmist::planFor (package->songs[1].raw);
                const auto& s = plan.song;
                double total = 0.0;
                for (auto& c : plan.chords) total += c.second.beats;
                const bool ok = s.key == "D major" && s.tempo == 68 && s.theme == "Praise" && plan.chords.size() == 10 && same (plan.chords[0].first, 0.0)
                             && std::abs (total - 32.0) < 1.0e-6 && s.sections.size() == 2 && s.sections[0].bars == 4 && s.sections[1].bars == 4
                             && s.sections[0].lyrics == "Thus far the Lord has helped us\nThus far He has brought us"
                             && same (plan.chords[3].first, 8.0) && plan.chords[3].second.chord.root == 9 && plan.chords[3].second.chord.quality == "m"
                             && plan.chords[9].second.chord.quality == "7sus4";
                std::cout << "  chord chart song: " << (int) plan.chords.size() << " chords over " << total / 4.0 << " bars, Verse and Chorus 4 bars each, words without the chords"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Importing: new songs, the voice memo, a phone recording Windows cannot read
            std::vector<Psalmist::ImportResult> results;
            for (auto& s : package->songs)
                results.push_back (Psalmist::importSong (*package, s, library));
            library.reload();
            {
                const auto* a = library.find (results[0].studioId);
                const auto folderB = library.getSongFolder (results[1].studioId);
                const bool ok = library.getSongs().size() == 3 && a != nullptr && a->title == "You Are Faithful" && a->tempo == 76
                             && library.getMemoFile (a->id).existsAsFile() && results[0].recordingsImported == 1 && results[1].recordingsUnreadable == 1
                             && folderB.getChildFile ("From Psalmist").getNumberOfChildFiles (juce::File::findFiles, "*.webm") == 1
                             && Psalmist::hasPending (library.getSongFolder (a->id)) && library.find (results[2].studioId)->sections.size() == 1;
                std::cout << "  importing 3 songs: the WAV memo became the voice memo, the WebM phone take is kept aside, chords wait for the Studio"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. In the Studio: the chords on the Chord Track, the melody on its track
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                edit->ensureNumberOfAudioTracks (1);
                const auto plan = Psalmist::loadPending (library.getSongFolder (results[0].studioId));
                Psalmist::insertChords (*edit, plan);
                Psalmist::insertMelody (*te::getAudioTracks (*edit)[0], plan);
                const auto events = ChordTrack::getEvents (*edit);
                int notes = 0;
                for (auto* clip : te::getAudioTracks (*edit)[0]->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (clip)) notes += mc->getSequence().getNumNotes();
                const bool ok = events.size() == 3 && std::abs (events[1].start - 8.0) < 1.0e-6 && std::abs (events[2].start - 12.0) < 1.0e-6 && notes == 5;
                std::cout << "  in the Studio: " << (int) events.size() << " chords on the Chord Track, " << notes << " notes on the Melody track" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 7. Importing the same file again updates the songs instead of doubling them
            {
                auto again = Psalmist::read (zipFile, library);
                const bool known = ! again->songs.empty() && again->songs[0].studioId == results[0].studioId;
                const auto r = Psalmist::importSong (*again, again->songs[0], library);
                library.reload();
                const bool ok = known && r.updated && r.studioId == results[0].studioId && library.getSongs().size() == 3;
                std::cout << "  importing again: recognised, updated, still 3 songs" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 8. Sending back: the Psalmist song kept whole, the MP3 (here a WAV) as a recording of it
            auto readZip = [] (const juce::File& f, juce::var& backup, juce::var& manifest, juce::StringArray& names, bool& stored)
            {
                juce::ZipFile z (f);
                stored = true;
                for (int i = 0; i < z.getNumEntries(); ++i)
                {
                    auto* e = z.getEntry (i);
                    names.add (e->filename);
                    if (e->isSymbolicLink || e->uncompressedSize <= 0) continue;
                }
                auto text = [&z] (const juce::String& n)
                {
                    const auto i = z.getIndexOfFileName (n);
                    std::unique_ptr<juce::InputStream> in (i >= 0 ? z.createStreamForEntry (i) : nullptr);
                    return in != nullptr ? in->readEntireStreamAsString() : juce::String();
                };
                backup = juce::JSON::parse (text ("psalmist-backup.json"));
                manifest = juce::JSON::parse (text ("recordings/index.json"));
                // Stored entries: the local header's method field is 0
                juce::FileInputStream in (f);
                juce::MemoryBlock all;
                in.readIntoMemoryBlock (all);
                const auto* d = static_cast<const juce::uint8*> (all.getData());
                for (size_t p = 0; p + 10 < all.getSize(); ++p)
                    if (d[p] == 0x50 && d[p + 1] == 0x4b && d[p + 2] == 3 && d[p + 3] == 4 && (d[p + 8] | (d[p + 9] << 8)) != 0) stored = false;
            };
            const auto outFolder = base.getChildFile ("To Psalmist");
            const auto mix = base.getChildFile ("You Are Faithful.wav");
            mix.replaceWithData (wavData.getData(), wavData.getSize());
            {
                const auto* a = library.find (results[0].studioId);
                const auto r = Psalmist::exportSong (*a, library, mix, outFolder);
                juce::var backup, manifest; juce::StringArray names; bool stored = false;
                readZip (r.file, backup, manifest, names, stored);
                const auto& song = backup["songs"][0];
                const auto& memo = manifest["memos"][0];
                // 1.41: the finished work always goes as the newest version (with its "studio" details), the mix as the finished song
                const bool ok = r.error.isEmpty() && r.withAudio && str (backup["app"]) == "Psalmist" && str (song["id"]) == "songA1"
                             && (juce::int64) song["updatedAt"] > (juce::int64) 1717300000000 && song["melody"].isObject() && str (song["stage"]) == "melody"
                             && song["studio"].isObject() && str (backup["part"]) == "studio-send" && str (manifest["part"]) == "studio-send"
                             && str (memo["songId"]) == "songA1" && str (memo["kind"]) == "master" && str (memo["from"]) == "studio"
                             && names.contains (str (memo["file"])) && stored;
                std::cout << "  sending back: same Psalmist song (melody, stage kept), newer, the mix as the finished song, part studio-send, stored zip" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
            {
                auto a = *library.find (results[0].studioId);
                a.sections[0].lyrics = "Morning by morning\nNew mercies I see, Lord";
                a.key = "A major";
                library.update (a);
                const auto r = Psalmist::exportSong (a, library, juce::File(), outFolder);
                juce::var backup, manifest; juce::StringArray names; bool stored = false;
                readZip (r.file, backup, manifest, names, stored);
                const auto& song = backup["songs"][0];
                const bool ok = r.changed && (juce::int64) song["updatedAt"] > (juce::int64) 1717300000000 && str (song["lyrics"]).contains ("Lord")
                             && str (song["lyrics"]).startsWith ("Verse") && str (song["songKey"]) == "A" && song["melody"].isObject()
                             && manifest["memos"].size() == 0;
                std::cout << "  sending back after changes: newer, new words and key A, melody kept" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
            {
                const auto id = library.createSong();
                auto s = *library.find (id);
                s.title = "New Studio Song"; s.key = "E minor"; s.tempo = 90;
                s.sections = { { "Verse", "Line one", 0 }, { "Chorus", "Line two", 0 } };
                library.update (s);
                const auto r = Psalmist::exportSong (s, library, juce::File(), outFolder);
                juce::var backup, manifest; juce::StringArray names; bool stored = false;
                readZip (r.file, backup, manifest, names, stored);
                const auto& song = backup["songs"][0];
                const auto newId = str (song["id"]);
                const bool ok = newId.startsWith ("gps") && newId.length() <= 64 && newId.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789ABCDEF_-")
                             && str (song["songKey"]) == "Em" && (int) song["bpm"] == 90 && str (song["lyrics"]) == "Verse\nLine one\n\nChorus\nLine two";
                // Sending it again updates the same Psalmist song
                const auto r2 = Psalmist::exportSong (*library.find (id), library, juce::File(), outFolder);
                juce::var backup2, manifest2; juce::StringArray names2; bool stored2 = false;
                readZip (r2.file, backup2, manifest2, names2, stored2);
                const bool sameSong = str (backup2["songs"][0]["id"]) == newId;
                std::cout << "  a song made in the Studio goes to Psalmist as a new song, and stays the same song next time" << (ok && sameSong ? "  ok" : "  FAILED") << std::endl;
            }

            // Checks against the real Psalmist app (run on Claude's computer, not in the GitHub build)
            if (auto keep = juce::SystemStats::getEnvironmentVariable ("GPS_PSALMIST_KEEP", {}); keep.isNotEmpty())
            {
                outFolder.copyDirectoryTo (juce::File (keep));
                auto a = *library.find (results[0].studioId);
                a.sections[1].lyrics = "You are faithful, Lord, forever";
                library.update (a);
                Psalmist::exportSong (a, library, mix, juce::File (keep).getChildFile ("withaudio"));
            }
            if (auto real = juce::SystemStats::getEnvironmentVariable ("GPS_PSALMIST_REAL_ZIP", {}); real.isNotEmpty())
            {
                SongLibrary other (base.getChildFile ("RealSongs"));
                auto p = Psalmist::read (juce::File (real), other);
                std::cout << "  real Psalmist backup: " << (p->error.isNotEmpty() ? p->error : juce::String ((int) p->songs.size()) + " songs") << std::endl;
                for (auto& s : p->songs)
                {
                    const auto r = Psalmist::importSong (*p, s, other);
                    other.reload();
                    const auto* song = other.find (r.studioId);
                    const auto plan = Psalmist::loadPending (other.getSongFolder (r.studioId));
                    std::cout << "    " << s.title << ": " << s.summary << " -> " << song->key << ", " << song->tempo << " BPM, " << (int) song->sections.size()
                              << " sections, " << (int) plan.chords.size() << " chords, " << (int) plan.melody.size() << " notes, recordings "
                              << r.recordingsImported << " read / " << r.recordingsUnreadable << " kept aside, memo "
                              << (other.getMemoFile (r.studioId).existsAsFile() ? "yes" : "no") << std::endl;
                }
            }
        }

        //======================================================================
        //  The Learn course (inside the app)
        //======================================================================
        void learnTests (const juce::File& folder)
        {
            std::cout << "learn course:" << std::endl;

            // 1. The lessons themselves
            {
                const auto problems = Learn::checkCourse();
                int steps = 0, tasks = 0;
                for (auto& m : Learn::course()) for (auto& l : m.lessons) for (auto& st : l.steps) { ++steps; if (st.task.isNotEmpty()) ++tasks; }
                const bool ok = problems.isEmpty() && Learn::course().size() >= 4 && Learn::lessonCount() >= 12 && tasks >= 25;
                std::cout << "  " << Learn::course().size() << " modules, " << Learn::lessonCount() << " lessons, " << steps << " steps, " << tasks
                          << " tasks that tick themselves" << (problems.isEmpty() ? juce::String() : ": " + problems.joinIntoString ("; ")) << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Finding buttons by their ID, text or tooltip (what "Show me" makes glow)
            {
                juce::Component root;
                root.setBounds (0, 0, 400, 300);
                root.setVisible (true);
                juce::TextButton tone ("Test Tone  (A 440 Hz)"), hidden ("Make the band"), shown ("Make the band"), play;
                juce::ComboBox key;
                play.setTooltip ("Play / Pause (Space)");
                key.setComponentID ("studio.key");
                juce::Component inner;
                inner.setBounds (0, 100, 400, 200);
                for (auto* c : { (juce::Component*) &tone, (juce::Component*) &hidden, (juce::Component*) &play, (juce::Component*) &key })
                {
                    root.addAndMakeVisible (c);
                    c->setBounds (10, 10, 80, 30);
                }
                root.addAndMakeVisible (inner);
                inner.addAndMakeVisible (shown);
                shown.setBounds (5, 5, 90, 30);
                hidden.setVisible (false);
                const bool ok = Learn::findIn (root, "Test Tone (A 440 Hz)") == &tone          // spaces do not matter
                             && Learn::findIn (root, "id:studio.key") == &key
                             && Learn::findIn (root, "tip:Play / Pause") == &play
                             && Learn::findIn (root, "Make the band") == &shown                 // the hidden one is skipped
                             && Learn::findIn (root, "Nothing like this") == nullptr
                             && Learn::findIn (root, {}) == nullptr;
                std::cout << "  finding buttons by ID, text and tooltip, hidden ones skipped" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Progress is remembered
            {
                const auto before = Learn::isDone ("1.1");
                Learn::setDone ("1.1", true);
                const auto n = Learn::doneCount();
                Learn::setDone ("1.1", false);
                const bool ok = n >= 1 && ! Learn::isDone ("1.1") && Learn::doneCount() == n - 1;
                Learn::setDone ("1.1", before);
                std::cout << "  lesson ticks are remembered and can be cleared" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. The handbook has every lesson and every step
            {
                const auto file = Learn::writeHandbook (folder.getChildFile ("Handbook.html"), "test");
                const auto text = file.loadFileAsString();
                int missing = 0, tries = 0;
                for (auto& m : Learn::course())
                    for (auto& l : m.lessons)
                    {
                        if (! text.contains (l.title.replace ("&", "&amp;"))) ++missing;
                        for (auto& st : l.steps) if (st.task.isNotEmpty()) ++tries;
                    }
                const int shown = juce::StringArray::fromTokens (text, "\n", {}).size() > 0 ? text.length() - text.replace ("Try it:", "").length() : 0;
                const bool ok = file.existsAsFile() && missing == 0 && shown / 7 == tries && text.contains ("Quick reference") && text.contains ("Ctrl+P");
                std::cout << "  the handbook: " << (int) (file.getSize() / 1024) << " KB, every lesson, " << shown / 7 << " \"Try it\" tasks, shortcuts" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. Part 3, mastery: modules 11 to 14, the full-song project in order, and the Chord Track explained
            {
                int part3 = 0, part3Tasks = 0;
                for (auto& m : Learn::course())
                    if (m.title.getIntValue() >= 11)
                        for (auto& l : m.lessons) { ++part3; for (auto& st : l.steps) if (st.task.isNotEmpty()) ++part3Tasks; }
                const auto* chords = Learn::findLesson ("11.1");
                const bool explains = chords != nullptr && chords->why.contains ("no sound");
                const bool ok = Learn::course().size() == 14 && part3 >= 18 && part3Tasks >= 20 && explains
                             && Learn::findLesson ("12.1") != nullptr && Learn::findLesson ("12.4") != nullptr && Learn::findLesson ("14.4") != nullptr;
                std::cout << "  Part 3 (mastery): " << part3 << " lessons, " << part3Tasks << " tasks; lesson 11.1 says chords alone make no sound" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  Plan Steps 43-44: versions, repairs and recovery
        //======================================================================
        void songSafetyTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "never lose a song:" << std::endl;
            const auto song = folder.getChildFile ("SafetySong");
            song.deleteRecursively();
            song.createDirectory();
            const auto editFile = song.getChildFile ("project.tracktionedit");
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            edit->ensureNumberOfAudioTracks (2);
            te::EditFileOperations (*edit).save (true, true, false);

            // 1. Versions: a copy only when something changed, named ones always
            const bool first = SongSafety::snapshot (editFile, "opened");
            const bool same = SongSafety::snapshot (editFile, "auto");
            edit->ensureNumberOfAudioTracks (4);
            te::EditFileOperations (*edit).save (true, true, false);
            const bool changed = SongSafety::snapshot (editFile, "auto");
            const bool named = SongSafety::snapshot (editFile, "named", "Before the choir");
            auto versions = SongSafety::list (editFile);
            bool namedFound = false;
            for (auto& v : versions) namedFound = namedFound || (v.kind == "named" && v.name == "Before the choir");
            std::cout << "  versions: " << versions.size() << " kept (opened, changed, named \"Before the choir\"), none when nothing changed"
                      << (first && ! same && changed && named && versions.size() == 3 && namedFound ? "  ok" : "  FAILED") << std::endl;

            // 2. Going back: the song as it was, and the present kept as a version
            {
                // The present must differ from every saved version, or there is nothing new to keep
                edit->ensureNumberOfAudioTracks (5);
                te::EditFileOperations (*edit).save (true, true, false);
                juce::File oldest;
                for (auto& v : versions) if (v.kind == "opened") oldest = v.file;
                SongSafety::Version v; v.file = oldest; v.kind = "opened";
                const bool ok = SongSafety::restore (editFile, v) && editFile.hasIdenticalContentTo (oldest);
                int restoreCopies = 0;
                for (auto& w : SongSafety::list (editFile)) restoreCopies += w.kind == "restore" ? 1 : 0;
                const auto back = te::loadEditFromFile (engine, editFile);
                std::cout << "  going back: the song has " << te::getAudioTracks (*back).size() << " tracks again, the present kept as a version"
                          << (ok && restoreCopies == 1 && te::getAudioTracks (*back).size() == 2 ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. Old automatic versions are thinned out; named ones stay
            {
                const auto vf = SongSafety::versionsFolder (editFile);
                vf.deleteRecursively();
                vf.createDirectory();
                const auto now = juce::Time::getCurrentTime();
                const auto content = editFile.loadFileAsString();
                auto make = [&] (juce::Time t, const juce::String& kind)
                {
                    vf.getChildFile (t.formatted ("%Y-%m-%d %H-%M-%S") + " ~ " + kind + ".tracktionedit").replaceWithText (content);
                };
                for (int i = 0; i < 30; ++i) make (now - juce::RelativeTime::minutes (i + 1), "auto");                     // today
                for (int d = 5; d < 15; ++d) make (now - juce::RelativeTime::days (d), "auto");                            // 10 older days
                for (int d = 40; d < 45; ++d) make (now - juce::RelativeTime::days (d), "auto");                           // more than a month
                make (now - juce::RelativeTime::days (60), "named ~ Wedding version");
                make (now - juce::RelativeTime::days (61), "named ~ First mix");
                const auto removed = SongSafety::prune (editFile, now);
                const auto left = SongSafety::list (editFile).size();
                std::cout << "  thinning: " << removed << " old copies removed, " << left << " kept (20 newest, one a day for a month, named ones)"
                          << (left == 32 && removed == 15 ? "  ok" : "  FAILED") << std::endl;
            }

            // 4. A song file the app was saving at the moment of a power cut
            {
                const auto good = editFile.loadFileAsString();
                const auto temp = editFile.getSiblingFile (".tmp_" + editFile.getFileNameWithoutExtension());
                editFile.deleteFile();
                temp.replaceWithText (good);
                const auto a = SongSafety::prepareSongFile (editFile);
                const bool fromTemp = a.changed && SongSafety::isReadableSong (editFile);
                temp.deleteFile();

                editFile.replaceWithText (good.substring (0, good.length() / 2));           // cut off halfway
                const auto b = SongSafety::prepareSongFile (editFile);
                const bool fromVersion = b.changed && SongSafety::isReadableSong (editFile)
                                      && editFile.getSiblingFile ("project (damaged).tracktionedit").existsAsFile();
                const auto fresh = folder.getChildFile ("SafetyNewSong").getChildFile ("project.tracktionedit");
                fresh.getParentDirectory().deleteRecursively();
                fresh.getParentDirectory().createDirectory();
                const auto c = SongSafety::prepareSongFile (fresh);
                std::cout << "  damaged song file: repaired from the half-saved copy, then from the newest version; a new song is left alone"
                          << (fromTemp && fromVersion && ! c.changed && c.message.isEmpty() ? "  ok" : "  FAILED") << std::endl;
            }

            // 5. The clean-up keeps files an old version uses
            {
                const auto stems = song.getChildFile ("Audio").getChildFile ("Stems");
                stems.createDirectory();
                auto makeWav = [] (const juce::File& f)
                {
                    juce::AudioBuffer<float> b (1, 4410); b.clear();
                    if (auto w = WavFiles::writer (f, 44100.0, 1, 16)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                };
                const auto oldStem = stems.getChildFile ("Lead - Voice (old split).wav");
                const auto junk = stems.getChildFile ("Lead - Voice (nobody uses).wav");
                makeWav (oldStem); makeWav (junk);
                SongSafety::versionsFolder (editFile).getChildFile ("2026-01-01 10-00-00 ~ named ~ With old stems.tracktionedit")
                    .replaceWithText ("<EDIT><TRACK><AUDIOCLIP source=\"Audio/Stems/Lead - Voice (old split).wav\"/></TRACK></EDIT>");
                auto e2 = te::loadEditFromFile (engine, editFile);
                e2->editFileRetriever = [editFile] { return editFile; };
                SongFiles::tidy (*e2);
                std::cout << "  clean-up: keeps the stem an old version uses, removes the one nothing uses"
                          << (oldStem.existsAsFile() && ! junk.existsAsFile() ? "  ok" : "  FAILED") << std::endl;
            }

            // 6. A recording cut off by a power cut: found, repaired and put back in the song
            {
                const auto marker = folder.getChildFile ("session-test.json");
                marker.deleteFile();
                SongSafety::Session::appStarted (marker);
                const bool cleanBefore = ! SongSafety::Session::previousEndedUnexpectedly().has_value();
                SongSafety::Session::songOpened ("safety-song", editFile);
                SongSafety::Session::recordingStarted (editFile, 12.5);

                // The recording being written when the power went: its header still says "empty"
                const auto take = song.getChildFile ("project_Lead Vocal_Take_1.wav");
                {
                    juce::AudioBuffer<float> b (1, 44100);
                    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.3f * std::sin ((float) i * 0.06f));
                    if (auto w = WavFiles::writer (take, 44100.0, 1, 16)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                    juce::FileOutputStream out (take);
                    out.setPosition (4);  out.writeInt (0);                    // RIFF size never written
                    out.setPosition (40); out.writeInt (0);                    // data size never written
                }
                // ... the app stops here without closing; next start:
                SongSafety::Session::appStarted (marker);
                const auto prev = SongSafety::Session::previousEndedUnexpectedly();
                const bool noticed = prev.has_value() && prev->wasRecording && prev->songId == "safety-song" && std::abs (prev->recordStartSeconds - 12.5) < 1.0e-6;

                auto e3 = te::loadEditFromFile (engine, editFile);
                e3->editFileRetriever = [editFile] { return editFile; };
                const auto found = prev ? SongSafety::Session::findCutOffRecordings (*prev, e3.get()).size() : 0;
                const auto rescued = prev ? SongSafety::Session::rescueRecordings (*e3, *prev) : 0;
                te::Clip* clip = nullptr;
                for (auto* t : te::getAudioTracks (*e3))
                    if (t->getName() == "Rescued recording" && ! t->getClips().isEmpty()) clip = t->getClips().getFirst();
                const bool placed = clip != nullptr && std::abs (clip->getPosition().getStart().inSeconds() - 12.5) < 1.0e-3
                                 && std::abs (clip->getPosition().getLength().inSeconds() - 1.0) < 0.01;
                const auto againFound = prev ? SongSafety::Session::findCutOffRecordings (*prev, e3.get()).size() : 9;

                SongSafety::Session::appClosedNormally();
                SongSafety::Session::appStarted (marker);
                const bool cleanAfter = ! SongSafety::Session::previousEndedUnexpectedly().has_value();
                SongSafety::Session::appClosedNormally();
                std::cout << "  power cut while recording: noticed at the next start, " << found << " recording found, repaired and placed at 12.5 s ("
                          << (clip != nullptr ? juce::String (clip->getPosition().getLength().inSeconds(), 2) : juce::String ("?")) << " s long); a proper close leaves nothing to recover"
                          << (cleanBefore && noticed && found == 1 && rescued == 1 && placed && againFound == 0 && cleanAfter ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  Plan Step 28: measuring the recording delay (a stand-in interface with a known delay)
        //======================================================================
        void latencyTests()
        {
            std::cout << "recording delay check:" << std::endl;
            // Runs the probe through a pretend device: what goes out comes back `delay` samples later
            auto simulate = [] (double rate, int delay, float gain, bool cable, int block)
            {
                LatencyCheck::Probe probe;
                probe.prepare (rate, 2);
                std::vector<float> line ((size_t) (delay + block + 8), 0.0f);
                size_t w = 0;
                juce::Random noise (7);
                std::vector<float> in0 ((size_t) block), in1 ((size_t) block), out0 ((size_t) block), out1 ((size_t) block);
                juce::AudioIODeviceCallbackContext ctx;
                for (int done = 0; ! probe.isFinished() && done < 10'000'000; done += block)
                {
                    // Input = output from `delay` samples ago (through the cable), plus hiss
                    for (int i = 0; i < block; ++i)
                    {
                        const auto past = line[(w + (size_t) i) % line.size()];
                        in0[(size_t) i] = (cable ? juce::jlimit (-1.0f, 1.0f, past * gain) : 0.0f) + (noise.nextFloat() - 0.5f) * 0.01f;
                        in1[(size_t) i] = (noise.nextFloat() - 0.5f) * 0.01f;
                    }
                    const float* ins[] = { in0.data(), in1.data() };
                    float* outs[] = { out0.data(), out1.data() };
                    probe.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, block, ctx);
                    // What went out now comes back `delay` samples later
                    for (int i = 0; i < block; ++i)
                        line[(w + (size_t) i + (size_t) delay) % line.size()] = out0[(size_t) i];
                    for (int i = 0; i < block; ++i)
                        line[(w + (size_t) i) % line.size()] = line[(w + (size_t) i) % line.size()];
                    w = (w + (size_t) block) % line.size();
                }
                return LatencyCheck::analyse (probe.getRecording(), rate, 10.0);
            };

            bool allOk = true;
            juce::String found;
            for (auto [rate, delay, block] : { std::tuple<double, int, int> { 48000.0, 1301, 256 }, { 44100.0, 237, 64 }, { 48000.0, 4800, 512 } })
            {
                const auto r = simulate (rate, delay, 0.6f, true, block);
                const bool ok = r.ok && r.roundTripSamples == delay && r.inputChannel == 0
                             && std::abs (r.correctionMs - (1000.0 * delay / rate - 10.0)) < 0.01 && ! r.clipped;
                allOk = allOk && ok;
                found << juce::String (delay) << (r.ok ? " -> " + juce::String (r.roundTripSamples) : juce::String (" -> failed")) << ", ";
            }
            std::cout << "  delays found exactly (samples): " << found.dropLastCharacters (2) << ", on input 1, correction = measured - reported"
                      << (allOk ? "  ok" : "  FAILED") << std::endl;

            const auto none = simulate (48000.0, 1000, 0.6f, false, 256);
            std::cout << "  no cable: \"" << none.problem.upToFirstOccurrenceOf (".", true, false) << "\"" << (! none.ok ? "  ok" : "  FAILED") << std::endl;

            const auto loud = simulate (48000.0, 900, 6.0f, true, 256);
            std::cout << "  input overloaded: still measured " << loud.roundTripSamples << " samples, and says to turn the gain down"
                      << (loud.ok && loud.roundTripSamples == 900 && loud.clipped ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  Plan Step 32: real-drummer feel, and the Drum Kit's recorded percussion
        //======================================================================
        void realFeelTests (const juce::File& folder)
        {
            std::cout << "real drummers:" << std::endl;

            // 1. Placing hits with a feel (a made-up style: snare late, kick early, accents on the beat)
            {
                RealFeel::Style style { "Test", "test", 1, {}, { { 100.0f, 100.0f, 80.0f, 80.0f, 90.0f } } };
                for (auto& c : style.cells) c = { 20, 0.0f, 0.0f, 80.0f };
                for (int s = 0; s < 16; ++s)
                {
                    style.cells[(size_t) (RealFeel::snare * 16 + s)] = { 20, 0.16f, 0.0f, 100.0f };
                    style.cells[(size_t) (RealFeel::kick * 16 + s)]  = { 20, -0.08f, 0.0f, 100.0f };
                    style.cells[(size_t) (RealFeel::hiHat * 16 + s)] = { 20, 0.0f, 0.0f, s % 4 == 0 ? 104.0f : 60.0f };
                }
                juce::Random r (1);
                const auto sn = RealFeel::place (style, 38, 1.0, 100, r);
                const auto kk = RealFeel::place (style, 36, 0.0, 100, r);
                const auto onBeat = RealFeel::place (style, 42, 2.0, 90, r);
                const auto between = RealFeel::place (style, 42, 2.5, 90, r);
                const auto shaker = RealFeel::place (style, 70, 0.5, 77, r);
                const bool ok = std::abs (sn.offsetBeats - 0.04) < 1.0e-6 && std::abs (kk.offsetBeats + 0.02) < 1.0e-6
                             && onBeat.velocity > between.velocity + 15 && shaker.velocity == 77;
                std::cout << "  feel: snare " << juce::String (sn.offsetBeats * 500.0, 0) << " ms late, kick " << juce::String (-kk.offsetBeats * 500.0, 0)
                          << " ms early (120 BPM), hi-hat " << onBeat.velocity << " on the beat / " << between.velocity << " between, shaker keeps its strength"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. The measured data (only in builds that include it)
            if (RealFeel::fromRealDrummers())
            {
                bool sane = ! RealFeel::styles().empty();
                for (auto& st : RealFeel::styles())
                    for (auto& c : st.cells)
                        sane = sane && std::abs (c.offset) <= 0.45f && c.spread >= 0.0f && c.velocity >= 1.0f && c.velocity <= 127.0f;
                int hits = 0;
                for (auto& g : RealFeel::grooves())
                {
                    sane = sane && g.hits.size() >= 16 && g.bpm >= 60;
                    for (auto& h : g.hits)
                        sane = sane && h.beat >= 0.0 && h.beat < g.lengthBeats && h.velocity >= 1 && h.velocity <= 127 && RealFeel::kindOf (h.note) >= 0;
                    hits += (int) g.hits.size();
                }
                const auto* gospel = RealFeel::findStyle ("Gospel");
                std::cout << "  " << RealFeel::styles().size() << " feels from real drummers (" << (gospel != nullptr ? juce::String (gospel->performances) : juce::String ("no"))
                          << " gospel performances), " << RealFeel::grooves().size() << " grooves, " << hits << " hits, all in range"
                          << (sane && gospel != nullptr ? "  ok" : "  FAILED") << std::endl;
            }
            else
                std::cout << "  this build has no real-drummer data (the GitHub build adds it)" << std::endl;

            // 3. Drum Kit + recorded percussion: the kit keeps its own sounds, percussion fills the rest
            {
                const auto dir = folder.getChildFile ("kit_plus_percussion");
                dir.deleteRecursively();
                dir.createDirectory();
                auto wav = [&] (const juce::String& name, double hz)
                {
                    juce::AudioBuffer<float> b (1, 4410);
                    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * hz * i / 44100.0)));
                    if (auto w = WavFiles::writer (dir.getChildFile (name), 44100.0, 1, 16)) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                };
                wav ("kick.wav", 60.0); wav ("snare.wav", 200.0); wav ("pclap.wav", 900.0); wav ("conga.wav", 300.0);
                dir.getChildFile ("Kit.sfz").replaceWithText ("<region> sample=kick.wav key=36\n<region> sample=snare.wav key=38\n");
                dir.getChildFile ("Perc.sfz").replaceWithText ("<region> sample=pclap.wav key=38\n<region> sample=conga.wav key=63\n");

                Sfz::InstrumentPtr result;
                bool done = false;
                Sfz::Library::getInstance().request (dir.getChildFile ("Kit.sfz"), [&] (Sfz::InstrumentPtr i) { result = i; done = true; },
                                                    dir.getChildFile ("Perc.sfz"));
                for (int i = 0; i < 500 && ! done; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                int at38 = 0, at63 = 0;
                bool sampleOk = true;
                if (result != nullptr)
                    for (auto& r : result->regions)
                    {
                        if (r.lokey <= 38 && r.hikey >= 38) ++at38;
                        if (r.lokey <= 63 && r.hikey >= 63) { ++at63; sampleOk = r.sampleIndex == 2 && result->samples.size() == 3; }
                    }
                const bool ok = result != nullptr && result->regions.size() == 3 && at38 == 1 && at63 == 1 && sampleOk;
                std::cout << "  Drum Kit + recorded percussion: kit snare kept, conga added (" << (result != nullptr ? (int) result->regions.size() : 0)
                          << " regions, " << (result != nullptr ? (int) result->samples.size() : 0) << " samples)" << (ok ? "  ok" : "  FAILED") << std::endl;
                result.reset();
                Sfz::Library::getInstance().forget (dir.getChildFile ("Kit.sfz"));
                dir.deleteRecursively();
            }
        }

        //======================================================================
        //  Plan Step 30: recorded guitars (sound packs), built-in guitar until downloaded
        //======================================================================
        float pitchOf (const juce::AudioBuffer<float>& b, int from, int len, double sr)
        {
            // Autocorrelation over 70..1000 Hz
            const int minLag = (int) (sr / 1000.0), maxLag = (int) (sr / 70.0);
            const auto* x = b.getReadPointer (0);
            std::vector<double> corr ((size_t) maxLag + 2, 0.0);
            double e0 = 1.0e-12;
            for (int i = from; i < from + len && i < b.getNumSamples(); ++i) e0 += x[i] * x[i];
            double best = 0.0;
            for (int lag = minLag; lag <= maxLag + 1; ++lag)
            {
                double c = 0.0, e = 1.0e-12;
                for (int i = from; i < from + len && i + lag < b.getNumSamples(); ++i) { c += x[i] * x[i + lag]; e += x[i + lag] * x[i + lag]; }
                corr[(size_t) lag] = c / std::sqrt (e * e0);
                best = std::max (best, corr[(size_t) lag]);
            }
            // The first strong peak is the period (later peaks are whole multiples of it)
            for (int lag = minLag + 1; lag <= maxLag; ++lag)
                if (corr[(size_t) lag] >= 0.9 * best && corr[(size_t) lag] >= corr[(size_t) lag - 1] && corr[(size_t) lag] >= corr[(size_t) lag + 1])
                    return (float) (sr / lag);
            return 0.0f;
        }

        void guitarPackTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "recorded guitars:" << std::endl;
            const auto sr = 44100.0;
            auto load = [] (const juce::File& f)
            {
                juce::AudioBuffer<float> b;
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
                {
                    b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                }
                return b;
            };
            auto peakDb = [] (const juce::AudioBuffer<float>& b) { return juce::Decibels::gainToDecibels (b.getMagnitude (0, b.getNumSamples()), -120.0f); };
            auto rmsDb  = [] (const juce::AudioBuffer<float>& b) { return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples()), -120.0f); };
            auto oneNote = [] (te::MidiList& seq) { seq.addNote (52, te::BeatPosition(), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr); };   // E3, 164.8 Hz

            // 1. Songs from before: the built-in guitar track becomes the sampler, same settings
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                edit->ensureNumberOfAudioTracks (2);
                auto tracks = te::getAudioTracks (*edit);
                auto g = edit->getPluginCache().createNewPlugin (GuitarPlugin::xmlTypeName, {});
                dynamic_cast<GuitarPlugin&> (*g).sound = 1;
                dynamic_cast<GuitarPlugin&> (*g).volumeDb = -3.0f;
                tracks[1]->pluginList.insertPlugin (g, 0, nullptr);
                const auto changed = StudioEngine::upgradeBuiltInInstruments (*edit);
                auto* s = dynamic_cast<SamplerPlugin*> (StudioEngine::getInstrumentPlugin (*tracks[1]));
                const bool ok = changed == 1 && s != nullptr && s->instrumentId.get() == "guitarNylon" && std::abs (s->volumeDb.get() + 3.0f) < 0.01f
                             && StudioEngine::getInstrumentId (*tracks[1]) == "guitarNylon" && StudioEngine::upgradeBuiltInInstruments (*edit) == 0;
                std::cout << "  old song: built-in nylon guitar (-3 dB) now " << (s != nullptr ? s->getName() : juce::String ("?"))
                          << (s != nullptr ? " at " + juce::String (s->volumeDb.get(), 1) + " dB" : juce::String()) << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 2. Pack not downloaded: the sampler plays the built-in guitar, as loud as before
            const bool realPack = SoundPacks::isInstalled ("guitar-electric");
            if (! realPack)
            {
                const auto viaSampler = folder.getChildFile ("guitar_builtin_sampler.wav");
                const auto viaPlugin  = folder.getChildFile ("guitar_builtin_plugin.wav");
                // Four plucks: each pick is a little random, so the two renders can differ by up to about 2.5 dB
                // (3 dB is still "as loud as before" to the ear; a real mistake would be 6 dB or more)
                auto fourNotes = [] (te::MidiList& seq)
                {
                    for (int i = 0; i < 4; ++i)
                        seq.addNote (52, te::BeatPosition::fromBeats (i * 1.5), te::BeatDuration::fromBeats (1.2), 100, 0, nullptr);
                };
                render (engine, viaSampler, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "guitar"; }, fourNotes, 5.0);
                render (engine, viaPlugin, GuitarPlugin::xmlTypeName, [] (te::Plugin&) {}, fourNotes, 5.0);
                const auto a = load (viaSampler), b = load (viaPlugin);
                const auto f = a.getNumSamples() > 0 ? pitchOf (a, 4410, 8192, sr) : 0.0f;
                const bool ok = a.getNumSamples() > 0 && peakDb (a) > -30.0f && std::abs (rmsDb (a) - rmsDb (b)) < 3.0f
                             && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 164.81)) < 0.5;
                std::cout << "  not downloaded: built-in guitar, " << juce::String (rmsDb (a), 1) << " dB (plugin " << juce::String (rmsDb (b), 1)
                          << " dB), E3 heard at " << juce::String (f, 1) << " Hz" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. With the pack: recorded samples. A small test pack is made if the real one is not installed.
            const auto packFolder = SoundPacks::getPackFolder ("guitar-electric");
            if (! realPack)
            {
                packFolder.getChildFile ("samples").createDirectory();
                juce::String sfz ("<control> default_path=\n");
                for (int key : { 40, 52, 64 })
                {
                    const auto f = 440.0 * std::pow (2.0, (key - 69) / 12.0);
                    juce::AudioBuffer<float> b (2, (int) (sr * 2.0));
                    for (int i = 0; i < b.getNumSamples(); ++i)
                    {
                        double v = 0.0;
                        for (int k = 1; k <= 6; ++k) v += (0.5 / k) * std::sin (juce::MathConstants<double>::twoPi * f * k * i / sr) * std::exp (-i / sr * (2.0 + k));
                        b.setSample (0, i, (float) v); b.setSample (1, i, (float) v);
                    }
                    const auto wavFile = packFolder.getChildFile ("samples").getChildFile ("n" + juce::String (key) + ".wav");
                    if (auto w = WavFiles::writer (wavFile, sr, 2, 16))
                        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                    sfz << "<region> sample=samples/n" << key << ".wav lokey=" << (key - 6) << " hikey=" << (key + 5)
                        << " pitch_keycenter=" << key << " ampeg_release=0.2\n";
                }
                packFolder.getChildFile ("Clean.sfz").replaceWithText (sfz);
                packFolder.getChildFile ("pack.json").replaceWithText ("{ \"id\": \"guitar-electric\", \"version\": \"test\" }");
            }
            {
                const auto out = folder.getChildFile ("guitar_recorded.wav");
                juce::String status;
                juce::int64 memory = 0;
                render (engine, out, SamplerPlugin::xmlTypeName, [&] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "guitar"; },
                        oneNote, 3.0);
                {
                    // Status after loading
                    auto edit = te::createEmptyEdit (engine, juce::File());
                    edit->ensureNumberOfAudioTracks (1);
                    auto p = edit->getPluginCache().createNewPlugin (SamplerPlugin::xmlTypeName, {});
                    auto& s = dynamic_cast<SamplerPlugin&> (*p);
                    s.instrumentId = "guitar";
                    te::getAudioTracks (*edit)[0]->pluginList.insertPlugin (p, 0, nullptr);
                    for (int i = 0; i < 300 && s.getStatus() == SamplerPlugin::Status::loading; ++i)
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    status = s.getStatus() == SamplerPlugin::Status::ready ? "recorded samples" : s.getStatusText();
                    memory = s.getMemoryBytes();
                }
                const auto a = load (out);
                const auto f = a.getNumSamples() > 0 ? pitchOf (a, 4410, 8192, sr) : 0.0f;
                const bool ok = status == "recorded samples" && memory > 0 && a.getNumSamples() > 0 && peakDb (a) > -30.0f
                             && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 164.81)) < 0.5;
                std::cout << "  " << (realPack ? "guitar pack" : "test pack") << " installed: " << status << ", " << memory / 1024 << " KB, E3 heard at "
                          << juce::String (f, 1) << " Hz" << (ok ? "  ok" : "  FAILED") << std::endl;
            }
            if (! realPack)
                packFolder.deleteRecursively();

            // 4. The band's guitar uses the sampler now
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                const bool usesSampler = Instruments::find ("guitar") != nullptr && Instruments::find ("guitar")->kind == Instruments::Kind::sampler
                                      && juce::String (Instruments::find ("guitarNylon")->pack) == "guitar-nylon";
                std::cout << "  Clean Electric and Nylon guitars play from the sound packs" << (usesSampler ? "  ok" : "  FAILED") << std::endl;
            }
        }

        //======================================================================
        //  Plan Step 31: recorded African percussion (sound pack), built-in where it has no recording
        //======================================================================
        void percussionPackTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "recorded percussion:" << std::endl;
            const auto sr = 44100.0;
            auto load = [] (const juce::File& f)
            {
                juce::AudioBuffer<float> b;
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
                {
                    b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                }
                return b;
            };
            auto rmsDb = [] (const juce::AudioBuffer<float>& b, int from, int len)
            {
                if (from + len > b.getNumSamples()) return -120.0f;
                return juce::Decibels::gainToDecibels (b.getRMSLevel (0, from, len), -120.0f);
            };
            // Conga open at 0 s, djembe slap at 1 s (90 BPM: 1.5 beats a second)
            auto twoHits = [] (te::MidiList& seq)
            {
                seq.addNote (Percussion::congaOpen,  te::BeatPosition(), te::BeatDuration::fromBeats (0.5), 110, 0, nullptr);
                seq.addNote (Percussion::djembeSlap, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (0.5), 110, 0, nullptr);
            };

            // 1. Old songs: built-in percussion and balafon tracks move to the sampler
            {
                auto edit = te::createEmptyEdit (engine, juce::File());
                edit->ensureNumberOfAudioTracks (2);
                auto tracks = te::getAudioTracks (*edit);
                for (int i = 0; i < 2; ++i)
                {
                    auto p = edit->getPluginCache().createNewPlugin (PercussionPlugin::xmlTypeName, {});
                    dynamic_cast<PercussionPlugin&> (*p).mode = i;
                    dynamic_cast<PercussionPlugin&> (*p).volumeDb = -2.0f;
                    tracks[i]->pluginList.insertPlugin (p, 0, nullptr);
                }
                const auto changed = StudioEngine::upgradeBuiltInInstruments (*edit);
                auto* a = dynamic_cast<SamplerPlugin*> (StudioEngine::getInstrumentPlugin (*tracks[0]));
                auto* b = dynamic_cast<SamplerPlugin*> (StudioEngine::getInstrumentPlugin (*tracks[1]));
                const bool ok = changed == 2 && a != nullptr && b != nullptr && a->instrumentId.get() == "percussion" && b->instrumentId.get() == "balafon"
                             && std::abs (a->volumeDb.get() + 2.0f) < 0.01f;
                std::cout << "  old song: percussion and balafon tracks now play through the sampler" << (ok ? "  ok" : "  FAILED") << std::endl;
            }

            const bool realPack = SoundPacks::isInstalled ("percussion-african");

            // 2. Not downloaded: exactly the built-in percussion, as loud as before
            if (! realPack)
            {
                const auto viaSampler = folder.getChildFile ("perc_builtin_sampler.wav");
                const auto viaPlugin  = folder.getChildFile ("perc_builtin_plugin.wav");
                render (engine, viaSampler, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "percussion"; }, twoHits, 2.0);
                render (engine, viaPlugin, PercussionPlugin::xmlTypeName, [] (te::Plugin&) {}, twoHits, 2.0);
                const auto a = load (viaSampler), b = load (viaPlugin);
                const auto conga = rmsDb (a, 0, 8820), slap = rmsDb (a, 44100, 8820);
                const bool ok = conga > -40.0f && slap > -40.0f && std::abs (conga - rmsDb (b, 0, 8820)) < 2.0f && std::abs (slap - rmsDb (b, 44100, 8820)) < 2.0f;
                std::cout << "  not downloaded: conga " << juce::String (conga, 1) << " dB, djembe slap " << juce::String (slap, 1)
                          << " dB, same as before" << (ok ? "  ok" : "  FAILED") << std::endl;

                const auto bal = folder.getChildFile ("balafon_builtin_sampler.wav");
                render (engine, bal, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "balafon"; },
                        [] (te::MidiList& seq) { seq.addNote (64, te::BeatPosition(), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr); }, 2.0);
                const auto c = load (bal);
                const auto f = c.getNumSamples() > 0 ? pitchOf (c, 2205, 4096, sr) : 0.0f;
                const bool balOk = rmsDb (c, 0, 22050) > -45.0f && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 329.63)) < 0.6;
                std::cout << "  not downloaded: balafon E4 heard at " << juce::String (f, 1) << " Hz" << (balOk ? "  ok" : "  FAILED") << std::endl;
            }

            // 3. With the pack: the conga is the recording, the djembe (no recording) stays built-in
            const auto packFolder = SoundPacks::getPackFolder ("percussion-african");
            if (! realPack)
            {
                packFolder.getChildFile ("samples").createDirectory();
                // A recognisable "recording": a pure 523 Hz tone (no synth conga sounds like this)
                juce::AudioBuffer<float> b (2, (int) (sr * 0.5));
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const auto v = (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 523.25 * i / sr) * std::exp (-i / sr * 4.0));
                    b.setSample (0, i, v); b.setSample (1, i, v);
                }
                if (auto w = WavFiles::writer (packFolder.getChildFile ("samples").getChildFile ("conga.wav"), sr, 2, 16))
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                packFolder.getChildFile ("Percussion.sfz").replaceWithText ("<control> default_path=\n<region> sample=samples/conga.wav lokey=63 hikey=63 pitch_keycenter=63\n");
                packFolder.getChildFile ("Balafon.sfz").replaceWithText ("<control> default_path=\n<region> sample=samples/conga.wav lokey=72 hikey=72 pitch_keycenter=72\n");
                packFolder.getChildFile ("pack.json").replaceWithText ("{ \"id\": \"percussion-african\", \"version\": \"test\" }");
            }
            if (! realPack)
            {
                const auto out = folder.getChildFile ("perc_recorded.wav");
                render (engine, out, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "percussion"; }, twoHits, 2.0);
                const auto a = load (out);
                const auto f = a.getNumSamples() > 0 ? pitchOf (a, 1000, 4096, sr) : 0.0f;
                const auto slap = rmsDb (a, 44100, 8820);
                const bool ok = std::abs (12.0 * std::log2 (juce::jmax (1.0f, f) / 523.25)) < 0.3 && slap > -40.0f;
                std::cout << "  test pack installed: conga plays the recording (" << juce::String (f, 1) << " Hz), djembe slap stays built-in ("
                          << juce::String (slap, 1) << " dB)" << (ok ? "  ok" : "  FAILED") << std::endl;

                // Balafon: the recorded note, and a note the pack does not have still sounds (built-in)
                const auto bal = folder.getChildFile ("balafon_recorded.wav");
                render (engine, bal, SamplerPlugin::xmlTypeName, [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "balafon"; },
                        [] (te::MidiList& seq)
                        {
                            seq.addNote (72, te::BeatPosition(), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
                            seq.addNote (64, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
                        }, 2.0);
                const auto c = load (bal);
                const auto f1 = c.getNumSamples() > 0 ? pitchOf (c, 1000, 4096, sr) : 0.0f;
                const auto f2 = c.getNumSamples() > 0 ? pitchOf (c, 44100 + 2205, 4096, sr) : 0.0f;
                const bool balOk = std::abs (12.0 * std::log2 (juce::jmax (1.0f, f1) / 523.25)) < 0.3 && std::abs (12.0 * std::log2 (juce::jmax (1.0f, f2) / 329.63)) < 0.6;
                std::cout << "  balafon: recorded C5 at " << juce::String (f1, 1) << " Hz, built-in E4 at " << juce::String (f2, 1) << " Hz" << (balOk ? "  ok" : "  FAILED") << std::endl;
                packFolder.deleteRecursively();
            }
        }

        //======================================================================
        //  Plan Step 26: track names follow the instrument
        //======================================================================
        void trackNameTests (te::Engine& engine)
        {
            std::cout << "track names:" << std::endl;
            auto edit = te::createEmptyEdit (engine, juce::File());
            edit->ensureNumberOfAudioTracks (5);
            auto tracks = te::getAudioTracks (*edit);
            tracks[0]->setName ("Organ");
            tracks[1]->setName ("Instrument 6");
            tracks[2]->setName ("Sister Grace solo");
            tracks[3]->setName ("Piano 2");
            tracks[4]->setName ("Track 5");

            const bool names = StudioEngine::trackNameFor ("grand") == "Piano" && StudioEngine::trackNameFor ("bassPick") == "Bass"
                            && StudioEngine::trackNameFor ("percussion") == "Percussion" && StudioEngine::trackNameFor ("guitarNylon") == "Guitar";
            std::cout << "  instrument names: Piano, Bass, Percussion, Guitar" << (names ? "  ok" : "  FAILED") << std::endl;

            const bool automatic = StudioEngine::hasAutomaticName (*tracks[0]) && StudioEngine::hasAutomaticName (*tracks[1])
                                && ! StudioEngine::hasAutomaticName (*tracks[2]) && StudioEngine::hasAutomaticName (*tracks[3])
                                && StudioEngine::hasAutomaticName (*tracks[4]);
            std::cout << "  \"Organ\", \"Instrument 6\", \"Piano 2\" are automatic; \"Sister Grace solo\" is yours" << (automatic ? "  ok" : "  FAILED") << std::endl;

            StudioEngine::nameAfterInstrument (*tracks[1], "Organ");     // another organ: "Organ 2"
            StudioEngine::nameAfterInstrument (*tracks[2], "Bass");      // your own name stays
            StudioEngine::nameAfterInstrument (*tracks[3], "Guitar");    // piano changed to guitar
            StudioEngine::nameAfterInstrument (*tracks[0], "Organ");     // same instrument: unchanged
            const bool renamed = tracks[0]->getName() == "Organ" && tracks[1]->getName() == "Organ 2"
                              && tracks[2]->getName() == "Sister Grace solo" && tracks[3]->getName() == "Guitar";
            std::cout << "  renamed: " << tracks[0]->getName() << ", " << tracks[1]->getName() << ", " << tracks[2]->getName()
                      << ", " << tracks[3]->getName() << (renamed ? "  ok" : "  FAILED") << std::endl;

            const bool unique = StudioEngine::uniqueTrackName (*edit, "Organ") == "Organ 3" && StudioEngine::uniqueTrackName (*edit, "Drums") == "Drums";
            std::cout << "  a new organ track: " << StudioEngine::uniqueTrackName (*edit, "Organ") << (unique ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  Plan Step 25: disk clean-up when a song opens
        //======================================================================
        void songFilesTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "song files clean-up:" << std::endl;
            const auto song = folder.getChildFile ("CleanupSong");
            song.deleteRecursively();
            const auto audio = song.getChildFile ("Audio");
            auto make = [&] (const juce::File& f, int seconds)
            {
                f.getParentDirectory().createDirectory();
                juce::AudioBuffer<float> b (2, 44100 * seconds);
                b.clear();
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.1f * std::sin (i * 0.05f));
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f);
                auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (24));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                return f;
            };
            const auto take = make (audio.getChildFile ("Lead take.wav"), 2);
            const auto imported = make (audio.getChildFile ("Imported song (not in any clip).wav"), 1);
            const auto loopCopy = make (audio.getChildFile ("Following").getChildFile ("Loop - 100bpm.wav"), 1);
            juce::Array<juce::File> stemsNow, stemsOld;
            for (auto* n : { "Voice", "Drums", "Bass", "Other" })
            {
                stemsNow.add (make (audio.getChildFile ("Stems").getChildFile (juce::String ("Lead take - ") + n + "2.wav"), 2));
                stemsOld.add (make (audio.getChildFile ("Stems").getChildFile (juce::String ("Lead take - ") + n + ".wav"), 2));
            }
            const auto oldHarmony = make (audio.getChildFile ("Harmony").getChildFile ("Lead take - Alto.wav"), 1);
            const auto nestedOld = make (audio.getChildFile ("Timed").getChildFile ("Harmony").getChildFile ("Lead take - timed - Tenor.wav"), 1);
            const auto timedNow = make (audio.getChildFile ("Timed").getChildFile ("Lead take - timed.wav"), 2);
            const auto stretchedOriginal = make (audio.getChildFile ("Tempo").getChildFile ("Lead take - timed @ 100 (from 80).wav"), 2);

            auto editFile = song.getChildFile ("project.tracktionedit");
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (5);
            auto tracks = te::getAudioTracks (*edit);
            // The lead: timing-corrected (plays the Timed file, remembers the original take)
            auto lead = tracks[0]->insertWaveClip ("lead", timedNow, { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);
            lead->state.setProperty ("gpsTimingSource", take.getFullPathName(), nullptr);
            lead->state.setProperty ("gpsRecMade", stretchedOriginal.getFullPathName(), nullptr);
            for (int i = 0; i < 4; ++i)
                tracks[i + 1]->insertWaveClip ("stem", stemsNow[i], { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);

            juce::int64 expectBytes = 0;
            for (auto& f : stemsOld) expectBytes += f.getSize();
            expectBytes += oldHarmony.getSize() + nestedOld.getSize();

            const auto r = SongFiles::tidy (*edit);
            bool keptAll = take.existsAsFile() && imported.existsAsFile() && loopCopy.existsAsFile() && timedNow.existsAsFile() && stretchedOriginal.existsAsFile();
            for (auto& f : stemsNow) keptAll = keptAll && f.existsAsFile();
            bool goneAll = ! oldHarmony.existsAsFile() && ! nestedOld.existsAsFile();
            for (auto& f : stemsOld) goneAll = goneAll && ! f.existsAsFile();
            const bool emptyFoldersGone = ! audio.getChildFile ("Harmony").exists() && ! audio.getChildFile ("Timed").getChildFile ("Harmony").exists();
            std::cout << "  deleted " << r.files << " unused files (" << SongFiles::describeSize (r.bytes) << "), kept every file in use, the take, imported files and loops"
                      << (r.files == 6 && r.bytes == expectBytes && keptAll && goneAll && emptyFoldersGone ? "  ok" : "  FAILED") << std::endl;

            // Opening again: nothing more to clean
            const auto again = SongFiles::tidy (*edit);
            std::cout << "  opening again: " << again.files << " files" << (again.files == 0 ? "  ok" : "  FAILED") << std::endl;
        }

        //======================================================================
        //  Plan Step 14: group buses and sidechain ducking
        //======================================================================
        void busTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "buses and sidechain:" << std::endl;
            const double sr = 44100.0, seconds = 4.0;

            auto writeWav = [&] (const juce::File& f, std::function<float (int)> fn)
            {
                const int len = (int) (seconds * sr);
                juce::AudioBuffer<float> b (1, len);
                for (int i = 0; i < len; ++i) b.setSample (0, i, fn (i));
                f.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, (int) (1), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            };
            const auto twoPi = juce::MathConstants<double>::twoPi;
            const auto alto = folder.getChildFile ("bus_alto.wav"), tenor = folder.getChildFile ("bus_tenor.wav");
            const auto bass = folder.getChildFile ("duck_bass.wav"), kick = folder.getChildFile ("duck_kick.wav");
            writeWav (alto,  [&] (int i) { return (float) (0.2 * std::sin (twoPi * 440.0 * i / sr)); });
            writeWav (tenor, [&] (int i) { return (float) (0.2 * std::sin (twoPi * 330.0 * i / sr)); });
            writeWav (bass,  [&] (int i) { return (float) (0.3 * std::sin (twoPi * 80.0 * i / sr)); });
            juce::Random rnd (3);
            writeWav (kick,  [&] (int i)
            {
                const double t = std::fmod (i / sr, 0.5);           // a hit every half second
                return t < 0.12 ? (float) ((rnd.nextFloat() * 2.0f - 1.0f) * 0.7 * std::exp (-t * 25.0)) : 0.0f;
            });

            auto editFile = folder.getChildFile ("buses.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (4);
            auto tracks = te::getAudioTracks (*edit);
            const te::ClipPosition whole { { te::TimePosition(), te::TimePosition::fromSeconds (seconds) }, {} };
            tracks[0]->insertWaveClip ("alto", alto, whole, false);
            tracks[1]->insertWaveClip ("tenor", tenor, whole, false);

            auto renderTo = [&] (const juce::File& out, juce::Array<te::Track*> only = {})
            {
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.destFile = out;
                if (! only.isEmpty()) p.tracksToDo = te::toBitSet (only);
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            };

            const auto before = folder.getChildFile ("bus_before.wav");
            renderTo (before);
            const auto lBefore = bandDb (before, 0.5, 3.5, 200.0, 1000.0);

            // An empty bus, both voices into it: the same sound
            auto* bus = Mixing::createGroupBus (*edit, (int) Mixing::busKinds().size() - 1);
            Mixing::routeToBus (*tracks[0], bus);
            Mixing::routeToBus (*tracks[1], bus);
            std::cout << "  bus \"" << bus->getName() << "\" has " << Mixing::getBusMembers (*bus).size() << " tracks; song tracks listed: "
                      << Mixing::getSongTracks (*edit).size() << (Mixing::getBusMembers (*bus).size() == 2 && Mixing::getSongTracks (*edit).size() == 4 ? "  ok" : "  FAILED") << std::endl;
            const auto through = folder.getChildFile ("bus_through.wav");
            renderTo (through);
            const auto lThrough = bandDb (through, 0.5, 3.5, 200.0, 1000.0);
            std::cout << "  through the bus: " << juce::String (lThrough - lBefore, 2) << " dB (want 0)"
                      << (std::abs (lThrough - lBefore) < 0.2 ? "  ok" : "  FAILED") << std::endl;

            // The bus fader moves both voices
            bus->getVolumePlugin()->setVolumeDb (-6.0f);
            const auto down = folder.getChildFile ("bus_down.wav");
            renderTo (down);
            const auto lDown = bandDb (down, 0.5, 3.5, 200.0, 1000.0);
            std::cout << "  bus fader -6 dB: " << juce::String (lDown - lBefore, 2) << " dB"
                      << (std::abs (lDown - lBefore + 6.0) < 0.3 ? "  ok" : "  FAILED") << std::endl;

            // Stem of the bus (as the export does it)
            juce::Array<te::Track*> stem { bus };
            for (auto* m : Mixing::getBusMembers (*bus)) stem.add (m);
            const auto stemFile = folder.getChildFile ("bus_stem.wav");
            renderTo (stemFile, stem);
            const auto lStem = bandDb (stemFile, 0.5, 3.5, 200.0, 1000.0);
            std::cout << "  bus as a stem: " << juce::String (lStem - lDown, 2) << " dB against the mix"
                      << (std::abs (lStem - lDown) < 0.3 ? "  ok" : "  FAILED") << std::endl;

            // A preset bus gets its effects; deleting a bus sends its tracks back to the master
            auto* choir = Mixing::createGroupBus (*edit, 0);
            int fx = 0;
            for (auto* q : choir->pluginList.getPlugins()) if (! Mixing::isMixerPlugin (*q)) ++fx;
            std::cout << "  \"" << choir->getName() << "\" comes with " << fx << " effects" << (fx == 2 ? "  ok" : "  FAILED") << std::endl;
            Mixing::deleteGroupBus (*bus);
            std::cout << "  bus deleted: tracks back to the master "
                      << (Mixing::getBusOf (*tracks[0]) == nullptr && Mixing::getBusOf (*tracks[1]) == nullptr ? "ok" : "FAILED") << std::endl;
            Mixing::deleteGroupBus (*choir);

            // Sidechain: the kick pushes the bass down
            tracks[0]->setMute (true);
            tracks[1]->setMute (true);
            tracks[2]->insertWaveClip ("bass", bass, whole, false);
            tracks[3]->insertWaveClip ("kick", kick, whole, false);
            auto dip = [&] (const juce::File& f)
            {
                // Bass level during the kicks (first 60 ms of each) against between them
                double on = 0.0, off = 0.0;
                for (int k = 1; k < 7; ++k)
                {
                    on  += bandDb (f, k * 0.5 + 0.01, k * 0.5 + 0.06, 40.0, 120.0);
                    off += bandDb (f, k * 0.5 + 0.30, k * 0.5 + 0.45, 40.0, 120.0);
                }
                return (on - off) / 6.0;
            };
            const auto dry = folder.getChildFile ("duck_off.wav");
            renderTo (dry);
            Mixing::setDucking (*tracks[2], tracks[3], 1);
            const auto ducked = folder.getChildFile ("duck_on.wav");
            renderTo (ducked);
            const auto dipOff = dip (dry), dipOn = dip (ducked);
            std::cout << "  bass under the kick: " << juce::String (dipOff, 1) << " dB without, " << juce::String (dipOn, 1)
                      << " dB with ducking" << (dipOn < dipOff - 3.0 ? "  ok" : "  FAILED") << std::endl;
            std::cout << "  ducking source: " << (Mixing::getDuckingSource (*tracks[2]) == tracks[3] ? "ok" : "FAILED")
                      << ", kind \"" << Mixing::duckKinds()[(size_t) Mixing::getDuckingKind (*tracks[2])].name << "\"" << std::endl;
            Mixing::setDucking (*tracks[2], nullptr, 0);
            std::cout << "  ducking off: " << (Mixing::findDucker (*tracks[2]) == nullptr ? "ok" : "FAILED") << std::endl;
        }

        //======================================================================
        //  Plan Step 16: analysers and the reference track
        //======================================================================
        void analyserTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "analyser and reference:" << std::endl;
            const double sr = 44100.0, seconds = 6.0;
            const int len = (int) (sr * seconds);
            const auto twoPi = juce::MathConstants<double>::twoPi;

            auto writeStereo = [&] (const juce::File& f, std::function<std::pair<float, float> (int)> fn)
            {
                juce::AudioBuffer<float> b (2, len);
                for (int i = 0; i < len; ++i) { auto [l, r] = fn (i); b.setSample (0, i, l); b.setSample (1, i, r); }
                f.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (f, sr, (int) (2), 24).release());
                w->writeFromAudioSampleBuffer (b, 0, len);
            };

            // A 1 kHz tone: the spectrum peaks at 1 kHz, mono, centred
            const auto tone = folder.getChildFile ("an_tone.wav");
            writeStereo (tone, [&] (int i) { const auto v = (float) (0.5 * std::sin (twoPi * 1000.0 * i / sr)); return std::pair { v, v }; });
            auto a = Analysis::analyseFile (tone);
            int peakBand = 0;
            for (int b = 1; b < (int) a.spectrum.db.size(); ++b) if (a.spectrum.db[(size_t) b] > a.spectrum.db[(size_t) peakBand]) peakBand = b;
            const auto peakHz = Analysis::bandCentres()[(size_t) peakBand];
            std::cout << "  1 kHz tone: spectrum peak at " << juce::roundToInt (peakHz) << " Hz, phase " << juce::String (a.correlation, 2)
                      << ", width " << juce::String (a.width, 2) << ", " << juce::String (a.lufs, 1) << " LUFS"
                      << (std::abs (peakHz - 1000.0f) < 120.0f && a.correlation > 0.99f && a.width < 0.01f ? "  ok" : "  FAILED") << std::endl;

            // Out of phase and wide
            const auto anti = folder.getChildFile ("an_antiphase.wav");
            writeStereo (anti, [&] (int i) { const auto v = (float) (0.3 * std::sin (twoPi * 300.0 * i / sr)); return std::pair { v, -v }; });
            const auto b = Analysis::analyseFile (anti);
            std::cout << "  out of phase: phase " << juce::String (b.correlation, 2) << (b.correlation < -0.99f ? "  ok" : "  FAILED") << std::endl;

            // Two noises: a "reference" (flat) and a "mix" with 6 dB more bass and quieter
            juce::Random rnd (11);
            const auto refFile = folder.getChildFile ("an_reference.wav"), mixFile = folder.getChildFile ("an_mix.wav");
            std::vector<float> noiseL ((size_t) len), noiseR ((size_t) len);
            for (int i = 0; i < len; ++i) { noiseL[(size_t) i] = rnd.nextFloat() * 2.0f - 1.0f; noiseR[(size_t) i] = rnd.nextFloat() * 2.0f - 1.0f; }
            writeStereo (refFile, [&] (int i) { return std::pair { 0.25f * noiseL[(size_t) i], 0.25f * noiseR[(size_t) i] }; });
            {
                juce::IIRFilter shelfL, shelfR;
                shelfL.setCoefficients (juce::IIRCoefficients::makeLowShelf (sr, 120.0, 0.7, juce::Decibels::decibelsToGain (8.0f)));
                shelfR.setCoefficients (juce::IIRCoefficients::makeLowShelf (sr, 120.0, 0.7, juce::Decibels::decibelsToGain (8.0f)));
                writeStereo (mixFile, [&] (int i)
                {
                    return std::pair { 0.08f * shelfL.processSingleSampleRaw (noiseL[(size_t) i]), 0.08f * shelfR.processSingleSampleRaw (noiseR[(size_t) i]) };
                });
            }
            const auto ref = Analysis::analyseFile (refFile), mix = Analysis::analyseFile (mixFile);
            const auto lines = Analysis::describeDifferences (mix, ref);
            std::cout << "  noise with more bass against flat noise:" << std::endl;
            for (auto& l : lines) std::cout << "    " << l << std::endl;
            const bool saysBass = lines[0].startsWith ("Bass:") && lines[0].contains ("more");
            bool saysQuieter = false;
            for (auto& l : lines) saysQuieter = saysQuieter || l.contains ("quieter");
            std::cout << "  finds the extra bass and the lower loudness: " << (saysBass && saysQuieter ? "ok" : "FAILED")
                      << "  (wide noise: phase " << juce::String (ref.correlation, 2) << ", width " << juce::String (ref.width, 2) << ")" << std::endl;

            // The plugin: exports never contain the reference
            auto editFile = folder.getChildFile ("analyser.tracktionedit");
            editFile.deleteFile();
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->editFileRetriever = [editFile] { return editFile; };
            te::EditFileOperations (*edit).save (true, true, false);
            edit->ensureNumberOfAudioTracks (1);
            te::getAudioTracks (*edit)[0]->insertWaveClip ("mix", mixFile, { { te::TimePosition(), te::TimePosition::fromSeconds (seconds) }, {} }, false);

            auto renderTo = [&] (const juce::File& out)
            {
                te::Renderer::Parameters p (*edit);
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 24;
                p.canRenderInMono = false;
                p.useMasterPlugins = true;
                p.destFile = out;
                out.deleteFile();
                bool finished = false;
                auto handle = te::EditRenderer::render (p, [&finished] (tl::expected<juce::File, std::string>) { finished = true; });
                for (int i = 0; i < 3000 && ! finished; ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            };
            const auto without = folder.getChildFile ("an_export_without.wav");
            renderTo (without);
            auto* an = AnalyserPlugin::addTo (*edit);
            an->loadReference (refFile);
            for (int i = 0; i < 500 && ! an->isReferenceReady(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            an->referenceGainDb = mix.lufs - ref.lufs;
            an->listenToReference = true;
            const auto with = folder.getChildFile ("an_export_with_reference_on.wav");
            renderTo (with);
            const auto d = bandDb (with, 0.5, 5.5, 20.0, 20000.0) - bandDb (without, 0.5, 5.5, 20.0, 20000.0);
            std::cout << "  reference loaded: " << (an->isReferenceReady() ? "yes" : "no") << ", " << juce::String (an->getReferenceLength(), 1)
                      << " s; export with B switched on is unchanged: " << juce::String (d, 3) << " dB" << (an->isReferenceReady() && std::abs (d) < 0.01 ? "  ok" : "  FAILED") << std::endl;

            // Live: with B on, the plugin plays the reference at the matched level
            an->initialise ({ te::TimePosition(), sr, 512 });
            juce::AudioBuffer<float> block (2, 512);
            double heard = 0.0, refPart = 0.0;
            for (int k = 0; k < 400; ++k)
            {
                block.clear();          // the mix is silent here: what comes out is the reference
                const auto t0 = 1.0 + k * 512 / sr;
                te::PluginRenderContext ctx (&block, juce::AudioChannelSet::stereo(), 0, 512, nullptr, 0.0,
                                             { te::TimePosition::fromSeconds (t0), te::TimePosition::fromSeconds (t0 + 512 / sr) },
                                             true, false, false, false);
                an->applyToBuffer (ctx);
                if (k > 20) { heard += block.getRMSLevel (0, 0, 512); refPart += 1.0; }
            }
            const auto heardDb = juce::Decibels::gainToDecibels ((float) (heard / refPart));
            const auto expectDb = juce::Decibels::gainToDecibels (0.25f / std::sqrt (3.0f)) + an->referenceGainDb.load();
            std::cout << "  B while playing: " << juce::String (heardDb, 1) << " dB (want " << juce::String (expectDb, 1) << ")"
                      << (std::abs (heardDb - expectDb) < 0.5f ? "  ok" : "  FAILED") << std::endl;
            an->listenToReference = false;
            for (int k = 0; k < 10; ++k)
            {
                block.clear();
                te::PluginRenderContext ctx (&block, juce::AudioChannelSet::stereo(), 0, 512, nullptr, 0.0,
                                             { te::TimePosition::fromSeconds (3.0), te::TimePosition::fromSeconds (3.0 + 512 / sr) }, true, false, false, false);
                an->applyToBuffer (ctx);
            }
            std::cout << "  back to A: " << (block.getMagnitude (0, 0, 512) < 1.0e-6f ? "ok" : "FAILED") << std::endl;
            float tmpL[64], tmpR[64];
            std::cout << "  live sound reaches the screen: " << (an->readLive (tmpL, tmpR, 64) == 64 ? "ok" : "FAILED") << std::endl;
        }

        //======================================================================
        //  Plan Step 18: release package
        //======================================================================
        juce::StringArray id3Frames (const juce::File& mp3)
        {
            juce::StringArray frames;
            juce::MemoryBlock data;
            if (! mp3.loadFileAsData (data) || data.getSize() < 10) return frames;
            const auto* b = static_cast<const juce::uint8*> (data.getData());
            if (b[0] != 'I' || b[1] != 'D' || b[2] != '3') return frames;
            const int version = b[3];
            const auto size = (b[6] << 21) | (b[7] << 14) | (b[8] << 7) | b[9];
            size_t pos = 10;
            while (pos + 10 < (size_t) size + 10 && pos + 10 < data.getSize())
            {
                const juce::String id (reinterpret_cast<const char*> (b + pos), 4);
                if (b[pos] == 0) break;
                const auto fs = version == 4 ? (juce::uint32) ((b[pos + 4] << 21) | (b[pos + 5] << 14) | (b[pos + 6] << 7) | b[pos + 7])
                                             : (juce::uint32) ((b[pos + 4] << 24) | (b[pos + 5] << 16) | (b[pos + 6] << 8) | b[pos + 7]);
                frames.add (id);
                pos += 10 + fs;
            }
            return frames;
        }

        void releaseTests (const juce::File& folder)
        {
            std::cout << "release package:" << std::endl;
            juce::String clean;
            const bool isrcOk = Release::checkIsrc ("CM-ABC-26-00001", clean) && clean == "CMABC2600001"
                                && Release::checkIsrc ("USRC17607839", clean) && ! Release::checkIsrc ("CM-ABC-26-0001", clean)
                                && ! Release::checkIsrc ("12ABC2600001", clean);
            std::cout << "  ISRC check: " << (isrcOk ? "ok" : "FAILED") << std::endl;
            const bool upcOk = Release::checkUpc ("036000291452", clean) && Release::checkUpc ("4006381333931", clean)
                               && ! Release::checkUpc ("036000291453", clean) && ! Release::checkUpc ("12345", clean);
            std::cout << "  UPC check digit: " << (upcOk ? "ok" : "FAILED") << std::endl;

            // Covers
            auto makeImage = [&] (const juce::String& name, int w, int h, bool png)
            {
                juce::Image img (juce::Image::RGB, w, h, true);
                juce::Graphics g (img);
                g.setGradientFill (juce::ColourGradient (juce::Colours::gold, 0, 0, juce::Colours::darkblue, (float) w, (float) h, false));
                g.fillAll();
                const auto f = folder.getChildFile (name);
                f.deleteFile();
                juce::FileOutputStream out (f);
                if (png) juce::PNGImageFormat().writeImageToStream (img, out);
                else     juce::JPEGImageFormat().writeImageToStream (img, out);
                return f;
            };
            const auto good = makeImage ("cover_3000.jpg", 3000, 3000, false);
            const auto big = makeImage ("cover_4000.png", 4000, 4000, true);
            const auto wide = makeImage ("cover_wide.jpg", 2000, 1000, false);
            const auto small = makeImage ("cover_small.jpg", 1000, 1000, false);
            const bool coversOk = Release::checkCover (good).usable && Release::checkCover (big).usable
                                  && ! Release::checkCover (wide).usable && ! Release::checkCover (small).usable;
            std::cout << "  cover checks (3000 ok, 4000 ok, not square refused, too small refused): " << (coversOk ? "ok" : "FAILED") << std::endl;
            juce::String problem;
            const auto out = folder.getChildFile ("cover_out.jpg");
            const bool wrote = Release::writeCover (big, out, problem);
            const auto outInfo = Release::checkCover (out);
            std::cout << "  4000 x 4000 PNG saved as " << outInfo.width << " x " << outInfo.height << " " << outInfo.format
                      << (wrote && outInfo.width == 3000 && outInfo.height == 3000 && outInfo.format == "jpg" ? "  ok" : "  FAILED") << std::endl;

            // Details and checks
            Song song;
            song.title = "Jehovah Is Faithful";
            song.key = "Ab major";
            song.tempo = 76;
            song.sections.push_back ({ "Verse", "You are faithful, Lord\nYou never fail" });
            song.sections.push_back ({ "Chorus", "Jehovah is faithful" });
            auto info = Release::Info::fromSong (song, "Minister Kemamah");
            std::cout << "  filled from the song: \"" << info.title << "\", " << info.artist << ", lyrics " << juce::StringArray::fromLines (info.lyrics).size()
                      << " lines, " << info.pLine << (info.title == song.title && info.lyrics.contains ("faithful") && info.pLine.contains ("Minister Kemamah") ? "  ok" : "  FAILED") << std::endl;
            info.title = "Jehovah Is Faithful feat. Choir";
            info.coverPath = good.getFullPathName();
            info.songwriters = "Johnathan Nembuanyi";
            auto checks = Release::check (info);
            std::cout << "  \"feat.\" in the title is refused: " << (Release::hasProblems (checks) ? "ok" : "FAILED") << std::endl;
            info.title = "Jehovah Is Faithful";
            info.featured = "Choir";
            checks = Release::check (info);
            std::cout << "  fixed: " << (Release::hasProblems (checks) ? "FAILED" : "ok (no red lines)") << std::endl;

            Analysis::FileAnalysis master;
            master.ok = true; master.seconds = 245; master.lufs = -9.5f; master.truePeakDb = 0.3f;
            checks = Release::check (info, &master, 3.5);
            int problems = 0, warnings = 0;
            for (auto& c : checks) { if (c.level == Release::Level::problem) ++problems; if (c.level == Release::Level::warning) ++warnings; }
            std::cout << "  clipping master and 3.5 s of silence are caught: " << problems << " red, " << warnings << " orange"
                      << (problems >= 1 && warnings >= 1 ? "  ok" : "  FAILED") << std::endl;

            const auto saved = Release::Info::fromSong ([&] { auto s2 = song; s2.release = info.toVar(); return Song::fromVar (s2.toVar()); }(), "Someone");
            std::cout << "  details saved with the song: " << (saved.featured == "Choir" && saved.songwriters == info.songwriters && saved.artist == "Minister Kemamah" ? "ok" : "FAILED") << std::endl;
            const auto details = Release::detailsText (info, master, song);
            std::cout << "  details sheet: " << juce::StringArray::fromLines (details).size() << " lines"
                      << (details.contains ("Songwriters") && details.contains ("Ab major") ? "  ok" : "  FAILED") << std::endl;

            // MP3 with the details and the cover inside (accents included)
            if (Mp3Encoder::isAvailable())
            {
                const auto wav = folder.getChildFile ("release_tone.wav");
                {
                    juce::AudioBuffer<float> b (2, 44100 * 2);
                    for (int i = 0; i < b.getNumSamples(); ++i)
                        b.setSample (0, i, (float) (0.3 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / 44100.0))), b.setSample (1, i, b.getSample (0, i));
                    wav.deleteFile();
                    juce::WavAudioFormat fmt;
                    std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (wav, 44100.0, (int) (2), 24).release());
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
                Mp3Encoder::Tags tags;
                tags.title = juce::String::fromUTF8 ("J\xc3\xa9sus est l\xc3\xa0");
                tags.artist = "Minister Kemamah";
                tags.year = "2026";
                tags.genre = "Gospel";
                tags.composer = "Johnathan Nembuanyi";
                tags.copyright = juce::String::fromUTF8 ("\xc2\xa9 2026 Minister Kemamah");
                tags.isrc = "CMABC2600001";
                out.loadFileAsData (tags.coverArt);
                const auto mp3 = folder.getChildFile ("release_tone.mp3");
                const auto r = Mp3Encoder::encode (wav, mp3, 320, tags);
                const auto frames = id3Frames (mp3);
                bool all = r.wasOk();
                for (auto f : { "TIT2", "TPE1", "TCOM", "TCOP", "TSRC", "APIC", "TCON" })
                    all = all && frames.contains (f);
                std::cout << "  MP3 tags: " << frames.joinIntoString (" ") << (all ? "  ok" : "  FAILED") << std::endl;
            }
            else
                std::cout << "  MP3 tags: skipped (no MP3 encoder in this build)" << std::endl;
        }

        void mySoundsTests (te::Engine& engine, const juce::File& folder)
        {
            std::cout << "my sounds:" << std::endl;
            const auto tone = folder.getChildFile ("mysound_a3.wav");     // 220 Hz = A3 (57)
            writeTone (tone, 220.0, 1.5);
            const auto clicks = folder.getChildFile ("mysound_hit.wav");
            writeClickLoop (clicks, 120.0, 1);
            const auto root = MySounds::detectRootNote (tone);
            std::cout << "  detected note of the tone: " << MySounds::keyName (root) << (root == 57 ? "  ok" : "  FAILED") << std::endl;
            const auto noRoot = MySounds::detectRootNote (clicks);
            std::cout << "  click (no clear note): " << noRoot << std::endl;

            render (engine, folder.getChildFile ("mysounds.wav"), SamplerPlugin::xmlTypeName,
                    [&] (te::Plugin& p)
                    {
                        auto& s = dynamic_cast<SamplerPlugin&> (p);
                        s.instrumentId = "mysounds";
                        auto hit = MySounds::add (s.state, clicks, nullptr);
                        auto mel = MySounds::add (s.state, tone, nullptr);
                        MySounds::setMode (mel, MySounds::Mode::melodic, nullptr);
                        std::cout << "  hit on " << MySounds::keyName ((int) hit["key"]) << ", melodic from "
                                  << MySounds::keyName ((int) mel["key"]) << std::endl;
                        // Give the loader time
                        for (int i = 0; i < 200 && s.getStatus() != SamplerPlugin::Status::ready; ++i)
                            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                        std::cout << "  sampler: " << (s.getStatus() == SamplerPlugin::Status::ready ? "ready" : "FAILED to load") << std::endl;
                    },
                    [] (te::MidiList& seq)
                    {
                        seq.addNote (48, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (0.25), 110, 0, nullptr);  // the hit (C3)
                        seq.addNote (69, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (1.5), 100, 0, nullptr);   // A4: an octave up
                        seq.addNote (64, te::BeatPosition::fromBeats (4.0), te::BeatDuration::fromBeats (1.5), 100, 0, nullptr);   // E4: a fifth up
                    }, 5.0);
        }
    }

    //==========================================================================
    //  Step 27: everything the tests print also goes to test-results.txt in the
    //  test folder (a Windows app has no console), with a summary at the end.
    //==========================================================================
    namespace
    {
        int lastFailures = 0;

        struct ResultsFile : std::streambuf
        {
            explicit ResultsFile (const juce::File& f)
                : file (f), screen (std::cout.rdbuf())
            {
                file.deleteFile();
                stream = std::make_unique<juce::FileOutputStream> (file);
                std::cout.rdbuf (this);
            }

            ~ResultsFile() override
            {
                flushLine();
                std::cout.rdbuf (screen);
                lastFailures = failed;
                const auto summary = "Summary: " + juce::String (passed) + " ok, " + juce::String (failed) + " FAILED";
                std::cout << summary << std::endl;
                if (stream != nullptr && stream->openedOk())
                {
                    stream->writeText (summary + "\n", false, false, nullptr);
                    stream->flush();
                }
            }

            int_type overflow (int_type c) override
            {
                if (c == traits_type::eof())
                    return traits_type::not_eof (c);
                screen->sputc ((char) c);
                if (c == '\n')
                    flushLine();
                else
                    line += (char) c;
                return c;
            }

            int sync() override
            {
                screen->pubsync();
                if (stream != nullptr) stream->flush();
                return 0;
            }

        private:
            void flushLine()
            {
                if (line.empty())
                    return;
                const juce::String text (juce::CharPointer_UTF8 (line.c_str()));
                if (text.contains ("FAILED"))                    ++failed;
                else if (text.contains ("  ok") || text.trimEnd().endsWith (" ok")) ++passed;
                if (stream != nullptr && stream->openedOk())
                {
                    stream->writeText (text + "\n", false, false, nullptr);
                    stream->flush();          // keep what was written if the app crashes
                }
                line.clear();
            }

            juce::File file;
            std::streambuf* screen;
            std::unique_ptr<juce::FileOutputStream> stream;
            std::string line;
            int passed = 0, failed = 0;
        };
    }

    //==========================================================================
    //  1.21: the phone remote (a real StudioEngine, before the test engine exists)
    //==========================================================================
    void midiTests (const juce::File& folder)
    {
        std::cout << "MIDI files in and out (1.27):" << std::endl;
        auto ok = [] (bool good, const juce::String& what) { std::cout << "  " << what << (good ? "  ok" : "  FAILED") << std::endl; };
        auto near = [] (double a, double b, double tol = 0.01) { return std::abs (a - b) < tol; };
        const auto dir = folder.getChildFile ("midi_files");
        dir.deleteRecursively();
        dir.createDirectory();

        // A file like one from another studio: a conductor track, piano with sustain pedal, strings, drums on channel 10
        const int tpq = 480;
        auto at = [tpq] (double q) { return q * tpq; };
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (tpq);
        {
            juce::MidiMessageSequence c;
            c.addEvent (juce::MidiMessage::tempoMetaEvent (60000000 / 72), 0);
            c.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
            c.addEvent (juce::MidiMessage::keySignatureMetaEvent (2, false), 0);          // D major
            c.addEvent (juce::MidiMessage::textMetaEvent (6, "Verse"), 0);
            c.addEvent (juce::MidiMessage::textMetaEvent (6, "Chorus"), at (16));
            c.addEvent (juce::MidiMessage::tempoMetaEvent (60000000 / 96), at (32));     // the last part is faster
            c.addEvent (juce::MidiMessage::timeSignatureMetaEvent (3, 4), at (48));       // and in 3/4
            mf.addTrack (c);
        }
        auto part = [&] (const char* name, int ch, int program, std::vector<std::tuple<double, double, int>> notes, bool pedal)
        {
            juce::MidiMessageSequence t;
            t.addEvent (juce::MidiMessage::textMetaEvent (3, name), 0);
            if (ch != 10) t.addEvent (juce::MidiMessage::programChange (ch, program), 0);
            if (pedal) { t.addEvent (juce::MidiMessage::controllerEvent (ch, 64, 127), 0); t.addEvent (juce::MidiMessage::controllerEvent (ch, 64, 0), at (3)); }
            for (auto [q, len, p] : notes)
            {
                t.addEvent (juce::MidiMessage::noteOn (ch, p, (juce::uint8) 90), at (q));
                t.addEvent (juce::MidiMessage::noteOff (ch, p), at (q + len));
            }
            t.updateMatchedPairs();
            mf.addTrack (t);
        };
        part ("Piano", 1, 0, { { 0, 1, 60 }, { 1, 1, 64 }, { 2, 1, 67 }, { 50, 1, 62 } }, true);
        part ("Strings", 2, 48, { { 0, 4, 55 }, { 4, 4, 57 } }, false);
        part ("Drums", 10, 0, { { 0, 0.25, 36 }, { 1, 0.25, 38 }, { 2, 0.25, 36 }, { 3, 0.25, 38 } }, false);
        const auto fileA = dir.getChildFile ("from another studio.mid");
        { juce::FileOutputStream out (fileA); mf.writeTo (out, 1); }

        const auto a = MidiFiles::read (fileA);
        ok (a.valid && a.parts.size() == 3 && a.parts[2].drums && a.parts[0].instrumentId == "grand" && a.parts[2].instrumentId == "drums"
                && a.parts[0].controllers.size() == 2,
            "read: 3 parts (Piano -> Grand Piano, Strings -> " + MidiFiles::instrumentForProgram (48, false).fromLastOccurrenceOf ("/", false, false)
                + ", Drums on channel 10 -> Drum Kit), the sustain pedal kept");
        ok (a.tempos.size() == 2 && near (a.tempos[0].second, 72.0, 0.1) && near (a.tempos[1].first, 32.0) && near (a.tempos[1].second, 96.0, 0.1)
                && a.sigs.size() == 2 && std::get<1> (a.sigs[1]) == 3 && near (std::get<0> (a.sigs[1]), 48.0),
            "read: tempo 72 then 96 from beat 32, 3/4 from beat 48");
        ok (a.hasKey && a.keyText() == "D major" && a.markers.size() == 2 && a.markers[1].second == "Chorus" && near (a.markers[1].first, 16.0),
            "read: key " + a.keyText() + ", markers Verse and Chorus");

        // A one-track file (type 0): every instrument on its own channel becomes its own part
        {
            juce::MidiFile m0;
            m0.setTicksPerQuarterNote (tpq);
            juce::MidiMessageSequence t;
            t.addEvent (juce::MidiMessage::programChange (1, 32), 0);
            for (int i = 0; i < 4; ++i)
            {
                t.addEvent (juce::MidiMessage::noteOn (1, 36 + i, (juce::uint8) 100), at (i)); t.addEvent (juce::MidiMessage::noteOff (1, 36 + i), at (i + 0.9));
                t.addEvent (juce::MidiMessage::noteOn (10, 42, (juce::uint8) 80), at (i));     t.addEvent (juce::MidiMessage::noteOff (10, 42), at (i + 0.1));
            }
            t.updateMatchedPairs();
            m0.addTrack (t);
            const auto f0 = dir.getChildFile ("type0.mid");
            { juce::FileOutputStream out (f0); m0.writeTo (out, 0); }
            const auto c0 = MidiFiles::read (f0);
            ok (c0.parts.size() == 2 && c0.parts[0].instrumentId == "bassGospel" && c0.parts[1].drums, "a one-track file: bass and drums come out as two parts");
        }

        // 6/8: one bar is 3 quarter notes in the file and 6 beats (eighths) in the song
        {
            juce::MidiFile m8;
            m8.setTicksPerQuarterNote (tpq);
            juce::MidiMessageSequence c;
            c.addEvent (juce::MidiMessage::timeSignatureMetaEvent (6, 8), 0);
            c.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90), at (3));
            c.addEvent (juce::MidiMessage::noteOff (1, 60), at (3.5));
            c.updateMatchedPairs();
            m8.addTrack (c);
            const auto f8 = dir.getChildFile ("six-eight.mid");
            { juce::FileOutputStream out (f8); m8.writeTo (out, 1); }
            const auto c8 = MidiFiles::read (f8);
            ok (c8.parts.size() == 1 && near (c8.parts[0].notes[0].start, 6.0) && near (c8.parts[0].notes[0].length, 1.0),
                "6/8: the note on bar 2 is at beat 6 (eighths), an eighth long");
        }

        // Import into a song, with its tempo, time signature, key and sections
        const auto base = folder.getChildFile ("midi_lib");
        base.deleteRecursively();
        SongLibrary library (base.getChildFile ("Songs"));
        const auto id = library.createSong();
        auto studio = std::make_unique<StudioEngine>();
        studio->openSong (*library.find (id), library.getSongFolder (id).getChildFile ("project.tracktionedit"));
        auto* edit = studio->getEdit();
        if (auto* arr = edit->getArrangerTrack()) for (auto* c : arr->getClips()) c->removeFromParent();
        juce::String keySet;
        MidiFiles::ImportOptions o;
        o.useKey = true;
        const auto r = MidiFiles::import (*studio, a, o,
                                          [edit] (double bpm) { TempoMap::setTempoChange (*edit, 0.0, bpm, 0); },
                                          [edit] (int n, int d) { TempoMap::setTimeSigChange (*edit, 0.0, n, d); },
                                          [&keySet] (const juce::String& k) { keySet = k; });
        auto* piano = r.made.size() > 0 ? r.made[0] : nullptr;
        int pianoNotes = 0, pedal = 0;
        double lateNote = -1.0;
        if (piano != nullptr)
            for (auto* c : piano->getClips())
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        ++pianoNotes;
                        if (n->getNoteNumber() == 62) lateNote = mc->getStartBeat().inBeats() + n->getStartBeat().inBeats();
                    }
                    pedal += mc->getSequence().getNumControllerEvents();
                }
        ok (r.tracks == 3 && pianoNotes == 4 && pedal == 2 && near (lateNote, 50.0) && StudioEngine::getInstrumentId (*r.made[2]) == "drums",
            "import: 3 tracks (" + r.report + "); the piano's late note at beat " + juce::String (lateNote, 1) + ", pedal kept, drums on the Drum Kit");
        const auto tl = TempoMap::tempos (*edit);
        const auto sl = TempoMap::sigs (*edit);
        ok (tl.size() == 2 && near (tl[0].bpm, 72.0, 0.1) && near (tl[1].beat, 32.0) && sl.size() == 2 && sl[1].num == 3 && keySet == "D major",
            "import: the song follows the file: 72 BPM, 96 from bar 9, 3/4 from bar 13, key " + keySet);
        juce::StringArray sectionNames;
        if (auto* arr = edit->getArrangerTrack()) for (auto* c : arr->getClips()) sectionNames.add (c->getName());
        ok (sectionNames.joinIntoString (",") == "Verse,Chorus", "import: sections from the markers: " + sectionNames.joinIntoString (", "));

        // Export and read back: the same notes, tempo map, key and sections
        const auto fileB = dir.getChildFile ("exported.mid");
        juce::String report;
        Theory::Key d; d.tonic = 2; d.flats = false;
        MidiFiles::ExportOptions eo;
        eo.chordTrack = false;
        const auto n = MidiFiles::exportSong (*edit, fileB, eo, d, &report);
        const auto b = MidiFiles::read (fileB);
        int notesA = 0, notesB = 0;
        for (auto& p : a.parts) notesA += (int) p.notes.size();
        for (auto& p : b.parts) notesB += (int) p.notes.size();
        bool sameStarts = b.parts.size() == 3;
        for (size_t i = 0; sameStarts && i < 3; ++i)
            for (size_t k = 0; k < a.parts[i].notes.size() && k < b.parts[i].notes.size(); ++k)
                sameStarts = sameStarts && near (a.parts[i].notes[k].start, b.parts[i].notes[k].start, 0.002) && a.parts[i].notes[k].pitch == b.parts[i].notes[k].pitch;
        ok (n == 3 && notesB == notesA && sameStarts && b.parts[2].drums && b.parts[1].program == 48,
            "export: " + report + "; read back, every note in the same place, strings as program 48, drums on channel 10");
        ok (b.tempos.size() == 2 && near (b.tempos[1].second, 96.0, 0.1) && b.sigs.size() == 2 && b.keyText() == "D major"
                && b.markers.size() >= 2 && b.markers[0].second == "Verse",
            "export: tempo change, 3/4, D major and the section names come along");

        // The Chord Track as a track of block chords
        {
            Theory::Chord cmaj; cmaj.root = 0;
            Theory::Chord gmaj; gmaj.root = 7;
            ChordTrack::add (*edit, cmaj, 0.0, 4.0);
            ChordTrack::add (*edit, gmaj, 4.0, 4.0);
            eo.chordTrack = true;
            MidiFiles::exportSong (*edit, fileB, eo, d, &report);
            const auto withChords = MidiFiles::read (fileB);
            const auto* ch = withChords.parts.empty() ? nullptr : &withChords.parts.back();
            ok (ch != nullptr && ch->name == "Chords" && ch->notes.size() == 8, "export with the chords: a Chords track, 4 notes a chord (3 + the bass)");
        }

        // A looped clip plays its loop again and again: the file has every repeat
        {
            auto* t = r.made[1];
            auto clip = t->insertMIDIClip ("loop", te::TimeRange (edit->tempoSequence.toTime (te::BeatPosition::fromBeats (64.0)), edit->tempoSequence.toTime (te::BeatPosition::fromBeats (68.0))), nullptr);
            clip->getSequence().addNote (70, te::BeatPosition(), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
            clip->setLoopRangeBeats ({ te::BeatPosition(), te::BeatDuration::fromBeats (1.0) });
            const auto f = dir.getChildFile ("clip.mid");
            MidiFiles::exportClip (*clip, f);
            const auto c = MidiFiles::read (f);
            ok (c.parts.size() == 1 && c.parts[0].notes.size() == 4, "a looped clip (1 beat looped over 4): " + juce::String (c.parts.empty() ? 0 : (int) c.parts[0].notes.size()) + " notes in the file");
        }
        studio.reset();
    }

    void remoteTests (const juce::File& folder)
    {
        std::cout << "phone remote:" << std::endl;
        const auto base = folder.getChildFile ("remote_lib");
        base.deleteRecursively();
        SongLibrary library (base.getChildFile ("Songs"));
        const auto id = library.createSong();
        Song song = *library.find (id);
        song.title = "Here I Am to Worship";
        song.key = "C major";
        song.tempo = 120;
        song.sections = { { "Verse", "First verse words", 4 }, { "Chorus", "Chorus words", 4 }, { "Verse", "Second verse words", 4 } };
        library.update (song);

        auto studio = std::make_unique<StudioEngine>();
        studio->openSong (*library.find (id), library.getSongFolder (id).getChildFile ("project.tracktionedit"));
        studio->ensureSections (*library.find (id));
        auto* edit = studio->getEdit();
        auto chord = [] (int root, const char* q) { Theory::Chord c; c.root = root; c.quality = q; return c; };
        ChordTrack::add (*edit, chord (0, ""), 0, 8);
        ChordTrack::add (*edit, chord (7, ""), 8, 8);
        ChordTrack::add (*edit, chord (5, ""), 16, 16);
        ChordTrack::add (*edit, chord (9, "m"), 32, 16);
        studio->addTrack (false, "Lead vocal", juce::Colours::orange, nullptr);

        RemoteServer server (*studio, library);
        juce::String opened;
        int changes = 0;
        server.onOpenSong = [&opened] (const juce::String& s) { opened = s; };
        server.onChanged  = [&changes] { ++changes; };
        server.newPairingCode();
        const bool started = server.start();
        server.refreshNow();

        int status = 0;
        juce::String type;
        auto call = [&] (const juce::String& method, const juce::String& path, const juce::String& body = {})
        {
            return server.handle (method, path, body, status, type);
        };

        // 1. The page and pairing
        {
            const auto page = call ("GET", "/");
            const bool pageOk = status == 200 && type.startsWith ("text/html") && page.contains ("Studio Remote");
            call ("GET", "/api/state");
            const int noToken = status;
            call ("POST", "/api/pair", "{\"code\":\"0000x\"}");
            const int wrong = status;
            const auto reply = juce::JSON::parse (call ("POST", "/api/pair", "{\"code\":\"" + server.getPairingCode() + "\"}"));
            const auto token = reply.getProperty ("token", {}).toString();
            const bool ok = started && server.getPort() >= 8765 && pageOk && noToken == 401 && wrong == 401 && status == 200 && token.length() == 32;
            std::cout << "  on at port " << server.getPort() << "; page served; without pairing 401; wrong code 401; right code gives a key"
                      << (ok ? "  ok" : "  FAILED") << std::endl;
            juce::ignoreUnused (token);
        }
        // 1.44: Psalmist opens the Studio's own page (#p=CODE&from=psalmist&back=URL); the page pairs with
        //      ?from=psalmist, the log says so, and the page offers the way back to Psalmist
        {
            const auto page = call ("GET", "/");
            const bool pageOk = page.contains ("hashArgs.get('from') === 'psalmist'") && page.contains ("backToPsalmist")
                             && page.contains ("'/api/pair' + (fromPsalmist ? '?from=psalmist' : '')") && page.contains ("/^https:\\/\\//");
            juce::String got;
            {
                juce::StreamingSocket s;
                if (s.connect ("127.0.0.1", server.getPort(), 2000))
                {
                    const auto body = "{\"code\":\"" + server.getPairingCode() + "\"}";
                    const auto msg = "POST /api/pair?from=psalmist HTTP/1.1\r\nHost: 127.0.0.1\r\nUser-Agent: Mozilla/5.0 (Linux; Android 14) Chrome/143.0.0.0 Mobile\r\nContent-Length: "
                                   + juce::String ((int) body.getNumBytesAsUTF8()) + "\r\n\r\n" + body;
                    s.write (msg.toRawUTF8(), (int) msg.getNumBytesAsUTF8());
                    char buf[4096];
                    for (int i = 0; i < 40; ++i)
                    {
                        if (s.waitUntilReady (true, 100) <= 0) { if (got.isNotEmpty()) break; continue; }
                        const int n = s.read (buf, sizeof (buf), false);
                        if (n <= 0) break;
                        got += juce::String::fromUTF8 (buf, n);
                    }
                }
            }
            juce::Thread::sleep (100);
            bool logged = false;
            for (auto& e : server.getLog())
                logged = logged || (e.route.startsWith ("/api/pair") && e.note.contains ("opened from Psalmist") && e.status == 200 && e.origin.isEmpty());
            const bool ok = pageOk && got.startsWith ("HTTP/1.1 200") && got.contains ("\"token\"") && logged && server.logText().contains ("opened from Psalmist");
            std::cout << "  opened from Psalmist: the page reads the code, keeps only an https way back, pairs with from=psalmist; the log says \"opened from Psalmist\""
                      << (ok ? "  ok" : "  FAILED") << std::endl;
            if (! ok) std::cout << "    page " << (int) pageOk << ", answer: " << got.substring (0, 60).quoted() << "\n" << server.logText() << std::endl;
        }

        // 1.45: everything Chrome needs to install the remote as an app
        {
            auto get = [&] (const juce::String& path)
            {
                juce::MemoryBlock got;
                juce::StreamingSocket sock;
                if (sock.connect ("127.0.0.1", server.getPort(), 2000))
                {
                    const auto msg = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
                    sock.write (msg.toRawUTF8(), (int) msg.getNumBytesAsUTF8());
                    char buf[65536];
                    for (int i = 0; i < 60; ++i)
                    {
                        if (sock.waitUntilReady (true, 100) <= 0) { if (got.getSize() > 0) break; continue; }
                        const int n = sock.read (buf, sizeof (buf), false);
                        if (n <= 0) break;
                        got.append (buf, (size_t) n);
                    }
                }
                return got;
            };
            auto headOf = [] (const juce::MemoryBlock& m) { return juce::String::fromUTF8 (static_cast<const char*> (m.getData()), (int) m.getSize()).upToFirstOccurrenceOf ("\r\n\r\n", false, false); };
            auto pngSide = [] (const juce::MemoryBlock& m) -> int
            {
                const auto* d = static_cast<const juce::uint8*> (m.getData());
                for (size_t i = 0; i + 24 < m.getSize(); ++i)
                    if (d[i] == 0x89 && d[i + 1] == 'P' && d[i + 2] == 'N' && d[i + 3] == 'G')
                    {
                        const int w = (d[i + 16] << 24) | (d[i + 17] << 16) | (d[i + 18] << 8) | d[i + 19];
                        const int h = (d[i + 20] << 24) | (d[i + 21] << 16) | (d[i + 22] << 8) | d[i + 23];
                        return w == h ? w : -1;
                    }
                return 0;
            };

            const auto man = juce::JSON::parse (call ("GET", "/manifest.json"));
            const bool manType = type == "application/manifest+json";
            int purposeAny = 0, maskable = 0;
            if (auto* icons = man.getProperty ("icons", {}).getArray())
                for (auto& ic : *icons)
                {
                    if (ic.getProperty ("purpose", {}).toString() == "maskable" && ic.getProperty ("sizes", {}).toString() == "512x512") ++maskable;
                    if (ic.getProperty ("purpose", {}).toString() == "any") ++purposeAny;
                }
            const bool manOk = manType && man.getProperty ("id", {}).toString() == "/" && man.getProperty ("start_url", {}).toString() == "/"
                            && man.getProperty ("scope", {}).toString() == "/" && man.getProperty ("display", {}).toString() == "standalone"
                            && man.getProperty ("name", {}).toString() == "Studio Remote" && purposeAny == 2 && maskable == 1;

            const auto i192 = get ("/icon-192.png"), i512 = get ("/icon-512.png"), iMask = get ("/icon-maskable-512.png"), iOld = get ("/icon.png");
            const bool iconsOk = headOf (i192).contains ("Content-Type: image/png") && pngSide (i192) == 192 && pngSide (i512) == 512
                              && headOf (iMask).contains ("Content-Type: image/png") && pngSide (iMask) == 512 && pngSide (iOld) == 256;

            const auto sw = get ("/sw.js");
            const auto swText = juce::String::fromUTF8 (static_cast<const char*> (sw.getData()), (int) sw.getSize());
            const bool swOk = headOf (sw).startsWith ("HTTP/1.1 200") && headOf (sw).contains ("Content-Type: application/javascript; charset=utf-8")
                           && headOf (sw).contains ("Cache-Control: no-cache") && swText.contains ("studio-remote-" + juce::String (JUCE_APPLICATION_VERSION_STRING) + "'")
                           && swText.contains ("url.pathname.startsWith('/api/')) return;") && swText.contains ("skipWaiting") && swText.contains ("clients.claim")
                           && swText.contains ("3000") && ! swText.contains ("__VERSION__");

            const auto page = call ("GET", "/");
            const bool pageOk = page.contains ("'serviceWorker' in navigator && window.isSecureContext") && page.contains ("beforeinstallprompt")
                             && page.contains ("(display-mode: standalone)") && page.contains ("The Studio is not reachable") && page.contains ("Try again")
                             && page.contains ("Insecure origins treated as secure") && page.contains ("store.get('gpsToken')");

            juce::String from1, from2, from3;
            const juce::StringArray now { "192.168.1.40", "192.168.137.1" };
            const bool addrOk = RemoteServer::chooseAddress (now, "192.168.137.1", from1) == "192.168.137.1" && from1.isEmpty()      // last time's still here: kept
                             && RemoteServer::chooseAddress (now, "192.168.43.120", from2) == "192.168.1.40" && from2 == "192.168.43.120"  // gone: the change is told
                             && RemoteServer::chooseAddress (now, {}, from3) == "192.168.1.40" && from3.isEmpty()
                             && server.getPort() == 8765;

            std::cout << "  installable app: manifest (id, start_url, scope, standalone, 192 + 512 + maskable icons), icons " << pngSide (i192) << "/" << pngSide (i512) << "/" << pngSide (iMask)
                      << ", sw.js (no-cache, cache named " << JUCE_APPLICATION_VERSION_STRING << ", /api/ never cached), the page installs or shows the steps, port 8765, last address kept"
                      << (manOk && iconsOk && swOk && pageOk && addrOk ? "  ok" : "  FAILED") << std::endl;
            if (! (manOk && iconsOk && swOk && pageOk && addrOk))
                std::cout << "    manifest " << (int) manOk << " icons " << (int) iconsOk << " sw " << (int) swOk << " page " << (int) pageOk << " address " << (int) addrOk << std::endl;
        }

        const auto token = juce::JSON::parse (call ("POST", "/api/pair", "{\"code\":\"" + server.getPairingCode() + "\"}")).getProperty ("token", {}).toString();
        auto state = [&] { return juce::JSON::parse (call ("GET", "/api/state?t=" + token)); };
        auto cmd = [&] (const juce::String& c, juce::var args = juce::var (new juce::DynamicObject()))
        {
            auto body = juce::JSON::parse (RemoteServer::commandFor (c, args));
            return juce::JSON::parse (call ("POST", "/api/cmd?t=" + token, juce::JSON::toString (body, true)));
        };
        auto arg = [] (const char* k, juce::var v) { auto o = juce::var (new juce::DynamicObject()); o.getDynamicObject()->setProperty (k, v); return o; };

        // 2. What the phone shows
        {
            auto st = state();
            const auto secs = st.getProperty ("sections", {});
            const auto tracks = st.getProperty ("tracks", {});
            const bool ok = st.getProperty ("song", {}).getProperty ("title", {}).toString() == "Here I Am to Worship"
                         && secs.size() == 3 && secs[1].getProperty ("name", {}).toString() == "Chorus" && (int) st.getProperty ("section", -1) == 0
                         && st.getProperty ("chord", {}).toString() == "C" && st.getProperty ("nextChord", {}).toString() == "G"
                         && (int) st.getProperty ("beatsToNext", 0) == 8 && (int) st.getProperty ("bar", 0) == 1 && tracks.size() >= 2;
            std::cout << "  state: \"" << st.getProperty ("song", {}).getProperty ("title", {}).toString() << "\", sections " << secs.size()
                      << ", chord " << st.getProperty ("chord", {}).toString() << " then " << st.getProperty ("nextChord", {}).toString()
                      << " in " << (int) st.getProperty ("beatsToNext", 0) << " beats, " << tracks.size() << " tracks" << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 3. Sections: next, next, previous, jump
        {
            auto a = cmd ("next");
            const int s1 = a.getProperty ("section", -1), bar1 = a.getProperty ("bar", 0);
            const auto ch1 = a.getProperty ("chord", {}).toString();
            auto b = cmd ("next");
            const int s2 = b.getProperty ("section", -1);
            auto c = cmd ("prev");
            const int s3 = c.getProperty ("section", -1);
            auto d = cmd ("section", arg ("i", 2));
            const int s4 = d.getProperty ("section", -1);
            cmd ("start");
            const int s5 = state().getProperty ("section", -1);
            const bool ok = s1 == 1 && bar1 == 5 && ch1 == "F" && s2 == 2 && s3 == 1 && s4 == 2 && s5 == 0;
            std::cout << "  sections: next goes to " << s1 << " (bar " << bar1 << ", chord " << ch1 << "), next " << s2 << ", back " << s3
                      << ", tap the third " << s4 << ", back to start " << s5 << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 4. Markers, mixer, click, count-in, arming
        {
            cmd ("section", arg ("i", 1));
            auto m = cmd ("marker");
            const int marks = m.getProperty ("markers", {}).size();
            const int markBar = marks > 0 ? (int) m.getProperty ("markers", {})[0].getProperty ("bar", 0) : 0;
            const int onRuler = (int) Markers::get (*edit).size();
            cmd ("start");
            const int afterGo = cmd ("gotoMarker", arg ("i", 0)).getProperty ("bar", 0);
            const int afterDelete = cmd ("deleteMarker", arg ("i", 0)).getProperty ("markers", {}).size();

            auto st = state();
            juce::String vocalId, keysId;
            for (auto& t : *st.getProperty ("tracks", {}).getArray())
                (t.getProperty ("instrument", false) ? keysId : vocalId) = t.getProperty ("id", {}).toString();
            auto v = juce::var (new juce::DynamicObject());
            v.getDynamicObject()->setProperty ("id", keysId);
            v.getDynamicObject()->setProperty ("db", -12.0);
            cmd ("vol", v);
            cmd ("mute", arg ("id", keysId));
            auto* keys = [&] { for (auto* t : te::getAudioTracks (*edit)) if (t->itemID.toString() == keysId) return t; return (te::AudioTrack*) nullptr; }();
            const bool mixOk = keys != nullptr && std::abs (keys->getVolumePlugin()->getVolumeDb() + 12.0f) < 0.1f && keys->isMuted (false);
            cmd ("mute", arg ("id", keysId));
            const bool clickBefore = studio->isClickEnabled();
            cmd ("click");
            cmd ("clickVol", arg ("v", 0.25));
            cmd ("countIn", arg ("i", 2));
            const bool clickOk = studio->isClickEnabled() != clickBefore && std::abs (studio->getClickVolume() - 0.25f) < 0.01f && studio->getCountIn() == 2;
            cmd ("arm", arg ("id", keysId));
            // (Arming needs the keyboard input, which a test run without a sound card does not have)
            int ourInputs = 0;
            for (auto* in : edit->getAllInputDevices()) if (in->getInputDevice().getName().containsIgnoreCase ("screen")) ++ourInputs;
            const bool armOk = studio->getArmedTrack() == keys || ourInputs == 0;
            const bool ok = marks == 1 && markBar == 5 && onRuler == 1 && afterGo == 5 && afterDelete == 0 && mixOk && clickOk && armOk && changes > 5;
            if (! ok) std::cout << "    marks " << marks << " bar " << markBar << " ruler " << onRuler << " go " << afterGo << " del " << afterDelete
                                << " mix " << mixOk << " click " << clickOk << " arm " << armOk << " changes " << changes << std::endl;
            std::cout << "  marker at bar " << markBar << " (on the ruler too), go to it, delete it; keys -12 dB and muted from the phone; click, click volume, count-in; record on Keys"
                      << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 5. Lyrics, songs, opening a song, undo
        {
            const auto lyr = juce::JSON::parse (call ("GET", "/api/lyrics?t=" + token));
            const auto songs = juce::JSON::parse (call ("GET", "/api/songs?t=" + token));
            cmd ("open", arg ("id", id));
            cmd ("open", arg ("id", "no-such-song"));
            const bool ok = lyr.size() == 3 && lyr[0].getProperty ("name", {}).toString() == "Verse 1" && lyr[1].getProperty ("name", {}).toString() == "Chorus"
                         && lyr[2].getProperty ("text", {}).toString() == "Second verse words"
                         && songs.size() == 1 && songs[0].getProperty ("title", {}).toString() == "Here I Am to Worship" && opened == id;
            std::cout << "  lyrics by section (Verse 1, Chorus, Verse 2), song list, open a song from the phone" << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 6. Over the network, as the phone does it (the command waits for the app's main thread)
        {
            const auto port = server.getPort();
            struct Client final : public juce::Thread
            {
                Client (int p, juce::String t) : juce::Thread ("remote test client"), port (p), token (std::move (t)) {}
                juce::String request (const juce::String& head, const juce::String& body = {})
                {
                    juce::StreamingSocket s;
                    if (! s.connect ("127.0.0.1", port, 2000)) return {};
                    const auto msg = head + "\r\nHost: 127.0.0.1\r\nContent-Length: " + juce::String ((int) body.getNumBytesAsUTF8()) + "\r\n\r\n" + body;
                    s.write (msg.toRawUTF8(), (int) msg.getNumBytesAsUTF8());
                    juce::MemoryBlock got;
                    char buf[4096];
                    for (int i = 0; i < 100; ++i)
                    {
                        if (s.waitUntilReady (true, 100) <= 0) continue;
                        const int n = s.read (buf, sizeof (buf), false);
                        if (n <= 0) break;
                        got.append (buf, (size_t) n);
                    }
                    return got.toString();
                }
                void run() override
                {
                    state = request ("GET /api/state?t=" + token + " HTTP/1.1");
                    play = request ("POST /api/cmd?t=" + token + " HTTP/1.1", R"({"cmd":"play","args":{}})");
                    stop = request ("POST /api/cmd?t=" + token + " HTTP/1.1", R"({"cmd":"stop","args":{}})");
                    icon = request ("GET /icon.png HTTP/1.1");
                    for (int i = 0; i < 6; ++i)
                        lastPair = request ("POST /api/pair HTTP/1.1", R"({"code":"wrong"})");
                }
                int port;
                juce::String token, state, play, stop, icon, lastPair;
            } client (port, token);
            client.startThread();
            for (int i = 0; i < 300 && client.isThreadRunning(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            client.stopThread (2000);
            const auto body = [] (const juce::String& r) { return juce::JSON::parse (r.fromFirstOccurrenceOf ("\r\n\r\n", false, false)); };
            const bool ok = client.state.startsWith ("HTTP/1.1 200") && body (client.state).getProperty ("song", {}).isObject()
                         && (bool) body (client.play).getProperty ("playing", false) && ! (bool) body (client.stop).getProperty ("playing", true)
                         && client.icon.contains ("image/png") && client.lastPair.startsWith ("HTTP/1.1 429");
            std::cout << "  over the network: state, play, stop, home-screen icon; too many wrong codes locked for half a minute"
                      << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 7. 1.22: the live connection, the clock, the song's shape, pan and master
        {
            struct Live final : public juce::Thread
            {
                Live (int p, juce::String t) : juce::Thread ("remote live client"), port (p), token (std::move (t)) {}
                void run() override
                {
                    juce::StreamingSocket s;
                    if (! s.connect ("127.0.0.1", port, 2000)) return;
                    const juce::String req = "GET /api/live?t=" + token + " HTTP/1.1\r\nHost: x\r\nAccept: text/event-stream\r\n\r\n";
                    s.write (req.toRawUTF8(), (int) req.getNumBytesAsUTF8());
                    char buf[8192];
                    while (! threadShouldExit())
                    {
                        if (s.waitUntilReady (true, 50) <= 0) continue;
                        const int n = s.read (buf, sizeof (buf), false);
                        if (n <= 0) break;
                        const juce::ScopedLock sl (lock);
                        text += juce::String::fromUTF8 (buf, n);
                        stamps.push_back ({ juce::Time::getMillisecondCounterHiRes(), text.length() });
                    }
                }
                int count (const juce::String& what) { const juce::ScopedLock sl (lock); int n = 0, i = 0; while ((i = text.indexOf (i, what)) >= 0) { ++n; i += what.length(); } return n; }
                juce::String lastState()
                {
                    const juce::ScopedLock sl (lock);
                    const auto at = text.lastIndexOf ("event: s\ndata: ");
                    return at < 0 ? juce::String() : text.substring (at + 15).upToFirstOccurrenceOf ("\n\n", false, false);
                }
                int port;
                juce::String token, text;
                std::vector<std::pair<double, int>> stamps;
                juce::CriticalSection lock;
            } liveClient (server.getPort(), token);

            server.start();
            liveClient.startThread();
            auto pump = [] (int ms) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; while (juce::Time::getMillisecondCounter() < end) juce::MessageManager::getInstance()->runDispatchLoopUntil (5); };
            pump (600);
            const bool gotState = liveClient.count ("event: s") >= 1, gotMeters = liveClient.count ("event: m") >= 3;
            const int before = liveClient.count ("event: s");
            const double sent = juce::Time::getMillisecondCounterHiRes();
            cmd ("section", arg ("i", 2));
            const double cmdDone = juce::Time::getMillisecondCounterHiRes();
            double arrived = -1.0;
            for (int i = 0; i < 100 && arrived < 0; ++i)
            {
                pump (5);
                if (liveClient.count ("event: s") > before) arrived = juce::Time::getMillisecondCounterHiRes();
            }
            const auto pushed = juce::JSON::parse (liveClient.lastState());
            const double pushMs = arrived < 0 ? 9999.0 : arrived - sent;
            auto at = [] (const juce::var& list, int i) { return list.isArray() && i < list.size() ? list[i] : juce::var(); };
            const auto chords = pushed.getProperty ("chords", {});
            const bool shapeOk = chords.size() == 4 && at (chords, 1).getProperty ("n", {}).toString() == "G" && (double) at (chords, 1).getProperty ("s", -1.0) == 8.0
                              && pushed.getProperty ("sections", {}).size() == 3 && (double) at (pushed.getProperty ("sections", {}), 1).getProperty ("s", -1.0) == 16.0
                              && (double) pushed.getProperty ("beatPos", -1.0) == 32.0 && (int) pushed.getProperty ("section", -1) == 2
                              && (double) pushed.getProperty ("t", 0.0) > 0.0 && std::abs ((double) pushed.getProperty ("bpm", 0.0) - 120.0) < 0.01
                              && (int) pushed.getProperty ("bpb", 0) == 4 && (double) pushed.getProperty ("barStart", -1.0) == 32.0;
            // The phone's clock: laptop time now
            const auto clock = juce::JSON::parse (call ("GET", "/api/time?t=" + token));
            const bool clockOk = std::abs ((double) clock.getProperty ("t", 0.0) - juce::Time::getMillisecondCounterHiRes()) < 50.0;
            // Pan and master
            juce::String keysId;
            const auto stNow = state();
            if (auto* arr = stNow.getProperty ("tracks", {}).getArray()) { for (auto& t : *arr) if ((bool) t.getProperty ("instrument", false)) keysId = t.getProperty ("id", {}).toString(); }
            else std::cout << "    no tracks in state: " << juce::JSON::toString (stNow, true).substring (0, 300) << std::endl;
            auto pv = juce::var (new juce::DynamicObject());
            pv.getDynamicObject()->setProperty ("id", keysId);
            pv.getDynamicObject()->setProperty ("pan", -0.5);
            cmd ("pan", pv);
            cmd ("masterVol", arg ("db", -4.0));
            auto st = state();
            float panNow = 0.0f;
            if (auto* arr = st.getProperty ("tracks", {}).getArray()) for (auto& t : *arr) if (t.getProperty ("id", {}).toString() == keysId) panNow = (float) (double) t.getProperty ("pan", 0.0);
            const bool mixOk = std::abs (panNow + 0.5f) < 0.01f && std::abs ((double) st.getProperty ("masterDb", 0.0) + 4.0) < 0.05
                            && at (st.getProperty ("tracks", {}), 0).getProperty ("colour", {}).toString().startsWithChar ('#');
            liveClient.signalThreadShouldExit();
            liveClient.waitForThreadToExit (2000);
            const bool ok = gotState && gotMeters && pushMs < 100.0 && shapeOk && clockOk && mixOk;
            if (! ok) std::cout << "    got " << liveClient.text.length() << " chars: " << liveClient.text.substring (0, 300).replace ("\n", " | ") << std::endl;
            if (! ok) std::cout << "    the command itself took " << (cmdDone - sent) << " ms" << std::endl;
            if (! ok) std::cout << "    state " << gotState << " meters " << gotMeters << " push " << pushMs << " shape " << shapeOk << " clock " << clockOk << " mix " << mixOk << std::endl;
            std::cout << "  live connection: a change reached the phone in " << juce::String (pushMs, 1) << " ms; chords, sections, tempo and the laptop's clock sent for the phone's own beat clock; meters; pan and master from the phone"
                      << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 7b. 1.42: Psalmist's Studio remote over the Wi-Fi: CORS on every /api answer, the import, the outbox
        {
            const auto port = server.getPort();
            juce::File received;
            server.onPsalmistFile = [&received] (const juce::File& f) { received = f; };
            // A real Psalmist "Send to Studio" file with two songs, padded with a recording so it is big
            juce::MemoryBlock upload;
            {
                const auto tmp = folder.getChildFile ("remote_send_to_studio.zip");
                juce::ZipFile::Builder zb;
                const juce::String backup = R"({ "app": "Psalmist", "part": "studio", "songs": [ { "id": "s1", "title": "Grace Is Enough", "lyrics": "Verse\nYour grace" },
                                                                                               { "id": "s2", "title": "You Are Good", "lyrics": "Chorus\nYou are good" } ] })";
                juce::MemoryBlock noise;
                juce::Random r (41);
                for (int i = 0; i < 300000; ++i) { const auto b = (char) r.nextInt (256); noise.append (&b, 1); }
                zb.addEntry (std::make_unique<juce::MemoryInputStream> (backup.toRawUTF8(), backup.getNumBytesAsUTF8(), true), 0, "psalmist-backup.json", juce::Time::getCurrentTime());
                zb.addEntry (std::make_unique<juce::MemoryInputStream> (noise, true), 0, "recordings/audio-s1.webm", juce::Time::getCurrentTime());
                tmp.deleteFile();
                { juce::FileOutputStream out (tmp); zb.writeToStream (out, nullptr); }
                tmp.loadFileAsData (upload);
                tmp.deleteFile();
            }
            // A finished song waiting in the outbox
            const auto readyZip = Psalmist::defaultExportFolder().getChildFile ("zz remote test - for Psalmist.zip");
            readyZip.getParentDirectory().createDirectory();
            {
                juce::MemoryBlock z;
                juce::Random r (7);
                for (int i = 0; i < 150000; ++i) { const auto b = (char) r.nextInt (256); z.append (&b, 1); }
                readyZip.replaceWithData (z.getData(), z.getSize());
            }
            const auto outboxBefore = Psalmist::outboxIndexFile().loadFileAsString();
            const auto obId = Psalmist::addToOutbox (readyZip, "zz remote test");

            struct Raw final : public juce::Thread
            {
                Raw (int p) : juce::Thread ("psalmist remote client"), port (p) {}
                juce::MemoryBlock request (const juce::String& head, const juce::MemoryBlock& body, const juce::String& contentType = "application/octet-stream", int quietMs = 100)
                {
                    juce::MemoryBlock got;
                    juce::StreamingSocket s;
                    if (! s.connect ("127.0.0.1", port, 2000)) return got;
                    const auto msg = head + "\r\nHost: 127.0.0.1\r\nOrigin: https://psalmist.example\r\nContent-Type: " + contentType
                                   + "\r\nContent-Length: " + juce::String ((int) body.getSize()) + "\r\n\r\n";
                    s.write (msg.toRawUTF8(), (int) msg.getNumBytesAsUTF8());
                    for (size_t done = 0; done < body.getSize();)
                    {
                        const auto n = s.write (static_cast<const char*> (body.getData()) + done, (int) juce::jmin ((size_t) 16384, body.getSize() - done));
                        if (n <= 0) break;
                        done += (size_t) n;
                    }
                    char buf[65536];
                    for (int i = 0; i < 200; ++i)
                    {
                        if (s.waitUntilReady (true, quietMs) <= 0) { if (got.getSize() > 0) break; continue; }
                        const int n = s.read (buf, sizeof (buf), false);
                        if (n <= 0) break;
                        got.append (buf, (size_t) n);
                    }
                    return got;
                }
                static juce::MemoryBlock text (const juce::String& t) { return juce::MemoryBlock (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
                void run() override
                {
                    options = request ("OPTIONS /api/state HTTP/1.1", {});
                    state = request ("GET /api/state?t=" + token + " HTTP/1.1", {});
                    noToken = request ("GET /api/state HTTP/1.1", {});
                    cmd = request ("POST /api/cmd?t=" + token + " HTTP/1.1", text (R"({"cmd":"stop","args":{}})"), "text/plain;charset=UTF-8");
                    live = request ("GET /api/live?t=" + token + " HTTP/1.1", {}, "text/plain", 150);
                    up = request ("POST /api/psalmist/import?t=" + token + " HTTP/1.1", upload);
                    notPsalmist = request ("POST /api/psalmist/import?t=" + token + " HTTP/1.1", text ("hello, not a zip"));
                    noCode = request ("POST /api/psalmist/import?t=wrong HTTP/1.1", text ("PK"));
                    list = request ("GET /api/psalmist/outbox?t=" + token + " HTTP/1.1", {});
                    down = request ("GET /api/psalmist/outbox/" + obId + "?t=" + token + " HTTP/1.1", {});
                    downNoCode = request ("GET /api/psalmist/outbox/" + obId + " HTTP/1.1", {});
                    done = request ("POST /api/psalmist/outbox/done?t=" + token + " HTTP/1.1", text ("{\"id\":\"" + obId + "\"}"), "text/plain");
                    listAfter = request ("GET /api/psalmist/outbox?t=" + token + " HTTP/1.1", {});
                }
                int port;
                juce::String token, obId;
                juce::MemoryBlock upload, options, state, noToken, cmd, live, up, notPsalmist, noCode, list, down, downNoCode, done, listAfter;
            } client (port);
            client.token = token;
            client.obId = obId;
            client.upload = upload;
            client.startThread();
            for (int i = 0; i < 700 && (client.isThreadRunning() || received == juce::File()); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            client.stopThread (2000);
            auto text = [] (const juce::MemoryBlock& m) { return juce::String::fromUTF8 (static_cast<const char*> (m.getData()), (int) juce::jmin ((size_t) 2000, m.getSize())); };
            auto bodyJson = [&text] (const juce::MemoryBlock& m) { return juce::JSON::parse (text (m).fromFirstOccurrenceOf ("\r\n\r\n", false, false)); };
            auto hasCors = [&text] (const juce::MemoryBlock& m)
            {
                const auto t = text (m).upToFirstOccurrenceOf ("\r\n\r\n", false, false);
                return t.contains ("Access-Control-Allow-Origin: *") && t.contains ("Access-Control-Allow-Methods: GET, POST, OPTIONS")
                    && t.contains ("Access-Control-Allow-Headers: Content-Type") && t.contains ("Access-Control-Allow-Private-Network: true");
            };
            juce::MemoryBlock got;
            if (received.existsAsFile()) received.loadFileAsData (got);
            const auto downText = text (client.down);
            const auto headLen = downText.indexOf ("\r\n\r\n") + 4;
            juce::MemoryBlock zipBack, zipFile;
            readyZip.loadFileAsData (zipFile);
            if (headLen > 4 && (size_t) headLen <= client.down.getSize())
                zipBack.append (static_cast<const char*> (client.down.getData()) + headLen, client.down.getSize() - (size_t) headLen);
            const auto listed = bodyJson (client.list), listedAfter = bodyJson (client.listAfter);
            bool inList = false, inListAfter = false;
            if (auto* a = listed.getArray()) for (auto& v : *a) inList = inList || (v["id"].toString() == obId && v["title"].toString() == "zz remote test" && (juce::int64) v["size"] == readyZip.getSize() && (juce::int64) v["createdAt"] > 0);
            if (auto* a = listedAfter.getArray()) for (auto& v : *a) inListAfter = inListAfter || v["id"].toString() == obId;

            const bool corsOk = text (client.options).startsWith ("HTTP/1.1 204") && hasCors (client.options) && hasCors (client.state) && hasCors (client.noToken)
                             && text (client.noToken).startsWith ("HTTP/1.1 401") && hasCors (client.cmd) && text (client.cmd).startsWith ("HTTP/1.1 200")
                             && text (client.live).startsWith ("HTTP/1.1 200") && hasCors (client.live) && text (client.live).contains ("text/event-stream")
                             && hasCors (client.up) && hasCors (client.noCode) && hasCors (client.down) && hasCors (client.list);
            std::cout << "  for Psalmist's own remote (a secure website): OPTIONS 204, and the four permission headers on every /api answer: state, errors, commands sent as text/plain, the live feed, uploads, downloads"
                      << (corsOk ? "  ok" : "  FAILED") << std::endl;

            const auto msg = bodyJson (client.up)["message"].toString();
            const bool importOk = text (client.up).startsWith ("HTTP/1.1 200") && got == upload && received.hasFileExtension (".zip")
                               && msg == "The Studio received 2 songs. Choose them on the laptop."
                               && text (client.notPsalmist).startsWith ("HTTP/1.1 400") && text (client.noCode).startsWith ("HTTP/1.1 401");
            std::cout << "  POST /api/psalmist/import: a " << (int) (upload.getSize() / 1024) << " KB file arrived " << (got == upload ? "complete" : "NOT complete")
                      << " and opened the import window; the phone is told \"" << msg << "\"; not a Psalmist file or no code: refused" << (importOk ? "  ok" : "  FAILED") << std::endl;

            const bool outboxOk = inList && downText.startsWith ("HTTP/1.1 200") && downText.contains ("Content-Type: application/zip") && zipBack == zipFile
                               && text (client.downNoCode).startsWith ("HTTP/1.1 401") && text (client.done).startsWith ("HTTP/1.1 200") && ! inListAfter
                               && readyZip.existsAsFile();
            std::cout << "  the outbox: listed (id, title, size, createdAt), the zip downloaded (" << (int) (zipBack.getSize() / 1024) << " KB), done takes it off the list and the file stays"
                      << (outboxOk ? "  ok" : "  FAILED") << std::endl;

            // 1.43: the Connections log saw each request, the website it came from and the answer; never the key
            {
                const auto log = server.getLog();
                bool options204 = false, state200 = false, noKey401 = false, importSeen = false;
                for (auto& e : log)
                {
                    if (e.origin != "https://psalmist.example") continue;
                    options204 = options204 || (e.method == "OPTIONS" && e.status == 204);
                    state200   = state200   || (e.route.startsWith ("/api/state (with key)") && e.status == 200);
                    noKey401   = noKey401   || (e.route == "/api/state (no key)" && e.status == 401);
                    importSeen = importSeen || (e.route.startsWith ("/api/psalmist/import") && e.status == 200);
                }
                const auto text = server.logText();
                const bool ok = options204 && state200 && noKey401 && importSeen && ! text.contains (token) && text.contains ("from https://psalmist.example");
                std::cout << "  Connections log: " << (int) log.size() << " lines (permission check 204, state 200, no key 401, import 200), the website named, the key never shown"
                          << (ok ? "  ok" : "  FAILED") << std::endl;
                if (! ok) std::cout << text << std::endl;
            }

            readyZip.deleteFile();
            received.deleteFile();
            if (outboxBefore.isEmpty()) Psalmist::outboxIndexFile().deleteFile();
            else Psalmist::outboxIndexFile().replaceWithText (outboxBefore);
            server.onPsalmistFile = nullptr;
        }

        // 7c. The phone remote page has the Psalmist buttons
        {
            int status = 0; juce::String type;
            const auto page = server.handle ("GET", "/", {}, status, type);
            const bool ok = page.contains ("Send from Psalmist") && page.contains ("Get the finished song") && page.contains ("/api/psalmist/import")
                         && page.contains ("/api/psalmist/outbox");
            std::cout << "  the Studio's own phone page: \"Send from Psalmist\" and \"Get the finished song\" use the same routes" << (ok ? "  ok" : "  FAILED") << std::endl;
        }

        // 8. The QR code and turning it off
        {
            const auto url = server.urlFor ("192.168.137.1", true);
            const auto qr = QrCode::make (url.toStdString());
            server.stop();
            juce::StreamingSocket s;
            const bool closed = ! s.connect ("127.0.0.1", server.getPort(), 500);
            const bool ok = url.endsWith ("/#p=" + server.getPairingCode()) && qr.size() == 29 && closed && ! server.isOn();
            std::cout << "  QR code for " << url << " (" << (int) qr.size() << "x" << (int) qr.size() << "); turned off: the phone can no longer connect"
                      << (ok ? "  ok" : "  FAILED") << std::endl;
        }
        studio->closeSong();
    }

    int failuresInLastRun()     { return lastFailures; }

    bool runIfRequested (const juce::String& commandLine)
    {
        if (! commandLine.contains ("--render-test"))
            return false;

        const auto folder = juce::File (commandLine.fromFirstOccurrenceOf ("--render-test", false, false).trim().unquoted());
        folder.createDirectory();
        ResultsFile results (folder.getChildFile ("test-results.txt"));

        // To check that a failure shows as a red mark on GitHub: GPS_TEST_FAIL_ON_PURPOSE=1
        if (juce::SystemStats::getEnvironmentVariable ("GPS_TEST_FAIL_ON_PURPOSE", {}).isNotEmpty())
            std::cout << "deliberate failure (GPS_TEST_FAIL_ON_PURPOSE)  FAILED" << std::endl;

        {
            const char* only[] = { "GPS_BAND_REPORT", "GPS_LOAD_REPORT", "GPS_ONLY_AFRICA", "GPS_ONLY_ANALYSER", "GPS_ONLY_ARRANGE", "GPS_ONLY_BAND", "GPS_ONLY_BANDPRO",
                "GPS_ONLY_BASS", "GPS_ONLY_BREATHS", "GPS_ONLY_BUSES", "GPS_ONLY_CLOSING", "GPS_ONLY_DEESS", "GPS_ONLY_DELAY", "GPS_ONLY_FEEL", "GPS_ONLY_FILES",
                "GPS_ONLY_GUITAR", "GPS_ONLY_HARMONY", "GPS_ONLY_INSTALL", "GPS_ONLY_KEYCHANGE", "GPS_ONLY_KEYS", "GPS_ONLY_LAPTOP", "GPS_ONLY_LEAK", "GPS_ONLY_LEARN",
                "GPS_ONLY_LIVELY", "GPS_ONLY_LOOPS", "GPS_ONLY_NAMES", "GPS_ONLY_ORGAN", "GPS_ONLY_PAD", "GPS_ONLY_MELODY", "GPS_ONLY_PERC", "GPS_ONLY_PSALMIST", "GPS_ONLY_RELEASE", "GPS_ONLY_ROLL", "GPS_ONLY_ROOM",
                "GPS_ONLY_SAFETY", "GPS_ONLY_SCROLL", "GPS_ONLY_SFZ", "GPS_ONLY_TEMPOMAP", "GPS_ONLY_FOLDERS", "GPS_ONLY_RANGE", "GPS_ONLY_TRACKTOOLS", "GPS_ONLY_PLAYFEEL", "GPS_ONLY_VOCALSOUND", "GPS_ONLY_OVERDUB", "GPS_ONLY_PITCHEDIT", "GPS_ONLY_PART3", "GPS_ONLY_FLEX", "GPS_ONLY_MIXTOOLS", "GPS_ONLY_BANDSTYLES", "GPS_ONLY_ORCHESTRA", "GPS_ONLY_SYNTH", "GPS_ONLY_SOLOGUITAR", "GPS_ONLY_CHORDPLAYER", "GPS_ONLY_HEALTH", "GPS_ONLY_PSALMIST2", "GPS_ONLY_SECTIONMIX", "GPS_ONLY_SILENT", "GPS_ONLY_STEP22", "GPS_ONLY_TEMPO", "GPS_ONLY_TIMING", "GPS_ONLY_V120", "GPS_ONLY_VOICE", "GPS_REAL_SFZ" };
            bool otherOnly = false;
            for (auto* n : only) otherOnly = otherOnly || juce::SystemStats::getEnvironmentVariable (n, {}).isNotEmpty();
            const bool onlyRemote = juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_REMOTE", {}).isNotEmpty();
            const bool onlyMidi = juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_MIDI", {}).isNotEmpty();
            if (onlyRemote || (! otherOnly && ! onlyMidi))
                remoteTests (folder);
            if (onlyRemote)
                return true;
            if (onlyMidi || ! otherOnly)
                midiTests (folder);
            if (onlyMidi)
                return true;
        }

        te::Engine engine { "GospelProductionStudioRenderTest" };
        engine.getPluginManager().createBuiltInType<OrganPlugin>();
        engine.getPluginManager().createBuiltInType<RhodesPlugin>();
        engine.getPluginManager().createBuiltInType<PadPlugin>();
        engine.getPluginManager().createBuiltInType<SynthPlugin>();
        engine.getPluginManager().createBuiltInType<BassPlugin>();
        engine.getPluginManager().createBuiltInType<GuitarPlugin>();
        engine.getPluginManager().createBuiltInType<PercussionPlugin>();
        engine.getPluginManager().createBuiltInType<SamplerPlugin>();
        engine.getPluginManager().createBuiltInType<StudioKeysPlugin>();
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

        // Organ: gospel chord voicing, with the Leslie switched to fast half way (mod wheel)
        render (engine, folder.getChildFile ("organ_full.wav"), OrganPlugin::xmlTypeName,
                [] (te::Plugin& p) { auto& o = dynamic_cast<OrganPlugin&> (p); o.applyPreset (OrganPlugin::presets()[0]); },
                [] (te::MidiList& seq)
                {
                    addChord (seq, { 44, 56, 60, 63, 67 }, 0.0, 4.0);
                    addChord (seq, { 49, 56, 60, 65, 68 }, 4.0, 4.0);
                    seq.addControllerEvent (te::BeatPosition::fromBeats (4.0), 1, 127 << 7, nullptr);
                    addChord (seq, { 51, 58, 62, 65, 70 }, 8.0, 4.0);
                }, 9.0);

        render (engine, folder.getChildFile ("organ_classic_perc.wav"), OrganPlugin::xmlTypeName,
                [] (te::Plugin& p) { auto& o = dynamic_cast<OrganPlugin&> (p); o.applyPreset (OrganPlugin::presets()[1]); },
                [] (te::MidiList& seq)
                {
                    const int line[] = { 68, 70, 72, 75, 77, 75, 72, 70 };
                    for (int i = 0; i < 8; ++i)
                        addChord (seq, { line[i] }, i * 0.5, 0.45);
                    addChord (seq, { 56, 60, 63 }, 0.0, 4.0);
                }, 4.0);

        // Sampler instruments (silent fallback if packs are not installed)
        const struct { const char* id; std::initializer_list<int> notes; } samplerTests[] = {
            { "grand",      { 44, 56, 60, 63, 67 } },
            { "upright",    { 44, 56, 60, 63, 67 } },
            { "bassFinger", { 32 } },
            { "drums",      { 36 } },
        };

        for (const auto& t : samplerTests)
        {
            const juce::String id (t.id);
            render (engine, folder.getChildFile ("sampler_" + id + ".wav"), SamplerPlugin::xmlTypeName,
                    [id] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = id; },
                    [id, notes = std::vector<int> (t.notes)] (te::MidiList& seq)
                    {
                        if (id == "drums")
                        {
                            Grooves::writeTo (seq, Grooves::all()[1], 0.0, 4.0, 4.0);
                            return;
                        }
                        for (int v : { 40, 80, 120 })
                        {
                            const auto start = (v / 40 - 1) * 2.0;
                            for (auto n : notes)
                                seq.addNote (n, te::BeatPosition::fromBeats (start), te::BeatDuration::fromBeats (1.5), v, 0, nullptr);
                        }
                        seq.addControllerEvent (te::BeatPosition::fromBeats (6.0), 64, 127 << 7, nullptr);
                        for (auto n : notes)
                            seq.addNote (n + 2, te::BeatPosition::fromBeats (6.0), te::BeatDuration::fromBeats (0.5), 90, 0, nullptr);
                        seq.addControllerEvent (te::BeatPosition::fromBeats (9.0), 64, 0, nullptr);
                    }, 8.0);
        }

        // Takes: a clip with two takes plays the one chosen
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            auto makeTone = [&] (const juce::File& f, double hz)
            {
                f.deleteFile();
                juce::WavAudioFormat wav;
                auto w = WavFiles::writer (f, 44100.0, 1, 16);
                if (w == nullptr) return;
                juce::AudioBuffer<float> b (1, 44100 * 2);
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (0, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / 44100.0));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            };
            const auto take1 = folder.getChildFile ("take1.wav"), take2 = folder.getChildFile ("take2.wav");
            makeTone (take1, 440.0);
            makeTone (take2, 660.0);

            for (int which = 0; which < 2; ++which)
            {
                auto edit = te::createEmptyEdit (engine, folder.getChildFile ("takes.tracktionedit"));
                edit->ensureNumberOfAudioTracks (1);
                te::EditFileOperations (*edit).save (true, true, false);     // like a real song: the file exists
                auto* track = te::getAudioTracks (*edit)[0];
                const te::ClipPosition pos { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} };
                auto clip = track->insertWaveClip ("Vocal", take1, pos, false);
                clip->addTake (take1);
                clip->addTake (take2);
                Takes::select (*clip, which);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
                const auto out = folder.getChildFile ("takes_" + juce::String (which + 1) + ".wav");
                out.deleteFile();
                const auto ok = te::Renderer::renderToFile (*edit, out, false);
                std::cout << out.getFileName() << (ok ? " rendered" : " FAILED") << "  (takes: " << Takes::count (*clip)
                          << ", current " << Takes::current (*clip) + 1 << ")" << std::endl;
            }
        }

        // Audio editing: split, normalise, pitch, speed, fade, comp
        {
            const auto take1 = folder.getChildFile ("take1.wav"), take2 = folder.getChildFile ("take2.wav");
            auto editTest = [&] (const juce::String& name, std::function<void (te::WaveAudioClip&, te::AudioTrack&)> change)
            {
                auto edit = te::createEmptyEdit (engine, folder.getChildFile (name + ".tracktionedit"));
                edit->ensureNumberOfAudioTracks (1);
                te::EditFileOperations (*edit).save (true, true, false);
                auto* track = te::getAudioTracks (*edit)[0];
                const te::ClipPosition pos { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} };
                auto clip = track->insertWaveClip ("Vocal", take1, pos, false);
                change (*clip, *track);
                for (int i = 0; i < 100; ++i)      // give stretched clips time to prepare
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
                const auto out = folder.getChildFile ("edit_" + name + ".wav");
                out.deleteFile();
                const auto ok = te::Renderer::renderToFile (*edit, out, false);
                std::cout << out.getFileName() << (ok ? " rendered" : " FAILED") << "  clips " << track->getClips().size()
                          << "  length " << edit->getLength().inSeconds() << std::endl;
            };

            editTest ("split", [] (te::WaveAudioClip& c, te::AudioTrack&) { AudioEdit::splitAt (c, te::TimePosition::fromSeconds (1.0)); });
            editTest ("normalise", [] (te::WaveAudioClip& c, te::AudioTrack&)
            {
                std::cout << "  peak before " << AudioEdit::measurePeakDb (c) << " dB" << std::endl;
                AudioEdit::normalise (c, -1.0f);
                std::cout << "  clip gain " << c.getGainDB() << " dB" << std::endl;
            });
            editTest ("pitch12", [] (te::WaveAudioClip& c, te::AudioTrack&) { AudioEdit::setPitch (c, 12.0f); });
            editTest ("slow_keep", [] (te::WaveAudioClip& c, te::AudioTrack&) { AudioEdit::setSpeed (c, 0.5, true); });
            editTest ("fast_tape", [] (te::WaveAudioClip& c, te::AudioTrack&) { AudioEdit::setSpeed (c, 2.0, false); });
            editTest ("fadein", [] (te::WaveAudioClip& c, te::AudioTrack&) { c.setFadeIn (te::TimeDuration::fromSeconds (0.5)); });

            std::vector<Comp::Segment> segs { { 0.0, 2.0, 0 } };
            Comp::assign (segs, 1.0, 2.0, 1);
            const auto r = Comp::render ({ take1, take2 }, segs, 0.02, folder.getChildFile ("comp.wav"));
            std::cout << "comp.wav " << (r.wasOk() ? "rendered" : r.getErrorMessage()) << "  segments " << (int) segs.size() << std::endl;
        }

        // Mixer (Step 12): a short note dry, then with the shared reverb, then through EQ and compressor
        if (juce::SystemStats::getEnvironmentVariable ("GPS_BENCH", {}).isNotEmpty())
        {
            // How much computer power the organ and piano take (offline, one core),
            // and how clean the organ's overdrive is on a big chord (Leslie and vibrato off)
            struct Case { const char* type; const char* name; float drive; bool dry; };
            for (auto c : { Case { StudioKeysPlugin::xmlTypeName, "keys", 0, false },
                            Case { OrganPlugin::xmlTypeName, "organ", -1, false },
                            Case { OrganPlugin::xmlTypeName, "organ_dry_nodrive", 0.0f, true },
                            Case { OrganPlugin::xmlTypeName, "organ_dry_drive", -1, true },
                            Case { OrganPlugin::xmlTypeName, "organ_dry_drive_max", 1.0f, true } })
            {
                auto edit = te::createEmptyEdit (engine, folder.getChildFile ("bench.tracktionedit"));
                edit->ensureNumberOfAudioTracks (1);
                auto* track = te::getAudioTracks (*edit)[0];
                auto plugin = edit->getPluginCache().createNewPlugin (c.type, {});
                if (c.drive >= 0) plugin->state.setProperty ("drive", c.drive, nullptr);
                if (c.dry) { plugin->state.setProperty ("leslie", 0, nullptr); plugin->state.setProperty ("vibrato", 0, nullptr); plugin->state.setProperty ("click", 0.0f, nullptr); }
                track->pluginList.insertPlugin (plugin, 0, nullptr);
                auto clip = track->insertMIDIClip (te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (20.0)), nullptr);
                for (int b = 0; b < 36; b += 4)
                    addChord (clip->getSequence(), { 48, 55, 60, 64, 67, 72 }, b, 4.0);
                auto out = folder.getChildFile (juce::String ("bench_") + c.name + ".wav");
                out.deleteFile();
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                te::Renderer::renderToFile (*edit, out, false);
                const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
                std::cout << "bench " << c.name << ": 20 s of 6-note chords took " << (int) ms << " ms ("
                          << juce::String (20000.0 / ms, 1) << "x real time)" << std::endl;
            }
            return true;
        }

        if (auto v = juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_VOICE", {}); v.isNotEmpty())
        {
            vocalTuneTests (engine, folder, juce::File (v));
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_RELEASE", {}).isNotEmpty())
        {
            releaseTests (folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_ANALYSER", {}).isNotEmpty())
        {
            analyserTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_BUSES", {}).isNotEmpty())
        {
            busTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PSALMIST", {}).isNotEmpty())
        {
            psalmistTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SILENT", {}).isNotEmpty())
        {
            neverSilentTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_LEARN", {}).isNotEmpty())
        {
            learnTests (folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_LIVELY", {}).isNotEmpty())
        {
            livelyBandTests (engine);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SAFETY", {}).isNotEmpty())
        {
            songSafetyTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_DELAY", {}).isNotEmpty())
        {
            latencyTests();
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_FEEL", {}).isNotEmpty())
        {
            realFeelTests (folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PERC", {}).isNotEmpty())
        {
            percussionPackTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_GUITAR", {}).isNotEmpty())
        {
            guitarPackTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_NAMES", {}).isNotEmpty())
        {
            trackNameTests (engine);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_FILES", {}).isNotEmpty())
        {
            songFilesTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_CLOSING", {}).isNotEmpty())
        {
            backgroundWorkTests (folder, true);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_TEMPO", {}).isNotEmpty())
        {
            tempoFollowTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_STEP22", {}).isNotEmpty())
        {
            step22Tests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_AFRICA", {}).isNotEmpty())
        {
            africanTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_KEYS", {}).isNotEmpty())
        {
            rhodesTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_BASS", {}).isNotEmpty())
        {
            bassTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_KEYCHANGE", {}).isNotEmpty())
        {
            keyChangeTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_ROLL", {}).isNotEmpty())
        {
            rollToolsTests();
            patternTests (engine, folder);
            slicerTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_BAND", {}).isNotEmpty())
        {
            backingTests (engine, folder);
            bandControlTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_LAPTOP", {}).isNotEmpty())
        {
            harmonyLaptopTests (engine, folder);
            return true;
        }

        if (const auto real = juce::SystemStats::getEnvironmentVariable ("GPS_REAL_SFZ", {}); real.isNotEmpty())
        {
            realSfzTest (engine, folder, juce::File (real));
            return true;
        }

        if (const auto br = juce::SystemStats::getEnvironmentVariable ("GPS_BAND_REPORT", {}); br.isNotEmpty())
        {
            juce::File (br).createDirectory();
            bandReport (engine, juce::File (br));
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SECTIONMIX", {}).isNotEmpty())
        {
            sectionMixTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PSALMIST2", {}).isNotEmpty())
        {
            psalmistStudioTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_HEALTH", {}).isNotEmpty())
        {
            songHealthTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_CHORDPLAYER", {}).isNotEmpty())
        {
            chordPlayerTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SOLOGUITAR", {}).isNotEmpty())
        {
            soloGuitarTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SYNTH", {}).isNotEmpty())
        {
            synthTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_ORCHESTRA", {}).isNotEmpty())
        {
            orchestraTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_BANDSTYLES", {}).isNotEmpty())
        {
            bandStylesTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_MIXTOOLS", {}).isNotEmpty())
        {
            mixToolsTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_FLEX", {}).isNotEmpty())
        {
            flexTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PART3", {}).isNotEmpty())
        {
            vocalPart3Tests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PITCHEDIT", {}).isNotEmpty())
        {
            pitchEditTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_OVERDUB", {}).isNotEmpty())
        {
            overdubTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_VOCALSOUND", {}).isNotEmpty())
        {
            vocalSoundTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PLAYFEEL", {}).isNotEmpty())
        {
            playFeelTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_TRACKTOOLS", {}).isNotEmpty())
        {
            trackToolTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_RANGE", {}).isNotEmpty())
        {
            rangeTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_FOLDERS", {}).isNotEmpty())
        {
            folderTests (engine, folder);
            crashReportTests (folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_TEMPOMAP", {}).isNotEmpty())
        {
            tempoMapTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SCROLL", {}).isNotEmpty())
        {
            scrollTests();
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_MELODY", {}).isNotEmpty())
        {
            melodyTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_PAD", {}).isNotEmpty())
        {
            padTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_ORGAN", {}).isNotEmpty())
        {
            organTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_V120", {}).isNotEmpty())
        {
            safetyTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_LOAD_REPORT", {}).isNotEmpty())
        {
            loadReport (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_BREATHS", {}).isNotEmpty())
        {
            breathTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_BANDPRO", {}).isNotEmpty())
        {
            bandQualityTests();
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_INSTALL", {}).isNotEmpty())
        {
            sfzInstallTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_ARRANGE", {}).isNotEmpty())
        {
            arrangeTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_SFZ", {}).isNotEmpty())
        {
            sfzFileTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_ROOM", {}).isNotEmpty())
        {
            roomReverbTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_LEAK", {}).isNotEmpty())
        {
            leakTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_HARMONY", {}).isNotEmpty())
        {
            harmonyTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_TIMING", {}).isNotEmpty())
        {
            timingTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_DEESS", {}).isNotEmpty())
        {
            deEsserTests (engine, folder);
            return true;
        }

        if (juce::SystemStats::getEnvironmentVariable ("GPS_ONLY_LOOPS", {}).isNotEmpty())
        {
            loopTests (engine, folder);
            mySoundsTests (engine, folder);
            return true;
        }

        // Drum grooves (Step 17): every groove writes notes inside its bars
        {
            int bad = 0;
            for (const auto& g : Grooves::all())
            {
                te::MidiList seq;
                const auto bar = Grooves::numSteps (g) / (double) g.stepsPerBeat;
                Grooves::writeTo (seq, g, 0.0, bar * 2.0, bar, nullptr);
                bool ok = seq.getNotes().size() > 0;
                for (auto* n : seq.getNotes())
                    ok = ok && n->getStartBeat().inBeats() < bar * 2.0 - 1.0e-6;
                for (const auto& l : g.lanes)
                    ok = ok && (int) std::strlen (l.steps) == Grooves::numSteps (g);
                if (! ok) { ++bad; std::cout << "groove " << g.name << ": FAILED" << std::endl; }
            }
            std::cout << "grooves: " << Grooves::all().size() << " checked, " << (bad == 0 ? "ok" : "FAILED") << std::endl;

            render (engine, folder.getChildFile ("drums_praise_shuffle.wav"), SamplerPlugin::xmlTypeName,
                    [] (te::Plugin& p) { dynamic_cast<SamplerPlugin&> (p).instrumentId = "drums"; },
                    [] (te::MidiList& seq)
                    {
                        for (const auto& g : Grooves::all())
                            if (juce::String (g.name) == "Praise shuffle")
                                Grooves::writeTo (seq, g, 0.0, 8.0, 4.0, nullptr);
                    }, 6.0);
        }

        loopTests (engine, folder);
        mySoundsTests (engine, folder);
        deEsserTests (engine, folder);
        timingTests (engine, folder);
        harmonyTests (engine, folder);
        harmonyLaptopTests (engine, folder);
        leakTests (engine, folder);
        roomReverbTests (engine, folder);
        sfzFileTests (engine, folder);
        arrangeTests (engine, folder);
        sfzInstallTests (engine, folder);
        bandQualityTests();
        breathTests (engine, folder);
        safetyTests (engine, folder);
        organTests (engine, folder);
        padTests (engine, folder);
        melodyTests (engine, folder);
        scrollTests();
        tempoMapTests (engine, folder);
        folderTests (engine, folder);
        crashReportTests (folder);
        rangeTests (engine, folder);
        sectionMixTests (engine, folder);
        trackToolTests (engine, folder);
        playFeelTests (engine, folder);
        vocalSoundTests (engine, folder);
        overdubTests (engine, folder);
        pitchEditTests (engine, folder);
        vocalPart3Tests (engine, folder);
        flexTests (engine, folder);
        mixToolsTests (engine, folder);
        bandStylesTests (engine, folder);
        orchestraTests (engine, folder);
        synthTests (engine, folder);
        soloGuitarTests (engine, folder);
        chordPlayerTests (engine, folder);
        songHealthTests (engine, folder);
        psalmistStudioTests (engine, folder);
        backingTests (engine, folder);
        bandControlTests (engine, folder);
        rollToolsTests();
        patternTests (engine, folder);
        slicerTests (engine, folder);
        rhodesTests (engine, folder);
        bassTests (engine, folder);
        keyChangeTests (engine, folder);
        africanTests (engine, folder);
        step22Tests (engine, folder);
        tempoFollowTests (engine, folder);
        backgroundWorkTests (folder, false);
        songFilesTests (engine, folder);
        trackNameTests (engine);
        guitarPackTests (engine, folder);
        percussionPackTests (engine, folder);
        realFeelTests (folder);
        latencyTests();
        songSafetyTests (engine, folder);
        livelyBandTests (engine);
        learnTests (folder);
        neverSilentTests (engine, folder);
        psalmistTests (engine, folder);
        busTests (engine, folder);
        analyserTests (engine, folder);
        releaseTests (folder);

        mixerTests (engine, folder);
        automationTests (engine, folder);
        exportTests (engine, folder);
        masteringTests (engine, folder);
        if (auto v = juce::SystemStats::getEnvironmentVariable ("GPS_TEST_VOICE", {}); v.isNotEmpty())
            vocalTuneTests (engine, folder, juce::File (v));

        // Plugins (Step 11): only when a folder of test VST3 plugins is given
        if (auto dir = juce::SystemStats::getEnvironmentVariable ("GPS_TEST_VST3_DIR", {}); dir.isNotEmpty())
            pluginTests (engine, juce::File (dir), folder);

        return true;
    }
}
