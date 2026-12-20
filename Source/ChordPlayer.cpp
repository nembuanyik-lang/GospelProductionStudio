#include "ChordPlayer.h"
#include "Backing.h"
#include "StudioEngine.h"
#include "Instruments.h"

namespace ChordPlayer
{
    const juce::Identifier patternId ("gpsChordPlayer"), sigId ("gpsChordPlayerSig");

    namespace
    {
        int pcOf (int n) { return ((n % 12) + 12) % 12; }

        // The nearest note with this pitch class to 'near', kept inside lo..hi
        int nearest (int pc, int near, int lo, int hi)
        {
            int best = lo + pcOf (pc - lo), bestD = 1 << 20;
            for (int n = lo; n <= hi; ++n)
                if (pcOf (n) == pc && std::abs (n - near) < bestD) { bestD = std::abs (n - near); best = n; }
            return best;
        }

        int bassPc (const Theory::Chord& c, const Theory::Key& k) { return (k.tonic + (c.bass >= 0 ? c.bass : c.root)) % 12; }
    }

    juce::String nameOf (Pattern p)
    {
        switch (p)
        {
            case Pattern::held:           return "Held chords";
            case Pattern::worshipPicking: return "Worship picking (Here I Am to Worship)";
            case Pattern::softStrum:      return "Soft strum";
            case Pattern::flowingPiano:   return "Flowing piano";
            case Pattern::bassRoots:      return "Bass roots";
            default: break;
        }
        return {};
    }

    juce::String describe (Pattern p)
    {
        switch (p)
        {
            case Pattern::held:           return "Each chord struck once and held until the next";
            case Pattern::worshipPicking: return "A bass note starts each chord, then the strings one by one on the eighths, ringing over each other";
            case Pattern::softStrum:      return "Gentle strums on the beat with soft up-strums between";
            case Pattern::flowingPiano:   return "Left hand on the root, the right hand's chord broken into flowing eighths";
            case Pattern::bassRoots:      return "The bass note of each chord, held until the next";
            default: break;
        }
        return {};
    }

    Role roleFor (const juce::String& id)
    {
        if (const auto* c = Instruments::find (id))
        {
            const juce::String g (c->group);
            if (g == "Bass") return Role::bass;
            if (g == "Guitar") return Role::guitar;
        }
        if (id.startsWith ("bass")) return Role::bass;
        if (id.startsWith ("guitar")) return Role::guitar;
        return Role::keys;
    }

    Pattern suggestedFor (const juce::String& id)
    {
        switch (roleFor (id))
        {
            case Role::bass:   return Pattern::bassRoots;
            case Role::guitar: return Pattern::worshipPicking;
            default:           return Pattern::held;
        }
    }

    std::vector<Note> notesFor (const std::vector<ChordTrack::Event>& events, const std::function<Theory::Key (double)>& keyAt,
                                Pattern pattern, Role role)
    {
        std::vector<Note> out;
        if (events.empty()) return out;
        int keysCentre = 0, prevBass = 0, prevGuitarBass = 0;

        for (size_t i = 0; i < events.size(); ++i)
        {
            const auto& e = events[i];
            const auto key = keyAt ? keyAt (e.start) : Theory::Key();
            const double end = e.start + e.length;
            // The sound connects: ring until the next chord; before a gap (or at the end) fade on for 2 beats
            const bool hasNext = i + 1 < events.size();
            const double nextStart = hasNext ? events[i + 1].start : end;
            const double ringEnd = hasNext ? juce::jmin (nextStart, end + 2.0) : end + 2.0;
            const double ringEndPadded = hasNext && nextStart <= end + 2.0 ? ringEnd - 0.02 : ringEnd;    // a hair before the next strike
            auto add = [&] (int pitch, double at, int vel)
            {
                if (at >= end - 1.0e-6) return;
                out.push_back ({ pitch, at, juce::jmax (0.05, ringEndPadded - at), vel });
            };

            if (pattern == Pattern::bassRoots || role == Role::bass)
            {
                const int n = nearest (bassPc (e.chord, key), prevBass > 0 ? prevBass : 36, 28, 43);
                prevBass = n;
                // a long chord gets its root again at each new bar, so the bass keeps breathing
                for (double at = e.start; at < end - 1.0e-6; at += 4.0)
                    add (n, at, at == e.start ? 92 : 80);
                continue;
            }

            if (role == Role::guitar || pattern == Pattern::worshipPicking || pattern == Pattern::softStrum)
            {
                const auto upper = Backing::pickingStrings (e.chord, key);
                const int bass = nearest (bassPc (e.chord, key), prevGuitarBass > 0 ? prevGuitarBass : 46, 40, 52);
                prevGuitarBass = bass;
                if (pattern == Pattern::worshipPicking || pattern == Pattern::flowingPiano)
                {
                    static const int order[] = { 0, 1, 2, 3, 2, 1, 2 };
                    int k = 0;
                    for (double at = e.start; at < end - 1.0e-6; at += 0.5, ++k)
                    {
                        const int inBar = k % 8;
                        if (inBar == 0) { add (bass, at, k == 0 ? 84 : 76); continue; }
                        const auto u = (size_t) (order[(inBar - 1) % 7] % (int) upper.size());
                        add (upper[u], at, inBar == 4 ? 72 : 66);
                    }
                }
                else if (pattern == Pattern::softStrum)
                {
                    // down on each beat, a soft up between beats 2-3 and 3-4; each strum rings into the next
                    std::vector<int> shape { bass };
                    for (auto u : upper) shape.push_back (u);
                    static const struct { double at; bool down; int vel; } strums[] = {
                        { 0.0, true, 80 }, { 1.0, true, 66 }, { 1.5, false, 58 }, { 2.0, true, 72 }, { 2.5, false, 56 }, { 3.0, true, 66 }, { 3.5, false, 58 } };
                    for (double bar = e.start; bar < end - 1.0e-6; bar += 4.0)
                        for (auto& s : strums)
                        {
                            const double at = bar + s.at;
                            if (at >= end - 1.0e-6) break;
                            const size_t from = s.down ? 0 : 1;                       // up-strums miss the bass string
                            for (size_t k = from; k < shape.size(); ++k)
                            {
                                const size_t idx = s.down ? k : shape.size() - 1 - (k - from);
                                add (shape[idx], at + 0.012 * (double) (k - from), s.vel);
                            }
                        }
                }
                else    // held: one strum, ringing
                {
                    add (bass, e.start, 84);
                    for (size_t k = 0; k < upper.size(); ++k) add (upper[k], e.start + 0.015 * (double) (k + 1), 76);
                }
                continue;
            }

            // Keys (piano, organ, pads, synths)
            const auto v = Theory::voice (e.chord, key, Theory::Voicing::gospel, Theory::LeftHand::root, keysCentre);
            if (v.empty()) continue;
            keysCentre = Theory::rightHandCentre (v);
            if (pattern == Pattern::flowingPiano)
            {
                std::vector<int> rh (v.begin() + 1, v.end());
                static const int order[] = { 0, 1, 2, 1, 3, 2, 1 };
                int k = 0;
                for (double at = e.start; at < end - 1.0e-6; at += 0.5, ++k)
                {
                    const int inBar = k % 8;
                    if (inBar == 0)
                    {
                        add (v.front(), at, 84);
                        if (! rh.empty()) add (rh.front(), at, 70);
                        continue;
                    }
                    if (rh.empty()) continue;
                    add (rh[(size_t) (order[(inBar - 1) % 7] % (int) rh.size())], at, inBar == 4 ? 72 : 64);
                }
            }
            else
            {
                for (size_t k = 0; k < v.size(); ++k) add (v[k], e.start, k == 0 ? 86 : 78);
            }
        }
        std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        return out;
    }

    juce::String signatureOf (const std::vector<ChordTrack::Event>& events, const std::function<Theory::Key (double)>& keyAt)
    {
        juce::String s;
        for (auto& e : events)
        {
            const auto k = keyAt ? keyAt (e.start) : Theory::Key();
            s << e.chord.root << e.chord.quality << "/" << e.chord.bass << "@" << juce::String (e.start, 3) << "+" << juce::String (e.length, 3)
              << "k" << k.tonic << (k.minor ? "m" : "") << ";";
        }
        return juce::String::toHexString (s.hashCode64());
    }

    namespace
    {
        te::MidiClip* clipOn (te::AudioTrack& track)
        {
            for (auto* c : track.getClips())
                if (c->state.hasProperty (patternId))
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c)) return mc;
            return nullptr;
        }

        void fill (te::AudioTrack& track, const std::vector<ChordTrack::Event>& events, const std::function<Theory::Key (double)>& keyAt, Pattern pattern)
        {
            auto& edit = track.edit;
            auto* um = &edit.getUndoManager();
            for (auto* c : track.getClips())
                if (c->state.hasProperty (patternId)) c->removeFromParent();
            if (events.empty()) return;

            const auto notes = notesFor (events, keyAt, pattern, roleFor (StudioEngine::getInstrumentId (track)));
            double last = events.back().start + events.back().length;
            for (auto& n : notes) last = juce::jmax (last, n.start + n.length);
            const double first = std::floor (events.front().start / 4.0 + 1.0e-6) * 4.0;
            auto& ts = edit.tempoSequence;
            auto clip = track.insertMIDIClip ("Chords: " + nameOf (pattern),
                                              te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, first))),
                                                             ts.toTime (te::BeatPosition::fromBeats (last + 0.05))), nullptr);
            if (clip == nullptr) return;
            clip->state.setProperty (patternId, (int) pattern, um);
            clip->state.setProperty (sigId, signatureOf (events, keyAt), um);
            auto& seq = clip->getSequence();
            for (auto& n : notes)
                seq.addNote (n.pitch, te::BeatPosition::fromBeats (juce::jmax (0.0, n.start - first)),
                             te::BeatDuration::fromBeats (n.length), n.velocity, 0, um);
        }
    }

    juce::String playOnTrack (te::AudioTrack& track, const std::function<Theory::Key (double)>& keyAt, Pattern pattern)
    {
        const auto events = ChordTrack::getEvents (track.edit);
        if (events.empty())
            return "The Chord Track is empty. Put your chords on it first.";
        fill (track, events, keyAt, pattern);
        const auto count = (int) events.size();
        return track.getName() + " now plays your " + juce::String (count) + (count == 1 ? " chord: " : " chords: ") + nameOf (pattern)
               + ", with its own sound. Change a chord and it follows. Your own clips on this track are not touched.";
    }

    bool stopOnTrack (te::AudioTrack& track)
    {
        bool removed = false;
        for (auto* c : track.getClips())
            if (c->state.hasProperty (patternId)) { c->removeFromParent(); removed = true; }
        return removed;
    }

    int patternOn (te::AudioTrack& track)
    {
        if (auto* c = clipOn (track)) return (int) c->state.getProperty (patternId);
        return -1;
    }

    int followChordTrack (te::Edit& edit, const std::function<Theory::Key (double)>& keyAt)
    {
        std::vector<ChordTrack::Event> events;
        juce::String sig;
        bool have = false;
        int remade = 0;
        for (auto* t : te::getAudioTracks (edit))
            if (auto* c = clipOn (*t))
            {
                if (! have) { events = ChordTrack::getEvents (edit); sig = signatureOf (events, keyAt); have = true; }
                if (c->state.getProperty (sigId).toString() == sig) continue;
                const auto pattern = (Pattern) juce::jlimit (0, (int) Pattern::numPatterns - 1, (int) c->state.getProperty (patternId));
                fill (*t, events, keyAt, pattern);
                ++remade;
            }
        return remade;
    }
}
