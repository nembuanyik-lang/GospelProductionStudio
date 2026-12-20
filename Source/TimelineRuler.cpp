// 1.50: the ruler above the tracks (bar numbers, tags, markers, loop), moved out of Timeline.cpp
#include "AudioEdit.h"
#include "Takes.h"
#include "InstrumentPanel.h"
#include "SoundLibrary.h"
#include "Grooves.h"
#include "PluginHost.h"
#include "Mixing.h"
#include "AutomationLane.h"
#include "VocalTunePlugin.h"
#include "Loops.h"
#include "Timing.h"
#include "Harmony.h"
#include "Backing.h"
#include "Patterns.h"
#include "Slicer.h"
#include "ChordDetect.h"
#include "Stems.h"
#include "MySounds.h"
#include "SamplerPlugin.h"
#include "Timeline.h"
#include "ChordPlayer.h"
#include "PitchEditor.h"
#include "FlexEditor.h"
#include <set>
#include "TempoMap.h"
#include "Folders.h"
#include "CrashReport.h"
#include "TrackTools.h"
#include "PlayFeel.h"
#include "SectionMix.h"
#include "MidiFiles.h"
#include "Markers.h"
#include "MelodyTools.h"
#include "SfzFiles.h"
#include "Arrange.h"
#include "Breaths.h"
#include "SamplerPlugin.h"
#include "Dialogs.h"
#include "KeyChanges.h"
#include "Denoise.h"
#include "Leak.h"

//==============================================================================
//  Ruler
//==============================================================================
void TimelineRuler::paint (juce::Graphics& g)
{
    using namespace StudioColours;
    auto* ed = owner.getEdit();

    g.fillAll (header);
    if (ed == nullptr)
        return;

    const auto pxPerBar = owner.pxPerBeat * owner.getBeatsPerBar();
    const int labelEvery = pxPerBar >= 34 ? 1 : pxPerBar >= 17 ? 2 : pxPerBar >= 8 ? 4 : 8;

    // Loop band (lower half)
    {
        const auto loop = ed->getTransport().getLoopRange();
        const auto x1 = owner.beatToX (owner.timeToBeat (loop.getStart()));
        const auto x2 = owner.beatToX (owner.timeToBeat (loop.getEnd()));
        const auto looping = ed->getTransport().looping.get();
        const auto band = juce::Rectangle<float> (x1, loopTop, x2 - x1, (float) getHeight() - loopTop - 3.0f);

        // Red when punch recording is on: this range is what gets recorded
        const auto bandColour = owner.getEngine().isPunchEnabled() ? bad : gold;
        g.setColour (bandColour.withAlpha (looping || owner.getEngine().isPunchEnabled() ? 0.45f : 0.16f));
        g.fillRoundedRectangle (band, 3.0f);
        g.setColour (bandColour.withAlpha (looping ? 1.0f : 0.5f));
        g.fillRect (band.withWidth (3.0f));
        g.fillRect (band.withLeft (band.getRight() - 3.0f));
    }

    // Bars and beats (1.27: bars follow time-signature changes)
    for (const auto& bar : TempoMap::bars (*ed, owner.scrollBeats, owner.xToBeat ((float) getWidth())))
    {
        const auto x = owner.beatToX (bar.start);

        g.setColour (cardBorder.brighter (0.3f));
        g.drawVerticalLine ((int) x, getHeight() * 0.25f, (float) getHeight());

        if (bar.index % labelEvery == 0)
        {
            g.setColour (text);
            g.setFont (studioFont (12.0f, true));
            g.drawText (juce::String (bar.index + 1), (int) x + 4, 1, 40, 15, juce::Justification::centredLeft);
        }

        if (owner.pxPerBeat >= 10)
        {
            g.setColour (cardBorder);
            for (int b = 1; b < (int) std::ceil (bar.length - 1.0e-6); ++b)
                g.drawVerticalLine ((int) owner.beatToX (bar.start + b), getHeight() * 0.62f, (float) getHeight());
        }
    }

    paintTempoTags (g, *ed);

    // The selected bars (1.28)
    if (owner.hasRange())
    {
        const auto x1 = owner.beatToX (owner.rangeStart), x2 = owner.beatToX (owner.rangeEnd);
        const auto band = juce::Rectangle<float> (x1, 0.0f, x2 - x1, loopTop - 1.0f);
        g.setColour (StudioColours::gold.withAlpha (0.22f));
        g.fillRect (band);
        g.setColour (StudioColours::gold);
        g.fillRect (x1, 0.0f, 2.0f, (float) getHeight());
        g.fillRect (x2 - 2.0f, 0.0f, 2.0f, (float) getHeight());
    }


    // Markers (1.21): red flags, "redo this part"
    {
        int n = 0;
        for (const auto& m : Markers::get (*ed))
        {
            ++n;
            const auto x = owner.beatToX (m.beat);
            if (x < -30.0f || x > getWidth()) continue;
            const auto label = juce::String (n);
            g.setColour (juce::Colour (0xffe0503c));
            g.fillRect (x - 1.0f, 0.0f, 2.0f, (float) getHeight());
            juce::Path flag;
            flag.addRoundedRectangle (x + 1.0f, tagTop, 16.0f, tagH, 2.0f);
            g.fillPath (flag);
            g.setColour (juce::Colours::white);
            g.setFont (studioFont (10.0f, true));
            g.drawText (label, juce::Rectangle<float> (x + 1.0f, tagTop, 16.0f, tagH), juce::Justification::centred);
        }
    }

    // Playhead
    const auto px = owner.beatToX (owner.getPlayheadBeat());
    juce::Path tri;
    tri.addTriangle (px - 6.0f, 0.0f, px + 6.0f, 0.0f, px, 9.0f);
    g.setColour (gold);
    g.fillPath (tri);
    g.drawVerticalLine ((int) px, 0.0f, (float) getHeight());
}

//  Tags along the top of the ruler (1.27): key changes (gold), tempo changes (blue, with a slope when the
//  tempo changes gradually) and time-signature changes (violet). Several at one bar sit side by side.
void TimelineRuler::paintTempoTags (juce::Graphics& g, te::Edit& ed)
{
    using namespace StudioColours;
    tags.clear();
    const auto tempoColour = juce::Colour (0xff6fa8dc), sigColour = juce::Colour (0xffb48ead);
    const auto showStart = TempoMap::hasChanges (ed);
    const auto top = tagTop, h = tagH;      // 1.49: their own row, under the bar numbers

    struct Item { double beat; int kind; juce::String label; juce::Colour colour; double rampFrom = -1.0; };
    std::vector<Item> items;
    for (const auto& kc : KeyChanges::get (ed))
    {
        const auto k = KeyChanges::shifted (owner.currentKey(), kc.shift);
        items.push_back ({ kc.beat, 2, "Key " + Theory::noteName (k.tonic, k.flats) + (k.minor ? "m" : ""), gold });
    }
    for (const auto& t : TempoMap::tempos (ed))
        if (t.index > 0 || showStart)
            items.push_back ({ t.beat, 0, TempoMap::bpmText (TempoMap::toDisplayBpm (ed, t.beat, t.bpm)) + " BPM", tempoColour, t.gradual ? t.rampFrom : -1.0 });
    for (const auto& sg : TempoMap::sigs (ed))
        if (sg.index > 0 || showStart)
            items.push_back ({ sg.beat, 1, juce::String (sg.num) + "/" + juce::String (sg.den), sigColour });
    std::stable_sort (items.begin(), items.end(), [] (const Item& a, const Item& b)
                      { return a.beat < b.beat - 1.0e-6 || (std::abs (a.beat - b.beat) < 1.0e-6 && a.kind > b.kind); });

    g.setFont (studioFont (10.5f, true));
    double lastBeat = -1.0;
    float nextX = 0.0f;
    for (const auto& it : items)
    {
        const auto x = owner.beatToX (it.beat);
        if (it.rampFrom >= 0.0)
        {
            // A gradual change: a slope from where it starts to the new tempo
            const auto x0 = owner.beatToX (it.rampFrom);
            if (x > -20.0f && x0 < getWidth())
            {
                const bool faster = TempoMap::bpmAt (ed, it.beat) > TempoMap::bpmAt (ed, it.rampFrom);
                g.setColour (it.colour.withAlpha (0.8f));
                g.drawLine (x0, faster ? top + h - 2.0f : top + 3.0f, x, faster ? top + 3.0f : top + h - 2.0f, 2.0f);
            }
        }
        const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), it.label) + 10.0f;
        auto left = x + 2.0f;
        if (std::abs (it.beat - lastBeat) < 1.0e-6 || left < nextX) left = nextX;     // 1.49: never on top of the one before
        for (const auto& mk : Markers::get (ed))                                          // ...nor under a marker's flag
        {
            const auto mx = owner.beatToX (mk.beat);
            if (left < mx + 18.0f && left + w > mx) left = mx + 19.0f;
        }
        lastBeat = it.beat;
        nextX = left + w + 3.0f;
        if (left > getWidth() || left + w < 0.0f) continue;

        const auto area = juce::Rectangle<float> (left, top, w, h);
        g.setColour (it.colour);
        if (it.kind != 2 || it.beat > 1.0e-6)
            g.fillRect (x - 1.0f, 0.0f, 2.0f, top + h);
        g.fillRoundedRectangle (area, 3.0f);
        g.setColour (juce::Colour (0xff15161b));
        g.drawText (it.label, area, juce::Justification::centred);
        tags.push_back ({ area, it.kind, it.beat });
    }
}

void TimelineRuler::showRulerMenu (double beat)
{
    auto* ed = owner.getEdit();
    if (ed == nullptr) return;
    const auto bar = owner.barNumberAt (beat + 1.0e-6);
    const auto barBeat = owner.barStartAt (beat + 1.0e-6);
    juce::PopupMenu menu;
    // The selected bars and the copied bars (1.28)
    if (owner.hasRange() && beat >= owner.rangeStart - 1.0e-6 && beat < owner.rangeEnd + 1.0e-6)
    {
        owner.showRangeMenu (beat);
        return;
    }
    if (! owner.barsClipboard.isEmpty())
    {
        menu.addSectionHeader ("Copied: " + owner.barsClipboard.description);
        menu.addItem (20, "Paste them at bar " + juce::String (bar) + " (the rest moves later)   Ctrl+V");
        menu.addItem (21, "Paste them over bar " + juce::String (bar) + " onwards (replace what is there)");
    }
    if (! owner.chordsClipboard.empty())
        menu.addItem (22, "Paste the copied chords at bar " + juce::String (bar));
    menu.addSectionHeader ("From bar " + juce::String (bar));
    menu.addItem (1, "Change the tempo from bar " + juce::String (bar) + "...");
    menu.addItem (2, "Change the time signature from bar " + juce::String (bar) + "...");
    menu.addSeparator();
    menu.addItem (3, "Add a marker here  (M)");
    if (TempoMap::hasChanges (*ed))
    {
        menu.addSeparator();
        menu.addItem (4, "Remove all tempo and time-signature changes");
    }
    juce::Component::SafePointer<TimelineRuler> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, barBeat, beat] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& view = safe->owner;
        if (r == 20 || r == 21) { view.pasteBarsAt (barBeat, r == 21); return; }
        if (r == 22) { view.pasteChordsAt (barBeat, -1.0); return; }
        if (r == 1) view.askTempoChange (barBeat);
        else if (r == 2) view.askTimeSigChange (barBeat);
        else if (r == 3)
        {
            if (auto* edit = view.getEdit()) { edit->getUndoManager().beginNewTransaction(); Markers::add (*edit, view.snap (beat)); }
            view.refreshAll();
        }
        else if (r == 4)
        {
            view.getEngine().changeTempoMap ([&view] { if (auto* edit = view.getEdit()) TempoMap::removeAllChanges (*edit); });
            view.refreshAll();
        }
    });
}

void TimelineView::askTempoChange (double beat)
{
    auto* ed = getEdit();
    if (ed == nullptr) return;
    // A change already at this beat is edited where it is; otherwise the new one goes on the bar
    TempoMap::Tempo existing;
    bool exists = false;
    for (auto& t : TempoMap::tempos (*ed))
        if (std::abs (t.beat - beat) < 1.0e-3) { existing = t; exists = true; }
    if (! exists)
    {
        beat = barStartAt (beat + 1.0e-6);
        for (auto& t : TempoMap::tempos (*ed))
            if (std::abs (t.beat - beat) < 1.0e-3) { existing = t; exists = true; }
    }
    const auto inBar = beat - barStartAt (beat + 1.0e-6);
    const auto bar = barNumberAt (beat + 1.0e-6);
    const auto where = juce::String (bar) + (inBar > 1.0e-3 ? ", beat " + juce::String (juce::roundToInt (inBar) + 1) : juce::String());

    const auto current = exists ? existing.bpm : TempoMap::bpmAt (*ed, beat);
    auto* w = new juce::AlertWindow (beat < 1.0e-6 ? juce::String ("Tempo of the song") : "Tempo from bar " + where,
                                     beat < 1.0e-6 ? juce::String ("The tempo the song starts with.")
                                                   : "The new tempo starts at bar " + where + " and stays until the next change. "
                                                     "The chords, sections, band and MIDI keep their bars; recordings stretch or stay, as you chose for this song.",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("bpm", TempoMap::bpmText (TempoMap::toDisplayBpm (*ed, beat, current)), "Tempo (BPM)");
    const juce::StringArray how { "All at once, at this bar", "Gradually over 1 bar before", "Gradually over 2 bars before",
                                  "Gradually over 4 bars before", "Gradually over 8 bars before" };
    if (beat > 1.0e-6)
    {
        w->addComboBox ("how", how, "How the tempo gets there");
        int sel = 0;
        if (exists && existing.gradual)
        {
            const auto bars = barNumberAt (beat + 1.0e-6) - barNumberAt (existing.rampFrom + 1.0e-6);
            sel = bars <= 1 ? 1 : bars <= 2 ? 2 : bars <= 4 ? 3 : 4;
        }
        w->getComboBoxComponent ("how")->setSelectedItemIndex (sel);
    }
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    if (exists && beat > 1.0e-6)
        w->addButton ("Remove this change", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TimelineView> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, safe, beat] (int result)
    {
        if (safe == nullptr || result == 0) return;
        if (result == 2)
        {
            safe->getEngine().changeTempoMap ([safe, beat] { if (auto* e = safe->getEdit()) TempoMap::removeTempoChange (*e, beat); });
            safe->refreshAll();
            return;
        }
        const auto shown = w->getTextEditorContents ("bpm").retainCharacters ("0123456789.").getDoubleValue();
        if (shown < 20.0 || shown > 300.0)
        {
            Dialogs::message (safe, "Tempo", "Please type a tempo between 20 and 300 BPM.");
            return;
        }
        int gradual = 0;
        if (auto* box = w->getComboBoxComponent ("how"))
        {
            const int bars[] = { 0, 1, 2, 4, 8 };
            gradual = bars[juce::jlimit (0, 4, box->getSelectedItemIndex())];
        }
        auto* edNow = safe->getEdit();
        if (edNow == nullptr) return;
        const auto bpm = TempoMap::fromDisplayBpm (*edNow, beat, shown);
        if (beat < 1.0e-6 && safe->onSongTempo)
            safe->onSongTempo (shown);                     // the song's own tempo: as the Tempo box does
        else
            safe->getEngine().changeTempoMap ([safe, beat, bpm, gradual] { if (auto* e = safe->getEdit()) TempoMap::setTempoChange (*e, beat, bpm, gradual); });
        safe->refreshAll();
    }), true);
}

void TimelineView::askTimeSigChange (double beat)
{
    auto* ed = getEdit();
    if (ed == nullptr) return;
    beat = barStartAt (beat + 1.0e-6);
    const auto bar = barNumberAt (beat + 1.0e-6);
    bool exists = false;
    for (auto& sg : TempoMap::sigs (*ed))
        if (sg.index > 0 && std::abs (sg.beat - beat) < 1.0e-3) exists = true;
    const auto [num, den] = TempoMap::sigAt (*ed, beat);

    const juce::StringArray choices { "2/4", "3/4", "4/4", "5/4", "6/4", "6/8", "7/8", "9/8", "12/8" };
    auto* w = new juce::AlertWindow (beat < 1.0e-6 ? juce::String ("Time signature of the song") : "Time signature from bar " + juce::String (bar),
                                     beat < 1.0e-6 ? juce::String ("How the song counts its bars.")
                                                   : "From bar " + juce::String (bar) + " the bars are counted this way, until the next change. "
                                                     "A single 2/4 bar: set 2/4 here and the old time signature at the next bar.",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addComboBox ("sig", choices, "Beats in a bar");
    const auto currentText = juce::String (num) + "/" + juce::String (den);
    w->getComboBoxComponent ("sig")->setSelectedItemIndex (juce::jmax (0, choices.indexOf (currentText)));
    if (choices.indexOf (currentText) < 0) w->getComboBoxComponent ("sig")->setSelectedItemIndex (2);
    if (beat > 1.0e-6)
    {
        w->addComboBox ("len", { "Until the next change", "For 1 bar, then back", "For 2 bars, then back", "For 4 bars, then back" }, "How long");
        w->getComboBoxComponent ("len")->setSelectedItemIndex (0);
    }
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    if (exists)
        w->addButton ("Remove this change", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TimelineView> safe (this);
    const int oldNum = num, oldDen = den;
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, safe, beat, choices, oldNum, oldDen] (int result)
    {
        if (safe == nullptr || result == 0) return;
        auto* e = safe->getEdit();
        if (e == nullptr) return;
        if (result == 2)
        {
            safe->getEngine().changeTempoMap ([e, beat] { TempoMap::removeTimeSigChange (*e, beat); });
            safe->refreshAll();
            return;
        }
        const auto text = choices[juce::jmax (0, w->getComboBoxComponent ("sig")->getSelectedItemIndex())];
        const int n = text.upToFirstOccurrenceOf ("/", false, false).getIntValue();
        const int d = text.fromFirstOccurrenceOf ("/", false, false).getIntValue();
        int forBars = 0;
        if (auto* box = w->getComboBoxComponent ("len"))
        {
            const int lens[] = { 0, 1, 2, 4 };
            forBars = lens[juce::jlimit (0, 3, box->getSelectedItemIndex())];
        }
        if (beat < 1.0e-6 && safe->onSongTimeSig)
        {
            safe->onSongTimeSig (n, d);
            safe->refreshAll();
            return;
        }
        safe->getEngine().changeTempoMap ([e, beat, n, d, forBars, oldNum, oldDen]
        {
            TempoMap::setTimeSigChange (*e, beat, n, d);
            if (forBars > 0)
                TempoMap::setTimeSigChange (*e, beat + forBars * n, oldNum, oldDen);
        });
        safe->refreshAll();
    }), true);
}

void TimelineRuler::mouseDown (const juce::MouseEvent& e)
{
    auto* ed = owner.getEdit();
    if (ed == nullptr)
        return;

    const auto beat = owner.xToBeat ((float) e.x);
    dragStartBeat = beat;

    // Tempo and time-signature tags: click to change, right-click for the menu (1.27)
    if (! isInLoopStrip (e.y))
    {
        for (const auto& t : tags)
            if (t.kind != 2 && t.area.expanded (2.0f).contains (e.position))
            {
                if (e.mods.isPopupMenu())
                {
                    drag = Drag::none;
                    if (t.kind == 0) owner.askTempoChange (t.beat);
                    else owner.askTimeSigChange (t.beat);
                    return;
                }
                // 1.28: the window opens when the click ends, so a drag that starts on a tag selects bars
                pendingTagKind = t.kind;
                pendingTagBeat = t.beat;
                drag = Drag::position;
                owner.clearRange();
                return;
            }
        pendingTagKind = -1;
        if (e.mods.isPopupMenu())
        {
            bool onMarker = false;
            for (const auto& m : Markers::get (*ed))
                onMarker = onMarker || std::abs ((float) e.x - (owner.beatToX (m.beat) + 8.0f)) <= 10.0f;
            if (! onMarker)
            {
                drag = Drag::none;
                showRulerMenu (beat);
                return;
            }
        }
    }

    // A marker flag: click jumps to it, right-click to delete
    if (! isInLoopStrip (e.y))
        for (const auto& m : Markers::get (*ed))
        {
            if (std::abs ((float) e.x - (owner.beatToX (m.beat) + 8.0f)) > 10.0f) continue;
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu menu;
                menu.addItem (1, "Delete this marker");
                menu.addItem (2, "Delete all markers");
                juce::Component::SafePointer<TimelineRuler> safe (this);
                auto node = m.node;
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, node] (int r)
                {
                    if (safe == nullptr || r == 0) return;
                    if (auto* edit = safe->owner.getEdit())
                    {
                        edit->getUndoManager().beginNewTransaction();
                        if (r == 1) Markers::remove (*edit, node); else Markers::clear (*edit);
                    }
                    safe->repaint();
                });
                drag = Drag::none;
                return;
            }
            owner.getEngine().setPositionSeconds (owner.beatToTime (m.beat).inSeconds());
            drag = Drag::none;
            return;
        }

    if (isInLoopStrip (e.y))
    {
        const auto loop = ed->getTransport().getLoopRange();
        origLoopStart = owner.timeToBeat (loop.getStart());
        origLoopEnd   = owner.timeToBeat (loop.getEnd());
        const auto x1 = owner.beatToX (origLoopStart), x2 = owner.beatToX (origLoopEnd);

        if (std::abs (e.x - x1) < 7)            drag = Drag::loopStart;
        else if (std::abs (e.x - x2) < 7)       drag = Drag::loopEnd;
        else if (e.x > x1 && e.x < x2)          drag = Drag::loopMove;
        else                                    drag = Drag::loopNew;
    }
    else
    {
        drag = Drag::position;
        owner.clearRange();             // a click moves the playhead; a drag selects bars (1.28)
        owner.getEngine().setPositionSeconds (owner.beatToTime (owner.snap (beat)).inSeconds());
    }
    repaint();
}

void TimelineRuler::mouseDrag (const juce::MouseEvent& e)
{
    auto* ed = owner.getEdit();
    if (ed == nullptr)
        return;

    const auto beat = owner.xToBeat ((float) e.x);
    const auto delta = beat - dragStartBeat;
    const auto minLen = juce::jmax (1.0, owner.snapMode == 3 ? owner.getBeatsPerBar() : 1.0);
    auto start = origLoopStart, end = origLoopEnd;

    switch (drag)
    {
        case Drag::position:
            // 1.28: dragging across the bar numbers selects those bars
            if (e.getDistanceFromDragStart() > 6)
            {
                drag = Drag::range;
                pendingTagKind = -1;
                owner.setRangeFromDrag (dragStartBeat, beat);
                return;
            }
            if (pendingTagKind >= 0) return;
            owner.getEngine().setPositionSeconds (owner.beatToTime (owner.snap (beat)).inSeconds());
            return;
        case Drag::range:
            owner.setRangeFromDrag (dragStartBeat, beat);
            return;
        case Drag::loopStart: start = juce::jmin (owner.snap (origLoopStart + delta), end - minLen); break;
        case Drag::loopEnd:   end   = juce::jmax (owner.snap (origLoopEnd + delta), start + minLen); break;
        case Drag::loopMove:
        {
            const auto len = origLoopEnd - origLoopStart;
            start = juce::jmax (0.0, owner.snap (origLoopStart + delta));
            end = start + len;
            break;
        }
        case Drag::loopNew:
            start = owner.snap (juce::jmin (dragStartBeat, beat));
            end   = juce::jmax (start + minLen, owner.snap (juce::jmax (dragStartBeat, beat)));
            ed->getTransport().looping = true;
            break;
        case Drag::none: return;
    }

    ed->getTransport().setLoopRange ({ owner.beatToTime (juce::jmax (0.0, start)), owner.beatToTime (end) });
    repaint();
    owner.lanesView.repaint();
}

void TimelineRuler::mouseUp (const juce::MouseEvent&)
{
    if (pendingTagKind >= 0 && drag == Drag::position)
    {
        const auto kind = pendingTagKind;
        pendingTagKind = -1;
        drag = Drag::none;
        if (kind == 0) owner.askTempoChange (pendingTagBeat);
        else owner.askTimeSigChange (pendingTagBeat);
        return;
    }
    pendingTagKind = -1;
    drag = Drag::none;
}
