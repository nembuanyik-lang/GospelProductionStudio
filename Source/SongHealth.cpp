#include "SongHealth.h"
#include "SamplerPlugin.h"
#include "StudioEngine.h"
#include "Mixing.h"
#include "PluginHost.h"

namespace SongHealth
{
    bool stillLoading (te::Edit& edit)
    {
        for (auto* t : te::getAudioTracks (edit))
            for (auto* p : t->pluginList.getPlugins())
            {
                if (auto* s = dynamic_cast<SamplerPlugin*> (p))
                    if (s->getStatus() == SamplerPlugin::Status::loading) return true;
                if (auto* ep = dynamic_cast<te::ExternalPlugin*> (p))
                    if (ep->isInitialisingAsync()) return true;
            }
        return false;
    }

    std::vector<Problem> find (te::Edit& edit)
    {
        std::vector<Problem> out;
        for (auto* t : te::getAudioTracks (edit))
        {
            if (t->isMuted (false) && t->getClips().isEmpty()) continue;
            if (auto* inst = StudioEngine::getInstrumentPlugin (*t))
            {
                if (auto* s = dynamic_cast<SamplerPlugin*> (inst))
                {
                    const auto st = s->getStatus();
                    if (st == SamplerPlugin::Status::notInstalled && s->isSfzFile())
                    {
                        const juce::File f (s->sfzPath.get());
                        out.push_back ({ Problem::Kind::sfzMissing, t, t->getName(), f.getFileName(), f });
                    }
                    else if (st == SamplerPlugin::Status::notInstalled && ! s->hasBuiltInSound())
                        out.push_back ({ Problem::Kind::notDownloaded, t, t->getName(), s->getName(), {} });
                    else if (st == SamplerPlugin::Status::failed)
                        out.push_back ({ Problem::Kind::couldNotLoad, t, t->getName(), s->getName(),
                                         s->isSfzFile() ? juce::File (s->sfzPath.get()) : juce::File() });
                }
                if (auto* ep = dynamic_cast<te::ExternalPlugin*> (inst))
                    if (! ep->isInitialisingAsync() && ep->getAudioPluginInstance() == nullptr)
                        out.push_back ({ Problem::Kind::pluginMissing, t, t->getName(), ep->state[te::IDs::name].toString(), {} });
            }
            // Effects that are plugins
            for (auto* p : t->pluginList.getPlugins())
                if (auto* ep = dynamic_cast<te::ExternalPlugin*> (p))
                    if (p != StudioEngine::getInstrumentPlugin (*t) && ! ep->isInitialisingAsync() && ep->getAudioPluginInstance() == nullptr)
                        out.push_back ({ Problem::Kind::pluginMissing, t, t->getName(), ep->state[te::IDs::name].toString(), {} });

            // Recordings whose file is gone
            for (auto* c : t->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto f = w->getSourceFileReference().getFile();
                    if (f != juce::File() && ! f.existsAsFile())
                    {
                        // one line per missing file on a track, however many clips use it
                        auto same = std::find_if (out.begin(), out.end(), [&] (const Problem& p)
                                                  { return p.kind == Problem::Kind::recordingMissing && p.track == t && p.file == f; });
                        if (same != out.end()) ++same->count;
                        else out.push_back ({ Problem::Kind::recordingMissing, t, t->getName(), c->getName(), f });
                    }
                }
        }
        return out;
    }

    juce::String describe (const std::vector<Problem>& problems)
    {
        juce::StringArray lines;
        int shown = 0;
        for (auto& p : problems)
        {
            if (++shown > 12) { lines.add ("... and " + juce::String ((int) problems.size() - 12) + " more."); break; }
            switch (p.kind)
            {
                case Problem::Kind::sfzMissing:       lines.add (p.trackName + ": the sound file \"" + p.what + "\" is not on this computer (moved or deleted)."); break;
                case Problem::Kind::notDownloaded:    lines.add (p.trackName + ": \"" + p.what + "\" is not downloaded yet (Sounds)."); break;
                case Problem::Kind::couldNotLoad:     lines.add (p.trackName + ": \"" + p.what + "\" could not load."); break;
                case Problem::Kind::pluginMissing:    lines.add (p.trackName + ": the plugin \"" + p.what + "\" is not installed here."); break;
                case Problem::Kind::recordingMissing: lines.add (p.trackName + ": the recording file " + p.file.getFileName() + " is missing"
                                                                 + (p.count > 1 ? " (used by " + juce::String (p.count) + " clips)." : juce::String ("."))); break;
            }
        }
        return lines.joinIntoString ("\n");
    }

    bool relinkSfz (Problem& p, const juce::File& newFile)
    {
        if (p.track == nullptr || ! newFile.existsAsFile()) return false;
        if (auto* s = dynamic_cast<SamplerPlugin*> (StudioEngine::getInstrumentPlugin (*p.track)))
        {
            s->sfzPath = newFile.getFullPathName();
            s->instrumentId = "sfz";
            s->reloadInstrument();
            return true;
        }
        return false;
    }

    int relinkRecordings (te::Edit& edit, const juce::File& folder)
    {
        int found = 0;
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto f = w->getSourceFileReference().getFile();
                    if (f == juce::File() || f.existsAsFile()) continue;
                    const auto candidate = folder.getChildFile (f.getFileName());
                    if (candidate.existsAsFile())
                    {
                        w->getSourceFileReference().setToFile (candidate, te::SourceFileReference::PathStyle::alwaysAbsolute, false);
                        ++found;
                    }
                }
        return found;
    }
}
