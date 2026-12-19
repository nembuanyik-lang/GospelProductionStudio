#include "Dialogs.h"
#include "ExportPage.h"
#include "MidiFiles.h"
#include "CrashReport.h"
#include "ReleasePage.h"
#include "Mp3Encoder.h"
#include "MasterPlugin.h"
#include "StudioEngine.h"
#include "StudioLookAndFeel.h"
#include "Psalmist.h"

using namespace StudioColours;

namespace
{
    void styleLabel (juce::Label& l, const juce::String& text, bool heading = true)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (studioFont (heading ? 13.5f : 12.5f, heading));
        l.setColour (juce::Label::textColourId, heading ? StudioColours::text : StudioColours::textDim);
    }
}

ExportPage::ExportPage (te::Edit& e, const juce::String& title) : edit (e), songTitle (title)
{
    styleLabel (whatLabel, "What to export");
    styleLabel (formatLabel, "Format");
    styleLabel (rateLabel, "Sample rate");
    styleLabel (titleLabel, "Title");
    styleLabel (artistLabel, "Artist");
    styleLabel (folderLabel, "Save in");
    styleLabel (folderPath, {}, false);
    styleLabel (note, {}, false);
    styleLabel (status, {}, false);
    note.setJustificationType (juce::Justification::topLeft);
    status.setColour (juce::Label::textColourId, gold);
    for (auto* l : { &whatLabel, &formatLabel, &rateLabel, &titleLabel, &artistLabel, &folderLabel, &folderPath, &note, &status })
        addAndMakeVisible (l);

    for (auto* b : { &mixButton, &stemsButton, &loopButton })
    {
        b->setRadioGroupId (1401);
        b->onClick = [this] { updateEnabled(); };
        addAndMakeVisible (b);
    }
    const auto what = StudioEngine::getSetting ("exportWhat", 0);
    (what == 1 ? stemsButton : what == 2 ? loopButton : mixButton).setToggleState (true, juce::dontSendNotification);

    for (int f = 0; f < 4; ++f)
    {
        formatBox.addItem (Exporter::formatName ((Exporter::Format) f), f + 1);
        if (Exporter::isMp3 ((Exporter::Format) f) && ! Mp3Encoder::isAvailable())
            formatBox.setItemEnabled (f + 1, false);
    }
    auto format = StudioEngine::getSetting ("exportFormat", Mp3Encoder::isAvailable() ? 0 : 2);
    if (! Mp3Encoder::isAvailable() && format < 2) format = 2;
    formatBox.setSelectedId (format + 1, juce::dontSendNotification);
    formatBox.onChange = [this] { updateEnabled(); };
    addAndMakeVisible (formatBox);

    rateBox.addItem ("44.1 kHz (music, streaming, CD)", 1);
    rateBox.addItem ("48 kHz (video)", 2);
    rateBox.setSelectedId (StudioEngine::getSetting ("exportRate", 1), juce::dontSendNotification);
    addAndMakeVisible (rateBox);

    loudButton.setToggleState (StudioEngine::getSetting ("exportLoud", 1) != 0, juce::dontSendNotification);
    fxButton.setToggleState (StudioEngine::getSetting ("exportStemFx", 1) != 0, juce::dontSendNotification);
    addAndMakeVisible (loudButton);
    addAndMakeVisible (fxButton);

    for (auto* ed : { &titleEditor, &artistEditor })
    {
        ed->setFont (studioFont (14.0f));
        ed->setColour (juce::TextEditor::backgroundColourId, card);
        ed->setColour (juce::TextEditor::outlineColourId, cardBorder);
        ed->setColour (juce::TextEditor::textColourId, StudioColours::text);
        addAndMakeVisible (ed);
    }
    titleEditor.setText (songTitle, false);
    artistEditor.setText (StudioEngine::getTextSetting ("exportArtist", {}), false);
    artistEditor.setTextToShowWhenEmpty ("Your name or your choir's", textDim);

    folderButton.onClick = [this] { chooseFolder(); };
    openButton.onClick = [this]
    {
        auto f = folder();
        f.createDirectory();
        f.revealToUser();
    };
    exportButton.onClick = [this] { startExport(); };
    stopButton.onClick = [this] { if (job != nullptr) job->cancel(); };
    exportButton.setColour (juce::TextButton::buttonColourId, gold);
    exportButton.setColour (juce::TextButton::textColourOffId, header);
    releaseButton.setTooltip ("Everything DistroKid, TuneCore, Boomplay, Audiomack... ask for: details, cover, lyrics, master, checked");
    releaseButton.onClick = [] { if (ReleasePage::onOpenRequest) juce::MessageManager::callAsync ([] { if (ReleasePage::onOpenRequest) ReleasePage::onOpenRequest(); }); };
    midiButton.setTooltip ("The notes of every instrument track, the band and the chords as a standard MIDI file (.mid), "
                           "for another studio, a musician or a notation program. Tempo changes, time signatures, key and sections come too.");
    midiButton.onClick = [this] { exportMidi(); };
    psalmistButton.setTooltip ("The finished song for your Psalmist app: final key, tempo and chords, the release details, "
                               "the MP3 and tracks to rehearse with (backing track, choir parts...)");
    psalmistButton.onClick = [this] { sendToPsalmist(); };
    for (auto* b : { &folderButton, &openButton, &exportButton, &stopButton, &releaseButton, &midiButton, &psalmistButton })
    {
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    progressBar.setColour (juce::ProgressBar::foregroundColourId, gold);
    progressBar.setColour (juce::ProgressBar::backgroundColourId, card);
    addChildComponent (progressBar);

    const auto saved = StudioEngine::getTextSetting ("exportFolderRoot", {});
    if (saved.isNotEmpty())
        customFolder = juce::File (saved).getChildFile (juce::File::createLegalFileName (songTitle));

    updateEnabled();
}

ExportPage::~ExportPage()
{
    job.reset();
}

juce::File ExportPage::folder() const
{
    return customFolder != juce::File() ? customFolder : Exporter::defaultFolder (songTitle);
}

void ExportPage::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose where to save the exports", folder().getParentDirectory());
    juce::Component::SafePointer<ExportPage> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || ! fc.getResult().isDirectory())
            return;
        StudioEngine::setTextSetting ("exportFolderRoot", fc.getResult().getFullPathName());
        safe->customFolder = fc.getResult().getChildFile (juce::File::createLegalFileName (safe->songTitle));
        safe->updateEnabled();
    });
}

void ExportPage::updateEnabled()
{
    const auto busy = job != nullptr && job->isRunning();
    const auto stems = stemsButton.getToggleState();
    const auto mix = mixButton.getToggleState();

    const auto mastered = MasterPlugin::isActive (edit);
    loudButton.setEnabled (! busy && ! stems && ! mastered);
    loudButton.setButtonText (mastered ? "Loudness is set by Mastering (it is on for this song)"
                                       : "Ready to share: even loudness like streaming services (-14 LUFS), peaks under -1 dB");
    fxButton.setEnabled (! busy && stems);
    for (juce::Component* c : { (juce::Component*) &mixButton, (juce::Component*) &stemsButton, (juce::Component*) &loopButton,
                                (juce::Component*) &formatBox, (juce::Component*) &rateBox, (juce::Component*) &titleEditor,
                                (juce::Component*) &artistEditor, (juce::Component*) &folderButton, (juce::Component*) &exportButton })
        c->setEnabled (! busy);
    psalmistButton.setEnabled (! busy && psalmistLibrary != nullptr);
    stopButton.setVisible (busy);
    progressBar.setVisible (busy);

    folderPath.setText (folder().getFullPathName(), juce::dontSendNotification);

    juce::String n;
    const auto format = (Exporter::Format) (formatBox.getSelectedId() - 1);
    if (stems)
    {
        const auto count = Exporter::stemTracks (edit).size();
        n << count << (count == 1 ? " track" : " tracks") << " will be exported, each starting at the same moment so they line up. "
          << "Muted and empty tracks are left out. ";
        if (Exporter::isMp3 (format))
            n << "For another studio, WAV 24-bit is better than MP3.";
    }
    else if (mix)
    {
        const auto len = Exporter::songRange (edit).getLength().inSeconds();
        n << "From the start of the song to the end of the last clip (" << (int) len / 60 << ":"
          << juce::String ((int) len % 60).paddedLeft ('0', 2) << "), plus the reverb's tail. Master effects are included.";
        if (! mastered)
            n << " Tip: Mastering (in the Mixer, on the Master) gives the song a final polish before you export.";
    }
    else
    {
        n << "Only the part between the loop markers. Good for sending one verse or chorus.";
    }
    if (! Mp3Encoder::isAvailable())
        n << "\nMP3 is not in this build yet, so WAV is used.";
    note.setText (n, juce::dontSendNotification);
}

Exporter::Options ExportPage::gatherOptions() const
{
    Exporter::Options o;
    o.what = stemsButton.getToggleState() ? Exporter::What::stems
           : loopButton.getToggleState()  ? Exporter::What::loop : Exporter::What::mix;
    o.format = (Exporter::Format) (formatBox.getSelectedId() - 1);
    o.sampleRate = rateBox.getSelectedId() == 2 ? 48000.0 : 44100.0;
    o.loudForSharing = loudButton.getToggleState();
    o.stemsWithSharedFx = fxButton.getToggleState();
    o.title = titleEditor.getText().trim();
    o.artist = artistEditor.getText().trim();
    o.folder = folder();
    return o;
}

void ExportPage::startExport()
{
    const auto o = gatherOptions();
    CrashReport::note ("export started: " + Exporter::formatName (o.format) + (o.what == Exporter::What::stems ? ", stems" : ""));
    StudioEngine::setSetting ("exportWhat", (int) o.what);
    StudioEngine::setSetting ("exportFormat", (int) o.format);
    StudioEngine::setSetting ("exportRate", rateBox.getSelectedId());
    StudioEngine::setSetting ("exportLoud", o.loudForSharing ? 1 : 0);
    StudioEngine::setSetting ("exportStemFx", o.stemsWithSharedFx ? 1 : 0);
    StudioEngine::setTextSetting ("exportArtist", o.artist);

    juce::Component::SafePointer<ExportPage> safe (this);
    Exporter::Job::Callbacks cb;
    cb.progress = [safe] (const juce::String& text, float p)
    {
        if (safe == nullptr) return;
        safe->progress = p;
        safe->status.setText (text + "...", juce::dontSendNotification);
    };
    cb.finished = [safe] (juce::Result r, const juce::Array<juce::File>& files, const juce::StringArray& warnings)
    {
        if (safe == nullptr) return;
        safe->progress = 1.0;
        if (r.wasOk())
        {
            juce::String text = "Done! ";
            if (files.size() == 1) text << files[0].getFileName() << "  (" << juce::File::descriptionOfSizeInBytes (files[0].getSize()) << ")";
            else                   text << files.size() << " files saved.";
            safe->status.setText (text + "  Press \"Open folder\" to see it.", juce::dontSendNotification);
            safe->status.setColour (juce::Label::textColourId, good);
            if (! warnings.isEmpty())
            {
                safe->status.setColour (juce::Label::textColourId, warn);
                Dialogs::message (nullptr, "Exported, but check the levels",
                                                        warnings.joinIntoString ("\n\n"), juce::MessageBoxIconType::WarningIcon);
            }
        }
        else
        {
            safe->status.setText (r.getErrorMessage(), juce::dontSendNotification);
            safe->status.setColour (juce::Label::textColourId, warn);
        }
        // The job is finished; release it after this callback returns
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->job.reset(); safe->updateEnabled(); } });
    };

    job = std::make_unique<Exporter::Job> (edit, o, cb);
    status.setColour (juce::Label::textColourId, gold);
    status.setText ("Starting...", juce::dontSendNotification);
    progress = 0.0;
    job->start();
    updateEnabled();
}

void ExportPage::paint (juce::Graphics& g)
{
    g.setColour (card);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
}

void ExportPage::resized()
{
    auto r = getLocalBounds().reduced (20, 14);
    const auto compact = getHeight() < 470;
    const auto rowH = compact ? 24 : 28;

    auto twoCols = [&] (juce::Label& label, juce::Component& comp, int h)
    {
        auto row = r.removeFromTop (h);
        label.setBounds (row.removeFromLeft (110));
        comp.setBounds (row.removeFromLeft (juce::jmin (row.getWidth(), 520)));
        r.removeFromTop (compact ? 4 : 8);
    };

    whatLabel.setBounds (r.removeFromTop (20));
    for (auto* b : { &mixButton, &stemsButton, &loopButton })
        b->setBounds (r.removeFromTop (rowH).withTrimmedLeft (10));
    r.removeFromTop (compact ? 4 : 10);

    twoCols (formatLabel, formatBox, rowH);
    twoCols (rateLabel, rateBox, rowH);
    loudButton.setBounds (r.removeFromTop (rowH).withTrimmedLeft (10));
    fxButton.setBounds (r.removeFromTop (rowH).withTrimmedLeft (10));
    r.removeFromTop (compact ? 4 : 8);

    {
        auto row = r.removeFromTop (rowH);
        titleLabel.setBounds (row.removeFromLeft (110));
        titleEditor.setBounds (row.removeFromLeft (juce::jmin (260, row.getWidth() / 2 - 10)));
        row.removeFromLeft (20);
        artistLabel.setBounds (row.removeFromLeft (60));
        artistEditor.setBounds (row.removeFromLeft (juce::jmin (220, row.getWidth())));
        r.removeFromTop (compact ? 4 : 8);
    }
    {
        auto row = r.removeFromTop (rowH);
        folderLabel.setBounds (row.removeFromLeft (110));
        openButton.setBounds (row.removeFromRight (110));
        row.removeFromRight (8);
        folderButton.setBounds (row.removeFromRight (130));
        row.removeFromRight (8);
        folderPath.setBounds (row);
    }
    r.removeFromTop (compact ? 4 : 8);

    auto bottom = r.removeFromBottom (compact ? 34 : 40);
    auto statusRow = r.removeFromBottom (22);              // the result gets a line of its own (1.41: more buttons below)
    exportButton.setBounds (bottom.removeFromLeft (140));
    bottom.removeFromLeft (10);
    stopButton.setBounds (bottom.removeFromLeft (80));
    releaseButton.setBounds (bottom.removeFromRight (juce::jmin (270, juce::jmax (0, bottom.getWidth() - 10))));
    bottom.removeFromRight (8);
    midiButton.setBounds (bottom.removeFromRight (juce::jmin (110, juce::jmax (0, bottom.getWidth() - 10))));
    bottom.removeFromRight (8);
    psalmistButton.setBounds (bottom.removeFromRight (juce::jmin (150, juce::jmax (0, bottom.getWidth() - 10))));
    bottom.removeFromLeft (10);
    progressBar.setBounds (bottom.removeFromLeft (juce::jmax (0, bottom.getWidth())).reduced (0, 6));
    status.setBounds (statusRow);

    note.setBounds (r);
}

//==============================================================================
//  MIDI file (1.27): the notes, for another studio, a musician or a notation program
void ExportPage::exportMidi()
{
    Theory::Key key;
    if (auto* pitch = edit.pitchSequence.getNumPitches() > 0 ? edit.pitchSequence.getPitch (0) : nullptr)
    {
        key.tonic = pitch->getPitch() % 12;
        key.minor = pitch->getScale() == te::Scale::minor;
        key.flats = ! (key.tonic == 7 || key.tonic == 2 || key.tonic == 9 || key.tonic == 4 || key.tonic == 11 || key.tonic == 6) || key.minor;
    }
    auto dir = folder();
    dir.createDirectory();
    auto file = dir.getChildFile (juce::File::createLegalFileName (songTitle.isNotEmpty() ? songTitle : juce::String ("Song")) + ".mid");

    juce::PopupMenu m;
    m.addSectionHeader ("Save the song's notes as " + file.getFileName());
    m.addItem (1, "Every instrument track, with the chords as a track");
    m.addItem (2, "Every instrument track, without the chords");
    m.addItem (3, "Every instrument track, muted ones too, with the chords");
    juce::Component::SafePointer<ExportPage> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (midiButton), [safe, file, key] (int r)
    {
        if (safe == nullptr || r == 0) return;
        MidiFiles::ExportOptions o;
        o.chordTrack = r != 2;
        o.leaveOutMuted = r != 3;
        o.title = safe->songTitle;
        juce::String report;
        const auto n = MidiFiles::exportSong (safe->edit, file, o, key, &report);
        safe->status.setText (n > 0 ? "MIDI file saved: " + file.getFileName() + " (" + report + ")"
                                    : (report.isNotEmpty() ? report : juce::String ("No instrument tracks with notes to save.")), juce::dontSendNotification);
        if (n > 0) file.revealToUser();
    });
}

//==============================================================================
//  Send to Psalmist (1.41): the finished song, complete, with tracks to rehearse with
namespace
{
    class PsalmistChoice final : public juce::Component
    {
    public:
        PsalmistChoice (const std::vector<Psalmist::Rehearsal>& choices, std::function<void (std::vector<int>, bool)> done)
            : onDone (std::move (done))
        {
            master.setButtonText (Mp3Encoder::isAvailable() ? "The finished song (MP3)" : "The finished song (WAV)");
            master.setToggleState (true, juce::dontSendNotification);
            master.setEnabled (false);
            addAndMakeVisible (master);
            const auto saved = juce::StringArray::fromTokens (StudioEngine::getTextSetting ("psalmistTracks", "backing"), ",", "");
            for (auto& c : choices)
            {
                auto* t = toggles.add (new juce::ToggleButton (c.label));
                t->setToggleState (saved.contains (c.kind + (c.part.isNotEmpty() ? ":" + c.part : juce::String())), juce::dontSendNotification);
                addAndMakeVisible (t);
                keys.add (c.kind + (c.part.isNotEmpty() ? ":" + c.part : juce::String()));
            }
            for (auto* b : { &makeButton, &cancelButton }) addAndMakeVisible (b);
            // 1.42: straight to the phone, for Psalmist's Studio remote (Songs, Receive)
            wifi.setToggleState (StudioEngine::getSetting ("psalmistWifi", 1) != 0, juce::dontSendNotification);
            addAndMakeVisible (wifi);
            makeButton.setColour (juce::TextButton::buttonColourId, gold);
            makeButton.setColour (juce::TextButton::textColourOffId, header);
            makeButton.onClick = [this]
            {
                std::vector<int> chosen;
                juce::StringArray remember;
                for (int i = 0; i < toggles.size(); ++i)
                    if (toggles[i]->getToggleState()) { chosen.push_back (i); remember.add (keys[i]); }
                StudioEngine::setTextSetting ("psalmistTracks", remember.joinIntoString (","));
                StudioEngine::setSetting ("psalmistWifi", wifi.getToggleState() ? 1 : 0);
                auto cb = onDone;
                const bool overWifi = wifi.getToggleState();
                close();
                if (cb) cb (chosen, overWifi);
            };
            cancelButton.onClick = [this] { close(); };
            setSize (520, 236 + 30 * (toggles.size() + 1) + (choices.empty() ? 40 : 0));
            noVoices = choices.empty();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (background);
            auto r = getLocalBounds().reduced (20, 16);
            g.setColour (StudioColours::text);
            g.setFont (studioFont (16.0f, true));
            g.drawText ("Send to Psalmist", r.removeFromTop (24), juce::Justification::centredLeft);
            g.setColour (textDim);
            g.setFont (studioFont (12.5f));
            g.drawFittedText ("The song goes as finished here: its key, tempo and chords, the words and the release details. "
                              "Choose the tracks to rehearse with; each becomes a file your phone plays in Stage mode.",
                              r.removeFromTop (48), juce::Justification::topLeft, 3);
            if (noVoices)
                g.drawFittedText ("Backing track, choir parts and guide vocal need a recorded voice (a track called Lead Vocal, or harmonies).",
                                  r.withTrimmedTop (30 * (toggles.size() + 1) + 8).removeFromTop (36), juce::Justification::topLeft, 2);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (20, 16);
            r.removeFromTop (24 + 52);
            master.setBounds (r.removeFromTop (30));
            for (auto* t : toggles) t->setBounds (r.removeFromTop (30));
            auto buttons = getLocalBounds().reduced (20, 16).removeFromBottom (34);
            wifi.setBounds (getLocalBounds().reduced (20, 16).withTrimmedBottom (44).removeFromBottom (28));
            cancelButton.setBounds (buttons.removeFromRight (90));
            buttons.removeFromRight (8);
            makeButton.setBounds (buttons.removeFromRight (190));
        }

    private:
        void close() { if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0); }

        std::function<void (std::vector<int>, bool)> onDone;
        juce::ToggleButton wifi { "Send to Psalmist over Wi-Fi too (in Psalmist: Studio remote, Songs, Receive)" };
        juce::ToggleButton master { "The finished song (MP3)" };
        juce::OwnedArray<juce::ToggleButton> toggles;
        juce::StringArray keys;
        juce::TextButton makeButton { "Make the file for Psalmist" }, cancelButton { "Cancel" };
        bool noVoices = false;
    };
}

void ExportPage::sendToPsalmist()
{
    if (psalmistLibrary == nullptr || (job != nullptr && job->isRunning())) return;
    juce::Component::SafePointer<ExportPage> safe (this);
    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = "Send to Psalmist";
    o.content.setOwned (new PsalmistChoice (Psalmist::rehearsalChoices (edit), [safe] (std::vector<int> chosen, bool overWifi)
    {
        if (safe != nullptr)
            juce::MessageManager::callAsync ([safe, chosen, overWifi] { if (safe != nullptr) safe->runPsalmistExport (chosen, overWifi); });
    }));
    o.componentToCentreAround = getTopLevelComponent();
    o.dialogBackgroundColour = background;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = false;
    o.resizable = false;
    o.launchAsync();
}

void ExportPage::runPsalmistExport (std::vector<int> chosen, bool overWifi)
{
    const auto choices = Psalmist::rehearsalChoices (edit);
    auto o = gatherOptions();
    o.what = Exporter::What::custom;
    o.format = Mp3Encoder::isAvailable() ? Exporter::Format::mp3Small : Exporter::Format::wav16;   // small: for the phone
    o.sampleRate = 44100.0;
    o.folder = folder().getChildFile ("For Psalmist");
    const auto title = o.title.isEmpty() ? songTitle : o.title;

    std::vector<std::pair<juce::String, juce::String>> kinds;       // kind, part, in the order of the steps
    o.custom.push_back ({ "the finished song", title, {}, true, false });
    kinds.push_back ({ "master", {} });
    for (auto i : chosen)
    {
        if (! juce::isPositiveAndBelow (i, (int) choices.size())) continue;
        auto& c = choices[(size_t) i];
        o.custom.push_back ({ c.label.upToFirstOccurrenceOf (" (", false, false).toLowerCase(),
                              title + " - " + c.label.upToFirstOccurrenceOf (" (", false, false), c.tracks, c.isMix, ! c.isMix });
        kinds.push_back ({ c.kind, c.part });
    }

    juce::Component::SafePointer<ExportPage> safe (this);
    Exporter::Job::Callbacks cb;
    cb.progress = [safe] (const juce::String& text, float p)
    {
        if (safe == nullptr) return;
        safe->progress = p;
        safe->status.setText (text + "...", juce::dontSendNotification);
    };
    cb.finished = [safe, kinds, overWifi] (juce::Result r, const juce::Array<juce::File>& files, const juce::StringArray&)
    {
        if (safe == nullptr) return;
        safe->progress = 1.0;
        juce::String message;
        juce::File made;
        if (r.wasOk() && safe->psalmistLibrary != nullptr)
        {
            if (const auto* song = safe->psalmistLibrary->find (safe->psalmistSongId))
            {
                std::vector<Psalmist::Track> tracks;
                for (int i = 0; i < files.size() && i < (int) kinds.size(); ++i)
                    tracks.push_back ({ files[i], kinds[(size_t) i].first, kinds[(size_t) i].second });
                const auto fin = Psalmist::collectFinished (safe->edit, *song);
                const auto res = Psalmist::exportSong (*song, *safe->psalmistLibrary, tracks, Psalmist::defaultExportFolder(), &fin);
                if (res.error.isNotEmpty()) message = res.error;
                else
                {
                    made = res.file;
                    if (overWifi) Psalmist::addToOutbox (res.file, song->title);
                    safe->status.setText ("Ready for Psalmist: " + res.file.getFileName(), juce::dontSendNotification);
                    safe->status.setColour (juce::Label::textColourId, good);
                }
            }
        }
        else
            message = r.getErrorMessage();

        if (message.isNotEmpty())
        {
            safe->status.setText (message, juce::dontSendNotification);
            safe->status.setColour (juce::Label::textColourId, warn);
        }
        else if (made.existsAsFile())
        {
            juce::AlertWindow::showAsync (juce::MessageBoxOptions{}
                .withIconType (juce::MessageBoxIconType::NoIcon)
                .withTitle ("Ready for Psalmist")
                .withMessage ("The finished song and " + juce::String (files.size()) + (files.size() == 1 ? " track are" : " tracks are") + " in:\n" + made.getFileName()
                              + (overWifi ? juce::String ("\n\nIt is waiting for Psalmist over the Wi-Fi: in Psalmist, Studio remote, Songs, Receive.")
                                          : juce::String ("\n\nSend the file to the phone (WhatsApp, Google Drive or a cable) and restore it in Psalmist."))
                              + "\n\nPsalmist takes this version of the song and keeps the earlier one in the song's history.")
                .withButton ("Show the file", 1)
                .withButton ("Close", 0)
                .withAssociatedComponent (safe->getTopLevelComponent()),
                [made] (int result) { if (result == 1) made.revealToUser(); });
        }
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->job.reset(); safe->updateEnabled(); } });
    };

    job = std::make_unique<Exporter::Job> (edit, o, cb);
    status.setColour (juce::Label::textColourId, gold);
    status.setText ("Starting...", juce::dontSendNotification);
    progress = 0.0;
    job->start();
    updateEnabled();
}
