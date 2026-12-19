#include "PsalmistWindow.h"
#include "Psalmist.h"
#include "StudioLookAndFeel.h"
#include "Dialogs.h"

namespace PsalmistWindow
{
    namespace
    {
        using namespace StudioColours;

        //======================================================================
        //  The import window: one row per song, ticked when it is new
        //======================================================================
        class ImportList final : public juce::Component
        {
        public:
            ImportList (std::shared_ptr<Psalmist::Package> p, SongLibrary& lib, std::function<void (const juce::String&)> select)
                : package (std::move (p)), library (lib), selectSong (std::move (select))
            {
                for (auto& s : package->songs)
                {
                    auto* t = toggles.add (new juce::ToggleButton (s.title));
                    t->setToggleState (s.studioId.isEmpty(), juce::dontSendNotification);
                    t->setColour (juce::ToggleButton::textColourId, text);
                    t->onClick = [this] { updateButton(); };
                    rows.addAndMakeVisible (t);
                }
                viewport.setViewedComponent (&rows, false);
                viewport.setScrollBarsShown (true, false);
                addAndMakeVisible (viewport);

                for (auto* b : { &allButton, &noneButton, &importButton, &cancelButton })
                    addAndMakeVisible (b);
                importButton.setColour (juce::TextButton::buttonColourId, gold);
                importButton.setColour (juce::TextButton::textColourOffId, header);
                allButton.onClick = [this] { for (auto* t : toggles) t->setToggleState (true, juce::dontSendNotification); updateButton(); };
                noneButton.onClick = [this] { for (auto* t : toggles) t->setToggleState (false, juce::dontSendNotification); updateButton(); };
                cancelButton.onClick = [this] { close(); };
                importButton.onClick = [this] { runImport(); };
                // 1.41: songs with a Key & Chords reading: where their chords come from
                bool withRecording = false;
                for (auto& s : package->songs)
                    if (! s.reading.isVoid())
                    {
                        hasReading = true;
                        withRecording = withRecording || s.readingAudio.isNotEmpty();
                    }
                for (auto* b : { &readingButton, &chartButton })
                {
                    b->setRadioGroupId (4101);
                    b->setColour (juce::ToggleButton::textColourId, text);
                    addChildComponent (b);
                    b->setVisible (hasReading);
                }
                (withRecording || ! hasReading ? readingButton : chartButton).setToggleState (true, juce::dontSendNotification);

                updateButton();
                setSize (600, juce::jmin (620, 200 + 52 * (int) package->songs.size() + (hasReading ? 64 : 0)));
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (background);
                auto r = getLocalBounds().reduced (20, 16);
                g.setColour (text);
                g.setFont (studioFont (17.0f, true));
                g.drawText ("Import from Psalmist", r.removeFromTop (26), juce::Justification::centredLeft);
                g.setColour (textDim);
                g.setFont (studioFont (12.5f));
                g.drawText (package->file.getFileName() + "  (" + package->kind + ", " + juce::String ((int) package->songs.size())
                                + (package->songs.size() == 1 ? " song)" : " songs)"),
                            r.removeFromTop (20), juce::Justification::centredLeft, true);
                g.drawFittedText ("Tick the songs to bring into the Song Library. Their chords and melody go onto the tracks the first time you open them in the Studio.",
                                  r.removeFromTop (36), juce::Justification::topLeft, 2);

                // Each song's details, under its tick box
                for (int i = 0; i < toggles.size(); ++i)
                {
                    auto& s = package->songs[(size_t) i];
                    auto line = viewport.getBounds().getIntersection (getLocalArea (&rows, toggles[i]->getBounds().translated (28, 26).withHeight (18)));
                    if (line.isEmpty()) continue;
                    g.setColour (s.studioId.isNotEmpty() ? gold : textDim);
                    g.setFont (studioFont (11.5f));
                    g.drawText (s.summary + (s.studioId.isNotEmpty() ? "   (already in the Studio: its words and details are updated)" : ""),
                                line, juce::Justification::centredLeft, true);
                }
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (20, 16);
                r.removeFromTop (26 + 20 + 40);
                auto buttons = r.removeFromBottom (34);
                if (hasReading)
                {
                    r.removeFromBottom (6);
                    chartButton.setBounds (r.removeFromBottom (26));
                    readingButton.setBounds (r.removeFromBottom (26));
                }
                cancelButton.setBounds (buttons.removeFromRight (90));
                buttons.removeFromRight (8);
                importButton.setBounds (buttons.removeFromRight (150));
                allButton.setBounds (buttons.removeFromLeft (90));
                buttons.removeFromLeft (6);
                noneButton.setBounds (buttons.removeFromLeft (90));
                r.removeFromBottom (10);
                viewport.setBounds (r);
                rows.setSize (r.getWidth() - viewport.getScrollBarThickness(), 52 * toggles.size());
                for (int i = 0; i < toggles.size(); ++i)
                    toggles[i]->setBounds (0, i * 52, rows.getWidth(), 26);
                viewport.onVisibleAreaChanged = [this] (const juce::Rectangle<int>&) { repaint(); };
            }

        private:
            struct Viewport final : public juce::Viewport
            {
                std::function<void (const juce::Rectangle<int>&)> onVisibleAreaChanged;
                void visibleAreaChanged (const juce::Rectangle<int>& r) override { if (onVisibleAreaChanged) onVisibleAreaChanged (r); }
            };

            void updateButton()
            {
                int n = 0;
                for (auto* t : toggles) if (t->getToggleState()) ++n;
                importButton.setButtonText (n == 0 ? juce::String ("Import") : "Import " + juce::String (n) + (n == 1 ? " song" : " songs"));
                importButton.setEnabled (n > 0);
            }

            void close()
            {
                if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
            }

            void runImport()
            {
                int added = 0, updated = 0, recordings = 0, unreadable = 0;
                juce::String first;
                for (int i = 0; i < toggles.size(); ++i)
                {
                    if (! toggles[i]->getToggleState()) continue;
                    const auto r = Psalmist::importSong (*package, package->songs[(size_t) i], library, hasReading && readingButton.getToggleState());
                    if (first.isEmpty()) first = r.studioId;
                    (r.updated ? updated : added)++;
                    recordings += r.recordingsImported;
                    unreadable += r.recordingsUnreadable;
                }
                library.reload();

                juce::StringArray lines;
                if (added > 0)   lines.add (juce::String (added) + (added == 1 ? " new song is" : " new songs are") + " in the Song Library.");
                if (updated > 0) lines.add (juce::String (updated) + (updated == 1 ? " song was" : " songs were") + " updated (words and details).");
                if (recordings > 0) lines.add (juce::String (recordings) + (recordings == 1 ? " recording" : " recordings") + " came across; the longest is the song's voice memo.");
                if (unreadable > 0)
                    lines.add (juce::String (unreadable) + (unreadable == 1 ? " recording is" : " recordings are")
                               + " in a phone format Windows cannot play (WebM or M4A). They are kept in the song's folder, under \"From Psalmist\".");
                if (hasReading && readingButton.getToggleState())
                    lines.add ("Open a song in the Studio: its recording goes on a track lined up with bar 1, with the chords of the reading "
                               "on the Chord Track, a marker at each part (a name Psalmist only guessed ends with \"?\") and its key changes.");
                else
                    lines.add ("Open a song in the Studio: its chords (and melody, if you wrote one) go onto the tracks.");

                auto select = selectSong;
                auto* owner = getTopLevelComponent();
                close();
                if (select && first.isNotEmpty()) select (first);
                Dialogs::message (owner, "Imported from Psalmist", lines.joinIntoString ("\n\n"), juce::MessageBoxIconType::NoIcon);
            }

            std::shared_ptr<Psalmist::Package> package;
            SongLibrary& library;
            std::function<void (const juce::String&)> selectSong;
            juce::OwnedArray<juce::ToggleButton> toggles;
            juce::Component rows;
            Viewport viewport;
            juce::TextButton allButton { "All" }, noneButton { "None" }, importButton { "Import" }, cancelButton { "Cancel" };
            juce::ToggleButton readingButton { "Chords from Psalmist's Key & Chords reading (timed to the recording)" },
                               chartButton { "From the chord chart" };
            bool hasReading = false;
        };

        std::unique_ptr<juce::FileChooser> chooser;     // kept alive while the window is open
    }

    void chooseFileAndImport (juce::Component& owner, SongLibrary& library, std::function<void (const juce::String&)> selectSong)
    {
        auto start = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
        if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Choose a Psalmist backup (.zip or .json) or a shared setlist", start, "*.zip;*.json");
        juce::Component::SafePointer<juce::Component> safe (&owner);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe, &library, selectSong] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (safe == nullptr || file == juce::File()) return;
            importFile (*safe, library, file, selectSong);
        });
    }

    void importFile (juce::Component& owner, SongLibrary& library, const juce::File& file, std::function<void (const juce::String&)> selectSong)
    {
        std::shared_ptr<Psalmist::Package> package (Psalmist::read (file, library).release());
        if (package->error.isNotEmpty())
        {
            Dialogs::message (&owner, "Import from Psalmist", package->error);
            return;
        }
        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = "Import from Psalmist";
        o.content.setOwned (new ImportList (package, library, selectSong));
        o.componentToCentreAround = owner.getTopLevelComponent();
        o.dialogBackgroundColour = StudioColours::background;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = false;
        o.resizable = false;
        o.launchAsync();
    }

    void sendToPsalmist (juce::Component& owner, SongLibrary& library, const juce::String& songId)
    {
        if (Psalmist::beforeExport) Psalmist::beforeExport();       // the open song's latest chords
        const auto* found = library.find (songId);
        if (found == nullptr) return;
        const Song song = *found;
        juce::Component::SafePointer<juce::Component> safe (&owner);

        auto finish = [safe, &library, song] (const juce::File& audio)
        {
            if (safe == nullptr) return;
            const auto r = Psalmist::exportSong (song, library, audio, Psalmist::defaultExportFolder());
            if (r.error.isNotEmpty())
            {
                Dialogs::message (safe.getComponent(), "Send to Psalmist", r.error);
                return;
            }
            const auto file = r.file;
            juce::String what = r.withAudio ? "The finished song and its MP3 are" : "The finished song is";
            juce::AlertWindow::showAsync (juce::MessageBoxOptions{}
                .withIconType (juce::MessageBoxIconType::NoIcon)
                .withTitle ("Ready for Psalmist")
                .withMessage (what + " in this file:\n" + file.getFileName()
                              + "\n\n\"Send over Wi-Fi\": it waits for Psalmist's Studio remote (in Psalmist: Studio remote, Songs, Receive)."
                              + "\nOr send the file to the phone (WhatsApp, Google Drive, a cable) and restore it in Psalmist: the song is added or updated by itself."
                              + "\n\nFor a backing track or choir parts too, use Export in the Studio, \"Send to Psalmist...\".")
                .withButton ("Send over Wi-Fi", 2)
                .withButton ("Show the file", 1)
                .withButton ("Close", 0)
                .withAssociatedComponent (safe->getTopLevelComponent()),
                [file, title = song.title] (int result)
                {
                    if (result == 1) file.revealToUser();
                    if (result == 2)
                    {
                        Psalmist::addToOutbox (file, title);
                        Dialogs::message (nullptr, "Waiting for Psalmist",
                                          "\"" + title + "\" is waiting for Psalmist on the Wi-Fi.\n\nIn Psalmist: Studio remote, Songs, Receive. "
                                          "(The Studio's phone remote must be on: Remote, at the top.)", juce::MessageBoxIconType::NoIcon);
                    }
                });
        };

        juce::AlertWindow::showAsync (juce::MessageBoxOptions{}
            .withIconType (juce::MessageBoxIconType::NoIcon)
            .withTitle ("Send \"" + song.title + "\" to Psalmist")
            .withMessage ("The song goes to Psalmist as finished in the Studio: the words, the final key, tempo and chords, and the release details. "
                          "You can also include the finished song (an MP3 from Export), so you can play it on your phone.")
            .withButton ("Include an MP3...", 1)
            .withButton ("Words and details only", 2)
            .withButton ("Cancel", 0)
            .withAssociatedComponent (owner.getTopLevelComponent()),
            [safe, finish, song] (int choice)
            {
                if (choice == 2) finish ({});
                if (choice != 1 || safe == nullptr) return;
                const auto exports = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                         .getChildFile ("Gospel Production Studio").getChildFile ("Exports");
                chooser = std::make_unique<juce::FileChooser> ("Choose the finished song (MP3 or WAV)", exports, "*.mp3;*.wav");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [finish] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) finish (fc.getResult()); });
            });
    }

    void showMenu (juce::Component& button, SongLibrary& library, const juce::String& selectedSongId,
                   std::function<void()> saveEditsFirst, std::function<void (const juce::String&)> selectSong)
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Psalmist (your phone app)");
        m.addItem (1, "Import songs from Psalmist...");
        const auto* song = library.find (selectedSongId);
        m.addItem (2, song != nullptr ? "Send \"" + song->title + "\" to Psalmist..." : juce::String ("Send the chosen song to Psalmist..."), song != nullptr);
        m.addSeparator();
        m.addItem (3, "How does this work?");
        juce::Component::SafePointer<juce::Component> safe (&button);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&button),
                         [safe, &library, selectedSongId, saveEditsFirst, selectSong] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) chooseFileAndImport (*safe, library, selectSong);
            if (r == 2) { if (saveEditsFirst) saveEditsFirst(); sendToPsalmist (*safe, library, selectedSongId); }
            if (r == 3)
                Dialogs::message (safe.getComponent(), "Psalmist and the Studio",
                    "From your phone to the Studio:\n"
                    "In Psalmist, Backup & Restore: \"Save full backup\" (with recordings) or \"Share a small backup\". Send the file to the laptop "
                    "(WhatsApp, Google Drive or a cable), then here: Psalmist, \"Import songs from Psalmist\". A shared setlist file works too.\n\n"
                    "From the Studio to your phone:\n"
                    "Psalmist, \"Send ... to Psalmist\" makes a small file. Send it to the phone; in Psalmist restore it and choose \"Add what's missing\".",
                    juce::MessageBoxIconType::NoIcon);
        });
    }
}
