#include "TempoMap.h"

namespace TempoMap
{
namespace
{
    const juce::Identifier rampId ("gpsRampStart"), gradualId ("gpsGradual");
    constexpr double eps = 1.0e-6;

    bool isRampStart (te::TempoSetting& t)      { return (bool) t.state.getProperty (rampId, false); }       // a hidden helper point
    bool isGradual (te::TempoSetting& t)        { return (bool) t.state.getProperty (gradualId, false); }    // reached gradually from the point before

    te::TimePosition toTime (te::Edit& e, double beat)  { return e.tempoSequence.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, beat))); }

    // Each point holds its tempo until the next one, unless the next one is reached gradually
    void fixCurves (te::Edit& edit)
    {
        auto& ts = edit.tempoSequence;
        auto* um = &edit.getUndoManager();
        for (int i = 0; i < ts.getNumTempos(); ++i)
            if (auto* t = ts.getTempo (i))
            {
                auto* next = ts.getTempo (i + 1);
                const auto wanted = next != nullptr && isGradual (*next) ? 0.0f : 1.0f;
                if (std::abs (t->getCurve() - wanted) > 1.0e-4f)
                    t->state.setProperty (te::IDs::curve, wanted, um);
            }
    }

    int tempoIndexAt (te::Edit& edit, double beat)
    {
        auto& ts = edit.tempoSequence;
        for (int i = 0; i < ts.getNumTempos(); ++i)
            if (auto* t = ts.getTempo (i); t != nullptr && std::abs (t->getStartBeat().inBeats() - beat) < 1.0e-3)
                return i;
        return -1;
    }

    // Removes the point at 'index' and its hidden ramp start, if any
    void removeTempoPoint (te::Edit& edit, int index)
    {
        auto& ts = edit.tempoSequence;
        if (index <= 0) return;
        const bool helperBefore = index > 1 && ts.getTempo (index - 1) != nullptr && isRampStart (*ts.getTempo (index - 1));
        ts.removeTempo (index, false);
        if (helperBefore)
            ts.removeTempo (index - 1, false);
    }
}

juce::String bpmText (double bpm)
{
    return std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1);
}

bool isCompound (int num, int den)                 { return den == 8 && num >= 6 && num % 3 == 0; }
double toDisplayBpm (te::Edit& e, double beat, double bpm)   { const auto [n, d] = sigAt (e, beat); return isCompound (n, d) ? bpm / 1.5 : bpm; }
double fromDisplayBpm (te::Edit& e, double beat, double bpm) { const auto [n, d] = sigAt (e, beat); return isCompound (n, d) ? bpm * 1.5 : bpm; }

std::vector<Tempo> tempos (te::Edit& edit)
{
    std::vector<Tempo> out;
    auto& ts = edit.tempoSequence;
    for (int i = 0; i < ts.getNumTempos(); ++i)
    {
        auto* t = ts.getTempo (i);
        if (t == nullptr || (i > 0 && isRampStart (*t))) continue;
        Tempo x;
        x.index = i;
        x.beat = t->getStartBeat().inBeats();
        x.bpm = t->getBpm();
        if (i > 0 && isGradual (*t))
            if (auto* p = ts.getTempo (i - 1))
            {
                x.gradual = true;
                x.rampFrom = p->getStartBeat().inBeats();
            }
        out.push_back (x);
    }
    return out;
}

std::vector<Sig> sigs (te::Edit& edit)
{
    std::vector<Sig> out;
    auto& ts = edit.tempoSequence;
    for (int i = 0; i < ts.getNumTimeSigs(); ++i)
        if (auto* s = ts.getTimeSig (i))
            out.push_back ({ i, s->getStartBeat().inBeats(), juce::jmax (1, s->numerator.get()), juce::jmax (1, s->denominator.get()) });
    if (out.empty())
        out.push_back ({});
    return out;
}

bool hasChanges (te::Edit& edit)
{
    return tempos (edit).size() > 1 || sigs (edit).size() > 1;
}

//==============================================================================
//  Bars: each time signature starts a new bar; bars of 'num' beats until the next one
std::vector<Bar> bars (te::Edit& edit, double fromBeat, double toBeat)
{
    std::vector<Bar> out;
    const auto list = sigs (edit);
    int barIndex = 0;
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto start = i == 0 ? 0.0 : list[i].beat;
        const auto end = i + 1 < list.size() ? list[i + 1].beat : std::numeric_limits<double>::max();
        const auto len = (double) list[i].num;
        if (end <= fromBeat - len && end < std::numeric_limits<double>::max())
        {
            barIndex += (int) std::ceil ((end - start) / len - eps);
            continue;
        }
        // Skip whole bars before 'fromBeat'
        auto skip = juce::jmax (0, (int) std::floor ((fromBeat - start) / len + eps));
        if (end < std::numeric_limits<double>::max())
            skip = juce::jmin (skip, juce::jmax (0, (int) std::ceil ((end - start) / len - eps) - 1));
        auto b = start + skip * len;
        barIndex += skip;
        for (; b < end - eps; b += len, ++barIndex)
        {
            if (b > toBeat + eps)
                return out;
            out.push_back ({ barIndex, b, juce::jmin (len, end - b), list[i].num, list[i].den });
        }
    }
    return out;
}

int barIndexAt (te::Edit& edit, double beat)
{
    const auto b = bars (edit, beat, beat);
    for (auto it = b.rbegin(); it != b.rend(); ++it)
        if (it->start <= beat + eps) return it->index;
    return 0;
}

double barStartAt (te::Edit& edit, double beat)
{
    const auto b = bars (edit, juce::jmax (0.0, beat), juce::jmax (0.0, beat));
    for (auto it = b.rbegin(); it != b.rend(); ++it)
        if (it->start <= beat + eps) return it->start;
    return 0.0;
}

double beatsPerBarAt (te::Edit& edit, double beat)
{
    return (double) sigAt (edit, beat).first;
}

std::pair<int, int> sigAt (te::Edit& edit, double beat)
{
    std::pair<int, int> r { 4, 4 };
    for (auto& s : sigs (edit))
        if (s.beat <= beat + eps || s.index == 0) r = { s.num, s.den };
    return r;
}

double barStart (te::Edit& edit, int barIndex)
{
    if (barIndex <= 0) return 0.0;
    const auto list = sigs (edit);
    int index = 0;
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto start = i == 0 ? 0.0 : list[i].beat;
        const auto len = (double) list[i].num;
        if (i + 1 < list.size())
        {
            const auto n = (int) std::ceil ((list[i + 1].beat - start) / len - eps);
            if (barIndex < index + n) return start + (barIndex - index) * len;
            index += n;
        }
        else
            return start + (barIndex - index) * len;
    }
    return 0.0;
}

double nearestBarStart (te::Edit& edit, double beat)
{
    const auto a = barStartAt (edit, beat);
    const auto b = barStart (edit, barIndexAt (edit, beat) + 1);
    return beat - a <= b - beat ? a : b;
}

double bpmAt (te::Edit& edit, double beat)
{
    return edit.tempoSequence.getBpmAt (toTime (edit, beat));
}

//==============================================================================
void remapped (te::Edit& edit, const std::function<void()>& change)
{
    te::EditTimecodeRemapperSnapshot snap;
    snap.savePreChangeState (edit);
    change();
    edit.tempoSequence.updateTempoData();
    snap.remapEdit (edit);
}

void setTempoChange (te::Edit& edit, double beat, double bpm, int gradualBars)
{
    auto& ts = edit.tempoSequence;
    bpm = juce::jlimit (20.0, 300.0, bpm);
    // A change already there stays where it is (a time-signature change earlier can leave it inside a bar);
    // a new one starts on a bar
    if (tempoIndexAt (edit, beat) < 0)
        beat = barStartAt (edit, juce::jmax (0.0, beat));

    remapped (edit, [&]
    {
        fixCurves (edit);
        if (beat < eps)
        {
            if (auto* t = ts.getTempo (0))
                t->state.setProperty (te::IDs::bpm, bpm, &edit.getUndoManager());
            return;
        }

        if (auto i = tempoIndexAt (edit, beat); i > 0)
            removeTempoPoint (edit, i);

        bool gradual = false;
        if (gradualBars > 0)
        {
            // The change starts a few bars earlier, but never before the change before it
            double from = barStart (edit, juce::jmax (0, barIndexAt (edit, beat) - gradualBars));
            for (auto& t : tempos (edit))
                if (t.beat < beat - eps) from = juce::jmax (from, t.beat);
            if (from < beat - eps)
            {
                gradual = true;
                if (tempoIndexAt (edit, from) < 0)        // no point there yet: a hidden one holding the tempo of that moment
                    if (auto t = ts.insertTempo (te::BeatPosition::fromBeats (from), bpmAt (edit, from), 1.0f))
                        t->state.setProperty (rampId, true, &edit.getUndoManager());
            }
        }

        if (auto t = ts.insertTempo (te::BeatPosition::fromBeats (beat), bpm, 1.0f); t != nullptr && gradual)
            t->state.setProperty (gradualId, true, &edit.getUndoManager());
        fixCurves (edit);
    });
}

void removeTempoChange (te::Edit& edit, double beat)
{
    auto i = tempoIndexAt (edit, beat);
    if (i < 0) i = tempoIndexAt (edit, barStartAt (edit, beat));
    if (i <= 0) return;
    remapped (edit, [&]
    {
        removeTempoPoint (edit, i);
        fixCurves (edit);
    });
}

void setTimeSigChange (te::Edit& edit, double beat, int num, int den)
{
    auto& ts = edit.tempoSequence;
    num = juce::jlimit (1, 16, num);
    den = (den == 2 || den == 4 || den == 8 || den == 16) ? den : 4;
    beat = barStartAt (edit, juce::jmax (0.0, beat));
    auto* um = &edit.getUndoManager();

    remapped (edit, [&]
    {
        te::TimeSigSetting* sig = nullptr;
        if (beat < eps)
            sig = ts.getTimeSig (0);
        else
        {
            for (int i = 1; i < ts.getNumTimeSigs(); ++i)
                if (auto* s = ts.getTimeSig (i); s != nullptr && std::abs (s->getStartBeat().inBeats() - beat) < 1.0e-3)
                    sig = s;
            if (sig == nullptr)
                if (auto added = ts.insertTimeSig (toTime (edit, beat)))
                    sig = added.get();
        }
        if (sig == nullptr) return;
        sig->state.setProperty (te::IDs::startBeat, beat, um);
        sig->state.setProperty (te::IDs::numerator, num, um);
        sig->state.setProperty (te::IDs::denominator, den, um);

        // A change that now says the same as the one before it is not a change
        for (int i = ts.getNumTimeSigs(); --i > 0;)
            if (auto* s = ts.getTimeSig (i))
                if (auto* p = ts.getTimeSig (i - 1); p != nullptr && p->numerator.get() == s->numerator.get() && p->denominator.get() == s->denominator.get())
                    ts.removeTimeSig (i);
    });
}

void removeTimeSigChange (te::Edit& edit, double beat)
{
    auto& ts = edit.tempoSequence;
    beat = barStartAt (edit, beat);
    for (int i = 1; i < ts.getNumTimeSigs(); ++i)
        if (auto* s = ts.getTimeSig (i); s != nullptr && std::abs (s->getStartBeat().inBeats() - beat) < 1.0e-3)
        {
            remapped (edit, [&] { ts.removeTimeSig (i); });
            return;
        }
}

void removeAllChanges (te::Edit& edit)
{
    auto& ts = edit.tempoSequence;
    remapped (edit, [&]
    {
        for (int i = ts.getNumTempos(); --i > 0;)  ts.removeTempo (i, false);
        for (int i = ts.getNumTimeSigs(); --i > 0;) ts.removeTimeSig (i);
        fixCurves (edit);
    });
}
}
