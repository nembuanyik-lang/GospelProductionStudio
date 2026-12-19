#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SongLibrary.h"

//==============================================================================
//  The "Psalmist" button in the Song Library: a small menu, the import window
//  (choose which songs to bring in) and sending a song back.
//==============================================================================
namespace PsalmistWindow
{
    void showMenu (juce::Component& button, SongLibrary&, const juce::String& selectedSongId,
                   std::function<void()> saveEditsFirst, std::function<void (const juce::String& id)> selectSong);

    void chooseFileAndImport (juce::Component& owner, SongLibrary&, std::function<void (const juce::String& id)> selectSong);
    void importFile (juce::Component& owner, SongLibrary&, const juce::File&, std::function<void (const juce::String& id)> selectSong);
    void sendToPsalmist (juce::Component& owner, SongLibrary&, const juce::String& songId);
}
