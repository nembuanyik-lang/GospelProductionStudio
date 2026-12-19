#include "Psalmist.h"
#include "StudioEngine.h"
#include "ChordTrack.h"
#include "WavFiles.h"
#include "Backing.h"
#include "KeyChanges.h"
#include "Markers.h"
#include "TempoMap.h"
#include "MasterPlugin.h"
#include "Mixing.h"
#include "Release.h"
#include <regex>
#include <array>

namespace Psalmist
{
    namespace
    {
        const char* const linkFileName = "psalmist.json";

        const char* const keyNames[] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

        juce::var parseJson (const juce::String& text)
        {
            juce::var v;
            return juce::JSON::parse (text, v).wasOk() ? v : juce::var();
        }

        juce::String str (const juce::var& v)
        {
            return v.isVoid() || v.isUndefined() ? juce::String() : v.toString();
        }

        double num (const juce::var& v, double fallback = 0.0)
        {
            if (v.isInt() || v.isInt64() || v.isDouble()) return (double) v;
            if (v.isString() && v.toString().trim().containsOnly ("0123456789.")) return v.toString().getDoubleValue();
            return fallback;
        }

        bool validId (const juce::String& id)
        {
            return id.isNotEmpty() && id.length() <= 64 && id.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-");
        }

        juce::String newPsalmistId()
        {
            // Psalmist ids: letters, digits, _ and -, up to 64 characters
            return "gps" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()).paddedLeft ('0', 16);
        }

        juce::var cloneVar (const juce::var& v)
        {
            return parseJson (juce::JSON::toString (v, true));
        }

        juce::var readLink (const juce::File& songFolder)
        {
            const auto f = songFolder.getChildFile (linkFileName);
            return f.existsAsFile() ? parseJson (f.loadFileAsString()) : juce::var();
        }

        void writeLink (const juce::File& songFolder, const juce::var& link)
        {
            songFolder.getChildFile (linkFileName).replaceWithText (juce::JSON::toString (link));
        }

        //======================================================================
        //  Section labels ("Verse 1", "[Chorus]", "Pre-Chorus:")
        //======================================================================
        bool isLabel (const juce::String& line)
        {
            static const std::regex re (R"(^\s*(\[[^\]]{1,40}\]|\(?(verse|chorus|pre-?chorus|bridge|intro|outro|refrain|tag|vamp|ending|interlude|coda|hook)\b[^\n]{0,20}?\)?:?)\s*$)",
                                        std::regex::icase);
            const auto s = line.toStdString();
            if (! std::regex_match (s, re))
                return false;
            const auto inner = line.trim().trimCharactersAtStart ("[").trimCharactersAtEnd ("]");
            Theory::Chord c;
            return ! parseChord (inner, 0, c);          // "[G]" on its own line is a chord, not a label
        }

        juce::String typeForLabel (juce::String label)
        {
            label = label.toLowerCase();
            if (label.contains ("pre") && label.contains ("chorus")) return "Pre-Chorus";
            if (label.contains ("chorus") || label.contains ("refrain") || label.contains ("hook")) return "Chorus";
            if (label.contains ("verse"))     return "Verse";
            if (label.contains ("bridge"))    return "Bridge";
            if (label.contains ("intro"))     return "Intro";
            if (label.contains ("outro") || label.contains ("ending") || label.contains ("coda")) return "Outro";
            if (label.contains ("vamp"))      return "Vamp";
            if (label.contains ("tag"))       return "Tag";
            if (label.contains ("interlude") || label.contains ("instrumental")) return "Interlude";
            if (label.contains ("spoken") || label.contains ("recitation") || label.contains ("exhortation")) return "Spoken";
            return "Verse";
        }

        juce::String stripChords (const juce::String& line)
        {
            juce::String out;
            bool inside = false;
            for (auto c : line)
            {
                if (c == '[') { inside = true; continue; }
                if (c == ']') { inside = false; continue; }
                if (! inside) out << juce::String::charToString (c);
            }
            while (out.contains ("  ")) out = out.replace ("  ", " ");
            return out.trim();
        }

        // Lyrics into sections: labels start a section; unlabelled stanzas become verses
        std::vector<SongSection> sectionsFromLyrics (const juce::String& text)
        {
            std::vector<SongSection> out;
            SongSection* current = nullptr;
            bool blankSince = false;
            for (auto line : juce::StringArray::fromLines (text.replace ("\r", "")))
            {
                line = line.trimEnd();
                if (line.trim().isEmpty()) { blankSince = true; continue; }
                if (isLabel (line))
                {
                    out.push_back ({ typeForLabel (line), {}, 0 });
                    current = &out.back();
                    blankSince = false;
                    continue;
                }
                if (current == nullptr)
                {
                    out.push_back ({ "Verse", {}, 0 });
                    current = &out.back();
                }
                else if (blankSince && current->lyrics.isNotEmpty())
                {
                    // A new stanza with no label: another part of the same kind (a second verse)
                    out.push_back ({ current->type, {}, 0 });
                    current = &out.back();
                }
                blankSince = false;
                current->lyrics << (current->lyrics.isEmpty() ? "" : "\n") << stripChords (line);
            }
            return out;
        }

        juce::String keyName (int pc, bool minor)
        {
            return juce::String (keyNames[((pc % 12) + 12) % 12]) + (minor ? " minor" : " major");
        }
    }

    //==========================================================================
    //  Keys and chord names
    //==========================================================================
    namespace
    {
        bool readRoot (const juce::String& s, int& pos, int& pc)
        {
            if (s.isEmpty()) return false;
            static const int letters[] = { 9, 11, 0, 2, 4, 5, 7 };      // A B C D E F G
            const auto c = s[0];
            if (c < 'A' || c > 'G') return false;
            pc = letters[c - 'A'];
            pos = 1;
            while (pos < s.length())
            {
                const auto a = s[pos];
                if (a == '#' || a == 0x266F) { ++pc; ++pos; }
                else if (a == 'b' || a == 0x266D) { --pc; ++pos; }
                else break;
            }
            pc = ((pc % 12) + 12) % 12;
            return true;
        }
    }

    bool parseKey (const juce::String& textIn, int& pitchClass, bool& minor)
    {
        auto text = textIn.trim();
        if (text.isEmpty()) return false;
        int pos = 0, pc = 0;
        if (! readRoot (text, pos, pc)) return false;
        const auto rest = text.substring (pos).trim().toLowerCase();
        if (rest.isEmpty() || rest == "maj" || rest == "major") { minor = false; }
        else if (rest == "m" || rest == "min" || rest == "minor" || rest == "-") { minor = true; }
        else return false;
        pitchClass = pc;
        return true;
    }

    bool parseChord (const juce::String& nameIn, int tonic, Theory::Chord& out)
    {
        auto name = nameIn.trim().trimCharactersAtStart ("(").trimCharactersAtEnd (")").trim();
        if (name.isEmpty() || name.length() > 16) return false;

        int pos = 0, rootPc = 0;
        if (! readRoot (name, pos, rootPc)) return false;
        auto rest = name.substring (pos);

        // Slash bass: "/F#" (but "6/9" is a chord, not a bass note)
        int bassPc = -1;
        const auto slash = rest.lastIndexOfChar ('/');
        if (slash >= 0)
        {
            const auto after = rest.substring (slash + 1).trim();
            int bp = 0, b = 0;
            if (readRoot (after, bp, b) && bp == after.length())
            {
                bassPc = b;
                rest = rest.substring (0, slash);
            }
        }

        auto q = rest.removeCharacters (" ()").replace (juce::String::fromUTF8 ("\xe2\x99\xaf"), "#").replace (juce::String::fromUTF8 ("\xe2\x99\xad"), "b")
                     .replace (juce::String::fromUTF8 ("\xce\x94"), "maj").replace (juce::String::fromUTF8 ("\xc3\xb8"), "m7b5")
                     .replace (juce::String::fromUTF8 ("\xc2\xb0"), "dim");
        if (q.startsWith ("M7") || q.startsWith ("M9")) q = "maj" + q.substring (1);
        if (q.startsWith ("ma") && ! q.startsWith ("maj")) q = "maj" + q.substring (2);
        if (q.startsWith ("min")) q = "m" + q.substring (3);
        if (q.startsWith ("-")) q = "m" + q.substring (1);
        if (q.startsWith ("mM7") || q.startsWith ("mmaj7") || q.startsWith ("minmaj7")) q = "mmaj7";

        struct Alias { const char* from; const char* to; };
        static const Alias aliases[] = {
            { "", "" }, { "maj", "" }, { "M", "" }, { "m", "m" }, { "dim", "dim" }, { "o", "dim" }, { "aug", "aug" }, { "+", "aug" },
            { "sus", "sus4" }, { "sus4", "sus4" }, { "sus2", "sus2" }, { "2", "add9" }, { "add2", "add9" }, { "add9", "add9" }, { "madd9", "madd9" },
            { "madd2", "madd9" }, { "m2", "madd9" }, { "6", "6" }, { "m6", "m6" }, { "69", "69" }, { "6/9", "69" }, { "m69", "m69" }, { "m6/9", "m69" },
            { "maj7", "maj7" }, { "maj9", "maj9" }, { "maj13", "maj13" }, { "maj7#11", "maj7#11" }, { "m7", "m7" }, { "m9", "m9" }, { "m11", "m11" },
            { "mmaj7", "mmaj7" }, { "7", "7" }, { "9", "9" }, { "13", "13" }, { "11", "9sus4" }, { "7sus4", "7sus4" }, { "7sus", "7sus4" },
            { "9sus4", "9sus4" }, { "9sus", "9sus4" }, { "13sus", "13sus" }, { "13sus4", "13sus" }, { "7b9", "7b9" }, { "7#9", "7#9" },
            { "7#5", "7#5" }, { "7+5", "7#5" }, { "aug7", "7#5" }, { "+7", "7#5" }, { "13b9", "13b9" }, { "7alt", "7alt" }, { "alt", "7alt" },
            { "dim7", "dim7" }, { "o7", "dim7" }, { "m7b5", "m7b5" }, { "m7-5", "m7b5" }, { "maj7#5", "maj7" }, { "add4", "" }, { "add11", "" },
            { "5", "" }, { "m7b9", "m7" }, { "7b5", "7" }, { "9b5", "9" }, { "m13", "m11" }, { "maj6", "6" }, { "dim9", "dim7" },
        };
        juce::String quality;
        bool found = false;
        for (auto& a : aliases)
            if (q == a.from) { quality = a.to; found = true; break; }

        if (! found)
        {
            // Close enough: keep the family of the chord
            if (q.startsWith ("maj")) quality = "maj7";
            else if (q.startsWith ("m") && (q.length() == 1 || juce::CharacterFunctions::isDigit (q[1]) || q.substring (1).startsWith ("add") || q.substring (1).startsWith ("b")))
                quality = q.containsAnyOf ("79") || q.contains ("11") || q.contains ("13") ? "m7" : "m";
            else if (q.startsWith ("dim")) quality = "dim";
            else if (q.startsWith ("sus")) quality = "sus4";
            else if (q.startsWith ("7") || q.startsWith ("9") || q.startsWith ("13")) quality = "7";
            else return false;          // a word in brackets, not a chord
        }

        out = {};
        out.root = ((rootPc - tonic) % 12 + 12) % 12;
        out.quality = quality;
        out.bass = bassPc < 0 ? -1 : ((bassPc - tonic) % 12 + 12) % 12;
        out.sharp = name.containsChar ('#');
        return true;
    }

    //==========================================================================
    //  Reading
    //==========================================================================
    namespace
    {
        juce::String studioIdFor (const SongLibrary& library, const juce::String& psalmistId)
        {
            for (auto& s : library.getSongs())
            {
                const auto link = readLink (library.getSongFolder (s.id));
                if (link.isObject() && str (link["psalmistId"]) == psalmistId)
                    return s.id;
            }
            return {};
        }

        bool hasMelodyNotes (const juce::var& mel)
        {
            if (auto* notes = mel["notes"].getArray())
                for (auto& n : *notes)
                    if (n.isArray() && n.size() >= 2 && ! n[0].isVoid() && ! n[0].isUndefined() && (n[0].isInt() || n[0].isDouble())) return true;
            return false;
        }

        bool hasChartChords (const juce::var& song)
        {
            const auto& mel = song["melody"];
            if (mel.isObject() && ((mel["chart"].isArray() && mel["chart"].size() > 0) || (mel["chords"].isArray() && mel["chords"].size() > 0)))
                return true;
            Theory::Chord c;
            const auto chart = str (song["chordChart"]);
            for (int i = chart.indexOfChar ('['); i >= 0; i = chart.indexOfChar (i + 1, '['))
            {
                const auto end = chart.indexOfChar (i, ']');
                if (end > i && parseChord (chart.substring (i + 1, end), 0, c)) return true;
            }
            return false;
        }
    }

    std::unique_ptr<Package> read (const juce::File& file, const SongLibrary& library)
    {
        auto p = std::make_unique<Package>();
        p->file = file;

        juce::var data, manifest, readings;
        if (file.hasFileExtension (".zip"))
        {
            p->zip = std::make_unique<juce::ZipFile> (file);
            auto text = [&p] (const juce::String& name) -> juce::String
            {
                const auto index = p->zip->getIndexOfFileName (name);
                if (index < 0) return {};
                std::unique_ptr<juce::InputStream> in (p->zip->createStreamForEntry (index));
                return in != nullptr ? in->readEntireStreamAsString() : juce::String();
            };
            data = parseJson (text ("psalmist-backup.json"));
            manifest = parseJson (text ("recordings/index.json"));
            readings = parseJson (text ("chord-readings.json"));          // Psalmist v187 (1.41)
            p->kind = "full backup";
            if (! data.isObject())
            {
                p->error = "This zip is not a Psalmist backup. In Psalmist, use Backup & Restore, \"Save full backup\".";
                return p;
            }
        }
        else
        {
            data = parseJson (file.loadFileAsString());
            p->kind = data.isObject() && str (data["type"]) == "psalmist-setlist" ? "setlist" : "backup";
        }

        if (! readings.isArray() && data.isObject())
            for (auto* name : { "chordReadings", "chord-readings" })
                if (data[name].isArray()) readings = data[name];
        juce::var songs = data.isArray() ? data : data["songs"];
        if (! songs.isArray())
        {
            p->error = "This file is not a Psalmist backup or setlist.";
            return p;
        }

        for (auto& raw : *songs.getArray())
        {
            if (! raw.isObject()) continue;
            IncomingSong s;
            s.raw = raw;
            s.id = str (raw["id"]);
            s.title = str (raw["title"]).trim();
            if (! validId (s.id) || s.title.isEmpty()) continue;
            s.studioId = studioIdFor (library, s.id);

            if (manifest.isObject())
            {
                if (auto* memos = manifest["memos"].getArray())
                    for (auto& m : *memos)
                        if (str (m["songId"]) == s.id && str (m["file"]).isNotEmpty())
                            s.recordings.push_back ({ str (m["name"]), str (m["file"]), str (m["type"]), num (m["seconds"]), (juce::int64) num (m["createdAt"]) });
                if (auto* audio = manifest["audio"].getArray())
                    for (auto& a : *audio)
                        if (str (a["id"]) == s.id && str (a["file"]).isNotEmpty())
                        {
                            s.recordings.push_back ({ str (a["filename"]).upToLastOccurrenceOf (".", false, false), str (a["file"]), str (a["type"]), 0.0, (juce::int64) num (a["addedAt"]) });
                            s.readingAudio = str (a["file"]);          // the song's own recording: the reading's times are in it
                        }
            }
            if (auto* list = readings.getArray())
                for (auto& r : *list)
                    if (str (r["songId"]) == s.id && r["summary"].isObject() && parseReading (r["summary"]).valid)
                        s.reading = r["summary"];
            s.hasChart = hasChartChords (raw);

            const auto plan = planFor (raw);
            juce::StringArray parts;
            parts.add (plan.song.key);
            parts.add (juce::String (plan.song.tempo) + " BPM");
            if (! plan.chords.empty()) parts.add (juce::String ((int) plan.chords.size()) + " chords");
            if (! plan.melody.empty()) parts.add ("melody");
            if (! s.recordings.empty()) parts.add (juce::String ((int) s.recordings.size()) + (s.recordings.size() == 1 ? " recording" : " recordings"));
            if (! s.reading.isVoid()) parts.add ("Key & Chords reading");
            s.summary = parts.joinIntoString (juce::String::fromUTF8 (" \xc2\xb7 "));
            p->songs.push_back (std::move (s));
        }

        if (p->songs.empty())
            p->error = "There are no songs in this file.";
        return p;
    }

    //==========================================================================
    //  What a Psalmist song becomes
    //==========================================================================
    Plan planFor (const juce::var& ps)
    {
        Plan plan;
        auto& song = plan.song;
        const auto& mel = ps["melody"];
        const bool hasMelody = mel.isObject() && (hasMelodyNotes (mel) || (mel["chart"].isArray() && mel["chart"].size() > 0)
                                                  || (mel["chords"].isArray() && mel["chords"].size() > 0));

        // Key: the song's key, else the Melody Writer's
        int tonic = 0; bool minor = false;
        if (! parseKey (str (ps["songKey"]), tonic, minor) && hasMelody && mel["key"].isObject())
        {
            tonic = ((int) num (mel["key"]["pc"]) % 12 + 12) % 12;
            minor = (bool) mel["key"]["minor"];
        }
        song.title = str (ps["title"]).trim().substring (0, 200);
        song.key = keyName (tonic, minor);

        const int meter = hasMelody ? (int) num (mel["meter"], 4) : 4;
        const int barEighths = meter == 3 || meter == 6 ? 6 : 8;
        song.timeSignature = meter == 3 ? "3/4" : meter == 6 ? "6/8" : "4/4";
        plan.beatsPerBar = barEighths / 2.0;
        if (hasMelody && num (mel["bpm"]) > 0)
            song.tempo = juce::roundToInt (num (mel["bpm"]) * 2.0 / (meter == 6 ? 3.0 : 2.0));
        else
            song.tempo = juce::jlimit (30, 260, juce::roundToInt (num (ps["bpm"], 72.0)));

        // Theme, scripture, notes
        song.theme = [&ps]
        {
            if (auto* themes = ps["themes"].getArray())
                for (auto& t : *themes)
                    for (auto& known : Song::themes())
                        if (known.equalsIgnoreCase (str (t).trim())) return known;
            for (auto& known : Song::themes())
                if (known.equalsIgnoreCase (str (ps["category"]).trim())) return known;
            return juce::String ("Worship");
        }();
        juce::StringArray scriptures;
        if (auto* list = ps["scriptures"].getArray())
            for (auto& s : *list) if (str (s).trim().isNotEmpty()) scriptures.add (str (s).trim());
        song.scripture = scriptures.joinIntoString ("; ");

        juce::StringArray notes;
        notes.add ("From Psalmist.");
        if (str (ps["author"]).isNotEmpty()) notes.add ("Author: " + str (ps["author"]) + ".");
        const auto& story = ps["story"];
        if (story.isObject())
        {
            juce::StringArray when;
            if (str (story["when"]).isNotEmpty()) when.add (str (story["when"]));
            if (str (story["where"]).isNotEmpty()) when.add (str (story["where"]));
            if (! when.isEmpty()) notes.add ("Received: " + when.joinIntoString (", ") + ".");
            if (str (story["note"]).isNotEmpty()) notes.add (str (story["note"]));
            if (song.scripture.isEmpty() && str (story["scripture"]).isNotEmpty()) song.scripture = str (story["scripture"]);
        }
        song.notes = notes.joinIntoString (" ");
        const auto created = (juce::int64) num (ps["createdAt"]);
        if (created > 0)
            song.dateReceived = juce::Time (created).formatted ("%Y-%m-%d");

        const auto lyrics = str (ps["lyrics"]);
        const auto chart = str (ps["chordChart"]);

        if (hasMelody)
        {
            // ---- The Melody Writer: notes and chords placed exactly, in eighth notes ----
            plan.chordsFrom = "melody";
            double totalEighths = 0.0;
            if (auto* ns = mel["notes"].getArray())
                for (auto& n : *ns)
                {
                    if (! n.isArray() || n.size() < 2) continue;
                    const auto len = num (n[1]);
                    if (len <= 0) continue;
                    if (n[0].isInt() || n[0].isDouble())
                    {
                        const int pitch = juce::jlimit (24, 108, (int) num (n[0]));
                        plan.melody.push_back ({ totalEighths / 2.0, len / 2.0, pitch });
                    }
                    totalEighths += len;
                }

            struct C { double at, len; juce::String name; };
            std::vector<C> list;
            if (auto* ch = mel["chart"].getArray(); ch != nullptr && ! ch->isEmpty())
            {
                for (auto& c : *ch)
                    if (c.isArray() && c.size() >= 3) list.push_back ({ num (c[0]), num (c[1]), str (c[2]) });
            }
            else if (auto* old = mel["chords"].getArray())
            {
                std::vector<std::array<double, 2>> pos;
                std::vector<juce::String> names;
                for (auto& c : *old)
                    if (c.isArray() && c.size() >= 3) { pos.push_back ({ num (c[0]), num (c[1]) }); names.push_back (str (c[2])); }
                std::vector<size_t> order (pos.size());
                for (size_t i = 0; i < order.size(); ++i) order[i] = i;
                std::sort (order.begin(), order.end(), [&pos] (size_t a, size_t b) { return pos[a][0] * 2 + pos[a][1] < pos[b][0] * 2 + pos[b][1]; });
                const double half = barEighths / 2.0;
                for (size_t k = 0; k < order.size(); ++k)
                {
                    const auto i = order[k];
                    const auto at = pos[i][0] * barEighths + pos[i][1] * half;
                    const auto end = k + 1 < order.size() ? pos[order[k + 1]][0] * barEighths + pos[order[k + 1]][1] * half
                                                          : std::max (at + half, std::ceil (totalEighths / barEighths) * barEighths);
                    list.push_back ({ at, end - at, names[i] });
                }
            }
            for (auto& c : list)
            {
                Theory::Chord chord;
                if (c.len > 0 && parseChord (c.name, tonic, chord))
                    plan.chords.push_back ({ c.at / 2.0, { chord, c.len / 2.0 } });
            }

            // Sections: the Melody Writer's section marks (bar -> name), with the lyrics of each kind in order
            const auto lyricSections = sectionsFromLyrics (lyrics.isNotEmpty() ? lyrics : chart);
            double endEighths = totalEighths;
            for (auto& c : list) endEighths = std::max (endEighths, c.at + c.len);
            const int totalBars = juce::jmax (1, (int) std::ceil (endEighths / barEighths));
            std::vector<std::pair<int, juce::String>> marks;
            if (auto* obj = mel["sections"].getDynamicObject())
                for (auto& prop : obj->getProperties())
                    marks.push_back ({ prop.name.toString().getIntValue(), prop.value.toString() });
            std::sort (marks.begin(), marks.end());
            if (! marks.empty())
            {
                std::vector<bool> used (lyricSections.size(), false);
                for (size_t i = 0; i < marks.size(); ++i)
                {
                    const int from = marks[i].first, to = i + 1 < marks.size() ? marks[i + 1].first : totalBars;
                    if (to <= from) continue;
                    SongSection s { typeForLabel (marks[i].second), {}, to - from };
                    for (size_t k = 0; k < lyricSections.size(); ++k)
                        if (! used[k] && lyricSections[k].type == s.type) { s.lyrics = lyricSections[k].lyrics; used[k] = true; break; }
                    song.sections.push_back (s);
                }
                if (marks.front().first > 0)
                    song.sections.insert (song.sections.begin(), { "Intro", {}, marks.front().first });
            }
            else
            {
                song.sections = lyricSections;
            }
        }
        else if (hasChartChords (ps))
        {
            // ---- A chord chart: each line is two bars, chords placed along it by where they sit in the words ----
            plan.chordsFrom = "chart";
            const double lineBeats = 2.0 * plan.beatsPerBar, halfBar = plan.beatsPerBar / 2.0;
            double beat = 0.0;
            SongSection* current = nullptr;
            int linesInSection = 0;
            auto close = [&]
            {
                if (current != nullptr) current->bars = juce::jmax (2, linesInSection * 2);
            };
            for (auto line : juce::StringArray::fromLines (chart.replace ("\r", "")))
            {
                line = line.trimEnd();
                if (line.trim().isEmpty()) continue;
                if (isLabel (line))
                {
                    close();
                    song.sections.push_back ({ typeForLabel (line), {}, 0 });
                    current = &song.sections.back();
                    linesInSection = 0;
                    continue;
                }
                if (current == nullptr)
                {
                    song.sections.push_back ({ "Verse", {}, 0 });
                    current = &song.sections.back();
                    linesInSection = 0;
                }
                // Positions of the chords in the words of this line
                const auto words = stripChords (line);
                const int length = juce::jmax (1, words.length());
                int textPos = 0;
                double lastAt = -1.0;
                for (int i = 0; i < line.length(); ++i)
                {
                    if (line[i] != '[') { ++textPos; continue; }
                    const auto end = line.indexOfChar (i, ']');
                    if (end < 0) break;
                    Theory::Chord chord;
                    if (parseChord (line.substring (i + 1, end), tonic, chord))
                    {
                        auto at = beat + std::floor ((double) juce::jmin (textPos, length - 1) / length * lineBeats / halfBar) * halfBar;
                        if (at <= lastAt) at = lastAt + halfBar;
                        if (at >= beat + lineBeats) at = beat + lineBeats - halfBar;
                        if (! plan.chords.empty() && std::abs (plan.chords.back().first - at) < 1.0e-9)
                            plan.chords.back().second.chord = chord;
                        else
                            plan.chords.push_back ({ at, { chord, 0.0 } });
                        lastAt = at;
                    }
                    i = end;
                }
                current->lyrics << (current->lyrics.isEmpty() ? "" : "\n") << words;
                beat += lineBeats;
                ++linesInSection;
            }
            close();
            // Each chord lasts until the next one
            for (size_t i = 0; i < plan.chords.size(); ++i)
                plan.chords[i].second.beats = (i + 1 < plan.chords.size() ? plan.chords[i + 1].first : beat) - plan.chords[i].first;
            plan.chords.erase (std::remove_if (plan.chords.begin(), plan.chords.end(), [] (auto& c) { return c.second.beats <= 0.0; }), plan.chords.end());
            // Words from the lyrics when the chart had none
            if (lyrics.isNotEmpty())
            {
                const auto fromLyrics = sectionsFromLyrics (lyrics);
                std::vector<bool> used (fromLyrics.size(), false);
                for (auto& s : song.sections)
                    if (s.lyrics.trim().isEmpty())
                        for (size_t k = 0; k < fromLyrics.size(); ++k)
                            if (! used[k] && fromLyrics[k].type == s.type) { s.lyrics = fromLyrics[k].lyrics; used[k] = true; break; }
            }
        }
        else
        {
            song.sections = sectionsFromLyrics (lyrics);
        }

        if (song.sections.empty())
            song.sections = { { "Verse", {}, 0 }, { "Chorus", {}, 0 } };
        song.status = plan.chords.empty() ? "Written" : "Arranged";
        return plan;
    }

    //==========================================================================
    //  Importing
    //==========================================================================
    namespace
    {
        juce::String safeName (juce::String name)
        {
            name = name.removeCharacters ("\\/:*?\"<>|").trim().substring (0, 60);
            return name.isEmpty() ? juce::String ("Recording") : name;
        }
    }

    ImportResult importSong (Package& package, const IncomingSong& incoming, SongLibrary& library, bool useReadingIn)
    {
        ImportResult result;
        auto plan = planFor (incoming.raw);
        const auto reading = parseReading (incoming.reading);
        const bool useReading = useReadingIn && reading.valid;
        if (useReading)
        {
            // The reading is timed to the recording: its tempo, meter and starting key
            int pc = 0; bool minor = false;
            const auto startKey = reading.keys.empty() ? reading.key : reading.keys.front().key;
            if (parseKey (startKey, pc, minor)) plan.song.key = keyName (pc, minor);
            plan.song.tempo = juce::jlimit (30, 260, juce::roundToInt (reading.bpm));
            plan.song.timeSignature = juce::String (reading.meter) + "/4";
            plan.song.status = reading.chords.empty() ? plan.song.status : juce::String ("Arranged");
        }

        Song song;
        if (incoming.studioId.isNotEmpty() && library.find (incoming.studioId) != nullptr)
        {
            song = *library.find (incoming.studioId);
            result.updated = true;
            // The Studio project (chords, band, recordings) stays as it is; the words and details are updated
            const auto sections = song.sections;
            song.title = plan.song.title;
            song.key = plan.song.key;
            song.tempo = plan.song.tempo;
            song.timeSignature = plan.song.timeSignature;
            song.theme = plan.song.theme;
            song.scripture = plan.song.scripture;
            song.sections = plan.song.sections;
            for (size_t i = 0; i < song.sections.size() && i < sections.size(); ++i)
                if (song.sections[i].bars == 0) song.sections[i].bars = sections[i].bars;
        }
        else
        {
            const auto id = library.createSong();
            song = plan.song;
            song.id = id;
            if (song.dateReceived.isEmpty())
                song.dateReceived = juce::Time::getCurrentTime().formatted ("%Y-%m-%d");
            song.created = juce::Time::getCurrentTime();
        }
        song.modified = juce::Time::getCurrentTime();
        library.update (song);
        result.studioId = song.id;

        // The link: which Psalmist song this is, as Psalmist had it, and what the Studio made of it
        const auto folder = library.getSongFolder (song.id);
        auto link = new juce::DynamicObject();
        link->setProperty ("psalmistId", incoming.id);
        link->setProperty ("original", incoming.raw);
        link->setProperty ("importedLyrics", lyricsToPsalmist (song));
        link->setProperty ("importedKey", song.key);
        link->setProperty ("importedTempo", song.tempo);
        link->setProperty ("importedTitle", song.title);
        link->setProperty ("importedScripture", song.scripture);
        link->setProperty ("applied", result.updated);      // a song already in the Studio keeps its chords as they are
        if (useReading)
        {
            link->setProperty ("reading", incoming.reading);
            link->setProperty ("useReading", true);
        }
        writeLink (folder, juce::var (link));
        juce::String readingRecording;

        // Recordings: those Windows can read become WAV files; the longest is the song's voice memo
        if (package.zip != nullptr && ! incoming.recordings.empty())
        {
            const auto dest = folder.getChildFile ("From Psalmist");
            dest.createDirectory();
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            juce::File longest;
            double longestSeconds = 0.0;
            int n = 0;
            for (auto& rec : incoming.recordings)
            {
                ++n;
                const auto index = package.zip->getIndexOfFileName (rec.entry);
                if (index < 0) continue;
                const auto ext = rec.entry.fromLastOccurrenceOf (".", true, false);
                const auto base = safeName (rec.name.isNotEmpty() ? rec.name : "Recording " + juce::String (n));
                auto raw = dest.getNonexistentChildFile (base, ext, false);
                {
                    std::unique_ptr<juce::InputStream> in (package.zip->createStreamForEntry (index));
                    juce::FileOutputStream out (raw);
                    if (in == nullptr || ! out.openedOk()) continue;
                    out.writeFromInputStream (*in, -1);
                }
                bool converted = false;
                juce::File wavMade;
                if (std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (raw)); reader != nullptr && reader->lengthInSamples > 0)
                {
                    const auto wav = dest.getNonexistentChildFile (base, ".wav", false);
                    wavMade = wav;
                    if (auto writer = WavFiles::writer (wav, reader->sampleRate, (int) juce::jmin (2u, reader->numChannels), 16))
                        converted = writer->writeFromAudioReader (*reader, 0, -1);
                    if (converted)
                    {
                        const auto seconds = (double) reader->lengthInSamples / reader->sampleRate;
                        if (seconds > longestSeconds) { longestSeconds = seconds; longest = wav; }
                    }
                    else
                        wav.deleteFile();
                }
                if (converted)
                {
                    raw.deleteFile();
                    ++result.recordingsImported;
                    if (rec.entry == incoming.readingAudio)
                        readingRecording = wavMade.getRelativePathFrom (folder);
                }
                else
                    ++result.recordingsUnreadable;       // kept as it came, for another program to convert
            }
            const auto memo = library.getMemoFile (song.id);
            if (longest.existsAsFile() && ! memo.existsAsFile())
                longest.copyFileTo (memo);
        }
        if (useReading && readingRecording.isNotEmpty())
        {
            auto l = readLink (folder);
            if (auto* o = l.getDynamicObject())
            {
                o->setProperty ("readingRecording", readingRecording.replaceCharacter ('\\', '/'));
                writeLink (folder, l);
            }
        }
        return result;
    }

    //==========================================================================
    //  In the Studio
    //==========================================================================
    Plan loadPending (const juce::File& songFolder)
    {
        const auto link = readLink (songFolder);
        return link.isObject() ? planFor (link["original"]) : Plan();
    }

    bool hasPending (const juce::File& songFolder)
    {
        const auto link = readLink (songFolder);
        return link.isObject() && ! (bool) link["applied"];
    }

    void insertChords (te::Edit& edit, const Plan& plan)
    {
        for (auto& c : plan.chords)
            ChordTrack::insert (edit, { c.second }, c.first);
    }

    void insertMelody (te::AudioTrack& track, const Plan& plan)
    {
        if (plan.melody.empty()) return;
        double end = 0.0;
        for (auto& n : plan.melody) end = std::max (end, n.start + n.length);
        auto& edit = track.edit;
        const auto range = te::TimeRange (te::TimePosition(), edit.tempoSequence.toTime (te::BeatPosition::fromBeats (std::ceil (end / plan.beatsPerBar) * plan.beatsPerBar)));
        if (auto clip = track.insertMIDIClip ("Melody (Psalmist)", range, nullptr))
            for (auto& n : plan.melody)
                clip->getSequence().addNote (n.pitch, te::BeatPosition::fromBeats (n.start), te::BeatDuration::fromBeats (n.length * 0.95), 92, 0, nullptr);
    }

    bool applyPending (StudioEngine& studio, const juce::File& songFolder)
    {
        auto link = readLink (songFolder);
        auto* edit = studio.getEdit();
        if (! link.isObject() || (bool) link["applied"] || edit == nullptr)
            return false;

        const auto plan = planFor (link["original"]);
        const bool emptyChords = ChordTrack::getEvents (*edit).empty();
        const auto reading = (bool) link["useReading"] ? parseReading (link["reading"]) : Reading();
        if (reading.valid)
        {
            // Psalmist's Key & Chords reading (1.41): chords timed to the song's own recording
            int pc = 0; bool minor = false;
            const auto startKey = reading.keys.empty() ? reading.key : reading.keys.front().key;
            Theory::Key key;
            if (parseKey (startKey, pc, minor)) key = Theory::keyFromSong (pc, minor, keyName (pc, minor));
            const auto start = emptyChords ? applyReading (*edit, reading, key) : reading.downbeatSec;
            const auto rec = str (link["readingRecording"]);
            if (rec.isNotEmpty() && songFolder.getChildFile (rec).existsAsFile())
                if (auto* t = studio.addTrack (false, "Psalmist recording", juce::Colour (0xff8fb0e0), nullptr))
                    placeRecording (*t, songFolder.getChildFile (rec), start);
        }
        else if (emptyChords)
            insertChords (*edit, plan);
        if (! plan.melody.empty())
        {
            bool hasMelodyTrack = false;
            for (auto* t : te::getAudioTracks (*edit))
                if (t->getName() == "Melody") hasMelodyTrack = true;
            if (! hasMelodyTrack)
                if (auto* t = studio.addTrack (true, "Melody", juce::Colour (0xff4fb3c8), nullptr, "studioKeys"))
                    insertMelody (*t, plan);
        }
        if (auto* obj = link.getDynamicObject())
            obj->setProperty ("applied", true);
        writeLink (songFolder, link);
        return true;
    }

    //==========================================================================
    //  Sending back
    //==========================================================================
    juce::String keyToPsalmist (const juce::String& studioKey)
    {
        int pc = 0; bool minor = false;
        const auto root = studioKey.upToFirstOccurrenceOf (" ", false, false);
        if (! parseKey (studioKey, pc, minor)) return root;
        return root + (minor ? "m" : "");
    }

    juce::String lyricsToPsalmist (const Song& song)
    {
        std::map<juce::String, int> totals, seen;
        for (auto& s : song.sections) ++totals[s.type];
        static const juce::StringArray understood { "Verse", "Chorus", "Pre-Chorus", "Bridge", "Intro", "Outro", "Tag", "Vamp", "Interlude" };
        juce::StringArray blocks;
        for (auto& s : song.sections)
        {
            const int n = ++seen[s.type];
            auto label = totals[s.type] > 1 ? s.type + " " + juce::String (n) : s.type;
            if (! understood.contains (s.type)) label = "[" + label + "]";
            blocks.add (label + (s.lyrics.trim().isNotEmpty() ? "\n" + s.lyrics.trim() : juce::String()));
        }
        return blocks.joinIntoString ("\n\n");
    }

    juce::File defaultExportFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Gospel Production Studio").getChildFile ("To Psalmist");
    }

    //==========================================================================
    //  Psalmist's Key & Chords reading (1.41)
    //==========================================================================
    Reading parseReading (const juce::var& v)
    {
        Reading r;
        if (! v.isObject()) return r;
        r.bpm = num (v["bpm"]);
        r.meter = juce::jlimit (2, 7, (int) num (v["meter"], 4));
        r.downbeatSec = juce::jmax (0.0, num (v["downbeatSec"]));
        r.key = str (v["key"]);
        if (auto* keys = v["keys"].getArray())
            for (auto& k : *keys)
                if (str (k["key"]).isNotEmpty()) r.keys.push_back ({ juce::jmax (0.0, num (k["beat"])), str (k["key"]) });
        if (auto* chords = v["chords"].getArray())
            for (auto& c : *chords)
            {
                Reading::ChordAt ch { num (c["at"]), num (c["beat"]), num (c["beats"]), str (c["name"]).trim(), (bool) c.getProperty ("mine", false) };
                if (ch.name.isNotEmpty() && ch.beats > 0.0 && ch.beat >= 0.0) r.chords.push_back (ch);
            }
        if (auto* parts = v["parts"].getArray())
            for (auto& p : *parts)
            {
                Reading::Part part { str (p["name"]).trim().substring (0, 40), (bool) p.getProperty ("guessed", false),
                                     juce::jmax (0, (int) num (p["fromBar"])), (int) num (p["bars"]), (int) num (p["barsEach"]),
                                     juce::jlimit (1, 16, (int) num (p["times"], 1)) };
                if (part.name.isNotEmpty()) r.parts.push_back (part);
            }
        std::sort (r.keys.begin(), r.keys.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        std::sort (r.chords.begin(), r.chords.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        int pc = 0; bool minor = false;
        r.valid = r.bpm >= 30.0 && r.bpm <= 300.0 && (! r.chords.empty() || ! r.parts.empty())
                  && (parseKey (r.key, pc, minor) || (! r.keys.empty() && parseKey (r.keys.front().key, pc, minor)));
        return r;
    }

    double applyReading (te::Edit& edit, const Reading& r, const Theory::Key& songKey)
    {
        const double meter = r.meter;

        // ---- Tempo: the reading follows the singer's real beats. One steady tempo when the beats
        //      keep to it (within 60 ms); otherwise the tempo follows the singer bar by bar.
        std::vector<std::pair<double, double>> anchors { { 0.0, r.downbeatSec } };      // (beat, seconds)
        for (auto& c : r.chords)
            if (c.at > 0.0 && c.beat > 0.0) anchors.push_back ({ c.beat, c.at });
        double secPerBeat = 60.0 / r.bpm, start = r.downbeatSec;
        if (anchors.size() >= 3)
        {
            double sb = 0, st = 0, sbb = 0, sbt = 0;
            const auto n = (double) anchors.size();
            for (auto& [b, t] : anchors) { sb += b; st += t; sbb += b * b; sbt += b * t; }
            const auto den = n * sbb - sb * sb;
            if (den > 1.0e-9)
            {
                const auto slope = (n * sbt - sb * st) / den;
                if (slope > 0.15 && slope < 2.5) { secPerBeat = slope; start = (st - slope * sb) / n; }
            }
        }
        double worst = 0.0;
        for (auto& [b, t] : anchors) worst = std::max (worst, std::abs (start + b * secPerBeat - t));
        const bool follow = worst > 0.06 && anchors.size() >= 3;
        if (follow) start = r.downbeatSec;                      // bar 1 is where Psalmist heard it

        auto& ts = edit.tempoSequence;
        if (auto* sig = ts.getTimeSig (0)) sig->setStringTimeSig (juce::String (r.meter) + "/4");
        if (auto* tempo = ts.getTempo (0)) tempo->setBpm (follow ? r.bpm : 60.0 / secPerBeat);
        if (follow)
        {
            // A tempo change at each bar where the singer's pace changed (between two chords that start a bar)
            std::vector<std::pair<double, double>> bars;
            for (auto& a : anchors)
                if (std::abs (std::fmod (a.first, meter)) < 1.0e-6) bars.push_back (a);
            // Each change is worked out from where the song already is, so every bar lands where it was sung
            double current = r.bpm, songTime = 0.0;            // seconds from bar 1 in the Studio
            for (size_t i = 0; i + 1 < bars.size(); ++i)
            {
                const auto db = bars[i + 1].first - bars[i].first;
                const auto target = bars[i + 1].second - r.downbeatSec;
                if (db <= 0.0 || target - songTime <= 0.05) { songTime += db * 60.0 / current; continue; }
                const auto bpm = juce::jlimit (30.0, 300.0, 60.0 * db / (target - songTime));
                if (std::abs (bpm - current) >= 0.2)
                {
                    TempoMap::setTempoChange (edit, bars[i].first, bpm, 0);
                    current = bpm;
                }
                songTime += db * 60.0 / current;
            }
        }

        // ---- Key changes where Psalmist heard one (moving no notes: the chords below are written in them)
        int shiftNow = 0;
        for (size_t i = 1; i < r.keys.size(); ++i)
        {
            int pc = 0; bool minor = false;
            if (! parseKey (r.keys[i].key, pc, minor)) continue;
            auto shift = ((pc - songKey.tonic) % 12 + 12) % 12;
            if (shift > 6) shift -= 12;
            if (shift == shiftNow) continue;
            KeyChanges::add (edit, songKey, r.keys[i].beat, shift - shiftNow, false);
            shiftNow = shift;
        }

        // ---- Chords on the Chord Track, by beat; each written in the key in force there
        for (auto& c : r.chords)
        {
            const auto key = KeyChanges::keyAt (edit, songKey, c.beat);
            Theory::Chord chord;
            if (parseChord (c.name, key.tonic, chord))
                ChordTrack::add (edit, chord, c.beat, c.beats);
        }

        // ---- A marker at each part (and each repeat of it); a name Psalmist only suggested ends with "?"
        for (auto& p : r.parts)
        {
            const int each = p.barsEach > 0 ? p.barsEach : (p.times > 0 && p.bars > 0 ? juce::jmax (1, p.bars / p.times) : p.bars);
            for (int k = 0; k < p.times; ++k)
            {
                if (k > 0 && each <= 0) break;
                const auto name = p.name + (p.times > 1 ? " " + juce::String (k + 1) : juce::String()) + (p.guessed ? "?" : "");
                Markers::add (edit, (p.fromBar + k * each) * meter, name);
            }
        }
        return juce::jmax (0.0, start);
    }

    void placeRecording (te::AudioTrack& track, const juce::File& audio, double startSec)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (audio));
        if (reader == nullptr || reader->sampleRate <= 0) return;
        const auto length = (double) reader->lengthInSamples / reader->sampleRate;
        if (length <= startSec + 0.05) return;
        // The part before the first beat (a breath, a count-in) is left out so bar 1 is the song's first beat
        te::ClipPosition pos { { te::TimePosition(), te::TimePosition::fromSeconds (length - startSec) }, te::TimeDuration::fromSeconds (startSec) };
        track.insertWaveClip ("Psalmist recording", audio, pos, false);
    }

    //==========================================================================
    //  The finished work (1.41)
    //==========================================================================
    namespace
    {
        const char* const finishedFileName = "psalmist-finished.json";

        juce::String keyText (const Theory::Key& k)
        {
            return Theory::noteName (k.tonic, k.flats) + (k.minor ? " minor" : " major");
        }

        // "D", "Em": how Psalmist writes a key
        juce::String shortKey (const juce::String& keyName)
        {
            int pc = 0; bool minor = false;
            if (! parseKey (keyName, pc, minor)) return keyName;
            return keyName.upToFirstOccurrenceOf (" ", false, false) + (minor ? "m" : "");
        }

        bool looksVocal (const juce::String& name)
        {
            const auto n = name.toLowerCase();
            for (auto* w : { "vocal", "voice", "lead", "sing", "choir", "alto", "tenor", "soprano", "harmony", "backing vox", "bgv", "vox", "praise team" })
                if (n.contains (w)) return true;
            return false;
        }
    }

    juce::String chordName (const Theory::Chord& c, const Theory::Key& key)
    {
        const auto rootPc = (key.tonic + c.root) % 12;
        // Sharps in sharp keys or when the chord asks for them, flats otherwise
        const bool flats = key.flats && ! c.sharp;
        auto name = Theory::noteName (rootPc, flats) + c.quality;
        if (c.bass >= 0 && c.bass != c.root)
            name << "/" << Theory::noteName ((key.tonic + c.bass) % 12, flats);
        return name;
    }

    juce::var Finished::toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("beatsPerBar", beatsPerBar);
        juce::Array<juce::var> ch, ks, ss;
        for (auto& c : chords)   { auto* x = new juce::DynamicObject(); x->setProperty ("beat", c.beat); x->setProperty ("beats", c.beats); x->setProperty ("name", c.name); ch.add (juce::var (x)); }
        for (auto& k : keyChanges) { auto* x = new juce::DynamicObject(); x->setProperty ("beat", k.beat); x->setProperty ("key", k.key); ks.add (juce::var (x)); }
        for (auto& s : sections) { auto* x = new juce::DynamicObject(); x->setProperty ("start", s.start); x->setProperty ("end", s.end); x->setProperty ("name", s.name); ss.add (juce::var (x)); }
        o->setProperty ("chords", ch);
        o->setProperty ("keyChanges", ks);
        o->setProperty ("sections", ss);
        o->setProperty ("hasArrangement", hasArrangement);
        o->setProperty ("hasVocals", hasVocals);
        o->setProperty ("mastered", mastered);
        return juce::var (o);
    }

    Finished Finished::fromVar (const juce::var& v)
    {
        Finished f;
        if (! v.isObject()) return f;
        f.valid = true;
        f.beatsPerBar = num (v["beatsPerBar"], 4.0);
        if (auto* a = v["chords"].getArray())     for (auto& c : *a) f.chords.push_back ({ num (c["beat"]), num (c["beats"]), str (c["name"]) });
        if (auto* a = v["keyChanges"].getArray()) for (auto& k : *a) f.keyChanges.push_back ({ num (k["beat"]), str (k["key"]) });
        if (auto* a = v["sections"].getArray())   for (auto& s : *a) f.sections.push_back ({ num (s["start"]), num (s["end"]), str (s["name"]) });
        f.hasArrangement = (bool) v.getProperty ("hasArrangement", false);
        f.hasVocals = (bool) v.getProperty ("hasVocals", false);
        f.mastered = (bool) v.getProperty ("mastered", false);
        return f;
    }

    bool isVocalTrack (te::AudioTrack& t)
    {
        if (Mixing::isReturnTrack (t) || Mixing::isGroupBus (t) || StudioEngine::getInstrumentPlugin (t) != nullptr) return false;
        return t.state.getProperty ("gpsHarmonyPart").toString().isNotEmpty() || looksVocal (t.getName());
    }

    bool isLeadVocal (te::AudioTrack& t)
    {
        if (! isVocalTrack (t) || t.state.getProperty ("gpsHarmonyPart").toString().isNotEmpty()) return false;
        const auto n = t.getName().toLowerCase();
        return n.contains ("lead") || n.contains ("vocal") || n.contains ("voice") || n.contains ("sing") || n == "vox";
    }

    Finished collectFinished (te::Edit& edit, const Song& song)
    {
        Finished f;
        f.valid = true;
        const auto songKey = Theory::keyFromSong (song.getKeyPitchClass(), song.isMinorKey(), song.key);
        if (auto* sig = edit.tempoSequence.getTimeSig (0)) f.beatsPerBar = juce::jmax (1, sig->numerator.get());
        for (auto& e : ChordTrack::getEvents (edit))
            f.chords.push_back ({ e.start, e.length, chordName (e.chord, KeyChanges::keyAt (edit, songKey, e.start)) });
        for (auto& k : KeyChanges::get (edit))
            if (k.beat > 0.0) f.keyChanges.push_back ({ k.beat, keyText (KeyChanges::shifted (songKey, KeyChanges::shiftAt (edit, k.beat + 1.0e-6))) });
        for (auto& s : Backing::getSections (edit))
            f.sections.push_back ({ s.start, s.end, s.name });

        bool hasNotes = false;
        for (auto* t : te::getAudioTracks (edit))
        {
            if (t->getClips().isEmpty()) continue;
            if (StudioEngine::getInstrumentPlugin (*t) != nullptr)
                for (auto* c : t->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c); mc != nullptr && mc->getSequence().getNumNotes() > 0) hasNotes = true;
            if (isVocalTrack (*t))
                for (auto* c : t->getClips())
                    if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) f.hasVocals = true;
        }
        f.hasArrangement = ! f.chords.empty() && hasNotes;
        f.mastered = MasterPlugin::isActive (edit);
        return f;
    }

    void saveFinished (te::Edit& edit, const Song& song, const juce::File& songFolder)
    {
        if (! songFolder.isDirectory()) return;
        const auto text = juce::JSON::toString (collectFinished (edit, song).toVar());
        const auto file = songFolder.getChildFile (finishedFileName);
        if (! file.existsAsFile() || file.loadFileAsString() != text)
            file.replaceWithText (text);
    }

    Finished loadFinished (const juce::File& songFolder)
    {
        const auto f = songFolder.getChildFile (finishedFileName);
        return f.existsAsFile() ? Finished::fromVar (parseJson (f.loadFileAsString())) : Finished();
    }

    //==========================================================================
    //  The chord chart (A2)
    //==========================================================================
    juce::String chordChartFor (const Song& song, const Finished& fin)
    {
        if (! fin.valid || fin.chords.empty()) return {};
        const auto bpb = juce::jmax (1.0, fin.beatsPerBar);
        auto chords = fin.chords;
        std::sort (chords.begin(), chords.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        double songEnd = 0.0;
        for (auto& c : chords) songEnd = std::max (songEnd, c.beat + c.beats);

        // The parts of the song in time: the Sections lane, else the song's sections by their bars, else one part
        struct Part { double start, end; juce::String label; juce::String lyrics; };
        std::vector<Part> parts;
        std::map<juce::String, int> totals, seen;
        for (auto& s : song.sections) ++totals[s.type];
        auto labelOf = [&] (const SongSection& s)
        {
            const int n = ++seen[s.type];
            return totals[s.type] > 1 ? s.type + " " + juce::String (n) : s.type;
        };
        std::vector<bool> used (song.sections.size(), false);
        auto lyricsFor = [&] (const juce::String& name, size_t index, size_t count)
        {
            if (count == song.sections.size() && index < used.size() && ! used[index]) { used[index] = true; return song.sections[index].lyrics; }
            const auto type = name.trim().upToLastOccurrenceOf (" ", false, false).isNotEmpty() && name.trim().getLastCharacters (1).containsOnly ("0123456789")
                                  ? name.trim().upToLastOccurrenceOf (" ", false, false) : name.trim();
            for (size_t k = 0; k < song.sections.size(); ++k)
                if (! used[k] && (song.sections[k].type.equalsIgnoreCase (type) || name.containsIgnoreCase (song.sections[k].type)))
                { used[k] = true; return song.sections[k].lyrics; }
            return juce::String();
        };
        if (! fin.sections.empty())
        {
            for (size_t i = 0; i < fin.sections.size(); ++i)
            {
                auto& s = fin.sections[i];
                parts.push_back ({ s.start, s.end, s.name, lyricsFor (s.name, i, fin.sections.size()) });
            }
        }
        else
        {
            double at = 0.0;
            bool timed = ! song.sections.empty();
            for (auto& s : song.sections) timed = timed && s.bars > 0;
            if (timed)
                for (auto& s : song.sections)
                {
                    parts.push_back ({ at, at + s.bars * bpb, labelOf (s), s.lyrics });
                    at += s.bars * bpb;
                }
            else
            {
                juce::StringArray all;
                for (auto& s : song.sections) if (s.lyrics.trim().isNotEmpty()) all.add (s.lyrics.trim());
                parts.push_back ({ 0.0, songEnd, "Song", all.joinIntoString ("\n") });
            }
        }
        // Chords before the first part or after the last one belong to the nearest part
        if (! parts.empty())
        {
            parts.front().start = std::min (parts.front().start, 0.0);
            parts.back().end = std::max (parts.back().end, songEnd);
        }

        // The key at a beat (the song's key, then each change)
        auto keyAt = [&] (double beat)
        {
            juce::String k = song.key;
            for (auto& c : fin.keyChanges) if (c.beat <= beat + 1.0e-6) k = c.key;
            return k;
        };

        juce::StringArray blocks;
        juce::String lastKey = song.key;
        for (auto& part : parts)
        {
            std::vector<const Finished::ChordAt*> in;
            for (auto& c : chords)
                if (c.beat >= part.start - 1.0e-6 && c.beat < part.end - 1.0e-6) in.push_back (&c);
            // The chord already sounding when the part starts (carried over), shown at its start
            const Finished::ChordAt* carried = nullptr;
            if (in.empty() || in.front()->beat > part.start + 1.0e-6)
                for (auto& c : chords)
                    if (c.beat < part.start && c.beat + c.beats > part.start + 1.0e-6) carried = &c;

            // The label, with the key where it changes inside or at the start of this part
            auto label = part.label.trim();
            juce::String newKey;
            for (auto& kc : fin.keyChanges)
                if (kc.beat >= part.start - 1.0e-6 && kc.beat < part.end - 1.0e-6) newKey = kc.key;
            if (newKey.isNotEmpty() && newKey != lastKey)
            {
                const auto suffix = juce::String::fromUTF8 (" \xc2\xb7 key of ") + shortKey (newKey);
                label = label.substring (0, juce::jmax (1, 40 - suffix.length())).trim() + suffix;
                lastKey = newKey;
            }
            label = label.substring (0, 40);
            juce::String block = "[" + label + "]";

            juce::StringArray lines;
            for (auto l : juce::StringArray::fromLines (part.lyrics.replace ("\r", "")))
                if (l.trim().isNotEmpty()) lines.add (l.trim());
            if (lines.isEmpty() && in.empty() && carried == nullptr && newKey.isEmpty())
                continue;                                      // nothing to show for this part (a silent bar, a count-in)

            auto chordText = [] (const Finished::ChordAt& c) { return "[" + c.name + "]"; };
            if (lines.isEmpty())
            {
                // No words: the chords on their own lines, eight at most per line
                juce::StringArray row;
                if (carried != nullptr) row.add (chordText (*carried));
                for (auto* c : in)
                {
                    row.add (chordText (*c));
                    if (row.size() == 8) { block << "\n" << row.joinIntoString (" "); row.clear(); }
                }
                if (! row.isEmpty()) block << "\n" << row.joinIntoString (" ");
            }
            else
            {
                // Each line has an equal share of the part. When the part is laid out the way a chord chart is
                // (two bars a line), each chord goes before the word where it falls; otherwise at the line's start.
                const auto length = juce::jmax (1.0e-3, part.end - part.start);
                const auto share = length / lines.size();
                const bool exact = std::abs (share - 2.0 * bpb) < 1.0e-3;
                for (int li = 0; li < lines.size(); ++li)
                {
                    const auto ws = part.start + li * share, we = ws + share;
                    std::vector<const Finished::ChordAt*> here;
                    if (li == 0 && carried != nullptr) here.push_back (carried);
                    for (auto* c : in)
                        if (c->beat >= ws - 1.0e-6 && (c->beat < we - 1.0e-6 || li == lines.size() - 1)) here.push_back (c);
                    const auto words = lines[li];
                    if (! exact)
                    {
                        juce::String prefix;
                        for (auto* c : here) prefix << chordText (*c);
                        block << "\n" << prefix << words;
                        continue;
                    }
                    // Word starts in the line
                    std::vector<int> wordStarts;
                    for (int i = 0; i < words.length(); ++i)
                        if (words[i] != ' ' && (i == 0 || words[i - 1] == ' ')) wordStarts.push_back (i);
                    if (wordStarts.empty()) wordStarts.push_back (0);
                    std::map<int, juce::String> at;
                    int lastPos = -1;
                    for (auto* c : here)
                    {
                        const auto frac = juce::jlimit (0.0, 0.999, (std::max (c->beat, ws) - ws) / share);
                        const auto want = (int) std::floor (frac * words.length());
                        int pos = wordStarts.front();
                        for (auto w : wordStarts) if (w <= want) pos = w;
                        if (pos < lastPos) pos = lastPos;          // keep the chords in order
                        at[pos] << chordText (*c);
                        lastPos = pos;
                    }
                    juce::String line;
                    for (int i = 0; i <= words.length(); ++i)
                    {
                        if (auto it = at.find (i); it != at.end()) line << it->second;
                        if (i < words.length()) line << juce::String::charToString (words[i]);
                    }
                    block << "\n" << line;
                }
            }
            blocks.add (block);
        }
        juce::ignoreUnused (keyAt);
        return blocks.joinIntoString ("\n\n");
    }

    //==========================================================================
    //  Sending back (1.41: the finished work, complete)
    //==========================================================================
    std::function<void()> beforeExport;

    juce::String memoId (const juce::String& psalmistSongId, const juce::String& kind, const juce::String& part, juce::int64 exportedAt)
    {
        auto clean = [] (const juce::String& t)
        {
            juce::String out;
            for (auto c : t.toLowerCase())
                out << (juce::CharacterFunctions::isLetterOrDigit (c) && c < 128 ? juce::String::charToString (c) : juce::String ("-"));
            while (out.contains ("--")) out = out.replace ("--", "-");
            return out.trimCharactersAtStart ("-").trimCharactersAtEnd ("-");
        };
        const auto tag = clean (kind + (part.isNotEmpty() ? "-" + part : juce::String()));
        const auto stamp = juce::String (exportedAt);
        auto id = "gps-" + psalmistSongId + "-" + tag + "-" + stamp;
        if (! validId (id))
        {
            const auto hash = juce::String::toHexString ((juce::int64) psalmistSongId.hashCode64()).paddedLeft ('0', 8).substring (0, 8);
            id = "gps-" + hash + "-" + tag.substring (0, juce::jmax (1, 64 - 14 - stamp.length())) + "-" + stamp;
            id = id.substring (0, 64);
        }
        return id;
    }

    juce::var studioDetails (const Song& song, const Finished& fin, bool masterIncluded, juce::int64 exportedAt)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("app", "Gospel Production Studio");
        o->setProperty ("version", JUCE_APPLICATION_VERSION_STRING);
        o->setProperty ("exportedAt", exportedAt);

        const auto& rel = song.release;
        auto field = [&rel] (const char* name) { return rel.isObject() ? str (rel[name]).trim() : juce::String(); };
        juce::Array<juce::var> done;
        if (fin.hasArrangement) done.add ("arrange");
        if (fin.hasVocals) done.add ("record");
        if (masterIncluded && fin.mastered) done.add ("mix");
        const auto cover = field ("coverPath");
        if (cover.isNotEmpty() && juce::File::isAbsolutePath (cover) && juce::File (cover).existsAsFile()
            && field ("artist").isNotEmpty() && field ("songwriters").isNotEmpty())
            done.add ("art");
        o->setProperty ("done", done);

        auto* credits = new juce::DynamicObject();
        for (auto* name : { "artist", "featured", "songwriters", "producer", "engineer", "label" })
            if (field (name).isNotEmpty()) credits->setProperty (name, field (name));
        o->setProperty ("credits", juce::var (credits));

        auto* release = new juce::DynamicObject();
        if (field ("version").isNotEmpty()) release->setProperty ("version", field ("version"));
        release->setProperty ("key", song.key);
        release->setProperty ("tempo", juce::String (song.tempo) + " BPM");
        if (Release::checkDate (field ("releaseDate"))) release->setProperty ("releaseDate", field ("releaseDate"));
        for (auto* name : { "genre", "subGenre", "language", "pLine", "cLine" })
            if (field (name).isNotEmpty()) release->setProperty (name, field (name));
        juce::String clean;
        if (Release::checkIsrc (field ("isrc"), clean)) release->setProperty ("isrc", clean);
        if (Release::checkUpc (field ("upc"), clean)) release->setProperty ("upc", clean);
        o->setProperty ("release", juce::var (release));
        return juce::var (o);
    }

    juce::File newestExport()
    {
        juce::File best;
        for (auto& f : defaultExportFolder().findChildFiles (juce::File::findFiles, false, "*.zip"))
            if (best == juce::File() || f.getLastModificationTime() > best.getLastModificationTime()) best = f;
        return best;
    }

    //==========================================================================
    //  The outbox (1.42)
    //==========================================================================
    namespace
    {
        juce::CriticalSection& outboxLock() { static juce::CriticalSection l; return l; }

        juce::Array<juce::var> readOutbox()
        {
            juce::Array<juce::var> list;
            const auto v = parseJson (outboxIndexFile().loadFileAsString());
            if (auto* a = v.getArray()) list = *a;
            return list;
        }

        void writeOutbox (const juce::Array<juce::var>& list)
        {
            outboxIndexFile().getParentDirectory().createDirectory();
            outboxIndexFile().replaceWithText (juce::JSON::toString (juce::var (list)));
        }
    }

    juce::File outboxIndexFile()
    {
        return defaultExportFolder().getChildFile ("outbox.json");
    }

    juce::String addToOutbox (const juce::File& zip, const juce::String& title)
    {
        const juce::ScopedLock sl (outboxLock());
        auto list = readOutbox();
        // The same file again (a new export of the same song) replaces its old place in the list
        for (int i = list.size(); --i >= 0;)
            if (str (list[i]["file"]) == zip.getFullPathName()) list.remove (i);
        const auto now = (juce::int64) juce::Time::currentTimeMillis();
        auto id = "ob" + juce::String (now);
        for (auto& v : list) if (str (v["id"]) == id) id << "-" << juce::String (list.size());
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", id);
        o->setProperty ("title", title);
        o->setProperty ("file", zip.getFullPathName());
        o->setProperty ("createdAt", now);
        list.add (juce::var (o));
        writeOutbox (list);
        return id;
    }

    std::vector<OutboxItem> outbox()
    {
        const juce::ScopedLock sl (outboxLock());
        std::vector<OutboxItem> out;
        for (auto& v : readOutbox())
        {
            const juce::File f (str (v["file"]));
            if (! f.existsAsFile() || ! validId (str (v["id"]))) continue;
            out.push_back ({ str (v["id"]), str (v["title"]), f, f.getSize(), (juce::int64) num (v["createdAt"]) });
        }
        std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.createdAt > b.createdAt; });
        return out;
    }

    juce::File outboxFile (const juce::String& id)
    {
        for (auto& item : outbox())
            if (item.id == id) return item.file;
        return {};
    }

    bool removeFromOutbox (const juce::String& id)
    {
        const juce::ScopedLock sl (outboxLock());
        auto list = readOutbox();
        bool removed = false;
        for (int i = list.size(); --i >= 0;)
            if (str (list[i]["id"]) == id) { list.remove (i); removed = true; }
        if (removed) writeOutbox (list);
        return removed;
    }

    int countSongs (const juce::File& file)
    {
        juce::var data;
        if (file.hasFileExtension (".zip"))
        {
            juce::ZipFile zip (file);
            const auto index = zip.getIndexOfFileName ("psalmist-backup.json");
            if (index < 0) return 0;
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (index));
            if (in == nullptr) return 0;
            data = parseJson (in->readEntireStreamAsString());
        }
        else
            data = parseJson (file.loadFileAsString());
        const auto songs = data.isArray() ? data : data["songs"];
        int n = 0;
        if (auto* a = songs.getArray())
            for (auto& s : *a)
                if (s.isObject() && validId (str (s["id"])) && str (s["title"]).trim().isNotEmpty()) ++n;
        return n;
    }

    ExportResult exportSong (const Song& song, const SongLibrary& library, const juce::File& audio, const juce::File& outFolder)
    {
        std::vector<Track> tracks;
        if (audio.existsAsFile()) tracks.push_back ({ audio, "master", {} });
        return exportSong (song, library, tracks, outFolder);
    }

    ExportResult exportSong (const Song& song, const SongLibrary& library, const std::vector<Track>& tracks, const juce::File& outFolder,
                             const Finished* fresh, juce::int64 nowIn)
    {
        ExportResult result;
        const auto folder = library.getSongFolder (song.id);
        auto link = readLink (folder);
        const auto now = nowIn > 0 ? nowIn : (juce::int64) juce::Time::currentTimeMillis();
        const auto lyrics = lyricsToPsalmist (song);
        const auto key = keyToPsalmist (song.key);
        const auto fin = fresh != nullptr ? *fresh : loadFinished (folder);
        const auto chart = chordChartFor (song, fin);

        juce::var ps;
        if (link.isObject() && link["original"].isObject())
        {
            // The song as Psalmist has it, with the Studio's finished work
            ps = cloneVar (link["original"]);
            auto* o = ps.getDynamicObject();
            if (song.title != str (link["importedTitle"]))   o->setProperty ("title", song.title);
            if (lyrics != str (link["importedLyrics"]))      o->setProperty ("lyrics", lyrics);
            if (song.scripture != str (link["importedScripture"]))
            {
                juce::Array<juce::var> list;
                for (auto& s : juce::StringArray::fromTokens (song.scripture, ";", "")) if (s.trim().isNotEmpty()) list.add (s.trim());
                o->setProperty ("scriptures", list);
            }
        }
        else
        {
            // A song born in the Studio: a new song in Psalmist
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", newPsalmistId());
            o->setProperty ("title", song.title);
            o->setProperty ("author", "");
            o->setProperty ("category", "worship");
            o->setProperty ("lyrics", lyrics);
            juce::Array<juce::var> themes, scriptures;
            themes.add (song.theme.toLowerCase());
            for (auto& s : juce::StringArray::fromTokens (song.scripture, ";", "")) if (s.trim().isNotEmpty()) scriptures.add (s.trim());
            o->setProperty ("themes", themes);
            o->setProperty ("scriptures", scriptures);
            o->setProperty ("createdAt", now);
            ps = juce::var (o);
            link = juce::var (new juce::DynamicObject());
            link.getDynamicObject()->setProperty ("psalmistId", ps["id"]);
            link.getDynamicObject()->setProperty ("applied", true);
        }

        // The finished song, exactly as finished: key it starts in, final tempo, final chords
        {
            auto* o = ps.getDynamicObject();
            o->setProperty ("songKey", key);
            o->setProperty ("bpm", ps["bpm"].isString() ? juce::var (juce::String (song.tempo)) : juce::var (song.tempo));
            if (chart.isNotEmpty()) o->setProperty ("chordChart", chart);
            else if (! o->hasProperty ("chordChart")) o->setProperty ("chordChart", "");
            bool master = false;
            for (auto& t : tracks) master = master || (t.kind == "master" && t.file.existsAsFile());
            o->setProperty ("studio", studioDetails (song, fin, master, now));
            o->setProperty ("updatedAt", now);       // newer than Psalmist's copy: Psalmist takes this version (and keeps the old one in its history)
            o->removeProperty ("appliedAt");
            result.changed = true;
        }

        // The tracks: the finished song and the tracks to rehearse with (A4)
        juce::Array<juce::var> memos;
        std::vector<std::pair<juce::File, juce::String>> entries;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto psId = str (ps["id"]);
        for (auto& t : tracks)
        {
            if (! t.file.existsAsFile()) continue;
            const auto ext = t.file.getFileExtension().toLowerCase() == ".wav" ? juce::String (".wav") : juce::String (".mp3");
            const auto id = memoId (psId, t.kind, t.part, now);
            const auto entry = "recordings/memo-" + id + ext;
            double seconds = 0.0;
            if (std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (t.file)); r != nullptr && r->sampleRate > 0)
                seconds = (double) r->lengthInSamples / r->sampleRate;
            const auto part = t.part.substring (0, 24);
            juce::String name = song.title + " (";
            if (t.kind == "master")            name << "finished song";
            else if (t.kind == "backing")      name << "backing track";
            else if (t.kind == "instrumental") name << "instrumental";
            else if (t.kind == "guide")        name << "guide vocal";
            else                               name << part << " part";
            name << ")";
            auto* m = new juce::DynamicObject();
            m->setProperty ("id", id);
            m->setProperty ("songId", psId);
            m->setProperty ("name", name);
            m->setProperty ("seconds", juce::roundToInt (seconds));
            m->setProperty ("createdAt", now);
            m->setProperty ("file", entry);
            m->setProperty ("type", ext == ".wav" ? "audio/wav" : "audio/mpeg");
            m->setProperty ("from", "studio");
            m->setProperty ("kind", t.kind);
            if (t.kind == "part") m->setProperty ("part", part);
            memos.add (juce::var (m));
            entries.push_back ({ t.file, entry });
            if (t.kind == "master") result.withAudio = true;
            ++result.tracks;
        }

        auto* backup = new juce::DynamicObject();
        backup->setProperty ("app", "Psalmist");
        backup->setProperty ("schemaVersion", 2);
        backup->setProperty ("part", "studio-send");
        backup->setProperty ("exportedAt", juce::Time::getCurrentTime().toISO8601 (true));
        backup->setProperty ("from", "Gospel Production Studio");
        juce::Array<juce::var> songs;
        songs.add (ps);
        backup->setProperty ("songs", songs);

        auto* manifest = new juce::DynamicObject();
        manifest->setProperty ("app", "Psalmist");
        manifest->setProperty ("version", 1);
        manifest->setProperty ("exportedAt", juce::Time::getCurrentTime().toISO8601 (true));
        manifest->setProperty ("part", "studio-send");
        manifest->setProperty ("memos", memos);
        manifest->setProperty ("audio", juce::Array<juce::var>());

        outFolder.createDirectory();
        auto name = song.title.removeCharacters ("\\/:*?\"<>|").trim();
        if (name.isEmpty()) name = "Song";
        result.file = outFolder.getChildFile (name + " - for Psalmist.zip");

        // Stored, not compressed: every phone browser can read it
        juce::ZipFile::Builder zip;
        const auto backupText = juce::JSON::toString (juce::var (backup));
        const auto manifestText = juce::JSON::toString (juce::var (manifest));
        zip.addEntry (std::make_unique<juce::MemoryInputStream> (backupText.toRawUTF8(), backupText.getNumBytesAsUTF8(), true), 0, "psalmist-backup.json", juce::Time::getCurrentTime());
        for (auto& [file, entry] : entries)
            zip.addFile (file, 0, entry);
        zip.addEntry (std::make_unique<juce::MemoryInputStream> (manifestText.toRawUTF8(), manifestText.getNumBytesAsUTF8(), true), 0, "recordings/index.json", juce::Time::getCurrentTime());

        const auto temp = result.file.getSiblingFile (result.file.getFileName() + ".part");
        temp.deleteFile();
        {
            juce::FileOutputStream out (temp);
            if (! out.openedOk() || ! zip.writeToStream (out, nullptr))
            {
                result.error = "Could not write " + result.file.getFullPathName();
                temp.deleteFile();
                return result;
            }
        }
        result.file.deleteFile();
        temp.moveFileTo (result.file);

        // Next time, what Psalmist now has is the starting point
        if (auto* o = link.getDynamicObject())
        {
            o->setProperty ("original", ps);
            o->setProperty ("importedLyrics", lyrics);
            o->setProperty ("importedKey", song.key);
            o->setProperty ("importedTempo", song.tempo);
            o->setProperty ("importedTitle", song.title);
            o->setProperty ("importedScripture", song.scripture);
            writeLink (folder, link);
        }
        return result;
    }

    //==========================================================================
    //  Tracks to rehearse with (1.41)
    //==========================================================================
    std::vector<Rehearsal> rehearsalChoices (te::Edit& edit)
    {
        std::vector<Rehearsal> out;
        juce::Array<te::AudioTrack*> lead, parts, vocals;
        for (auto* t : te::getAudioTracks (edit))
        {
            if (t->getClips().isEmpty() || ! isVocalTrack (*t)) continue;
            vocals.add (t);
            if (t->state.getProperty ("gpsHarmonyPart").toString().isNotEmpty()) parts.add (t);
            else if (isLeadVocal (*t)) lead.add (t);
        }
        auto everythingBut = [&edit] (const juce::Array<te::AudioTrack*>& leaveOut)
        {
            juce::Array<te::Track*> list;
            for (auto* t : te::getAllTracks (edit))
                if (auto* at = dynamic_cast<te::AudioTrack*> (t); at == nullptr || ! leaveOut.contains (at))
                    list.add (t);
            return list;
        };
        auto alone = [&edit] (te::AudioTrack* t)
        {
            // The track, the bus it goes through, the folders it sits in and the shared reverb and delay
            juce::Array<te::Track*> list;
            list.add (t);
            if (auto* bus = Mixing::getBusOf (*t)) list.addIfNotAlreadyThere (bus);
            for (auto* p = t->getParentFolderTrack(); p != nullptr; p = p->getParentFolderTrack()) list.addIfNotAlreadyThere (p);
            for (int b = 0; b < Mixing::numBuses; ++b)
                if (auto* r = Mixing::findReturn (edit, b)) list.addIfNotAlreadyThere (r);
            return list;
        };
        if (! lead.isEmpty())
            out.push_back ({ "backing", {}, "Backing track (no lead voice)", everythingBut (lead), true });
        if (! vocals.isEmpty())
            out.push_back ({ "instrumental", {}, "Instrumental (no voices at all)", everythingBut (vocals), true });
        for (auto* p : parts)
        {
            auto name = p->getName().upToFirstOccurrenceOf (" (", false, false).trim();
            if (name.equalsIgnoreCase ("Lead double")) name = "Lead";
            out.push_back ({ "part", name.substring (0, 24), name + " part", alone (p), false });
        }
        if (! lead.isEmpty())
        {
            juce::Array<te::Track*> list;
            for (auto* t : lead) for (auto* x : alone (t)) list.addIfNotAlreadyThere (x);
            out.push_back ({ "guide", {}, "Guide vocal (the lead voice alone)", list, false });
        }
        return out;
    }
}
