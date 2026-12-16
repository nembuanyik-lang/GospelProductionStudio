#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <functional>
#include <vector>

//==============================================================================
//  Your own SFZ instruments (1.14): sampled instruments you download (free
//  pianos, strings, orchestras...) and open from their .sfz file. The sound
//  stays where you unzipped it; the song remembers the file.
//==============================================================================
namespace SfzFiles
{
    // "Splendid Grand Piano" from "Splendid_Grand_Piano.sfz"
    juce::String displayName (const juce::File& sfzFile);

    // A song made before 1.20 may point into the old folder (Documents\Gospel Production Studio\SFZ):
    // the same file in the new folder is used instead
    juce::File resolve (const juce::File& sfzFile);

    // The instruments you opened before, most recent first (only those still there)
    juce::Array<juce::File> recent();
    void remember (const juce::File& sfzFile);
    // Names for a list of them: two with the same name also show their folder
    juce::StringArray namesFor (const juce::Array<juce::File>&);

    // Asks for an .sfz file, checks it (are the samples there? how much memory?), then calls back.
    void choose (juce::Component* parent, std::function<void (const juce::File&)> onChosen);

    // Checks a file you already chose, asks before a very large one, then calls back.
    void check (juce::Component* parent, const juce::File& sfzFile, std::function<void (const juce::File&)> onOk);

    // Free instruments worth having, with their licences (checked December 2026)
    struct FreeInstrument
    {
        const char* name; const char* what; const char* licence; const char* size; const char* url;
        // One-click install (1.16): a zip with one top folder, the .sfz inside it to use, the folder it goes in
        const char* zipUrl = nullptr; const char* sfzInZip = nullptr; const char* folder = nullptr; juce::int64 approxBytes = 0;
        // A collection: the instruments in it worth offering, as { name, .sfz inside the zip }
        std::vector<std::pair<const char*, const char*>> picks {};
    };
    const std::vector<FreeInstrument>& freeInstruments();

    // The free instruments already installed, as names and files, for the instrument menus
    struct Choice { juce::String name; juce::File file; };
    std::vector<Choice> installedChoices();

    // Opens the list. With 'useIt', an instrument installed from the list goes straight onto that track.
    void showFreeInstruments (std::function<void (const juce::File&)> useIt = {});

    // Downloads and installs free instruments into this computer's local app folder (never synced to
    // OneDrive: large, and they belong to this computer), next to the Sound Library's packs
    class Installer final : public juce::ChangeBroadcaster, private juce::URL::DownloadTaskListener
    {
    public:
        static Installer& getInstance();
        static juce::File getRootFolder();
        static juce::File getOldRootFolder();       // Documents\Gospel Production Studio\SFZ (1.16 to 1.19)

        enum class State { notInstalled, downloading, installing, installed, failed };
        struct Status { State state = State::notInstalled; juce::int64 bytes = 0; juce::String message; };

        Status getStatus (const FreeInstrument&);
        juce::File installedFile (const FreeInstrument&);         // the .sfz, when installed
        void download (const FreeInstrument&, std::function<void (const juce::File&)> whenInstalled = {});
        void cancel (const FreeInstrument&);

        // Unpacks a downloaded zip into the instrument's folder (on any thread). Empty when it worked.
        static juce::String installFromZip (const FreeInstrument&, const juce::File& zip);

    private:
        Installer() = default;
        void progress (juce::URL::DownloadTask*, juce::int64 downloaded, juce::int64 total) override;
        void finished (juce::URL::DownloadTask*, bool success) override;

        std::map<juce::String, std::unique_ptr<juce::URL::DownloadTask>> tasks;
        std::map<juce::String, Status> status;
        std::map<juce::String, std::function<void (const juce::File&)>> afterwards;
        juce::ThreadPool worker { 1 };
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    };
}
