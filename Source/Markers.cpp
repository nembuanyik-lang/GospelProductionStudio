#include "Markers.h"

namespace Markers
{
static const juce::Identifier listId ("GPS_MARKERS"), markerId ("MARKER"), beatId ("beat"), nameId ("name");

std::vector<Marker> get (te::Edit& edit)
{
    std::vector<Marker> out;
    auto tree = edit.state.getChildWithName (listId);
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto v = tree.getChild (i);
        if (v.hasType (markerId))
            out.push_back ({ (double) v.getProperty (beatId, 0.0), v.getProperty (nameId).toString(), v });
    }
    std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.beat < b.beat; });
    return out;
}

juce::ValueTree add (te::Edit& edit, double beat, const juce::String& name)
{
    auto tree = edit.state.getOrCreateChildWithName (listId, &edit.getUndoManager());
    juce::ValueTree v (markerId);
    v.setProperty (beatId, juce::jmax (0.0, beat), nullptr);
    v.setProperty (nameId, name.isNotEmpty() ? name : "Marker " + juce::String (tree.getNumChildren() + 1), nullptr);
    tree.appendChild (v, &edit.getUndoManager());
    return v;
}

void remove (te::Edit& edit, juce::ValueTree node)
{
    auto tree = edit.state.getChildWithName (listId);
    if (tree.isValid() && node.isAChildOf (tree))
        tree.removeChild (node, &edit.getUndoManager());
}

void clear (te::Edit& edit)
{
    auto tree = edit.state.getChildWithName (listId);
    if (tree.isValid())
        tree.removeAllChildren (&edit.getUndoManager());
}

void shiftFrom (te::Edit& edit, double at, double beats)
{
    auto tree = edit.state.getChildWithName (listId);
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        auto v = tree.getChild (i);
        const double b = v.getProperty (beatId, 0.0);
        if (b >= at - 1.0e-6)
            v.setProperty (beatId, b + beats, &edit.getUndoManager());
    }
}
}
