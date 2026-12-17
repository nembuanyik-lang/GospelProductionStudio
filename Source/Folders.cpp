#include "Folders.h"
#include "Mixing.h"

namespace Folders
{
namespace
{
    const juce::Identifier listId ("GPS_FOLDERS"), folderId ("FOLDER"), idId ("id"), nameId ("name"), colourId ("colour"),
                           openId ("open"), trackFolderId ("gpsFolder");

    juce::UndoManager* um (te::Edit& e)       { return &e.getUndoManager(); }

    juce::ValueTree listOf (te::Edit& edit, bool create)
    {
        auto l = edit.state.getChildWithName (listId);
        if (! l.isValid() && create)
        {
            l = juce::ValueTree (listId);
            edit.state.appendChild (l, um (edit));
        }
        return l;
    }

    juce::ValueTree nodeOf (te::Edit& edit, const juce::String& id)
    {
        auto l = listOf (edit, false);
        return l.isValid() ? l.getChildWithProperty (idId, id) : juce::ValueTree();
    }

    // The colours folders get in turn
    juce::Colour colourFor (int i)
    {
        const juce::uint32 c[] = { 0xff8c6fd9, 0xff4fb286, 0xffd9a441, 0xff5b8def, 0xffc8648c, 0xff50a8c8 };
        return juce::Colour (c[i % 6]);
    }

    juce::Array<te::AudioTrack*> songTracks (te::Edit& e)   { return Mixing::getSongTracks (e); }

    void moveAfter (te::Edit& edit, te::AudioTrack& t, te::Track& after)
    {
        if (&t != &after) edit.moveTrack (&t, te::TrackInsertPoint (after, false));
    }

    void moveBefore (te::Edit& edit, te::AudioTrack& t, te::Track& before)
    {
        if (&t != &before) edit.moveTrack (&t, te::TrackInsertPoint (before, true));
    }

    // Puts the folder's tracks together, in song order, where its first track is
    void gather (te::Edit& edit, const juce::String& id)
    {
        auto list = members (edit, id);
        for (int i = 1; i < list.size(); ++i)
            moveAfter (edit, *list[i], *list[i - 1]);
    }
}

std::vector<Folder> get (te::Edit& edit)
{
    std::vector<Folder> out;
    auto l = listOf (edit, false);
    for (auto f : l)
        out.push_back ({ f[idId].toString(), f[nameId].toString(), juce::Colour::fromString (f[colourId].toString()), (bool) f.getProperty (openId, true) });
    return out;
}

bool find (te::Edit& edit, const juce::String& id, Folder& out)
{
    for (auto& f : get (edit))
        if (f.id == id) { out = f; return true; }
    return false;
}

juce::String folderOf (const te::Track& t)
{
    return t.state[trackFolderId].toString();
}

juce::Array<te::AudioTrack*> members (te::Edit& edit, const juce::String& id)
{
    juce::Array<te::AudioTrack*> out;
    if (id.isEmpty()) return out;
    for (auto* t : songTracks (edit))
        if (folderOf (*t) == id) out.add (t);
    return out;
}

std::vector<Row> rows (te::Edit& edit, bool hideShut)
{
    std::vector<Row> out;
    const auto folders = get (edit);
    juce::StringArray done;
    for (auto* t : songTracks (edit))
    {
        const auto f = folderOf (*t);
        const auto it = std::find_if (folders.begin(), folders.end(), [&f] (const Folder& x) { return x.id == f; });
        if (f.isEmpty() || it == folders.end())
        {
            out.push_back ({ t, {} });
            continue;
        }
        if (done.contains (f)) continue;
        done.add (f);
        out.push_back ({ nullptr, f });
        if (it->open || ! hideShut)
            for (auto* m : members (edit, f))
                out.push_back ({ m, f });
    }
    return out;
}

juce::String create (te::Edit& edit, const juce::String& name, const juce::Array<te::AudioTrack*>& tracks)
{
    auto l = listOf (edit, true);
    const auto id = juce::Uuid().toString().substring (0, 8);
    juce::ValueTree f (folderId);
    f.setProperty (idId, id, nullptr);
    f.setProperty (nameId, name.isNotEmpty() ? name : juce::String ("Folder"), nullptr);
    f.setProperty (colourId, colourFor (l.getNumChildren()).toString(), nullptr);
    f.setProperty (openId, true, nullptr);
    l.appendChild (f, um (edit));

    // In song order, from the first of them, out of any folder they were in
    auto ordered = songTracks (edit);
    ordered.removeIf ([&tracks] (te::AudioTrack* t) { return ! tracks.contains (t); });
    for (auto* t : ordered)
        t->state.setProperty (trackFolderId, id, um (edit));
    gather (edit, id);
    tidy (edit);
    return id;
}

void addTo (te::Edit& edit, te::AudioTrack& t, const juce::String& id)
{
    auto list = members (edit, id);
    list.removeFirstMatchingValue (&t);
    t.state.setProperty (trackFolderId, id, um (edit));
    if (! list.isEmpty())
        moveAfter (edit, t, *list.getLast());
    tidy (edit);
}

void takeOut (te::Edit& edit, te::AudioTrack& t)
{
    const auto id = folderOf (t);
    if (id.isEmpty()) return;
    auto list = members (edit, id);
    t.state.removeProperty (trackFolderId, um (edit));
    list.removeFirstMatchingValue (&t);
    if (! list.isEmpty())
        moveAfter (edit, t, *list.getLast());
    tidy (edit);
}

void rename (te::Edit& edit, const juce::String& id, const juce::String& name)
{
    if (auto f = nodeOf (edit, id); f.isValid() && name.trim().isNotEmpty())
        f.setProperty (nameId, name.trim(), um (edit));
}

void setColour (te::Edit& edit, const juce::String& id, juce::Colour c)
{
    if (auto f = nodeOf (edit, id); f.isValid())
        f.setProperty (colourId, c.toString(), um (edit));
}

void setOpen (te::Edit& edit, const juce::String& id, bool open)
{
    // Opening and shutting is a view change: no undo step of its own
    if (auto f = nodeOf (edit, id); f.isValid())
        f.setProperty (openId, open, nullptr);
}

void removeFolder (te::Edit& edit, const juce::String& id)
{
    for (auto* t : members (edit, id))
        t->state.removeProperty (trackFolderId, um (edit));
    if (auto f = nodeOf (edit, id); f.isValid())
        f.getParent().removeChild (f, um (edit));
}

void tidy (te::Edit& edit)
{
    auto l = listOf (edit, false);
    if (! l.isValid()) return;
    for (int i = l.getNumChildren(); --i >= 0;)
        if (members (edit, l.getChild (i)[idId].toString()).isEmpty())
            l.removeChild (i, um (edit));
    // A track whose folder is gone is simply not in a folder
    for (auto* t : songTracks (edit))
        if (const auto f = folderOf (*t); f.isNotEmpty() && ! nodeOf (edit, f).isValid())
            t->state.removeProperty (trackFolderId, um (edit));
}

//==============================================================================
void moveTrack (te::Edit& edit, te::AudioTrack& t, int direction)
{
    const auto list = rows (edit, false);
    int index = -1;
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].track == &t) index = i;
    if (index < 0) return;
    const auto mine = folderOf (t);

    if (mine.isNotEmpty())
    {
        auto group = members (edit, mine);
        const auto pos = group.indexOf (&t);
        if (direction < 0 && pos == 0)                  { takeOut (edit, t); moveBefore (edit, t, *members (edit, mine).getFirst()); return; }
        if (direction > 0 && pos == group.size() - 1)   { takeOut (edit, t); return; }
        if (direction < 0) moveBefore (edit, t, *group[pos - 1]);
        else               moveAfter (edit, t, *group[pos + 1]);
        return;
    }

    // Outside a folder: step over the neighbouring track, or over a whole folder
    const auto target = index + direction;
    if (! juce::isPositiveAndBelow (target, (int) list.size())) return;
    const auto& next = list[(size_t) target];
    const auto nextFolder = next.track == nullptr ? next.folder : folderOf (*next.track);
    if (nextFolder.isNotEmpty())
    {
        auto group = members (edit, nextFolder);
        if (group.isEmpty()) return;
        if (direction < 0) moveBefore (edit, t, *group.getFirst());
        else               moveAfter (edit, t, *group.getLast());
        return;
    }
    if (direction < 0) moveBefore (edit, t, *next.track);
    else               moveAfter (edit, t, *next.track);
}

void moveFolder (te::Edit& edit, const juce::String& id, int direction)
{
    auto group = members (edit, id);
    if (group.isEmpty()) return;
    const auto list = rows (edit, false);
    int first = -1, last = -1;
    for (int i = 0; i < (int) list.size(); ++i)
        if ((list[(size_t) i].track == nullptr && list[(size_t) i].folder == id) || (list[(size_t) i].track != nullptr && folderOf (*list[(size_t) i].track) == id))
        {
            if (first < 0) first = i;
            last = i;
        }
    const auto target = direction < 0 ? first - 1 : last + 1;
    if (! juce::isPositiveAndBelow (target, (int) list.size())) return;
    const auto& next = list[(size_t) target];
    const auto nextFolder = next.track == nullptr ? next.folder : folderOf (*next.track);

    // The neighbour (a track, or a whole folder) moves to the other side of this folder
    juce::Array<te::AudioTrack*> others;
    if (nextFolder.isNotEmpty()) others = members (edit, nextFolder);
    else                         others.add (next.track);
    if (direction < 0)
        for (int i = others.size(); --i >= 0;) moveAfter (edit, *others[i], *group.getLast());
    else
        for (auto* o : others) moveBefore (edit, *o, *group.getFirst());
}

//==============================================================================
bool allMuted (te::Edit& edit, const juce::String& id)
{
    auto list = members (edit, id);
    if (list.isEmpty()) return false;
    for (auto* t : list) if (! t->isMuted (false)) return false;
    return true;
}

void setMuted (te::Edit& edit, const juce::String& id, bool m)
{
    for (auto* t : members (edit, id)) t->setMute (m);
}

bool anySolo (te::Edit& edit, const juce::String& id)
{
    for (auto* t : members (edit, id)) if (t->isSolo (false)) return true;
    return false;
}

void setSolo (te::Edit& edit, const juce::String& id, bool s)
{
    for (auto* t : members (edit, id)) t->setSolo (s);
}

juce::String signature (te::Edit& edit)
{
    juce::String s;
    for (auto& f : get (edit))
        s << f.id << (f.open ? "+" : "-") << f.name.hashCode() << f.colour.toString() << ";";
    for (auto* t : songTracks (edit))
        s << folderOf (*t) << ",";
    return s;
}
}
