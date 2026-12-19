#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Overdub: layer a keyboard or drum part while the loop repeats (1.33).
//
//  With Overdub on, Record does not hold the notes back until you stop (the
//  engine's normal MIDI recording). Each note you play goes straight into the
//  clip under the loop, so on the next time round you hear it and add the next
//  layer: kick, then snare, then hi-hats...
//
//  - Each pass round the loop is one Undo step: a wrong layer comes off alone.
//  - "Line up each layer" can move the notes you play to the nearest 1/8 or
//    1/16 (only where they start; lengths stay as played).
//  - A note still held when the loop goes round ends at the end of the loop.
//  - Notes played in the count-in before the loop are not kept (a note played
//    a hair before the loop starts counts as on the first beat).
//
//  Only keyboard and drum (MIDI) tracks: singing passes stay as separate takes.
//==============================================================================
class Overdub final : private juce::Timer,
                      private juce::MidiKeyboardState::Listener
{
public:
    Overdub() = default;
    ~Overdub() override;

    enum LineUp { asPlayed = 0, eighths = 1, sixteenths = 2 };
    static juce::StringArray lineUpNames()      { return { "As played", "To 1/8 notes", "To 1/16 notes" }; }

    // Starts layering on this track over the edit's loop range. Uses (or makes)
    // the MIDI clip under the loop. "keyboards" are listened to for notes.
    bool start (te::Edit&, te::AudioTrack&, std::vector<juce::MidiKeyboardState*> keyboards, int lineUp);
    void stop();                            // notes still held end now
    bool isActive() const                   { return active; }
    int  getPass() const                    { return pass; }      // 1 for the first time round
    te::MidiClip* getClip() const           { return dynamic_cast<te::MidiClip*> (clip.get()); }

    // Called by the audio callback each block: the moment and the song time heard
    void audioTick();

    // The heart of it, also used by the tests: a note played from onSeconds to
    // offSeconds (song time as heard, possibly past the loop end), written into the loop
    void notePlayed (int note, int velocity, double onSeconds, double offSeconds);
    void nextPass();                        // the loop went round: a new Undo step

private:
    void timerCallback() override;
    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void push (int note, int velocity, bool on);
    double nowHeard() const;                // song time being heard right now (any thread)
    te::MidiClip* clipFor (double beat);    // the clip that should hold a note starting there

    te::Edit* edit = nullptr;
    te::AudioTrack* track = nullptr;
    te::Clip::Ptr clip;
    std::vector<juce::MidiKeyboardState*> listeningTo;
    int lineUp = asPlayed;
    bool active = false;
    int pass = 0;
    double loopStartSec = 0.0, loopEndSec = 0.0, loopStartBeat = 0.0, loopEndBeat = 0.0;
    double lastHeard = -1.0;

    struct Event { int note, velocity; bool on; double seconds; };
    juce::AbstractFifo fifo { 1024 };
    std::array<Event, 1024> events {};
    juce::SpinLock pushLock;

    struct Held { double seconds; int velocity; };
    std::map<int, Held> held;

    // Song time heard at the last audio block, and when that block came
    mutable juce::SpinLock clockLock;
    te::EditPlaybackContext* context = nullptr;
    double anchorHeard = 0.0, anchorMs = 0.0;
    bool haveAnchor = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Overdub)
};
