#include "RangeEdit.h"
#include "Arrange.h"
#include "ChordTrack.h"
#include "Markers.h"
#include "TempoMap.h"

namespace RangeEdit
{
namespace
{
    const juce::Identifier keyListId ("GPS_KEYCHANGES"), keyChangeId ("KEYCHANGE"), keyBeatId ("beat");
    constexpr double eps = 1.0e-6;

    double toBeat (te::Edit& e, te::TimePosition t)   { return e.tempoSequence.toBeats (t).inBeats(); }
    te::TimePosition toTime (te::Edit& e, double b)   { return e.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, b))); }

    // The tracks whose clips belong to the song: sections and every audio/instrument track
    std::vector<te::ClipTrack*> songClipTracks (te::Edit& edit)
    {
        std::vector<te::ClipTrack*> out;
        for (auto* ct : te::getTracksOfType<te::ClipTrack> (edit, true))
            if (ct == edit.getArrangerTrack() || dynamic_cast<te::AudioTrack*> (ct) != nullptr)
                out.push_back (ct);
        return out;
    }

    std::vector<te::AutomatableParameter*> allParameters (te::Edit& edit)
    {
        std::vector<te::AutomatableParameter*> out;
        for (auto* item : te::getAllAutomatableEditItems (edit))
            for (auto* p : item->getAutomatableParameters())
                out.push_back (p);
        return out;
    }

    // Chords: inside ones go, ones across an edge are shortened (one across both keeps both ends)
    void clearChords (te::Edit& edit, double from, double to)
    {
        for (auto& e : ChordTrack::getEvents (edit))
        {
            const auto s = e.start, end = e.start + e.length;
            if (end <= from + eps || s >= to - eps) continue;
            if (s >= from - eps && end <= to + eps)  ChordTrack::remove (edit, e.node);
            else if (s < from && end > to)           { ChordTrack::setTiming (edit, e.node, s, from - s); ChordTrack::add (edit, e.chord, to, end - to); }
            else if (s < from)                       ChordTrack::setTiming (edit, e.node, s, from - s);
            else                                     ChordTrack::setTiming (edit, e.node, to, end - to);
        }
    }

    // Puts what was copied at 'at' (the room is already there, or was cleared)
    void place (te::Edit& edit, const Copied& c, double at)
    {
        auto* um = &edit.getUndoManager();
        for (auto& cc : c.clips)
        {
            auto* ct = dynamic_cast<te::ClipTrack*> (te::findTrackForID (edit, cc.track));
            if (ct == nullptr || ! cc.state.isValid()) continue;
            auto n = cc.state.createCopy();
            te::EditItemID::remapIDs (n, nullptr, edit);
            auto* clip = te::insertClipCopy (*ct, te::ClipCopy::fromClipboardState (n, false));
            if (clip == nullptr) continue;
            // Where it was when copied (in bars and beats), then only the part inside the stretch, then moved
            const auto offset = clip->getPosition().getOffset();
            clip->setPosition ({ te::TimeRange (toTime (edit, cc.clipStart), toTime (edit, cc.clipEnd)), offset });
            if (cc.from > cc.clipStart + eps) clip->setStart (toTime (edit, cc.from), true, false);
            if (cc.to < cc.clipEnd - eps)     clip->setEnd (toTime (edit, cc.to), true);
            clip->setStart (toTime (edit, cc.from - c.origin + at), false, true);
        }
        for (auto& ch : c.chords)
            ChordTrack::add (edit, ch.chord, at + ch.start, ch.length);

        auto keys = edit.state.getChildWithName (keyListId);
        if (! keys.isValid() && ! c.keyChanges.empty())
        {
            keys = juce::ValueTree (keyListId);
            edit.state.appendChild (keys, um);
        }
        for (auto& [offset, node] : c.keyChanges)
        {
            auto k = node.createCopy();
            k.setProperty (keyBeatId, at + offset, nullptr);
            keys.appendChild (k, um);
        }
        for (auto& [offset, node] : c.markers)
            Markers::add (edit, at + offset, node.getProperty ("name").toString());
        for (auto& p : c.points)
            if (p.param != nullptr)
                p.param->getCurve().addPoint (toTime (edit, at + p.offset), p.value, 0.0f, um);
    }
}

//==============================================================================
juce::String describe (te::Edit& edit, double from, double to)
{
    const auto a = TempoMap::barIndexAt (edit, from + eps) + 1;
    const auto b = TempoMap::barIndexAt (edit, to - eps) + 1;
    juce::String s = a == b ? "bar " + juce::String (a) : "bars " + juce::String (a) + "-" + juce::String (b);
    if (auto* arr = edit.getArrangerTrack())
        for (auto* c : arr->getClips())
            if (std::abs (toBeat (edit, c->getPosition().getStart()) - from) < 1.0e-3 && std::abs (toBeat (edit, c->getPosition().getEnd()) - to) < 1.0e-3)
                return c->getName() + " (" + s + ")";
    return s;
}

double songEnd (te::Edit& edit)
{
    // With sections, the song ends where its last section ends (a long recording past it does not count)
    if (auto* arr = edit.getArrangerTrack(); arr != nullptr && ! arr->getClips().isEmpty())
    {
        double last = 0.0;
        for (auto* c : arr->getClips()) last = juce::jmax (last, toBeat (edit, c->getPosition().getEnd()));
        return last;
    }
    double end = 0.0;
    for (auto* ct : songClipTracks (edit))
        for (auto* c : ct->getClips())
            end = juce::jmax (end, toBeat (edit, c->getPosition().getEnd()));
    for (auto& e : ChordTrack::getEvents (edit))
        end = juce::jmax (end, e.start + e.length);
    const auto bar = TempoMap::barStartAt (edit, end - eps);
    return bar < end - eps ? TempoMap::barStart (edit, TempoMap::barIndexAt (edit, end - eps) + 1) : end;
}

Copied copy (te::Edit& edit, double from, double to)
{
    Copied c;
    if (to <= from + eps) return c;
    c.length = to - from;
    c.origin = from;
    c.description = describe (edit, from, to);

    for (auto* ct : songClipTracks (edit))
        for (auto* clip : ct->getClips())
        {
            const auto cs = toBeat (edit, clip->getPosition().getStart()), ce = toBeat (edit, clip->getPosition().getEnd());
            if (ce > from + eps && cs < to - eps)
                c.clips.push_back ({ ct->itemID, clip->state.createCopy(), cs, ce, juce::jmax (cs, from), juce::jmin (ce, to) });
        }

    for (auto& e : ChordTrack::getEvents (edit))
    {
        const auto a = juce::jmax (e.start, from), b = juce::jmin (e.start + e.length, to);
        if (b > a + eps) c.chords.push_back ({ e.chord, a - from, b - a });
    }
    auto keys = edit.state.getChildWithName (keyListId);
    for (int i = 0; i < keys.getNumChildren(); ++i)
    {
        const double kb = keys.getChild (i).getProperty (keyBeatId, -1.0);
        if (kb >= from - eps && kb < to - eps) c.keyChanges.push_back ({ kb - from, keys.getChild (i).createCopy() });
    }
    for (auto& m : Markers::get (edit))
        if (m.beat >= from - eps && m.beat < to - eps)
        {
            juce::ValueTree v ("MARKER");
            v.setProperty ("name", m.name, nullptr);
            c.markers.push_back ({ m.beat - from, v });
        }
    for (auto* p : allParameters (edit))
    {
        auto& curve = p->getCurve();
        for (int i = 0; i < curve.getNumPoints(); ++i)
        {
            const auto b = te::toBeats (curve.getPointPosition (i), edit.tempoSequence).inBeats();
            if (b >= from - eps && b < to - eps) c.points.push_back ({ p, b - from, curve.getPointValue (i) });
        }
    }
    return c;
}

void insertAt (te::Edit& edit, const Copied& c, double at)
{
    if (c.isEmpty()) return;
    Arrange::insertBeats (edit, at, c.length);
    place (edit, c, at);
}

void pasteOver (te::Edit& edit, const Copied& c, double at)
{
    if (c.isEmpty()) return;
    clear (edit, at, at + c.length);
    place (edit, c, at);
}

void clear (te::Edit& edit, double from, double to, bool keepSections)
{
    if (to <= from + eps) return;
    auto* um = &edit.getUndoManager();

    clearChords (edit, from, to);

    auto keys = edit.state.getChildWithName (keyListId);
    for (int i = keys.getNumChildren(); --i >= 0;)
    {
        const double kb = keys.getChild (i).getProperty (keyBeatId, -1.0);
        if (kb >= from - eps && kb < to - eps) keys.removeChild (i, um);
    }
    for (auto& m : Markers::get (edit))
        if (m.beat >= from - eps && m.beat < to - eps)
            Markers::remove (edit, m.node);

    // Clips: cut at both edges, then the pieces inside go
    for (auto* ct : songClipTracks (edit))
    {
        if (keepSections && ct == edit.getArrangerTrack()) continue;
        ct->splitAt (toTime (edit, from));
        ct->splitAt (toTime (edit, to));
        const auto clips = ct->getClips();          // a copy: clips are removed while going through them
        for (auto* clip : clips)
        {
            const auto cs = toBeat (edit, clip->getPosition().getStart()), ce = toBeat (edit, clip->getPosition().getEnd());
            if (cs >= from - 1.0e-4 && ce <= to + 1.0e-4)
                clip->removeFromParent();
        }
    }

    for (auto* p : allParameters (edit))
    {
        auto& curve = p->getCurve();
        for (int i = curve.getNumPoints(); --i >= 0;)
        {
            const auto b = te::toBeats (curve.getPointPosition (i), edit.tempoSequence).inBeats();
            if (b >= from - eps && b < to - eps) curve.removePoint (i, um);
        }
    }
}

void remove (te::Edit& edit, double from, double to)
{
    if (to <= from + eps) return;
    const auto len = to - from;
    auto* um = &edit.getUndoManager();
    clear (edit, from, to);

    // What comes after moves earlier by the stretch's length (noted in beats first)
    for (auto& e : ChordTrack::getEvents (edit))
        if (e.start >= to - eps) ChordTrack::setTiming (edit, e.node, e.start - len, e.length);
    auto keys = edit.state.getChildWithName (keyListId);
    for (int i = 0; i < keys.getNumChildren(); ++i)
    {
        auto k = keys.getChild (i);
        const double kb = k.getProperty (keyBeatId, -1.0);
        if (kb >= to - eps) k.setProperty (keyBeatId, kb - len, um);
    }
    Markers::shiftFrom (edit, to - eps, -len);

    struct Moving { te::Clip::Ptr clip; double start, end; te::TimeDuration offset; };
    std::vector<Moving> moving;
    for (auto* ct : songClipTracks (edit))
        for (auto* clip : ct->getClips())
        {
            const auto pos = clip->getPosition();
            const auto cs = toBeat (edit, pos.getStart());
            if (cs >= to - 1.0e-4) moving.push_back ({ clip, cs, toBeat (edit, pos.getEnd()), pos.offset });
        }
    struct Point { te::AutomationCurve* curve; int index; double beat; float value; };
    std::vector<Point> points;
    for (auto* p : allParameters (edit))
    {
        auto& curve = p->getCurve();
        for (int i = 0; i < curve.getNumPoints(); ++i)
        {
            const auto b = te::toBeats (curve.getPointPosition (i), edit.tempoSequence).inBeats();
            if (b >= to - eps) points.push_back ({ &curve, i, b, curve.getPointValue (i) });
        }
    }

    // Tempo and time-signature changes: inside ones go, later ones move earlier (in beats)
    auto& ts = edit.tempoSequence;
    for (int i = ts.getNumTempos(); --i > 0;)
        if (auto* t = ts.getTempo (i))
        {
            const auto b = t->getStartBeat().inBeats();
            if (b >= from - eps && b < to - eps) ts.removeTempo (i, false);
            else if (b >= to - eps) t->state.setProperty (te::IDs::startBeat, b - len, um);
        }
    for (int i = ts.getNumTimeSigs(); --i > 0;)
        if (auto* s = ts.getTimeSig (i))
        {
            const auto b = s->getStartBeat().inBeats();
            if (b >= from - eps && b < to - eps) ts.removeTimeSig (i);
            else if (b >= to - eps) s->state.setProperty (te::IDs::startBeat, b - len, um);
        }
    ts.updateTempoData();

    // Earliest first, so nothing passes over another on the way
    std::sort (moving.begin(), moving.end(), [] (const Moving& a, const Moving& b) { return a.start < b.start; });
    for (auto& m : moving)
        m.clip->setPosition ({ te::TimeRange (toTime (edit, m.start - len), toTime (edit, m.end - len)), m.offset });
    std::sort (points.begin(), points.end(), [] (const Point& a, const Point& b) { return a.curve != b.curve ? a.curve < b.curve : a.index < b.index; });
    for (auto& p : points)
        p.curve->movePoint (p.index, te::EditPosition (toTime (edit, p.beat - len)), p.value, std::nullopt, false, um);
}

//==============================================================================
std::vector<ChordCopy> copyChords (te::Edit& edit, double from, double to)
{
    std::vector<ChordCopy> out;
    for (auto& e : ChordTrack::getEvents (edit))
    {
        const auto a = juce::jmax (e.start, from), b = juce::jmin (e.start + e.length, to);
        if (b > a + eps) out.push_back ({ e.chord, a - from, b - a });
    }
    return out;
}

void pasteChords (te::Edit& edit, const std::vector<ChordCopy>& chords, double at, double until)
{
    if (chords.empty()) return;
    double len = 0.0;
    for (auto& c : chords) len = juce::jmax (len, c.start + c.length);
    const auto end = until > at + eps ? juce::jmin (until, at + len) : at + len;
    clearChords (edit, at, end);
    for (auto& c : chords)
    {
        const auto s = at + c.start;
        if (s >= end - eps) continue;
        ChordTrack::add (edit, c.chord, s, juce::jmin (c.length, end - s));
    }
}
}
