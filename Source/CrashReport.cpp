#include "CrashReport.h"
#include "StudioLookAndFeel.h"
#include <atomic>
#include <exception>
#include <typeinfo>

namespace CrashReport
{
namespace
{
    // The last things done, kept in fixed memory so a crash can still read them
    constexpr int numCrumbs = 80;
    struct Crumb { juce::uint32 ms = 0; char text[200] = {}; };
    Crumb crumbs[numCrumbs];
    std::atomic<int> crumbCount { 0 };

    juce::String appVersion;
    juce::uint32 startMs = 0;
    juce::Time startTime;
    juce::CriticalSection contextLock;
    juce::StringPairArray context;
    juce::StringArray previousRunTail;          // the diary's last lines from the run before this one
    bool installed = false;
    std::terminate_handler previousTerminate = nullptr;

    juce::File diary()          { return folder().getChildFile ("Diary.txt"); }
    juce::File seenFile()       { return folder().getChildFile ("Seen.txt"); }

    void appendToDiary (const juce::String& line)
    {
        juce::FileOutputStream out (diary());
        if (out.openedOk())
        {
            out.setPosition (out.getFile().getSize());
            out.writeText (juce::Time::getCurrentTime().formatted ("%H:%M:%S  ") + line + "\n", false, false, "\n");
            out.flush();
        }
    }

    juce::String className (juce::Component* c)
    {
        juce::String n (typeid (*c).name());
        n = n.fromLastOccurrenceOf (" ", false, false);       // MSVC: "class TimelineLanes"
        while (n.isNotEmpty() && juce::CharacterFunctions::isDigit (n[0])) n = n.substring (1);   // GCC: "13TimelineLanes"
        return n;
    }

    // "'Record' button", "studio.tempo", "TimelineLanes"
    juce::String describe (juce::Component* c)
    {
        for (auto* p = c; p != nullptr; p = p->getParentComponent())
        {
            if (auto* b = dynamic_cast<juce::Button*> (p))
                if (b->getButtonText().isNotEmpty()) return "'" + b->getButtonText().substring (0, 50) + "' button";
            if (p->getComponentID().isNotEmpty()) return p->getComponentID();
            if (auto* cb = dynamic_cast<juce::ComboBox*> (p)) return "list (" + cb->getText().substring (0, 40) + ")";
        }
        return className (c);
    }

    struct ClickRecorder final : public juce::MouseListener
    {
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.eventComponent == nullptr) return;
            note ((e.mods.isPopupMenu() ? "right-click: " : "click: ") + describe (e.eventComponent));
        }
    };
    std::unique_ptr<ClickRecorder> clicks;

    juce::String header (const juce::String& why)
    {
        juce::String r;
        r << "Gospel Production Studio problem report\n"
          << "=======================================\n"
          << why << "\n\n"
          << "Version:   " << appVersion << "\n"
          << "When:      " << juce::Time::getCurrentTime().toString (true, true, true, true) << "\n"
          << "Running:   " << juce::RelativeTime::milliseconds ((juce::int64) (juce::Time::getMillisecondCounter() - startMs)).getDescription() << "\n"
          << "Computer:  " << juce::SystemStats::getOperatingSystemName() << (juce::SystemStats::isOperatingSystem64Bit() ? " (64-bit)" : "") << "\n"
          << "Processor: " << juce::SystemStats::getCpuModel().trim() << ", " << juce::SystemStats::getNumCpus() << " cores\n"
          << "Memory:    " << juce::SystemStats::getMemorySizeInMegabytes() << " MB\n";
        {
            const juce::ScopedLock sl (contextLock);
            for (auto& k : context.getAllKeys())
                r << (k + ":").paddedRight (' ', 11) << context[k] << "\n";
        }
        return r;
    }

    juce::String crumbsText()
    {
        juce::String r ("\nThe last things done (oldest first):\n");
        const int n = crumbCount.load();
        for (int i = juce::jmax (0, n - numCrumbs); i < n; ++i)
        {
            const auto& c = crumbs[i % numCrumbs];
            r << "  " << juce::String ((c.ms - startMs) / 1000.0, 1).paddedLeft (' ', 7) << " s  " << juce::String::fromUTF8 (c.text) << "\n";
        }
        if (n == 0) r << "  (nothing yet)\n";
        return r;
    }

    void writeCrash (const juce::String& reason)
    {
        folder().createDirectory();
        const auto file = folder().getChildFile ("Crash " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".txt");
        {
            // The plain part first, so it is on disk even if finding where it failed goes wrong
            juce::FileOutputStream out (file);
            if (! out.openedOk()) return;
            out.writeText (header (reason) + crumbsText(), false, false, "\n");
            out.flush();
            out.writeText ("\nWhere it failed (the newest first):\n" + juce::SystemStats::getStackBacktrace() + "\n", false, false, "\n");
            out.flush();
        }
        appendToDiary ("THE APP STOPPED: " + reason + " (report: " + file.getFileName() + ")");
    }

    void crashed (void* info)
    {
        static std::atomic<bool> busy { false };
        if (busy.exchange (true)) return;
        juce::String reason ("The app closed because of an error");
       #if JUCE_WINDOWS
        // EXCEPTION_POINTERS, without <windows.h>: the first two fields of the record are the code and the flags
        struct Record { juce::uint32 code, flags; void* next; void* address; };
        struct Pointers { Record* record; void* context; };
        if (auto* p = static_cast<Pointers*> (info); p != nullptr && p->record != nullptr)
        {
            const auto code = p->record->code;
            reason << " (" << (code == 0xC0000005u ? "memory access" : code == 0xC00000FDu ? "out of stack" : code == 0xC0000094u ? "division by zero" : "code")
                   << " 0x" << juce::String::toHexString ((juce::int64) code) << ")";
        }
       #else
        reason << " (signal " << (int) (juce::pointer_sized_int) info << ")";
       #endif
        writeCrash (reason);
    }

    void terminated()
    {
        static std::atomic<bool> busy { false };
        if (! busy.exchange (true))
        {
            juce::String what ("an unexpected problem in the program");
            if (auto e = std::current_exception())
            {
                try { std::rethrow_exception (e); }
                catch (const std::exception& ex) { what = ex.what(); }
                catch (...) {}
            }
            writeCrash ("The app closed because of " + what);
        }
        if (previousTerminate != nullptr) previousTerminate();
        std::abort();
    }
}

//==============================================================================
juce::File folder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("GospelProductionStudio").getChildFile ("Reports");
}

void install (const juce::String& version)
{
    appVersion = version;
    startMs = juce::Time::getMillisecondCounter();
    startTime = juce::Time::getCurrentTime();
    folder().createDirectory();

    // The diary: keep it small; remember how the last run ended
    {
        auto d = diary();
        juce::StringArray lines;
        lines.addLines (d.loadFileAsString());
        lines.removeEmptyStrings();
        int start = lines.size();
        for (int i = lines.size(); --i >= 0;)
            if (lines[i].contains ("=== started")) { start = i; break; }
        for (int i = juce::jmax (start, lines.size() - 60); i < lines.size(); ++i) previousRunTail.add (lines[i]);
        if (lines.size() > 1500)
        {
            lines.removeRange (0, lines.size() - 800);
            d.replaceWithText (lines.joinIntoString ("\n") + "\n");
        }
    }
    appendToDiary ("=== started version " + version + " on " + juce::SystemStats::getOperatingSystemName() + " ===");

    juce::SystemStats::setApplicationCrashHandler (crashed);
    previousTerminate = std::set_terminate (terminated);
    clicks = std::make_unique<ClickRecorder>();
    juce::Desktop::getInstance().addGlobalMouseListener (clicks.get());
    installed = true;
}

void uninstall()
{
    if (! installed) return;
    appendToDiary ("=== closed normally ===");
    if (clicks != nullptr) juce::Desktop::getInstance().removeGlobalMouseListener (clicks.get());
    clicks.reset();
    installed = false;
}

void note (const juce::String& what)
{
    const int i = crumbCount.load();
    auto& c = crumbs[i % numCrumbs];
    c.ms = juce::Time::getMillisecondCounter();
    what.substring (0, 190).copyToUTF8 (c.text, sizeof (c.text));
    crumbCount.store (i + 1);
    if (installed) appendToDiary (what.substring (0, 190));
}

void setContext (const juce::String& key, const juce::String& value)
{
    {
        const juce::ScopedLock sl (contextLock);
        context.set (key, value);
    }
    note (key + ": " + value);
}

juce::File newestUnseenCrash()
{
    auto files = folder().findChildFiles (juce::File::findFiles, false, "Crash *.txt");
    if (files.isEmpty()) return {};
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() < b.getFileName(); });
    const auto newest = files.getLast();
    if (seenFile().loadFileAsString().trim() == newest.getFileName()) return {};
    // Only a crash from the last run counts (an old one already belongs to the past)
    if (newest.getLastModificationTime() < startTime - juce::RelativeTime::days (7)) return {};
    return newest;
}

void markSeen (const juce::File& f)
{
    if (f != juce::File()) seenFile().replaceWithText (f.getFileName());
}

juce::String buildReport (const juce::String& why)
{
    auto r = header (why) + crumbsText();
    if (! previousRunTail.isEmpty())
        r << "\nThe end of the time before (from the diary):\n  " << previousRunTail.joinIntoString ("\n  ") << "\n";
    return r;
}

void writeNow (const juce::String& why)
{
    writeCrash (why);
}

//==============================================================================
namespace
{
    class ReportPanel final : public juce::Component
    {
    public:
        explicit ReportPanel (const juce::String& text)
        {
            intro.setText ("Copy this and send it (WhatsApp, email) to whoever helps you with the app. It says what you were doing "
                           "and where the program failed. Your songs and recordings are not in it.", juce::dontSendNotification);
            intro.setFont (studioFont (13.0f));
            intro.setColour (juce::Label::textColourId, StudioColours::text);
            intro.setMinimumHorizontalScale (1.0f);
            intro.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (intro);
            editor.setMultiLine (true);
            editor.setReadOnly (true);
            editor.setScrollbarsShown (true);
            editor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
            editor.setText (text, false);
            addAndMakeVisible (editor);
            copyButton.onClick = [this]
            {
                juce::SystemClipboard::copyTextToClipboard (editor.getText());
                copyButton.setButtonText ("Copied");
            };
            folderButton.onClick = [] { folder().revealToUser(); };
            closeButton.onClick = [this] { if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0); };
            for (auto* b : { &copyButton, &folderButton, &closeButton }) addAndMakeVisible (b);
            setSize (720, 520);
        }

        void paint (juce::Graphics& g) override { g.fillAll (StudioColours::background); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            intro.setBounds (r.removeFromTop (40));
            auto b = r.removeFromBottom (34);
            closeButton.setBounds (b.removeFromRight (100));
            b.removeFromRight (8);
            folderButton.setBounds (b.removeFromRight (150));
            copyButton.setBounds (b.removeFromLeft (160));
            r.removeFromBottom (8);
            editor.setBounds (r);
        }

    private:
        juce::Label intro;
        juce::TextEditor editor;
        juce::TextButton copyButton { "Copy the report" }, folderButton { "Open the folder" }, closeButton { "Close" };
    };
}

void showWindow (const juce::String& title, const juce::String& text)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new ReportPanel (text));
    o.dialogTitle = title;
    o.dialogBackgroundColour = StudioColours::background;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}

void reportAProblem()
{
    const auto text = buildReport ("A report made from Help > Report a problem");
    folder().createDirectory();
    folder().getChildFile ("Report " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".txt").replaceWithText (text);
    showWindow ("Report a problem", text);
}
}
