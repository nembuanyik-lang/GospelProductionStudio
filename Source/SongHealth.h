#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/** 1.48: what is missing in a song (a sound file, a sound pack, a plugin, a recording), found when it opens,
    so it can be said plainly instead of only in small grey letters under the track's name. */
namespace SongHealth
{
    struct Problem
    {
        enum class Kind { sfzMissing, notDownloaded, couldNotLoad, pluginMissing, recordingMissing };
        Kind kind;
        te::AudioTrack* track = nullptr;
        juce::String trackName, what;        // "Brass Section", "All Brass Marcato.sfz"
        juce::File file;                     // the missing file, when there is one
        int count = 1;                       // recordings: how many clips use this missing file
    };

    /** True while sound packs or plugins are still loading (the check waits for them) */
    bool stillLoading (te::Edit&);

    std::vector<Problem> find (te::Edit&);

    /** One line per problem, in plain words, with what to do */
    juce::String describe (const std::vector<Problem>&);

    /** Points a missing SFZ sound at a file you found; true when it loads from there */
    bool relinkSfz (Problem&, const juce::File& newFile);

    /** Points missing recordings at the folder they were moved to (by file name); returns how many were found */
    int relinkRecordings (te::Edit&, const juce::File& folder);
}
