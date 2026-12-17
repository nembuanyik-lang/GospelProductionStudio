#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

//==============================================================================
//  Smooth scrolling (1.26)
//
//  Laptop touchpads send many small wheel messages (and keep sending after the
//  fingers lift), while a mouse wheel sends one bigger step per notch. The old
//  code treated every message as a full step, so a light two-finger touch could
//  fly to the other end of the song, and a tap beside a thin scroll bar thumb
//  kept paging while the touchpad held the "button" down.
//
//  - deltas are clamped and scaled so one notch moves about one track,
//  - zoom grows with how far you scroll instead of 15 % per message,
//  - whole-step views (drum grid) add small touches up before stepping,
//  - a click beside the scroll bar thumb glides half a page, once.
//==============================================================================
namespace SmoothScroll
{
    // One mouse-wheel notch on Windows is about 0.47.
    constexpr float notch = 0.47f;

    // Keep one message from moving more than about two notches.
    inline float clampDelta (float d)       { return juce::jlimit (-2.0f * notch, 2.0f * notch, d); }

    // Zoom by 'perNotch' for each notch, less for the small touchpad steps.
    inline double zoomFactor (float deltaY, double perNotch)
    {
        return std::pow (perNotch, (double) juce::jlimit (-1.5f, 1.5f, deltaY / notch));
    }

    // Adds small touchpad movements up; returns whole steps (one per notch).
    struct Stepper
    {
        float total = 0.0f;
        juce::uint32 last = 0;

        int take (float delta)
        {
            const auto now = juce::Time::getMillisecondCounter();
            if (now - last > 400 || (delta > 0.0f) != (total > 0.0f))
                total = 0.0f;                                   // a new gesture, or a change of direction
            last = now;

            total += clampDelta (delta);
            const auto steps = (int) (total / (notch * 0.8f));
            total -= (float) steps * notch * 0.8f;
            return steps;
        }
    };

    //==========================================================================
    //  A scroll bar that never runs away: dragging the thumb works as usual, a
    //  click beside it moves half a page once (no repeat while held).
    //==========================================================================
    class GentleScrollBar : public juce::ScrollBar
    {
    public:
        explicit GentleScrollBar (bool isVertical) : juce::ScrollBar (isVertical) {}

        std::function<void (int direction)> onPageClick;        // -1 back/up, +1 forward/down

        juce::Range<int> thumbRange()
        {
            auto& lf = getLookAndFeel();
            const auto length = isVertical() ? getHeight() : getWidth();
            const auto buttons = lf.areScrollbarButtonsVisible() ? juce::jmin (lf.getScrollbarButtonSize (*this), length / 2) : 0;
            const auto minThumb = lf.getMinimumScrollbarThumbSize (*this);

            if (length < 32 + minThumb)
                return { length / 2, length / 2 };

            const auto areaStart = buttons, areaSize = length - 2 * buttons;
            const auto total = getRangeLimit().getLength(), visible = getCurrentRangeSize();

            auto size = juce::roundToInt (total > 0.0 ? visible * areaSize / total : (double) areaSize);
            if (size < minThumb) size = juce::jmin (minThumb, areaSize - 1);
            size = juce::jmin (size, areaSize);

            auto start = areaStart;
            if (total > visible)
                start += juce::roundToInt ((getCurrentRangeStart() - getMinimumRangeLimit()) * (areaSize - size) / (total - visible));

            return { start, start + size };
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto pos = isVertical() ? e.y : e.x;
            const auto thumb = thumbRange();

            if (thumb.isEmpty() || (pos >= thumb.getStart() - 3 && pos < thumb.getEnd() + 3))
            {
                besideThumb = false;
                juce::ScrollBar::mouseDown (e);
                return;
            }

            besideThumb = true;
            const auto direction = pos < thumb.getStart() ? -1 : 1;
            if (onPageClick)
                onPageClick (direction);
            else
                setCurrentRangeStart (getCurrentRangeStart() + direction * getCurrentRangeSize() * 0.5);
        }

        void mouseDrag (const juce::MouseEvent& e) override     { if (! besideThumb) juce::ScrollBar::mouseDrag (e); }
        void mouseUp (const juce::MouseEvent& e) override       { if (! besideThumb) juce::ScrollBar::mouseUp (e); besideThumb = false; }

    private:
        bool besideThumb = false;
    };
}
