#include "FlexEditor.h"
#include "StudioLookAndFeel.h"
#include "BackgroundWork.h"

namespace FlexEditor
{
namespace
{
    using namespace StudioColours;

    class Editor final : public juce::Component, private juce::Timer
    {
    public:
        Editor (StudioEngine& e, te::WaveAudioClip& c) : engine (e), clipRef (&c), clip (&c)
        {
            setWantsKeyboardFocus (true);
            auto setupButton = [this] (juce::TextButton& b, const juce::String& tip)
            {
                b.setTooltip (tip);
                b.setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            };
            setupButton (lineUpSelected, "Move the selected notes onto the nearest line of the grid (as much as \"How much\" says)");
            setupButton (lineUpAll, "Move every note onto the nearest line of the grid");
            setupButton (asPlayed, "The selected notes back where they were played (all notes if none is selected)");
            setupButton (undoButton, "Undo your last change in this window (Ctrl+Z)");
            setupButton (playButton, "Play or stop the song (Space). Changes are heard a moment after you make them");
            setupButton (closeButton, "Close Flex Time (your changes stay)");
            lineUpSelected.onClick = [this] { lineUp (false); };
            lineUpAll.onClick = [this] { lineUp (true); };
            asPlayed.onClick = [this] { backAsPlayed(); };
            undoButton.onClick = [this] { undo(); };
            playButton.onClick = [this] { engine.togglePlay(); grabKeyboardFocus(); };
            closeButton.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->closeButtonPressed(); };

            grid.addItemList ({ "1/4 notes", "1/8 notes", "1/16 notes", "1/8 triplets", "1/16 triplets" }, 1);
            grid.setSelectedItemIndex (1, juce::dontSendNotification);
            grid.setTooltip ("The grid the notes line up to (and snap to while you drag)");
            grid.onChange = [this] { repaint(); };
            grid.setWantsKeyboardFocus (false);
            addAndMakeVisible (grid);

            strength.setSliderStyle (juce::Slider::LinearHorizontal);
            strength.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 22);
            strength.setRange (0.0, 100.0, 1.0);
            strength.setTextValueSuffix (" %");
            strength.setValue (100.0, juce::dontSendNotification);
            strength.setTooltip ("How far the notes move onto the grid: 100 % = exactly on it, 60 % = part of the way (keeps the feel)");
            strength.setWantsKeyboardFocus (false);
            addAndMakeVisible (strength);

            snap.setButtonText ("Snap to the grid while dragging");
            snap.setToggleState (true, juce::dontSendNotification);
            snap.setTooltip ("A dragged note jumps to the grid lines (hold Alt to move it freely)");
            snap.setWantsKeyboardFocus (false);
            addAndMakeVisible (snap);

            for (auto* l : { &statusLabel, &gridLabel, &howMuchLabel })
            {
                l->setFont (studioFont (13.0f));
                l->setColour (juce::Label::textColourId, textDim);
                addAndMakeVisible (l);
            }
            gridLabel.setText ("Grid", juce::dontSendNotification);
            howMuchLabel.setText ("How much", juce::dontSendNotification);
            statusLabel.setText ("Finding the start of every note...", juce::dontSendNotification);
            load();
            startTimerHz (30);
        }

        ~Editor() override { alive->store (false); }
        bool isFor (const te::WaveAudioClip& c) const { return clip == &c; }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 8);
            auto row1 = r.removeFromTop (30);
            gridLabel.setBounds (row1.removeFromLeft (40));
            grid.setBounds (row1.removeFromLeft (140).reduced (0, 2));
            row1.removeFromLeft (8);
            lineUpSelected.setBounds (row1.removeFromLeft (150).reduced (2, 0));
            lineUpAll.setBounds (row1.removeFromLeft (110).reduced (2, 0));
            row1.removeFromLeft (8);
            howMuchLabel.setBounds (row1.removeFromLeft (66));
            strength.setBounds (row1.removeFromLeft (170));
            closeButton.setBounds (row1.removeFromRight (80).reduced (2, 0));
            r.removeFromTop (6);
            auto row2 = r.removeFromTop (30);
            asPlayed.setBounds (row2.removeFromLeft (130).reduced (2, 0));
            undoButton.setBounds (row2.removeFromLeft (70).reduced (2, 0));
            playButton.setBounds (row2.removeFromLeft (80).reduced (2, 0));
            row2.removeFromLeft (8);
            snap.setBounds (row2.removeFromLeft (240));
            statusLabel.setBounds (row2);
            r.removeFromTop (6);
            area = r;
            ruler = area.removeFromTop (20);
            lane = area.removeFromTop (16);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (background);
            g.setColour (header);
            g.fillRect (ruler);
            g.setColour (juce::Colour (0xff1b1f26));
            g.fillRect (area);
            g.setColour (juce::Colour (0xff15181e));
            g.fillRect (lane);

            g.saveState();
            g.reduceClipRegion (ruler.getUnion (area).getUnion (lane));

            // The beat grid, from the song's tempo (bars stronger)
            if (auto* edit = engine.getEdit())
            {
                const auto step = gridBeats();
                auto& ts = edit->tempoSequence;
                const auto b0 = ts.toBeats (te::TimePosition::fromSeconds (juce::jmax (0.0, recordingToSong (timeLow)))).inBeats();
                const auto b1 = ts.toBeats (te::TimePosition::fromSeconds (juce::jmax (0.0, recordingToSong (timeHigh)))).inBeats();
                const auto pxPerStep = area.getWidth() * step / juce::jmax (0.01, b1 - b0);
                const double drawStep = pxPerStep < 6.0 ? 1.0 : step;
                for (double b = std::floor (b0 / drawStep) * drawStep; b <= b1; b += drawStep)
                {
                    const auto t = songToRecording (ts.toTime (te::BeatPosition::fromBeats (b)).inSeconds());
                    const auto x = timeToX (t);
                    const auto bar = ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (b)));
                    const bool onBar = bar.beats.inBeats() < 1.0e-3;
                    const bool onBeat = std::abs (b - std::round (b)) < 1.0e-3;
                    g.setColour (juce::Colours::white.withAlpha (onBar ? 0.16f : onBeat ? 0.08f : 0.04f));
                    g.drawVerticalLine ((int) x, (float) lane.getY(), (float) area.getBottom());
                    if (onBar)
                    {
                        g.setColour (textDim);
                        g.setFont (studioFont (11.0f));
                        g.drawText (juce::String (bar.bars + 1), juce::Rectangle<float> (x + 3.0f, (float) ruler.getY(), 40.0f, (float) ruler.getHeight()),
                                    juce::Justification::centredLeft);
                    }
                }
            }

            // The waveform as it will be heard
            if (! peaks.empty())
            {
                const auto mid = (float) area.getCentreY(), half = area.getHeight() * 0.45f;
                g.setColour (juce::Colour (0xff6f9bd1).withAlpha (0.85f));
                for (int x = area.getX(); x < area.getRight(); ++x)
                {
                    const auto s0 = heardToPlayed (xToTime ((float) x)), s1 = heardToPlayed (xToTime ((float) x + 1.0f));
                    int i0 = (int) (juce::jmin (s0, s1) * sampleRate / binSize), i1 = (int) (juce::jmax (s0, s1) * sampleRate / binSize);
                    i0 = juce::jlimit (0, (int) peaks.size() - 1, i0);
                    i1 = juce::jlimit (i0, (int) peaks.size() - 1, i1);
                    float p = 0.0f;
                    for (int i = i0; i <= i1; ++i) p = juce::jmax (p, peaks[(size_t) i]);
                    if (p > 0.0005f)
                        g.drawVerticalLine (x, mid - p * half, mid + p * half);
                }
            }

            // The markers: gold when moved (a faint line where it was played), white when selected
            for (size_t i = 0; i < markers.size(); ++i)
            {
                const auto& m = markers[i];
                const bool sel = std::find (selected.begin(), selected.end(), (int) i) != selected.end();
                const auto x = timeToX (m.target);
                if (x < (float) area.getX() - 4 || x > (float) area.getRight() + 4) continue;
                if (m.isMoved())
                {
                    g.setColour (juce::Colours::white.withAlpha (0.18f));
                    g.drawVerticalLine ((int) timeToX (m.source), (float) area.getY(), (float) area.getBottom());
                }
                const auto colour = sel ? juce::Colours::white : m.isMoved() ? gold : juce::Colour (0xff8fa3bf);
                g.setColour (colour.withAlpha (sel ? 1.0f : 0.8f));
                g.drawVerticalLine ((int) x, (float) lane.getY(), (float) area.getBottom());
                juce::Path handle;
                handle.addTriangle (x - 5.0f, (float) lane.getY() + 1.0f, x + 5.0f, (float) lane.getY() + 1.0f, x, (float) lane.getBottom() - 1.0f);
                g.fillPath (handle);
            }

            if (boxing)
            {
                g.setColour (gold.withAlpha (0.15f));
                g.fillRect (box);
                g.setColour (gold);
                g.drawRect (box, 1);
            }

            const auto ph = timeToX (playheadRecordingTime());
            if (ph >= (float) area.getX() && ph <= (float) area.getRight())
            {
                g.setColour (gold);
                g.drawVerticalLine ((int) ph, (float) ruler.getY(), (float) area.getBottom());
            }
            g.restoreState();

            if (source == nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (15.0f));
                g.drawText (loadError.isNotEmpty() ? loadError : juce::String ("Finding the start of every note..."), area, juce::Justification::centred);
            }
        }

        //======================================================================
        void mouseDown (const juce::MouseEvent& e) override
        {
            grabKeyboardFocus();
            if (ruler.contains (e.getPosition()))
            {
                engine.setPositionSeconds (recordingToSong (xToTime ((float) e.x)));
                return;
            }
            if (source == nullptr || ! (area.contains (e.getPosition()) || lane.contains (e.getPosition()))) return;
            const int hit = markerAt ((float) e.x);
            dragging = false;
            if (hit >= 0)
            {
                if (e.mods.isPopupMenu())
                {
                    if (std::find (selected.begin(), selected.end(), hit) == selected.end()) selected = { hit };
                    removeSelected();
                    return;
                }
                const bool isSel = std::find (selected.begin(), selected.end(), hit) != selected.end();
                if (e.mods.isCommandDown())
                {
                    if (isSel) selected.erase (std::find (selected.begin(), selected.end(), hit));
                    else selected.push_back (hit);
                }
                else if (e.mods.isShiftDown()) { if (! isSel) selected.push_back (hit); }
                else if (! isSel) selected = { hit };
                dragging = true;
                movedInDrag = false;
                dragAnchor = hit;
                dragStartX = (float) e.x;
                startTargets.clear();
                for (auto i : selected) startTargets.push_back (markers[(size_t) i].target);
            }
            else
            {
                if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) selected.clear();
                boxing = true;
                boxStart = e.getPosition();
                box = { boxStart, boxStart };
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging && ! selected.empty())
            {
                if (! movedInDrag && std::abs ((float) e.x - dragStartX) < 3.0f) return;
                if (! movedInDrag) { pushUndo(); movedInDrag = true; }
                auto delta = xToTime ((float) e.x) - xToTime (dragStartX);
                // Snap the note you hold onto the grid; the others move with it
                const auto anchorIdx = (size_t) std::distance (selected.begin(), std::find (selected.begin(), selected.end(), dragAnchor));
                if (snap.getToggleState() && ! e.mods.isAltDown() && anchorIdx < startTargets.size())
                {
                    const auto want = startTargets[anchorIdx] + delta;
                    delta = nearestGrid (want) - startTargets[anchorIdx];
                }
                // Move in order so neighbours are respected
                std::vector<size_t> order (selected.size());
                std::iota (order.begin(), order.end(), 0);
                std::sort (order.begin(), order.end(), [&] (size_t a, size_t b)
                           { return delta > 0 ? selected[a] > selected[b] : selected[a] < selected[b]; });
                for (auto k : order)
                    markers[(size_t) selected[k]].target = startTargets[k];
                for (auto k : order)
                {
                    const int i = selected[k];
                    markers[(size_t) i].target = Flex::allowedRange (markers, i, totalSeconds()).clipValue (startTargets[k] + delta);
                }
                repaint();
            }
            else if (boxing)
            {
                box = juce::Rectangle<int> (boxStart, e.getPosition()).getIntersection (area.getUnion (lane));
                repaint();
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (boxing)
            {
                boxing = false;
                for (size_t i = 0; i < markers.size(); ++i)
                {
                    const auto x = timeToX (markers[i].target);
                    if (x >= (float) box.getX() && x <= (float) box.getRight()
                        && std::find (selected.begin(), selected.end(), (int) i) == selected.end())
                        selected.push_back ((int) i);
                }
                repaint();
            }
            if (dragging && movedInDrag) changed();
            dragging = false;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            // A new marker where there was none (a note it did not find)
            if (source == nullptr || ! area.contains (e.getPosition()) || markerAt ((float) e.x) >= 0) return;
            pushUndo();
            const auto heard = xToTime ((float) e.x);
            const Flex::Marker m { heardToPlayed (heard), heard };
            auto it = std::lower_bound (markers.begin(), markers.end(), m, [] (const Flex::Marker& a, const Flex::Marker& b) { return a.target < b.target; });
            markers.insert (it, m);
            selected.clear();
            changed();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown())
            {
                const auto at = xToTime ((float) e.x);
                const auto span = juce::jlimit (0.3, juce::jmax (1.0, totalSeconds()), (timeHigh - timeLow) * (w.deltaY > 0 ? 0.8 : 1.25));
                const auto frac = (at - timeLow) / juce::jmax (0.001, timeHigh - timeLow);
                setTimeView (at - frac * span, span);
            }
            else
            {
                const auto d = (std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : -w.deltaY) * (timeHigh - timeLow) * 0.3;
                setTimeView (timeLow + d, timeHigh - timeLow);
            }
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::spaceKey) { engine.togglePlay(); return true; }
            if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z') { undo(); return true; }
            if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'A')
            {
                selected.clear();
                for (size_t i = 0; i < markers.size(); ++i) selected.push_back ((int) i);
                repaint();
                return true;
            }
            if (k == juce::KeyPress::escapeKey) { selected.clear(); repaint(); return true; }
            if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { removeSelected(); return true; }
            if ((k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::rightKey) && ! selected.empty())
            {
                pushUndo();
                const double step = (k.getModifiers().isAltDown() ? 0.001 : 0.005) * (k.getKeyCode() == juce::KeyPress::rightKey ? 1.0 : -1.0);
                auto order = selected;
                std::sort (order.begin(), order.end(), [step] (int a, int b) { return step > 0 ? a > b : a < b; });
                for (auto i : order)
                    markers[(size_t) i].target = Flex::allowedRange (markers, i, totalSeconds()).clipValue (markers[(size_t) i].target + step);
                changed();
                return true;
            }
            return false;
        }

    private:
        void load()
        {
            const auto file = Flex::recordingAsPlayed (*clip);
            saved = Flex::savedMarkers (*clip);
            auto aliveRef = alive;
            juce::Component::SafePointer<Editor> safe (this);
            BackgroundWork::run ("Flex Time: finding the notes", [file, aliveRef, safe] (const std::atomic<bool>& stop)
            {
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
                if (r == nullptr || r->lengthInSamples <= 0 || r->lengthInSamples > (juce::int64) r->sampleRate * 60 * 20)
                {
                    BackgroundWork::onMessageThread ([safe, aliveRef]
                    {
                        if (! aliveRef->load() || safe == nullptr) return;
                        safe->loadError = "The recording of this clip could not be read.";
                        safe->statusLabel.setText (safe->loadError, juce::dontSendNotification);
                        safe->repaint();
                    });
                    return;
                }
                auto buf = std::make_shared<juce::AudioBuffer<float>> ((int) juce::jlimit (1u, 2u, r->numChannels), (int) r->lengthInSamples);
                r->read (buf.get(), 0, buf->getNumSamples(), 0, true, buf->getNumChannels() > 1);
                const auto sr = r->sampleRate;
                r.reset();
                if (stop.load()) return;
                auto onsets = std::make_shared<std::vector<double>> (Flex::findOnsets (*buf, sr));
                BackgroundWork::onMessageThread ([safe, aliveRef, buf, onsets, sr]
                {
                    if (! aliveRef->load() || safe == nullptr) return;
                    safe->loaded (buf, sr, *onsets);
                });
            }, false);
        }

        void loaded (std::shared_ptr<juce::AudioBuffer<float>> buf, double sr, const std::vector<double>& onsets)
        {
            source = std::move (buf);
            sampleRate = sr;
            markers = saved.empty() ? Flex::markersFor (onsets) : saved;
            // The waveform, once
            const int n = source->getNumSamples();
            peaks.assign ((size_t) (n / binSize + 1), 0.0f);
            for (int c = 0; c < source->getNumChannels(); ++c)
                for (int i = 0; i < n; ++i)
                {
                    auto& p = peaks[(size_t) (i / binSize)];
                    p = juce::jmax (p, std::abs (source->getSample (c, i)));
                }
            setTimeView (0.0, juce::jmax (1.0, totalSeconds()));
            statusLabel.setText (juce::String ((int) markers.size()) + " note starts found. Drag a marker to move that note; double-click adds one.",
                                 juce::dontSendNotification);
            repaint();
        }

        double gridBeats() const
        {
            switch (grid.getSelectedItemIndex())
            {
                case 0: return 1.0;
                case 2: return 0.25;
                case 3: return 1.0 / 3.0;
                case 4: return 1.0 / 6.0;
                default: return 0.5;
            }
        }

        double nearestGrid (double recordingTime) const
        {
            auto* edit = engine.getEdit();
            if (edit == nullptr) return recordingTime;
            auto& ts = edit->tempoSequence;
            const auto song = juce::jmax (0.0, recordingToSong (recordingTime));
            const auto beat = ts.toBeats (te::TimePosition::fromSeconds (song)).inBeats();
            const auto step = gridBeats();
            const auto snapped = std::round (beat / step) * step;
            return songToRecording (ts.toTime (te::BeatPosition::fromBeats (snapped)).inSeconds());
        }

        void lineUp (bool all)
        {
            if (source == nullptr) return;
            std::vector<int> which;
            if (all) for (size_t i = 0; i < markers.size(); ++i) which.push_back ((int) i);
            else which = selected;
            if (which.empty())
            {
                statusLabel.setText ("Select the notes first (click a marker, or drag a box around several).", juce::dontSendNotification);
                return;
            }
            pushUndo();
            Flex::lineUp (markers, which, [this] (double t) { return nearestGrid (t); }, (float) strength.getValue() / 100.0f, totalSeconds());
            changed();
        }

        void backAsPlayed()
        {
            pushUndo();
            if (selected.empty()) for (auto& m : markers) m.target = m.source;
            else for (auto i : selected) markers[(size_t) i].target = markers[(size_t) i].source;
            changed();
        }

        void removeSelected()
        {
            if (selected.empty()) return;
            pushUndo();
            auto order = selected;
            std::sort (order.rbegin(), order.rend());
            for (auto i : order) markers.erase (markers.begin() + i);
            selected.clear();
            changed();
        }

        void pushUndo()
        {
            undoStack.push_back (markers);
            if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
        }

        void undo()
        {
            if (undoStack.empty()) return;
            markers = undoStack.back();
            undoStack.pop_back();
            selected.clear();
            changed();
        }

        void changed()
        {
            repaint();
            applyDue = juce::Time::getMillisecondCounter() + 450;
            ++generation;
        }

        void startApply()
        {
            if (source == nullptr) return;
            applying = true;
            const auto gen = generation;
            auto copy = markers;
            auto buf = source;
            const auto sr = sampleRate;
            auto aliveRef = alive;
            juce::Component::SafePointer<Editor> safe (this);
            statusLabel.setText ("Moving the notes...", juce::dontSendNotification);
            BackgroundWork::run ("Flex Time: moving the notes", [=] (const std::atomic<bool>& stop)
            {
                auto out = std::make_shared<juce::AudioBuffer<float>>();
                const bool ok = Flex::render (*buf, sr, copy, *out, [&stop] (float) { return ! stop.load(); });
                BackgroundWork::onMessageThread ([=]
                {
                    if (! aliveRef->load() || safe == nullptr) return;
                    safe->applying = false;
                    if (! ok || gen != safe->generation || safe->clip->getTrack() == nullptr) return;
                    juce::String report;
                    const bool done = Flex::use (*safe->clip, *out, sr, copy, report);
                    safe->statusLabel.setText (done ? report + " Press Play to hear it." : report, juce::dontSendNotification);
                });
            }, false);
        }

        void timerCallback() override
        {
            if (clip->getTrack() == nullptr)
            {
                if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->closeButtonPressed();
                return;
            }
            if (! applying && applyDue != 0 && juce::Time::getMillisecondCounter() >= applyDue)
            {
                applyDue = 0;
                startApply();
            }
            playButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");
            const auto ph = playheadRecordingTime();
            if (engine.isPlaying() && source != nullptr && (ph > timeHigh || ph < timeLow) && ph >= 0.0 && ph <= totalSeconds())
                setTimeView (ph - (timeHigh - timeLow) * 0.1, timeHigh - timeLow);
            if (std::abs (ph - lastPlayhead) > 1.0e-4) { lastPlayhead = ph; repaint(); }
        }

        //======================================================================
        double totalSeconds() const { return source != nullptr ? source->getNumSamples() / sampleRate : 1.0; }

        // Heard time -> played time (the inverse of the markers' map)
        double heardToPlayed (double t) const
        {
            double ps = 0.0, pt = 0.0;
            for (auto& m : markers)
            {
                if (t < m.target)
                {
                    const auto f = (t - pt) / juce::jmax (1.0e-9, m.target - pt);
                    return ps + f * (m.source - ps);
                }
                ps = m.source; pt = m.target;
            }
            const auto end = totalSeconds();
            const auto f = (t - pt) / juce::jmax (1.0e-9, end - pt);
            return ps + f * (end - ps);
        }

        double recordingToSong (double t) const
        {
            const auto speed = juce::jmax (0.01, clip->getSpeedRatio());
            return clip->getPosition().getStart().inSeconds() + (t - clip->getPosition().getOffset().inSeconds()) / speed;
        }
        double songToRecording (double s) const
        {
            const auto speed = juce::jmax (0.01, clip->getSpeedRatio());
            return (s - clip->getPosition().getStart().inSeconds()) * speed + clip->getPosition().getOffset().inSeconds();
        }
        double playheadRecordingTime() const        { return songToRecording (engine.getPosition().seconds); }

        void setTimeView (double start, double span)
        {
            span = juce::jmax (0.2, span);
            timeLow = juce::jlimit (-0.5, juce::jmax (0.0, totalSeconds() - span * 0.5), start);
            timeHigh = timeLow + span;
            repaint();
        }

        float timeToX (double t) const   { return (float) area.getX() + (float) ((t - timeLow) / (timeHigh - timeLow)) * (float) area.getWidth(); }
        double xToTime (float x) const   { return timeLow + (x - (float) area.getX()) / (float) juce::jmax (1, area.getWidth()) * (timeHigh - timeLow); }

        int markerAt (float x) const
        {
            int best = -1;
            float bestD = 5.0f;
            for (size_t i = 0; i < markers.size(); ++i)
            {
                const auto d = std::abs (timeToX (markers[i].target) - x);
                if (d < bestD) { bestD = d; best = (int) i; }
            }
            return best;
        }

        //======================================================================
        StudioEngine& engine;
        te::Clip::Ptr clipRef;
        te::WaveAudioClip* clip;
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
        std::shared_ptr<juce::AudioBuffer<float>> source;
        double sampleRate = 44100.0;
        std::vector<float> peaks;
        static constexpr int binSize = 128;
        std::vector<Flex::Marker> markers, saved;
        std::vector<std::vector<Flex::Marker>> undoStack;
        std::vector<int> selected;
        juce::String loadError;

        double timeLow = 0.0, timeHigh = 10.0, lastPlayhead = -1.0;
        juce::Rectangle<int> area, ruler, lane, box;
        juce::Point<int> boxStart;
        bool boxing = false, dragging = false, movedInDrag = false, applying = false;
        int dragAnchor = -1;
        float dragStartX = 0.0f;
        std::vector<double> startTargets;
        juce::uint32 applyDue = 0;
        int generation = 0;

        juce::TextButton lineUpSelected { "Line up selected" }, lineUpAll { "Line up all" }, asPlayed { "Back as played" },
                         undoButton { "Undo" }, playButton { "Play" }, closeButton { "Close" };
        juce::ComboBox grid;
        juce::Slider strength;
        juce::ToggleButton snap;
        juce::Label statusLabel, gridLabel, howMuchLabel;
    };

    class Window final : public juce::DocumentWindow
    {
    public:
        Window (StudioEngine& e, te::WaveAudioClip& c)
            : juce::DocumentWindow ("Flex Time: " + c.getName(), background, juce::DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            editor = new Editor (e, c);
            setContentOwned (editor, false);
            const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            const auto area = d != nullptr ? d->userArea : juce::Rectangle<int> (0, 0, 1366, 728);
            setResizable (true, true);
            setResizeLimits (900, 360, 4000, 3000);
            centreWithSize (juce::jmin (1240, area.getWidth() - 40), juce::jmin (480, area.getHeight() - 40));
            setVisible (true);
            editor->grabKeyboardFocus();
        }
        void closeButtonPressed() override;
        Editor* editor = nullptr;
    };

    std::unique_ptr<Window>& current()
    {
        static std::unique_ptr<Window> w;
        return w;
    }

    void Window::closeButtonPressed()
    {
        juce::MessageManager::callAsync ([] { current().reset(); });
    }
}

void open (StudioEngine& engine, te::WaveAudioClip& clip)
{
    current().reset();
    current() = std::make_unique<Window> (engine, clip);
}

void closeAll()                                     { current().reset(); }
bool isOpenFor (const te::WaveAudioClip& clip)      { return current() != nullptr && current()->editor != nullptr && current()->editor->isFor (clip); }
}
