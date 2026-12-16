#include "Backup.h"
#include "SongLibrary.h"
#include "Dialogs.h"
#include "StudioLookAndFeel.h"

namespace Backup
{
namespace
{
    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName     = "GospelProductionStudio-Backup";
        o.filenameSuffix      = ".settings";
        o.folderName          = "GospelProductionStudio";
        o.osxLibrarySubFolder = "Application Support";
        return std::make_unique<juce::PropertiesFile> (o);
    }

    juce::String songTitle (const juce::File& songFolder)
    {
        const auto parsed = juce::JSON::parse (songFolder.getChildFile ("song.json").loadFileAsString());
        auto title = parsed.isObject() ? parsed.getProperty ("title", {}).toString() : juce::String();
        title = juce::File::createLegalFileName (title.trim());
        return title.isNotEmpty() ? title : juce::String ("Song");
    }

    // Saves that come close together make one backup, a little after the last
    struct Scheduler final : private juce::Timer
    {
        static Scheduler& get() { static Scheduler s; return s; }
        void add (const juce::File& f)
        {
            pending[f.getFullPathName()] = juce::Time::getMillisecondCounter();
            if (! isTimerRunning()) startTimer (5000);
        }
        void timerCallback() override
        {
            const auto now = juce::Time::getMillisecondCounter();
            std::vector<juce::File> due;
            for (auto it = pending.begin(); it != pending.end();)
                if (now - it->second > 20000u) { due.push_back (juce::File (it->first)); it = pending.erase (it); }
                else ++it;
            if (pending.empty()) stopTimer();
            const auto dest = getFolder();
            if (due.empty() || dest == juce::File()) return;
            pool.addJob ([due, dest]
            {
                bool any = false;
                for (auto& f : due) any = backupSong (f, dest) >= 0 || any;
                if (any)
                    juce::MessageManager::callAsync ([] { auto s = openSettings(); s->setValue ("last", juce::Time::getCurrentTime().toMilliseconds()); s->saveIfNeeded(); });
            });
        }
        std::map<juce::String, juce::uint32> pending;
        juce::ThreadPool pool { 1 };
    };
}

juce::File getFolder()
{
    const auto path = openSettings()->getValue ("folder");
    return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
}

void setFolder (const juce::File& f)
{
    auto s = openSettings();
    s->setValue ("folder", f.getFullPathName());
    s->saveIfNeeded();
}

bool isAutomatic()          { return openSettings()->getBoolValue ("automatic", true); }

void setAutomatic (bool on)
{
    auto s = openSettings();
    s->setValue ("automatic", on);
    s->saveIfNeeded();
}

juce::Time lastBackupTime()
{
    const auto ms = openSettings()->getValue ("last").getLargeIntValue();
    return ms > 0 ? juce::Time (ms) : juce::Time();
}

juce::File destinationFor (const juce::File& backupFolder, const juce::File& songFolder)
{
    // "Here I Am to Worship (a1b2c3d4)": readable, and two songs with the same title never mix
    return backupFolder.getChildFile ("Gospel Production Studio backup")
                       .getChildFile (songTitle (songFolder) + " (" + songFolder.getFileName().substring (0, 8) + ")");
}

int backupSong (const juce::File& songFolder, const juce::File& backupFolder)
{
    if (! backupFolder.isDirectory())
        return -1;
    if (! songFolder.isDirectory())
        return 0;
    const auto dest = destinationFor (backupFolder, songFolder);
    int copied = 0;
    for (const auto& entry : juce::RangedDirectoryIterator (songFolder, true, "*", juce::File::findFiles))
    {
        const auto src = entry.getFile();
        if (src.hasFileExtension (".part") || src.getFileName().startsWithChar ('.'))
            continue;
        const auto target = dest.getChildFile (src.getRelativePathFrom (songFolder));
        if (target.existsAsFile() && target.getSize() == src.getSize()
             && target.getLastModificationTime() >= src.getLastModificationTime())
            continue;
        target.getParentDirectory().createDirectory();
        const auto tmp = target.withFileExtension (target.getFileExtension() + ".part");
        if (src.copyFileTo (tmp) && tmp.moveFileTo (target))
        {
            target.setLastModificationTime (src.getLastModificationTime());
            ++copied;
        }
        else
            tmp.deleteFile();
    }
    return copied;
}

void backupAll (const juce::File& songsRoot, std::function<void (const juce::String&)> done)
{
    const auto dest = getFolder();
    juce::Thread::launch ([songsRoot, dest, done]
    {
        juce::String report;
        if (dest == juce::File())
            report = "Choose a backup folder first.";
        else if (! dest.isDirectory())
            report = "The backup folder is not there: " + dest.getFullPathName() + "\nIs the USB drive plugged in?";
        else
        {
            int songs = 0, files = 0;
            for (const auto& entry : juce::RangedDirectoryIterator (songsRoot, false, "*", juce::File::findDirectories))
            {
                if (! entry.getFile().getChildFile ("song.json").existsAsFile()) continue;
                const auto n = backupSong (entry.getFile(), dest);
                if (n >= 0) { ++songs; files += n; }
            }
            report << songs << (songs == 1 ? " song" : " songs") << " backed up to " << dest.getFullPathName()
                   << " (" << files << (files == 1 ? " file" : " files") << " new or changed; the rest were already there).";
        }
        juce::MessageManager::callAsync ([report, done, ok = dest.isDirectory()]
        {
            if (ok) { auto s = openSettings(); s->setValue ("last", juce::Time::getCurrentTime().toMilliseconds()); s->saveIfNeeded(); }
            if (done) done (report);
        });
    });
}

void songSaved (const juce::File& songFolder)
{
    if (isAutomatic() && getFolder() != juce::File())
        Scheduler::get().add (songFolder);
}

//==============================================================================
namespace
{
    struct Panel final : public juce::Component
    {
        explicit Panel (SongLibrary& lib) : library (lib)
        {
            for (auto* b : { &choose, &now, &open })
                addAndMakeVisible (b);
            addAndMakeVisible (automatic);
            choose.setButtonText ("Choose the backup folder...");
            now.setButtonText ("Back up all songs now");
            open.setButtonText ("Open the backup folder");
            automatic.setButtonText ("Back up automatically after each save");
            automatic.setToggleState (isAutomatic(), juce::dontSendNotification);
            automatic.onClick = [this] { setAutomatic (automatic.getToggleState()); };
            choose.onClick = [this]
            {
                chooser = std::make_unique<juce::FileChooser> ("Choose where backups go: a USB drive, or your Google Drive / OneDrive folder",
                                                               getFolder() != juce::File() ? getFolder() : juce::File::getSpecialLocation (juce::File::userHomeDirectory));
                juce::Component::SafePointer<Panel> safe (this);
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe] (const juce::FileChooser& fc)
                {
                    const auto f = fc.getResult();
                    if (safe == nullptr || ! f.isDirectory()) return;
                    setFolder (f);
                    safe->runNow();
                });
            };
            now.onClick = [this] { runNow(); };
            open.onClick = [] { if (getFolder().isDirectory()) getFolder().getChildFile ("Gospel Production Studio backup").startAsProcess(); };
            refresh();
            setSize (600, 330);
        }

        void runNow()
        {
            status = "Backing up...";
            refresh();
            juce::Component::SafePointer<Panel> safe (this);
            backupAll (library.getRootFolder(), [safe] (const juce::String& r) { if (safe != nullptr) { safe->status = r; safe->refresh(); } });
        }

        void refresh()
        {
            const auto f = getFolder();
            now.setEnabled (f != juce::File());
            open.setEnabled (f.isDirectory());
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            using namespace StudioColours;
            g.fillAll (background);
            auto r = getLocalBounds().reduced (20, 16);
            g.setColour (text);
            g.setFont (studioFont (17.0f, true));
            g.drawText ("Back up your songs", r.removeFromTop (26), juce::Justification::centredLeft);
            g.setColour (textDim);
            g.setFont (studioFont (12.5f));
            g.drawFittedText ("A copy of every song (recordings, lyrics, voice memos, versions) in a second place, so a broken or stolen laptop "
                              "does not take your ministry's work with it. Best: a USB drive, or the Google Drive or OneDrive folder on this laptop.",
                              r.removeFromTop (52), juce::Justification::topLeft, 3, 1.0f);
            r.removeFromTop (8);
            const auto f = getFolder();
            g.setColour (f == juce::File() ? juce::Colour (0xffe07a4f) : f.isDirectory() ? gold : juce::Colour (0xffe07a4f));
            g.setFont (studioFont (13.5f, true));
            g.drawFittedText (f == juce::File() ? juce::String ("No backup folder chosen yet.")
                              : f.isDirectory() ? "Backup folder: " + f.getFullPathName()
                                                : "Backup folder not connected: " + f.getFullPathName() + " (USB drive unplugged?)",
                              r.removeFromTop (22), juce::Justification::centredLeft, 1, 0.8f);
            g.setColour (textDim);
            g.setFont (studioFont (12.0f));
            const auto last = lastBackupTime();
            g.drawText (last.toMilliseconds() > 0 ? "Last backup: " + last.formatted ("%d %b %Y, %H:%M") : juce::String ("No backup made yet."),
                        r.removeFromTop (20), juce::Justification::centredLeft);
            auto bottom = getLocalBounds().reduced (20, 16).removeFromBottom (54);
            g.setColour (text);
            g.setFont (studioFont (12.0f));
            g.drawFittedText (status, bottom, juce::Justification::topLeft, 3, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (20, 16);
            r.removeFromTop (26 + 52 + 8 + 22 + 20 + 10);
            auto row = r.removeFromTop (32);
            choose.setBounds (row.removeFromLeft (220));
            row.removeFromLeft (8);
            now.setBounds (row.removeFromLeft (180));
            row.removeFromLeft (8);
            open.setBounds (row);
            r.removeFromTop (10);
            automatic.setBounds (r.removeFromTop (28));
        }

        SongLibrary& library;
        juce::TextButton choose, now, open;
        juce::ToggleButton automatic;
        juce::String status;
        std::unique_ptr<juce::FileChooser> chooser;
    };
}

void showWindow (SongLibrary& lib)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new Panel (lib));
    o.dialogTitle = "Back up your songs";
    o.dialogBackgroundColour = StudioColours::background;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}
}
