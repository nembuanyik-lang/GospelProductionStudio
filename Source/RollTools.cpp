#include "RollTools.h"
#include <juce_core/juce_core.h>
#include <algorithm>

namespace RollTools
{
    namespace
    {
        const int majorSteps[] = { 0, 2, 4, 5, 7, 9, 11 };
        const int minorSteps[] = { 0, 2, 3, 5, 7, 8, 10 };
        int pcOf (int n) { return ((n % 12) + 12) % 12; }
    }

    int nearestInKey (int pitch, const Theory::Key& key)
    {
        for (int d = 0; d <= 6; ++d)
        {
            if (Theory::isInKey (pcOf (pitch - d), key)) return pitch - d;
            if (Theory::isInKey (pcOf (pitch + d), key)) return pitch + d;
        }
        return pitch;
    }

    std::vector<int> stamp (int clicked, Stamp kind, bool stayInKey, const Theory::Key& key, const Theory::Chord* chordHere)
    {
        const bool ofKey = kind == Stamp::triad || kind == Stamp::seventh;
        const int root = stayInKey || ofKey ? nearestInKey (clicked, key) : clicked;
        std::vector<int> out { root };

        if (ofKey)
        {
            // Stack thirds of the key on the clicked note: a chord of the key
            const auto* steps = key.minor ? minorSteps : majorSteps;
            const int pc = pcOf (root - key.tonic);
            int degree = 0;
            for (int i = 0; i < 7; ++i) if (steps[i] == pc) degree = i;
            for (int i = 1; i < (kind == Stamp::seventh ? 4 : 3); ++i)
            {
                const int d = degree + 2 * i;
                out.push_back (root + steps[d % 7] + 12 * (d / 7) - steps[degree]);
            }
        }
        else if (kind == Stamp::chordTrack && chordHere != nullptr)
        {
            // The Chord Track's chord, its root at (or near) the click and the other notes above it
            const auto pcs = Theory::chordPitchClasses (*chordHere, key);
            const int rootPc = (key.tonic + chordHere->root) % 12;
            int base = clicked - pcOf (clicked - rootPc);
            if (clicked - base > 6) base += 12;
            out = { base };
            for (auto pc : pcs)
                if (pc != rootPc) out.push_back (base + pcOf (pc - rootPc));
            if (chordHere->bass >= 0)
                out.push_back (base - 12 + pcOf (key.tonic + chordHere->bass - rootPc));
        }
        for (auto& n : out) n = juce::jlimit (0, 127, n);
        std::sort (out.begin(), out.end());
        out.erase (std::unique (out.begin(), out.end()), out.end());
        return out;
    }

    std::vector<std::vector<size_t>> chords (const std::vector<Note>& notes)
    {
        std::vector<size_t> idx (notes.size());
        for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
        std::sort (idx.begin(), idx.end(), [&] (size_t a, size_t b)
        {
            return notes[a].start < notes[b].start - 1.0e-9 || (std::abs (notes[a].start - notes[b].start) < 1.0e-9 && notes[a].pitch < notes[b].pitch);
        });
        std::vector<std::vector<size_t>> groups;
        for (auto i : idx)
        {
            if (! groups.empty() && notes[i].start - notes[groups.back().front()].start < 0.06) groups.back().push_back (i);
            else groups.push_back ({ i });
        }
        for (auto& g : groups)
            std::sort (g.begin(), g.end(), [&] (size_t a, size_t b) { return notes[a].pitch < notes[b].pitch; });
        return groups;
    }

    int strum (std::vector<Note>& notes, bool down, std::function<double (double)> stepBeats)
    {
        int done = 0;
        for (auto g : chords (notes))
        {
            if (g.size() < 2) continue;
            if (! down) std::reverse (g.begin(), g.end());          // an up-strum starts on the top string
            const double start = notes[g.front()].start;
            const double step = stepBeats ? stepBeats (start) : 0.02;
            for (size_t i = 0; i < g.size(); ++i)
            {
                auto& n = notes[g[i]];
                const double end = n.start + n.length;
                n.start = start + step * (double) i;
                n.length = juce::jmax (0.05, end - n.start);
            }
            ++done;
        }
        return done;
    }

    int arpeggiate (std::vector<Note>& notes, int pattern, double step)
    {
        if (step <= 0.0) return 0;
        std::vector<Note> out;
        std::vector<bool> used (notes.size(), false);
        int done = 0;
        for (auto& g : chords (notes))
        {
            if (g.size() < 2) continue;
            std::vector<int> pitches;
            const double start = notes[g.front()].start;
            double end = start;
            int vel = 0;
            for (auto i : g)
            {
                used[i] = true;
                pitches.push_back (notes[i].pitch);
                end = juce::jmax (end, notes[i].start + notes[i].length);
                vel = juce::jmax (vel, notes[i].velocity);
            }
            auto order = pitches;                           // low to high
            if (pattern == 1) std::reverse (order.begin(), order.end());
            if (pattern == 2) for (int i = (int) pitches.size() - 2; i >= 1; --i) order.push_back (pitches[(size_t) i]);
            int k = 0;
            for (double t = start; t < end - 0.01; t += step, ++k)
            {
                const bool onBeat = std::abs (t - std::round (t)) < 0.01;
                out.push_back ({ order[(size_t) k % order.size()], t, juce::jmin (step * 0.9, end - t), juce::jlimit (1, 127, vel - (onBeat ? 0 : 12)) });
            }
            ++done;
        }
        for (size_t i = 0; i < notes.size(); ++i) if (! used[i]) out.push_back (notes[i]);
        std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        notes = std::move (out);
        return done;
    }
}
