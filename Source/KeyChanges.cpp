#include "KeyChanges.h"
#include "StudioEngine.h"
#include "Patterns.h"

namespace KeyChanges
{
static const juce::Identifier listId ("GPS_KEYCHANGES"), changeId ("KEYCHANGE"), beatId ("beat"), shiftId ("shift");
static constexpr double eps = 1.0e-6;

static juce::ValueTree getTree (te::Edit& edit)
{
    return edit.state.getOrCreateChildWithName (listId, nullptr);
}

std::vector<Change> get (te::Edit& edit)
{
    std::vector<Change> list;
    auto tree = edit.state.getChildWithName (listId);
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto v = tree.getChild (i);
        if (! v.hasType (changeId)) continue;
        list.push_back ({ (double) v.getProperty (beatId, 0.0), (int) v.getProperty (shiftId, 0), v });
    }
    std::sort (list.begin(), list.end(), [] (const Change& a, const Change& b) { return a.beat < b.beat; });
    return list;
}

int shiftAt (te::Edit& edit, double beat)
{
    int shift = 0;
    for (auto& c : get (edit))
        if (c.beat <= beat + eps) shift = c.shift;
    return shift;
}

Theory::Key shifted (const Theory::Key& songKey, int shift)
{
    if (shift == 0)
        return songKey;
    const int tonic = ((songKey.tonic + shift) % 12 + 12) % 12;
    return Theory::keyFromSong (tonic, songKey.minor, {});
}

Theory::Key keyAt (te::Edit& edit, const Theory::Key& songKey, double beat)
{
    return shifted (songKey, shiftAt (edit, beat));
}

std::vector<Region> regions (te::Edit& edit)
{
    std::vector<Region> out;
    double start = 0.0;
    int shift = 0;
    for (auto& c : get (edit))
    {
        if (c.beat > start + eps) out.push_back ({ start, c.beat, shift });
        start = c.beat;
        shift = c.shift;
    }
    out.push_back ({ start, 1.0e9, shift });
    return out;
}

bool hasChangeAt (te::Edit& edit, double beat)
{
    for (auto& c : get (edit))
        if (std::abs (c.beat - beat) < 1.0e-3) return true;
    return false;
}

juce::String keyName (const Theory::Key& k)
{
    return Theory::noteName (k.tonic, k.flats) + (k.minor ? " minor" : " major");
}

juce::String deltaName (int delta)
{
    switch (delta)
    {
        case  1: return "up a half step";
        case  2: return "up a whole step";
        case  3: return "up a minor third";
        case  4: return "up a major third";
        case  5: return "up a fourth";
        case -1: return "down a half step";
        case -2: return "down a whole step";
        case -3: return "down a minor third";
        default: return (delta > 0 ? "up " : "down ") + juce::String (std::abs (delta)) + " semitones";
    }
}

//==============================================================================
static bool isPitched (te::AudioTrack& t)
{
    if (! StudioEngine::isInstrumentTrack (t))
        return false;
    const auto id = StudioEngine::getInstrumentId (t);
    if (id == "drums" || id == "percussion" || id == "mysounds")      // drum and sample keys are sounds, not pitches
        return false;
    const auto name = t.getName().toLowerCase();
    return ! (name.contains ("drum") || name.contains ("perc") || name.startsWith ("slices"));
}

int transposeNotes (te::Edit& edit, double from, double to, int semitones, juce::StringArray* tracksMoved, int* patternsMadeSeparate)
{
    if (semitones == 0)
        return 0;
    auto* um = &edit.getUndoManager();
    int moved = 0;
    for (auto* t : te::getAudioTracks (edit))
    {
        if (! isPitched (*t)) continue;
        bool any = false;
        for (auto* c : t->getClips())
        {
            auto* mc = dynamic_cast<te::MidiClip*> (c);
            if (mc == nullptr) continue;
            const double contentStart = mc->getContentStartBeat().inBeats();
            auto inRange = [&] (te::MidiNote& n)
            {
                const auto b = contentStart + n.getStartBeat().inBeats();
                return b >= from - eps && b < to - eps;
            };
            bool needed = false;
            for (auto* n : mc->getSequence().getNotes())
                if (inRange (*n)) { needed = true; break; }
            if (! needed) continue;

            // A pattern's copies change together: this copy must move on its own
            if (Patterns::isPattern (*mc))
            {
                Patterns::makeUnique (*mc);
                if (patternsMadeSeparate != nullptr) ++*patternsMadeSeparate;
            }
            for (auto* n : mc->getSequence().getNotes())
                if (inRange (*n))
                {
                    n->setNoteNumber (juce::jlimit (0, 127, n->getNoteNumber() + semitones), um);
                    ++moved;
                    any = true;
                }
        }
        if (any && tracksMoved != nullptr) tracksMoved->addIfNotAlreadyThere (t->getName());
    }
    return moved;
}

static double nextChangeAfter (te::Edit& edit, double beat)
{
    for (auto& c : get (edit))
        if (c.beat > beat + 1.0e-3) return c.beat;
    return 1.0e9;
}

static int recordingsFrom (te::Edit& edit, double from, double to)
{
    int n = 0;
    for (auto* t : te::getAudioTracks (edit))
        for (auto* c : t->getClips())
            if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr)
            {
                const auto b = edit.tempoSequence.toBeats (c->getPosition().getStart()).inBeats();
                const auto e = edit.tempoSequence.toBeats (c->getPosition().getEnd()).inBeats();
                if (e > from + eps && b < to - eps) ++n;
            }
    return n;
}

static juce::String report (te::Edit& edit, const juce::String& first, double beat, double to, int moved,
                            const juce::StringArray& tracks, int patterns, bool moveNotes)
{
    juce::String t = first;
    if (moveNotes)
    {
        if (moved > 0)
            t << "\n\nMoved " << moved << " notes on " << tracks.joinIntoString (", ") << " to the new key.";
        if (patterns > 0)
            t << " " << patterns << (patterns == 1 ? " pattern copy" : " pattern copies") << " after the change became separate so they could move.";
    }
    t << "\nThe chords keep their numbers (1, 4, 5...) and now sound in the new key. Drums are not changed.";
    const auto recs = recordingsFrom (edit, beat, to);
    if (recs > 0)
        t << "\n\n" << recs << (recs == 1 ? " recording (voice or instrument) plays" : " recordings (voices or instruments) play")
          << " after the change. Recordings cannot move key: sing or play those parts again in the new key.";
    return t;
}

juce::String add (te::Edit& edit, const Theory::Key& songKey, double beat, int delta, bool moveNotes)
{
    beat = juce::jmax (0.0, beat);
    const int before = shiftAt (edit, beat - 1.0e-3);      // the key just before this point
    const int current = shiftAt (edit, beat);             // includes a change already here
    const int target = before + delta;
    const double to = nextChangeAfter (edit, beat);

    edit.getUndoManager().beginNewTransaction ("Key change");
    auto* um = &edit.getUndoManager();
    auto tree = getTree (edit);
    juce::ValueTree here;
    for (auto& c : get (edit))
        if (std::abs (c.beat - beat) < 1.0e-3) here = c.node;

    if (target == before)                                 // "back to the key before": no change needed here
    {
        if (here.isValid()) tree.removeChild (here, um);
    }
    else if (here.isValid())
        here.setProperty (shiftId, target, um);
    else
    {
        juce::ValueTree v (changeId);
        v.setProperty (beatId, beat, nullptr);
        v.setProperty (shiftId, target, nullptr);
        tree.appendChild (v, um);
    }

    juce::StringArray tracks;
    int patterns = 0;
    const int moved = moveNotes ? transposeNotes (edit, beat, to, target - current, &tracks, &patterns) : 0;

    const auto bpb = juce::jmax (1.0, (double) edit.tempoSequence.getTimeSigAt (te::TimePosition()).numerator.get());
    const auto bar = juce::roundToInt (std::floor (beat / bpb + eps)) + 1;
    juce::String first;
    if (target == before)
        first << "No key change at bar " << bar << ": the song stays in " << keyName (shifted (songKey, before)) << ".";
    else
        first << "Key change at bar " << bar << ": " << deltaName (target - before) << ", from "
              << keyName (shifted (songKey, before)) << " to " << keyName (shifted (songKey, target)) << ".";
    return report (edit, first, beat, to, moved, tracks, patterns, moveNotes);
}

juce::String remove (te::Edit& edit, const Theory::Key& songKey, double beat, bool moveNotes)
{
    juce::ValueTree here;
    for (auto& c : get (edit))
        if (std::abs (c.beat - beat) < 1.0e-3) here = c.node;
    if (! here.isValid())
        return "There is no key change here.";

    const int before = shiftAt (edit, beat - 1.0e-3);
    const auto full = add (edit, songKey, beat, 0, moveNotes);
    return "The key change is removed: from here the song is in " + keyName (shifted (songKey, before)) + " again."
           + full.fromFirstOccurrenceOf ("\n", true, false);
}
}
