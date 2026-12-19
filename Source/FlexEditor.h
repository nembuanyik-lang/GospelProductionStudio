#pragma once

#include "Flex.h"
#include "StudioEngine.h"

//==============================================================================
//  The Flex Time window (1.36): a recording's waveform with a marker at the
//  start of every note, word and hit. Drag a marker to move that note; only the
//  sound around it stretches. "Line up" puts the selected notes on the beat grid.
//==============================================================================
namespace FlexEditor
{
    void open (StudioEngine&, te::WaveAudioClip&);
    void closeAll();
    bool isOpenFor (const te::WaveAudioClip&);
}
