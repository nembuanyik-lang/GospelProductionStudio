#include "SfzFiles.h"
#include "Sfz.h"
#include "Dialogs.h"
#include "StudioLookAndFeel.h"

namespace SfzFiles
{
namespace
{
    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName     = "GospelProductionStudio-SfzInstruments";
        o.filenameSuffix      = ".settings";
        o.folderName          = "GospelProductionStudio";
        o.osxLibrarySubFolder = "Application Support";
        return std::make_unique<juce::PropertiesFile> (o);
    }

    juce::String sizeText (juce::int64 bytes)
    {
        if (bytes >= (juce::int64) 1024 * 1024 * 1024)
            return juce::String ((double) bytes / (1024.0 * 1024.0 * 1024.0), 1) + " GB";
        return juce::String (juce::jmax ((juce::int64) 1, bytes / (1024 * 1024))) + " MB";
    }
}

juce::File resolve (const juce::File& f)
{
    if (f == juce::File() || f.existsAsFile())
        return f;
    const auto old = Installer::getOldRootFolder();
    if (f.isAChildOf (old))
    {
        const auto moved = Installer::getRootFolder().getChildFile (f.getRelativePathFrom (old));
        if (moved.existsAsFile())
            return moved;
    }
    return f;
}

juce::String displayName (const juce::File& f)
{
    if (f == juce::File())
        return "SFZ instrument";
    for (const auto& c : installedChoices())
        if (c.file == f)
            return c.name;
    auto name = f.getFileNameWithoutExtension().replaceCharacter ('_', ' ').trim();
    while (name.contains ("  ")) name = name.replace ("  ", " ");
    return name.isNotEmpty() ? name : juce::String ("SFZ instrument");
}

juce::Array<juce::File> recent()
{
    juce::Array<juce::File> out;
    auto settings = openSettings();
    for (const auto& path : juce::StringArray::fromLines (settings->getValue ("recent")))
        if (juce::File::isAbsolutePath (path))
            if (const auto f = resolve (juce::File (path)); f.existsAsFile())
                out.addIfNotAlreadyThere (f);
    return out;
}

juce::StringArray namesFor (const juce::Array<juce::File>& files)
{
    juce::StringArray names;
    for (const auto& f : files)
        names.add (displayName (f));
    juce::StringArray out;
    for (int i = 0; i < files.size(); ++i)
    {
        int same = 0;
        for (const auto& n : names) same += n == names[i] ? 1 : 0;
        out.add (same > 1 ? names[i] + "  (" + files[i].getParentDirectory().getFullPathName() + ")" : names[i]);
    }
    return out;
}

void remember (const juce::File& f)
{
    auto settings = openSettings();
    juce::StringArray list;
    list.add (f.getFullPathName());
    for (const auto& path : juce::StringArray::fromLines (settings->getValue ("recent")))
        if (path.isNotEmpty() && path != f.getFullPathName() && list.size() < 12)
            list.add (path);
    settings->setValue ("recent", list.joinIntoString ("\n"));
    settings->saveIfNeeded();
}

void check (juce::Component* parent, const juce::File& file, std::function<void (const juce::File&)> onOk)
{
    juce::Component::SafePointer<juce::Component> safeParent (parent);
    juce::Thread::launch ([file, onOk, safeParent]
    {
        const auto e = Sfz::estimate (file);
        juce::MessageManager::callAsync ([e, file, onOk, safeParent]
        {
            auto* p = safeParent.getComponent();
            if (e.regions == 0)
            {
                Dialogs::message (p, "No sounds in this file",
                                  "\"" + file.getFileName() + "\" has no sounds this app can play.\n\n"
                                  "Some SFZ files need a commercial player (sforzando with ARIA scripts) or only work with their own samples folder. Try another .sfz from the same download.");
                return;
            }
            if (e.samples == 0)
            {
                Dialogs::message (p, "The samples are missing",
                                  "The file was found, but none of its " + juce::String (e.missing) + " recordings (WAV, FLAC or OGG) are where it says.\n\n"
                                  "Keep the .sfz together with its folders exactly as they came out of the download (unzip everything, do not move the .sfz on its own).");
                return;
            }

            const auto ramBytes = (juce::int64) juce::SystemStats::getMemorySizeInMegabytes() * 1024 * 1024;
            const auto inUse = Sfz::Library::getInstance().getMemoryInUse();
            juce::String note;
            if (e.missing > 0)
                note << juce::String (e.missing) << " of its recordings are missing; the nearest ones will play for those notes.\n\n";

            const bool big = e.bytes > (juce::int64) 600 * 1024 * 1024;
            const bool tooBig = ramBytes > 0 && e.bytes + inUse > ramBytes / 2;
            if (! big && ! tooBig)
            {
                if (note.isNotEmpty())
                    Dialogs::message (p, "Some recordings are missing", note.trim(), juce::MessageBoxIconType::InfoIcon);
                remember (file);
                onOk (file);
                return;
            }

            juce::String msg;
            msg << "\"" << displayName (file) << "\" needs about " << sizeText (e.bytes) << " of memory";
            if (ramBytes > 0) msg << " (this computer has " << sizeText (ramBytes) << ")";
            msg << ".\n\n" << note;
            if (tooBig)
                msg << "That is a lot for this computer: the app and Windows may become slow, or the song may not play smoothly. "
                       "A lighter instrument (for example Splendid Grand Piano, 77 MB) is safer. ";
            else
                msg << "Large instruments take a while to load (watch the Instrument window). ";
            msg << "Load it anyway?";

            Dialogs::confirm (p, "A large instrument", msg, "Load it", "Cancel", [file, onOk]
            {
                remember (file);
                onOk (file);
            }, tooBig ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::QuestionIcon);
        });
    });
}

void choose (juce::Component* parent, std::function<void (const juce::File&)> onChosen)
{
    static std::unique_ptr<juce::FileChooser> chooser;
    const auto start = recent().isEmpty() ? juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads")
                                          : recent().getFirst().getParentDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Choose an SFZ instrument (the .sfz file inside the folder you unzipped)", start, "*.sfz");
    juce::Component::SafePointer<juce::Component> safeParent (parent);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [onChosen, safeParent] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile())
            check (safeParent.getComponent(), f, onChosen);
    });
}

const std::vector<FreeInstrument>& freeInstruments()
{
    static const std::vector<FreeInstrument> list {
        { "Splendid Grand Piano", "A Steinway grand, 4 loudness layers. Light: the best first piano for a laptop.",
          "Public domain (free for anything)", "77 MB  (245 MB in memory)", "https://sfzinstruments.github.io/pianos/splendid_grand_piano",
          "https://github.com/sfzinstruments/SplendidGrandPiano/archive/refs/heads/master.zip", "Splendid Grand Piano.sfz", "Splendid Grand Piano", 76LL * 1024 * 1024 },
        { "Headroom Piano", "A Yamaha grand with a warm, close sound, recorded with two microphones. Heavy for a small laptop.",
          "CC BY 4.0 (free; credit Bengt Nilsson when you publish)", "149 MB  (830 MB in memory)", "https://sfzinstruments.github.io/pianos/headroom_piano",
          "https://github.com/sfzinstruments/BengtNilsson.HeadroomPiano/archive/refs/heads/master.zip", "Headroom Piano.sfz", "Headroom Piano", 149LL * 1024 * 1024 },
        { "Greg Sullivan E-Pianos", "Three electric pianos for soft worship and soul: Wurlitzer, Yamaha CP80, Pianet.",
          "CC BY 3.0 (free; credit Greg Sullivan when you publish)", "20 MB  (light)", "https://sfzinstruments.github.io/pianos/greg_sullivan_e-pianos",
          "https://github.com/sfzinstruments/GregSullivan.E-Pianos/archive/refs/heads/master.zip", "Wurlitzer EP200/Wurlitzer EP200.sfz", "Greg Sullivan E-Pianos", 20LL * 1024 * 1024,
          {
              { "Wurlitzer Electric Piano",   "Wurlitzer EP200/Wurlitzer EP200.sfz" },
              { "Yamaha CP80 Electric Grand", "CP80/CP80.sfz" },
              { "Pianet Electric Piano",      "Pianet T/Pianet T.sfz" },
          } },
        { "Salamander Grand Piano", "A Yamaha C5 grand with 16 loudness layers: the richest, but needs a computer with 8 GB or more.",
          "CC BY 3.0 (free; credit Alexander Holm when you publish)", "714 MB  (1.2 GB in memory)", "https://sfzinstruments.github.io/pianos/salamander",
          "https://github.com/sfzinstruments/SalamanderGrandPiano/archive/refs/heads/master.zip", "Salamander Grand Piano V3.sfz", "Salamander Grand Piano", 714LL * 1024 * 1024 },
        { "Orchestra: brass, strings, choir, flutes", "Sonatina Symphonic Orchestra: trumpets, horns, trombones, brass section, strings, violins, cellos, choir, flutes, clarinet, oboe, church organ.",
          "CC Sampling Plus 1.0 (free to use in your songs)", "1.3 GB once  (each instrument 10-75 MB in memory)", "https://github.com/peastman/sso",
          "https://github.com/peastman/sso/archive/refs/heads/master.zip",
          "Sonatina Symphonic Orchestra/Brass - Notation/All Brass Marcato.sfz", "Sonatina Symphonic Orchestra", 1350LL * 1024 * 1024,
          {
              { "Trumpets (long notes)",          "Sonatina Symphonic Orchestra/Brass - Notation/Trumpets Sustain.sfz" },
              { "Trumpets (short, punchy)",       "Sonatina Symphonic Orchestra/Brass - Notation/Trumpets Marcato.sfz" },
              { "French Horns",                   "Sonatina Symphonic Orchestra/Brass - Notation/Horns Sustain.sfz" },
              { "Trombones",                      "Sonatina Symphonic Orchestra/Brass - Notation/Trombones Sustain.sfz" },
              { "Brass Section (stabs)",          "Sonatina Symphonic Orchestra/Brass - Notation/All Brass Marcato.sfz" },
              { "Brass Section (long notes)",     "Sonatina Symphonic Orchestra/Brass - Notation/All Brass Sustain.sfz" },
              { "String Section",                 "Sonatina Symphonic Orchestra/Strings - Notation/All Strings Sustain.sfz" },
              { "String Section (pizzicato)",     "Sonatina Symphonic Orchestra/Strings - Notation/All Strings Pizzicato.sfz" },
              { "Violins",                        "Sonatina Symphonic Orchestra/Strings - Notation/1st Violins Sustain.sfz" },
              { "Cellos",                         "Sonatina Symphonic Orchestra/Strings - Notation/Celli Sustain.sfz" },
              { "Choir (aahs)",                   "Sonatina Symphonic Orchestra/Chorus - Notation/Mixed Chorus.sfz" },
              // 1.24: the woodwinds and the church organ in the same download
              { "Flute (solo)",                   "Sonatina Symphonic Orchestra/Woodwinds - Notation/Flute Solo 1 Sustain (looped).sfz" },
              { "Flutes (section)",               "Sonatina Symphonic Orchestra/Woodwinds - Notation/Flutes Sustain (looped).sfz" },
              { "Clarinet",                       "Sonatina Symphonic Orchestra/Woodwinds - Notation/Clarinet Solo Sustain (looped).sfz" },
              { "Oboe",                           "Sonatina Symphonic Orchestra/Woodwinds - Notation/Oboe Solo Sustain (looped).sfz" },
              { "Church Organ (pipes, full)",     "Sonatina Symphonic Orchestra/Organ/Organ Combinations.sfz" },
              { "Church Organ (pipes, soft)",     "Sonatina Symphonic Orchestra/Organ/Great - Stopped Diapason 8ft.sfz" },
          } },
        { "Saxophones (MTG)", "Real soprano, alto, tenor and baritone saxophones, recorded by the Music Technology Group: two loudness layers, three takes per note, breath noises.",
          "CC BY 4.0 (free; credit MTG and kinwie when you publish)", "110 MB  (about 32 MB in memory each)", "https://sfzinstruments.github.io/woodwinds/mtg_solo_sax",
          "https://github.com/sfzinstruments/MTG.SoloSax/archive/refs/heads/master.zip", "MTG Solo Saxophones/MTG Tenor Sax.sfz", "MTG Solo Saxophones", 110LL * 1024 * 1024,
          {
              { "Tenor Sax",     "MTG Solo Saxophones/MTG Tenor Sax.sfz" },
              { "Alto Sax",      "MTG Solo Saxophones/MTG Alto Sax.sfz" },
              { "Soprano Sax",   "MTG Solo Saxophones/MTG Soprano Sax.sfz" },
              { "Baritone Sax",  "MTG Solo Saxophones/MTG Baritone Sax.sfz" },
          } },
        { "VCSL Keys (Versilian)", "Ten keyboard instruments: pianos, harpsichord, celesta and more.",
          "CC0 (free for anything)", "680 MB", "https://versilian-studios.com/vcsl-keys/" },
        { "VSCO 2 Community Edition", "A chamber orchestra: strings, brass, woodwinds, harp, timpani. Strings under a ballad, brass for praise.",
          "CC0 (free for anything)", "about 3 GB (each instrument loads alone)", "https://versilian-studios.com/vsco-community/" },
        { "Virtual Playing Orchestra", "A full orchestra in many small instruments: violins, cellos, horns, flutes...",
          "Free (see its licence page: it gathers several free libraries)", "618 MB", "http://virtualplaying.com/virtual-playing-orchestra/" },
    };
    return list;
}

std::vector<Choice> installedChoices()
{
    std::vector<Choice> out;
    for (const auto& fi : freeInstruments())
    {
        if (fi.folder == nullptr) continue;
        const auto folder = Installer::getRootFolder().getChildFile (fi.folder);
        if (fi.picks.empty())
        {
            const auto f = folder.getChildFile (fi.sfzInZip);
            if (f.existsAsFile()) out.push_back ({ fi.name, f });
        }
        else
            for (const auto& [name, path] : fi.picks)
                if (const auto f = folder.getChildFile (path); f.existsAsFile())
                    out.push_back ({ name, f });
    }
    return out;
}

//==============================================================================
Installer& Installer::getInstance()
{
    static Installer instance;
    return instance;
}

juce::File Installer::getOldRootFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Gospel Production Studio").getChildFile ("SFZ");
}

juce::File Installer::getRootFolder()
{
   #if JUCE_WINDOWS
    auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
   #else
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif
    const auto root = base.getChildFile ("GospelProductionStudio").getChildFile ("SFZ");

    // Instruments installed by 1.16 to 1.19 move here once (from Documents, which OneDrive may sync)
    static bool moved = false;
    if (! moved)
    {
        moved = true;
        const auto old = getOldRootFolder();
        if (old.isDirectory() && ! root.exists())
        {
            root.getParentDirectory().createDirectory();
            if (! old.moveFileTo (root))
                old.copyDirectoryTo (root);       // another drive: copy (the old one stays as it was)
        }
    }
    return root;
}

juce::File Installer::installedFile (const FreeInstrument& fi)
{
    if (fi.folder == nullptr || fi.sfzInZip == nullptr)
        return {};
    const auto f = getRootFolder().getChildFile (fi.folder).getChildFile (fi.sfzInZip);
    return f.existsAsFile() ? f : juce::File();
}

Installer::Status Installer::getStatus (const FreeInstrument& fi)
{
    auto it = status.find (fi.name);
    if (it != status.end() && it->second.state != State::installed)
        return it->second;
    if (installedFile (fi) != juce::File())
        return { State::installed, 0, {} };
    return it != status.end() ? it->second : Status {};
}

void Installer::download (const FreeInstrument& fi, std::function<void (const juce::File&)> whenInstalled)
{
    if (fi.zipUrl == nullptr || tasks.count (fi.name) > 0)
        return;
    getRootFolder().createDirectory();
    const auto part = getRootFolder().getChildFile (juce::String (fi.folder) + ".zip.part");
    part.deleteFile();
    status[fi.name] = { State::downloading, 0, {} };
    afterwards[fi.name] = std::move (whenInstalled);
    auto task = juce::URL (fi.zipUrl).downloadToFile (part, juce::URL::DownloadTaskOptions().withListener (this));
    if (task == nullptr)
    {
        status[fi.name] = { State::failed, 0, "Could not start the download. Is the internet on?" };
        sendChangeMessage();
        return;
    }
    tasks[fi.name] = std::move (task);
    sendChangeMessage();
}

void Installer::cancel (const FreeInstrument& fi)
{
    tasks.erase (fi.name);
    getRootFolder().getChildFile (juce::String (fi.folder) + ".zip.part").deleteFile();
    status.erase (fi.name);
    afterwards.erase (fi.name);
    sendChangeMessage();
}

void Installer::progress (juce::URL::DownloadTask* task, juce::int64 downloaded, juce::int64)
{
    auto flag = alive;
    juce::MessageManager::callAsync ([this, flag, task, downloaded]
    {
        if (! flag->load()) return;
        for (auto& [name, t] : tasks)
            if (t.get() == task)
            {
                status[name] = { State::downloading, downloaded, {} };
                sendChangeMessage();
            }
    });
}

void Installer::finished (juce::URL::DownloadTask* task, bool success)
{
    auto flag = alive;
    const auto code = task->statusCode();
    juce::MessageManager::callAsync ([this, flag, task, success, code]
    {
        if (! flag->load()) return;
        for (auto it = tasks.begin(); it != tasks.end(); ++it)
        {
            if (it->second.get() != task) continue;
            const auto name = it->first;
            const auto zip = it->second->getTargetLocation();
            tasks.erase (it);

            const FreeInstrument* fi = nullptr;
            for (const auto& f : freeInstruments())
                if (name == f.name) fi = &f;
            if (fi == nullptr) return;

            if (! success || code >= 400)
            {
                zip.deleteFile();
                status[name] = { State::failed, 0, "The download stopped. Check the internet connection and press the button again." };
                sendChangeMessage();
                return;
            }

            status[name] = { State::installing, zip.getSize(), {} };
            sendChangeMessage();
            const auto copy = *fi;
            worker.addJob ([this, flag, copy, zip]
            {
                const auto error = installFromZip (copy, zip);
                zip.deleteFile();
                juce::MessageManager::callAsync ([this, flag, copy, error]
                {
                    if (! flag->load()) return;
                    if (error.isNotEmpty())
                    {
                        status[copy.name] = { State::failed, 0, error };
                        sendChangeMessage();
                        return;
                    }
                    status.erase (copy.name);
                    // The instrument menus list installed free instruments by themselves; the other .sfz files
                    // of a small download go into the recent list (a collection's many files do not)
                    const auto main = installedFile (copy);
                    if (copy.picks.empty())
                        for (const auto& other : getRootFolder().getChildFile (copy.folder).findChildFiles (juce::File::findFiles, true, "*.sfz"))
                            if (other != main) remember (other);
                    sendChangeMessage();
                    auto then = afterwards[copy.name];
                    afterwards.erase (copy.name);
                    if (then) then (main);
                });
            });
            return;
        }
    });
}

juce::String Installer::installFromZip (const FreeInstrument& fi, const juce::File& zip)
{
    const auto folder = getRootFolder().getChildFile (fi.folder);
    const auto temp = folder.getSiblingFile (juce::String (fi.folder) + ".installing");
    temp.deleteRecursively();

    juce::ZipFile z (zip);
    if (z.getNumEntries() == 0)
        return "The download is not a zip file. Please try again later.";
    const auto result = z.uncompressTo (temp, true);
    if (result.failed())
    {
        temp.deleteRecursively();
        return "Could not unpack it: " + result.getErrorMessage() + " (is the disk full?)";
    }

    // GitHub puts everything inside one folder ("Name-master"): use what is inside it
    auto content = temp;
    const auto children = temp.findChildFiles (juce::File::findFilesAndDirectories, false);
    if (children.size() == 1 && children[0].isDirectory())
        content = children[0];

    if (! content.getChildFile (fi.sfzInZip).existsAsFile())
    {
        temp.deleteRecursively();
        return juce::String ("The download does not contain \"") + fi.sfzInZip + "\". The instrument may have changed: use \"Open its download page\".";
    }

    folder.deleteRecursively();
    const bool moved = content.moveFileTo (folder);
    temp.deleteRecursively();
    if (! moved)
        return "Could not put it in " + folder.getFullPathName();
    return {};
}

//==============================================================================
namespace
{
    struct FreeList final : public juce::Component, private juce::ChangeListener
    {
        explicit FreeList (std::function<void (const juce::File&)> use) : useIt (std::move (use))
        {
            for (const auto& fi : freeInstruments())
            {
                auto* b = buttons.add (new juce::TextButton());
                const auto* info = &fi;
                b->onClick = [this, info] { clicked (*info); };
                addAndMakeVisible (b);
            }
            Installer::getInstance().addChangeListener (this);
            refresh();
            setSize (740, 96 + (int) freeInstruments().size() * rowHeight + 60);
        }

        ~FreeList() override  { Installer::getInstance().removeChangeListener (this); }

        void clicked (const FreeInstrument& fi)
        {
            auto& inst = Installer::getInstance();
            const auto st = inst.getStatus (fi);
            if (fi.zipUrl == nullptr)
            {
                juce::URL (fi.url).launchInDefaultBrowser();
                return;
            }
            juce::Component::SafePointer<FreeList> safe (this);
            switch (st.state)
            {
                case Installer::State::downloading:   inst.cancel (fi); break;
                case Installer::State::installing:    break;
                case Installer::State::installed:
                    if (useIt && fi.picks.empty())
                        check (this, inst.installedFile (fi), useIt);
                    else if (useIt)
                        choosePick (fi);
                    break;
                default:
                    inst.download (fi, [safe, info = &fi] (const juce::File& f)
                    {
                        if (safe == nullptr || ! safe->useIt) return;
                        if (info->picks.empty()) check (safe.getComponent(), f, safe->useIt);
                        else                     safe->choosePick (*info);
                    });
                    break;
            }
            refresh();
        }

        // A collection: which of its instruments goes on the track
        void choosePick (const FreeInstrument& fi)
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Put on this track:");
            const auto folder = Installer::getRootFolder().getChildFile (fi.folder);
            for (int i = 0; i < (int) fi.picks.size(); ++i)
                m.addItem (i + 1, fi.picks[(size_t) i].first, folder.getChildFile (fi.picks[(size_t) i].second).existsAsFile());
            juce::Component::SafePointer<FreeList> safe (this);
            const auto picks = fi.picks;
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, folder, picks] (int r)
            {
                if (safe == nullptr || r <= 0 || ! safe->useIt) return;
                check (safe.getComponent(), folder.getChildFile (picks[(size_t) r - 1].second), safe->useIt);
            });
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override  { refresh(); }

        void refresh()
        {
            auto& inst = Installer::getInstance();
            for (size_t i = 0; i < freeInstruments().size(); ++i)
            {
                const auto& fi = freeInstruments()[i];
                auto* b = buttons[(int) i];
                const auto st = inst.getStatus (fi);
                juce::String text, tip;
                if (fi.zipUrl == nullptr)
                    { text = "Open its download page"; tip = fi.url; }
                else switch (st.state)
                {
                    case Installer::State::downloading:
                        text = juce::String (st.bytes / (1024 * 1024)) + " of about " + juce::String (fi.approxBytes / (1024 * 1024)) + " MB  (cancel)";
                        tip = "Downloading. Click to stop.";
                        break;
                    case Installer::State::installing:  text = "Installing..."; break;
                    case Installer::State::installed:
                        text = ! useIt ? juce::String ("Installed") : fi.picks.empty() ? juce::String ("Installed: use it on this track")
                                                                                     : juce::String ("Installed: choose an instrument...");
                        tip = inst.installedFile (fi).getFullPathName();
                        break;
                    case Installer::State::failed:      text = "Try again"; tip = st.message; break;
                    default:                            text = "Download and install"; tip = juce::String ("Downloads ") + fi.size + " into " + Installer::getRootFolder().getFullPathName(); break;
                }
                b->setButtonText (text);
                b->setTooltip (tip);
                b->setEnabled (st.state != Installer::State::installing && ! (st.state == Installer::State::installed && ! useIt));
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            using namespace StudioColours;
            g.fillAll (background);
            auto r = getLocalBounds().reduced (20, 14);
            g.setColour (text);
            g.setFont (studioFont (17.0f, true));
            g.drawText ("Free SFZ instruments", r.removeFromTop (26), juce::Justification::centredLeft);
            g.setColour (textDim);
            g.setFont (studioFont (12.5f));
            g.drawFittedText ("\"Download and install\" does everything: download, unpack on this computer (not in Documents, so OneDrive never copies it)"
                              + juce::String (useIt ? ", and put it on your track." : ". Then choose it under \"SFZ instruments (your downloads)\".")
                              + " The big orchestral collections open their own page.", r.removeFromTop (44), juce::Justification::topLeft, 3, 1.0f);
            r.removeFromTop (6);
            auto& inst = Installer::getInstance();
            for (const auto& fi : freeInstruments())
            {
                auto row = r.removeFromTop (rowHeight);
                auto textArea = row.withTrimmedRight (240);
                g.setColour (gold);
                g.setFont (studioFont (14.5f, true));
                g.drawText (juce::String (fi.name) + "   " + fi.size, textArea.removeFromTop (20), juce::Justification::centredLeft);
                g.setColour (text);
                g.setFont (studioFont (12.5f));
                g.drawFittedText (fi.what, textArea.removeFromTop (18), juce::Justification::topLeft, 1, 0.9f);
                const auto st = inst.getStatus (fi);
                if (st.state == Installer::State::failed)
                {
                    g.setColour (juce::Colour (0xffe07a4f));
                    g.setFont (studioFont (11.5f));
                    g.drawText (st.message, textArea.removeFromTop (16), juce::Justification::centredLeft);
                }
                else
                {
                    g.setColour (textDim);
                    g.setFont (studioFont (11.5f));
                    g.drawText (fi.licence, textArea.removeFromTop (16), juce::Justification::centredLeft);
                }
            }
            g.setColour (textDim);
            g.setFont (studioFont (11.5f));
            g.drawFittedText ("All are free to use in the songs you release. \"Credit\" means: name the creator in your song notes "
                              "(for example \"Piano: Salamander Grand by Alexander Holm, CC BY\").", r.reduced (0, 4), juce::Justification::topLeft, 2, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (20, 14);
            r.removeFromTop (26 + 44 + 6);
            for (auto* b : buttons)
            {
                auto row = r.removeFromTop (rowHeight);
                b->setBounds (row.removeFromRight (230).withSizeKeepingCentre (230, 30));
            }
        }

        static constexpr int rowHeight = 62;
        std::function<void (const juce::File&)> useIt;
        juce::OwnedArray<juce::TextButton> buttons;
    };
}

void showFreeInstruments (std::function<void (const juce::File&)> useIt)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new FreeList (std::move (useIt)));
    o.dialogTitle = "Free SFZ instruments";
    o.dialogBackgroundColour = StudioColours::background;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}
}
