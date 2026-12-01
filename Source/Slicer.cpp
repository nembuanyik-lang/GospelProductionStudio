#include "Slicer.h"
#include "StudioEngine.h"
#include "SamplerPlugin.h"
#include "MySounds.h"

namespace Slicer
{
    std::vector<double> findHits (const juce::AudioBuffer<float>& b, double sr, int maxSlices)
    {
        // Energy in 10 ms frames; a hit is a jump of 6 dB or more above the recent level, above -40 dB,
        // at least 90 ms after the last one
        const int hop = juce::jmax (1, (int) (sr * 0.005)), win = hop * 2;
        std::vector<float> db;
        for (int s = 0; s + win <= b.getNumSamples(); s += hop)
        {
            double sum = 0.0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const auto* d = b.getReadPointer (ch, s);
                for (int i = 0; i < win; ++i) sum += (double) d[i] * d[i];
            }
            const auto rms = std::sqrt (sum / (double) (win * juce::jmax (1, b.getNumChannels())));
            db.push_back ((float) juce::Decibels::gainToDecibels (rms, -100.0));
        }
        std::vector<double> out { 0.0 };
        const int recent = 10, gapFrames = (int) std::ceil (0.09 / (hop / sr));
        int last = -gapFrames;
        for (int i = 1; i < (int) db.size() && (int) out.size() < maxSlices; ++i)
        {
            float before = -100.0f;
            for (int k = juce::jmax (0, i - recent); k < i; ++k) before = juce::jmax (before, db[(size_t) k]);
            if (db[(size_t) i] > -40.0f && db[(size_t) i] - before >= 6.0f && i - last >= gapFrames)
            {
                // The window ends where the sound rose; start a few ms early to keep the attack
                const double t = juce::jmax (0.0, (i * hop + win - hop) / sr - 0.003);
                if (t > 0.05) out.push_back (t);
                last = i;
            }
        }
        return out;
    }

    std::vector<double> evenly (double length, double step, int maxSlices)
    {
        std::vector<double> out;
        if (step <= 0.0) return { 0.0 };
        for (double t = 0.0; t < length - step * 0.25 && (int) out.size() < maxSlices; t += step)
            out.push_back (t);
        return out;
    }

    juce::String chop (StudioEngine& engine, te::WaveAudioClip& clip, Mode mode)
    {
        if (engine.getEdit() == nullptr) return {};
        return chop (*engine.getEdit(), clip, mode, [&engine] (const juce::String& name, te::Track* after)
        {
            return engine.addTrack (true, name, juce::Colour (0xffc77dff), after, "mysounds");
        });
    }

    juce::String chop (te::Edit& editRef, te::WaveAudioClip& clip, Mode mode, TrackMaker makeTrack)
    {
        auto* edit = &editRef;
        if (clip.getAutoTempo() || clip.getWarpTime() || clip.getIsReversed() || std::abs (clip.getSpeedRatio() - 1.0) > 1.0e-6)
            return "This clip is stretched to follow the song's tempo (or reversed). The slicer works on a recording at its own speed: "
                   "right-click it, Loop, click \"Follows the song's tempo\" to stop that, then try again.";

        // The audio the clip plays
        auto file = clip.getOriginalFile();
        if (! file.existsAsFile() && edit->editFileRetriever)
        {
            // A path kept relative to the song file
            const auto src = clip.state.getProperty (te::IDs::source).toString();
            if (src.isNotEmpty() && ! juce::File::isAbsolutePath (src))
            {
                const auto editFile = edit->editFileRetriever();
                for (auto f : { editFile.getSiblingFile (src), editFile.getChildFile (src) })      // written either way
                    if (f.existsAsFile()) { file = f; break; }
            }
        }
        std::unique_ptr<juce::AudioFormatReader> reader (MySounds::formats().createReaderFor (file));
        if (reader == nullptr) return "The recording could not be read.";
        const double sr = reader->sampleRate;
        const auto pos = clip.getPosition();
        const auto from = (juce::int64) (pos.getOffset().inSeconds() * sr);
        const auto count = (int) juce::jmin ((juce::int64) (pos.getLength().inSeconds() * sr), reader->lengthInSamples - from);
        if (count < (int) (sr * 0.05)) return "The clip is too short to slice.";
        juce::AudioBuffer<float> audio ((int) juce::jmax (1u, reader->numChannels), count);
        reader->read (&audio, 0, count, from, true, true);
        const double length = count / sr;

        // Where to cut
        std::vector<double> cuts;
        const auto startBeat = edit->tempoSequence.toBeats (pos.getStart()).inBeats();
        auto secondsPerBeat = [&] { return 60.0 / edit->tempoSequence.getTempoAt (pos.getStart()).getBpm(); };
        int bpb = 4;
        if (auto* sig = edit->tempoSequence.getTimeSig (0)) bpb = sig->numerator;
        switch (mode)
        {
            case Mode::hits:      cuts = findHits (audio, sr); break;
            case Mode::beats:     cuts = evenly (length, secondsPerBeat()); break;
            case Mode::halfBeats: cuts = evenly (length, secondsPerBeat() / 2.0); break;
            case Mode::bars:      cuts = evenly (length, secondsPerBeat() * bpb); break;
        }
        if (cuts.size() < 2)
            return mode == Mode::hits ? "No clear hits were found in this clip. Try \"Every beat\" or \"Every half beat\"."
                                      : "The clip is shorter than one piece. Try a smaller piece size.";

        // Write the pieces into the song (Sounds/Slices <name>/), with tiny fades so they do not click
        const auto songFolder = edit->editFileRetriever ? edit->editFileRetriever().getParentDirectory() : juce::File::getSpecialLocation (juce::File::tempDirectory);
        const auto baseName = juce::File::createLegalFileName (clip.getName().isNotEmpty() ? clip.getName() : file.getFileNameWithoutExtension());
        auto folder = songFolder.getChildFile ("Sounds").getNonexistentChildFile ("Slices " + baseName, {}, false);
        folder.createDirectory();
        juce::WavAudioFormat wav;
        std::vector<juce::File> pieces;
        for (size_t i = 0; i < cuts.size(); ++i)
        {
            const int s0 = (int) (cuts[i] * sr);
            const int s1 = i + 1 < cuts.size() ? (int) (cuts[i + 1] * sr) : count;
            const int n = s1 - s0;
            if (n <= 0) continue;
            juce::AudioBuffer<float> piece (audio.getNumChannels(), n);
            for (int ch = 0; ch < audio.getNumChannels(); ++ch) piece.copyFrom (ch, 0, audio, ch, s0, n);
            const int fadeIn = juce::jmin (n / 4, (int) (sr * 0.002)), fadeOut = juce::jmin (n / 4, (int) (sr * 0.01));
            if (fadeIn > 0) piece.applyGainRamp (0, fadeIn, 0.0f, 1.0f);
            if (fadeOut > 0) piece.applyGainRamp (n - fadeOut, fadeOut, 1.0f, 0.0f);
            auto f = folder.getChildFile ("Slice " + juce::String (pieces.size() + 1).paddedLeft ('0', 2) + ".wav");
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            if (os == nullptr) continue;
            if (auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (piece.getNumChannels()).withBitsPerSample (24)))
                writer->writeFromAudioSampleBuffer (piece, 0, n);
            pieces.push_back (f);
        }
        if (pieces.empty()) return "The pieces could not be written.";

        // A new track that plays them, one piece per key from C3 up (all keys, black ones too)
        auto* source = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        auto* track = makeTrack ? makeTrack ("Slices: " + baseName, source) : nullptr;
        if (track == nullptr) return "A track for the pieces could not be made.";
        SamplerPlugin* sampler = nullptr;
        for (auto* p : track->pluginList.getPlugins()) if (auto* s = dynamic_cast<SamplerPlugin*> (p)) sampler = s;
        if (sampler == nullptr) return "The track has no sampler for the pieces.";
        auto* um = &edit->getUndoManager();
        auto slots = MySounds::slotsTree (sampler->state);
        const int firstKey = 48;
        for (size_t i = 0; i < pieces.size(); ++i)
        {
            auto slot = MySounds::add (sampler->state, pieces[i], um);
            slot.setProperty ("key", juce::jmin (127, firstKey + (int) i), um);
        }
        juce::ignoreUnused (slots);

        // A MIDI clip that plays the pieces in order, at the clip's place
        auto midi = track->insertMIDIClip ("Slices", te::TimeRange (pos.getStart(), pos.getEnd()), nullptr);
        if (midi != nullptr)
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                const double t0 = cuts[i], t1 = i + 1 < cuts.size() ? cuts[i + 1] : length;
                const auto b0 = edit->tempoSequence.toBeats (pos.getStart() + te::TimeDuration::fromSeconds (t0)).inBeats() - startBeat;
                const auto b1 = edit->tempoSequence.toBeats (pos.getStart() + te::TimeDuration::fromSeconds (t1)).inBeats() - startBeat;
                midi->getSequence().addNote (juce::jmin (127, firstKey + (int) i), te::BeatPosition::fromBeats (b0),
                                             te::BeatDuration::fromBeats (juce::jmax (0.05, b1 - b0 - 0.01)), 100, 0, um);
            }
        clip.setMuted (true);

        const int n = (int) pieces.size();
        return juce::String (n) + " pieces on the keys " + MySounds::keyName (firstKey) + " to " + MySounds::keyName (juce::jmin (127, firstKey + n - 1))
               + ", on a new track \"" + track->getName() + "\". Its clip plays them in order, so it sounds the same: open it in the piano roll "
               + "and move, repeat or delete notes to make new patterns. The original clip is muted (M on the clip's menu brings it back).";
    }

    void addClipMenu (juce::PopupMenu& menu, int id)
    {
        juce::PopupMenu sub;
        sub.addItem (id + 0, "Where the hits are (drums, claps, words)");
        sub.addItem (id + 1, "Every beat");
        sub.addItem (id + 2, "Every half beat");
        sub.addItem (id + 3, "Every bar");
        menu.addSubMenu ("Slice it onto the keys (slicer)", sub);
    }

    juce::String handleClipMenu (int item, int id, StudioEngine& engine, te::WaveAudioClip& clip)
    {
        if (auto* edit = engine.getEdit()) edit->getUndoManager().beginNewTransaction ("Slicer");
        return chop (engine, clip, (Mode) juce::jlimit (0, 3, item - id));
    }
}
