#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

//==============================================================================
//  Levels and band strength per section (1.29)
//
//  "The strings softer in the verse, louder in the chorus": each section can
//  set each track a little softer or louder (or silent). The setting is kept
//  on the section, so it moves and copies with it, and it is played by a gain
//  stage of its own on the track ("Section levels", just before the fader).
//  The fader and the Mixer stay free to balance the whole song.
//
//  Each section can also tell the band how to play there: as its name says
//  (Automatic), Soft, Full, or Stop (the band rests).
//==============================================================================
namespace SectionMix
{
    constexpr double silentDb = -100.0;

    // A track's level in a section, in dB from its normal level (0 = unchanged, silentDb = silent)
    double levelDb (te::Clip& section, const te::Track&);
    void setLevelDb (te::Clip& section, te::AudioTrack&, double db);    // writes it and updates the track's sound
    bool hasLevels (te::AudioTrack&);                                   // any section changes this track

    // Rebuilds the track's "Section levels" stage from its sections (call after sections move)
    void rebuild (te::AudioTrack&);
    void rebuildAll (te::Edit&);
    juce::String signature (te::Edit&);                                 // changes when sections or their levels change

    te::VolumeAndPanPlugin* levelsPlugin (te::AudioTrack&);             // nullptr: no section changes this track

    // The band in this section: 0 automatic, 1 soft, 2 full, 3 stops
    int bandStrength (const te::Clip& section);
    void setBandStrength (te::Clip& section, int strength);
    juce::String bandStrengthName (int);

    juce::String dbText (double db);                                    // "-4 dB", "+3 dB", "silent", "normal"
}
