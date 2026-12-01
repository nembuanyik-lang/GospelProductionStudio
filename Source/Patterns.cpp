#include "Patterns.h"

namespace Patterns
{
    namespace
    {
        const juce::Identifier patternId ("gpsPattern"), patternName ("gpsPatternName");

        std::vector<te::MidiClip*> allMidiClips (te::Edit& edit)
        {
            std::vector<te::MidiClip*> out;
            for (auto* t : te::getAudioTracks (edit))
                for (auto* c : t->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c)) out.push_back (mc);
            return out;
        }
    }

    bool isPattern (const te::Clip& c)            { return c.state.hasProperty (patternId); }
    juce::String idOf (const te::Clip& c)         { return c.state.getProperty (patternId).toString(); }

    std::vector<te::MidiClip*> copiesOf (te::Edit& edit, const juce::String& id)
    {
        std::vector<te::MidiClip*> out;
        if (id.isEmpty()) return out;
        for (auto* c : allMidiClips (edit))
            if (idOf (*c) == id) out.push_back (c);
        return out;
    }

    juce::String nameOf (te::Edit& edit, const juce::String& id)
    {
        for (auto* c : copiesOf (edit, id))
            if (c->state.hasProperty (patternName)) return c->state.getProperty (patternName).toString();
        return "Pattern";
    }

    juce::String makePattern (te::MidiClip& clip)
    {
        if (isPattern (clip)) return nameOf (clip.edit, idOf (clip));
        // The next free number
        int next = 1;
        for (auto* c : allMidiClips (clip.edit))
            if (c->state.hasProperty (patternName))
                next = juce::jmax (next, c->state.getProperty (patternName).toString().getTrailingIntValue() + 1);
        const auto name = "Pattern " + juce::String (next);
        auto* um = &clip.edit.getUndoManager();
        clip.state.setProperty (patternId, juce::Uuid().toString(), um);
        clip.state.setProperty (patternName, name, um);
        if (! clip.getName().startsWith ("Pattern"))
            clip.setName (name + (clip.getName().isNotEmpty() ? ": " + clip.getName() : juce::String()));
        return name;
    }

    void makeUnique (te::MidiClip& clip)
    {
        auto* um = &clip.edit.getUndoManager();
        clip.state.removeProperty (patternId, um);
        clip.state.removeProperty (patternName, um);
        auto name = clip.getName();
        if (name.startsWith ("Pattern"))
            clip.setName (name.fromFirstOccurrenceOf (": ", false, false).isNotEmpty() ? name.fromFirstOccurrenceOf (": ", false, false) : juce::String ("Clip"));
    }

    void syncFrom (te::MidiClip& src)
    {
        const auto id = idOf (src);
        for (auto* c : copiesOf (src.edit, id))
            if (c != &src && ! c->getSequence().state.isEquivalentTo (src.getSequence().state))
                c->getSequence().copyFrom (src.getSequence(), &src.edit.getUndoManager());
    }

    int repeat (te::MidiClip& clip, int times)
    {
        auto* track = clip.getClipTrack();
        if (track == nullptr) return 0;
        makePattern (clip);
        const auto len = clip.getPosition().getLength();
        if (len <= te::TimeDuration()) return 0;
        auto at = clip.getPosition().getEnd();
        if (times < 0)
        {
            // To the end of the song: the last clip, Chord Track chord or section on any track
            auto end = te::TimePosition();
            for (auto* t : te::getAllTracks (clip.edit))
                if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
                    for (auto* c : ct->getClips()) end = juce::jmax (end, c->getPosition().getEnd());
            times = (int) std::floor ((end - at).inSeconds() / len.inSeconds() + 1.0e-6);
        }
        int made = 0;
        for (int i = 0; i < times; ++i)
        {
            // Skip places where this track already has a clip
            bool taken = false;
            for (auto* c : track->getClips())
                if (c->getPosition().getStart() < at + len - te::TimeDuration::fromSeconds (0.001) && c->getPosition().getEnd() > at + te::TimeDuration::fromSeconds (0.001))
                    taken = true;
            if (! taken)
                if (auto copy = te::duplicateClip (clip))
                {
                    copy->setStart (at, false, true);
                    ++made;
                }
            at = at + len;
        }
        return made;
    }

    void addClipMenu (juce::PopupMenu& menu, te::Clip& clip, int id)
    {
        auto* mc = dynamic_cast<te::MidiClip*> (&clip);
        if (mc == nullptr) return;
        juce::PopupMenu sub;
        if (isPattern (clip))
        {
            const auto n = (int) copiesOf (clip.edit, idOf (clip)).size();
            sub.addSectionHeader (nameOf (clip.edit, idOf (clip)) + ": " + juce::String (n) + (n == 1 ? " copy" : " copies") + ", all the same");
        }
        else
            sub.addItem (id + 0, "Make it a pattern (its copies change together)");
        sub.addItem (id + 1, "Repeat it 2 times");
        sub.addItem (id + 2, "Repeat it 4 times");
        sub.addItem (id + 3, "Repeat it 8 times");
        sub.addItem (id + 4, "Repeat it to the end of the song");
        if (isPattern (clip))
        {
            sub.addSeparator();
            sub.addItem (id + 5, "Make this copy unique (change it on its own)");
        }
        menu.addSubMenu (isPattern (clip) ? "Pattern  (" + nameOf (clip.edit, idOf (clip)) + ")" : juce::String ("Pattern"), sub);
    }

    juce::String handleClipMenu (int item, int id, te::Clip& clip)
    {
        auto* mc = dynamic_cast<te::MidiClip*> (&clip);
        if (mc == nullptr) return {};
        clip.edit.getUndoManager().beginNewTransaction ("Pattern");
        switch (item - id)
        {
            case 0: return makePattern (*mc) + ": duplicate it (Ctrl+D) or repeat it, and every copy plays the same notes. Change one, they all change.";
            case 1: case 2: case 3: case 4:
            {
                const int times[] = { 2, 4, 8, -1 };
                const int made = repeat (*mc, times[item - id - 1]);
                return juce::String (made) + (made == 1 ? " copy" : " copies") + " of " + nameOf (clip.edit, idOf (clip))
                       + " placed after it. Edit any copy and they all change.";
            }
            case 5: makeUnique (*mc); return "This copy is now on its own: changing it no longer changes the others.";
            default: return {};
        }
    }

    //==========================================================================
    Sync::Sync (te::Edit& e) : edit (e)          { edit.state.addListener (this); }
    Sync::~Sync()                                { edit.state.removeListener (this); cancelPendingUpdate(); }

    void Sync::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&)   { consider (t); }
    void Sync::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree&)           { consider (parent); }
    void Sync::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree&, int)    { consider (parent); }

    void Sync::consider (juce::ValueTree t)
    {
        if (syncing) return;
        bool inSequence = false;
        for (; t.isValid(); t = t.getParent())
        {
            if (t.hasType (te::IDs::SEQUENCE)) inSequence = true;
            if (t.hasType (te::IDs::MIDICLIP))
            {
                if (inSequence && t.hasProperty (patternId))
                {
                    dirty.addIfNotAlreadyThere (t);
                    triggerAsyncUpdate();
                }
                return;
            }
        }
    }

    void Sync::flush()                            { handleUpdateNowIfNeeded(); }

    void Sync::handleAsyncUpdate()
    {
        const juce::ScopedValueSetter<bool> busy (syncing, true);
        const auto changed = dirty;
        dirty.clear();
        for (auto& t : changed)
            for (auto* c : allMidiClips (edit))
                if (c->state == t) { syncFrom (*c); break; }
    }
}
