#include "Sfz.h"
#include <set>

namespace Sfz
{

//==============================================================================
int noteNumberFromText (const juce::String& textIn)
{
    const auto text = textIn.trim().toLowerCase();
    if (text.isEmpty())
        return -1;
    if (juce::CharacterFunctions::isDigit (text[0]) || text[0] == '-')
        return text.getIntValue();

    static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };     // a b c d e f g
    const auto letter = text[0];
    if (letter < 'a' || letter > 'g')
        return -1;

    int note = base[letter - 'a'];
    int i = 1;
    if (text[i] == '#')      { ++note; ++i; }
    else if (text[i] == 'b') { --note; ++i; }

    const auto octave = text.substring (i).getIntValue();
    return juce::jlimit (0, 127, note + (octave + 1) * 12);
}

namespace
{
    // A FLAC file converted from a looped WAV keeps the WAV's "smpl" chunk in an APPLICATION block
    // with the id "riff". Read the first loop from it (start and end in samples, end included).
    void readFlacLoop (const juce::File& file, juce::int64& loopStart, juce::int64& loopEnd)
    {
        juce::FileInputStream in (file);
        if (! in.openedOk()) return;
        char magic[4];
        if (in.read (magic, 4) != 4 || std::memcmp (magic, "fLaC", 4) != 0) return;
        for (int blocks = 0; blocks < 64 && ! in.isExhausted(); ++blocks)
        {
            juce::uint8 h[4];
            if (in.read (h, 4) != 4) return;
            const bool last = (h[0] & 0x80) != 0;
            const int type = h[0] & 0x7f;
            const int len = (h[1] << 16) | (h[2] << 8) | h[3];
            if (type == 2 && len >= 8 + 36 + 24 && len < 1 << 20)
            {
                juce::MemoryBlock body;
                if (in.readIntoMemoryBlock (body, len) != (size_t) len) return;
                const auto* d = static_cast<const juce::uint8*> (body.getData());
                auto le32 = [d] (int at) { return (juce::uint32) d[at] | ((juce::uint32) d[at + 1] << 8) | ((juce::uint32) d[at + 2] << 16) | ((juce::uint32) d[at + 3] << 24); };
                if (std::memcmp (d, "riff", 4) == 0 && std::memcmp (d + 4, "smpl", 4) == 0)
                {
                    const int data = 12;                       // "riff", "smpl", chunk size
                    if (le32 (data + 28) > 0 && len >= data + 36 + 24)
                    {
                        loopStart = (juce::int64) le32 (data + 36 + 8);
                        loopEnd   = (juce::int64) le32 (data + 36 + 12);
                    }
                    return;
                }
            }
            else if (! in.setPosition (in.getPosition() + len))
                return;
            if (last) return;
        }
    }
    // Reads a file with #include and #define handled, comments removed.
    // #include paths are relative to the main .sfz file's folder (the SFZ standard); a path that is not
    // found there is tried next to the including file.
    juce::String preprocess (const juce::File& file, std::map<juce::String, juce::String>& defines, int depth = 0, juce::File rootDir = {})
    {
        if (depth > 8 || ! file.existsAsFile())
            return {};

        auto text = file.loadFileAsString();
        juce::String out;
        out.preallocateBytes ((size_t) text.length() + 16);

        // Remove comments
        juce::String clean;
        {
            auto p = text.getCharPointer();
            bool inBlock = false;
            while (! p.isEmpty())
            {
                const auto c = *p;
                if (inBlock)
                {
                    if (c == '*' && p[1] == '/') { inBlock = false; p += 2; continue; }
                    ++p;
                    continue;
                }
                if (c == '/' && p[1] == '/')
                {
                    while (! p.isEmpty() && *p != '\n') ++p;
                    continue;
                }
                if (c == '/' && p[1] == '*') { inBlock = true; p += 2; continue; }
                clean += c;
                ++p;
            }
        }

        auto applyDefines = [&defines] (juce::String text)
        {
            // Longest names first so $A does not replace part of $AB
            std::vector<std::pair<juce::String, juce::String>> sorted (defines.begin(), defines.end());
            std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.first.length() > b.first.length(); });
            for (const auto& [name, value] : sorted)
                text = text.replace (name, value);
            return text;
        };

        // #define and #include can be anywhere on a line ("<region> #define $KEY 21 lokey=21 #include \"x.txt\"")
        for (auto line : juce::StringArray::fromLines (clean))
        {
            juce::String rest = line.trim(), done;
            while (rest.isNotEmpty())
            {
                const auto d = rest.indexOf ("#define"), inc = rest.indexOf ("#include");
                const int at = d < 0 ? inc : inc < 0 ? d : juce::jmin (d, inc);
                if (at < 0)
                {
                    done << applyDefines (rest);
                    break;
                }
                done << applyDefines (rest.substring (0, at));
                if (at == d)
                {
                    auto after = rest.substring (at + 7).trimStart();
                    const auto name = after.upToFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf ("\t", false, false).trim();
                    after = after.substring (name.length()).trimStart();
                    // The value is one word, unless the rest of the line holds nothing else (then all of it)
                    auto value = after.upToFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf ("\t", false, false);
                    auto remainder = after.substring (value.length()).trimStart();
                    if (remainder.isNotEmpty() && ! remainder.containsChar ('=') && ! remainder.containsChar ('<') && ! remainder.contains ("#"))
                    {
                        value = after.trim();
                        remainder = {};
                    }
                    if (name.startsWithChar ('$'))
                        defines[name] = applyDefines (value.trim());
                    rest = remainder;
                    done << " ";
                }
                else
                {
                    const auto open = rest.indexOfChar (at, '"');
                    const auto close = open >= 0 ? rest.indexOfChar (open + 1, '"') : -1;
                    if (open < 0 || close < 0) { rest = {}; break; }
                    const auto name = applyDefines (rest.substring (open + 1, close));
                    const auto root = rootDir == juce::File() ? file.getParentDirectory() : rootDir;
                    auto target = root.getChildFile (name.replaceCharacter ('\\', '/'));
                    if (! target.existsAsFile())
                        target = file.getParentDirectory().getChildFile (name.replaceCharacter ('\\', '/'));
                    out << done << "\n" << preprocess (target, defines, depth + 1, root) << "\n";
                    done = {};
                    rest = rest.substring (close + 1).trimStart();
                }
            }
            out << done << "\n";
        }
        return out;
    }

    using Opcodes = std::map<juce::String, juce::String>;

    struct Token { bool isHeader; juce::String name, value; };

    // Splits into headers and opcodes. A value runs until the next "name=" or "<header>",
    // so sample paths with spaces work.
    std::vector<Token> tokenise (const juce::String& text)
    {
        std::vector<Token> tokens;
        for (const auto& lineIn : juce::StringArray::fromLines (text))
        {
            const auto line = lineIn.trim();
            int i = 0;
            const int n = line.length();

            while (i < n)
            {
                while (i < n && juce::CharacterFunctions::isWhitespace (line[i])) ++i;
                if (i >= n) break;

                if (line[i] == '<')
                {
                    const auto close = line.indexOfChar (i, '>');
                    if (close < 0) break;
                    tokens.push_back ({ true, line.substring (i + 1, close).trim().toLowerCase(), {} });
                    i = close + 1;
                    continue;
                }

                const auto eq = line.indexOfChar (i, '=');
                if (eq < 0) break;
                const auto name = line.substring (i, eq).trim();

                // Find where the value ends: before the next " opcode=" or "<"
                int end = n;
                for (int j = eq + 1; j < n; ++j)
                {
                    if (line[j] == '<') { end = j; break; }
                    if (juce::CharacterFunctions::isWhitespace (line[j]))
                    {
                        int k = j;
                        while (k < n && juce::CharacterFunctions::isWhitespace (line[k])) ++k;
                        int m = k;
                        while (m < n && (juce::CharacterFunctions::isLetterOrDigit (line[m]) || line[m] == '_')) ++m;
                        if (m > k && m < n && line[m] == '=') { end = j; break; }
                    }
                }

                tokens.push_back ({ false, name.toLowerCase(), line.substring (eq + 1, end).trim() });
                i = end;
            }
        }
        return tokens;
    }

    float f (const Opcodes& o, const char* key, float def)
    {
        auto it = o.find (key);
        return it != o.end() ? it->second.getFloatValue() : def;
    }

    int note (const Opcodes& o, const char* key, int def)
    {
        auto it = o.find (key);
        if (it == o.end()) return def;
        const auto n = noteNumberFromText (it->second);
        return n >= 0 ? n : def;
    }

    bool has (const Opcodes& o, const char* key)    { return o.find (key) != o.end(); }

    // Case-insensitive file lookup (Windows paths in packs made on other systems)
    juce::File findFile (const juce::File& base, const juce::String& relativeIn)
    {
        const auto relative = relativeIn.replaceCharacter ('\\', '/').trim();
        auto direct = base.getChildFile (relative);
        if (direct.existsAsFile())
            return direct;

        auto dir = base;
        for (const auto& part : juce::StringArray::fromTokens (relative, "/", ""))
        {
            if (part.isEmpty() || part == ".") continue;
            if (part == "..") { dir = dir.getParentDirectory(); continue; }

            auto next = dir.getChildFile (part);
            if (! next.exists())
                for (const auto& child : dir.findChildFiles (juce::File::findFilesAndDirectories, false))
                    if (child.getFileName().equalsIgnoreCase (part)) { next = child; break; }
            dir = next;
        }
        return dir;
    }
}

//==============================================================================
std::vector<ParsedRegion> parse (const juce::File& sfzFile, juce::StringArray& warnings, std::array<int, 128>* ccDefaults)
{
    std::map<juce::String, juce::String> defines;
    const auto tokens = tokenise (preprocess (sfzFile, defines));

    Opcodes control, global, master, group, region;
    Opcodes* current = nullptr;
    Opcodes ignored;
    std::vector<Opcodes> regions;
    bool inRegion = false;

    auto flush = [&]
    {
        if (! inRegion) return;
        Opcodes merged = global;
        for (auto& [k, v] : master) merged[k] = v;
        for (auto& [k, v] : group)  merged[k] = v;
        for (auto& [k, v] : region) merged[k] = v;
        regions.push_back (merged);
        inRegion = false;
    };

    for (const auto& t : tokens)
    {
        if (t.isHeader)
        {
            flush();
            if (t.name == "control")      { current = &control; }
            else if (t.name == "global")  { global.clear(); master.clear(); group.clear(); current = &global; }
            else if (t.name == "master")  { master.clear(); group.clear(); current = &master; }
            else if (t.name == "group")   { group.clear(); current = &group; }
            else if (t.name == "region")  { region.clear(); current = &region; inRegion = true; }
            else                          { ignored.clear(); current = &ignored; }
            continue;
        }
        if (current != nullptr)
            (*current)[t.name] = t.value;
    }
    flush();

    const auto defaultPath = control.count ("default_path") ? control["default_path"] : juce::String();

    // Controllers' starting values (set_ccN, also set_hdccN as 0..1)
    std::array<int, 128> ccStart {};
    for (auto* header : { &control, &global })
        for (auto& [k, v] : *header)
        {
            if (k.startsWith ("set_cc"))
                ccStart[(size_t) juce::jlimit (0, 127, k.substring (6).getIntValue())] = juce::jlimit (0, 127, v.getIntValue());
            else if (k.startsWith ("set_hdcc"))
                ccStart[(size_t) juce::jlimit (0, 127, k.substring (8).getIntValue())] = juce::jlimit (0, 127, juce::roundToInt (v.getFloatValue() * 127.0f));
        }
    if (ccDefaults != nullptr)
        *ccDefaults = ccStart;
    const auto noteOffset = (int) f (control, "note_offset", 0.0f) + 12 * (int) f (control, "octave_offset", 0.0f);

    // Key switches: keep only the default articulation
    juce::String activeSwitch;
    if (control.count ("sw_default")) activeSwitch = control["sw_default"];
    for (auto& r : regions)
        if (activeSwitch.isEmpty() && r.count ("sw_default")) activeSwitch = r["sw_default"];
    for (auto& r : regions)
        if (activeSwitch.isEmpty() && r.count ("sw_last")) activeSwitch = r["sw_last"];

    std::vector<ParsedRegion> out;
    int skipped = 0;
    const auto base = sfzFile.getParentDirectory();

    for (auto& o : regions)
    {
        if (! has (o, "sample")) { ++skipped; continue; }

        // Regions triggered by controllers (pedal noises etc.) are not used
        bool ccTriggered = false;
        for (auto& [k, v] : o)
            if (k.startsWith ("on_locc") || k.startsWith ("on_hicc")) ccTriggered = true;
        if (ccTriggered) { ++skipped; continue; }

        // Pedal-down sample sets: keep the pedal-up ones
        if (has (o, "locc64") && f (o, "locc64", 0.0f) >= 64.0f) { ++skipped; continue; }

        if (has (o, "sw_last") && activeSwitch.isNotEmpty()
             && noteNumberFromText (o["sw_last"]) != noteNumberFromText (activeSwitch)) { ++skipped; continue; }

        const auto sampleName = o["sample"];
        if (sampleName.startsWithChar ('*')) { ++skipped; continue; }      // generated waves (*sine) not supported

        // A key of -1 switches the region off (used for keyswitch placeholders)
        if ((has (o, "key") && o["key"].trim() == "-1") || (has (o, "hikey") && o["hikey"].trim() == "-1")
             || (has (o, "lokey") && o["lokey"].trim() == "-1" && ! has (o, "hikey")))
            { ++skipped; continue; }
        if (has (o, "sw_down") || has (o, "sw_up") || has (o, "sw_previous")) { ++skipped; continue; }

        // Settings moved by a controller (ampeg_release_oncc72=2 ...) are taken at the controller's
        // starting value (set_ccN). Controller 133 is the note number (ARIA), taken at the region's centre key.
        {
            static const juce::StringArray movable { "ampeg_attack", "ampeg_hold", "ampeg_decay", "ampeg_sustain", "ampeg_release",
                                                     "ampeg_delay", "amp_veltrack", "volume", "tune", "pitch", "transpose" };
            std::map<juce::String, float> add;
            for (auto& [k, v] : o)
            {
                juce::String baseName;
                int cc = -1;
                if (k.contains ("_oncc"))
                {
                    baseName = k.upToFirstOccurrenceOf ("_oncc", false, false);
                    cc = k.fromFirstOccurrenceOf ("_oncc", false, false).getIntValue();
                }
                else if (k.startsWith ("ampeg_") && k.matchesWildcard ("ampeg_*cc*", true) && ! k.contains ("curvecc"))
                {
                    baseName = k.upToLastOccurrenceOf ("cc", false, false);
                    cc = k.fromLastOccurrenceOf ("cc", false, false).getIntValue();
                }
                if (baseName.endsWith ("_")) baseName = baseName.dropLastCharacters (1);
                if (cc < 0 || ! movable.contains (baseName)) continue;

                float value = 0.0f;
                if (cc == 133)
                {
                    const auto keyText = has (o, "pitch_keycenter") ? o["pitch_keycenter"] : has (o, "key") ? o["key"] : juce::String();
                    auto key = noteNumberFromText (keyText);
                    if (key < 0) key = (note (o, "lokey", 0) + note (o, "hikey", 127)) / 2;
                    value = (float) key / 127.0f;
                }
                else if (cc < 128)
                    value = (float) ccStart[(size_t) cc] / 127.0f;

                // The controller's curve (ARIA built-in curves 0-6)
                const auto curveKey = baseName + "_curvecc" + juce::String (cc);
                if (has (o, curveKey.toRawUTF8()))
                {
                    switch (o[curveKey].getIntValue())
                    {
                        case 1:  value = value * 2.0f - 1.0f; break;            // bipolar
                        case 2:  value = 1.0f - value; break;                   // inverted
                        case 3:  value = 1.0f - value * 2.0f; break;            // inverted bipolar
                        case 4:  value = value * value; break;                  // concave
                        case 5:  value = std::sqrt (value); break;              // convex
                        case 6:  value = std::sqrt (1.0f - value); break;       // inverted convex
                        default: break;
                    }
                }
                add[baseName] += v.getFloatValue() * value;
            }
            for (auto& [name, delta] : add)
            {
                const float def = name == "ampeg_sustain" || name == "amp_veltrack" ? 100.0f : 0.0f;
                o[name] = juce::String (f (o, name.toRawUTF8(), def) + delta);
            }
        }

        ParsedRegion pr;
        auto& r = pr.region;
        pr.sample = findFile (base, defaultPath + sampleName);

        if (has (o, "key"))
        {
            r.lokey = r.hikey = r.keycenter = note (o, "key", 60);
        }
        r.lokey = juce::jlimit (0, 127, note (o, "lokey", r.lokey) + noteOffset);
        r.hikey = juce::jlimit (0, 127, note (o, "hikey", r.hikey) + noteOffset);
        r.keycenter = note (o, "pitch_keycenter", has (o, "key") ? r.keycenter : 60) + noteOffset;
        r.lovel = juce::jlimit (1, 127, (int) f (o, "lovel", 1.0f));
        r.hivel = juce::jlimit (1, 127, (int) f (o, "hivel", 127.0f));
        r.lorand = f (o, "lorand", 0.0f);
        r.hirand = f (o, "hirand", 1.0f);
        r.seqLength = juce::jmax (1, (int) f (o, "seq_length", 1.0f));
        r.seqPosition = juce::jmax (1, (int) f (o, "seq_position", 1.0f));
        r.tune = f (o, "tune", f (o, "pitch", 0.0f));
        r.transpose = f (o, "transpose", 0.0f);
        r.keytrack = f (o, "pitch_keytrack", 100.0f);
        r.volume = f (o, "volume", 0.0f) + f (o, "global_volume", 0.0f) + f (o, "master_volume", 0.0f) + f (o, "group_volume", 0.0f);
        for (auto* amp : { "amplitude", "global_amplitude", "master_amplitude", "group_amplitude" })
            if (has (o, amp))
                r.volume += juce::Decibels::gainToDecibels (juce::jmax (0.001f, f (o, amp, 100.0f) / 100.0f));
        r.ampKeytrack = f (o, "amp_keytrack", 0.0f);
        r.ampKeycenter = note (o, "amp_keycenter", 60);

        // Velocity curve points amp_velcurve_N
        for (auto& [k, v] : o)
            if (k.startsWith ("amp_velcurve_"))
                r.velCurve.push_back ({ juce::jlimit (0, 127, k.substring (13).getIntValue()), juce::jlimit (0.0f, 1.0f, v.getFloatValue()) });
        if (! r.velCurve.empty())
        {
            std::sort (r.velCurve.begin(), r.velCurve.end());
            if (r.velCurve.front().first > 0)   r.velCurve.insert (r.velCurve.begin(), { 0, 0.0f });
            if (r.velCurve.back().first < 127)  r.velCurve.push_back ({ 127, 1.0f });
        }

        // Crossfades
        r.xfinLoVel  = (int) f (o, "xfin_lovel", 0.0f);   r.xfinHiVel  = (int) f (o, "xfin_hivel", 0.0f);
        r.xfoutLoVel = (int) f (o, "xfout_lovel", 127.0f); r.xfoutHiVel = (int) f (o, "xfout_hivel", 127.0f);
        r.xfinLoKey  = note (o, "xfin_lokey", 0);  r.xfinHiKey  = note (o, "xfin_hikey", 0);
        r.xfoutLoKey = note (o, "xfout_lokey", 127); r.xfoutHiKey = note (o, "xfout_hikey", 127);
        r.xfPower = ! (has (o, "xf_velcurve") && o["xf_velcurve"] == "gain");

        // Filter
        if (has (o, "cutoff"))
        {
            const auto type = has (o, "fil_type") ? o["fil_type"] : (has (o, "filtype") ? o["filtype"] : juce::String ("lpf_2p"));
            using F = Region::Filter;
            r.filter = type == "lpf_1p" ? F::lowpass1 : type.startsWith ("lpf") ? F::lowpass2
                     : type == "hpf_1p" ? F::highpass1 : type.startsWith ("hpf") ? F::highpass2
                     : type.startsWith ("bpf") ? F::bandpass : F::lowpass2;
            r.cutoff = juce::jlimit (10.0f, 20000.0f, f (o, "cutoff", 20000.0f));
            r.resonance = juce::jlimit (0.0f, 24.0f, f (o, "resonance", 0.0f));
            r.filKeytrack = f (o, "fil_keytrack", 0.0f);
            r.filKeycenter = note (o, "fil_keycenter", 60);
            r.filVeltrack = f (o, "fil_veltrack", 0.0f);
        }

        // Controller conditions (the sustain pedal's are handled above) and controller crossfades
        std::map<int, std::pair<int, int>> ranges;
        for (auto& [k, v] : o)
        {
            const bool lo = k.startsWith ("locc"), hi = k.startsWith ("hicc");
            if (lo || hi)
            {
                const auto cc = k.substring (4).getIntValue();
                if (cc == 64 || ! k.substring (4).containsOnly ("0123456789")) continue;
                auto& rg = ranges.emplace (cc, std::make_pair (0, 127)).first->second;
                (lo ? rg.first : rg.second) = juce::jlimit (0, 127, v.getIntValue());
            }
            for (auto* prefix : { "xfin_locc", "xfin_hicc", "xfout_locc", "xfout_hicc" })
                if (k.startsWith (prefix))
                {
                    const auto cc = juce::jlimit (0, 127, k.substring ((int) strlen (prefix)).getIntValue());
                    const bool in = k.startsWith ("xfin");
                    auto it = std::find_if (r.ccFades.begin(), r.ccFades.end(), [&] (auto& fd) { return fd.cc == cc && fd.fadeIn == in; });
                    if (it == r.ccFades.end()) { r.ccFades.push_back ({ cc, in ? 0 : 127, in ? 0 : 127, in }); it = r.ccFades.end() - 1; }
                    (k.contains ("_lo") ? it->lo : it->hi) = juce::jlimit (0, 127, v.getIntValue());
                }
        }
        for (auto& [cc, rg] : ranges)
            if (rg.first > 0 || rg.second < 127)
                r.ccRanges.push_back ({ cc, rg.first, rg.second });
        r.pan = f (o, "pan", 0.0f);
        r.ampVeltrack = f (o, "amp_veltrack", 100.0f);
        r.attack = f (o, "ampeg_attack", 0.0f);
        r.vel2attack  = f (o, "ampeg_vel2attack", 0.0f);
        r.vel2hold    = f (o, "ampeg_vel2hold", 0.0f);
        r.vel2decay   = f (o, "ampeg_vel2decay", 0.0f);
        r.vel2sustain = f (o, "ampeg_vel2sustain", 0.0f);
        r.vel2release = f (o, "ampeg_vel2release", 0.0f);
        r.hold = f (o, "ampeg_hold", 0.0f);
        r.decay = f (o, "ampeg_decay", 0.0f);
        r.sustain = f (o, "ampeg_sustain", 100.0f);
        r.release = juce::jmax (0.001f, f (o, "ampeg_release", 0.001f));
        r.rtDecay = f (o, "rt_decay", 0.0f);
        r.offset = (juce::int64) f (o, "offset", 0.0f);
        r.end = has (o, "end") ? (juce::int64) f (o, "end", -1.0f) : -1;
        r.loopStart = (juce::int64) f (o, "loop_start", f (o, "loopstart", 0.0f));
        r.loopEnd = has (o, "loop_end") || has (o, "loopend") ? (juce::int64) f (o, "loop_end", f (o, "loopend", -1.0f)) : -1;

        const auto loop = has (o, "loop_mode") ? o["loop_mode"] : (has (o, "loopmode") ? o["loopmode"] : juce::String());
        r.loopModeGiven = loop.isNotEmpty();
        r.loopMode = loop == "one_shot" ? LoopMode::oneShot
                   : loop == "loop_continuous" ? LoopMode::continuous
                   : loop == "loop_sustain" ? LoopMode::sustain : LoopMode::none;

        const auto trig = has (o, "trigger") ? o["trigger"] : juce::String ("attack");
        if (trig == "release" || trig == "release_key") r.trigger = Trigger::release;
        else if (trig == "attack" || trig == "first" || trig == "legato") r.trigger = Trigger::attack;
        else { ++skipped; continue; }

        r.group = (int) f (o, "group", f (o, "polyphony_group", 0.0f));
        r.offBy = (int) f (o, "off_by", 0.0f);
        r.offFast = ! has (o, "off_mode") || o["off_mode"] != "normal";

        out.push_back (pr);
    }

    if (skipped > 0)
        warnings.add (juce::String (skipped) + " regions not used (controller-triggered or unsupported)");
    return out;
}

//==============================================================================
InstrumentPtr load (const juce::File& sfzFile, std::atomic<bool>* cancel, std::atomic<float>* progress)
{
    auto inst = std::make_shared<Instrument>();
    inst->file = sfzFile;
    inst->name = sfzFile.getFileNameWithoutExtension();

    const auto parsed = parse (sfzFile, inst->warnings, &inst->ccDefaults);
    if (parsed.empty())
        return nullptr;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::map<juce::String, int> sampleIndex;
    juce::AudioBuffer<float> temp;

    int done = 0;
    for (const auto& pr : parsed)
    {
        if (cancel != nullptr && cancel->load())
            return nullptr;
        if (progress != nullptr)
            progress->store ((float) done++ / (float) parsed.size());

        const auto path = pr.sample.getFullPathName();
        auto it = sampleIndex.find (path);
        if (it == sampleIndex.end())
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (pr.sample));
            if (reader == nullptr)
            {
                inst->warnings.add ("Missing sample: " + pr.sample.getFileName());
                sampleIndex[path] = -1;
                continue;
            }

            Sample s;
            s.sampleRate = reader->sampleRate;
            s.length = (juce::int64) reader->lengthInSamples;
            const int numCh = juce::jlimit (1, 2, (int) reader->numChannels);
            s.channels.assign ((size_t) numCh, std::vector<juce::int16> ((size_t) s.length + 4, 0));

            // Loop points stored in WAV files
            const auto& meta = reader->metadataValues;
            if (meta.getValue ("NumSampleLoops", "0").getIntValue() > 0)
            {
                s.loopStart = meta.getValue ("Loop0Start", "-1").getLargeIntValue();
                s.loopEnd = meta.getValue ("Loop0End", "-1").getLargeIntValue();
            }
            // ... and in FLAC files: the WAV "smpl" chunk kept in a "riff" application block (1.24)
            else if (pr.sample.hasFileExtension ("flac"))
                readFlacLoop (pr.sample, s.loopStart, s.loopEnd);

            const int chunk = 65536;
            temp.setSize (numCh, chunk, false, false, true);
            for (juce::int64 pos = 0; pos < s.length; pos += chunk)
            {
                const auto n = (int) juce::jmin ((juce::int64) chunk, s.length - pos);
                reader->read (&temp, 0, n, pos, true, numCh > 1);
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const auto* src = temp.getReadPointer (ch);
                    auto* dst = s.channels[(size_t) ch].data() + pos;
                    for (int i = 0; i < n; ++i)
                        dst[i] = (juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (src[i] * 32767.0f));
                }
            }

            inst->memoryBytes += s.length * numCh * 2;
            sampleIndex[path] = (int) inst->samples.size();
            inst->samples.push_back (std::move (s));
            it = sampleIndex.find (path);
        }

        if (it->second < 0)
            continue;

        auto r = pr.region;
        r.sampleIndex = it->second;
        const auto& s = inst->samples[(size_t) r.sampleIndex];
        if (r.end < 0 || r.end > s.length) r.end = s.length;
        if (r.loopMode != LoopMode::none && r.loopMode != LoopMode::oneShot && r.loopEnd < 0)
        {
            r.loopStart = s.loopStart >= 0 ? s.loopStart : 0;
            r.loopEnd = s.loopEnd > 0 ? s.loopEnd : s.length - 1;
        }
        // Samples with their own loop and no loop_mode loop by default (SFZ rule)
        if (r.loopMode == LoopMode::none && ! r.loopModeGiven && s.loopEnd > s.loopStart && s.loopStart >= 0)
        {
            r.loopMode = LoopMode::continuous;
            r.loopStart = s.loopStart;
            r.loopEnd = s.loopEnd;
        }
        inst->regions.push_back (r);
    }

    if (inst->regions.empty())
        return nullptr;
    return inst;
}

Estimate estimate (const juce::File& sfzFile)
{
    Estimate e;
    const auto parsed = parse (sfzFile, e.warnings);
    e.regions = (int) parsed.size();
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::set<juce::String> seen;
    for (const auto& pr : parsed)
    {
        const auto path = pr.sample.getFullPathName();
        if (! seen.insert (path).second)
            continue;
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (pr.sample));
        if (reader == nullptr) { ++e.missing; continue; }
        ++e.samples;
        e.bytes += (juce::int64) reader->lengthInSamples * juce::jlimit (1, 2, (int) reader->numChannels) * 2;
    }
    return e;
}

//==============================================================================
Library* Library::instance = nullptr;

Library& Library::getInstance()
{
    if (instance == nullptr)
        instance = new Library();
    return *instance;
}

Library::Library() {}

Library::~Library()
{
    pool.removeAllJobs (true, 10000);
    instance = nullptr;
}

InstrumentPtr addMissingKeys (const InstrumentPtr& main, const InstrumentPtr& extra)
{
    if (main == nullptr || extra == nullptr)
        return main;
    auto merged = std::make_shared<Instrument> (*main);
    std::vector<int> moved (extra->samples.size(), -1);
    for (const auto& r : extra->regions)
    {
        if (r.sampleIndex < 0 || r.sampleIndex >= (int) extra->samples.size())
            continue;
        bool covered = false;
        for (const auto& m : main->regions)
            if (r.lokey <= m.hikey && r.hikey >= m.lokey) { covered = true; break; }
        if (covered)
            continue;
        auto& index = moved[(size_t) r.sampleIndex];
        if (index < 0)
        {
            const auto& smp = extra->samples[(size_t) r.sampleIndex];
            index = (int) merged->samples.size();
            merged->samples.push_back (smp);
            merged->memoryBytes += (juce::int64) smp.channels.size() * smp.length * (juce::int64) sizeof (juce::int16);
        }
        auto copy = r;
        copy.sampleIndex = index;
        merged->regions.push_back (copy);
    }
    return merged;
}

void Library::request (const juce::File& sfzFile, std::function<void (InstrumentPtr)> onLoaded, const juce::File& extra)
{
    const bool withExtra = extra.existsAsFile();
    const auto key = sfzFile.getFullPathName() + (withExtra ? "|" + extra.getFullPathName() : juce::String());
    {
        const juce::ScopedLock sl (lock);
        if (auto existing = cache[key].lock())
        {
            juce::MessageManager::callAsync ([onLoaded, existing] { onLoaded (existing); });
            return;
        }

        auto& queue = waiting[key];
        queue.push_back (onLoaded);
        if (queue.size() > 1)
            return;     // already loading
    }

    auto prog = std::make_shared<std::atomic<float>> (0.0f);
    {
        const juce::ScopedLock sl (lock);
        progress[sfzFile.getFullPathName()] = prog;
    }
    pool.addJob ([this, sfzFile, key, extra, withExtra, prog]
    {
        auto inst = load (sfzFile, nullptr, prog.get());
        if (withExtra && inst != nullptr)
            inst = addMissingKeys (inst, load (extra));

        std::vector<std::function<void (InstrumentPtr)>> callbacks;
        {
            const juce::ScopedLock sl (lock);
            cache[key] = inst;
            callbacks.swap (waiting[key]);
            waiting.erase (key);
            progress.erase (sfzFile.getFullPathName());
        }

        juce::MessageManager::callAsync ([callbacks, inst]
        {
            for (auto& cb : callbacks)
                cb (inst);
        });
    });
}

void Library::forget (const juce::File& sfzFile)
{
    const juce::ScopedLock sl (lock);
    const auto path = sfzFile.getFullPathName();
    for (auto it = cache.begin(); it != cache.end();)
    {
        // Also the combined instruments (kit + percussion) that use this file
        if (it->first == path || it->first.startsWith (path + "|") || it->first.endsWith ("|" + path))
            it = cache.erase (it);
        else
            ++it;
    }
}

float Library::getProgress (const juce::File& sfzFile)
{
    const juce::ScopedLock sl (lock);
    auto it = progress.find (sfzFile.getFullPathName());
    return it != progress.end() ? it->second->load() : -1.0f;
}

juce::int64 Library::getMemoryInUse()
{
    const juce::ScopedLock sl (lock);
    juce::int64 total = 0;
    for (auto& [k, w] : cache)
        if (auto p = w.lock())
            total += p->memoryBytes;
    return total;
}

}
