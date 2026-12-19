#include "MidiFiles.h"
#include "StudioEngine.h"
#include "StudioLookAndFeel.h"
#include "Instruments.h"
#include "SfzFiles.h"
#include "TempoMap.h"
#include "ChordTrack.h"
#include "Markers.h"
#include "Mixing.h"
#include <set>

namespace MidiFiles
{
namespace
{
    constexpr double eps = 1.0e-6;
    constexpr int pitchWheel = 0x1005;
    constexpr int ppq = 960;

    //==========================================================================
    //  Quarter notes <-> engine beats, piecewise by time signature (beats are the bottom number)
    struct Converter
    {
        struct Piece { double q = 0.0, beat = 0.0; int den = 4; };
        std::vector<Piece> pieces { {} };

        // From the file: time-signature changes at quarter positions
        void addAtQuarter (double q, int den)
        {
            auto& last = pieces.back();
            const auto beat = last.beat + (q - last.q) * last.den / 4.0;
            if (std::abs (q - last.q) < eps) { last.den = den; return; }
            pieces.push_back ({ q, beat, den });
        }
        // From the song: time-signature changes at beat positions
        void addAtBeat (double beat, int den)
        {
            auto& last = pieces.back();
            const auto q = last.q + (beat - last.beat) * 4.0 / last.den;
            if (std::abs (beat - last.beat) < eps) { last.den = den; return; }
            pieces.push_back ({ q, beat, den });
        }
        double toBeat (double q) const
        {
            const Piece* p = &pieces.front();
            for (auto& x : pieces) if (x.q <= q + eps) p = &x;
            return p->beat + (q - p->q) * p->den / 4.0;
        }
        double toQuarter (double beat) const
        {
            const Piece* p = &pieces.front();
            for (auto& x : pieces) if (x.beat <= beat + eps) p = &x;
            return p->q + (beat - p->beat) * 4.0 / p->den;
        }
    };

    Converter songConverter (te::Edit& edit)
    {
        Converter c;
        for (auto& s : TempoMap::sigs (edit))
            c.addAtBeat (s.index == 0 ? 0.0 : s.beat, s.den);
        return c;
    }

    const Instruments::Choice* builtIn (const char* id) { return Instruments::find (id); }

    // An installed free instrument by its name in the list ("String Section", "Tenor Sax"...)
    juce::String installed (std::initializer_list<const char*> names)
    {
        const auto list = SfzFiles::installedChoices();
        for (auto* n : names)
            for (auto& c : list)
                if (c.name == n) return "sfz:" + c.file.getFullPathName();
        return {};
    }

    juce::String nameForId (const juce::String& id)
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
}

juce::String Contents::keyText() const
{
    return Theory::noteName (key.tonic, key.flats) + (key.minor ? " minor" : " major");
}

//==============================================================================
juce::String instrumentForProgram (int program, bool drums)
{
    if (drums) return "drums";
    const auto p = juce::jlimit (0, 127, program);
    auto pick = [] (std::initializer_list<const char*> installedNames, const char* fallback, const char* packed = nullptr)
    {
        // An orchestra pack instrument first, when its pack is downloaded (1.39)
        if (packed != nullptr)
            if (auto* c = Instruments::find (packed); c != nullptr && SoundPacks::isInstalled (c->pack))
                return juce::String (packed);
        const auto id = installed (installedNames);
        return id.isNotEmpty() ? id : juce::String (fallback);
    };
    if (p == 5)            return "dx7Piano";                                 // "Electric Piano 2" is the DX7 FM piano
    if (p == 4)            return "rhodes";                                   // electric pianos
    if (p <= 7)            return "grand";                                    // pianos, harpsichord, clavinet
    if (p <= 15)           return "rhodes";                                   // bells, vibes, marimba: a soft keys sound
    if (p == 19 || p == 20) return pick ({ "Church Organ (pipes, full)" }, "organ");
    if (p <= 23)           return "organ";
    if (p <= 25)           return "guitarNylon";
    if (p <= 31)           return "guitar";
    if (p == 38 || p == 39) return "synthBass";
    if (p <= 39)           return "bassGospel";
    if (p == 40 || p == 41) return pick ({ "Violins", "String Section" }, "pad", "violins");
    if (p == 42 || p == 43) return pick ({ "Cellos", "String Section" }, "pad", "cellos");
    if (p == 45)           return pick ({ "String Section (pizzicato)" }, "pad", "pizzicato");
    if (p <= 51)           return pick ({ "String Section" }, "pad", "strings");
    if (p <= 54)           return pick ({ "Choir (aahs)" }, "pad");
    if (p == 56 || p == 59) return pick ({ "Trumpets (long notes)", "Brass Section (long notes)" }, "rhodes", "brass");
    if (p == 57)           return pick ({ "Trombones", "Brass Section (long notes)" }, "rhodes", "brass");
    if (p == 60)           return pick ({ "French Horns", "Brass Section (long notes)" }, "pad", "frenchHorn");
    if (p <= 63)           return pick ({ "Brass Section (stabs)", "Brass Section (long notes)" }, "rhodes", "brassStabs");
    if (p == 64)           return pick ({ "Soprano Sax", "Alto Sax" }, "rhodes");
    if (p == 65)           return pick ({ "Alto Sax", "Tenor Sax" }, "rhodes");
    if (p == 66)           return pick ({ "Tenor Sax", "Alto Sax" }, "rhodes");
    if (p == 67)           return pick ({ "Baritone Sax", "Tenor Sax" }, "bassGospel");
    if (p == 68 || p == 69) return pick ({ "Oboe", "Clarinet", "Flute (solo)" }, "rhodes", "oboe");
    if (p == 70 || p == 71) return pick ({ "Clarinet", "Oboe", "Flute (solo)" }, "rhodes", "clarinet");
    if (p <= 79)           return pick ({ "Flute (solo)", "Flutes (section)" }, "rhodes", "flute");
    if (p <= 87)           return "synthLead";                                 // synth leads
    if (p <= 95)           return "pad";                                       // synth pads
    if (p <= 103)          return "pad";                                       // effects
    if (p <= 111)          return "guitarNylon";                               // sitar, banjo, kalimba...
    if (p <= 119)          return "percussion";
    return "grand";
}

int programForInstrument (const juce::String& id, const juce::String& trackName)
{
    const auto n = (id.startsWith ("sfz:") ? nameForId (id) : id + " " + trackName).toLowerCase();
    auto has = [&n] (const char* w) { return n.contains (w); };
    // The synthesizer (1.40)
    if (has ("dx7")) return 5;
    if (has ("m1piano")) return 1;
    if (has ("synthbass") || has ("logdrum")) return 38;
    if (has ("synthlead")) return 81;
    if (has ("synthpluck")) return 84;
    if (n.startsWith ("synth ")) return 90;
    if (has ("rhodes") || has ("electric piano") || has ("wurli")) return 4;
    if (has ("church organ") || has ("pipe")) return 19;
    if (has ("organ")) return 16;
    if (has ("nylon")) return 24;
    if (has ("guitar")) return 27;
    if (has ("bass") && ! has ("baritone")) return has ("pick") ? 34 : 33;
    if (has ("pizz")) return 45;
    if (has ("violin")) return 40;
    if (has ("cello")) return 42;
    if (has ("string")) return 48;
    if (has ("choir") || has ("aah")) return 52;
    if (has ("trumpet")) return 56;
    if (has ("trombone")) return 57;
    if (has ("horn")) return 60;
    if (has ("brass")) return 61;
    if (has ("soprano sax")) return 64;
    if (has ("alto sax")) return 65;
    if (has ("tenor sax")) return 66;
    if (has ("baritone")) return 67;
    if (has ("oboe")) return 68;
    if (has ("clarinet")) return 71;
    if (has ("flute")) return 73;
    if (has ("pad")) return 89;
    if (has ("studiokeys") || has ("synth")) return 81;
    if (has ("balafon")) return 12;
    return 0;
}

std::vector<std::pair<juce::String, juce::String>> instrumentChoices()
{
    std::vector<std::pair<juce::String, juce::String>> out;
    for (auto& c : Instruments::all())
        if (juce::String (c.id) != "mysounds")
            out.push_back ({ c.id, c.name });
    for (auto& c : SfzFiles::installedChoices())
        out.push_back ({ "sfz:" + c.file.getFullPathName(), c.name });
    return out;
}

//==============================================================================
Contents read (const juce::File& file)
{
    Contents out;
    juce::FileInputStream in (file);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in, true))
    {
        out.error = "This file could not be read as a MIDI file.";
        return out;
    }

    // Everything in quarter notes from the start
    const auto tf = mf.getTimeFormat();
    const bool smpte = tf <= 0;
    if (smpte) mf.convertTimestampTicksToSeconds();
    auto toQ = [&] (double ticks) { return smpte ? ticks * 2.0 : ticks / (double) tf; };    // SMPTE files: read at 120 BPM

    // Time signatures, tempos, key and markers from every track
    std::vector<std::tuple<double, int, int>> sigQ;
    std::vector<std::pair<double, double>> tempoQ;
    std::vector<std::pair<double, juce::String>> markerQ;
    for (int t = 0; t < mf.getNumTracks(); ++t)
        for (auto* e : *mf.getTrack (t))
        {
            const auto& m = e->message;
            const auto q = toQ (m.getTimeStamp());
            if (m.isTimeSignatureMetaEvent())
            {
                int n = 4, d = 4;
                m.getTimeSignatureInfo (n, d);
                sigQ.push_back ({ q, juce::jlimit (1, 16, n), d == 2 || d == 4 || d == 8 || d == 16 ? d : 4 });
            }
            else if (m.isTempoMetaEvent() && ! smpte)
                tempoQ.push_back ({ q, 60.0 / juce::jmax (1.0e-4, m.getTempoSecondsPerQuarterNote()) });
            else if (m.isKeySignatureMetaEvent() && ! out.hasKey)
            {
                const int sf = m.getKeySignatureNumberOfSharpsOrFlats();
                const bool major = m.isKeySignatureMajorKey();
                const int majorTonic = ((sf * 7) % 12 + 12) % 12;
                out.hasKey = true;
                out.key.minor = ! major;
                out.key.tonic = major ? majorTonic : (majorTonic + 9) % 12;
                out.key.flats = sf <= 0;
            }
            else if (m.isTextMetaEvent() && (m.getMetaEventType() == 6 || m.getMetaEventType() == 7))
            {
                const auto text = m.getTextFromTextMetaEvent().trim();
                if (text.isNotEmpty()) markerQ.push_back ({ q, text });
            }
        }

    auto byTime = [] (const auto& a, const auto& b) { return std::get<0> (a) < std::get<0> (b); };
    std::stable_sort (sigQ.begin(), sigQ.end(), byTime);
    std::stable_sort (tempoQ.begin(), tempoQ.end(), byTime);
    std::stable_sort (markerQ.begin(), markerQ.end(), byTime);

    Converter conv;
    if (sigQ.empty() || std::get<0> (sigQ.front()) > eps) sigQ.insert (sigQ.begin(), { 0.0, 4, 4 });
    for (auto& [q, n, d] : sigQ)
    {
        conv.addAtQuarter (q, d);
        const auto beat = conv.toBeat (q);
        if (! out.sigs.empty() && std::abs (std::get<0> (out.sigs.back()) - beat) < eps) out.sigs.back() = { beat, n, d };
        else if (out.sigs.empty() || std::get<1> (out.sigs.back()) != n || std::get<2> (out.sigs.back()) != d) out.sigs.push_back ({ beat, n, d });
    }
    if (tempoQ.empty() || tempoQ.front().first > eps) tempoQ.insert (tempoQ.begin(), { 0.0, tempoQ.empty() ? 120.0 : tempoQ.front().second });
    for (auto& [q, bpm] : tempoQ)
    {
        const auto beat = conv.toBeat (q);
        if (! out.tempos.empty() && std::abs (out.tempos.back().first - beat) < eps) out.tempos.back().second = bpm;
        else if (out.tempos.empty() || std::abs (out.tempos.back().second - bpm) > 0.01) out.tempos.push_back ({ beat, bpm });
    }
    for (auto& [q, text] : markerQ)
        out.markers.push_back ({ conv.toBeat (q), text });

    // Parts: each track, split by channel (a one-track file holds every instrument on its own channel)
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        const auto* track = mf.getTrack (t);
        juce::String trackName;
        for (auto* e : *track)
            if (e->message.isTrackNameEvent()) { trackName = e->message.getTextFromTextMetaEvent().trim(); break; }

        juce::Array<int> channels;
        for (auto* e : *track)
            if (e->message.isNoteOn()) channels.addIfNotAlreadyThere (e->message.getChannel());
        channels.sort();

        for (auto ch : channels)
        {
            juce::MidiMessageSequence seq;
            track->extractMidiChannelMessages (ch, seq, false);
            seq.updateMatchedPairs();
            Part p;
            p.channel = ch;
            p.drums = ch == 10;
            for (auto* e : seq)
                if (e->message.isProgramChange()) { p.program = e->message.getProgramChangeNumber(); break; }

            for (int i = 0; i < seq.getNumEvents(); ++i)
            {
                const auto* e = seq.getEventPointer (i);
                const auto& m = e->message;
                const auto q = toQ (m.getTimeStamp());
                if (m.isNoteOn())
                {
                    const auto offIndex = seq.getIndexOfMatchingKeyUp (i);
                    const auto endQ = offIndex >= 0 ? toQ (seq.getEventTime (offIndex)) : q + 0.25;
                    Note n;
                    n.start = conv.toBeat (q);
                    n.length = juce::jmax (0.02, conv.toBeat (juce::jmax (q + 0.01, endQ)) - n.start);
                    n.pitch = m.getNoteNumber();
                    n.velocity = juce::jlimit (1, 127, (int) m.getVelocity());
                    p.notes.push_back (n);
                    p.lowest = juce::jmin (p.lowest, n.pitch);
                    p.highest = juce::jmax (p.highest, n.pitch);
                    out.lengthBeats = juce::jmax (out.lengthBeats, n.start + n.length);
                }
                else if (m.isController() && ! p.drums)
                {
                    const auto cc = m.getControllerNumber();
                    if (cc == 64 || cc == 1 || cc == 11)
                        p.controllers.push_back ({ conv.toBeat (q), cc, m.getControllerValue() });
                }
                else if (m.isPitchWheel() && ! p.drums)
                    p.controllers.push_back ({ conv.toBeat (q), pitchWheel, m.getPitchWheelValue() });
            }
            if (p.notes.empty()) continue;

            p.instrumentId = instrumentForProgram (p.program, p.drums);
            const auto sound = p.drums ? juce::String ("Drums") : juce::String (juce::MidiMessage::getGMInstrumentName (p.program));
            p.name = trackName.isNotEmpty() ? trackName + (channels.size() > 1 ? " (" + sound + ")" : juce::String()) : sound;
            out.parts.push_back (std::move (p));
        }
    }

    out.valid = ! out.parts.empty();
    if (! out.valid) out.error = "This MIDI file has no notes.";
    return out;
}

//==============================================================================
ImportResult import (StudioEngine& engine, const Contents& c, const ImportOptions& o,
                     std::function<void (double)> songTempo, std::function<void (int, int)> songSig,
                     std::function<void (const juce::String&)> songKey)
{
    ImportResult r;
    auto* edit = engine.getEdit();
    if (edit == nullptr || ! c.valid) return r;
    auto* um = &edit->getUndoManager();

    // Tempo, time signatures and key first, so the notes land on the right bars
    double origin = 0.0;
    if (o.useTempo)
    {
        if (! c.tempos.empty() && songTempo)
        {
            // The song's Tempo box counts dotted quarters in 6/8, 9/8 and 12/8
            const auto [n0, d0] = c.sigs.empty() ? std::make_pair (4, 4) : std::make_pair (std::get<1> (c.sigs.front()), std::get<2> (c.sigs.front()));
            songTempo (TempoMap::isCompound (n0, d0) ? c.tempos.front().second / 1.5 : c.tempos.front().second);
        }
        if (! c.sigs.empty() && songSig) songSig (std::get<1> (c.sigs.front()), std::get<2> (c.sigs.front()));
        if (c.tempos.size() > 1 || c.sigs.size() > 1)
            engine.changeTempoMap ([&]
            {
                TempoMap::removeAllChanges (*edit);
                if (c.sigs.size() > 1)
                    for (size_t i = 1; i < c.sigs.size(); ++i)
                        TempoMap::setTimeSigChange (*edit, std::get<0> (c.sigs[i]), std::get<1> (c.sigs[i]), std::get<2> (c.sigs[i]));
                // A smooth tempo curve in the file is many small steps: keep them as steps
                auto& ts = edit->tempoSequence;
                TempoMap::remapped (*edit, [&]
                {
                    for (size_t i = 1; i < c.tempos.size(); ++i)
                        ts.insertTempo (te::BeatPosition::fromBeats (c.tempos[i].first), c.tempos[i].second, 1.0f);
                });
                for (int i = 0; i < edit->tempoSequence.getNumTempos(); ++i)
                    if (auto* t = edit->tempoSequence.getTempo (i)) t->state.setProperty (te::IDs::curve, 1.0f, um);
            });
    }
    else
    {
        // Into this song's tempo: the file's start goes to the bar asked for; its quarter notes become this song's beats
        origin = TempoMap::barStartAt (*edit, juce::jmax (0.0, o.atBeat));
    }
    if (o.useKey && c.hasKey && songKey) songKey (c.keyText());

    // When the song keeps its own time signature, the file's beats are re-counted in the song's beats
    Converter fileConv, songConv = songConverter (*edit);
    for (auto& [b, n, d] : c.sigs) { juce::ignoreUnused (n); fileConv.addAtBeat (b, d); }
    auto place = [&] (double fileBeat)
    {
        if (o.useTempo) return fileBeat;
        const auto q = fileConv.toQuarter (fileBeat) + songConv.toQuarter (origin);
        return songConv.toBeat (q);
    };

    edit->getUndoManager().beginNewTransaction();
    te::Track* after = nullptr;
    const juce::uint32 colours[] = { 0xff5b8def, 0xffd9a441, 0xff4fb286, 0xffc8648c, 0xff8c6fd9, 0xffe0803c, 0xff50a8c8, 0xffb0b050 };
    for (size_t i = 0; i < c.parts.size(); ++i)
    {
        if (! o.include.empty() && (i >= o.include.size() || ! o.include[i])) continue;
        const auto& p = c.parts[i];
        const auto id = i < o.instruments.size() && o.instruments[i].isNotEmpty() ? o.instruments[i] : p.instrumentId;
        auto* track = engine.addTrack (true, StudioEngine::uniqueTrackName (*edit, p.name), juce::Colour (colours[i % 8]), after, id);
        if (track == nullptr) continue;
        after = track;
        r.made.push_back (track);

        double first = 1.0e9, last = 0.0;
        for (auto& n : p.notes) { first = juce::jmin (first, place (n.start)); last = juce::jmax (last, place (n.start + n.length)); }
        const auto clipStart = TempoMap::barStartAt (*edit, first);
        const auto clipEnd = TempoMap::barStart (*edit, TempoMap::barIndexAt (*edit, last - eps) + 1);
        auto& ts = edit->tempoSequence;
        auto clip = track->insertMIDIClip (p.name, te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (clipStart)), ts.toTime (te::BeatPosition::fromBeats (clipEnd))), nullptr);
        if (clip == nullptr) continue;
        auto& list = clip->getSequence();
        if (p.drums) list.setMidiChannel (te::MidiChannel (10));
        for (auto& n : p.notes)
        {
            const auto s = place (n.start);
            list.addNote (n.pitch, te::BeatPosition::fromBeats (s - clipStart), te::BeatDuration::fromBeats (juce::jmax (0.02, place (n.start + n.length) - s)),
                          n.velocity, 0, nullptr);
        }
        for (auto& cc : p.controllers)
        {
            const auto at = te::BeatPosition::fromBeats (juce::jmax (0.0, place (cc.beat) - clipStart));
            if (cc.type == pitchWheel) list.addControllerEvent (at, pitchWheel, juce::jlimit (0, 16383, cc.value), nullptr);
            else                       list.addControllerEvent (at, cc.type, juce::jlimit (0, 127, cc.value) << 7, nullptr);
        }
        ++r.tracks;
        r.notes += (int) p.notes.size();
    }

    // Markers: sections when the Sections lane is empty, otherwise red flags
    int sectionsMade = 0, flags = 0;
    if (o.sectionsFromMarkers && ! c.markers.empty())
    {
        auto* arr = edit->getArrangerTrack();
        const bool laneEmpty = arr != nullptr && arr->getClips().isEmpty();
        auto& ts = edit->tempoSequence;
        for (size_t i = 0; i < c.markers.size(); ++i)
        {
            const auto from = TempoMap::nearestBarStart (*edit, place (c.markers[i].first));
            if (laneEmpty)
            {
                const auto to = i + 1 < c.markers.size() ? TempoMap::nearestBarStart (*edit, place (c.markers[i + 1].first))
                                                         : TempoMap::barStart (*edit, TempoMap::barIndexAt (*edit, place (c.lengthBeats) - eps) + 1);
                if (to > from + eps)
                {
                    arr->insertNewClip (te::TrackItem::Type::arranger, c.markers[i].second.substring (0, 40),
                                        te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (from)), ts.toTime (te::BeatPosition::fromBeats (to))), nullptr);
                    ++sectionsMade;
                }
            }
            else
            {
                Markers::add (*edit, from, c.markers[i].second.substring (0, 40));
                ++flags;
            }
        }
    }

    r.report << r.tracks << (r.tracks == 1 ? " track" : " tracks") << ", " << r.notes << " notes";
    if (o.useTempo)
        r.report << "; tempo " << TempoMap::bpmText (c.tempos.empty() ? 120.0 : c.tempos.front().second) << " BPM"
                 << (c.tempos.size() > 1 ? " with " + juce::String ((int) c.tempos.size() - 1) + " tempo changes" : juce::String())
                 << (c.sigs.size() > 1 ? ", " + juce::String ((int) c.sigs.size() - 1) + " time-signature changes" : juce::String());
    if (sectionsMade > 0) r.report << "; " << sectionsMade << " sections from the file's markers";
    if (flags > 0) r.report << "; " << flags << " markers";
    return r;
}

//==============================================================================
//  Export
namespace
{
    struct Collected { std::vector<Note> notes; std::vector<Controller> controllers; };

    // The notes as they play in the song (clip offset, looping and trimming applied), in song beats
    void collect (te::MidiClip& mc, Collected& out)
    {
        auto& list = mc.getSequence();
        const auto clipStart = mc.getStartBeat().inBeats();
        const auto clipEnd = mc.getEndBeat().inBeats();
        const auto offset = mc.getOffsetInBeats().inBeats();
        const bool looping = mc.isLooping();
        const auto loopStart = mc.getLoopStartBeats().inBeats();
        const auto loopLen = mc.getLoopLengthBeats().inBeats();

        auto addNote = [&] (double s, double len, int pitch, int vel)
        {
            const auto e = juce::jmin (clipEnd, s + len);
            if (s >= clipEnd - eps || e <= clipStart + eps) return;
            const auto ss = juce::jmax (clipStart, s);
            out.notes.push_back ({ ss, e - ss, pitch, vel });
        };
        auto addCc = [&] (double b, int type, int value)
        {
            if (b < clipStart - eps || b >= clipEnd - eps) return;
            out.controllers.push_back ({ b, type, value });
        };

        if (! looping || loopLen <= eps)
        {
            for (auto* n : list.getNotes())
                if (! n->isMute())
                    addNote (clipStart + n->getStartBeat().inBeats() - offset, n->getLengthBeats().inBeats(), n->getNoteNumber(), n->getVelocity());
            for (auto* cc : list.getControllerEvents())
                addCc (clipStart + cc->getBeatPosition().inBeats() - offset, cc->getType(), cc->getControllerValue());
            return;
        }

        const auto firstRep = (int) std::floor (offset / loopLen);
        for (int rep = firstRep; ; ++rep)
        {
            const auto base = clipStart - offset + rep * loopLen;      // where the loop's start plays this time round
            if (base >= clipEnd - eps) break;
            for (auto* n : list.getNotes())
            {
                const auto nb = n->getStartBeat().inBeats();
                if (n->isMute() || nb < loopStart - eps || nb >= loopStart + loopLen - eps) continue;
                addNote (base + nb - loopStart, juce::jmin (n->getLengthBeats().inBeats(), loopStart + loopLen - nb), n->getNoteNumber(), n->getVelocity());
            }
            for (auto* cc : list.getControllerEvents())
            {
                const auto cb = cc->getBeatPosition().inBeats();
                if (cb >= loopStart - eps && cb < loopStart + loopLen - eps)
                    addCc (base + cb - loopStart, cc->getType(), cc->getControllerValue());
            }
        }
    }

    void writeEvents (juce::MidiMessageSequence& seq, const Collected& c, int channel, const Converter& conv)
    {
        auto tick = [&conv] (double beat) { return std::round (conv.toQuarter (beat) * ppq); };
        for (auto& n : c.notes)
        {
            seq.addEvent (juce::MidiMessage::noteOn (channel, n.pitch, (juce::uint8) juce::jlimit (1, 127, n.velocity)), tick (n.start));
            seq.addEvent (juce::MidiMessage::noteOff (channel, n.pitch), juce::jmax (tick (n.start) + 1.0, tick (n.start + n.length)));
        }
        for (auto& cc : c.controllers)
        {
            if (cc.type == pitchWheel)
                seq.addEvent (juce::MidiMessage::pitchWheel (channel, juce::jlimit (0, 16383, cc.value)), tick (cc.beat));
            else if (juce::isPositiveAndBelow (cc.type, 128))
                seq.addEvent (juce::MidiMessage::controllerEvent (channel, cc.type, juce::jlimit (0, 127, cc.value >> 7)), tick (cc.beat));
        }
        seq.sort();
        seq.updateMatchedPairs();
    }

    juce::MidiMessageSequence conductorTrack (te::Edit& edit, const Theory::Key& key, const Converter& conv, bool sectionMarkers, const juce::String& title)
    {
        juce::MidiMessageSequence seq;
        auto tick = [&conv] (double beat) { return std::round (conv.toQuarter (beat) * ppq); };
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, title), 0.0);
        auto& ts = edit.tempoSequence;
        // Tempo: steps as they are; a gradual change written as small steps (every eighth of a bar)
        for (int i = 0; i < ts.getNumTempos(); ++i)
        {
            auto* t = ts.getTempo (i);
            if (t == nullptr) continue;
            const auto b = t->getStartBeat().inBeats();
            seq.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / juce::jmax (1.0, t->getBpm()))), tick (b));
            if (std::abs (t->getCurve()) < 0.999f)
                if (auto* next = ts.getTempo (i + 1))
                {
                    const auto nb = next->getStartBeat().inBeats();
                    for (double x = b + 0.5; x < nb - eps; x += 0.5)
                        seq.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / juce::jmax (1.0, TempoMap::bpmAt (edit, x)))), tick (x));
                }
        }
        for (auto& s : TempoMap::sigs (edit))
            seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (s.num, s.den), tick (s.index == 0 ? 0.0 : s.beat));

        // Key signature: sharps (+) or flats (-) of the major key with the same notes
        {
            const int major = key.minor ? (key.tonic + 3) % 12 : key.tonic;
            static const int sharpsFor[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };   // C Db D Eb E F F#/Gb G Ab A Bb B
            int sf = sharpsFor[major];
            if (major == 6 && key.flats) sf = -6;
            seq.addEvent (juce::MidiMessage::keySignatureMetaEvent (sf, key.minor), 0.0);
        }
        if (sectionMarkers)
            if (auto* arr = edit.getArrangerTrack())
                for (auto* c : arr->getClips())
                    seq.addEvent (juce::MidiMessage::textMetaEvent (6, c->getName()), tick (ts.toBeats (c->getPosition().getStart()).inBeats()));
        for (auto& m : Markers::get (edit))
            seq.addEvent (juce::MidiMessage::textMetaEvent (6, m.name), tick (m.beat));
        seq.sort();
        return seq;
    }
}

int exportSong (te::Edit& edit, const juce::File& file, const ExportOptions& o, const Theory::Key& key, juce::String* report)
{
    const auto conv = songConverter (edit);
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    const auto title = o.title.isNotEmpty() ? o.title : juce::String ("Song");
    mf.addTrack (conductorTrack (edit, key, conv, o.sectionMarkers, title));

    int written = 0, nextChannel = 1, totalNotes = 0;
    juce::StringArray left;
    for (auto* t : Mixing::getSongTracks (edit))
    {
        auto* at = dynamic_cast<te::AudioTrack*> (t);
        if (at == nullptr) continue;
        Collected c;
        for (auto* clip : at->getClips())
            if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
                collect (*mc, c);
        if (c.notes.empty()) continue;
        if (o.leaveOutMuted && at->isMuted (false)) { left.add (at->getName()); continue; }

        const auto id = StudioEngine::getInstrumentId (*at);
        const bool drums = id == "drums" || id == "percussion" || at->getName().containsIgnoreCase ("drum");
        int channel = 10;
        if (! drums)
        {
            channel = nextChannel;
            nextChannel = nextChannel == 9 ? 11 : nextChannel + 1;
            if (nextChannel > 16) nextChannel = 1;
        }
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, at->getName()), 0.0);
        if (! drums)
            seq.addEvent (juce::MidiMessage::programChange (channel, programForInstrument (id, at->getName())), 0.0);
        writeEvents (seq, c, channel, conv);
        mf.addTrack (seq);
        ++written;
        totalNotes += (int) c.notes.size();
    }

    // The Chord Track as block chords (root and chord in the middle, the bass note below)
    if (o.chordTrack)
    {
        const auto events = ChordTrack::getEvents (edit);
        if (! events.empty())
        {
            Collected c;
            for (auto& e : events)
            {
                const int rootPitch = 60 + (e.chord.root > 7 ? e.chord.root - 12 : e.chord.root);        // between E3 and G4
                std::set<int> pitches;
                for (auto pc : Theory::chordPitchClasses (e.chord, key))
                    pitches.insert (rootPitch + ((pc - e.chord.root) % 12 + 12) % 12);
                for (auto p : pitches)
                    c.notes.push_back ({ e.start, e.length * 0.98, p, 80 });
                c.notes.push_back ({ e.start, e.length * 0.98, 36 + ((e.chord.bass >= 0 ? e.chord.bass : e.chord.root) % 12), 85 });
            }
            const int channel = nextChannel == 10 ? 11 : nextChannel;
            juce::MidiMessageSequence seq;
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, "Chords"), 0.0);
            seq.addEvent (juce::MidiMessage::programChange (channel, 0), 0.0);
            for (auto& e : events)
                seq.addEvent (juce::MidiMessage::textMetaEvent (1, Theory::label (e.chord, key, Theory::Display::names)), std::round (conv.toQuarter (e.start) * ppq));
            writeEvents (seq, c, channel, conv);
            mf.addTrack (seq);
        }
    }

    file.deleteFile();
    juce::FileOutputStream out (file);
    if (! out.openedOk() || ! mf.writeTo (out, 1))
    {
        if (report) *report = "The file could not be written.";
        return 0;
    }
    out.flush();
    if (report)
    {
        *report = juce::String (written) + (written == 1 ? " track, " : " tracks, ") + juce::String (totalNotes) + " notes";
        if (o.chordTrack && ! ChordTrack::getEvents (edit).empty()) *report << ", plus the chords";
        if (! left.isEmpty()) *report << ". Left out (muted): " << left.joinIntoString (", ");
    }
    return written;
}

bool exportClip (te::MidiClip& mc, const juce::File& file)
{
    auto& edit = mc.edit;
    const auto conv = songConverter (edit);
    Collected c;
    collect (mc, c);
    const auto start = mc.getStartBeat().inBeats();
    for (auto& n : c.notes) n.start -= start;
    for (auto& cc : c.controllers) cc.beat -= start;
    Converter local;              // the clip on its own, from its first beat
    for (auto& p : conv.pieces) if (p.beat >= start - eps) local.addAtBeat (p.beat - start, p.den);
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    juce::MidiMessageSequence meta;
    meta.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / juce::jmax (1.0, TempoMap::bpmAt (edit, start)))), 0.0);
    const auto [num, den] = TempoMap::sigAt (edit, start);
    meta.addEvent (juce::MidiMessage::timeSignatureMetaEvent (num, den), 0.0);
    mf.addTrack (meta);
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, mc.getName()), 0.0);
    writeEvents (seq, c, mc.isRhythm() ? 10 : 1, local);
    mf.addTrack (seq);
    file.deleteFile();
    juce::FileOutputStream out (file);
    return out.openedOk() && mf.writeTo (out, 1);
}
}

//==============================================================================
//  The import window
namespace MidiFiles
{
namespace
{
    class ImportPanel final : public juce::Component
    {
    public:
        ImportPanel (StudioEngine& e, Contents c, double playhead,
                     std::function<void (double)> st, std::function<void (int, int)> ss, std::function<void (const juce::String&)> sk,
                     std::function<void (const ImportResult&)> d)
            : engine (e), contents (std::move (c)), playheadBeat (playhead), songTempo (std::move (st)), songSig (std::move (ss)),
              songKey (std::move (sk)), done (std::move (d))
        {
            choices = instrumentChoices();
            title.setText ("Choose the parts to bring in and a sound for each", juce::dontSendNotification);
            title.setFont (studioFont (15.0f, true));
            addAndMakeVisible (title);

            for (auto& p : contents.parts)
            {
                auto row = std::make_unique<Row>();
                row->use.setButtonText (p.name);
                row->use.setToggleState (true, juce::dontSendNotification);
                const auto range = p.drums ? juce::String ("drum kit") : Theory::noteName (p.lowest % 12, true) + juce::String (p.lowest / 12 - 1)
                                                                          + " to " + Theory::noteName (p.highest % 12, true) + juce::String (p.highest / 12 - 1);
                row->info.setText (juce::String ((int) p.notes.size()) + " notes, " + range, juce::dontSendNotification);
                row->info.setColour (juce::Label::textColourId, StudioColours::textDim);
                row->info.setFont (studioFont (12.0f));
                int sel = 0;
                for (size_t i = 0; i < choices.size(); ++i)
                {
                    row->sound.addItem (choices[i].second, (int) i + 1);
                    if (choices[i].first == p.instrumentId) sel = (int) i + 1;
                }
                if (sel == 0) { row->sound.addItem (p.instrumentId, 999); sel = 999; }
                row->sound.setSelectedId (sel, juce::dontSendNotification);
                list.addAndMakeVisible (row->use);
                list.addAndMakeVisible (row->info);
                list.addAndMakeVisible (row->sound);
                rows.push_back (std::move (row));
            }
            viewport.setViewedComponent (&list, false);
            viewport.setScrollBarsShown (true, false);
            addAndMakeVisible (viewport);

            // The file's tempo and time signature
            juce::String tempoText = TempoMap::bpmText (contents.tempos.empty() ? 120.0 : contents.tempos.front().second) + " BPM";
            if (! contents.sigs.empty()) tempoText << ", " << std::get<1> (contents.sigs.front()) << "/" << std::get<2> (contents.sigs.front());
            if (contents.tempos.size() > 1) tempoText << ", " << (int) contents.tempos.size() - 1 << " tempo changes";
            if (contents.sigs.size() > 1) tempoText << ", " << (int) contents.sigs.size() - 1 << " time-signature changes";
            useTempo.setButtonText ("Use the file's tempo and time signature (" + tempoText + ")");
            auto* ed = engine.getEdit();
            const bool songIsEmpty = ed != nullptr && [ed]
            {
                for (auto* t : te::getAudioTracks (*ed)) if (! t->getClips().isEmpty()) return false;
                return true;
            }();
            useTempo.setToggleState (songIsEmpty, juce::dontSendNotification);
            useTempo.onClick = [this] { updateEnabled(); };
            addAndMakeVisible (useTempo);

            useKey.setButtonText (contents.hasKey ? "Set the song's key to " + contents.keyText() + " (from the file)" : juce::String ("The file does not say its key"));
            useKey.setToggleState (contents.hasKey && songIsEmpty, juce::dontSendNotification);
            useKey.setEnabled (contents.hasKey);
            addAndMakeVisible (useKey);

            markers.setButtonText (contents.markers.empty() ? juce::String ("The file has no markers")
                                                            : "Make sections from the file's " + juce::String ((int) contents.markers.size()) + " markers (Verse, Chorus...)");
            markers.setToggleState (! contents.markers.empty(), juce::dontSendNotification);
            markers.setEnabled (! contents.markers.empty());
            addAndMakeVisible (markers);

            where.addItem ("Put it at bar 1", 1);
            const auto bar = ed != nullptr ? TempoMap::barIndexAt (*ed, playheadBeat) + 1 : 1;
            where.addItem ("Put it at the playhead (bar " + juce::String (bar) + ")", 2);
            where.setSelectedId (1, juce::dontSendNotification);
            addAndMakeVisible (where);

            importButton.setButtonText ("Import");
            importButton.onClick = [this] { run(); };
            cancelButton.setButtonText ("Cancel");
            cancelButton.onClick = [this] { close(); };
            addAndMakeVisible (importButton);
            addAndMakeVisible (cancelButton);
            updateEnabled();
            setSize (660, juce::jmin (620, 250 + (int) rows.size() * 34));
        }

        void paint (juce::Graphics& g) override { g.fillAll (StudioColours::background); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16);
            title.setBounds (r.removeFromTop (26));
            r.removeFromTop (6);
            auto buttons = r.removeFromBottom (36);
            cancelButton.setBounds (buttons.removeFromRight (110));
            buttons.removeFromRight (8);
            importButton.setBounds (buttons.removeFromRight (130));
            r.removeFromBottom (10);
            where.setBounds (r.removeFromBottom (30).removeFromLeft (300));
            r.removeFromBottom (4);
            markers.setBounds (r.removeFromBottom (26));
            useKey.setBounds (r.removeFromBottom (26));
            useTempo.setBounds (r.removeFromBottom (26));
            r.removeFromBottom (8);
            viewport.setBounds (r);
            const int w = r.getWidth() - viewport.getScrollBarThickness() - 2;
            list.setSize (w, (int) rows.size() * 34);
            int y = 0;
            for (auto& row : rows)
            {
                auto line = juce::Rectangle<int> (0, y, w, 34).reduced (0, 3);
                row->sound.setBounds (line.removeFromRight (230));
                line.removeFromRight (8);
                row->use.setBounds (line.removeFromLeft (juce::jmin (220, line.getWidth() / 2)));
                row->info.setBounds (line);
                y += 34;
            }
        }

    private:
        struct Row { juce::ToggleButton use; juce::Label info; juce::ComboBox sound; };

        void updateEnabled()
        {
            where.setEnabled (! useTempo.getToggleState());
            if (useTempo.getToggleState()) where.setSelectedId (1, juce::dontSendNotification);
        }

        void run()
        {
            ImportOptions o;
            o.useTempo = useTempo.getToggleState();
            o.useKey = useKey.getToggleState();
            o.sectionsFromMarkers = markers.getToggleState();
            o.atBeat = where.getSelectedId() == 2 ? playheadBeat : 0.0;
            bool any = false;
            for (size_t i = 0; i < rows.size(); ++i)
            {
                o.include.push_back (rows[i]->use.getToggleState());
                any = any || rows[i]->use.getToggleState();
                const auto id = rows[i]->sound.getSelectedId();
                o.instruments.push_back (id >= 1 && id <= (int) choices.size() ? choices[(size_t) id - 1].first : contents.parts[i].instrumentId);
            }
            if (! any) return;
            const auto result = import (engine, contents, o, songTempo, songSig, songKey);
            auto cb = done;
            close();
            if (cb) cb (result);
        }

        void close()
        {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
        }

        StudioEngine& engine;
        Contents contents;
        double playheadBeat;
        std::function<void (double)> songTempo;
        std::function<void (int, int)> songSig;
        std::function<void (const juce::String&)> songKey;
        std::function<void (const ImportResult&)> done;
        std::vector<std::pair<juce::String, juce::String>> choices;
        std::vector<std::unique_ptr<Row>> rows;
        juce::Label title;
        juce::Viewport viewport;
        juce::Component list;
        juce::ToggleButton useTempo, useKey, markers;
        juce::ComboBox where;
        juce::TextButton importButton, cancelButton;
    };
}

void showImportWindow (StudioEngine& engine, const juce::File& file, double playheadBeat,
                       std::function<void (double)> songTempo, std::function<void (int, int)> songSig,
                       std::function<void (const juce::String&)> songKey, std::function<void (const ImportResult&)> done)
{
    auto contents = read (file);
    if (! contents.valid)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions{}.withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle ("Import MIDI file").withMessage (contents.error).withButton ("OK", 0), [] (int) {});
        return;
    }
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new ImportPanel (engine, std::move (contents), playheadBeat, std::move (songTempo), std::move (songSig), std::move (songKey), std::move (done)));
    o.dialogTitle = "Import MIDI file: " + file.getFileName();
    o.dialogBackgroundColour = StudioColours::background;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}
}
