#include "Psalmist.h"
#include "StudioEngine.h"
#include "ChordTrack.h"
#include "WavFiles.h"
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

        juce::var data, manifest;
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
                            s.recordings.push_back ({ str (a["filename"]).upToLastOccurrenceOf (".", false, false), str (a["file"]), str (a["type"]), 0.0, (juce::int64) num (a["addedAt"]) });
            }

            const auto plan = planFor (raw);
            juce::StringArray parts;
            parts.add (plan.song.key);
            parts.add (juce::String (plan.song.tempo) + " BPM");
            if (! plan.chords.empty()) parts.add (juce::String ((int) plan.chords.size()) + " chords");
            if (! plan.melody.empty()) parts.add ("melody");
            if (! s.recordings.empty()) parts.add (juce::String ((int) s.recordings.size()) + (s.recordings.size() == 1 ? " recording" : " recordings"));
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

    ImportResult importSong (Package& package, const IncomingSong& incoming, SongLibrary& library)
    {
        ImportResult result;
        const auto plan = planFor (incoming.raw);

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
        writeLink (folder, juce::var (link));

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
                if (std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (raw)); reader != nullptr && reader->lengthInSamples > 0)
                {
                    const auto wav = dest.getNonexistentChildFile (base, ".wav", false);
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
                }
                else
                    ++result.recordingsUnreadable;       // kept as it came, for another program to convert
            }
            const auto memo = library.getMemoFile (song.id);
            if (longest.existsAsFile() && ! memo.existsAsFile())
                longest.copyFileTo (memo);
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
        if (emptyChords)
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

    ExportResult exportSong (const Song& song, const SongLibrary& library, const juce::File& audio, const juce::File& outFolder)
    {
        ExportResult result;
        const auto folder = library.getSongFolder (song.id);
        auto link = readLink (folder);
        const auto now = (juce::int64) juce::Time::currentTimeMillis();
        const auto lyrics = lyricsToPsalmist (song);
        const auto key = keyToPsalmist (song.key);

        juce::var ps;
        if (link.isObject() && link["original"].isObject())
        {
            // The song as Psalmist has it, with only what changed in the Studio
            ps = cloneVar (link["original"]);
            auto* o = ps.getDynamicObject();
            if (song.title != str (link["importedTitle"]))   { o->setProperty ("title", song.title); result.changed = true; }
            if (lyrics != str (link["importedLyrics"]))      { o->setProperty ("lyrics", lyrics); result.changed = true; }
            if (song.key != str (link["importedKey"]))       { o->setProperty ("songKey", key); result.changed = true; }
            if (song.tempo != (int) num (link["importedTempo"]))
            {
                o->setProperty ("bpm", ps["bpm"].isString() ? juce::var (juce::String (song.tempo)) : juce::var (song.tempo));
                result.changed = true;
            }
            if (song.scripture != str (link["importedScripture"]))
            {
                juce::Array<juce::var> list;
                for (auto& s : juce::StringArray::fromTokens (song.scripture, ";", "")) if (s.trim().isNotEmpty()) list.add (s.trim());
                o->setProperty ("scriptures", list);
                result.changed = true;
            }
            if (result.changed)
                o->setProperty ("updatedAt", now);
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
            o->setProperty ("chordChart", "");
            o->setProperty ("songKey", key);
            o->setProperty ("bpm", song.tempo);
            juce::Array<juce::var> themes, scriptures;
            themes.add (song.theme.toLowerCase());
            for (auto& s : juce::StringArray::fromTokens (song.scripture, ";", "")) if (s.trim().isNotEmpty()) scriptures.add (s.trim());
            o->setProperty ("themes", themes);
            o->setProperty ("scriptures", scriptures);
            o->setProperty ("createdAt", now);
            o->setProperty ("updatedAt", now);
            ps = juce::var (o);
            result.changed = true;
            link = juce::var (new juce::DynamicObject());
            link.getDynamicObject()->setProperty ("psalmistId", ps["id"]);
            link.getDynamicObject()->setProperty ("applied", true);
        }

        // The finished song as a recording of that song in Psalmist
        juce::Array<juce::var> memos;
        juce::String audioEntry;
        if (audio.existsAsFile())
        {
            auto* m = new juce::DynamicObject();
            const auto memoId = newPsalmistId();
            const auto ext = audio.getFileExtension().toLowerCase();
            audioEntry = "recordings/memo-" + memoId + ext;
            double seconds = 0.0;
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            if (std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (audio)); r != nullptr && r->sampleRate > 0)
                seconds = (double) r->lengthInSamples / r->sampleRate;
            m->setProperty ("id", memoId);
            m->setProperty ("songId", ps["id"]);
            m->setProperty ("name", "Studio mix " + juce::Time::getCurrentTime().formatted ("%d %b %Y"));
            m->setProperty ("seconds", juce::roundToInt (seconds));
            m->setProperty ("createdAt", now);
            m->setProperty ("type", ext == ".wav" ? "audio/wav" : ext == ".m4a" ? "audio/mp4" : "audio/mpeg");
            m->setProperty ("file", audioEntry);
            memos.add (juce::var (m));
            result.withAudio = true;
        }

        auto* backup = new juce::DynamicObject();
        backup->setProperty ("app", "Psalmist");
        backup->setProperty ("schemaVersion", 2);
        backup->setProperty ("exportedAt", juce::Time::getCurrentTime().toISO8601 (true));
        backup->setProperty ("from", "Gospel Production Studio");
        juce::Array<juce::var> songs;
        songs.add (ps);
        backup->setProperty ("songs", songs);

        auto* manifest = new juce::DynamicObject();
        manifest->setProperty ("app", "Psalmist");
        manifest->setProperty ("version", 1);
        manifest->setProperty ("exportedAt", juce::Time::getCurrentTime().toISO8601 (true));
        manifest->setProperty ("part", "studio");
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
        if (audioEntry.isNotEmpty())
            zip.addFile (audio, 0, audioEntry);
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

        // Next time, only changes made after this are sent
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
}
