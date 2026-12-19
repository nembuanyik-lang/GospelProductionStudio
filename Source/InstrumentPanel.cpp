#include "Dialogs.h"
#include "InstrumentPanel.h"
#include "SfzFiles.h"
#include "OrganPlugin.h"
#include "RhodesPlugin.h"
#include "PadPlugin.h"
#include "SynthPlugin.h"
#include "BassPlugin.h"
#include "SamplerPlugin.h"
#include "SoundLibrary.h"
#include "MySounds.h"
#include "StudioLookAndFeel.h"

namespace
{
    //==========================================================================
    //  One organ drawbar: drag down to pull it out (0-8), like the real thing.
    //==========================================================================
    class Drawbar final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Drawbar (OrganPlugin& o, int i) : organ (o), index (i)
        {
            setTooltip (juce::String (OrganPlugin::drawbarNames[i]) + " drawbar: drag down to pull out (0-8), double-click for 0/8");
        }

        void paint (juce::Graphics& g) override
        {
            const auto value = juce::jlimit (0, 8, organ.drawbars[(size_t) index].get());
            const auto colour = index < 2 ? juce::Colour (0xff6e3b22)
                              : (index == 4 || index == 6 || index == 7) ? juce::Colour (0xff1c1c1c)
                                                                          : juce::Colour (0xffeee8da);
            const auto textColour = (index == 4 || index == 6 || index == 7 || index < 2) ? juce::Colour (0xffeee8da) : juce::Colour (0xff1c1c1c);

            auto area = getLocalBounds().toFloat();
            auto labelArea = area.removeFromTop (18.0f);
            auto valueArea = area.removeFromBottom (20.0f);

            g.setColour (StudioColours::textDim);
            g.setFont (studioFont (11.0f, true));
            g.drawText (OrganPlugin::drawbarNames[index], labelArea, juce::Justification::centred);

            // Slot
            auto slot = area.withSizeKeepingCentre (area.getWidth() * 0.5f, area.getHeight());
            g.setColour (juce::Colour (0xff2e3138));
            g.fillRoundedRectangle (slot, 4.0f);

            // Bar pulled out to its value, with the number markings
            const auto step = slot.getHeight() / 9.0f;
            auto bar = slot.withHeight (step * (float) (value + 1)).reduced (2.0f, 1.0f);
            g.setColour (colour);
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (textColour.withAlpha (0.65f));
            g.setFont (studioFont (9.5f));
            for (int n = 1; n <= value; ++n)
                g.drawText (juce::String (n), bar.withY (slot.getY() + step * (float) n).withHeight (step), juce::Justification::centred);

            // Handle
            auto handle = juce::Rectangle<float> (slot.getX() - 6.0f, bar.getBottom() - 10.0f, slot.getWidth() + 12.0f, 12.0f);
            g.setColour (colour.brighter (0.15f));
            g.fillRoundedRectangle (handle, 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawRoundedRectangle (handle, 4.0f, 1.0f);

            g.setColour (StudioColours::gold);
            g.setFont (studioFont (14.0f, true));
            g.drawText (juce::String (value), valueArea, juce::Justification::centred);
        }

        void mouseDown (const juce::MouseEvent& e) override  { organ.getUndoManager()->beginNewTransaction(); setFromY (e.y); }
        void mouseDrag (const juce::MouseEvent& e) override  { setFromY (e.y); }
        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            auto& v = organ.drawbars[(size_t) index];
            v = v.get() > 0 ? 0 : 8;
            changed();
        }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
        {
            auto& v = organ.drawbars[(size_t) index];
            v = juce::jlimit (0, 8, v.get() + (w.deltaY < 0 ? 1 : -1));
            changed();
        }

        std::function<void()> onChange;

    private:
        void setFromY (int y)
        {
            const auto top = 18.0f, height = (float) getHeight() - 38.0f;
            const auto value = juce::jlimit (0, 8, (int) std::floor (((float) y - top) / height * 9.0f));
            if (value != organ.drawbars[(size_t) index].get())
            {
                organ.drawbars[(size_t) index] = value;
                changed();
            }
        }

        void changed()
        {
            organ.presetName = "Custom";
            repaint();
            if (onChange) onChange();
        }

        OrganPlugin& organ;
        int index;
    };

    //==========================================================================
    //==========================================================================
    //  My Sounds: one row per sound (key, name, hit or melodic, volume, play).
    //==========================================================================
    class SoundRow final : public juce::Component
    {
    public:
        SoundRow (StudioEngine& e, SamplerPlugin& p, te::AudioTrack& t, juce::ValueTree v)
            : engine (e), plugin (p), track (&t), slot (v)
        {
            for (int k = 24; k <= 108; ++k)
                keyBox.addItem (MySounds::keyName (k), k + 1);
            keyBox.setTooltip ("The key this sound plays on (melodic sounds: the lowest key)");
            keyBox.onChange = [this]
            {
                um()->beginNewTransaction ("Sound key");
                slot.setProperty ("key", keyBox.getSelectedId() - 1, um());
                refresh();
            };
            addAndMakeVisible (keyBox);

            name.setColour (juce::Label::textColourId, StudioColours::text);
            name.setFont (studioFont (13.5f, true));
            name.setEditable (false, true);
            name.setTooltip ("Double-click to rename");
            name.onTextChange = [this]
            {
                um()->beginNewTransaction ("Rename sound");
                slot.setProperty ("name", name.getText().trim(), um());
            };
            addAndMakeVisible (name);

            info.setColour (juce::Label::textColourId, StudioColours::textDim);
            info.setFont (studioFont (11.5f));
            addAndMakeVisible (info);

            modeBox.addItem ("Hit (plays as it is)", 1);
            modeBox.addItem ("Melodic (play tunes)", 2);
            modeBox.setTooltip ("Hit: a stab or shout plays once, whole. Melodic: one note spread over two octaves");
            modeBox.onChange = [this]
            {
                um()->beginNewTransaction ("Sound mode");
                MySounds::setMode (slot, modeBox.getSelectedId() == 2 ? MySounds::Mode::melodic : MySounds::Mode::hit, um());
                refresh();
            };
            addAndMakeVisible (modeBox);

            volume.setSliderStyle (juce::Slider::LinearHorizontal);
            volume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            volume.setRange (-24.0, 12.0, 0.5);
            volume.setTextValueSuffix (" dB");
            volume.setDoubleClickReturnValue (true, 0.0);
            volume.setTooltip ("Volume of this sound");
            // Saved when you let go (each change reloads the sounds)
            volume.onDragStart = [this] { um()->beginNewTransaction ("Sound volume"); };
            volume.onDragEnd = [this] { slot.setProperty ("volumeDb", (float) volume.getValue(), um()); };
            volume.onValueChange = [this]
            {
                if (! volume.isMouseButtonDown())
                {
                    um()->beginNewTransaction ("Sound volume");
                    slot.setProperty ("volumeDb", (float) volume.getValue(), um());
                }
            };
            addAndMakeVisible (volume);

            play.setTooltip ("Hear it");
            play.onClick = [this]
            {
                if (track != nullptr)
                    engine.setArmedTrack (track);
                const auto sl = MySounds::read (slot.getParent().getParent());
                const int key = (int) slot.getProperty ("key", 48);
                const bool melodic = (int) slot.getProperty ("mode", 0) == 1;
                const int root = (int) slot.getProperty ("root", -1);
                engine.audition ({ melodic && root >= key && root < key + 24 ? root : key }, false, melodic ? 900 : 2500);
            };
            addAndMakeVisible (play);

            remove.setTooltip ("Remove this sound (Ctrl+Z brings it back)");
            remove.onClick = [this]
            {
                auto parent = slot.getParent();
                um()->beginNewTransaction ("Remove sound");
                parent.removeChild (slot, um());
                if (onRemoved) onRemoved();
            };
            addAndMakeVisible (remove);

            refresh();
        }

        std::function<void()> onRemoved;

        void refresh()
        {
            const auto key = (int) slot.getProperty ("key", 48);
            const auto melodic = (int) slot.getProperty ("mode", 0) == 1;
            const auto root = (int) slot.getProperty ("root", -1);
            const juce::File file (slot["file"].toString());
            keyBox.setSelectedId (key + 1, juce::dontSendNotification);
            modeBox.setSelectedId (melodic ? 2 : 1, juce::dontSendNotification);
            name.setText (slot.getProperty ("name", file.getFileNameWithoutExtension()).toString(), juce::dontSendNotification);
            volume.setValue ((double) slot.getProperty ("volumeDb", 0.0f), juce::dontSendNotification);

            juce::String t;
            if (! file.existsAsFile())
                t = "File missing: " + file.getFileName();
            else if (melodic)
                t = "Keys " + MySounds::keyName (key) + " to " + MySounds::keyName (juce::jmin (127, key + 23))
                    + (root >= 0 ? juce::String::fromUTF8 ("  \xc2\xb7  recorded on ") + MySounds::keyName (root)
                                 : juce::String::fromUTF8 ("  \xc2\xb7  note not found: plays at ") + MySounds::keyName (key));
            else
                t = juce::String (MySounds::lengthSeconds (file), 1) + " s";
            info.setText (t, juce::dontSendNotification);
            info.setColour (juce::Label::textColourId, file.existsAsFile() ? StudioColours::textDim : StudioColours::warn);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (StudioColours::card);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f, 1.5f), 6.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 6);
            keyBox.setBounds (r.removeFromLeft (70).withSizeKeepingCentre (70, 26));
            r.removeFromLeft (10);
            remove.setBounds (r.removeFromRight (70).withSizeKeepingCentre (70, 26));
            r.removeFromRight (6);
            play.setBounds (r.removeFromRight (54).withSizeKeepingCentre (54, 26));
            r.removeFromRight (10);
            volume.setBounds (r.removeFromRight (150).withSizeKeepingCentre (150, 24));
            r.removeFromRight (8);
            modeBox.setBounds (r.removeFromRight (170).withSizeKeepingCentre (170, 26));
            r.removeFromRight (8);
            name.setBounds (r.removeFromTop (r.getHeight() / 2 + 2));
            info.setBounds (r);
        }

    private:
        juce::UndoManager* um() { return plugin.getUndoManager(); }

        StudioEngine& engine;
        SamplerPlugin& plugin;
        te::AudioTrack* track;
        juce::ValueTree slot;
        juce::ComboBox keyBox, modeBox;
        juce::Label name, info;
        juce::Slider volume;
        juce::TextButton play { "Play" }, remove { "Remove" };
    };

    //==========================================================================
    class PanelContent final : public juce::Component,
                               public juce::FileDragAndDropTarget,
                               private juce::Timer
    {
    public:
        PanelContent (StudioEngine& e, te::AudioTrack& t) : engine (e), track (&t)
        {
            instrumentBox.setTooltip ("Instrument for this track");
            fillInstrumentBox();
            instrumentBox.onChange = [this]
            {
                const auto sel = instrumentBox.getSelectedId();
                if (sel == 900 || (sel >= 1000 && sel < 1100) || (sel >= 1200 && sel < 1300))
                {
                    juce::Component::SafePointer<PanelContent> safe (this);
                    auto apply = [safe] (const juce::File& f)
                    {
                        if (safe == nullptr || safe->track == nullptr) return;
                        safe->track->edit.getUndoManager().beginNewTransaction();
                        safe->engine.setSfzInstrument (*safe->track, f);
                        safe->rebuild();
                    };
                    const auto list = SfzFiles::recent();
                    rebuild();      // shows the current instrument again until the new one is chosen
                    const auto choices = SfzFiles::installedChoices();
                    if (sel == 900)                                                 SfzFiles::choose (this, apply);
                    else if (sel >= 1200 && sel - 1200 < (int) choices.size())      SfzFiles::check (this, choices[(size_t) (sel - 1200)].file, apply);
                    else if (sel < 1100 && sel - 1000 < list.size())                SfzFiles::check (this, list[sel - 1000], apply);
                    return;
                }
                if (sel == 901)
                {
                    rebuild();
                    juce::Component::SafePointer<PanelContent> safe (this);
                    SfzFiles::showFreeInstruments ([safe] (const juce::File& f)
                    {
                        if (safe == nullptr || safe->track == nullptr) return;
                        safe->track->edit.getUndoManager().beginNewTransaction();
                        safe->engine.setSfzInstrument (*safe->track, f);
                        safe->rebuild();
                    });
                    return;
                }
                const auto i = sel - 1;
                if (! juce::isPositiveAndBelow (i, (int) Instruments::all().size()) || track == nullptr)
                    return;
                track->edit.getUndoManager().beginNewTransaction();
                engine.setInstrument (*track, Instruments::all()[(size_t) i].id);
                rebuild();
            };
            addAndMakeVisible (instrumentBox);

            libraryButton.onClick = [] { SoundLibrary::openWindow(); };
            addChildComponent (libraryButton);

            rebuild();
            startTimerHz (8);
            setSize (800, 490);
        }

        void rebuild()
        {
            // Remove the controls of the previous instrument
            for (auto* c : controls)
                removeChildComponent (c);
            controls.clear();
            drawbarComps.clear();
            organ = nullptr;
            rhodes = nullptr;
            synth = nullptr;
            synthMono = nullptr;
            synthOctave = nullptr;
            bass = nullptr;
            rhodesSliders.clear();
            sampler = nullptr;
            soundList = nullptr;
            soundRows.clear();

            if (track == nullptr)
                return;

            plugin = StudioEngine::getInstrumentPlugin (*track);
            organ = dynamic_cast<OrganPlugin*> (plugin.get());
            rhodes = dynamic_cast<RhodesPlugin*> (plugin.get());
            pad = dynamic_cast<PadPlugin*> (plugin.get());
            synth = dynamic_cast<SynthPlugin*> (plugin.get());
            bass = dynamic_cast<BassPlugin*> (plugin.get());
            sampler = dynamic_cast<SamplerPlugin*> (plugin.get());

            fillInstrumentBox();
            const auto currentId = StudioEngine::getInstrumentId (*track);
            for (size_t i = 0; i < Instruments::all().size(); ++i)
                if (currentId == Instruments::all()[i].id)
                    instrumentBox.setSelectedId ((int) i + 1, juce::dontSendNotification);
            if (sampler != nullptr && sampler->isSfzFile())
            {
                const auto list = SfzFiles::recent();
                const auto choices = SfzFiles::installedChoices();
                int choiceAt = -1;
                for (int i = 0; i < (int) choices.size(); ++i)
                    if (choices[(size_t) i].file == sampler->getSfzFile()) choiceAt = i;
                const auto at = list.indexOf (sampler->getSfzFile());
                if (choiceAt >= 0)  instrumentBox.setSelectedId (1200 + choiceAt, juce::dontSendNotification);
                else if (at >= 0)   instrumentBox.setSelectedId (1000 + at, juce::dontSendNotification);
                else                instrumentBox.setText (SfzFiles::displayName (sampler->getSfzFile()), juce::dontSendNotification);
            }

            if (organ != nullptr)      buildOrgan();
            else if (rhodes != nullptr) buildRhodes();
            else if (pad != nullptr)    buildPad();
            else if (synth != nullptr)  buildSynth();
            else if (bass != nullptr)   buildBass();
            else if (sampler != nullptr && sampler->isMySounds()) buildMySounds();
            else if (sampler != nullptr) buildSampler();

            resized();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            using namespace StudioColours;
            g.fillAll (background);

            g.setColour (textDim);
            g.setFont (studioFont (12.0f));
            for (const auto& [area, text] : labels)
                g.drawText (text, area, juce::Justification::bottomLeft, true);

            g.setColour (text);
            g.setFont (studioFont (18.0f, true));
            g.drawText (track != nullptr ? track->getName() : juce::String(), titleArea, juce::Justification::centredLeft, true);

            if (sampler != nullptr)
            {
                g.setFont (studioFont (13.5f));
                const auto st = sampler->getStatus();
                g.setColour (st == SamplerPlugin::Status::ready ? good : (st == SamplerPlugin::Status::loading ? textDim : warn));
                juce::String msg;
                const auto count = sampler->isMySounds() ? (int) MySounds::read (sampler->state).size() : 0;
                if (sampler->isMySounds() && st == SamplerPlugin::Status::ready)
                    msg = count == 0 ? juce::String ("No sounds yet. Drag audio files (WAV, AIFF, FLAC, OGG, MP3) onto this window, or click \"Add sounds\".")
                                     : juce::String (count) + (count == 1 ? " sound" : " sounds") + juce::String::fromUTF8 ("  \xc2\xb7  ")
                                       + SoundLibrary::formatSize (sampler->getMemoryBytes()) + " in memory. Play them from the keyboard or the piano roll.";
                else switch (st)
                {
                    case SamplerPlugin::Status::ready:
                        msg = juce::String::fromUTF8 ("Ready  ·  ") + SoundLibrary::formatSize (sampler->getMemoryBytes()) + " of samples in memory";
                        if (sampler->isSfzFile())
                        {
                            const auto w = sampler->getWarnings();
                            const auto n = sampler->getRegionCount();
                            msg << juce::String::fromUTF8 ("  ·  ") << n << (n == 1 ? " recording" : " recordings");
                            if (! w.isEmpty())
                                msg << ". Note: " << w[0] << (w.size() > 1 ? " (and " + juce::String (w.size() - 1) + " more)" : juce::String());
                        }
                        break;
                    case SamplerPlugin::Status::loading:
                        msg = "Loading samples...";
                        if (const auto pr = sampler->getLoadProgress(); pr > 0.0f)
                            msg << "  " << juce::roundToInt (pr * 100.0f) << " %";
                        break;
                    case SamplerPlugin::Status::notInstalled:
                        msg = sampler->isSfzFile()
                                ? "The SFZ file is not where it was: " + sampler->sfzPath.get() + ". Was its folder moved or renamed? Choose it again: Instrument > \"Load an SFZ instrument...\". Until then it plays Studio Keys."
                                : sampler->isGuitar()
                                ? "Playing the built-in guitar. Download the guitar pack in the Sound Library for real recorded guitar."
                                : sampler->isPercussion()
                                ? "Playing the built-in percussion. Download African Percussion in the Sound Library for recorded congas, shakers and bells."
                                : "This sound pack is not downloaded yet. Until it is, the track plays the simple Studio Keys sound.";
                        break;
                    case SamplerPlugin::Status::failed:
                        msg = sampler->isSfzFile()
                                ? juce::String ("This SFZ file could not be played: no recording in it could be read. Unzip the whole download again and choose the .sfz inside it.")
                                : juce::String ("The sound pack could not be loaded. Remove it and download it again in the Sound Library.");
                        break;
                }
                g.drawFittedText (msg, statusArea, juce::Justification::centredLeft, 2);
            }

            if (organ != nullptr)
            {
                g.setColour (gold);
                g.setFont (studioFont (14.0f, true));
                g.drawText ("Registration  " + organ->getRegistration(), statusArea, juce::Justification::centredLeft);

                // Leslie speed light
                const auto fast = organ->isLeslieFast() && organ->leslie.get() != 0;
                g.setColour (organ->leslie.get() == 0 ? cardBorder : (fast ? bad : good));
                g.fillEllipse (leslieLight.toFloat());
                g.setColour (textDim);
                g.setFont (studioFont (11.5f));
                g.drawText (organ->leslie.get() == 0 ? "Leslie off" : (fast ? "Fast" : "Slow"),
                            leslieLight.translated (16, -2).withWidth (60).withHeight (16), juce::Justification::centredLeft);
            }

            if (rhodes != nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (13.5f));
                g.drawFittedText ("Built from the sound of a real tine and pickup: play softly for a round, bell-like tone, hard for the growl (bark). "
                                  "The sustain pedal works.", statusArea, juce::Justification::centredLeft, 2);
            }

            if (pad != nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (13.5f));
                g.drawFittedText ("A soft carpet of sound for under a worship song: hold whole chords, let them swell in and fade out. "
                                  "The sustain pedal works.", statusArea, juce::Justification::centredLeft, 2);
            }

            if (bass != nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (13.5f));
                g.drawFittedText ("Built from the sound of a real plucked string: soft is round and warm, hard has punch. "
                                  "Pitch bend works for slides.", statusArea, juce::Justification::centredLeft, 2);
            }

            if (synth != nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (13.5f));
                g.drawFittedText ("Choose a Sound below, then shape it. Pitch bend, the mod wheel (vibrato) and the sustain pedal work.", statusArea, juce::Justification::centredLeft, 2);
            }

            if (plugin != nullptr && organ == nullptr && sampler == nullptr && rhodes == nullptr && bass == nullptr && pad == nullptr && synth == nullptr)
            {
                g.setColour (textDim);
                g.setFont (studioFont (14.0f));
                g.drawText ("Studio Keys is the simple built-in sound. Choose Grand Piano or Gospel Organ above for real instruments.",
                            statusArea, juce::Justification::centredLeft, true);
            }
        }

        void resized() override
        {
            labels.clear();
            auto area = getLocalBounds().reduced (18, 14);
            auto top = area.removeFromTop (30);
            titleArea = top.removeFromLeft (200);
            instrumentBox.setBounds (top.removeFromLeft (280));
            top.removeFromLeft (10);
            libraryButton.setBounds (top.removeFromLeft (150));
            area.removeFromTop (8);
            statusArea = area.removeFromTop (34);
            area.removeFromTop (6);

            libraryButton.setVisible (sampler != nullptr && ! sampler->isMySounds() && sampler->getStatus() != SamplerPlugin::Status::ready);

            if (organ != nullptr)
                layoutOrgan (area);
            else if (rhodes != nullptr)
                layoutRhodes (area);
            else if (pad != nullptr)
                layoutPad (area);
            else if (synth != nullptr)
                layoutSynth (area);
            else if (bass != nullptr)
                layoutBass (area);
            else if (sampler != nullptr && sampler->isMySounds())
                layoutMySounds (area);
            else if (sampler != nullptr)
                layoutSampler (area);
        }

    private:
        void fillInstrumentBox()
        {
            instrumentBox.clear (juce::dontSendNotification);
            int id = 1;
            juce::String lastGroup;
            for (const auto& c : Instruments::all())
            {
                if (lastGroup != c.group)
                {
                    instrumentBox.addSectionHeading (c.group);
                    lastGroup = c.group;
                }
                instrumentBox.addItem (c.name, id++);
            }
            const auto choices = SfzFiles::installedChoices();
            if (! choices.empty())
            {
                instrumentBox.addSectionHeading ("Free instruments (installed)");
                for (int i = 0; i < (int) choices.size() && i < 100; ++i)
                    instrumentBox.addItem (choices[(size_t) i].name, 1200 + i);
            }
            instrumentBox.addSectionHeading ("SFZ instruments (your downloads)");
            const auto list = SfzFiles::recent();
            const auto names = SfzFiles::namesFor (list);
            for (int i = 0; i < list.size(); ++i)
                if (std::none_of (choices.begin(), choices.end(), [&] (const auto& c) { return c.file == list[i]; }))
                    instrumentBox.addItem (names[i], 1000 + i);
            instrumentBox.addItem ("Load an SFZ instrument...", 900);
            instrumentBox.addItem ("Free SFZ instruments to download...", 901);
        }

        //---------------------------------------------------------------------
        void buildOrgan()
        {
            for (int i = 0; i < 9; ++i)
            {
                auto* d = new Drawbar (*organ, i);
                d->onChange = [this] { refreshOrganControls(); };
                drawbarComps.add (d);
                addControl (d);
            }

            auto* presets = addControl (new juce::ComboBox());
            presets->setTextWhenNothingSelected ("Preset...");
            for (size_t i = 0; i < OrganPlugin::presets().size(); ++i)
                presets->addItem (juce::String (OrganPlugin::presets()[i].name) + "   " + OrganPlugin::presets()[i].registration, (int) i + 1);
            presets->setText (organ->presetName.get(), juce::dontSendNotification);
            presets->onChange = [this, presets]
            {
                const auto i = presets->getSelectedId() - 1;
                if (! juce::isPositiveAndBelow (i, (int) OrganPlugin::presets().size()))
                    return;
                organ->getUndoManager()->beginNewTransaction();
                organ->applyPreset (OrganPlugin::presets()[(size_t) i]);
                refreshOrganControls();
            };
            presetBox = presets;

            auto toggle = [this] (const juce::String& text, juce::CachedValue<bool>& value, const juce::String& tip)
            {
                auto* t = addControl (new juce::ToggleButton (text));
                t->setTooltip (tip);
                t->setToggleState (value.get(), juce::dontSendNotification);
                t->onClick = [this, t, &value] { value = t->getToggleState(); organ->presetName = "Custom"; repaint(); };
                t->setWantsKeyboardFocus (false);
                return t;
            };
            percOn    = toggle ("Percussion", organ->percOn, "Percussion: a bright 'ping' on the first note of each phrase (turns off the 1' drawbar)");
            percThird = toggle ("Third", organ->percThird, "On: 3rd harmonic (2 2/3'), off: 2nd harmonic (4')");
            percSoft  = toggle ("Soft", organ->percSoft, "Softer percussion");
            percFast  = toggle ("Fast", organ->percFast, "Fast decay (on) or slow decay (off)");

            auto* vib = addControl (new juce::ComboBox());
            vib->addItemList ({ "Vibrato off", "Vibrato V1", "Vibrato V2", "Vibrato V3", "Chorus C1", "Chorus C2", "Chorus C3" }, 1);
            vib->setSelectedItemIndex (organ->vibrato.get(), juce::dontSendNotification);
            vib->onChange = [this, vib] { organ->vibrato = vib->getSelectedItemIndex(); organ->presetName = "Custom"; };
            vibratoBox = vib;

            const char* leslieNames[] = { "Off", "Slow", "Fast" };
            for (int i = 0; i < 3; ++i)
            {
                auto* b = addControl (new juce::TextButton (leslieNames[i]));
                b->setClickingTogglesState (true);
                b->setRadioGroupId (4101);
                b->setWantsKeyboardFocus (false);
                b->setTooltip ("Leslie speaker. The mod wheel on your keyboard also switches between slow and fast.");
                b->onClick = [this, i] { organ->setLeslie (i); repaint(); };
                leslieButtons.add (b);
            }

            auto slider = [this] (juce::CachedValue<float>& value, double lo, double hi, const juce::String& suffix, const juce::String& tip)
            {
                auto* s = addControl (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                s->setRange (lo, hi, 0.01);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
                s->setTextValueSuffix (suffix);
                s->setValue (value.get(), juce::dontSendNotification);
                s->setTooltip (tip);
                s->onDragStart = [this] { organ->getUndoManager()->beginNewTransaction(); };
                s->onValueChange = [s, &value] { value = (float) s->getValue(); };
                return s;
            };
            driveSlider  = slider (organ->drive, 0.0, 1.0, "", "Overdrive: the growl of the tube amplifier");
            clickSlider  = slider (organ->click, 0.0, 1.0, "", "Key click at the start of each note");
            volumeSlider = slider (organ->volumeDb, -24.0, 6.0, " dB", "Organ volume");

            refreshOrganControls();
        }

        void refreshOrganControls()
        {
            if (organ == nullptr)
                return;
            percOn->setToggleState (organ->percOn.get(), juce::dontSendNotification);
            percThird->setToggleState (organ->percThird.get(), juce::dontSendNotification);
            percSoft->setToggleState (organ->percSoft.get(), juce::dontSendNotification);
            percFast->setToggleState (organ->percFast.get(), juce::dontSendNotification);
            vibratoBox->setSelectedItemIndex (organ->vibrato.get(), juce::dontSendNotification);
            leslieButtons[juce::jlimit (0, 2, organ->leslie.get())]->setToggleState (true, juce::dontSendNotification);
            driveSlider->setValue (organ->drive.get(), juce::dontSendNotification);
            clickSlider->setValue (organ->click.get(), juce::dontSendNotification);
            volumeSlider->setValue (organ->volumeDb.get(), juce::dontSendNotification);
            presetBox->setText (organ->presetName.get(), juce::dontSendNotification);
            for (auto* d : drawbarComps) d->repaint();
            repaint();
        }

        void layoutOrgan (juce::Rectangle<int> area)
        {
            auto bars = area.removeFromLeft (9 * 46);
            for (int i = 0; i < drawbarComps.size(); ++i)
                drawbarComps[i]->setBounds (bars.removeFromLeft (46).reduced (3, 0));

            area.removeFromLeft (24);
            auto row = [&] (int h, const juce::String& label)
            {
                labels.push_back ({ area.removeFromTop (16), label });
                auto r = area.removeFromTop (h);
                area.removeFromTop (8);
                return r;
            };

            presetBox->setBounds (row (28, "Preset"));
            {
                auto r = row (26, "Percussion");
                percOn->setBounds (r.removeFromLeft (110));
                percThird->setBounds (r.removeFromLeft (72));
                percSoft->setBounds (r.removeFromLeft (64));
                percFast->setBounds (r);
            }
            vibratoBox->setBounds (row (28, "Vibrato / chorus"));
            {
                auto r = row (28, "Leslie (or use the mod wheel)");
                leslieLight = r.removeFromRight (80).withSizeKeepingCentre (80, 12).removeFromLeft (12);
                const auto w = r.getWidth() / 3;
                for (auto* b : leslieButtons)
                    b->setBounds (r.removeFromLeft (w).reduced (2, 0));
            }
            driveSlider->setBounds (row (24, "Drive"));
            clickSlider->setBounds (row (24, "Key click"));
            volumeSlider->setBounds (row (24, "Volume"));
        }

        //---------------------------------------------------------------------
        //---------------------------------------------------------------------
        void buildRhodes()
        {
            auto* presets = addControl (new juce::ComboBox());
            presets->setTextWhenNothingSelected ("Preset...");
            for (size_t i = 0; i < RhodesPlugin::presets().size(); ++i)
                presets->addItem (RhodesPlugin::presets()[i].name, (int) i + 1);
            presets->setText (rhodes->presetName.get(), juce::dontSendNotification);
            presets->onChange = [this, presets]
            {
                const auto i = presets->getSelectedId() - 1;
                if (! juce::isPositiveAndBelow (i, (int) RhodesPlugin::presets().size())) return;
                rhodes->getUndoManager()->beginNewTransaction();
                rhodes->applyPreset (RhodesPlugin::presets()[(size_t) i]);
                for (auto& [sl, value] : rhodesSliders) sl->setValue (value->get(), juce::dontSendNotification);
            };
            presetBox = presets;

            auto slider = [this, presets] (juce::CachedValue<float>& value, double lo, double hi, double step, const juce::String& suffix, const juce::String& tip)
            {
                auto* sl = addControl (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                sl->setRange (lo, hi, step);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
                sl->setTextValueSuffix (suffix);
                sl->setValue (value.get(), juce::dontSendNotification);
                sl->setTooltip (tip);
                sl->onDragStart = [this] { rhodes->getUndoManager()->beginNewTransaction(); };
                sl->onValueChange = [this, sl, &value, presets]
                {
                    value = (float) sl->getValue();
                    rhodes->presetName = "Custom";
                    presets->setText ("Custom", juce::dontSendNotification);
                };
                rhodesSliders.push_back ({ sl, &value });
                return sl;
            };
            slider (rhodes->tone, 0.0, 1.0, 0.01, "", "Tone: lower is darker and warmer, higher is brighter");
            slider (rhodes->bell, 0.0, 1.0, 0.01, "", "Bell: the metallic 'ding' at the start of each note");
            slider (rhodes->bark, 0.0, 1.0, 0.01, "", "Bark: how much the sound growls when you play hard");
            slider (rhodes->tremRate, 0.5, 10.0, 0.1, " Hz", "Tremolo speed: how fast the sound moves between left and right");
            slider (rhodes->tremDepth, 0.0, 1.0, 0.01, "", "Tremolo depth: 0 is off");
            slider (rhodes->drive, 0.0, 1.0, 0.01, "", "Amp drive: warmth, then grit");
            slider (rhodes->decay, 0.5, 2.0, 0.01, "x", "How long notes ring (1x = natural)");
            slider (rhodes->volumeDb, -24.0, 6.0, 0.1, " dB", "Electric piano volume");
        }

        void layoutRhodes (juce::Rectangle<int> area)
        {
            const char* names[] = { "Tone", "Bell", "Bark (growl when played hard)", "Tremolo speed", "Tremolo depth", "Amp drive", "Ring length", "Volume" };
            auto row = [&] (juce::Rectangle<int>& col, int h, const juce::String& label)
            {
                labels.push_back ({ col.removeFromTop (16), label });
                auto r = col.removeFromTop (h);
                col.removeFromTop (8);
                return r;
            };
            auto left = area.removeFromLeft (area.getWidth() / 2 - 10);
            area.removeFromLeft (20);
            auto right = area;
            presetBox->setBounds (row (left, 28, "Preset").withWidth (300));
            for (size_t i = 0; i < rhodesSliders.size(); ++i)
            {
                auto& col = i < 3 ? left : right;
                rhodesSliders[i].first->setBounds (row (col, 26, names[i]));
            }
        }

        void buildBass()
        {
            auto* presets = addControl (new juce::ComboBox());
            presets->setTextWhenNothingSelected ("Preset...");
            for (size_t i = 0; i < BassPlugin::presets().size(); ++i)
                presets->addItem (BassPlugin::presets()[i].name, (int) i + 1);
            presets->setText (bass->presetName.get(), juce::dontSendNotification);
            presets->onChange = [this, presets]
            {
                const auto i = presets->getSelectedId() - 1;
                if (! juce::isPositiveAndBelow (i, (int) BassPlugin::presets().size())) return;
                bass->getUndoManager()->beginNewTransaction();
                bass->applyPreset (BassPlugin::presets()[(size_t) i]);
                for (auto& [sl, value] : rhodesSliders) sl->setValue (value->get(), juce::dontSendNotification);
            };
            presetBox = presets;

            auto slider = [this, presets] (juce::CachedValue<float>& value, double lo, double hi, double step, const juce::String& suffix, const juce::String& tip)
            {
                auto* sl = addControl (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                sl->setRange (lo, hi, step);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
                sl->setTextValueSuffix (suffix);
                sl->setValue (value.get(), juce::dontSendNotification);
                sl->setTooltip (tip);
                sl->onDragStart = [this] { bass->getUndoManager()->beginNewTransaction(); };
                sl->onValueChange = [this, sl, &value, presets]
                {
                    value = (float) sl->getValue();
                    bass->presetName = "Custom";
                    presets->setText ("Custom", juce::dontSendNotification);
                };
                rhodesSliders.push_back ({ sl, &value });
                return sl;
            };
            slider (bass->tone, 0.0, 1.0, 0.01, "", "Tone: lower is darker and rounder, higher is brighter");
            slider (bass->pickupPos, 0.0, 1.0, 0.01, "", "Pickup: 0 near the neck (deep and round), 1 near the bridge (tight and growly)");
            slider (bass->pluck, 0.0, 1.0, 0.01, "", "Pluck: 0 fingers (soft and warm), 1 a pick (clear attack)");
            slider (bass->slap, 0.0, 1.0, 0.01, "", "Slap: the bright, clacky thumb sound for praise breaks; 0 is off");
            slider (bass->mute, 0.0, 1.0, 0.01, "", "Mute: a palm resting on the strings; higher is a shorter, thumpy note");
            slider (bass->sub, 0.0, 1.0, 0.01, "", "Sub: extra deep low end (modern gospel); check it on headphones");
            slider (bass->drive, 0.0, 1.0, 0.01, "", "Amp drive: warmth, then grit");
            slider (bass->punch, 0.0, 1.0, 0.01, "", "Punch: holds every note at an even level, like a studio compressor");
            slider (bass->sustain, 0.5, 2.0, 0.01, "x", "How long notes ring (1x = natural)");
            slider (bass->volumeDb, -24.0, 6.0, 0.1, " dB", "Bass volume");
        }

        void buildPad()
        {
            auto* presets = addControl (new juce::ComboBox());
            presets->setTextWhenNothingSelected ("Preset...");
            for (size_t i = 0; i < PadPlugin::presets().size(); ++i)
                presets->addItem (PadPlugin::presets()[i].name, (int) i + 1);
            presets->setText (pad->presetName.get(), juce::dontSendNotification);
            presets->onChange = [this, presets]
            {
                const auto i = presets->getSelectedId() - 1;
                if (! juce::isPositiveAndBelow (i, (int) PadPlugin::presets().size())) return;
                pad->getUndoManager()->beginNewTransaction();
                pad->applyPreset (PadPlugin::presets()[(size_t) i]);
                for (auto& [sl, value] : rhodesSliders) sl->setValue (value->get(), juce::dontSendNotification);
            };
            presetBox = presets;

            auto slider = [this, presets] (juce::CachedValue<float>& value, double lo, double hi, double step, const juce::String& suffix, const juce::String& tip)
            {
                auto* sl = addControl (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                sl->setRange (lo, hi, step);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
                sl->setTextValueSuffix (suffix);
                sl->setValue (value.get(), juce::dontSendNotification);
                sl->setTooltip (tip);
                sl->onDragStart = [this] { pad->getUndoManager()->beginNewTransaction(); };
                sl->onValueChange = [this, sl, &value, presets]
                {
                    value = (float) sl->getValue();
                    pad->presetName = "Custom";
                    presets->setText ("Custom", juce::dontSendNotification);
                };
                rhodesSliders.push_back ({ sl, &value });
                return sl;
            };
            slider (pad->brightness, 0.0, 1.0, 0.01, "", "Brightness: lower is darker and softer, higher is brighter and clearer");
            slider (pad->warmth, 0.0, 1.0, 0.01, "", "Warmth: how wide and lush the sound is (the layers drift apart a little)");
            slider (pad->movement, 0.0, 1.0, 0.01, "", "Movement: the sound slowly breathes and drifts; 0 is still");
            slider (pad->air, 0.0, 1.0, 0.01, "", "Air: a soft shimmer an octave above");
            slider (pad->attack, 0.01, 6.0, 0.01, " s", "Swell in: how slowly each chord fades in");
            slider (pad->release, 0.1, 10.0, 0.1, " s", "Fade out: how long it rings after you let go");
            slider (pad->space, 0.0, 1.0, 0.01, "", "Space: from close and dry to a large hall");
            slider (pad->volumeDb, -24.0, 6.0, 0.1, " dB", "Pad volume");
        }

        //---------------------------------------------------------------------
        //  The synthesizer (1.40): a preset list by kind of sound, then the few
        //  controls that matter for the engine the preset uses
        void buildSynth()
        {
            synthLabels.clear();
            auto* presets = addControl (new juce::ComboBox());
            presets->setTextWhenNothingSelected ("Preset...");
            juce::String lastCategory;
            for (size_t i = 0; i < SynthPlugin::presets().size(); ++i)
            {
                const auto& p = SynthPlugin::presets()[i];
                if (lastCategory != p.category) { presets->addSectionHeading (p.category); lastCategory = p.category; }
                presets->addItem (p.name, (int) i + 1);
            }
            presets->setText (synth->presetName.get(), juce::dontSendNotification);
            juce::Component::SafePointer<PanelContent> safe (this);
            presets->onChange = [this, presets, safe]
            {
                const auto i = presets->getSelectedId() - 1;
                if (! juce::isPositiveAndBelow (i, (int) SynthPlugin::presets().size())) return;
                synth->getUndoManager()->beginNewTransaction();
                synth->applyPreset (SynthPlugin::presets()[(size_t) i]);
                // Another engine may need other controls: rebuild once this box has finished its job
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->rebuild(); });
            };
            presetBox = presets;

            auto slider = [this, presets] (juce::CachedValue<float>& value, double lo, double hi, double step, const juce::String& suffix,
                                           const juce::String& label, const juce::String& tip, double skewMid = 0.0)
            {
                auto* sl = addControl (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                sl->setRange (lo, hi, step);
                if (skewMid > 0.0) sl->setSkewFactorFromMidPoint (skewMid);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
                sl->setTextValueSuffix (suffix);
                sl->setValue (value.get(), juce::dontSendNotification);
                sl->setTooltip (tip);
                sl->onDragStart = [this] { synth->getUndoManager()->beginNewTransaction(); };
                sl->onValueChange = [this, sl, &value, presets]
                {
                    value = (float) sl->getValue();
                    synth->presetName = "Custom";
                    presets->setText ("Custom", juce::dontSendNotification);
                };
                rhodesSliders.push_back ({ sl, &value });
                synthLabels.add (label);
                return sl;
            };

            // Column 1: the tone, depending on the engine
            switch (synth->engine.get())
            {
                case SynthPlugin::fmPiano:
                    slider (synth->fmIndex, 0.0, 1.0, 0.01, "", "Brightness (bark)", "How bright and barky the notes are; harder playing is brighter still");
                    slider (synth->bell, 0.0, 1.0, 0.01, "", "Bell (the ding)", "The glassy ding at the start of each note");
                    break;
                case SynthPlugin::brightPiano:
                    slider (synth->fmIndex, 0.0, 1.0, 0.01, "", "Brightness", "How bright and cutting the piano is");
                    break;
                case SynthPlugin::logDrum:
                    slider (synth->bell, 0.0, 1.0, 0.01, "", "Knock", "The knock at the start of each hit (0 for a smooth 808)");
                    slider (synth->drive, 0.0, 1.0, 0.01, "", "Warmth (drive)", "Rounder and louder, then gritty; helps on small speakers");
                    break;
                default:
                    slider (synth->cutoff, 0.0, 1.0, 0.01, "", "Brightness (filter)", "Lower is darker and softer, higher is brighter");
                    slider (synth->resonance, 0.0, 1.0, 0.01, "", "Edge (resonance)", "A sharper, singing edge where the filter closes");
                    slider (synth->filterEnv, -1.0, 1.0, 0.01, "", "Filter sweep", "How much the filter opens at the start of each note (plucks and brass)");
                    slider (synth->detune, 0.0, 1.0, 0.01, "", "Width (detune)", "How far the layers drift apart: wider and lusher");
                    slider (synth->sub, 0.0, 1.0, 0.01, "", "Deep sub", "A round floor an octave below; check it on headphones");
                    break;
            }
            synthFirstColumn = (int) rhodesSliders.size();

            // Column 2: how each note starts, holds and ends
            slider (synth->attack, 0.001, 6.0, 0.001, " s", "Swell in", "How slowly each note fades in", 0.3);
            slider (synth->decay, 0.05, 10.0, 0.01, " s", "Fade while held", "How quickly a held note fades down to the hold level", 1.0);
            slider (synth->sustain, 0.0, 1.0, 0.01, "", "Hold level", "How loud a held note stays (0: it fades away, like a pluck or a piano)");
            slider (synth->release, 0.02, 8.0, 0.01, " s", "Fade out", "How long it rings after you let go", 0.6);
            slider (synth->glide, 0.0, 0.5, 0.005, " s", "Glide", "Slide from one note to the next (one note at a time sounds)", 0.08);

            // Column 3: movement and effects
            slider (synth->vibrato, 0.0, 1.0, 0.01, "", "Vibrato", "A gentle wobble that grows in on long notes");
            slider (synth->chorus, 0.0, 1.0, 0.01, "", "Chorus", "Width and shimmer");
            slider (synth->echo, 0.0, 1.0, 0.01, "", "Echo", "Repeats in time with the song (dotted eighths for most presets)");
            slider (synth->space, 0.0, 1.0, 0.01, "", "Space", "From close and dry to a large hall");
            slider (synth->volumeDb, -24.0, 6.0, 0.1, " dB", "Volume", "Synth volume");

            auto* monoButton = addControl (new juce::ToggleButton ("One note at a time (bass and lead)"));
            monoButton->setToggleState (synth->mono.get(), juce::dontSendNotification);
            monoButton->onClick = [this, monoButton]
            {
                synth->getUndoManager()->beginNewTransaction();
                synth->mono = monoButton->getToggleState();
            };
            synthMono = monoButton;

            auto* octaveBox = addControl (new juce::ComboBox());
            for (int o = -2; o <= 2; ++o)
                octaveBox->addItem (o == 0 ? juce::String ("Octave: as played") : "Octave " + juce::String (o > 0 ? "+" : "") + juce::String (o), o + 3);
            octaveBox->setSelectedId (synth->octave.get() + 3, juce::dontSendNotification);
            octaveBox->onChange = [this, octaveBox]
            {
                synth->getUndoManager()->beginNewTransaction();
                synth->octave = octaveBox->getSelectedId() - 3;
            };
            synthOctave = octaveBox;
        }

        void layoutSynth (juce::Rectangle<int> area)
        {
            auto row = [&] (juce::Rectangle<int>& col, int h, const juce::String& label)
            {
                labels.push_back ({ col.removeFromTop (16), label });
                auto r = col.removeFromTop (h);
                col.removeFromTop (8);
                return r;
            };
            auto top = area.removeFromTop (52);
            presetBox->setBounds (row (top, 28, "Sound").withWidth (320));
            auto rest = top;
            juce::ignoreUnused (rest);
            if (synthOctave != nullptr) synthOctave->setBounds (juce::Rectangle<int> (presetBox->getRight() + 14, presetBox->getY(), 160, 28));
            if (synthMono != nullptr) synthMono->setBounds (juce::Rectangle<int> (presetBox->getRight() + 186, presetBox->getY(), 260, 28));
            area.removeFromTop (4);
            const auto colW = (area.getWidth() - 40) / 3;
            juce::Rectangle<int> cols[3] = { area.removeFromLeft (colW), {}, {} };
            area.removeFromLeft (20);
            cols[1] = area.removeFromLeft (colW);
            area.removeFromLeft (20);
            cols[2] = area;
            for (size_t i = 0; i < rhodesSliders.size(); ++i)
            {
                const int c = (int) i < synthFirstColumn ? 0 : ((int) i < synthFirstColumn + 5 ? 1 : 2);
                rhodesSliders[i].first->setBounds (row (cols[c], 26, synthLabels[(int) i]));
            }
        }

        void layoutPad (juce::Rectangle<int> area)
        {
            const char* names[] = { "Brightness", "Warmth (width)", "Movement", "Air (shimmer above)", "Swell in", "Fade out", "Space (room size)", "Volume" };
            auto row = [&] (juce::Rectangle<int>& col, int h, const juce::String& label)
            {
                labels.push_back ({ col.removeFromTop (16), label });
                auto r = col.removeFromTop (h);
                col.removeFromTop (8);
                return r;
            };
            auto left = area.removeFromLeft (area.getWidth() / 2 - 10);
            area.removeFromLeft (20);
            auto right = area;
            presetBox->setBounds (row (left, 28, "Preset").withWidth (300));
            for (size_t i = 0; i < rhodesSliders.size(); ++i)
            {
                auto& col = i < 4 ? left : right;
                rhodesSliders[i].first->setBounds (row (col, 26, names[i]));
            }
        }

        void layoutBass (juce::Rectangle<int> area)
        {
            const char* names[] = { "Tone", "Pickup (neck to bridge)", "Pluck (fingers to pick)", "Slap", "Mute (palm on the strings)", "Sub (deep low end)", "Amp drive", "Punch (compressor)", "Ring length", "Volume" };
            auto row = [&] (juce::Rectangle<int>& col, int h, const juce::String& label)
            {
                labels.push_back ({ col.removeFromTop (16), label });
                auto r = col.removeFromTop (h);
                col.removeFromTop (8);
                return r;
            };
            auto left = area.removeFromLeft (area.getWidth() / 2 - 10);
            area.removeFromLeft (20);
            auto right = area;
            presetBox->setBounds (row (left, 28, "Preset").withWidth (300));
            for (size_t i = 0; i < rhodesSliders.size(); ++i)
            {
                auto& col = i < 5 ? left : right;
                rhodesSliders[i].first->setBounds (row (col, 26, names[i]));
            }
        }

        void buildSampler()
        {
            auto slider = [this] (juce::CachedValue<float>& value, double lo, double hi, double step, const juce::String& suffix, const juce::String& tip)
            {
                auto* s = addControl (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                s->setRange (lo, hi, step);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
                s->setTextValueSuffix (suffix);
                s->setValue (value.get(), juce::dontSendNotification);
                s->setTooltip (tip);
                s->onDragStart = [this] { sampler->getUndoManager()->beginNewTransaction(); };
                s->onValueChange = [s, &value] { value = (float) s->getValue(); };
                return s;
            };
            volumeSlider  = slider (sampler->volumeDb, -24.0, 6.0, 0.1, " dB", "Instrument volume");
            toneSlider    = slider (sampler->tone, 0.0, 1.0, 0.01, "", "Tone: lower is darker and warmer, 1 is the natural sound");
            releaseSlider = slider (sampler->releaseScale, 0.25, 3.0, 0.01, "x", "How long notes ring after you let go (1x = natural)");
            toneSlider->setDoubleClickReturnValue (true, 1.0);
            releaseSlider->setDoubleClickReturnValue (true, 1.0);
            volumeSlider->setDoubleClickReturnValue (true, 0.0);

            auto* touch = addControl (new juce::ComboBox());
            touch->addItemList ({ "Light touch (easier to play loud)", "Normal touch", "Firm touch (more dynamic range)" }, 1);
            touch->setSelectedItemIndex (sampler->touch.get(), juce::dontSendNotification);
            touch->onChange = [this, touch] { sampler->touch = touch->getSelectedItemIndex(); };
            touchBox = touch;
        }

        void layoutSampler (juce::Rectangle<int> area)
        {
            area = area.removeFromLeft (520);
            auto row = [&] (int h, const juce::String& label)
            {
                labels.push_back ({ area.removeFromTop (16), label });
                auto r = area.removeFromTop (h);
                area.removeFromTop (10);
                return r;
            };
            volumeSlider->setBounds (row (26, "Volume"));
            toneSlider->setBounds (row (26, "Tone"));
            releaseSlider->setBounds (row (26, "Release"));
            touchBox->setBounds (row (28, "Touch (how your keyboard's velocity is felt)"));
        }

        //---------------------------------------------------------------------
        void buildMySounds()
        {
            auto* add = addControl (new juce::TextButton ("Add sounds..."));
            add->setTooltip ("Choose audio files from your computer. They are copied into the song.");
            add->onClick = [this] { chooseFiles(); };
            addButton = add;

            auto* tip = addControl (new juce::Label());
            tip->setText ("Tip: a choir \"hey!\", a horn stab or a cymbal swell is a Hit. One note of a flute or a voice \"ooh\" is Melodic.",
                          juce::dontSendNotification);
            tip->setColour (juce::Label::textColourId, StudioColours::textDim);
            tip->setFont (studioFont (12.0f));
            tipLabel = tip;

            auto* vp = addControl (new juce::Viewport());
            vp->setScrollBarsShown (true, false);
            vp->setViewedComponent (new juce::Component(), true);
            soundList = vp;
            rebuildSoundRows();
        }

        void rebuildSoundRows()
        {
            if (soundList == nullptr || sampler == nullptr || track == nullptr)
                return;
            auto* holder = soundList->getViewedComponent();
            soundRows.clear();
            const auto tree = MySounds::slotsTree (sampler->state);
            soundsHash = tree.toXmlString().hashCode64();
            for (auto v : tree)
            {
                auto* row = soundRows.add (new SoundRow (engine, *sampler, *track, v));
                row->onRemoved = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<PanelContent> (this)]
                                                                            { if (safe != nullptr) safe->rebuildSoundRows(); }); };
                holder->addAndMakeVisible (row);
            }
            layoutSoundRows();
            repaint();
        }

        void layoutSoundRows()
        {
            if (soundList == nullptr)
                return;
            const int w = soundList->getWidth() - soundList->getScrollBarThickness() - 2;
            const int h = 54;
            int y = 0;
            for (auto* r : soundRows)
            {
                r->setBounds (0, y, juce::jmax (100, w), h - 4);
                y += h;
            }
            soundList->getViewedComponent()->setSize (juce::jmax (100, w), juce::jmax (y, 10));
        }

        void layoutMySounds (juce::Rectangle<int> area)
        {
            auto top = area.removeFromTop (30);
            addButton->setBounds (top.removeFromLeft (130));
            top.removeFromLeft (12);
            tipLabel->setBounds (top);
            area.removeFromTop (10);
            soundList->setBounds (area);
            layoutSoundRows();
        }

        void chooseFiles()
        {
            auto* window = getTopLevelComponent();
            if (window != nullptr) window->setAlwaysOnTop (false);      // so the file window is not hidden behind
            chooser = std::make_unique<juce::FileChooser> ("Add your sounds", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           MySounds::wildcard());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [safe = juce::Component::SafePointer<PanelContent> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                if (auto* w = safe->getTopLevelComponent()) { w->setAlwaysOnTop (true); w->toFront (false); }
                juce::StringArray paths;
                for (auto& f : fc.getResults()) paths.add (f.getFullPathName());
                safe->addFiles (paths);
            });
        }

        void addFiles (const juce::StringArray& paths)
        {
            if (sampler == nullptr || track == nullptr)
                return;
            int added = 0, skipped = 0;
            sampler->getUndoManager()->beginNewTransaction ("Add sounds");
            for (auto& p : paths)
            {
                const juce::File f (p);
                if (! MySounds::isAudioFile (f)) { ++skipped; continue; }
                if (MySounds::lengthSeconds (f) > 60.0) { ++skipped; continue; }   // a whole song is not a sample
                const auto copy = engine.copyIntoSong (f, "Sounds");
                MySounds::add (sampler->state, copy, sampler->getUndoManager());
                ++added;
            }
            rebuildSoundRows();
            if (skipped > 0)
                Dialogs::message (nullptr, "My Sounds",
                    juce::String (skipped) + (skipped == 1 ? " file was" : " files were")
                    + " not added: only audio files up to one minute long can be sounds. For longer audio (a loop or a backing track), import it on an audio track.", juce::MessageBoxIconType::InfoIcon);
        }

        bool isInterestedInFileDrag (const juce::StringArray&) override  { return sampler != nullptr && sampler->isMySounds(); }
        void filesDropped (const juce::StringArray& files, int, int) override  { addFiles (files); }

        //---------------------------------------------------------------------
        template <typename C>
        C* addControl (C* c)
        {
            controls.add (c);
            addAndMakeVisible (c);
            return c;
        }

        void timerCallback() override
        {
            // Close if the track or its instrument has gone (deleted or undone)
            if (track == nullptr || plugin == nullptr || plugin->getOwnerTrack() != track)
            {
                stopTimer();
                juce::MessageManager::callAsync ([] { InstrumentPanel::closeAll(); });
                return;
            }
            if (track->getName() != shownName)       // renamed while the window is open
            {
                shownName = track->getName();
                repaint (titleArea);
            }
            if (StudioEngine::getInstrumentPlugin (*track) != plugin.get())
            {
                rebuild();
                return;
            }
            libraryButton.setVisible (sampler != nullptr && ! sampler->isMySounds() && sampler->getStatus() != SamplerPlugin::Status::ready);
            if (sampler != nullptr && sampler->isMySounds())
            {
                // Rebuild the list when sounds change from elsewhere (undo, redo)
                const auto h = MySounds::slotsTree (sampler->state).toXmlString().hashCode64();
                if (h != soundsHash && ! juce::Component::isMouseButtonDownAnywhere())
                    rebuildSoundRows();
            }
            repaint (statusArea);
            if (organ != nullptr)
                repaint (leslieLight.expanded (4, 4).withWidth (100));
        }

        StudioEngine& engine;
        te::AudioTrack* track;
        te::Plugin::Ptr plugin;
        OrganPlugin* organ = nullptr;
        RhodesPlugin* rhodes = nullptr;
        BassPlugin* bass = nullptr;
        PadPlugin* pad = nullptr;
        SynthPlugin* synth = nullptr;
        juce::StringArray synthLabels;
        int synthFirstColumn = 0;
        juce::ToggleButton* synthMono = nullptr;
        juce::ComboBox* synthOctave = nullptr;
        juce::String shownName;
        std::vector<std::pair<juce::Slider*, juce::CachedValue<float>*>> rhodesSliders;
        SamplerPlugin* sampler = nullptr;

        juce::ComboBox instrumentBox;
        juce::TextButton libraryButton { "Open Sound Library" };
        juce::OwnedArray<juce::Component> controls;
        juce::Array<Drawbar*> drawbarComps;
        juce::Array<juce::TextButton*> leslieButtons;
        juce::ComboBox* presetBox = nullptr; juce::ComboBox* vibratoBox = nullptr; juce::ComboBox* touchBox = nullptr;
        juce::ToggleButton* percOn = nullptr; juce::ToggleButton* percThird = nullptr;
        juce::ToggleButton* percSoft = nullptr; juce::ToggleButton* percFast = nullptr;
        juce::Slider* driveSlider = nullptr; juce::Slider* clickSlider = nullptr; juce::Slider* volumeSlider = nullptr;
        juce::Slider* toneSlider = nullptr; juce::Slider* releaseSlider = nullptr;

        juce::TextButton* addButton = nullptr;
        juce::Label* tipLabel = nullptr;
        juce::Viewport* soundList = nullptr;
        juce::OwnedArray<SoundRow> soundRows;
        juce::int64 soundsHash = 0;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::Rectangle<int> titleArea, statusArea, leslieLight;
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels;
    };

    //==========================================================================
    struct PanelWindow final : public juce::DocumentWindow
    {
        PanelWindow (StudioEngine& e, te::AudioTrack& t)
            : juce::DocumentWindow ("Instrument  -  " + t.getName(), StudioColours::background, juce::DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new PanelContent (e, t), true);
            setResizable (false, false);
            centreWithSize (getWidth(), getHeight());
            setAlwaysOnTop (true);
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::MessageManager::callAsync ([] { InstrumentPanel::closeAll(); });
        }
    };

    std::unique_ptr<PanelWindow>& currentWindow()
    {
        static std::unique_ptr<PanelWindow> w;
        return w;
    }
}

namespace InstrumentPanel
{
    void open (StudioEngine& engine, te::AudioTrack& track)
    {
        // A VST3 instrument has its own window
        if (auto* p = StudioEngine::getInstrumentPlugin (track); PluginHost::isPlugin (p))
        {
            PluginHost::showWindow (*p);
            return;
        }

        currentWindow() = std::make_unique<PanelWindow> (engine, track);
        currentWindow()->toFront (true);
    }

    void closeAll()
    {
        currentWindow() = nullptr;
    }
}
