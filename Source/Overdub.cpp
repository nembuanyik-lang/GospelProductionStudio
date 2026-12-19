#include "Overdub.h"

Overdub::~Overdub()
{
    stop();
}

bool Overdub::start (te::Edit& e, te::AudioTrack& t, std::vector<juce::MidiKeyboardState*> keyboards, int lineUpMode)
{
    stop();
    const auto loop = e.getTransport().getLoopRange();
    if (loop.getLength().inSeconds() < 0.1)
        return false;

    edit = &e;
    track = &t;
    lineUp = juce::jlimit (0, 2, lineUpMode);
    loopStartSec = loop.getStart().inSeconds();
    loopEndSec = loop.getEnd().inSeconds();
    loopStartBeat = e.tempoSequence.toBeats (loop.getStart()).inBeats();
    loopEndBeat = e.tempoSequence.toBeats (loop.getEnd()).inBeats();
    pass = 1;
    lastHeard = -1.0;
    held.clear();
    fifo.reset();
    {
        const juce::SpinLock::ScopedLockType sl (clockLock);
        context = nullptr;
        haveAnchor = false;
    }

    // The clip under the loop: the one there (made long enough), or a new one
    e.getUndoManager().beginNewTransaction ("Overdub");
    clip = clipFor (loopStartBeat);
    if (clip == nullptr)
        return false;

    listeningTo = std::move (keyboards);
    for (auto* k : listeningTo)
        k->addListener (this);
    active = true;
    startTimerHz (60);
    return true;
}

void Overdub::stop()
{
    if (! active)
        return;
    for (auto* k : listeningTo)
        k->removeListener (this);
    listeningTo.clear();
    stopTimer();
    timerCallback();                        // the last notes that came in

    // Notes still held end now
    const auto now = nowHeard();
    for (auto& [note, h] : held)
        notePlayed (note, h.velocity, h.seconds, now);
    held.clear();

    active = false;
    {
        const juce::SpinLock::ScopedLockType sl (clockLock);
        context = nullptr;
        haveAnchor = false;
    }
    clip = nullptr;
    track = nullptr;
    edit = nullptr;
}

void Overdub::audioTick()
{
    const juce::SpinLock::ScopedTryLockType sl (clockLock);
    if (! sl.isLocked() || context == nullptr)
        return;
    anchorHeard = context->getAudibleTimelineTime().inSeconds();
    anchorMs = juce::Time::getMillisecondCounterHiRes();
    haveAnchor = true;
}

double Overdub::nowHeard() const
{
    {
        const juce::SpinLock::ScopedLockType sl (clockLock);
        if (haveAnchor)
        {
            // Between two audio blocks: the time since the last one (never more than two blocks' worth)
            const auto since = juce::jlimit (0.0, 0.05, (juce::Time::getMillisecondCounterHiRes() - anchorMs) / 1000.0);
            return anchorHeard + since;
        }
    }
    return edit != nullptr ? edit->getTransport().getPosition().inSeconds() : 0.0;
}

void Overdub::push (int note, int velocity, bool on)
{
    if (! active)
        return;
    const Event ev { note, velocity, on, nowHeard() };
    const juce::SpinLock::ScopedLockType sl (pushLock);
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) events[(size_t) s1] = ev;
    else if (n2 > 0) events[(size_t) s2] = ev;
    fifo.finishedWrite (n1 + n2);
}

void Overdub::handleNoteOn (juce::MidiKeyboardState*, int, int note, float velocity)
{
    push (note, juce::jlimit (1, 127, juce::roundToInt (velocity * 127.0f)), true);
}

void Overdub::handleNoteOff (juce::MidiKeyboardState*, int, int note, float)
{
    push (note, 0, false);
}

void Overdub::timerCallback()
{
    if (edit == nullptr)
        return;

    // The engine's clock for the time heard (it exists once the song plays)
    {
        auto* ctx = edit->getCurrentPlaybackContext();
        const juce::SpinLock::ScopedLockType sl (clockLock);
        if (ctx != context) { context = ctx; haveAnchor = false; }
    }

    // The loop went round: what follows is a new layer (one Undo step each)
    const auto heard = nowHeard();
    if (lastHeard >= 0.0 && heard < lastHeard - 0.25 && heard < loopStartSec + 0.5 * (loopEndSec - loopStartSec))
        nextPass();
    lastHeard = heard;

    int s1, n1, s2, n2;
    fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
    auto handle = [this] (const Event& ev)
    {
        if (ev.on)
            held[ev.note] = { ev.seconds, ev.velocity };
        else if (auto it = held.find (ev.note); it != held.end())
        {
            notePlayed (ev.note, it->second.velocity, it->second.seconds, ev.seconds);
            held.erase (it);
        }
    };
    for (int i = 0; i < n1; ++i) handle (events[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) handle (events[(size_t) (s2 + i)]);
    fifo.finishedRead (n1 + n2);
}

void Overdub::nextPass()
{
    ++pass;
    if (edit != nullptr)
        edit->getUndoManager().beginNewTransaction ("Overdub layer " + juce::String (pass));
}

te::MidiClip* Overdub::clipFor (double beat)
{
    if (track == nullptr || edit == nullptr)
        return nullptr;
    auto& ts = edit->tempoSequence;
    auto toTime = [&ts] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };

    // A clip that already holds this beat
    te::MidiClip* best = nullptr;
    double bestDistance = 1.0e9;
    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
        {
            const auto r = mc->getEditTimeRange();
            const auto s = ts.toBeats (r.getStart()).inBeats(), en = ts.toBeats (r.getEnd()).inBeats();
            if (beat >= s - 1.0e-6 && beat < en - 1.0e-6)
                return mc;
            // Otherwise the nearest one that overlaps the loop
            if (en > loopStartBeat + 1.0e-6 && s < loopEndBeat - 1.0e-6)
            {
                const auto d = beat < s ? s - beat : beat - en;
                if (d < bestDistance) { bestDistance = d; best = mc; }
            }
        }

    if (best != nullptr)
    {
        // Stretch it over the loop so the note fits (its notes stay where they are)
        const auto r = best->getEditTimeRange();
        const auto newStart = juce::jmin (r.getStart(), toTime (juce::jmin (beat, loopStartBeat)));
        const auto newEnd = juce::jmax (r.getEnd(), toTime (juce::jmax (beat + 0.01, loopEndBeat)));
        if (newStart < r.getStart())
            best->setStart (newStart, true, false);
        if (newEnd > r.getEnd())
            best->setEnd (newEnd, true);
        return best;
    }

    // Nothing under the loop yet: a new clip exactly over it
    auto mc = track->insertMIDIClip ("Overdub", te::TimeRange (toTime (loopStartBeat), toTime (loopEndBeat)), nullptr);
    return mc.get();
}

void Overdub::notePlayed (int note, int velocity, double onSeconds, double offSeconds)
{
    if (edit == nullptr || track == nullptr)
        return;
    const auto loopLen = loopEndSec - loopStartSec;
    if (loopLen <= 0.0)
        return;

    // Played in the count-in, before the loop: not kept (a hair early counts as the first beat)
    if (onSeconds < loopStartSec - 0.06)
        return;
    if (onSeconds < loopStartSec)
        onSeconds = loopStartSec;

    // Where in the loop it started, and how long it was held
    auto folded = std::fmod (onSeconds - loopStartSec, loopLen);
    if (folded < 0.0) folded += loopLen;
    const auto at = loopStartSec + folded;
    auto held = offSeconds - onSeconds;
    if (held < 0.0) held += loopLen;                         // let go after the loop went round
    held = juce::jlimit (0.02, loopLen, held);

    auto& ts = edit->tempoSequence;
    auto beatAt = [&ts] (double sec) { return ts.toBeats (te::TimePosition::fromSeconds (sec)).inBeats(); };
    auto startBeat = beatAt (at);
    auto lengthBeats = beatAt (at + held) - startBeat;

    if (lineUp != asPlayed)
    {
        const auto grid = lineUp == eighths ? 0.5 : 0.25;
        startBeat = loopStartBeat + std::round ((startBeat - loopStartBeat) / grid) * grid;
        if (startBeat >= loopEndBeat - 1.0e-6)
            startBeat = loopStartBeat;                        // lined up onto the next time round: the first beat
    }
    // A note still sounding when the loop goes round ends with the loop
    lengthBeats = juce::jlimit (0.05, juce::jmax (0.05, loopEndBeat - startBeat), lengthBeats);

    auto* mc = clipFor (startBeat);
    if (mc == nullptr)
        return;
    const auto time = ts.toTime (te::BeatPosition::fromBeats (startBeat));
    const auto contentBeat = mc->getContentBeatAtTime (time);
    mc->getSequence().addNote (note, contentBeat, te::BeatDuration::fromBeats (lengthBeats),
                               juce::jlimit (1, 127, velocity), 0, &edit->getUndoManager());
}
