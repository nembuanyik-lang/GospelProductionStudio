#include "Arrange.h"
#include "TempoMap.h"
#include "Markers.h"
#include "ChordTrack.h"

namespace Arrange
{
static const juce::Identifier keyListId ("GPS_KEYCHANGES"), keyChangeId ("KEYCHANGE"), keyBeatId ("beat");

double beatsPerBar (te::Edit& edit, double beat)
{
    // 1.27: the engine's beats are the bottom number of the time signature, so a bar has 'numerator' beats
    // (6 in 6/8). Before, this counted quarter notes (3 in 6/8) and made room for half a bar.
    return TempoMap::beatsPerBarAt (edit, juce::jmax (0.0, beat));
}

void insertBars (te::Edit& edit, double at, int bars)
{
    if (bars > 0)
        insertBeats (edit, at, bars * beatsPerBar (edit, at));
}

void insertBeats (te::Edit& edit, double at, double beats)
{
    if (beats <= 0.0)
        return;
    auto* um = &edit.getUndoManager();
    constexpr double eps = 1.0e-6;

    // Chords (kept in beats): later ones move, one crossing the point is cut in two
    for (auto& e : ChordTrack::getEvents (edit))
    {
        if (e.start >= at - eps)
            ChordTrack::setTiming (edit, e.node, e.start + beats, e.length);
        else if (e.start + e.length > at + eps)
        {
            const auto after = e.start + e.length - at;
            ChordTrack::setTiming (edit, e.node, e.start, at - e.start);
            ChordTrack::add (edit, e.chord, at + beats, after);
        }
    }

    // Key changes (kept in beats)
    auto keys = edit.state.getChildWithName (keyListId);
    for (int i = 0; i < keys.getNumChildren(); ++i)
    {
        auto k = keys.getChild (i);
        if (k.hasType (keyChangeId) && (double) k.getProperty (keyBeatId, 0.0) >= at - eps)
            k.setProperty (keyBeatId, (double) k.getProperty (keyBeatId) + beats, um);
    }

    Markers::shiftFrom (edit, at, beats);

    // Everything on the timeline, moved by beats so tempo changes after the point stay right.
    auto& ts = edit.tempoSequence;
    auto toBeat = [&ts] (te::TimePosition t) { return ts.toBeats (t).inBeats(); };
    const auto atTime = ts.toTime (te::BeatPosition::fromBeats (at));

    // 1. Clips (sections, band, notes, recordings): cut the ones across the point, note where the rest are
    struct Moving { te::Clip::Ptr clip; double start, end; te::TimeDuration offset; };
    std::vector<Moving> moving;
    for (auto* ct : te::getTracksOfType<te::ClipTrack> (edit, true))
    {
        ct->splitAt (atTime);
        for (auto* c : ct->getClips())
        {
            const auto pos = c->getPosition();
            if (toBeat (pos.getStart()) >= at - eps)
                moving.push_back ({ c, toBeat (pos.getStart()), toBeat (pos.getEnd()), pos.offset });
        }
    }

    // 2. Automation points after the point
    struct Point { te::AutomationCurve* curve; int index; double beat; float value; };
    std::vector<Point> points;
    for (auto* item : te::getAllAutomatableEditItems (edit))
        for (auto* param : item->getAutomatableParameters())
        {
            auto& curve = param->getCurve();
            for (int i = 0; i < curve.getNumPoints(); ++i)
            {
                const auto b = te::toBeats (curve.getPointPosition (i), ts).inBeats();
                if (b >= at - eps)
                    points.push_back ({ &curve, i, b, curve.getPointValue (i) });
            }
        }

    // 3. Tempo and time signature changes after the point move first...
    const auto bps = ts.getBeatsPerSecondAt (atTime - te::TimeDuration::fromSeconds (0.00001));
    ts.insertSpaceIntoSequence (atTime, te::TimeDuration::fromSeconds (beats / juce::jmax (0.01, bps)), false);

    // ...then everything is put back at its old beat plus the new bars (latest first, so nothing overlaps on the way)
    std::sort (moving.begin(), moving.end(), [] (const Moving& a, const Moving& b) { return a.start > b.start; });
    for (auto& m : moving)
        m.clip->setPosition ({ te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (m.start + beats)),
                                              ts.toTime (te::BeatPosition::fromBeats (m.end + beats))), m.offset });

    std::sort (points.begin(), points.end(), [] (const Point& a, const Point& b) { return a.curve != b.curve ? a.curve < b.curve : a.index > b.index; });
    for (auto& p : points)
        p.curve->movePoint (p.index, te::EditPosition (ts.toTime (te::BeatPosition::fromBeats (p.beat + beats))), p.value, std::nullopt, false, um);
}

te::Clip* repeatSection (te::Edit& edit, te::Clip& section)
{
    auto* arr = edit.getArrangerTrack();
    if (arr == nullptr || section.getTrack() != arr)
        return nullptr;
    auto& ts = edit.tempoSequence;
    auto toBeat = [&ts] (te::TimePosition t) { return ts.toBeats (t).inBeats(); };
    auto toTime = [&ts] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };
    const double s = toBeat (section.getPosition().getStart()), e = toBeat (section.getPosition().getEnd()), len = e - s;
    if (len <= 0.0)
        return nullptr;
    const auto name = section.getName();
    const auto colour = section.getColour();
    constexpr double eps = 1.0e-6;
    auto* um = &edit.getUndoManager();

    // What the section holds, noted before the room is made
    struct ChordCopy { Theory::Chord chord; double start, length; };
    std::vector<ChordCopy> chords;
    for (auto& c : ChordTrack::getEvents (edit))
    {
        const auto a = juce::jmax (c.start, s), b = juce::jmin (c.start + c.length, e);
        if (b > a + eps) chords.push_back ({ c.chord, a, b - a });
    }
    std::vector<juce::ValueTree> keyCopies;
    auto keys = edit.state.getChildWithName (keyListId);
    for (int i = 0; i < keys.getNumChildren(); ++i)
    {
        const double kb = keys.getChild (i).getProperty (keyBeatId, -1.0);
        if (kb >= s - eps && kb < e - eps) keyCopies.push_back (keys.getChild (i).createCopy());
    }
    struct PointCopy { te::AutomationCurve* curve; double beat; float value; };
    std::vector<PointCopy> points;
    for (auto* item : te::getAllAutomatableEditItems (edit))
        for (auto* param : item->getAutomatableParameters())
        {
            auto& curve = param->getCurve();
            for (int i = 0; i < curve.getNumPoints(); ++i)
            {
                const auto b = te::toBeats (curve.getPointPosition (i), ts).inBeats();
                if (b >= s - eps && b < e - eps) points.push_back ({ &curve, b, curve.getPointValue (i) });
            }
        }

    // Room after the section (a clip across its end is cut there)
    insertBeats (edit, e, len);

    // The clips inside the section, copied into the room
    for (auto* ct : te::getTracksOfType<te::ClipTrack> (edit, true))
    {
        if (ct == arr || dynamic_cast<te::AudioTrack*> (ct) == nullptr)
            continue;
        std::vector<te::Clip*> inside;
        for (auto* c : ct->getClips())
        {
            const auto cs = toBeat (c->getPosition().getStart()), ce = toBeat (c->getPosition().getEnd());
            if (ce > s + eps && cs < e - eps) inside.push_back (c);
        }
        for (auto* c : inside)
        {
            auto copy = te::duplicateClip (*c);
            if (copy == nullptr) continue;
            const auto cs = toBeat (c->getPosition().getStart()), ce = toBeat (c->getPosition().getEnd());
            const auto a = juce::jmax (cs, s), b = juce::jmin (ce, e);
            // Only the part inside the section, the music staying where it was...
            if (a > cs + eps) copy->setStart (toTime (a), true, false);
            if (b < ce - eps) copy->setEnd (toTime (b), true);
            // ...then moved into the room
            copy->setStart (toTime (a + len), false, true);
        }
    }
    for (auto& c : chords)
        ChordTrack::add (edit, c.chord, c.start + len, c.length);
    for (auto& k : keyCopies)
    {
        k.setProperty (keyBeatId, (double) k.getProperty (keyBeatId) + len, nullptr);
        keys.appendChild (k, um);
    }
    for (auto& p : points)
        p.curve->addPoint (toTime (p.beat + len), p.value, 0.0f, um);

    auto clip = arr->insertNewClip (te::TrackItem::Type::arranger, name, te::TimeRange (toTime (e), toTime (e + len)), nullptr);
    if (clip != nullptr)
        clip->setColour (colour);
    return clip;
}

double songStart (te::Edit& edit)
{
    double start = -1.0;
    if (auto* arr = edit.getArrangerTrack())
        for (auto* c : arr->getClips())
        {
            const auto b = edit.tempoSequence.toBeats (c->getPosition().getStart()).inBeats();
            start = start < 0.0 ? b : juce::jmin (start, b);
        }
    return juce::jmax (0.0, start);
}

te::Clip* insertSection (te::Edit& edit, double at, const juce::String& name, int bars, juce::Colour colour)
{
    auto* arr = edit.getArrangerTrack();
    if (arr == nullptr || bars <= 0)
        return nullptr;
    const auto bpb = beatsPerBar (edit, at);
    at = std::floor (at / bpb + 1.0e-6) * bpb;

    // Make room only when something is already there
    bool occupied = false;
    for (auto* c : arr->getClips())
    {
        const auto s = edit.tempoSequence.toBeats (c->getPosition().getStart()).inBeats();
        const auto e = edit.tempoSequence.toBeats (c->getPosition().getEnd()).inBeats();
        occupied = occupied || (e > at + 1.0e-6 && s < at + bars * bpb - 1.0e-6);
    }
    if (occupied)
        insertBars (edit, at, bars);

    auto& ts = edit.tempoSequence;
    auto clip = arr->insertNewClip (te::TrackItem::Type::arranger, name,
                                    te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (at)), ts.toTime (te::BeatPosition::fromBeats (at + bars * bpb))), nullptr);
    if (clip != nullptr)
        clip->setColour (colour);
    return clip;
}

juce::String addIntroBeforeSong (te::Edit& edit, int bars, bool chordsFromChorus, juce::Colour colour)
{
    const auto start = songStart (edit);
    const auto bpb = beatsPerBar (edit, start);
    // Room is made at the song's start (the first section), so nothing is cut
    insertBars (edit, start, bars);
    auto* arr = edit.getArrangerTrack();
    if (arr == nullptr)
        return "This song has no Sections lane.";
    auto& ts = edit.tempoSequence;
    if (auto clip = arr->insertNewClip (te::TrackItem::Type::arranger, "Intro",
                                        te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (start)), ts.toTime (te::BeatPosition::fromBeats (start + bars * bpb))), nullptr))
        clip->setColour (colour);

    juce::String report;
    report << "The song moved " << bars << " bars later; the Intro is in front.";
    if (! chordsFromChorus)
        return report + " Put its chords on the Chord Track, then press Make the band.";

    // The first chorus (after the move)
    te::Clip* chorus = nullptr;
    for (auto* c : arr->getClips())
        if (c->getName().trim().startsWithIgnoreCase ("chorus")
             && (chorus == nullptr || c->getPosition().getStart() < chorus->getPosition().getStart()))
            chorus = c;
    if (chorus == nullptr)
        return report + " There is no Chorus section to take chords from: put the Intro's chords on the Chord Track yourself.";

    const auto cEnd = ts.toBeats (chorus->getPosition().getEnd()).inBeats();
    const auto cStart = ts.toBeats (chorus->getPosition().getStart()).inBeats();
    const auto from = juce::jmax (cStart, cEnd - bars * bpb);
    int copied = 0;
    for (auto& e : ChordTrack::getEvents (edit))
    {
        const auto s = juce::jmax (e.start, from), en = juce::jmin (e.start + e.length, cEnd);
        if (en > s + 1.0e-6)
        {
            ChordTrack::add (edit, e.chord, start + (s - from), en - s);
            ++copied;
        }
    }
    if (copied == 0)
        return report + " The chorus has no chords yet, so the Intro is empty: put its chords on the Chord Track.";
    return report + " Its chords are the end of the chorus. Press Make the band so the band plays the Intro too.";
}
}
