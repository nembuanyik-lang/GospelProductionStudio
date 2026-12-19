#include "TrackTools.h"
#include "StudioEngine.h"
#include "SectionMix.h"

namespace TrackTools
{
namespace
{
    // The track's own fader and meter stay with the track
    bool isTrackOwn (te::Plugin& p)
    {
        return dynamic_cast<te::VolumeAndPanPlugin*> (&p) != nullptr || dynamic_cast<te::LevelMeterPlugin*> (&p) != nullptr;
    }
}

te::AudioTrack* duplicate (te::Edit& edit, te::AudioTrack& track, bool withClips)
{
    auto copy = edit.copyTrack (&track, te::TrackInsertPoint (track, false));
    auto* t = dynamic_cast<te::AudioTrack*> (copy.get());
    if (t == nullptr) return nullptr;
    t->setName (StudioEngine::uniqueTrackName (edit, track.getName() + " (copy)"));
    if (! withClips)
    {
        const auto clips = t->getClips();
        for (auto* c : clips) c->removeFromParent();
    }
    t->state.removeProperty ("gpsBandLead", &edit.getUndoManager());     // the band's melody player stays the original
    SectionMix::rebuild (*t);
    return t;
}

Sound copySound (te::AudioTrack& track)
{
    Sound s;
    s.from = track.getName();
    auto* instrument = StudioEngine::getInstrumentPlugin (track);
    for (auto* p : track.pluginList.getPlugins())
    {
        if (p == nullptr || isTrackOwn (*p)) continue;
        p->flushPluginStateToValueTree();
        if (p == instrument) s.instrumentIndex = s.plugins.size();
        s.plugins.add (p->state.createCopy());
    }
    return s;
}

juce::String pasteSound (te::AudioTrack& target, const Sound& sound)
{
    if (sound.isEmpty()) return "Nothing was copied.";
    auto& edit = target.edit;
    auto* keepInstrument = StudioEngine::getInstrumentPlugin (target);
    const bool targetPlays = StudioEngine::isInstrumentTrack (target);
    const bool takeInstrument = sound.instrumentIndex >= 0 && targetPlays;
    if (takeInstrument) keepInstrument = nullptr;

    // Out with the old sound and effects (the fader, the meter and, if kept, the instrument stay)
    for (auto* p : target.pluginList.getPlugins())
        if (p != nullptr && ! isTrackOwn (*p) && p != keepInstrument)
            p->deleteFromParent();

    // In with the copies, in order, before the fader (after the kept instrument)
    int index = keepInstrument != nullptr ? target.pluginList.indexOf (keepInstrument) + 1 : 0;
    int pasted = 0;
    for (int i = 0; i < sound.plugins.size(); ++i)
    {
        if (i == sound.instrumentIndex && ! takeInstrument) continue;
        auto state = sound.plugins[i].createCopy();
        te::EditItemID::remapIDs (state, nullptr, edit);
        if (target.pluginList.insertPlugin (state, index) != nullptr) { ++index; ++pasted; }
    }
    SectionMix::rebuild (target);

    if (takeInstrument) return "The sound and " + juce::String (pasted - 1) + " effect" + (pasted - 1 == 1 ? "" : "s") + " of " + sound.from;
    if (sound.instrumentIndex >= 0 && ! targetPlays) return "The effects of " + sound.from + " (a voice track keeps its own sound)";
    return juce::String (pasted) + " effect" + (pasted == 1 ? "" : "s") + " of " + sound.from;
}
}
