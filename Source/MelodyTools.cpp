#include "MelodyTools.h"
#include "StudioEngine.h"
#include "Instruments.h"
#include "SfzFiles.h"
#include "KeyChanges.h"
#include "StudioLookAndFeel.h"
#include <set>

namespace MelodyTools
{
namespace
{
    bool inScale (int pitch, const Theory::Key& key)
    {
        const int r = ((pitch - key.tonic) % 12 + 12) % 12;
        if (key.minor) return r == 0 || r == 2 || r == 3 || r == 5 || r == 7 || r == 8 || r == 10 || r == 11;
        return r == 0 || r == 2 || r == 4 || r == 5 || r == 7 || r == 9 || r == 11;
    }

    juce::AudioFormatManager& formats()
    {
        static juce::AudioFormatManager m;
        if (m.getNumKnownFormats() == 0) m.registerBasicFormats();
        return m;
    }

    bool suitsMelody (const juce::String& name)
    {
        const auto n = name.toLowerCase();
        if (n.contains ("short") || n.contains ("stab") || n.contains ("pizz") || n.contains ("section (") || n.contains ("church")) return false;
        for (auto* w : { "sax", "flute", "violin", "cello", "clarinet", "oboe", "trumpet", "horn", "trombone", "choir", "string" })
            if (n.contains (w)) return true;
        return false;
    }
}

Range rangeFor (const juce::String& instrumentName)
{
    const auto n = instrumentName.toLowerCase();
    if (n.contains ("flute"))    return { 60, 96 };
    if (n.contains ("alto sax")) return { 49, 81 };
    if (n.contains ("tenor"))    return { 44, 75 };
    if (n.contains ("soprano"))  return { 56, 88 };
    if (n.contains ("baritone")) return { 36, 69 };
    if (n.contains ("sax"))      return { 44, 80 };
    if (n.contains ("violin"))   return { 55, 100 };
    if (n.contains ("cello"))    return { 36, 76 };
    if (n.contains ("clarinet")) return { 50, 91 };
    if (n.contains ("oboe"))     return { 58, 91 };
    if (n.contains ("trumpet"))  return { 54, 82 };
    if (n.contains ("trombone")) return { 40, 72 };
    if (n.contains ("horn"))     return { 41, 77 };
    if (n.contains ("choir"))    return { 48, 79 };
    return { 52, 84 };
}

std::vector<std::pair<juce::String, juce::String>> melodyInstruments()
{
    std::vector<std::pair<juce::String, juce::String>> out;
    for (auto& c : SfzFiles::installedChoices())
        if (suitsMelody (c.name))
            out.push_back ({ "sfz:" + c.file.getFullPathName(), c.name });
    // The orchestra packs (1.39), once downloaded
    for (auto* id : { "flute", "oboe", "clarinet", "violins", "cellos", "frenchHorn" })
        if (auto* c = Instruments::find (id); c != nullptr && SoundPacks::isInstalled (c->pack))
            out.push_back ({ id, c->name });
    for (auto* id : { "synthLead", "dx7Piano", "rhodes", "grand", "pad", "organ", "guitar", "guitarNylon" })
        if (auto* c = Instruments::find (id))
            out.push_back ({ id, c->name });
    return out;
}

juce::String bestLeadSound()
{
    const auto list = melodyInstruments();
    for (auto* wanted : { "Tenor Sax", "Flute (VSCO 2)", "Flute (solo)", "Alto Sax", "Violins (VSCO 2)", "Violins", "Soprano Sax" })
        for (auto& [id, name] : list)
            if (name == wanted) return id;
    return "rhodes";
}

juce::String nameOf (const juce::String& id)
{
    if (id.startsWith ("sfz:"))
    {
        const juce::File f (id.fromFirstOccurrenceOf ("sfz:", false, false));
        for (auto& c : SfzFiles::installedChoices())
            if (c.file == f) return c.name;
        return f.getFileNameWithoutExtension();
    }
    if (auto* c = Instruments::find (id)) return c->name;
    return id;
}

//==============================================================================
std::vector<float> energyOf (const juce::File& file, double& frameSec)
{
    frameSec = 0.01;
    std::vector<float> out;
    std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (file));
    if (r == nullptr || r->sampleRate <= 0.0 || r->lengthInSamples <= 0 || r->lengthInSamples > (juce::int64) r->sampleRate * 60 * 30)
        return out;
    const int hop = juce::jmax (1, (int) (r->sampleRate * frameSec));
    const int ch = (int) juce::jlimit (1u, 2u, r->numChannels);
    juce::AudioBuffer<float> b (ch, hop * 256);
    for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += b.getNumSamples())
    {
        const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), r->lengthInSamples - pos);
        r->read (&b, 0, n, pos, true, ch > 1);
        for (int f = 0; f + hop <= n; f += hop)
        {
            double s = 0.0;
            for (int c = 0; c < ch; ++c)
                for (int i = 0; i < hop; ++i) { const auto x = b.getSample (c, f + i); s += x * x; }
            out.push_back (juce::Decibels::gainToDecibels ((float) std::sqrt (s / (hop * ch)), -100.0f));
        }
    }
    return out;
}

std::vector<Backing::Note> notesFromSinging (const Harmony::Melody& m, const std::vector<float>& energyDb, double frameSec,
                                             const std::function<double (double)>& toBeat,
                                             const std::function<Theory::Key (double)>& keyAt,
                                             const SingOptions& opt, Range range)
{
    struct Sung { double s, e; float pitch; float db; };
    std::vector<Sung> sung;
    const int frames = (int) energyDb.size();
    auto frameOf = [&] (double sec) { return juce::jlimit (0, juce::jmax (0, frames - 1), (int) std::round (sec / frameSec)); };
    auto smooth = [&] (int i)
    {
        float s = 0.0f; int c = 0;
        for (int j = i - 1; j <= i + 1; ++j) if (j >= 0 && j < frames) { s += energyDb[(size_t) j]; ++c; }
        return c > 0 ? s / (float) c : -100.0f;
    };

    for (auto& n : m.notes)
    {
        // Repeated syllables on one pitch: the loudness dips (6 dB or more) between them
        std::vector<double> cuts { n.start };
        if (frames > 0)
        {
            const int a = frameOf (n.start), b = frameOf (n.end);
            const int minGap = juce::jmax (3, (int) std::round (0.09 / frameSec)), look = juce::jmax (4, (int) std::round (0.15 / frameSec));
            int last = a;
            for (int i = a + minGap; i <= b - minGap; ++i)
            {
                const auto here = smooth (i);
                if (here > smooth (i - 1) || here > smooth (i + 1)) continue;
                float before = -100.0f, after = -100.0f;
                for (int j = juce::jmax (a, i - look); j < i; ++j) before = juce::jmax (before, smooth (j));
                for (int j = i + 1; j <= juce::jmin (b, i + look); ++j) after = juce::jmax (after, smooth (j));
                if (before - here >= 6.0f && after - here >= 6.0f && i - last >= minGap)
                {
                    cuts.push_back (i * frameSec);
                    last = i;
                }
            }
        }
        cuts.push_back (n.end);
        for (size_t k = 0; k + 1 < cuts.size(); ++k)
        {
            const auto s = cuts[k], e = cuts[k + 1];
            if (e - s < 0.07) continue;
            float db = -30.0f;
            if (frames > 0)
            {
                double sum = 0.0; int c = 0;
                for (int i = frameOf (s); i <= frameOf (e); ++i) { sum += energyDb[(size_t) i]; ++c; }
                db = c > 0 ? (float) (sum / c) : -30.0f;
            }
            sung.push_back ({ s, e, n.sung, db });
        }
    }
    if (sung.empty()) return {};

    // The octave: where the instrument sings best, or as asked
    std::vector<float> pitches;
    for (auto& s : sung) pitches.push_back (s.pitch);
    std::nth_element (pitches.begin(), pitches.begin() + (long) pitches.size() / 2, pitches.end());
    const auto median = pitches[pitches.size() / 2];
    int shift = 0;
    if (opt.octave == 0)
    {
        const float centre = (range.low + range.high) * 0.5f;
        float best = 1.0e9f;
        for (int k = -3; k <= 3; ++k)
            if (const auto d = std::abs (median + 12.0f * k - centre); d < best) { best = d; shift = 12 * k; }
    }
    else if (opt.octave == 2) shift = 12;
    else if (opt.octave == 3) shift = -12;

    float loudest = -100.0f;
    for (auto& s : sung) loudest = juce::jmax (loudest, s.db);

    std::vector<Backing::Note> out;
    for (auto& s : sung)
    {
        Backing::Note note;
        note.start = toBeat (s.s);
        const auto end = toBeat (s.e);
        note.length = end - note.start;
        int p = juce::roundToInt (s.pitch);
        if (opt.keepToKey)
        {
            const auto key = keyAt (note.start);
            if (! inScale (p, key))
            {
                // Between two keys of the scale: the one the voice was leaning to
                const int towards = s.pitch >= (float) p ? 1 : -1;
                if (inScale (p + towards, key)) p += towards;
                else if (inScale (p - towards, key)) p -= towards;
            }
        }
        note.pitch = juce::jlimit (0, 127, p + shift);
        note.velocity = juce::jlimit (50, 115, juce::roundToInt (juce::jmap (juce::jlimit (-24.0f, 0.0f, s.db - loudest), -24.0f, 0.0f, 58.0f, 112.0f)));
        out.push_back (note);
    }

    // Line up with the beat
    const double grid = opt.lineUp == 1 ? 0.25 : opt.lineUp == 2 ? 0.5 : opt.lineUp == 3 ? 1.0 : 0.0;
    if (grid > 0.0)
        for (auto& n : out)
        {
            const auto end = n.start + n.length;
            n.start = std::round (n.start / grid) * grid;
            n.length = juce::jmax (grid, std::round (end / grid) * grid - n.start);
        }
    std::sort (out.begin(), out.end(), [] (const Backing::Note& a, const Backing::Note& b) { return a.start < b.start; });

    // One note at a time: a note ends where the next begins; two on the same start keep the longer
    std::vector<Backing::Note> clean;
    for (auto& n : out)
    {
        if (! clean.empty() && std::abs (clean.back().start - n.start) < 1.0e-6)
        {
            if (n.length > clean.back().length) clean.back() = n;
            continue;
        }
        if (! clean.empty() && clean.back().start + clean.back().length > n.start)
            clean.back().length = n.start - clean.back().start;
        clean.push_back (n);
    }
    clean.erase (std::remove_if (clean.begin(), clean.end(), [] (const Backing::Note& n) { return n.length < 0.05; }), clean.end());
    return clean;
}

//==============================================================================
juce::String singToNotes (te::WaveAudioClip& wc, const std::function<Theory::Key (double)>& keyAt,
                          const SingOptions& opt, const juce::String& instrumentId, TrackMaker makeTrack)
{
    const auto file = wc.getOriginalFile();
    if (! file.existsAsFile())
        return "The recording's file cannot be found.";
    if (wc.getPosition().getLength().inSeconds() > 900.0)
        return "This recording is longer than 15 minutes. Split it first.";
    const auto melody = Harmony::findMelody (file);
    if (melody.notes.empty())
        return "No clear singing was found in this recording. Sing or hum one note at a time, close to the microphone.";

    double frameSec = 0.01;
    const auto energy = energyOf (file, frameSec);
    auto& edit = wc.edit;
    auto& ts = edit.tempoSequence;
    const auto clipStart = wc.getPosition().getStart().inSeconds();
    const auto clipEnd = wc.getPosition().getEnd().inSeconds();
    const auto offset = wc.getPosition().getOffset().inSeconds();
    const auto speed = juce::jmax (0.01, wc.getSpeedRatio());
    auto toBeat = [&] (double sec) { return ts.toBeats (te::TimePosition::fromSeconds (clipStart + (sec - offset) / speed)).inBeats(); };

    // Only the part of the recording the clip plays
    Harmony::Melody inClip = melody;
    inClip.notes.clear();
    for (auto n : melody.notes)
    {
        const auto s = clipStart + (n.start - offset) / speed, e = clipStart + (n.end - offset) / speed;
        if (e <= clipStart || s >= clipEnd) continue;
        n.start = offset + (juce::jmax (clipStart, s) - clipStart) * speed;
        n.end = offset + (juce::jmin (clipEnd, e) - clipStart) * speed;
        inClip.notes.push_back (n);
    }
    const auto name = nameOf (instrumentId);
    auto notes = notesFromSinging (inClip, energy, frameSec, toBeat, keyAt, opt, rangeFor (name));
    if (notes.empty())
        return "No clear notes were found in this part of the recording.";

    auto* voiceTrack = wc.getTrack();
    auto* track = makeTrack ("Melody (" + name + ")", juce::Colour (0xff4fb3c8), instrumentId.startsWith ("sfz:") ? juce::String ("grand") : instrumentId, voiceTrack);
    if (track == nullptr)
        return "The melody track could not be made.";
    if (instrumentId.startsWith ("sfz:"))
        StudioEngine::setSfzInstrument (*track, juce::File (instrumentId.fromFirstOccurrenceOf ("sfz:", false, false)));

    const double bpb = juce::jmax (1, ts.getTimeSigAt (wc.getPosition().getStart()).numerator.get());
    const double from = std::floor (notes.front().start / bpb) * bpb;
    const double to = notes.back().start + notes.back().length + 0.01;
    auto clip = track->insertMIDIClip ("Melody from your voice", te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (from)), ts.toTime (te::BeatPosition::fromBeats (to))), nullptr);
    if (clip == nullptr)
        return "The melody clip could not be made.";
    auto* um = &edit.getUndoManager();
    for (auto& n : notes)
        clip->getSequence().addNote (n.pitch, te::BeatPosition::fromBeats (n.start - from), te::BeatDuration::fromBeats (n.length), n.velocity, 0, um);
    return juce::String ((int) notes.size()) + " notes on the new track \"" + track->getName() + "\". Play it: mute your voice track to hear only the "
           + name + ". Fix any note in the piano roll (double-click the clip).";
}

//==============================================================================
namespace
{
    struct SingPanel final : public juce::Component
    {
        SingPanel (te::WaveAudioClip& c, std::function<Theory::Key (double)> k, TrackMaker m, std::function<void()> d)
            : clip (&c), keyAt (std::move (k)), make (std::move (m)), done (std::move (d))
        {
            title.setText ("Turn your singing into notes", juce::dontSendNotification);
            title.setFont (studioFont (16.0f, true));
            info.setText ("Sing or hum the melody, one note at a time. The notes go onto a new track with the instrument you choose.", juce::dontSendNotification);
            info.setFont (studioFont (12.5f));
            info.setColour (juce::Label::textColourId, StudioColours::textDim);
            ids = melodyInstruments();
            const auto best = bestLeadSound();
            for (size_t i = 0; i < ids.size(); ++i)
            {
                instrument.addItem (ids[i].second, (int) i + 1);
                if (ids[i].first == best) instrument.setSelectedId ((int) i + 1, juce::dontSendNotification);
            }
            if (instrument.getSelectedId() == 0) instrument.setSelectedId (1, juce::dontSendNotification);
            for (auto* s : { "As sung", "Sixteenths", "Eighths", "Beats" }) lineUp.addItem (s, lineUp.getNumItems() + 1);
            lineUp.setSelectedId (3, juce::dontSendNotification);
            for (auto* s : { "To suit the instrument", "As sung", "An octave up", "An octave down" }) octave.addItem (s, octave.getNumItems() + 1);
            octave.setSelectedId (1, juce::dontSendNotification);
            keyToggle.setButtonText ("Keep the notes in the song's key");
            keyToggle.setToggleState (true, juce::dontSendNotification);
            makeButton.setButtonText ("Make the melody");
            makeButton.onClick = [this] { run(); };
            status.setFont (studioFont (12.5f));
            for (juce::Component* comp : { (juce::Component*) &title, (juce::Component*) &info, (juce::Component*) &instrument, (juce::Component*) &lineUp,
                                           (juce::Component*) &octave, (juce::Component*) &keyToggle, (juce::Component*) &makeButton, (juce::Component*) &status })
                addAndMakeVisible (comp);
            setSize (470, 300);
        }

        void run()
        {
            if (clip == nullptr) return;
            status.setText ("Listening to your singing...", juce::dontSendNotification);
            makeButton.setEnabled (false);
            juce::Component::SafePointer<SingPanel> safe (this);
            juce::MessageManager::callAsync ([safe]
            {
                if (safe == nullptr || safe->clip == nullptr) return;
                SingOptions o;
                o.keepToKey = safe->keyToggle.getToggleState();
                o.lineUp = safe->lineUp.getSelectedId() - 1;
                o.octave = safe->octave.getSelectedId() - 1;
                const auto id = safe->ids[(size_t) juce::jmax (0, safe->instrument.getSelectedId() - 1)].first;
                safe->clip->edit.getUndoManager().beginNewTransaction();
                const auto report = singToNotes (*safe->clip, safe->keyAt, o, id, safe->make);
                safe->status.setText (report, juce::dontSendNotification);
                safe->makeButton.setEnabled (true);
                if (safe->done) safe->done();
            });
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (StudioColours::background);
            g.setColour (StudioColours::textDim);
            g.setFont (studioFont (12.0f));
            for (auto& [r, t] : labels) g.drawText (t, r, juce::Justification::centredLeft);
        }

        void resized() override
        {
            labels.clear();
            auto r = getLocalBounds().reduced (14, 10);
            title.setBounds (r.removeFromTop (24));
            info.setBounds (r.removeFromTop (34));
            r.removeFromTop (4);
            auto row = [&] (const juce::String& label, juce::Component& c)
            {
                auto line = r.removeFromTop (26);
                labels.push_back ({ line.removeFromLeft (130), label });
                c.setBounds (line);
                r.removeFromTop (6);
            };
            row ("Instrument", instrument);
            row ("Line up with the beat", lineUp);
            row ("Octave", octave);
            keyToggle.setBounds (r.removeFromTop (24));
            r.removeFromTop (6);
            makeButton.setBounds (r.removeFromTop (30).removeFromRight (170));
            r.removeFromTop (4);
            status.setBounds (r);
        }

        te::SafeSelectable<te::WaveAudioClip> clip;
        std::function<Theory::Key (double)> keyAt;
        TrackMaker make;
        std::function<void()> done;
        std::vector<std::pair<juce::String, juce::String>> ids;
        juce::Label title, info, status;
        juce::ComboBox instrument, lineUp, octave;
        juce::ToggleButton keyToggle;
        juce::TextButton makeButton;
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels;
    };
}

std::unique_ptr<juce::Component> createPanel (te::WaveAudioClip& clip, std::function<Theory::Key (double)> keyAt, TrackMaker make, std::function<void()> onDone)
{
    return std::make_unique<SingPanel> (clip, std::move (keyAt), std::move (make), std::move (onDone));
}

//==============================================================================
//  The band's melody player
//==============================================================================
std::vector<Backing::Note> findMelodyNotes (te::Edit& edit)
{
    std::vector<Backing::Note> out;
    for (auto* t : te::getAudioTracks (edit))
    {
        if (t->state.getProperty ("gpsBandLead", false)) continue;
        const auto n = t->getName().toLowerCase();
        bool lead = false;
        for (auto* w : { "melody", "lead", "vocal", "voice", "sing", "solo" }) lead = lead || n.contains (w);
        if (! lead) continue;
        for (auto* c : t->getClips())
            if (auto* mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && ! Backing::isBandClip (*c))
            {
                const auto clipStart = mc->getStartBeat().inBeats(), clipEnd = mc->getEndBeat().inBeats(), off = mc->getOffsetInBeats().inBeats();
                for (auto* note : mc->getSequence().getNotes())
                {
                    const auto s = clipStart + note->getStartBeat().inBeats() - off;
                    if (s < clipStart - 1.0e-6 || s >= clipEnd) continue;
                    out.push_back ({ note->getNoteNumber(), s, juce::jmin (note->getLengthBeats().inBeats(), clipEnd - s), note->getVelocity() });
                }
            }
    }
    std::sort (out.begin(), out.end(), [] (const Backing::Note& a, const Backing::Note& b) { return a.start < b.start; });
    return out;
}

std::vector<Backing::Note> leadPart (const std::vector<ChordTrack::Event>& events, const std::vector<Backing::SectionSpan>& sections,
                                     const std::vector<Backing::Note>& melody, const std::vector<std::pair<double, double>>& singing,
                                     const std::function<Theory::Key (double)>& keyAt, double bpb, const LeadOptions& opt,
                                     int* answersMade, bool* introFromMelody)
{
    std::vector<Backing::Note> out;
    if (events.empty()) return out;
    if (answersMade != nullptr) *answersMade = 0;
    if (introFromMelody != nullptr) *introFromMelody = false;
    const double first = std::floor (events.front().start / bpb + 1.0e-6) * bpb;
    const double end = events.back().start + events.back().length;
    const auto& range = opt.range;
    const int centre = (range.low + range.high) / 2;

    auto chordAt = [&] (double b) -> const ChordTrack::Event*
    {
        const ChordTrack::Event* found = &events.front();
        for (auto& e : events) if (e.start <= b + 1.0e-6) found = &e;
        return found;
    };
    auto near = [&] (int pc, int around)
    {
        int best = around, bestD = 99;
        for (int p = range.low; p <= range.high; ++p)
            if (((p % 12) + 12) % 12 == ((pc % 12) + 12) % 12 && std::abs (p - around) < bestD) { best = p; bestD = std::abs (p - around); }
        return best;
    };
    // The notes a gospel line moves on: the chord's notes and the key's pentatonic
    auto ladder = [&] (const ChordTrack::Event& ev, const Theory::Key& key)
    {
        std::set<int> pcs;
        for (int pc : Theory::chordPitchClasses (ev.chord, key)) pcs.insert ((pc % 12 + 12) % 12);
        static const int majorPenta[] = { 0, 2, 4, 7, 9 }, minorPenta[] = { 0, 3, 5, 7, 10 };
        for (int d : key.minor ? minorPenta : majorPenta) pcs.insert ((key.tonic + d) % 12);
        std::vector<int> pitches;
        for (int p = range.low; p <= range.high; ++p) if (pcs.count (p % 12)) pitches.push_back (p);
        return pitches;
    };
    auto inIntro = [&] (double b)
    {
        for (auto& s : sections) if (s.name.containsIgnoreCase ("intro") && b >= s.start - 1.0e-6 && b < s.end - 1.0e-6) return true;
        return false;
    };

    // ---- 1. The intro: the end of the chorus melody (the "tag"), or a melody line on the chords ----
    if (opt.intro)
        for (auto& intro : sections)
        {
            if (! intro.name.containsIgnoreCase ("intro")) continue;
            const double len = intro.end - intro.start;
            const Backing::SectionSpan* chorus = nullptr;
            for (auto& s : sections) if (s.name.containsIgnoreCase ("chorus")) { chorus = &s; break; }
            if (chorus == nullptr) for (auto& s : sections) if (! s.name.containsIgnoreCase ("intro")) { chorus = &s; break; }

            std::vector<Backing::Note> phrase;
            if (chorus != nullptr && ! melody.empty())
            {
                const double from = juce::jmax (chorus->start, chorus->end - len);
                const double shift = intro.end - chorus->end;
                for (auto& n : melody)
                    if (n.start >= from - 1.0e-6 && n.start < chorus->end - 1.0e-6)
                    {
                        auto c = n;
                        c.start += shift;
                        c.length = juce::jmin (c.length, chorus->end - n.start);
                        if (c.start >= intro.start - 1.0e-6) phrase.push_back (c);
                    }
            }
            if (! phrase.empty())
            {
                // To the instrument's best octave
                std::vector<int> ps;
                for (auto& n : phrase) ps.push_back (n.pitch);
                std::nth_element (ps.begin(), ps.begin() + (long) ps.size() / 2, ps.end());
                int shift = 0, best = 999;
                for (int k = -3; k <= 3; ++k) if (std::abs (ps[ps.size() / 2] + 12 * k - centre) < best) { best = std::abs (ps[ps.size() / 2] + 12 * k - centre); shift = 12 * k; }
                for (auto& n : phrase) { n.pitch = juce::jlimit (range.low, range.high, n.pitch + shift); n.velocity = juce::jlimit (60, 105, n.velocity); out.push_back (n); }
                if (introFromMelody != nullptr) *introFromMelody = true;
            }
            else
            {
                // Its own line: a long singing note on each chord (its third, then its fifth), stepping to the next
                int prev = centre + 2;
                bool third = true;
                for (auto& ev : events)
                {
                    const double s = juce::jmax (ev.start, intro.start), e = juce::jmin (ev.start + ev.length, intro.end);
                    if (e - s < 0.5) continue;
                    const auto key = keyAt (s);
                    const auto pcs = Theory::chordPitchClasses (ev.chord, key);
                    if (pcs.empty()) continue;
                    const int pc = pcs[(size_t) juce::jmin ((int) pcs.size() - 1, third ? 1 : 2)];
                    third = ! third;
                    const int target = near (pc, prev);
                    const bool last = e >= intro.end - 1.0e-6;
                    const double hold = last ? e - s - 0.25 : juce::jmax (0.5, e - s - 1.0);
                    out.push_back ({ target, s, hold, last ? 92 : 80 });
                    if (! last && e - s >= 1.5)
                    {
                        // A passing note on the last beat, a step towards the next chord
                        const auto lad = ladder (ev, key);
                        auto it = std::lower_bound (lad.begin(), lad.end(), target);
                        const int step = it != lad.end() && it + 1 != lad.end() ? *(it + 1) : target;
                        out.push_back ({ step, s + hold, juce::jmin (1.0, e - s - hold) - 0.05, 74 });
                    }
                    prev = target;
                }
            }
        }

    // ---- 2. Answers in the singer's rests ----
    if (opt.answers)
    {
        const auto windows = Backing::answerWindows (singing, sections, first, end, bpb);
        int index = 0, prevEnd = centre + 3;
        for (auto& [ws, we] : windows)
        {
            if (inIntro (ws) || we - ws < 0.75 - 1.0e-6) continue;
            const bool chorus = [&] { for (auto& s : sections) if (ws >= s.start && ws < s.end) return Backing::isFullSection (s.name); return false; }();
            ++index;
            if (opt.ballad && ! chorus && index % 2 == 0) continue;          // a ballad's verse: every other rest only
            const auto* ev = chordAt (ws);
            const auto key = keyAt (ws);
            const auto pcs = Theory::chordPitchClasses (ev->chord, key);
            if (pcs.empty()) continue;
            const auto lad = ladder (*ev, key);
            if (lad.size() < 5) continue;
            const int endPc = pcs[(size_t) juce::jmin ((int) pcs.size() - 1, 1)];          // the chord's third
            const int target = near (endPc, prevEnd);
            int ti = 0;
            for (int i = 0; i < (int) lad.size(); ++i) if (std::abs (lad[(size_t) i] - target) < std::abs (lad[(size_t) ti] - target)) ti = i;

            // Shapes: (length in beats, steps above the last note)
            using Shape = std::vector<std::pair<double, int>>;
            static const std::vector<Shape> ballad { { { 0.5, 2 }, { 0.5, 1 }, { 0.0, 0 } },
                                                     { { 1.0, 1 }, { 0.0, 0 } },
                                                     { { 0.5, -1 }, { 0.5, 1 }, { 0.0, 0 } } };
            static const std::vector<Shape> praise { { { 0.5, 3 }, { 0.5, 2 }, { 0.5, 1 }, { 0.0, 0 } },
                                                     { { 0.25, 4 }, { 0.25, 3 }, { 0.25, 2 }, { 0.25, 1 }, { 0.0, 0 } },
                                                     { { 0.5, 2 }, { 0.25, 1 }, { 0.25, 0 }, { 0.5, -1 }, { 0.0, 0 } } };
            const auto& shapes = opt.ballad ? ballad : praise;
            auto shape = shapes[(size_t) ((int) std::round (ws * 7.0) % (int) shapes.size())];
            const double delay = opt.ballad ? 0.25 : 0.0;
            const double room = we - ws - delay - 0.1;
            double pre = 0.0;
            for (auto& [d, st] : shape) pre += d;
            while (shape.size() > 1 && room - pre < 0.25) { pre -= shape.front().first; shape.erase (shape.begin()); }
            if (room - pre < 0.25) continue;
            const double hold = juce::jmin (room - pre, opt.ballad ? 2.0 : 1.0);
            double t = ws + delay;
            for (size_t k = 0; k < shape.size(); ++k)
            {
                const int idx = juce::jlimit (0, (int) lad.size() - 1, ti + shape[k].second);
                const bool last = k + 1 == shape.size();
                const double len = last ? hold : shape[k].first;
                const int vel = opt.ballad ? 70 + (int) k * 5 : 84 + (int) k * 3;
                out.push_back ({ lad[(size_t) idx], t, juce::jmax (0.1, len - (last ? 0.0 : 0.02)), juce::jlimit (1, 120, vel + (chorus ? 6 : 0)) });
                t += len;
            }
            prevEnd = target;
            if (answersMade != nullptr) ++*answersMade;
        }
    }

    // One note at a time, inside the song
    std::sort (out.begin(), out.end(), [] (const Backing::Note& a, const Backing::Note& b) { return a.start < b.start; });
    for (size_t i = 0; i + 1 < out.size(); ++i)
        if (out[i].start + out[i].length > out[i + 1].start) out[i].length = juce::jmax (0.05, out[i + 1].start - out[i].start);
    out.erase (std::remove_if (out.begin(), out.end(), [&] (const Backing::Note& n) { return n.start < first - 1.0e-6 || n.start >= end; }), out.end());
    return out;
}
}
