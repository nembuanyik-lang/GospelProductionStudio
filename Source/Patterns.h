#pragma once
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Patterns (1.7), from FL Studio: a MIDI clip made into a pattern is linked
//  to its copies. Change the notes in one copy and every copy changes.
//  "Make this copy unique" breaks the link for one copy.
//==============================================================================
namespace Patterns
{
    bool isPattern (const te::Clip&);
    juce::String idOf (const te::Clip&);
    juce::String nameOf (te::Edit&, const juce::String& patternId);       // "Pattern 2"
    std::vector<te::MidiClip*> copiesOf (te::Edit&, const juce::String& patternId);

    juce::String makePattern (te::MidiClip&);       // returns its name ("Pattern 3")
    void makeUnique (te::MidiClip&);
    int repeat (te::MidiClip&, int times);           // copies placed one after another; times < 0: to the end of the song
    void syncFrom (te::MidiClip&);                   // copy this clip's notes to its pattern's other copies

    // The right-click menu of a MIDI clip
    void addClipMenu (juce::PopupMenu&, te::Clip&, int firstItemId);
    juce::String handleClipMenu (int itemId, int firstItemId, te::Clip&);

    // Keeps the copies of each pattern the same while you edit (one per open song)
    class Sync final : private juce::ValueTree::Listener, private juce::AsyncUpdater
    {
    public:
        explicit Sync (te::Edit&);
        ~Sync() override;
        void flush();                                // sync now instead of a moment later (tests)

    private:
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
        void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree&) override;
        void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree&, int) override;
        void consider (juce::ValueTree);
        void handleAsyncUpdate() override;

        te::Edit& edit;
        juce::Array<juce::ValueTree> dirty;
        bool syncing = false;
    };
}
