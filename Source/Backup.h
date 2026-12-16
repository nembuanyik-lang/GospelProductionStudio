#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class SongLibrary;

//==============================================================================
//  Backups away from the laptop (1.20): every song folder (song, recordings,
//  lyrics, voice memo, versions) copied to a folder you choose: a USB drive,
//  or the Google Drive / OneDrive folder on the laptop. Only what changed is
//  copied, nothing is ever deleted from the backup. Automatic after saving.
//==============================================================================
namespace Backup
{
    juce::File getFolder();                 // where backups go (empty: not chosen yet)
    void setFolder (const juce::File&);
    bool isAutomatic();
    void setAutomatic (bool);
    juce::Time lastBackupTime();
    juce::File destinationFor (const juce::File& backupFolder, const juce::File& songFolder);

    // Copies one song into the backup: only new or changed files. Returns how many files were copied,
    // or -1 when the backup folder is not there (a USB drive not plugged in).
    int backupSong (const juce::File& songFolder, const juce::File& backupFolder);

    // All songs, now (on a background thread); the report comes back on the message thread
    void backupAll (const juce::File& songsRoot, std::function<void (const juce::String& report)> done);

    // A song was saved: backed up a little later (several saves in a row make one backup)
    void songSaved (const juce::File& songFolder);

    void showWindow (SongLibrary&);
}
