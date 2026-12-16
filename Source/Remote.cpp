#include "Remote.h"
#include "StudioEngine.h"
#include "SongLibrary.h"
#include "ChordTrack.h"
#include "KeyChanges.h"
#include "Markers.h"
#include "QrCode.h"
#include "StudioLookAndFeel.h"
#include "BinaryData.h"

namespace
{
    const juce::Identifier idOk ("ok");

    juce::String toJson (const juce::var& v) { return juce::JSON::toString (v, true); }

    juce::var obj() { return juce::var (new juce::DynamicObject()); }

    // "Verse 2" -> the lyrics of the second Verse
    juce::String sectionNameFor (const std::vector<SongSection>& sections, size_t index)
    {
        std::map<juce::String, int> totals, seen;
        for (auto& s : sections) totals[s.type]++;
        for (size_t i = 0; i <= index && i < sections.size(); ++i) seen[sections[i].type]++;
        const auto& t = sections[index].type;
        return totals[t] > 1 ? t + " " + juce::String (seen[t]) : t;
    }

    bool isPrivateAddress (const juce::String& a)
    {
        return a.startsWith ("192.168.") || a.startsWith ("10.")
            || (a.startsWith ("172.") && a.fromFirstOccurrenceOf (".", false, false).getIntValue() >= 16
                                      && a.fromFirstOccurrenceOf (".", false, false).getIntValue() <= 31);
    }

    juce::String randomDigits (int n)
    {
        juce::Random r (juce::Time::currentTimeMillis() ^ (juce::int64) juce::Time::getHighResolutionTicks());
        juce::String s;
        for (int i = 0; i < n; ++i) s << juce::String (r.nextInt (10));
        return s;
    }
}

//==============================================================================
RemoteServer::RemoteServer (StudioEngine& e, SongLibrary& l)
    : juce::Thread ("GPS phone remote"), engine (e), library (l)
{
    pin = StudioEngine::getTextSetting ("remotePin", {});
    if (pin.length() != 4) { pin = randomDigits (4); StudioEngine::setTextSetting ("remotePin", pin); }
    tokens = juce::StringArray::fromTokens (StudioEngine::getTextSetting ("remoteTokens", {}), ",", {});
    tokens.removeEmptyStrings();
}

RemoteServer::~RemoteServer()
{
    life->store (false);
    stop();
}

bool RemoteServer::start()
{
    if (listening.load()) return true;
    for (int p = 8765; p <= 8775; ++p)
    {
        auto s = std::make_unique<juce::StreamingSocket>();
        if (s->createListener (p, {}))
        {
            listener = std::move (s);
            port = p;
            listening = true;
            startThread();
            startTimer (250);
            StudioEngine::setSetting ("remoteOn", 1);
            return true;
        }
    }
    return false;
}

void RemoteServer::stop()
{
    if (! listening.load() && listener == nullptr) return;
    listening = false;
    signalThreadShouldExit();
    if (listener != nullptr) listener->close();
    stopThread (3000);
    pool.removeAllJobs (true, 3000);
    listener.reset();
    stopTimer();
}

juce::String RemoteServer::getPairingCode() const   { const juce::ScopedLock sl (lock); return pin; }

void RemoteServer::newPairingCode()
{
    const juce::ScopedLock sl (lock);
    pin = randomDigits (4);
    tokens.clear();
    StudioEngine::setTextSetting ("remotePin", pin);
    StudioEngine::setTextSetting ("remoteTokens", {});
}

int RemoteServer::numPairedPhones() const   { const juce::ScopedLock sl (lock); return tokens.size(); }

double RemoteServer::secondsSincePhoneSeen() const
{
    const juce::ScopedLock sl (lock);
    return lastSeen == 0 ? -1.0 : (juce::Time::getMillisecondCounter() - lastSeen) / 1000.0;
}

juce::StringArray RemoteServer::getAddresses() const
{
    juce::StringArray best, other;
    juce::Array<juce::IPAddress> all;
    juce::IPAddress::findAllAddresses (all, false);
    for (auto& a : all)
    {
        const auto s = a.toString();
        if (s.startsWith ("127.") || s.startsWith ("169.254.") || s == "0.0.0.0") continue;
        (isPrivateAddress (s) ? best : other).addIfNotAlreadyThere (s);
    }
    // The laptop's own hotspot (Windows: 192.168.137.1) after the home Wi-Fi
    best.sort (false);
    for (int i = best.size(); --i >= 0;)
        if (best[i] == "192.168.137.1") { best.remove (i); best.add ("192.168.137.1"); }
    best.addArray (other);
    return best;
}

juce::String RemoteServer::urlFor (const juce::String& address, bool withCode) const
{
    return "http://" + address + ":" + juce::String (port) + "/" + (withCode ? "#p=" + getPairingCode() : juce::String());
}

bool RemoteServer::tokenOk (const juce::String& token) const
{
    const juce::ScopedLock sl (lock);
    return token.length() >= 16 && tokens.contains (token);
}

void RemoteServer::saveTokens()
{
    StudioEngine::setTextSetting ("remoteTokens", tokens.joinIntoString (","));
}

//==============================================================================
void RemoteServer::run()
{
    while (! threadShouldExit() && listener != nullptr)
    {
        std::unique_ptr<juce::StreamingSocket> client (listener->waitForNextConnection());
        if (client == nullptr || threadShouldExit()) continue;
        auto* raw = client.release();
        pool.addJob ([this, raw] { serve (std::unique_ptr<juce::StreamingSocket> (raw)); });
    }
}

void RemoteServer::serve (std::unique_ptr<juce::StreamingSocket> s)
{
    // Read the request: head, then the body (small: commands only)
    juce::MemoryBlock data;
    char buf[4096];
    int headEnd = -1, contentLength = 0;
    const auto deadline = juce::Time::getMillisecondCounter() + 4000;
    while (juce::Time::getMillisecondCounter() < deadline && data.getSize() < 32768)
    {
        if (s->waitUntilReady (true, 500) <= 0) { if (headEnd >= 0) break; continue; }
        const int n = s->read (buf, sizeof (buf), false);
        if (n <= 0) break;
        data.append (buf, (size_t) n);
        const auto text = data.toString();
        if (headEnd < 0)
        {
            headEnd = text.indexOf ("\r\n\r\n");
            if (headEnd >= 0)
            {
                for (auto line : juce::StringArray::fromLines (text.substring (0, headEnd)))
                    if (line.startsWithIgnoreCase ("content-length:"))
                        contentLength = juce::jlimit (0, 16384, line.fromFirstOccurrenceOf (":", false, false).trim().getIntValue());
            }
        }
        if (headEnd >= 0 && (int) data.getSize() >= headEnd + 4 + contentLength) break;
    }
    if (headEnd < 0) return;
    const auto text = data.toString();
    const auto first = text.upToFirstOccurrenceOf ("\r\n", false, false);
    const auto method = first.upToFirstOccurrenceOf (" ", false, false);
    const auto path = first.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
    const auto body = text.substring (headEnd + 4);

    int status = 200;
    juce::String type = "application/json";
    juce::MemoryBlock out;
    if (path == "/icon.png")
    {
        type = "image/png";
        out.append (BinaryData::icon256_png, (size_t) BinaryData::icon256_pngSize);
    }
    else
    {
        const auto reply = handle (method, path, body, status, type);
        out.append (reply.toRawUTF8(), reply.getNumBytesAsUTF8());
    }
    const juce::String reason = status == 200 ? "OK" : status == 401 ? "Unauthorized" : status == 429 ? "Too Many Requests" : "Not Found";
    const auto head = "HTTP/1.1 " + juce::String (status) + " " + reason + "\r\nContent-Type: " + type
                    + "\r\nContent-Length: " + juce::String ((int) out.getSize())
                    + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    s->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
    s->write (out.getData(), (int) out.getSize());
    s->close();
}

juce::String RemoteServer::commandFor (const juce::String& cmd, const juce::var& args)
{
    auto o = obj();
    o.getDynamicObject()->setProperty ("cmd", cmd);
    o.getDynamicObject()->setProperty ("args", args);
    return toJson (o);
}

juce::String RemoteServer::handle (const juce::String& method, const juce::String& fullPath, const juce::String& body, int& status, juce::String& type)
{
    const auto path = fullPath.upToFirstOccurrenceOf ("?", false, false);
    const auto query = fullPath.fromFirstOccurrenceOf ("?", false, false);
    juce::String token;
    for (auto kv : juce::StringArray::fromTokens (query, "&", {}))
        if (kv.startsWith ("t=")) token = kv.substring (2);
    status = 200;

    if (path == "/" || path == "/index.html")
    {
        type = "text/html; charset=utf-8";
        return juce::String::fromUTF8 (BinaryData::RemotePage_html, BinaryData::RemotePage_htmlSize);
    }
    if (path == "/manifest.json")
    {
        type = "application/manifest+json";
        return R"({"name":"Studio Remote","short_name":"Studio Remote","start_url":"/","display":"standalone","background_color":"#15161b","theme_color":"#15161b","icons":[{"src":"/icon.png","sizes":"256x256","type":"image/png"}]})";
    }

    if (path == "/api/pair" && method == "POST")
    {
        const auto code = juce::JSON::parse (body).getProperty ("code", {}).toString().trim();
        const juce::ScopedLock sl (lock);
        const auto now = juce::Time::getMillisecondCounter();
        if (now < lockedUntil) { status = 429; return R"({"error":"Too many wrong codes. Wait half a minute."})"; }
        if (code != pin)
        {
            if (++wrongTries >= 5) { wrongTries = 0; lockedUntil = now + 30000; }
            status = 401;
            return R"({"error":"Wrong code"})";
        }
        wrongTries = 0;
        juce::Random r;
        juce::String t;
        for (int i = 0; i < 4; ++i) t << juce::String::toHexString (r.nextInt()).paddedLeft ('0', 8);
        tokens.add (t);
        while (tokens.size() > 6) tokens.remove (0);
        saveTokens();
        lastSeen = now;
        return R"({"token":")" + t + "\"}";
    }

    if (path.startsWith ("/api/"))
    {
        juce::var parsed;
        if (method == "POST")
        {
            parsed = juce::JSON::parse (body);
            if (token.isEmpty()) token = parsed.getProperty ("t", {}).toString();
        }
        if (! tokenOk (token)) { status = 401; return R"({"error":"Not paired"})"; }
        {
            const juce::ScopedLock sl (lock);
            lastSeen = juce::Time::getMillisecondCounter();
        }
        if (path == "/api/state")  { const juce::ScopedLock sl (lock); return stateJson; }
        if (path == "/api/lyrics") { const juce::ScopedLock sl (lock); return lyricsJson; }
        if (path == "/api/songs")  { const juce::ScopedLock sl (lock); return songsJson; }
        if (path == "/api/cmd" && method == "POST")
        {
            const auto cmd = parsed.getProperty ("cmd", {}).toString();
            const auto args = parsed.getProperty ("args", {});
            if (juce::MessageManager::getInstance()->isThisTheMessageThread())
            {
                execute (cmd, args);
                buildState();
            }
            else
            {
                auto done = std::make_shared<juce::WaitableEvent>();
                auto alive = std::make_shared<std::atomic<bool>> (true);
                juce::MessageManager::callAsync ([this, cmd, args, done, alive, life = life]
                {
                    if (alive->load() && life->load() && listening.load())
                    {
                        execute (cmd, args);
                        buildState();
                    }
                    done->signal();
                });
                if (! done->wait (3000)) alive->store (false);
            }
            const juce::ScopedLock sl (lock);
            return stateJson;
        }
    }
    status = 404;
    return R"({"error":"Not found"})";
}

//==============================================================================
te::AudioTrack* RemoteServer::findTrack (const juce::String& id) const
{
    if (auto* edit = engine.getEdit())
        for (auto* t : te::getAudioTracks (*edit))
            if (t->itemID.toString() == id) return t;
    return nullptr;
}

void RemoteServer::execute (const juce::String& cmd, const juce::var& args)
{
    auto* edit = engine.getEdit();
    if (edit == nullptr) return;
    auto& ts = edit->tempoSequence;
    auto& transport = edit->getTransport();
    const double nowBeat = ts.toBeats (transport.getPosition()).inBeats();

    std::vector<std::pair<double, juce::String>> sections;
    if (auto* arr = edit->getArrangerTrack())
        for (auto* c : arr->getClips())
            sections.push_back ({ ts.toBeats (c->getPosition().getStart()).inBeats(), c->getName() });
    std::sort (sections.begin(), sections.end());
    auto goToBeat = [&] (double b) { engine.setPositionSeconds (ts.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, b))).inSeconds()); };

    bool changed = true;
    if      (cmd == "play")    engine.togglePlay();
    else if (cmd == "stop")    engine.stop();
    else if (cmd == "record")  engine.toggleRecord();
    else if (cmd == "start")   { engine.returnToStart(); changed = false; }
    else if (cmd == "loop")    engine.setLooping (! engine.isLooping());
    else if (cmd == "click")   engine.setClickEnabled (! engine.isClickEnabled());
    else if (cmd == "clickVol") engine.setClickVolume (juce::jlimit (0.0f, 1.0f, (float) (double) args.getProperty ("v", 0.5)));
    else if (cmd == "countIn") engine.setCountIn (juce::jlimit (0, StudioEngine::countInNames().size() - 1, (int) args.getProperty ("i", 1)));
    else if (cmd == "next")
    {
        for (auto& s : sections) if (s.first > nowBeat + 0.01) { goToBeat (s.first); break; }
    }
    else if (cmd == "prev")
    {
        double target = 0.0;
        for (size_t i = 0; i < sections.size(); ++i)
            if (sections[i].first <= nowBeat + 0.01)
            {
                // More than a bar into this section: back to its start; otherwise the one before
                const bool into = nowBeat - sections[i].first > (engine.isPlaying() ? 2.0 : 0.01);
                target = into ? sections[i].first : (i > 0 ? sections[i - 1].first : 0.0);
            }
        goToBeat (target);
    }
    else if (cmd == "section")
    {
        const int i = args.getProperty ("i", -1);
        if (i >= 0 && i < (int) sections.size()) goToBeat (sections[(size_t) i].first);
    }
    else if (cmd == "undo")    { edit->undo(); }
    else if (cmd == "redo")    { edit->redo(); }
    else if (cmd == "marker")
    {
        edit->getUndoManager().beginNewTransaction();
        // While recording, the marker goes where you were when you tapped (a little before: reaction time)
        Markers::add (*edit, juce::jmax (0.0, nowBeat - (engine.isPlaying() ? 0.5 : 0.0)));
    }
    else if (cmd == "gotoMarker" || cmd == "deleteMarker")
    {
        const auto list = Markers::get (*edit);
        const int i = args.getProperty ("i", -1);
        if (i >= 0 && i < (int) list.size())
        {
            if (cmd == "gotoMarker") goToBeat (list[(size_t) i].beat);
            else { edit->getUndoManager().beginNewTransaction(); Markers::remove (*edit, list[(size_t) i].node); }
        }
    }
    else if (cmd == "arm" || cmd == "vol" || cmd == "mute" || cmd == "solo")
    {
        auto* t = findTrack (args.getProperty ("id", {}).toString());
        if (t == nullptr) return;
        if (cmd == "vol")
        {
            if (auto* vp = t->getVolumePlugin())
                vp->setVolumeDb (juce::jlimit (-60.0f, 6.0f, (float) (double) args.getProperty ("db", 0.0)));
        }
        else if (cmd == "mute") { edit->getUndoManager().beginNewTransaction(); t->setMute (! t->isMuted (false)); }
        else if (cmd == "solo") { edit->getUndoManager().beginNewTransaction(); t->setSolo (! t->isSolo (false)); }
        else if (StudioEngine::isInstrumentTrack (*t))
            engine.setArmedTrack (t);
        else
        {
            // Same as the R button: first time, the first input no other track uses
            if (engine.getTrackInput (*t) == nullptr)
            {
                const auto inputs = engine.getAudioInputs();
                if (inputs.empty()) return;
                te::WaveInputDevice* chosen = inputs.front();
                for (auto* in : inputs)
                {
                    bool used = false;
                    for (auto* other : te::getAudioTracks (*edit))
                        used = used || (other != t && engine.getTrackInput (*other) == in);
                    if (! used) { chosen = in; break; }
                }
                engine.setTrackInput (*t, chosen);
            }
            engine.setAudioArmed (*t, ! engine.isAudioArmed (*t));
        }
    }
    else if (cmd == "open")
    {
        const auto id = args.getProperty ("id", {}).toString();
        if (library.find (id) != nullptr && onOpenSong) onOpenSong (id);
        changed = false;
    }
    else changed = false;

    if (changed && onChanged) onChanged();
}

void RemoteServer::refreshNow()   { buildState(); }

void RemoteServer::timerCallback()
{
    // Fast while a phone is looking, slow otherwise
    const auto seen = secondsSincePhoneSeen();
    const bool active = seen >= 0.0 && seen < 10.0;
    if (active || ++stateCounter % 8 == 0)
        buildState();
}

void RemoteServer::buildState()
{
    auto state = obj();
    auto* so = state.getDynamicObject();
    auto* edit = engine.getEdit();
    const auto* song = library.find (engine.getOpenSongId());

    so->setProperty ("playing", engine.isPlaying());
    so->setProperty ("recording", engine.isRecording());
    so->setProperty ("countingIn", engine.isInCountIn());
    so->setProperty ("looping", engine.isLooping());
    so->setProperty ("click", engine.isClickEnabled());
    so->setProperty ("clickVol", engine.getClickVolume());
    so->setProperty ("countIn", engine.getCountIn());
    juce::Array<juce::var> ciNames;
    for (auto& n : StudioEngine::countInNames()) ciNames.add (n);
    so->setProperty ("countInNames", ciNames);
    so->setProperty ("takes", engine.getNumTakes());

    // Song list (on its own: only changes when songs are added)
    {
        juce::Array<juce::var> list;
        for (auto& s : library.getSongs())
        {
            auto o = obj();
            o.getDynamicObject()->setProperty ("id", s.id);
            o.getDynamicObject()->setProperty ("title", s.title);
            o.getDynamicObject()->setProperty ("key", s.key);
            o.getDynamicObject()->setProperty ("tempo", s.tempo);
            o.getDynamicObject()->setProperty ("status", s.status);
            list.add (o);
        }
        const auto json = toJson (list);
        const juce::ScopedLock sl (lock);
        songsJson = json;
    }

    if (song != nullptr)
    {
        auto s = obj();
        s.getDynamicObject()->setProperty ("id", song->id);
        s.getDynamicObject()->setProperty ("title", song->title);
        s.getDynamicObject()->setProperty ("key", song->key);
        s.getDynamicObject()->setProperty ("tempo", song->tempo);
        s.getDynamicObject()->setProperty ("timeSignature", song->timeSignature);
        so->setProperty ("song", s);

        // Lyrics, named like the Sections lane ("Verse 1", "Chorus")
        juce::Array<juce::var> lyr;
        juce::String key = song->id;
        for (size_t i = 0; i < song->sections.size(); ++i)
        {
            auto o = obj();
            const auto name = sectionNameFor (song->sections, i);
            o.getDynamicObject()->setProperty ("name", name);
            o.getDynamicObject()->setProperty ("text", song->sections[i].lyrics);
            lyr.add (o);
            key << "|" << name << ":" << song->sections[i].lyrics.hashCode64();
        }
        const juce::ScopedLock sl (lock);
        if (key != lyricsKey) { lyricsKey = key; ++lyricsVersion; lyricsJson = toJson (lyr); }
    }
    else
    {
        const juce::ScopedLock sl (lock);
        if (lyricsKey.isNotEmpty()) { lyricsKey = {}; ++lyricsVersion; lyricsJson = "[]"; }
    }
    {
        const juce::ScopedLock sl (lock);
        so->setProperty ("lyricsVersion", lyricsVersion);
    }

    if (edit != nullptr)
    {
        auto& ts = edit->tempoSequence;
        const auto pos = edit->getTransport().getPosition();
        const double beat = ts.toBeats (pos).inBeats();
        const auto bb = ts.toBarsAndBeats (pos);
        so->setProperty ("bar", bb.bars + 1);
        so->setProperty ("beat", (int) std::floor (bb.beats.inBeats() + 1.0e-6) + 1);
        so->setProperty ("beatsPerBar", juce::jmax (1, bb.numerator));
        so->setProperty ("seconds", pos.inSeconds());
        so->setProperty ("bpm", ts.getTempoAt (pos).getBpm());

        // Sections
        juce::Array<juce::var> secs;
        int current = -1;
        if (auto* arr = edit->getArrangerTrack())
        {
            std::vector<std::tuple<double, double, juce::String>> list;
            for (auto* c : arr->getClips())
                list.push_back ({ ts.toBeats (c->getPosition().getStart()).inBeats(), ts.toBeats (c->getPosition().getEnd()).inBeats(), c->getName() });
            std::sort (list.begin(), list.end());
            for (size_t i = 0; i < list.size(); ++i)
            {
                auto o = obj();
                o.getDynamicObject()->setProperty ("name", std::get<2> (list[i]));
                o.getDynamicObject()->setProperty ("bar", (int) std::round (ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (std::get<0> (list[i])))).getTotalBars()) + 1);
                secs.add (o);
                if (beat >= std::get<0> (list[i]) - 1.0e-6 && beat < std::get<1> (list[i]) - 1.0e-6) current = (int) i;
            }
        }
        so->setProperty ("sections", secs);
        so->setProperty ("section", current);

        // Chords: now and next, named in the key sounding there
        const auto events = ChordTrack::getEvents (*edit);
        const auto songKey = song != nullptr ? Theory::keyFromSong (song->getKeyPitchClass(), song->isMinorKey(), song->key) : Theory::Key();
        const int idx = ChordTrack::indexAt (events, beat);
        if (idx >= 0)
            so->setProperty ("chord", Theory::nameLabel (events[(size_t) idx].chord, KeyChanges::keyAt (*edit, songKey, events[(size_t) idx].start)));
        for (const auto& e : events)
            if (e.start > beat + 1.0e-6 && (idx < 0 || e.start >= events[(size_t) idx].start + 1.0e-6))
            {
                so->setProperty ("nextChord", Theory::nameLabel (e.chord, KeyChanges::keyAt (*edit, songKey, e.start)));
                so->setProperty ("beatsToNext", juce::roundToInt (std::ceil (e.start - beat - 1.0e-6)));
                break;
            }

        // Tracks
        juce::Array<juce::var> tracks;
        auto* armedInstrument = engine.getArmedTrack();
        for (auto* t : te::getAudioTracks (*edit))
        {
            auto o = obj();
            auto* d = o.getDynamicObject();
            const bool inst = StudioEngine::isInstrumentTrack (*t);
            d->setProperty ("id", t->itemID.toString());
            d->setProperty ("name", t->getName());
            d->setProperty ("instrument", inst);
            d->setProperty ("db", t->getVolumePlugin() != nullptr ? t->getVolumePlugin()->getVolumeDb() : 0.0f);
            d->setProperty ("mute", t->isMuted (false));
            d->setProperty ("solo", t->isSolo (false));
            d->setProperty ("armed", inst ? t == armedInstrument : engine.isAudioArmed (*t));
            tracks.add (o);
        }
        so->setProperty ("tracks", tracks);

        juce::Array<juce::var> marks;
        for (const auto& m : Markers::get (*edit))
        {
            auto o = obj();
            o.getDynamicObject()->setProperty ("name", m.name);
            o.getDynamicObject()->setProperty ("bar", (int) std::floor (ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (m.beat))).getTotalBars() + 1.0e-6) + 1);
            marks.add (o);
        }
        so->setProperty ("markers", marks);
        so->setProperty ("canUndo", edit->getUndoManager().canUndo());
    }

    const auto json = toJson (state);
    const juce::ScopedLock sl (lock);
    stateJson = json;
}

//==============================================================================
namespace
{
    struct RemotePanel final : public juce::Component, private juce::Timer
    {
        explicit RemotePanel (RemoteServer& s) : server (s)
        {
            addAndMakeVisible (onOff);
            addAndMakeVisible (newCode);
            addAndMakeVisible (addressBox);
            onOff.onClick = [this]
            {
                if (server.isOn()) { server.stop(); StudioEngine::setSetting ("remoteOn", 0); }
                else if (! server.start()) problem = "Could not start: another program is using the network ports 8765-8775.";
                refresh();
            };
            newCode.setButtonText ("New code (phones must pair again)");
            newCode.onClick = [this] { server.newPairingCode(); refresh(); };
            addressBox.onChange = [this] { makeQr(); repaint(); };
            refresh();
            startTimer (1000);
            setSize (640, 470);
        }

        void refresh()
        {
            onOff.setButtonText (server.isOn() ? "Turn the phone remote off" : "Turn the phone remote on");
            const auto addresses = server.getAddresses();
            const auto chosen = addressBox.getText();
            addressBox.clear (juce::dontSendNotification);
            for (int i = 0; i < addresses.size(); ++i) addressBox.addItem (addresses[i], i + 1);
            const int keep = addresses.indexOf (chosen);
            addressBox.setSelectedItemIndex (keep >= 0 ? keep : 0, juce::dontSendNotification);
            addressBox.setVisible (server.isOn() && addresses.size() > 1);
            newCode.setVisible (server.isOn());
            makeQr();
            repaint();
        }

        void makeQr()
        {
            qr.clear();
            if (server.isOn() && addressBox.getText().isNotEmpty())
                qr = QrCode::make (server.urlFor (addressBox.getText(), true).toStdString());
        }

        void timerCallback() override
        {
            if (addressBox.getNumItems() != server.getAddresses().size()) refresh();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            using namespace StudioColours;
            g.fillAll (background);
            auto r = getLocalBounds().reduced (20, 16);
            g.setColour (text);
            g.setFont (studioFont (17.0f, true));
            g.drawText ("Phone remote", r.removeFromTop (26), juce::Justification::centredLeft);
            r.removeFromTop (50);   // the on/off button

            if (! server.isOn())
            {
                g.setColour (textDim);
                g.setFont (studioFont (13.0f));
                g.drawFittedText ((problem.isNotEmpty() ? problem + "\n\n" : juce::String())
                                  + "Control the Studio from your phone: play, record from the microphone, drop markers, see the chords and lyrics in big letters, "
                                    "change the track volumes and open songs.\n\nThe phone and this laptop must be on the same Wi-Fi (or the laptop's or phone's hotspot). "
                                    "No internet is needed and nothing is installed on the phone.\n\nThe first time, Windows asks whether to allow the app on the network: choose Allow (private networks).",
                                  r, juce::Justification::topLeft, 12, 1.0f);
                return;
            }

            auto left = r.removeFromLeft (230);
            if (! qr.empty())
            {
                const int n = (int) qr.size();
                const int cell = juce::jmax (2, 200 / (n + 4));
                auto box = left.removeFromTop ((n + 4) * cell).withWidth ((n + 4) * cell);
                g.setColour (juce::Colours::white);
                g.fillRect (box);
                g.setColour (juce::Colours::black);
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x)
                        if (qr[(size_t) y][(size_t) x])
                            g.fillRect (box.getX() + (x + 2) * cell, box.getY() + (y + 2) * cell, cell, cell);
            }
            else
            {
                g.setColour (juce::Colour (0xffe07a4f));
                g.setFont (studioFont (13.0f, true));
                g.drawFittedText ("No Wi-Fi found. Connect this laptop to a Wi-Fi network, or turn on its mobile hotspot.", left.removeFromTop (120), juce::Justification::topLeft, 5, 1.0f);
            }

            r.removeFromLeft (16);
            g.setColour (text);
            g.setFont (studioFont (13.5f, true));
            g.drawText ("On your phone:", r.removeFromTop (22), juce::Justification::centredLeft);
            g.setColour (textDim);
            g.setFont (studioFont (12.5f));
            g.drawFittedText ("1. Connect it to the same Wi-Fi as this laptop.\n2. Open the camera and point it at the code, then tap the link.\n"
                              "Or type this address in the phone's browser:", r.removeFromTop (62), juce::Justification::topLeft, 4, 1.0f);
            g.setColour (gold);
            g.setFont (studioFont (15.0f, true));
            g.drawText (addressBox.getText().isNotEmpty() ? server.urlFor (addressBox.getText(), false) : juce::String ("-"), r.removeFromTop (24), juce::Justification::centredLeft);
            g.setColour (textDim);
            g.setFont (studioFont (12.5f));
            g.drawText ("and enter the code:", r.removeFromTop (20), juce::Justification::centredLeft);
            g.setColour (text);
            g.setFont (studioFont (30.0f, true));
            g.drawText (server.getPairingCode(), r.removeFromTop (40), juce::Justification::centredLeft);
            if (addressBox.isVisible()) r.removeFromTop (34);
            g.setColour (textDim);
            g.setFont (studioFont (12.0f));
            g.drawFittedText ("Tip: on the phone, \"Add to Home screen\" keeps the remote one tap away.", r.removeFromTop (34), juce::Justification::topLeft, 2, 1.0f);
            const auto seen = server.secondsSincePhoneSeen();
            g.setColour (seen >= 0.0 && seen < 5.0 ? juce::Colour (0xff5fc77a) : textDim);
            g.setFont (studioFont (13.0f, true));
            g.drawText (seen >= 0.0 && seen < 5.0 ? juce::String ("Phone connected") : server.numPairedPhones() > 0 ? juce::String ("Phone paired, not connected right now") : juce::String ("No phone connected yet"),
                        r.removeFromTop (22), juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (20, 16);
            r.removeFromTop (34);
            onOff.setBounds (r.removeFromTop (34).removeFromLeft (260));
            newCode.setBounds (getLocalBounds().reduced (20, 16).removeFromBottom (30).removeFromLeft (260));
            auto right = getLocalBounds().reduced (20, 16);
            right.removeFromTop (76);
            right.removeFromLeft (246);
            right.removeFromTop (22 + 62 + 24 + 20 + 40);
            addressBox.setBounds (right.removeFromTop (28).removeFromLeft (220));
        }

        RemoteServer& server;
        juce::TextButton onOff, newCode;
        juce::ComboBox addressBox;
        juce::String problem;
        std::vector<std::vector<bool>> qr;
    };
}

void RemoteServer::showWindow (RemoteServer& s)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new RemotePanel (s));
    o.dialogTitle = "Phone remote";
    o.dialogBackgroundColour = StudioColours::background;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}
