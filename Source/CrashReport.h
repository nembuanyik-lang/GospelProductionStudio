#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
//  Problem reports (1.27)
//
//  If the app ever closes by itself, the moment it fails it writes a report:
//  the version, the computer, the song that was open, the last things you did
//  (clicks, pages, songs, plugins, exports) and where in the program it failed,
//  including the name of a plugin when a plugin caused it. The next time the app
//  starts, the "welcome back" message offers to show and copy it, so it can be
//  pasted into WhatsApp or an email for whoever fixes the app.
//
//  The last things you did are also kept in a small diary on disk, so a freeze
//  (when you had to end the app) or a power cut still leaves a trace. Help >
//  "Report a problem" makes a report at any time.
//
//  Nothing is sent anywhere by itself.
//==============================================================================
namespace CrashReport
{
    void install (const juce::String& version);     // as early as possible (Main::initialise)
    void uninstall();                                // on a normal close

    void note (const juce::String& what);           // "Opened song: Here I Am to Worship", "Export: MP3"
    void setContext (const juce::String& key, const juce::String& value);   // "song", "audio device"... (latest wins)

    juce::File folder();                            // ...\GospelProductionStudio\Reports
    juce::File newestUnseenCrash();                 // a report from a crash not shown yet, or none
    void markSeen (const juce::File&);

    juce::String buildReport (const juce::String& why);   // now, on request (also used after a freeze)
    void writeNow (const juce::String& why);               // also called for unhandled C++ exceptions

    // The window: the report, "Copy", "Open the folder", "Close"
    void showWindow (const juce::String& title, const juce::String& text);
    void reportAProblem();                          // Help > Report a problem
}
