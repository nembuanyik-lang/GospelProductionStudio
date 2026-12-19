#pragma once

#include "SongListPanel.h"
#include "SongEditor.h"
#include "PsalmistWindow.h"

//==============================================================================
//  Song Library page: list on the left, the selected song on the right.
//==============================================================================
class LibraryPage final : public juce::Component
{
public:
    LibraryPage (SongLibrary& lib, MemoRecorder& memo)
        : library (lib), listPanel (lib), editor (lib, memo)
    {
        listPanel.onPsalmist = [this]
        {
            juce::Component::SafePointer<LibraryPage> safe (this);
            PsalmistWindow::showMenu (listPanel.getPsalmistButton(), library, listPanel.getSelectedId(),
                                      [safe] { if (safe != nullptr) safe->editor.flush(); },
                                      [safe] (const juce::String& id) { if (safe != nullptr) { safe->listPanel.refresh(); safe->listPanel.selectSong (id); } });
        };

        listPanel.onSongSelected = [this] (const juce::String& id)
        {
            if (id.isEmpty())
                editor.clear();
            else
                editor.loadSong (id);
        };

        listPanel.onSongCreated = [this] (const juce::String&)
        {
            editor.focusTitle();
        };

        editor.onSongDeleted = [this] (const juce::String& id)
        {
            if (onSongDeleted)
                onSongDeleted (id);
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<LibraryPage> (this)]
                                             { if (safe != nullptr) safe->listPanel.selectFirst(); });
        };

        editor.onOpenInStudio = [this] (const juce::String& id)
        {
            if (onOpenInStudio)
                onOpenInStudio (id);
        };

        addAndMakeVisible (listPanel);
        addAndMakeVisible (editor);

        listPanel.selectFirst();
    }

    void flush()   { editor.flush(); }

    // 1.41: a Psalmist file that came from the phone remote: the usual import window
    void importPsalmistFile (const juce::File& file)
    {
        juce::Component::SafePointer<LibraryPage> safe (this);
        PsalmistWindow::importFile (listPanel.getPsalmistButton(), library, file,
                                    [safe] (const juce::String& id) { if (safe != nullptr) { safe->listPanel.refresh(); safe->listPanel.selectSong (id); } });
    }
    void selectSong (const juce::String& id)   { listPanel.selectSong (id); }

    std::function<void (const juce::String& id)> onOpenInStudio, onSongDeleted;

    void resized() override
    {
        auto area = getLocalBounds();
        listPanel.setBounds (area.removeFromLeft (juce::jlimit (300, 380, getWidth() / 3)));
        editor.setBounds (area);
    }

private:
    SongLibrary&  library;
    SongListPanel listPanel;
    SongEditor    editor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryPage)
};
