#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <tracktion_engine/tracktion_engine.h>

class StudioEngine;
class SongLibrary;
struct Song;
namespace te = tracktion;

//==============================================================================
//  Phone remote (1.21). The app serves a small web page on the laptop's Wi-Fi;
//  the phone scans a QR code, pairs with a 4-digit code, and controls the
//  Studio: transport, recording, markers, chords and lyrics, mixer, songs.
//  No internet, no app to install. Everything the phone asks is done on the
//  message thread; the phone polls a small state every 300 ms.
//==============================================================================
class RemoteServer final : private juce::Thread,
                           private juce::Timer
{
public:
    RemoteServer (StudioEngine&, SongLibrary&);
    ~RemoteServer() override;

    bool start();                                   // false: no free port
    void stop();
    bool isOn() const                               { return listening.load(); }
    int  getPort() const                            { return port; }
    juce::String getPairingCode() const;
    void newPairingCode();                          // also forgets paired phones
    juce::StringArray getAddresses() const;         // the laptop's Wi-Fi addresses, best first
    static juce::String manifest();
    static juce::String serviceWorker();
    /** 1.45: keep last time's address while the laptop still has it; otherwise the first, and say which one it replaced */
    static juce::String chooseAddress (const juce::StringArray& addresses, const juce::String& last, juce::String& changedFrom);
    juce::String urlFor (const juce::String& address, bool withCode) const;
    double secondsSincePhoneSeen() const;           // < 0: never
    int  numPairedPhones() const;

    std::function<void (const juce::String& songId)> onOpenSong;
    std::function<void (const juce::File&)> onPsalmistFile;     // 1.41: a Psalmist file sent from the phone
    std::function<void()> onChanged;                // the Studio should redraw (tracks, markers, transport)

    // The phone's requests, for the tests too: method, path (with query), body
    juce::String handle (const juce::String& method, const juce::String& path, const juce::String& body, int& status, juce::String& contentType);
    void refreshNow();                              // rebuilds the state (message thread)

    static void showWindow (RemoteServer&);

    // 1.43: what each phone asked, which website sent it and the answer (the Remote window shows it)
    struct LogEntry { int id = 0; juce::Time when; juce::String from, method, route, origin, browser, note; int status = 0; };
    std::vector<LogEntry> getLog() const;          // oldest first, the last 60
    juce::String logText() const;                  // for copying: newest first
    void clearLog();
    static juce::String commandFor (const juce::String& cmd, const juce::var& args);   // test helper: JSON body

private:
    void run() override;
    void timerCallback() override;
    void serve (std::unique_ptr<juce::StreamingSocket>);
    void streamLive (juce::StreamingSocket&, const juce::String& cors);   // the live connection: changes pushed as they happen
    void buildState();
    void buildMeters();
    juce::var buildSongShape (te::Edit&, const Song*);  // chords, sections, length: what the phone's own clock needs
    void execute (const juce::String& cmd, const juce::var& args);
    te::AudioTrack* findTrack (const juce::String& id) const;
    bool tokenOk (const juce::String& token) const;
    void saveTokens();

    StudioEngine& engine;
    SongLibrary& library;
    std::unique_ptr<juce::StreamingSocket> listener;
    juce::ThreadPool pool { 10 };
    std::atomic<int> liveClients { 0 };
    std::atomic<juce::uint32> stateSeq { 0 }, meterSeq { 0 };
    juce::String metersJson { "{}" }, lastCore;
    double lastPushMs = 0.0, lastBeat = 0.0, lastBpm = 120.0, lastT = 0.0;
    bool lastPlaying = false, wasCountingIn = false;
    double countInStartMs = 0.0;
    int meterTick = 0;
    struct Meter { te::Plugin::Ptr plugin; std::unique_ptr<te::LevelMeasurer::Client> client; };
    std::map<juce::String, Meter> meters;
    te::Edit* meteredEdit = nullptr;
    void clearMeters();
    float readMeter (const juce::String& key, te::Plugin* levelMeter);
    std::atomic<bool> listening { false };
    std::shared_ptr<std::atomic<bool>> life = std::make_shared<std::atomic<bool>> (true);
    int port = 0;

    int logRequest (const juce::String& from, const juce::String& method, const juce::String& route, const juce::String& origin,
                    const juce::String& browser, const juce::String& note);
    void logResult (int id, int status);
    mutable juce::CriticalSection logLock;
    std::vector<LogEntry> requestLog;
    int logCounter = 0;

    mutable juce::CriticalSection lock;
    juce::String stateJson { "{}" }, lyricsJson { "[]" }, songsJson { "[]" }, pin;
    juce::StringArray tokens;
    int wrongTries = 0;
    juce::uint32 lockedUntil = 0, lastSeen = 0, stateCounter = 0;
    juce::String lyricsKey;
    int lyricsVersion = 0;
};
