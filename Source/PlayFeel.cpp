#include "PlayFeel.h"
#include "ChordTrack.h"
#include "StudioEngine.h"
#include "Backing.h"
#include "TempoMap.h"

namespace PlayFeel
{
namespace
{
    constexpr int pedal = 64;
    constexpr double together = 0.08;        // notes starting this close are one chord

    // The note starts, grouped into chords: { start, number of notes, lowest pitch }
    struct Onset { double start; int count; int lowest; };

    std::vector<Onset> onsets (te::MidiList& list)
    {
        std::vector<std::pair<double, int>> starts;
        for (auto* n : list.getNotes())
            if (! n->isMute()) starts.push_back ({ n->getStartBeat().inBeats(), n->getNoteNumber() });
        std::sort (starts.begin(), starts.end());
        std::vector<Onset> out;
        for (auto& [s, p] : starts)
        {
            if (! out.empty() && s - out.back().start < together) { ++out.back().count; out.back().lowest = juce::jmin (out.back().lowest, p); }
            else out.push_back ({ s, 1, p });
        }
        return out;
    }

    double songToContent (te::MidiClip& mc, double songBeat)
    {
        return songBeat - mc.getStartBeat().inBeats() + mc.getOffsetInBeats().inBeats();
    }

    void removePedalEvents (te::MidiList& list, juce::UndoManager* um)
    {
        for (int i = list.getControllerEvents().size(); --i >= 0;)
            if (auto* e = list.getControllerEvents()[i]; e != nullptr && e->getType() == pedal)
                list.removeControllerEvent (*e, um);
    }
}

bool hasSustainPedal (te::MidiClip& mc)
{
    for (auto* e : mc.getSequence().getControllerEvents())
        if (e->getType() == pedal) return true;
    return false;
}

int removeSustainPedal (te::MidiClip& mc)
{
    int n = 0;
    for (auto* e : mc.getSequence().getControllerEvents()) if (e->getType() == pedal) ++n;
    removePedalEvents (mc.getSequence(), &mc.edit.getUndoManager());
    return n;
}

Report addSustainPedal (te::MidiClip& mc)
{
    Report r;
    auto& list = mc.getSequence();
    auto* um = &mc.edit.getUndoManager();
    const auto on = onsets (list);
    if (on.empty()) return r;
    double lastEnd = 0.0;
    for (auto* n : list.getNotes()) lastEnd = juce::jmax (lastEnd, n->getStartBeat().inBeats() + n->getLengthBeats().inBeats());

    // Where the harmony changes: the Chord Track's chords in this clip, else the chords in the playing
    std::vector<double> changes;
    const auto first = on.front().start;
    for (auto& e : ChordTrack::getEvents (mc.edit))
    {
        const auto b = songToContent (mc, e.start);
        if (b > first + 0.25 && b < lastEnd - 0.1) changes.push_back (b);
    }
    if (changes.empty())
    {
        double last = first;
        for (auto& o : on)
        {
            const bool newChord = o.count >= 2 || o.lowest < 60;          // a chord, or a new bass note from the left hand
            if (newChord && o.start - last >= 0.75) { changes.push_back (o.start); last = o.start; }
        }
    }
    std::sort (changes.begin(), changes.end());

    removePedalEvents (list, um);
    auto add = [&] (double beat, bool down)
    {
        list.addControllerEvent (te::BeatPosition::fromBeats (juce::jmax (0.0, beat)), pedal, (down ? 127 : 0) << 7, um);
    };
    double lastDown = first + 0.06;
    add (lastDown, true);
    for (auto c : changes)
    {
        // Up as the new chord comes, down again just after it sounds: the old chord stops, the new one joins on
        const auto up = juce::jmax (lastDown + 0.05, c - 0.01);
        add (up, false);
        lastDown = c + 0.08;
        add (lastDown, true);
        ++r.changes;
    }
    // After the last note the pedal holds about a bar, so the end rings out
    const auto bar = TempoMap::beatsPerBarAt (mc.edit, mc.getStartBeat().inBeats() + lastEnd - mc.getOffsetInBeats().inBeats());
    const auto release = lastEnd + bar;
    add (release, false);

    // The clip must reach that far, or the end is cut where the clip stops
    const auto contentEnd = mc.getOffsetInBeats().inBeats() + (mc.getEndBeat() - mc.getStartBeat()).inBeats();
    if (! mc.isLooping() && contentEnd < release + 0.1)
    {
        const auto newEnd = mc.getStartBeat().inBeats() + (release + 0.25 - mc.getOffsetInBeats().inBeats());
        bool room = true;
        if (auto* ct = mc.getClipTrack())
            for (auto* other : ct->getClips())
                if (other != &mc && other->getStartBeat().inBeats() >= mc.getEndBeat().inBeats() - 1.0e-6
                    && other->getStartBeat().inBeats() < newEnd) room = false;
        if (room)
        {
            mc.setEnd (mc.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (newEnd)), true);
            r.clipLengthened = true;
        }
    }
    return r;
}

int connectNotes (te::MidiList& list, const juce::Array<te::MidiNote*>& notes, double maxGap, juce::UndoManager* um)
{
    const auto on = onsets (list);
    int n = 0;
    for (auto* note : notes)
    {
        if (note == nullptr || note->isMute()) continue;
        const auto s = note->getStartBeat().inBeats();
        const auto e = s + note->getLengthBeats().inBeats();
        const Onset* next = nullptr;
        for (auto& o : on) if (o.start > s + together) { next = &o; break; }
        if (next == nullptr || e >= next->start - 0.005 || next->start - e > maxGap) continue;
        note->setStartAndLength (note->getStartBeat(), te::BeatDuration::fromBeats (next->start - s), um);
        ++n;
    }
    return n;
}

int connectNotes (te::MidiClip& mc, double maxGap)
{
    auto& list = mc.getSequence();
    juce::Array<te::MidiNote*> all;
    for (auto* note : list.getNotes()) all.add (note);
    return connectNotes (list, all, maxGap, &mc.edit.getUndoManager());
}

bool looksPlayed (te::MidiClip& mc)
{
    if (Backing::isBandClip (mc)) return false;
    int off = 0, total = 0;
    for (auto* n : mc.getSequence().getNotes())
    {
        const auto s = n->getStartBeat().inBeats() * 4.0;
        ++total;
        if (std::abs (s - std::round (s)) > 0.08) ++off;
    }
    return total >= 4 && off * 3 >= total;
}

bool isKeyboardSound (te::AudioTrack& t)
{
    const auto id = StudioEngine::getInstrumentId (t);
    const auto name = (t.getName() + " " + id).toLowerCase();
    for (auto* w : { "grand", "upright", "rhodes", "studiokeys", "organ", "piano", "keys", "wurli", "ep200" })
        if (name.contains (w)) return true;
    return false;
}
}
