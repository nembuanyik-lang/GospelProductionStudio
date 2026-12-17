#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Track folders (1.27)
//
//  A big song has many tracks: lead, alto, tenor, soprano, piano, organ, bass,
//  drums, percussion, strings, brass... A folder groups some of them ("Choir",
//  "Band") under one line that folds shut, so a 1366x768 screen shows what you
//  are working on. A shut folder still shows where its tracks play.
//
//  Folders only organise the view: the sound is not changed. The folder's M and
//  S mute or solo all its tracks; "Send to a bus" gives them one fader and
//  shared effects (Mixing's group buses).
//
//  Stored in the song: the folders in edit.state (GPS_FOLDERS), each track's
//  folder as a property on the track. Everything has undo.
//==============================================================================
namespace Folders
{
    struct Folder { juce::String id, name; juce::Colour colour; bool open = true; };

    std::vector<Folder> get (te::Edit&);
    bool find (te::Edit&, const juce::String& id, Folder& out);
    juce::String folderOf (const te::Track&);                          // empty: not in a folder
    juce::Array<te::AudioTrack*> members (te::Edit&, const juce::String& id);   // in song order

    // What the track list shows, top to bottom: a folder line (track == nullptr), then its tracks
    struct Row { te::AudioTrack* track = nullptr; juce::String folder; };
    std::vector<Row> rows (te::Edit&, bool hideShutFolders);

    juce::String create (te::Edit&, const juce::String& name, const juce::Array<te::AudioTrack*>& tracks);   // returns its id
    void addTo (te::Edit&, te::AudioTrack&, const juce::String& id);  // the track moves next to the folder's others
    void takeOut (te::Edit&, te::AudioTrack&);                        // it moves just below the folder
    void rename (te::Edit&, const juce::String& id, const juce::String& name);
    void setColour (te::Edit&, const juce::String& id, juce::Colour);
    void setOpen (te::Edit&, const juce::String& id, bool open);
    void removeFolder (te::Edit&, const juce::String& id);            // the tracks stay, out of any folder
    void tidy (te::Edit&);                                             // forgets folders with no tracks

    // Move a track (or a whole folder) up or down as the list shows it: a track at the edge of its
    // folder leaves it; a track outside jumps over a folder in one step.
    void moveTrack (te::Edit&, te::AudioTrack&, int direction);
    void moveFolder (te::Edit&, const juce::String& id, int direction);

    bool allMuted (te::Edit&, const juce::String& id);
    void setMuted (te::Edit&, const juce::String& id, bool);
    bool anySolo (te::Edit&, const juce::String& id);
    void setSolo (te::Edit&, const juce::String& id, bool);

    juce::String signature (te::Edit&);                                // changes when the view must be rebuilt
}
