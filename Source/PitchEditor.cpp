#include "PitchEditor.h"
#include "StudioLookAndFeel.h"
#include "BackgroundWork.h"

namespace PitchEditor
{
namespace
{
    using namespace StudioColours;

    //==========================================================================
    class Editor final : public juce::Component, private juce::Timer
    {
    public:
        Editor (StudioEngine& e, te::WaveAudioClip& c, std::function<Theory::Key (double)> k, bool tuneAll)
            : engine (e), clipRef (&c), clip (&c), keyAt (std::move (k)), tuneAllWhenReady (tuneAll)
        {
            setWantsKeyboardFocus (true);

            auto setupButton = [this] (juce::TextButton& b, const juce::String& tip)
            {
                b.setTooltip (tip);
                b.setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            };
            setupButton (correctAll, "Every note to the nearest note of the song's key (as much as \"How much\" says)");
            setupButton (correctSelected, "The selected notes to the nearest note of the key (double-click a note does the same)");
            setupButton (asSung, "The selected notes back exactly as sung (all notes if none is selected)");
            setupButton (undoButton, "Undo your last change in this window (Ctrl+Z)");
            setupButton (playButton, "Play or stop the song (Space). The changes are heard a moment after you make them");
            setupButton (closeButton, "Close the pitch editor (your changes stay)");
            correctAll.onClick = [this] { correctNotes (false); };
            correctSelected.onClick = [this] { correctNotes (true); };
            asSung.onClick = [this] { resetNotes(); };
            undoButton.onClick = [this] { undo(); };
            playButton.onClick = [this] { engine.togglePlay(); grabKeyboardFocus(); };
            closeButton.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DocumentWindow>()) w->closeButtonPressed(); };

            auto setupSlider = [this] (juce::Slider& s, double value, const juce::String& tip)
            {
                s.setSliderStyle (juce::Slider::LinearHorizontal);
                s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 22);
                s.setRange (0.0, 100.0, 1.0);
                s.setTextValueSuffix (" %");
                s.setValue (value, juce::dontSendNotification);
                s.setTooltip (tip);
                s.setWantsKeyboardFocus (false);
                addAndMakeVisible (s);
            };
            setupSlider (strength, 100.0, "How far the notes move towards the key: 100 % = exactly on the note, 60 % = part of the way (more natural)");
            setupSlider (straighten, 0.0, "Straighten the selected notes: less drift and wobble. 0 % = as sung, 100 % = perfectly steady");
            straighten.onDragStart = [this] { pushUndo(); };
            straighten.onValueChange = [this]
            {
                if (selected.empty()) return;
                for (auto i : selected) notes[(size_t) i].straighten = (float) straighten.getValue() / 100.0f;
                changed (false);
            };
            blueNotes.setButtonText ("Blue notes are OK (gospel runs)");
            blueNotes.setToggleState (true, juce::dontSendNotification);
            blueNotes.setTooltip ("Keep the \"blue\" notes of gospel runs (b3 and b7 in a major key) instead of pushing them to the key");
            blueNotes.setWantsKeyboardFocus (false);
            addAndMakeVisible (blueNotes);

            for (auto* l : { &keyLabel, &statusLabel, &howMuchLabel, &straightLabel })
            {
                l->setFont (studioFont (13.0f));
                l->setColour (juce::Label::textColourId, textDim);
                addAndMakeVisible (l);
            }
            howMuchLabel.setText ("How much", juce::dontSendNotification);
            straightLabel.setText ("Straighten", juce::dontSendNotification);
            keyLabel.setColour (juce::Label::textColourId, gold);
            statusLabel.setText ("Studying the whole recording...", juce::dontSendNotification);

            load();
            startTimerHz (30);
        }

        ~Editor() override
        {
            alive->store (false);
        }

        bool isFor (const te::WaveAudioClip& c) const   { return clip == &c; }

        //======================================================================
        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 8);
            auto row1 = r.removeFromTop (30);
            keyLabel.setBounds (row1.removeFromLeft (180));
            correctAll.setBounds (row1.removeFromLeft (170).reduced (2, 0));
            correctSelected.setBounds (row1.removeFromLeft (130).reduced (2, 0));
            row1.removeFromLeft (8);
            howMuchLabel.setBounds (row1.removeFromLeft (66));
            strength.setBounds (row1.removeFromLeft (170));
            row1.removeFromLeft (8);
            blueNotes.setBounds (row1.removeFromLeft (240));
            closeButton.setBounds (row1.removeFromRight (80).reduced (2, 0));
            r.removeFromTop (6);
            auto row2 = r.removeFromTop (30);
            straightLabel.setBounds (row2.removeFromLeft (72));
            straighten.setBounds (row2.removeFromLeft (190));
            row2.removeFromLeft (8);
            asSung.setBounds (row2.removeFromLeft (110).reduced (2, 0));
            undoButton.setBounds (row2.removeFromLeft (70).reduced (2, 0));
            playButton.setBounds (row2.removeFromLeft (80).reduced (2, 0));
            row2.removeFromLeft (10);
            statusLabel.setBounds (row2);
            r.removeFromTop (6);
            grid = r;
            ruler = grid.removeFromTop (20);
            keys = grid.removeFromLeft (44);
            ruler.removeFromLeft (44);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (background);
            const auto key = currentKey();

            // Rows: one per semitone, darker for the black keys, a tint for the notes of the key
            g.saveState();
            g.reduceClipRegion (grid.getUnion (keys).getUnion (ruler));
            for (int p = (int) std::floor (pitchLow); p <= (int) std::ceil (pitchHigh); ++p)
            {
                const auto y = pitchToY ((float) p + 0.5f), h = rowHeight();
                const auto pc = ((p % 12) + 12) % 12;
                const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
                const bool inKey = PitchEdit::nearestInKey ((float) p, key, false) == p;
                auto row = juce::Rectangle<float> ((float) grid.getX(), y, (float) grid.getWidth(), h);
                g.setColour (black ? juce::Colour (0xff15181e) : juce::Colour (0xff1b1f26));
                g.fillRect (row);
                if (inKey) { g.setColour (gold.withAlpha (0.05f)); g.fillRect (row); }
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.drawHorizontalLine ((int) y, (float) grid.getX(), (float) grid.getRight());
                // Key names
                auto label = juce::Rectangle<float> ((float) keys.getX(), y, (float) keys.getWidth(), h);
                g.setColour (black ? juce::Colour (0xff2a2e36) : juce::Colour (0xffd8d8d8));
                g.fillRect (label.reduced (0.0f, 0.5f));
                if (h >= 9.0f)
                {
                    g.setColour (black ? textDim : juce::Colours::black.withAlpha (0.75f));
                    g.setFont (studioFont (juce::jmin (11.0f, h - 1.0f), pc == key.tonic));
                    g.drawText (Theory::noteName (pc, key.flats) + (pc == 0 ? juce::String (p / 12 - 1) : juce::String()),
                                label.reduced (3.0f, 0.0f), juce::Justification::centredLeft);
                }
            }

            // Bar and second lines on the ruler
            g.setColour (header);
            g.fillRect (ruler);
            const auto span = timeHigh - timeLow;
            const double tick = span > 60 ? 10.0 : span > 20 ? 5.0 : span > 8 ? 2.0 : span > 3 ? 1.0 : 0.5;
            g.setFont (studioFont (11.0f));
            for (double t = std::ceil (timeLow / tick) * tick; t < timeHigh; t += tick)
            {
                const auto x = timeToX (t);
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.drawVerticalLine ((int) x, (float) grid.getY(), (float) grid.getBottom());
                g.setColour (textDim);
                const int mins = (int) (t / 60.0);
                g.drawText (juce::String (mins) + ":" + juce::String (t - mins * 60.0, t - std::floor (t) > 0.01 ? 1 : 0).paddedLeft ('0', 2),
                            juce::Rectangle<float> (x + 3.0f, (float) ruler.getY(), 60.0f, (float) ruler.getHeight()), juce::Justification::centredLeft);
            }

            if (analysis != nullptr)
            {
                // The notes: where they will be heard (gold if changed); a ghost where they were sung
                for (size_t i = 0; i < notes.size(); ++i)
                {
                    const auto& n = notes[i];
                    const auto x0 = timeToX (n.start), x1 = timeToX (n.end);
                    if (x1 < (float) grid.getX() || x0 > (float) grid.getRight()) continue;
                    const auto h = juce::jmax (4.0f, rowHeight() * 0.8f);
                    if (std::abs (n.target - n.sung) > 0.004f)
                    {
                        auto ghost = juce::Rectangle<float> (x0, pitchToY (n.sung) - h * 0.5f, juce::jmax (3.0f, x1 - x0), h);
                        g.setColour (juce::Colours::white.withAlpha (0.18f));
                        g.drawRoundedRectangle (ghost, 3.0f, 1.0f);
                    }
                    auto r = juce::Rectangle<float> (x0, pitchToY (n.target) - h * 0.5f, juce::jmax (3.0f, x1 - x0), h);
                    const bool sel = std::find (selected.begin(), selected.end(), (int) i) != selected.end();
                    g.setColour ((n.isChanged() ? gold : juce::Colour (0xff5f86b8)).withAlpha (sel ? 0.95f : 0.7f));
                    g.fillRoundedRectangle (r, 3.0f);
                    if (sel) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r, 3.0f, 1.5f); }
                    // How far from the note it is (cents), on notes wide enough
                    const auto cents = juce::roundToInt ((n.target - (float) juce::roundToInt (n.target)) * 100.0f);
                    if (r.getWidth() > 34.0f && h >= 10.0f && cents != 0)
                    {
                        g.setColour (juce::Colours::black.withAlpha (0.8f));
                        g.setFont (studioFont (10.0f));
                        g.drawText ((cents > 0 ? "+" : "") + juce::String (cents), r.reduced (3.0f, 0.0f), juce::Justification::centredLeft);
                    }
                }

                // The pitch line, as it will be heard
                juce::Path line;
                bool drawing = false;
                const auto& m = analysis->melody;
                const int f0 = juce::jmax (0, (int) ((timeLow - m.firstFrameSec) / m.frameSec) - 1);
                const int f1 = juce::jmin ((int) m.pitch.size() - 1, (int) ((timeHigh - m.firstFrameSec) / m.frameSec) + 1);
                const int stride = juce::jmax (1, (int) ((f1 - f0) / juce::jmax (1, grid.getWidth())));
                for (int f = f0; f <= f1; f += stride)
                {
                    const auto p = m.pitch[(size_t) f];
                    if (p <= 0.0f) { drawing = false; continue; }
                    const auto t = m.firstFrameSec + f * m.frameSec;
                    const auto pt = juce::Point<float> (timeToX (t), pitchToY (p + PitchEdit::shiftAt (*analysis, notes, t)));
                    if (! drawing) { line.startNewSubPath (pt); drawing = true; } else line.lineTo (pt);
                }
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.strokePath (line, juce::PathStrokeType (1.3f));
            }

            // Box selection
            if (boxing)
            {
                g.setColour (gold.withAlpha (0.15f));
                g.fillRect (box);
                g.setColour (gold);
                g.drawRect (box, 1);
            }

            // Playhead
            const auto ph = timeToX (playheadRecordingTime());
            if (ph >= (float) grid.getX() && ph <= (float) grid.getRight())
            {
                g.setColour (gold);
                g.drawVerticalLine ((int) ph, (float) ruler.getY(), (float) grid.getBottom());
            }
            g.restoreState();

            if (analysis == nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (15.0f));
                g.drawText (loadError.isNotEmpty() ? loadError : juce::String ("Studying the whole recording: finding every note..."),
                            grid, juce::Justification::centred);
            }
        }

        //======================================================================
        void mouseDown (const juce::MouseEvent& e) override
        {
            grabKeyboardFocus();
            if (ruler.contains (e.getPosition()))
            {
                // Click the ruler: the song plays from there
                const auto t = xToTime ((float) e.x);
                engine.setPositionSeconds (recordingToSong (t));
                return;
            }
            if (analysis == nullptr || ! grid.contains (e.getPosition()))
                return;
            const int hit = noteAt (e.position);
            dragging = false;
            if (hit >= 0)
            {
                const bool isSel = std::find (selected.begin(), selected.end(), hit) != selected.end();
                if (e.mods.isCommandDown())
                {
                    if (isSel) selected.erase (std::find (selected.begin(), selected.end(), hit));
                    else selected.push_back (hit);
                }
                else if (e.mods.isShiftDown())
                {
                    if (! isSel) selected.push_back (hit);
                }
                else if (! isSel)
                    selected = { hit };
                dragStartY = (float) e.y;
                dragTargets.clear();
                for (auto i : selected) dragTargets.push_back (notes[(size_t) i].target);
                dragging = true;
                movedInDrag = false;
                showSelectionStraighten();
            }
            else
            {
                if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) selected.clear();
                boxing = true;
                boxStart = e.getPosition();
                box = { boxStart, boxStart };
                showSelectionStraighten();
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging && ! selected.empty())
            {
                const auto delta = (dragStartY - (float) e.y) / rowHeight();
                if (! movedInDrag && std::abs (delta) < 0.35f) return;
                if (! movedInDrag) { pushUndo(); movedInDrag = true; }
                for (size_t k = 0; k < selected.size(); ++k)
                {
                    const auto from = dragTargets[k];
                    // Whole semitones (Alt: a few cents at a time)
                    notes[(size_t) selected[k]].target = e.mods.isAltDown() ? from + std::round (delta * 20.0f) / 20.0f
                                                                            : (float) juce::roundToInt (from + delta);
                }
                changed (true);
            }
            else if (boxing)
            {
                box = juce::Rectangle<int> (boxStart, e.getPosition()).getIntersection (grid);
                repaint();
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (boxing)
            {
                boxing = false;
                for (size_t i = 0; i < notes.size(); ++i)
                    if (noteBounds ((int) i).intersects (box.toFloat())
                        && std::find (selected.begin(), selected.end(), (int) i) == selected.end())
                        selected.push_back ((int) i);
                showSelectionStraighten();
                repaint();
            }
            if (dragging && movedInDrag)
                scheduleApply();
            dragging = false;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int hit = noteAt (e.position);
            if (hit < 0) return;
            selected = { hit };
            correctNotes (true);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.mods.isCommandDown())
            {
                // Zoom in time around the mouse
                const auto at = xToTime ((float) e.x);
                const auto factor = w.deltaY > 0 ? 0.8 : 1.25;
                const auto span = juce::jlimit (0.5, juce::jmax (1.0, totalSeconds()), (timeHigh - timeLow) * factor);
                const auto frac = (at - timeLow) / juce::jmax (0.001, timeHigh - timeLow);
                setTimeView (at - frac * span, span);
            }
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            {
                const auto d = (std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : -w.deltaY) * (timeHigh - timeLow) * 0.3;
                setTimeView (timeLow + d, timeHigh - timeLow);
            }
            else
            {
                const auto d = w.deltaY * 6.0f;
                pitchLow += d; pitchHigh += d;
                pitchLow = juce::jlimit (20.0f, 100.0f, pitchLow);
                pitchHigh = pitchLow + visibleRows;
            }
            repaint();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::spaceKey) { engine.togglePlay(); return true; }
            if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z') { undo(); return true; }
            if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'A')
            {
                selected.clear();
                for (size_t i = 0; i < notes.size(); ++i) selected.push_back ((int) i);
                showSelectionStraighten();
                repaint();
                return true;
            }
            if (k == juce::KeyPress::escapeKey) { selected.clear(); showSelectionStraighten(); repaint(); return true; }
            if ((k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey) && ! selected.empty())
            {
                pushUndo();
                const float step = (k.getModifiers().isAltDown() ? 0.05f : 1.0f) * (k.getKeyCode() == juce::KeyPress::upKey ? 1.0f : -1.0f);
                for (auto i : selected)
                {
                    auto& t = notes[(size_t) i].target;
                    t = k.getModifiers().isAltDown() ? t + step : (float) juce::roundToInt (t + step);
                }
                changed (false);
                return true;
            }
            return false;
        }

    private:
        //======================================================================
        void load()
        {
            const auto file = PitchEdit::recordingAsSung (*clip);
            saved = PitchEdit::savedNotes (*clip);
            auto aliveRef = alive;
            juce::Component::SafePointer<Editor> safe (this);
            BackgroundWork::run ("Studying the recording for the pitch editor", [file, aliveRef, safe] (const std::atomic<bool>& stop)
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
                auto a = std::make_shared<PitchEdit::Analysis> (PitchEdit::analyse (*buf, sr));
                BackgroundWork::onMessageThread ([safe, aliveRef, buf, a]
                {
                    if (! aliveRef->load() || safe == nullptr) return;
                    safe->loaded (buf, a);
                });
            }, false);
        }

        void loaded (std::shared_ptr<juce::AudioBuffer<float>> buf, std::shared_ptr<PitchEdit::Analysis> a)
        {
            source = std::move (buf);
            analysis = std::move (a);
            notes = analysis->notes;
            // The changes made last time, put back on the same notes
            for (auto& s : saved)
                for (auto& n : notes)
                    if (std::abs (n.start - s.start) < 0.04 && std::abs (n.end - s.end) < 0.06)
                    {
                        n.target = n.sung + (s.target - s.sung);
                        n.straighten = s.straighten;
                        break;
                    }

            // Show the notes: the whole recording across, the sung range up and down
            float lo = 127.0f, hi = 0.0f;
            for (auto& n : notes) { lo = juce::jmin (lo, n.sung); hi = juce::jmax (hi, n.sung); }
            if (notes.empty()) { lo = 55.0f; hi = 67.0f; }
            visibleRows = juce::jlimit (14.0f, 40.0f, hi - lo + 8.0f);
            pitchLow = (lo + hi) * 0.5f - visibleRows * 0.5f;
            pitchHigh = pitchLow + visibleRows;
            setTimeView (0.0, juce::jmax (1.0, totalSeconds()));

            if (notes.empty())
                statusLabel.setText ("No sung notes were found in this recording (is it a voice?).", juce::dontSendNotification);
            else
                statusLabel.setText (juce::String ((int) notes.size()) + " notes found. Drag a note up or down; double-click puts it on the key.",
                                     juce::dontSendNotification);
            if (tuneAllWhenReady && ! notes.empty())
                correctNotes (false);
            repaint();
        }

        //======================================================================
        void correctNotes (bool onlySelected)
        {
            if (analysis == nullptr) return;
            if (onlySelected && selected.empty())
            {
                statusLabel.setText ("Select the notes first (click, or drag a box around them).", juce::dontSendNotification);
                return;
            }
            pushUndo();
            const auto amount = (float) strength.getValue() / 100.0f;
            auto fix = [&] (PitchEdit::Note& n)
            {
                PitchEdit::correct (n, keyAt != nullptr ? keyAt (recordingToSong ((n.start + n.end) * 0.5)) : Theory::Key(), blueNotes.getToggleState(), amount);
            };
            if (onlySelected) for (auto i : selected) fix (notes[(size_t) i]);
            else for (auto& n : notes) fix (n);
            changed (false);
        }

        void resetNotes()
        {
            pushUndo();
            if (selected.empty())
                for (auto& n : notes) { n.target = n.sung; n.straighten = 0.0f; }
            else
                for (auto i : selected) { notes[(size_t) i].target = notes[(size_t) i].sung; notes[(size_t) i].straighten = 0.0f; }
            showSelectionStraighten();
            changed (false);
        }

        void pushUndo()
        {
            undoStack.push_back (notes);
            if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
        }

        void undo()
        {
            if (undoStack.empty()) return;
            notes = undoStack.back();
            undoStack.pop_back();
            showSelectionStraighten();
            changed (false);
        }

        void showSelectionStraighten()
        {
            if (! selected.empty())
                straighten.setValue (notes[(size_t) selected.front()].straighten * 100.0f, juce::dontSendNotification);
        }

        // Something changed: draw it now, hear it a moment later
        void changed (bool stillDragging)
        {
            repaint();
            if (! stillDragging) scheduleApply();
        }

        void scheduleApply()
        {
            applyDue = juce::Time::getMillisecondCounter() + 450;
            ++generation;
        }

        void startApply()
        {
            if (analysis == nullptr || source == nullptr) return;
            applying = true;
            const auto gen = generation;
            auto notesCopy = notes;
            auto a = analysis;
            auto buf = source;
            auto aliveRef = alive;
            juce::Component::SafePointer<Editor> safe (this);
            statusLabel.setText ("Changing the notes...", juce::dontSendNotification);
            BackgroundWork::run ("Pitch editor: changing the notes", [=] (const std::atomic<bool>& stop)
            {
                auto out = std::make_shared<juce::AudioBuffer<float>>();
                const bool ok = PitchEdit::render (*buf, a->sampleRate, *a, notesCopy, *out,
                                                   [&stop] (float) { return ! stop.load(); });
                BackgroundWork::onMessageThread ([=]
                {
                    if (! aliveRef->load() || safe == nullptr) return;
                    safe->applying = false;
                    if (! ok || gen != safe->generation || safe->clipRef == nullptr || safe->clip->getTrack() == nullptr)
                        return;                                    // more changes came: the next one will be heard
                    juce::String report;
                    const bool done = PitchEdit::use (*safe->clip, *out, a->sampleRate, notesCopy, report);
                    int changedCount = 0;
                    for (auto& n : notesCopy) if (n.isChanged()) ++changedCount;
                    safe->statusLabel.setText (done ? (changedCount == 0 ? juce::String ("Every note is as sung.")
                                                                          : juce::String (changedCount) + (changedCount == 1 ? " note" : " notes")
                                                                            + " changed: press Play to hear them.")
                                                    : report, juce::dontSendNotification);
                });
            }, false);
        }

        void timerCallback() override
        {
            // The clip was deleted or the song closed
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
            keyLabel.setText ("Key: " + keyName (currentKey()), juce::dontSendNotification);
            playButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");

            // Follow the playhead while playing
            const auto ph = playheadRecordingTime();
            if (engine.isPlaying() && analysis != nullptr && (ph > timeHigh || ph < timeLow) && ph >= 0.0 && ph <= totalSeconds())
                setTimeView (ph - (timeHigh - timeLow) * 0.1, timeHigh - timeLow);
            if (std::abs (ph - lastPlayhead) > 1.0e-4) { lastPlayhead = ph; repaint(); }
        }

        //======================================================================
        Theory::Key currentKey() const
        {
            return keyAt != nullptr ? keyAt (recordingToSong ((timeLow + timeHigh) * 0.5)) : Theory::Key();
        }

        static juce::String keyName (const Theory::Key& k)
        {
            return Theory::noteName (k.tonic, k.flats) + (k.minor ? " minor" : " major");
        }

        double totalSeconds() const       { return analysis != nullptr ? analysis->seconds : 1.0; }

        // Recording time <-> song time (the clip's place, its trim and its speed)
        double recordingToSong (double t) const
        {
            const auto speed = juce::jmax (0.01, clip->getSpeedRatio());
            return clip->getPosition().getStart().inSeconds() + (t - clip->getPosition().getOffset().inSeconds()) / speed;
        }
        double playheadRecordingTime() const
        {
            const auto speed = juce::jmax (0.01, clip->getSpeedRatio());
            return (engine.getPosition().seconds - clip->getPosition().getStart().inSeconds()) * speed + clip->getPosition().getOffset().inSeconds();
        }

        void setTimeView (double start, double span)
        {
            span = juce::jmax (0.25, span);
            timeLow = juce::jlimit (-0.5, juce::jmax (0.0, totalSeconds() - span * 0.5), start);
            timeHigh = timeLow + span;
            repaint();
        }

        float rowHeight() const             { return (float) grid.getHeight() / juce::jmax (1.0f, pitchHigh - pitchLow); }
        float pitchToY (float p) const      { return (float) grid.getBottom() - (p - pitchLow) * rowHeight(); }
        float timeToX (double t) const      { return (float) grid.getX() + (float) ((t - timeLow) / (timeHigh - timeLow)) * (float) grid.getWidth(); }
        double xToTime (float x) const      { return timeLow + (x - (float) grid.getX()) / (float) juce::jmax (1, grid.getWidth()) * (timeHigh - timeLow); }

        juce::Rectangle<float> noteBounds (int i) const
        {
            const auto& n = notes[(size_t) i];
            const auto h = juce::jmax (6.0f, rowHeight() * 0.8f);
            const auto x0 = timeToX (n.start), x1 = timeToX (n.end);
            return { x0, pitchToY (n.target) - h * 0.5f, juce::jmax (4.0f, x1 - x0), h };
        }

        int noteAt (juce::Point<float> p) const
        {
            for (int i = (int) notes.size() - 1; i >= 0; --i)
                if (noteBounds (i).expanded (0.0f, 2.0f).contains (p))
                    return i;
            return -1;
        }

        //======================================================================
        StudioEngine& engine;
        te::Clip::Ptr clipRef;
        te::WaveAudioClip* clip;
        std::function<Theory::Key (double)> keyAt;
        bool tuneAllWhenReady = false;
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

        std::shared_ptr<juce::AudioBuffer<float>> source;
        std::shared_ptr<PitchEdit::Analysis> analysis;
        std::vector<PitchEdit::Note> notes, saved;
        std::vector<std::vector<PitchEdit::Note>> undoStack;
        std::vector<int> selected;
        juce::String loadError;

        double timeLow = 0.0, timeHigh = 10.0, lastPlayhead = -1.0;
        float pitchLow = 50.0f, pitchHigh = 74.0f, visibleRows = 24.0f;
        juce::Rectangle<int> grid, ruler, keys, box;
        juce::Point<int> boxStart;
        bool boxing = false, dragging = false, movedInDrag = false, applying = false;
        float dragStartY = 0.0f;
        std::vector<float> dragTargets;
        juce::uint32 applyDue = 0;
        int generation = 0;

        juce::TextButton correctAll { "Correct all to the key" }, correctSelected { "Correct selected" },
                         asSung { "Back as sung" }, undoButton { "Undo" }, playButton { "Play" }, closeButton { "Close" };
        juce::Slider strength, straighten;
        juce::ToggleButton blueNotes;
        juce::Label keyLabel, statusLabel, howMuchLabel, straightLabel;
    };

    //==========================================================================
    class Window final : public juce::DocumentWindow
    {
    public:
        Window (StudioEngine& e, te::WaveAudioClip& c, std::function<Theory::Key (double)> k, bool tuneAll)
            : juce::DocumentWindow ("Fix the notes: " + c.getName(), background, juce::DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            editor = new Editor (e, c, std::move (k), tuneAll);
            setContentOwned (editor, false);
            const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                                ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea
                                : juce::Rectangle<int> (0, 0, 1366, 728);
            setResizable (true, true);
            setResizeLimits (900, 420, 4000, 3000);
            centreWithSize (juce::jmin (1240, area.getWidth() - 40), juce::jmin (620, area.getHeight() - 40));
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

void open (StudioEngine& engine, te::WaveAudioClip& clip, std::function<Theory::Key (double)> keyAt, bool tuneAll)
{
    current().reset();
    current() = std::make_unique<Window> (engine, clip, std::move (keyAt), tuneAll);
}

void closeAll()
{
    current().reset();
}

bool isOpenFor (const te::WaveAudioClip& clip)
{
    return current() != nullptr && current()->editor != nullptr && current()->editor->isFor (clip);
}
}
