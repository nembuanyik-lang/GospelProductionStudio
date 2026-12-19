#include "Remote.h"
#include "StudioEngine.h"
#include "SongLibrary.h"
#include "ChordTrack.h"
#include "KeyChanges.h"
#include "Markers.h"
#include "QrCode.h"
#include "StudioLookAndFeel.h"
#include "BinaryData.h"
#include "Psalmist.h"
#if ! JUCE_WINDOWS
 #include <csignal>
#endif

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
   #if ! JUCE_WINDOWS
    // A phone that leaves mid-transfer must not stop the app (writing to a closed connection raises SIGPIPE)
    std::signal (SIGPIPE, SIG_IGN);
   #endif
    for (int p = 8765; p <= 8775; ++p)
    {
        auto s = std::make_unique<juce::StreamingSocket>();
        if (s->createListener (p, {}))
        {
            listener = std::move (s);
            port = p;
            listening = true;
            startThread();
            startTimer (33);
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
    clearMeters();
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

// 1.45: the app's description for Chrome (installable: id, scope, standalone, 192 and 512 icons, a maskable one)
juce::String RemoteServer::manifest()
{
    return R"({"id":"/","name":"Studio Remote","short_name":"Studio Remote","description":"Remote for the Gospel Production Studio on my laptop",)"
           R"("start_url":"/","scope":"/","display":"standalone","orientation":"any","background_color":"#15161b","theme_color":"#15161b","icons":[)"
           R"({"src":"/icon-192.png","sizes":"192x192","type":"image/png","purpose":"any"},)"
           R"({"src":"/icon-512.png","sizes":"512x512","type":"image/png","purpose":"any"},)"
           R"({"src":"/icon-maskable-512.png","sizes":"512x512","type":"image/png","purpose":"maskable"}]})";
}

juce::String RemoteServer::serviceWorker()
{
    return juce::String::fromUTF8 (BinaryData::RemoteSW_js, BinaryData::RemoteSW_jsSize).replace ("__VERSION__", JUCE_APPLICATION_VERSION_STRING);
}

// 1.45: the installed app belongs to one exact address, so keep the one used last time while the laptop still has it
juce::String RemoteServer::chooseAddress (const juce::StringArray& addresses, const juce::String& last, juce::String& changedFrom)
{
    changedFrom = {};
    if (last.isNotEmpty() && addresses.contains (last)) return last;
    if (addresses.isEmpty()) return {};
    if (last.isNotEmpty()) changedFrom = last;
    return addresses[0];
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
    juce::int64 fullLength = 0;                     // an upload (1.41) can be much bigger than a command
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
                    {
                        fullLength = line.fromFirstOccurrenceOf (":", false, false).trim().getLargeIntValue();
                        contentLength = (int) juce::jlimit ((juce::int64) 0, (juce::int64) 16384, fullLength);
                    }
            }
        }
        if (headEnd >= 0 && (int) data.getSize() >= headEnd + 4 + contentLength) break;
    }
    const auto from = s->getHostName();
    if (headEnd < 0)
    {
        if (data.getSize() > 0) logResult (logRequest (from, "?", "(an incomplete request)", {}, {}, juce::String ((int) data.getSize()) + " bytes"), 0);
        return;
    }
    const auto text = data.toString();
    const auto first = text.upToFirstOccurrenceOf ("\r\n", false, false);
    const auto method = first.upToFirstOccurrenceOf (" ", false, false);
    const auto path = first.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
    const auto body = text.substring (headEnd + 4);

    // 1.43: the Connections log (never the token)
    juce::String origin, browser, note;
    for (auto line : juce::StringArray::fromLines (text.substring (0, headEnd)))
    {
        const auto name = line.upToFirstOccurrenceOf (":", false, false).trim().toLowerCase();
        const auto value = line.fromFirstOccurrenceOf (":", false, false).trim();
        if (name == "origin") origin = value;
        if (name == "user-agent")
        {
            const auto chrome = value.fromFirstOccurrenceOf ("Chrome/", false, false).upToFirstOccurrenceOf (".", false, false);
            browser = chrome.isNotEmpty() ? "Chrome " + chrome : value.substring (0, 24);
            if (value.contains ("Android")) browser << " (Android)";
        }
        if (name == "access-control-request-private-network") note << "private-network check; ";
        if (name == "access-control-request-method") note << "asks for " << value << "; ";
    }
    if (path.contains ("from=psalmist")) note << "opened from Psalmist; ";
    const auto logId = path.startsWith ("/api/") ? logRequest (from, method, path.upToFirstOccurrenceOf ("?", false, false)
                                                                              + (path.contains ("t=") ? juce::String (" (with key)") : juce::String (" (no key)")),
                                                               origin, browser, note.trimCharactersAtEnd ("; "))
                                                 : 0;

    // ---- 1.42: Psalmist's Studio remote is a secure website on the phone: it may read our answers (CORS),
    //      and Chrome asks once before it reaches the laptop ("Local Network Access")
    const bool isApi = path.startsWith ("/api/");
    const juce::String cors = isApi ? juce::String ("Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                                                    "Access-Control-Allow-Headers: Content-Type\r\nAccess-Control-Allow-Private-Network: true\r\n")
                                    : juce::String();
    if (method == "OPTIONS" && isApi)
    {
        const auto head = "HTTP/1.1 204 No Content\r\n" + cors + "Access-Control-Max-Age: 600\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        logResult (logId, 204);
        s->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
        s->close();
        return;
    }

    auto tokenIn = [&path]
    {
        for (auto kv : juce::StringArray::fromTokens (path.fromFirstOccurrenceOf ("?", false, false), "&", {}))
            if (kv.startsWith ("t=")) return kv.substring (2);
        return juce::String();
    };
    auto reply = [this, &s, &cors, logId] (int code, const juce::String& json)
    {
        logResult (logId, code);
        const juce::String reason = code == 200 ? "OK" : code == 401 ? "Unauthorized" : code == 413 ? "Payload Too Large" : code == 404 ? "Not Found" : "Bad Request";
        const auto head = "HTTP/1.1 " + juce::String (code) + " " + reason + "\r\n" + cors + "Content-Type: application/json\r\nContent-Length: "
                        + juce::String ((int) json.getNumBytesAsUTF8()) + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
        s->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
        s->write (json.toRawUTF8(), (int) json.getNumBytesAsUTF8());
        s->close();
    };
    const auto route = path.upToFirstOccurrenceOf ("?", false, false);

    // ---- A file from Psalmist ("Send to Studio"): up to 300 MB, read to a file, then the import window on the laptop
    if (route == "/api/psalmist/import" && method == "POST")
    {
        if (! tokenOk (tokenIn())) { reply (401, R"({"error":"Not paired"})"); return; }
        if (fullLength <= 0 || fullLength > (juce::int64) 300 * 1024 * 1024) { reply (413, R"({"error":"The file is empty or bigger than 300 MB"})"); return; }
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GospelProductionStudio").getChildFile ("From phone");
        dir.createDirectory();
        // A zip (it starts with "PK") or a backup .json
        const auto already = (int) data.getSize() - (headEnd + 4);
        const bool isZip = already < 2 || (static_cast<const char*> (data.getData())[headEnd + 4] == 'P' && static_cast<const char*> (data.getData())[headEnd + 5] == 'K');
        const auto file = dir.getNonexistentChildFile ("From Psalmist " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M"), isZip ? ".zip" : ".json", false);
        juce::int64 written = 0;
        {
            juce::FileOutputStream out (file);
            if (! out.openedOk()) { reply (400, R"({"error":"Could not save the file on the laptop"})"); return; }
            if (already > 0)
            {
                const auto n = (int) juce::jmin ((juce::int64) already, fullLength);
                out.write (static_cast<const char*> (data.getData()) + headEnd + 4, (size_t) n);
                written += n;
            }
            std::vector<char> chunk (65536);
            const auto until = juce::Time::getMillisecondCounter() + 120000;      // two minutes for the whole file
            while (written < fullLength && juce::Time::getMillisecondCounter() < until)
            {
                if (s->waitUntilReady (true, 5000) <= 0) continue;
                const int n = s->read (chunk.data(), (int) juce::jmin ((juce::int64) chunk.size(), fullLength - written), false);
                if (n <= 0) break;
                out.write (chunk.data(), (size_t) n);
                written += n;
            }
        }
        if (written < fullLength) { file.deleteFile(); reply (400, R"({"error":"The file did not arrive completely. Try again."})"); return; }
        const auto songs = Psalmist::countSongs (file);
        if (songs == 0) { file.deleteFile(); reply (400, R"({"error":"This is not a Psalmist file with songs."})"); return; }
        juce::MessageManager::callAsync ([this, file, life = life]
        {
            if (life->load() && onPsalmistFile) onPsalmistFile (file);
        });
        auto o = obj();
        o.getDynamicObject()->setProperty ("ok", true);
        o.getDynamicObject()->setProperty ("songs", songs);
        o.getDynamicObject()->setProperty ("message", "The Studio received " + juce::String (songs) + (songs == 1 ? " song" : " songs") + ". Choose " + (songs == 1 ? "it" : "them") + " on the laptop.");
        reply (200, toJson (o));
        return;
    }

    // ---- A finished song waiting in the outbox: the zip itself
    if (route.startsWith ("/api/psalmist/outbox/") && method == "GET")
    {
        if (! tokenOk (tokenIn())) { reply (401, R"({"error":"Not paired"})"); return; }
        const auto id = route.fromFirstOccurrenceOf ("/api/psalmist/outbox/", false, false);
        const auto file = Psalmist::outboxFile (id);
        std::unique_ptr<juce::FileInputStream> in (file.existsAsFile() ? file.createInputStream().release() : nullptr);
        if (in == nullptr) { reply (404, R"({"error":"This song is no longer waiting. Send it again from the Studio."})"); return; }
        const auto safeName = file.getFileName().removeCharacters ("\"\\\r\n");
        logResult (logId, 200);
        const auto head = "HTTP/1.1 200 OK\r\n" + cors + "Content-Type: application/zip\r\nContent-Disposition: attachment; filename=\"" + safeName
                        + "\"\r\nContent-Length: " + juce::String (file.getSize()) + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
        s->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
        std::vector<char> chunk (65536);
        while (! in->isExhausted())
        {
            const auto n = in->read (chunk.data(), (int) chunk.size());
            if (n <= 0 || s->write (chunk.data(), n) <= 0) break;
        }
        s->close();
        return;
    }

    if (path.startsWith ("/api/live"))
    {
        const auto token = path.fromFirstOccurrenceOf ("t=", false, false).upToFirstOccurrenceOf ("&", false, false);
        if (tokenOk (token) && liveClients.load() < 4)
        {
            logResult (logId, 200);
            streamLive (*s, cors);
            return;
        }
        logResult (logId, 401);
        const juce::String no = "HTTP/1.1 401 Unauthorized\r\n" + cors + "Content-Length: 0\r\nConnection: close\r\n\r\n";
        s->write (no.toRawUTF8(), (int) no.getNumBytesAsUTF8());
        return;
    }

    int status = 200;
    juce::String type = "application/json";
    juce::MemoryBlock out;
    juce::String cacheControl = "no-store";
    if (path == "/icon.png")
    {
        type = "image/png";
        out.append (BinaryData::icon256_png, (size_t) BinaryData::icon256_pngSize);
    }
    // 1.45: what Chrome needs to install the remote as an app (icons and the service worker)
    else if (path == "/icon-192.png" || path == "/icon-512.png" || path == "/icon-maskable-512.png")
    {
        type = "image/png";
        if (path == "/icon-192.png")      out.append (BinaryData::icon192_png, (size_t) BinaryData::icon192_pngSize);
        else if (path == "/icon-512.png") out.append (BinaryData::icon512_png, (size_t) BinaryData::icon512_pngSize);
        else                              out.append (BinaryData::iconmaskable512_png, (size_t) BinaryData::iconmaskable512_pngSize);
    }
    else if (path == "/sw.js")
    {
        type = "application/javascript; charset=utf-8";
        cacheControl = "no-cache";
        const auto js = serviceWorker();
        out.append (js.toRawUTF8(), js.getNumBytesAsUTF8());
    }
    else
    {
        const auto reply = handle (method, path, body, status, type);
        out.append (reply.toRawUTF8(), reply.getNumBytesAsUTF8());
    }
    const juce::String reason = status == 200 ? "OK" : status == 401 ? "Unauthorized" : status == 429 ? "Too Many Requests" : "Not Found";
    logResult (logId, status);
    const auto head = "HTTP/1.1 " + juce::String (status) + " " + reason + "\r\n" + cors + "Content-Type: " + type
                    + "\r\nContent-Length: " + juce::String ((int) out.getSize())
                    + "\r\nCache-Control: " + cacheControl + "\r\nConnection: close\r\n\r\n";
    s->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
    s->write (out.getData(), (int) out.getSize());
    s->close();
}

void RemoteServer::streamLive (juce::StreamingSocket& s, const juce::String& cors)
{
    ++liveClients;
    const juce::String head = "HTTP/1.1 200 OK\r\n" + cors + "Content-Type: text/event-stream\r\nCache-Control: no-store\r\nConnection: keep-alive\r\nX-Accel-Buffering: no\r\n\r\nretry: 1000\n\n";
    bool ok = s.write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8()) > 0;
    juce::uint32 sentState = 0, sentMeters = 0;
    auto lastWrite = juce::Time::getMillisecondCounter();
    auto send = [&s] (const juce::String& event, const juce::String& data)
    {
        const auto msg = "event: " + event + "\ndata: " + data + "\n\n";
        return s.write (msg.toRawUTF8(), (int) msg.getNumBytesAsUTF8()) > 0;
    };
    while (ok && listening.load() && ! threadShouldExit())
    {
        {
            const juce::ScopedLock sl (lock);
            lastSeen = juce::Time::getMillisecondCounter();
        }
        const auto st = stateSeq.load(), mt = meterSeq.load();
        if (st != sentState)
        {
            juce::String json;
            { const juce::ScopedLock sl (lock); json = stateJson; }
            ok = send ("s", json);
            sentState = st;
            lastWrite = juce::Time::getMillisecondCounter();
        }
        if (ok && mt != sentMeters)
        {
            juce::String json;
            { const juce::ScopedLock sl (lock); json = metersJson; }
            ok = send ("m", json);
            sentMeters = mt;
            lastWrite = juce::Time::getMillisecondCounter();
        }
        if (ok && juce::Time::getMillisecondCounter() - lastWrite > 4000)
        {
            ok = s.write (": ping\n\n", 8) > 0;
            lastWrite = juce::Time::getMillisecondCounter();
        }
        // A closed phone shows as readable with nothing to read
        if (ok && s.waitUntilReady (true, 0) > 0)
        {
            char buf[256];
            if (s.read (buf, sizeof (buf), false) <= 0) ok = false;
        }
        juce::Thread::sleep (8);
    }
    --liveClients;
}

void RemoteServer::clearMeters()
{
    for (auto& [k, m] : meters)
        if (auto* lm = dynamic_cast<te::LevelMeterPlugin*> (m.plugin.get()))
            lm->measurer.removeClient (*m.client);
    meters.clear();
    meteredEdit = nullptr;
}

float RemoteServer::readMeter (const juce::String& key, te::Plugin* plugin)
{
    auto* lm = dynamic_cast<te::LevelMeterPlugin*> (plugin);
    if (lm == nullptr) return 0.0f;
    auto it = meters.find (key);
    if (it == meters.end() || it->second.plugin.get() != plugin)
    {
        if (it != meters.end())
            if (auto* old = dynamic_cast<te::LevelMeterPlugin*> (it->second.plugin.get()))
                old->measurer.removeClient (*it->second.client);
        Meter m { plugin, std::make_unique<te::LevelMeasurer::Client>() };
        lm->measurer.addClient (*m.client);
        it = meters.insert_or_assign (key, std::move (m)).first;
    }
    float db = -100.0f;
    for (int ch = 0; ch < 2; ++ch)
        db = juce::jmax (db, it->second.client->getAndClearAudioLevel (ch).dB);
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

void RemoteServer::buildMeters()
{
    auto* edit = engine.getEdit();
    if (edit != meteredEdit) { clearMeters(); meteredEdit = edit; }
    auto m = obj();
    auto* d = m.getDynamicObject();
    if (edit != nullptr)
    {
        auto tracks = obj();
        float input = 0.0f;
        for (auto* t : te::getAudioTracks (*edit))
        {
            tracks.getDynamicObject()->setProperty (t->itemID.toString(), readMeter (t->itemID.toString(), t->getLevelMeterPlugin()));
            if (! StudioEngine::isInstrumentTrack (*t) && engine.isAudioArmed (*t))
                input = juce::jmax (input, engine.getTrackInputLevel (*t));
        }
        d->setProperty ("tracks", tracks);
        d->setProperty ("in", input);
        te::Plugin* masterMeter = nullptr;
        for (auto* p : edit->getMasterPluginList().getPlugins())
            if (dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr) masterMeter = p;
        d->setProperty ("master", readMeter ("master", masterMeter));
    }
    const auto json = toJson (m);
    const juce::ScopedLock sl (lock);
    metersJson = json;
    ++meterSeq;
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
        return manifest();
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
        if (path == "/api/time")   return "{\"t\":" + juce::String (juce::Time::getMillisecondCounterHiRes(), 3) + "}";
        if (path == "/api/state")  { const juce::ScopedLock sl (lock); return stateJson; }
        if (path == "/api/lyrics") { const juce::ScopedLock sl (lock); return lyricsJson; }
        if (path == "/api/songs")  { const juce::ScopedLock sl (lock); return songsJson; }
        if (path == "/api/psalmist/outbox")
        {
            // The finished songs waiting for Psalmist (1.42), newest first
            juce::Array<juce::var> list;
            for (auto& item : Psalmist::outbox())
            {
                auto o = obj();
                o.getDynamicObject()->setProperty ("id", item.id);
                o.getDynamicObject()->setProperty ("title", item.title);
                o.getDynamicObject()->setProperty ("size", item.size);
                o.getDynamicObject()->setProperty ("createdAt", item.createdAt);
                list.add (o);
            }
            return toJson (juce::var (list));
        }
        if (path == "/api/psalmist/outbox/done" && method == "POST")
        {
            const auto id = parsed.getProperty ("id", {}).toString();
            const bool removed = id.isNotEmpty() && Psalmist::removeFromOutbox (id);
            if (! removed) status = 404;
            return removed ? juce::String (R"({"ok":true})") : juce::String (R"({"error":"Not in the list"})");
        }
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
    else if (cmd == "pan")
    {
        if (auto* t = findTrack (args.getProperty ("id", {}).toString()))
            if (auto* vp = t->getVolumePlugin())
                vp->setPan (juce::jlimit (-1.0f, 1.0f, (float) (double) args.getProperty ("pan", 0.0)));
    }
    else if (cmd == "masterVol")
    {
        if (auto mv = edit->getMasterVolumePlugin())
            mv->setVolumeDb (juce::jlimit (-60.0f, 6.0f, (float) (double) args.getProperty ("db", 0.0)));
    }
    else if (cmd == "recordFrom")
    {
        const auto list = Markers::get (*edit);
        const int i = args.getProperty ("i", -1);
        if (i >= 0 && i < (int) list.size())
        {
            if (engine.isRecording() || engine.isPlaying()) engine.stop();
            goToBeat (list[(size_t) i].beat);
            engine.toggleRecord();
        }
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
    const bool live = liveClients.load() > 0;
    const bool active = live || (seen >= 0.0 && seen < 10.0);
    ++stateCounter;
    if (active || stateCounter % 30 == 0)
        buildState();
    if (live && ++meterTick % 2 == 0)
        buildMeters();
    else if (! live && ! meters.empty())
        clearMeters();
}

juce::var RemoteServer::buildSongShape (te::Edit& edit, const Song* song)
{
    auto& ts = edit.tempoSequence;
    auto shape = obj();
    auto* d = shape.getDynamicObject();
    const auto songKey = song != nullptr ? Theory::keyFromSong (song->getKeyPitchClass(), song->isMinorKey(), song->key) : Theory::Key();
    juce::Array<juce::var> chords;
    for (const auto& e : ChordTrack::getEvents (edit))
    {
        auto c = obj();
        c.getDynamicObject()->setProperty ("s", e.start);
        c.getDynamicObject()->setProperty ("l", e.length);
        c.getDynamicObject()->setProperty ("n", Theory::nameLabel (e.chord, KeyChanges::keyAt (edit, songKey, e.start)));
        chords.add (c);
    }
    d->setProperty ("chords", chords);

    juce::Array<juce::var> secs;
    if (auto* arr = edit.getArrangerTrack())
    {
        std::vector<te::Clip*> clips (arr->getClips().begin(), arr->getClips().end());
        std::sort (clips.begin(), clips.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
        for (auto* c : clips)
        {
            auto o = obj();
            const double sb = ts.toBeats (c->getPosition().getStart()).inBeats();
            o.getDynamicObject()->setProperty ("name", c->getName());
            o.getDynamicObject()->setProperty ("s", sb);
            o.getDynamicObject()->setProperty ("e", ts.toBeats (c->getPosition().getEnd()).inBeats());
            o.getDynamicObject()->setProperty ("bar", (int) std::round (ts.toBarsAndBeats (c->getPosition().getStart()).getTotalBars()) + 1);
            o.getDynamicObject()->setProperty ("colour", "#" + c->getColour().toDisplayString (false));
            secs.add (o);
        }
    }
    d->setProperty ("sections", secs);

    juce::Array<juce::var> marks;
    for (const auto& m : Markers::get (edit))
    {
        auto o = obj();
        o.getDynamicObject()->setProperty ("name", m.name);
        o.getDynamicObject()->setProperty ("s", m.beat);
        o.getDynamicObject()->setProperty ("bar", (int) std::floor (ts.toBarsAndBeats (ts.toTime (te::BeatPosition::fromBeats (m.beat))).getTotalBars() + 1.0e-6) + 1);
        marks.add (o);
    }
    d->setProperty ("markers", marks);
    d->setProperty ("lengthBeats", ts.toBeats (te::TimePosition() + edit.getLength()).inBeats());
    d->setProperty ("lengthSec", edit.getLength().inSeconds());
    return shape;
}

void RemoteServer::buildState()
{
    auto state = obj();
    auto* so = state.getDynamicObject();
    auto* edit = engine.getEdit();
    const auto* song = library.find (engine.getOpenSongId());

    // Song list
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

    // ---- The slowly changing part ("core"): pushed only when it changes
    so->setProperty ("laptop", juce::SystemStats::getComputerName());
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
    so->setProperty ("recStartSec", engine.getRecordStartSeconds());

    if (song != nullptr)
    {
        auto s = obj();
        s.getDynamicObject()->setProperty ("id", song->id);
        s.getDynamicObject()->setProperty ("title", song->title);
        s.getDynamicObject()->setProperty ("key", song->key);
        s.getDynamicObject()->setProperty ("tempo", song->tempo);
        s.getDynamicObject()->setProperty ("timeSignature", song->timeSignature);
        so->setProperty ("song", s);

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

    double beat = 0.0, bpm = 120.0, nowMs = juce::Time::getMillisecondCounterHiRes();
    if (edit != nullptr)
    {
        auto& ts = edit->tempoSequence;
        const auto pos = edit->getTransport().getPosition();
        nowMs = juce::Time::getMillisecondCounterHiRes();
        beat = ts.toBeats (pos).inBeats();
        bpm = ts.getBpmAt (pos);       // follows tempo changes (1.27)
        const auto bb = ts.toBarsAndBeats (pos);
        const int bpb = juce::jmax (1, bb.numerator);

        auto shape = buildSongShape (*edit, song);
        // Sections and chords as the old remote expected them, too
        juce::Array<juce::var> secs;
        int current = -1;
        const auto* sl = shape.getProperty ("sections", {}).getArray();
        for (int i = 0; sl != nullptr && i < sl->size(); ++i)
        {
            const auto& sec = sl->getReference (i);
            if (beat >= (double) sec.getProperty ("s", 0.0) - 1.0e-6 && beat < (double) sec.getProperty ("e", 0.0) - 1.0e-6) current = i;
        }
        for (const auto& k : { "chords", "sections", "markers", "lengthBeats", "lengthSec" })
            so->setProperty (k, shape.getProperty (k, {}));
        so->setProperty ("section", current);

        const auto events = ChordTrack::getEvents (*edit);
        const int idx = ChordTrack::indexAt (events, beat);
        const auto* chordList = shape.getProperty ("chords", {}).getArray();
        if (idx >= 0 && chordList != nullptr && idx < chordList->size())
            so->setProperty ("chord", chordList->getReference (idx).getProperty ("n", {}));
        for (int i = 0; chordList != nullptr && i < chordList->size(); ++i)
        {
            const double cs = chordList->getReference (i).getProperty ("s", 0.0);
            if (cs > beat + 1.0e-6 && (idx < 0 || cs >= events[(size_t) idx].start + 1.0e-6))
            {
                so->setProperty ("nextChord", chordList->getReference (i).getProperty ("n", {}));
                so->setProperty ("beatsToNext", juce::roundToInt (std::ceil (cs - beat - 1.0e-6)));
                break;
            }
        }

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
            d->setProperty ("colour", "#" + t->getColour().toDisplayString (false));
            d->setProperty ("db", t->getVolumePlugin() != nullptr ? t->getVolumePlugin()->getVolumeDb() : 0.0f);
            d->setProperty ("pan", t->getVolumePlugin() != nullptr ? t->getVolumePlugin()->getPan() : 0.0f);
            d->setProperty ("mute", t->isMuted (false));
            d->setProperty ("solo", t->isSolo (false));
            d->setProperty ("armed", inst ? t == armedInstrument : engine.isAudioArmed (*t));
            tracks.add (o);
        }
        so->setProperty ("tracks", tracks);
        so->setProperty ("masterDb", edit->getMasterVolumePlugin() != nullptr ? edit->getMasterVolumePlugin()->getVolumeDb() : 0.0f);
        so->setProperty ("canUndo", edit->getUndoManager().canUndo());
        so->setProperty ("bpb", bpb);
        so->setProperty ("bpm", bpm);

        // Count-in length in beats (the phone counts it down itself)
        const int ci = engine.getCountIn();
        so->setProperty ("countInBeats", ci == 1 ? bpb : ci == 2 ? bpb * 2 : ci == 3 ? 1 : ci == 4 ? 2 : 0);

        // What you hear comes out of the speakers a little after the engine's position
        double latMs = 0.0;
        if (auto* dev = engine.getAudioDeviceManager().getCurrentAudioDevice())
            if (dev->getCurrentSampleRate() > 0)
                latMs = 1000.0 * (dev->getOutputLatencyInSamples() + dev->getCurrentBufferSizeSamples()) / dev->getCurrentSampleRate();
        so->setProperty ("latencyMs", latMs);

        const auto core = toJson (state);

        // ---- The timing part: the phone's clock runs from these
        so->setProperty ("t", nowMs);
        so->setProperty ("beatPos", beat);
        so->setProperty ("bar", bb.bars + 1);
        so->setProperty ("barStart", beat - bb.beats.inBeats());
        so->setProperty ("beat", (int) std::floor (bb.beats.inBeats() + 1.0e-6) + 1);
        so->setProperty ("beatsPerBar", bpb);
        so->setProperty ("seconds", pos.inSeconds());

        // Push when something changed, the position jumped, the count-in started, or once a second
        const bool playing = engine.isPlaying();
        const double predicted = lastBeat + (lastPlaying ? (nowMs - lastT) / 60000.0 * lastBpm : 0.0);
        const bool jumped = std::abs (predicted - beat) > (playing ? 0.06 : 0.001);
        const bool counting = engine.isInCountIn();
        if (counting && ! wasCountingIn) countInStartMs = nowMs;
        wasCountingIn = counting;
        so->setProperty ("countInStartT", countInStartMs);
        if (core != lastCore || jumped || nowMs - lastPushMs > 1000.0)
        {
            lastCore = core;
            lastPushMs = nowMs;
            lastBeat = beat; lastBpm = bpm; lastT = nowMs; lastPlaying = playing;
            const auto json = toJson (state);
            const juce::ScopedLock sl2 (lock);
            stateJson = json;
            ++stateSeq;
        }
        return;
    }

    so->setProperty ("t", nowMs);
    const auto json = toJson (state);
    if (json != lastCore)
    {
        lastCore = json;
        const juce::ScopedLock sl (lock);
        stateJson = json;
        ++stateSeq;
    }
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
            // 1.43: every request a phone makes, which website sent it, and the answer
            logBox.setMultiLine (true, false);
            logBox.setReadOnly (true);
            logBox.setScrollbarsShown (true);
            logBox.setFont (juce::Font (juce::FontOptions (12.0f)));
            logBox.setColour (juce::TextEditor::backgroundColourId, StudioColours::card);
            logBox.setColour (juce::TextEditor::textColourId, StudioColours::text);
            logBox.setColour (juce::TextEditor::outlineColourId, StudioColours::cardBorder);
            addAndMakeVisible (logBox);
            copyLog.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (server.logText()); copyLog.setButtonText ("Copied"); };
            clearLog.onClick = [this] { server.clearLog(); logBox.clear(); };
            addAndMakeVisible (copyLog);
            addAndMakeVisible (clearLog);
            onOff.onClick = [this]
            {
                if (server.isOn()) { server.stop(); StudioEngine::setSetting ("remoteOn", 0); }
                else if (! server.start()) problem = "Could not start: another program is using the network ports 8765-8775.";
                refresh();
            };
            newCode.setButtonText ("New code (phones must pair again)");
            newCode.onClick = [this] { server.newPairingCode(); refresh(); };
            addressBox.onChange = [this] { StudioEngine::setTextSetting ("remoteLastAddress", addressBox.getText()); makeQr(); repaint(); };
            installHelp.onClick = [this] { showInstallSteps(); };
            addAndMakeVisible (installHelp);
            refresh();
            startTimer (1000);
            setSize (1080, 470);
        }

        void refresh()
        {
            onOff.setButtonText (server.isOn() ? "Turn the phone remote off" : "Turn the phone remote on");
            const auto addresses = server.getAddresses();
            const auto chosen = addressBox.getText();
            addressBox.clear (juce::dontSendNotification);
            for (int i = 0; i < addresses.size(); ++i) addressBox.addItem (addresses[i], i + 1);
            int keep = addresses.indexOf (chosen);
            if (keep < 0 && server.isOn())
            {
                // 1.45: the installed app on the phone belongs to one address; keep last time's while the laptop has it
                juce::String from;
                const auto pick = RemoteServer::chooseAddress (addresses, StudioEngine::getTextSetting ("remoteLastAddress", {}), from);
                if (from.isNotEmpty() && pick.isNotEmpty() && changedFrom.isEmpty()) changedFrom = from;
                keep = addresses.indexOf (pick);
                if (pick.isNotEmpty()) StudioEngine::setTextSetting ("remoteLastAddress", pick);
            }
            addressBox.setSelectedItemIndex (keep >= 0 ? keep : 0, juce::dontSendNotification);
            addressBox.setVisible (server.isOn() && addresses.size() > 1);
            newCode.setVisible (server.isOn());
            installHelp.setVisible (server.isOn());
            resized();
            makeQr();
            repaint();
        }

        // 1.45: the steps to install the remote as an app on an Android phone (Chrome's "insecure origins" setting)
        static juce::String installSteps (const juce::String& address)
        {
            return "Chrome installs apps only from secure (https) addresses. The remote comes from this laptop over plain http, so tell Chrome on the phone to trust this one address:\n\n"
                   "1. In Chrome on the phone, open chrome://flags\n"
                   "2. Search \"Insecure origins treated as secure\".\n"
                   "3. In its box, type exactly:  " + address + "\n    (with http:// and the number after the colon). Choose Enabled.\n"
                   "4. Tap Relaunch. Chrome restarts.\n"
                   "5. Open the address (or scan the code), then Chrome's menu > Install app (or the page's \"Install the app\" button).\n\n"
                   "This is a Chrome developer setting. If the laptop's address changes, do the steps again with the new address and reinstall the app.\n"
                   "On a phone hotspot or a home router the laptop usually gets the same address each time; the router setting \"address reservation\" (or \"static DHCP\") makes it permanent.";
        }

        void showInstallSteps()
        {
            const auto address = addressBox.getText().isNotEmpty() ? server.urlFor (addressBox.getText(), false).trimCharactersAtEnd ("/") : juce::String ("http://<laptop address>:8765");
            auto* w = new juce::AlertWindow ("Install the Studio Remote on the phone", installSteps (address), juce::MessageBoxIconType::NoIcon, this);
            w->addButton ("Copy the address", 1);
            w->addButton ("Close", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([address] (int r)
            {
                if (r == 1) juce::SystemClipboard::copyTextToClipboard (address);
            }), true);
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
            const auto text = server.logText();
            if (text != shownLog)
            {
                shownLog = text;
                logBox.setText (text.isEmpty() ? juce::String ("Nothing yet. When a phone or Psalmist tries to connect, each request appears here (newest at the top).") : text, false);
                copyLog.setButtonText ("Copy");
            }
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
            {
                auto logArea = getLocalBounds().reduced (20, 16).removeFromRight (logWidth);
                g.setColour (text);
                g.setFont (studioFont (13.5f, true));
                g.drawText ("Connections", logArea.removeFromTop (26), juce::Justification::centredLeft);
                g.setColour (textDim);
                g.setFont (studioFont (11.5f));
                g.drawFittedText ("Each request from a phone or from Psalmist, the website it came from and the Studio's answer (200 = good, 204 = permission check, 401 = needs pairing). "
                                  "Nothing here when Psalmist tries? Then the phone's browser stopped it before it reached this laptop.",
                                  logArea.removeFromTop (44), juce::Justification::topLeft, 3);
            }
            r.removeFromRight (logWidth + 16);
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
            {
                // 1.45: the installed app belongs to one address: say plainly when it changed
                juce::String warn;
                if (server.getPort() != 8765) warn << "The address changed because port 8765 was busy (now " << server.getPort() << ").\n";
                if (changedFrom.isNotEmpty() && changedFrom != addressBox.getText())
                    warn << "The laptop's address changed from " << changedFrom << " to " << addressBox.getText()
                         << ". The Studio Remote app on your phone needs the new address: redo the install steps.";
                if (warn.isNotEmpty())
                {
                    left.removeFromTop (8);
                    g.setColour (juce::Colour (0xffe07a4f));
                    g.setFont (studioFont (12.0f, true));
                    g.drawFittedText (warn.trim(), left.removeFromTop (100), juce::Justification::topLeft, 7, 1.0f);
                }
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
            r.removeFromTop (34);   // "Install on the phone..." button
            const auto seen = server.secondsSincePhoneSeen();
            g.setColour (seen >= 0.0 && seen < 5.0 ? juce::Colour (0xff5fc77a) : textDim);
            g.setFont (studioFont (13.0f, true));
            g.drawText (seen >= 0.0 && seen < 5.0 ? juce::String ("Phone connected") : server.numPairedPhones() > 0 ? juce::String ("Phone paired, not connected right now") : juce::String ("No phone connected yet"),
                        r.removeFromTop (22), juce::Justification::centredLeft);
        }

        void resized() override
        {
            {
                auto logArea = getLocalBounds().reduced (20, 16).removeFromRight (logWidth);
                logArea.removeFromTop (26 + 46);
                auto buttons = logArea.removeFromBottom (30);
                clearLog.setBounds (buttons.removeFromRight (80));
                buttons.removeFromRight (8);
                copyLog.setBounds (buttons.removeFromRight (80));
                logArea.removeFromBottom (8);
                logBox.setBounds (logArea);
            }
            auto r = getLocalBounds().reduced (20, 16);
            r.removeFromTop (34);
            onOff.setBounds (r.removeFromTop (34).removeFromLeft (260));
            newCode.setBounds (getLocalBounds().reduced (20, 16).removeFromBottom (30).removeFromLeft (260));
            auto right = getLocalBounds().reduced (20, 16);
            right.removeFromTop (76);
            right.removeFromLeft (246);
            right.removeFromTop (22 + 62 + 24 + 20 + 40);
            addressBox.setBounds (right.withHeight (28).withWidth (220));
            if (addressBox.isVisible()) right.removeFromTop (34);
            installHelp.setBounds (right.removeFromTop (30).withWidth (220));
        }

        static constexpr int logWidth = 420;
        juce::TextEditor logBox;
        juce::TextButton copyLog { "Copy" }, clearLog { "Clear" };
        juce::String shownLog { "-" };
        RemoteServer& server;
        juce::TextButton onOff, newCode;
        juce::ComboBox addressBox;
        juce::String problem;
        // the address change stays shown for this whole session, not only the first time the window opens
        static juce::String& changedFromStore() { static juce::String s; return s; }
        juce::String& changedFrom = changedFromStore();
        juce::TextButton installHelp { "Install on the phone..." };
        std::vector<std::vector<bool>> qr;
    };
}

//==============================================================================
//  The Connections log (1.43)
//==============================================================================
int RemoteServer::logRequest (const juce::String& from, const juce::String& method, const juce::String& route, const juce::String& origin,
                              const juce::String& browser, const juce::String& note)
{
    const juce::ScopedLock sl (logLock);
    LogEntry e;
    e.id = ++logCounter;
    e.when = juce::Time::getCurrentTime();
    e.from = from; e.method = method; e.route = route; e.origin = origin; e.browser = browser; e.note = note;
    requestLog.push_back (e);
    // Repeated polling of the state is kept to one line, so the other requests stay visible
    if (requestLog.size() >= 2)
    {
        auto& a = requestLog[requestLog.size() - 2];
        auto& b = requestLog.back();
        if (a.route == b.route && a.method == b.method && a.origin == b.origin && a.from == b.from && route.startsWith ("/api/state"))
        {
            a.when = b.when; a.id = b.id; a.status = 0;
            requestLog.pop_back();
        }
    }
    while (requestLog.size() > 60) requestLog.erase (requestLog.begin());
    return e.id;
}

void RemoteServer::logResult (int id, int status)
{
    if (id <= 0) return;
    const juce::ScopedLock sl (logLock);
    for (auto it = requestLog.rbegin(); it != requestLog.rend(); ++it)
        if (it->id == id) { it->status = status; break; }
}

std::vector<RemoteServer::LogEntry> RemoteServer::getLog() const
{
    const juce::ScopedLock sl (logLock);
    return requestLog;
}

void RemoteServer::clearLog()
{
    const juce::ScopedLock sl (logLock);
    requestLog.clear();
}

juce::String RemoteServer::logText() const
{
    juce::StringArray lines;
    const auto log = getLog();
    for (auto it = log.rbegin(); it != log.rend(); ++it)
    {
        // Two short lines: what was asked and the answer; then who asked
        juce::String l;
        l << it->when.formatted ("%H:%M:%S") << "  " << it->method << " " << it->route
          << "  ->  " << (it->status > 0 ? juce::String (it->status) : juce::String ("..."))
          << "\n          from " << (it->origin.isNotEmpty() ? it->origin : juce::String ("the Studio's own page"))
          << (it->browser.isNotEmpty() ? ", " + it->browser : juce::String())
          << ", " << it->from
          << (it->note.isNotEmpty() ? " [" + it->note + "]" : juce::String());
        lines.add (l);
    }
    return lines.joinIntoString ("\n");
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
