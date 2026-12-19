#include "SectionMix.h"
#include "Mixing.h"

namespace SectionMix
{
namespace
{
    const juce::Identifier levelsId ("gpsLevels"), bandId ("gpsBand"), stageId ("gpsSectionLevels");
    constexpr double ramp = 0.03;           // seconds: a short fade at each section edge, so nothing clicks

    // "trackID=dB;trackID=dB"
    std::map<juce::String, double> parse (const juce::String& text)
    {
        std::map<juce::String, double> m;
        for (auto& item : juce::StringArray::fromTokens (text, ";", ""))
            if (item.contains ("="))
                m[item.upToFirstOccurrenceOf ("=", false, false)] = item.fromFirstOccurrenceOf ("=", false, false).getDoubleValue();
        return m;
    }

    juce::String format (const std::map<juce::String, double>& m)
    {
        juce::StringArray items;
        for (auto& [k, v] : m)
            if (std::abs (v) > 0.01) items.add (k + "=" + juce::String (v, 1));
        return items.joinIntoString (";");
    }

    std::vector<te::Clip*> sections (te::Edit& edit)
    {
        std::vector<te::Clip*> out;
        if (auto* arr = edit.getArrangerTrack())
            for (auto* c : arr->getClips()) out.push_back (c);
        std::sort (out.begin(), out.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
        return out;
    }

    float faderValue (double db)
    {
        return db <= silentDb + 1.0 ? 0.0f : te::decibelsToVolumeFaderPosition ((float) db);
    }
}

juce::String dbText (double db)
{
    if (db <= silentDb + 1.0) return "silent";
    if (std::abs (db) < 0.05) return "normal";
    return (db > 0 ? "+" : "") + juce::String (db, std::abs (db - std::round (db)) < 0.05 ? 0 : 1) + " dB";
}

double levelDb (te::Clip& section, const te::Track& track)
{
    const auto m = parse (section.state[levelsId].toString());
    const auto it = m.find (track.itemID.toString());
    return it != m.end() ? it->second : 0.0;
}

void setLevelDb (te::Clip& section, te::AudioTrack& track, double db)
{
    auto m = parse (section.state[levelsId].toString());
    m[track.itemID.toString()] = db <= -30.5 ? silentDb : juce::jlimit (-30.0, 12.0, db);
    const auto text = format (m);
    if (text.isEmpty()) section.state.removeProperty (levelsId, &section.edit.getUndoManager());
    else                section.state.setProperty (levelsId, text, &section.edit.getUndoManager());
    rebuild (track);
}

bool hasLevels (te::AudioTrack& track)
{
    for (auto* s : sections (track.edit))
        if (std::abs (levelDb (*s, track)) > 0.01) return true;
    return false;
}

te::VolumeAndPanPlugin* levelsPlugin (te::AudioTrack& track)
{
    for (auto* p : track.pluginList.getPlugins())
        if (auto* v = dynamic_cast<te::VolumeAndPanPlugin*> (p); v != nullptr && (bool) v->state.getProperty (stageId, false))
            return v;
    return nullptr;
}

void rebuild (te::AudioTrack& track)
{
    auto& edit = track.edit;
    auto* um = &edit.getUndoManager();

    // The level all through the song: 0 dB between and outside sections
    struct Span { te::TimePosition start, end; double db; };
    std::vector<Span> spans;
    for (auto* s : sections (edit))
    {
        const auto db = levelDb (*s, track);
        if (std::abs (db) > 0.01) spans.push_back ({ s->getPosition().getStart(), s->getPosition().getEnd(), db });
    }

    auto* stage = levelsPlugin (track);
    if (spans.empty())
    {
        if (stage != nullptr) stage->deleteFromParent();
        return;
    }
    if (stage == nullptr)
    {
        auto p = Mixing::createBuiltIn (edit, te::VolumeAndPanPlugin::xmlTypeName);
        stage = dynamic_cast<te::VolumeAndPanPlugin*> (p.get());
        if (stage == nullptr) return;
        stage->state.setProperty (stageId, true, um);
        // Just before the track's own fader
        int index = track.pluginList.getPlugins().size();
        if (auto* fader = track.getVolumePlugin())
            index = juce::jmax (0, track.pluginList.getPlugins().indexOf (fader));
        track.pluginList.insertPlugin (p, index, nullptr);
        stage = levelsPlugin (track);
        if (stage == nullptr) return;
    }

    auto& curve = stage->volParam->getCurve();
    curve.clear (um);
    double current = 0.0;
    auto change = [&] (te::TimePosition t, double to)
    {
        if (std::abs (to - current) < 0.01) return;
        const auto before = t - te::TimeDuration::fromSeconds (ramp);
        if (before.inSeconds() > 0.0) curve.addPoint (before, faderValue (current), 0.0f, um);
        curve.addPoint (juce::jmax (te::TimePosition(), t), faderValue (to), 0.0f, um);
        current = to;
    };
    curve.addPoint (te::TimePosition(), faderValue (0.0), 0.0f, um);
    for (size_t i = 0; i < spans.size(); ++i)
    {
        change (spans[i].start, spans[i].db);
        const bool joined = i + 1 < spans.size() && std::abs ((spans[i + 1].start - spans[i].end).inSeconds()) < 0.001;
        if (! joined) change (spans[i].end, 0.0);
    }
}

void rebuildAll (te::Edit& edit)
{
    for (auto* t : te::getAudioTracks (edit))
        if (hasLevels (*t) || levelsPlugin (*t) != nullptr)
            rebuild (*t);
}

juce::String signature (te::Edit& edit)
{
    juce::String s;
    for (auto* c : sections (edit))
        s << c->getPosition().getStart().inSeconds() << ":" << c->getPosition().getEnd().inSeconds() << ":" << c->state[levelsId].toString() << "|";
    return s;
}

int bandStrength (const te::Clip& section)
{
    return juce::jlimit (0, 3, (int) section.state.getProperty (bandId, 0));
}

void setBandStrength (te::Clip& section, int strength)
{
    if (strength <= 0) section.state.removeProperty (bandId, &section.edit.getUndoManager());
    else               section.state.setProperty (bandId, juce::jlimit (1, 3, strength), &section.edit.getUndoManager());
}

juce::String bandStrengthName (int s)
{
    switch (s)
    {
        case 1:  return "Soft";
        case 2:  return "Full";
        case 3:  return "Stops (the band rests)";
        default: return "Automatic (as the section's name says)";
    }
}
}
