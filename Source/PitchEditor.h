#pragma once

#include "PitchEdit.h"
#include "StudioEngine.h"

//==============================================================================
//  The pitch editor window (1.34): a sung recording as notes on a keyboard grid.
//  Drag a note up or down, double-click it to put it on the key, straighten its
//  wobble. Changes are heard a moment later; the recording as sung is kept.
//==============================================================================
namespace PitchEditor
{
    // keyAt: the song's key at a moment of the song (seconds), key changes included
    // tuneAll: open with every note already corrected to the key ("Tune the whole recording")
    void open (StudioEngine&, te::WaveAudioClip&, std::function<Theory::Key (double songSeconds)> keyAt, bool tuneAll);
    void closeAll();
    bool isOpenFor (const te::WaveAudioClip&);
}
