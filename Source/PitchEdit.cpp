#include "PitchEdit.h"
#include "Denoise.h"
#include "AudioEdit.h"
#include "WavFiles.h"
#include "Flex.h"
#include <tracktion_engine/3rd_party/signalsmith-stretch/signalsmith-stretch.h>

namespace PitchEdit
{
    //==========================================================================
    Analysis analyse (const juce::AudioBuffer<float>& source, double sr)
    {
        Analysis a;
        a.sampleRate = sr;
        a.seconds = source.getNumSamples() / juce::jmax (1.0, sr);
        juce::AudioBuffer<float> b (source);
        Denoise::process (b, sr, 0.7f);                 // a fan or hiss confuses the pitch finder
        a.melody = Harmony::findMelody (b, sr);
        for (auto& n : a.melody.notes)
        {
            Note note;
            note.start = n.start;
            note.end = n.end;
            note.sung = n.sung;
            note.target = n.sung;
            a.notes.push_back (note);
        }
        return a;
    }

    float pitchAt (const Analysis& a, double t)
    {
        const auto& m = a.melody;
        if (m.pitch.empty() || m.frameSec <= 0.0)
            return 0.0f;
        const auto pos = (t - m.firstFrameSec) / m.frameSec;
        const int i = (int) std::floor (pos);
        if (i < 0 || i + 1 >= (int) m.pitch.size())
            return 0.0f;
        const auto p0 = m.pitch[(size_t) i], p1 = m.pitch[(size_t) i + 1];
        if (p0 <= 0.0f || p1 <= 0.0f)
            return p0 > 0.0f ? p0 : p1;
        const auto f = (float) (pos - i);
        return p0 + (p1 - p0) * f;
    }

    int nearestInKey (float sung, const Theory::Key& key, bool blueNotes)
    {
        std::array<bool, 12> allowed {};
        const int major[] = { 0, 2, 4, 5, 7, 9, 11 };
        const int natMinor[] = { 0, 2, 3, 5, 7, 8, 10 };
        for (auto s : key.minor ? natMinor : major)
            allowed[(size_t) ((key.tonic + s) % 12)] = true;
        if (blueNotes)
        {
            if (key.minor) { allowed[(size_t) ((key.tonic + 6) % 12)] = true;  allowed[(size_t) ((key.tonic + 11) % 12)] = true; }
            else           { allowed[(size_t) ((key.tonic + 3) % 12)] = true;  allowed[(size_t) ((key.tonic + 10) % 12)] = true; }
        }
        int best = juce::roundToInt (sung);
        float bestDistance = 1.0e9f;
        for (int n = (int) std::floor (sung) - 2; n <= (int) std::ceil (sung) + 2; ++n)
            if (allowed[(size_t) (((n % 12) + 12) % 12)] && std::abs ((float) n - sung) < bestDistance)
            {
                bestDistance = std::abs ((float) n - sung);
                best = n;
            }
        return best;
    }

    void correct (Note& n, const Theory::Key& key, bool blueNotes, float strength)
    {
        const auto to = (float) nearestInKey (n.sung, key, blueNotes);
        n.target = n.sung + (to - n.sung) * juce::jlimit (0.0f, 1.0f, strength);
    }

    //==========================================================================
    float shiftAt (const Analysis& a, const std::vector<Note>& notes, double t)
    {
        // Inside a note: how far it moves, and the straightening of its drift and vibrato
        const Note* in = nullptr;
        const Note* near = nullptr;
        double nearDistance = 0.12;                    // the moments just around a note move with it
        for (auto& n : notes)
        {
            if (t >= n.start && t < n.end) { in = &n; break; }
            const auto d = t < n.start ? n.start - t : t - n.end;
            if (d < nearDistance) { nearDistance = d; near = &n; }
        }
        if (in == nullptr)
            return near != nullptr ? near->target - near->sung : 0.0f;

        auto shift = in->target - in->sung;
        if (in->straighten > 0.0f)
        {
            const auto p = pitchAt (a, t);
            if (p > 0.0f)
            {
                // The way in and out of the note (a slide, a scoop) stays as sung
                const auto edge = juce::jmin (t - in->start, in->end - t);
                const auto fade = (float) juce::jlimit (0.0, 1.0, (edge - 0.02) / 0.06);
                shift -= (p - in->sung) * in->straighten * fade;
            }
        }
        return shift;
    }

    bool render (const juce::AudioBuffer<float>& in, double sr, const Analysis& a, const std::vector<Note>& notes,
                 juce::AudioBuffer<float>& out, const std::function<bool (float)>& progress)
    {
        const int n = in.getNumSamples();
        const int channels = juce::jlimit (1, 2, in.getNumChannels());
        out.makeCopyOf (in);                           // every untouched moment stays exactly as sung
        if (n == 0 || sr <= 0.0)
            return true;

        // The movement, every 128 samples, smoothed both ways (glides of about 15 ms into and out of a change)
        constexpr int step = 128;
        const int steps = n / step + 2;
        std::vector<float> shift ((size_t) steps, 0.0f), wet ((size_t) steps, 0.0f);
        for (int s = 0; s < steps; ++s)
        {
            const auto v = shiftAt (a, notes, (s * step + step / 2) / sr);
            shift[(size_t) s] = v;
            wet[(size_t) s] = std::abs (v) > 0.005f ? 1.0f : 0.0f;
        }
        auto smoothBothWays = [&] (std::vector<float>& v, double seconds)
        {
            const auto k = (float) std::exp (-step / (seconds * sr));
            for (int s = 1; s < steps; ++s)          v[(size_t) s] = k * v[(size_t) s - 1] + (1.0f - k) * v[(size_t) s];
            for (int s = steps - 2; s >= 0; --s)     v[(size_t) s] = k * v[(size_t) s + 1] + (1.0f - k) * v[(size_t) s];
        };
        // The crossfade to the processed sound is wider than the glide, so the glide is always heard processed
        auto wetRaw = wet;
        for (int s = 0; s < steps; ++s)
            if (wetRaw[(size_t) s] > 0.0f)
                for (int j = juce::jmax (0, s - 12); j <= juce::jmin (steps - 1, s + 12); ++j) wet[(size_t) j] = 1.0f;
        smoothBothWays (shift, 0.012);
        smoothBothWays (wet, 0.010);

        // The parts that change, each processed on its own (with a little sound before it to settle)
        struct Region { int from, to; };
        std::vector<Region> regions;
        for (int s = 0; s < steps; ++s)
        {
            if (wet[(size_t) s] < 0.0005f) continue;
            int e = s;
            while (e + 1 < steps && wet[(size_t) e + 1] >= 0.0005f) ++e;
            const int from = juce::jmax (0, s * step), to = juce::jmin (n, (e + 1) * step);
            if (! regions.empty() && from - regions.back().to < (int) (0.3 * sr))
                regions.back().to = to;                // close together: one piece
            else if (to > from)
                regions.push_back ({ from, to });
            s = e;
        }
        if (regions.empty())
            return true;

        long total = 0, done = 0;
        for (auto& r : regions) total += r.to - r.from;

        signalsmith::stretch::SignalsmithStretch<float> stretch (4242L);
        stretch.configure (channels, (int) std::lround (sr * 0.05), (int) std::lround (sr * 0.0125));
        const int inLat = stretch.inputLatency();
        const int lat = inLat + stretch.outputLatency();
        const int settle = (int) (0.12 * sr);

        // The singer's own pitch near a moment (helps the voice colour stay put)
        auto sungNear = [&notes] (double t)
        {
            float best = 0.0f;
            double d = 1.0e9;
            for (auto& nt : notes)
            {
                const auto dist = t < nt.start ? nt.start - t : (t > nt.end ? t - nt.end : 0.0);
                if (dist < d) { d = dist; best = nt.sung; }
            }
            return best > 0.0f ? best : 57.0f;
        };

        for (auto& r : regions)
        {
            const int from = juce::jmax (0, r.from - settle);
            const int len = r.to - from;
            const int padded = len + lat;
            juce::AudioBuffer<float> src (channels, padded), dst (channels, padded);
            src.clear();
            dst.clear();
            for (int c = 0; c < channels; ++c)
                src.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), from, len);

            stretch.reset();
            stretch.setFormantFactor (1.0f, true);     // the voice keeps its own colour
            for (int pos = 0; pos < padded; pos += step)
            {
                const int l = juce::jmin (step, padded - pos);
                const int at = from + pos + l / 2 - inLat;           // the input moment this block is about
                const int si = juce::jlimit (0, steps - 1, at / step);
                stretch.setTransposeSemitones (shift[(size_t) si]);
                stretch.setFormantBase ((float) (440.0 * std::pow (2.0, (sungNear (at / sr) - 69.0) / 12.0) / sr));
                const float* ip[2] = { src.getReadPointer (0, pos), src.getReadPointer (channels > 1 ? 1 : 0, pos) };
                float* op[2] = { dst.getWritePointer (0, pos), dst.getWritePointer (channels > 1 ? 1 : 0, pos) };
                stretch.process (ip, l, op, l);
            }

            // Crossfade the processed sound in where the voice moves
            for (int i = r.from; i < r.to; ++i)
            {
                const auto w = wet[(size_t) juce::jlimit (0, steps - 1, i / step)];
                if (w <= 0.0f) continue;
                const int pi = i - from + lat;
                for (int c = 0; c < out.getNumChannels(); ++c)
                {
                    const auto dry = in.getSample (c, i);
                    const auto moved = dst.getSample (juce::jmin (c, channels - 1), pi);
                    out.setSample (c, i, dry + w * (moved - dry));
                }
            }
            done += r.to - r.from;
            if (progress && ! progress ((float) done / (float) juce::jmax (1L, total)))
                return false;
        }
        return true;
    }

    //==========================================================================
    namespace
    {
        const juce::Identifier srcId ("gpsPitchSource"), notesId ("gpsPitchNotes");
    }

    bool isEdited (const te::WaveAudioClip& clip)        { return clip.state.hasProperty (srcId); }

    juce::File recordingAsSung (te::WaveAudioClip& clip)
    {
        if (isEdited (clip))
            return juce::File (clip.state[srcId].toString());
        if (Flex::isEdited (clip))                      // 1.36: the notes before the timing was moved
            return Flex::recordingAsPlayed (clip);
        auto f = clip.getOriginalFile();
        if (! f.existsAsFile() && clip.edit.editFileRetriever)
        {
            const auto src = clip.state.getProperty (te::IDs::source).toString();
            const auto editFile = clip.edit.editFileRetriever();
            if (src.isNotEmpty() && ! juce::File::isAbsolutePath (src))
                for (auto g : { editFile.getSiblingFile (src), editFile.getChildFile (src) })
                    if (g.existsAsFile()) return g;
        }
        return f;
    }

    std::vector<Note> savedNotes (const te::WaveAudioClip& clip)
    {
        std::vector<Note> result;
        const auto json = juce::JSON::parse (clip.state[notesId].toString());
        if (auto* arr = json.getArray())
            for (auto& v : *arr)
            {
                Note n;
                n.start = (double) v.getProperty ("s", 0.0);
                n.end = (double) v.getProperty ("e", 0.0);
                n.sung = (float) (double) v.getProperty ("p", 0.0);
                n.target = (float) (double) v.getProperty ("t", 0.0);
                n.straighten = (float) (double) v.getProperty ("st", 0.0);
                if (n.end > n.start) result.push_back (n);
            }
        return result;
    }

    bool use (te::WaveAudioClip& clip, const juce::AudioBuffer<float>& rendered, double sr,
              const std::vector<Note>& notes, juce::String& report)
    {
        const auto source = recordingAsSung (clip);
        if (! source.existsAsFile()) { report = "The recording of this clip could not be found."; return false; }

        // Only the notes that changed are kept with the clip
        juce::Array<juce::var> list;
        for (auto& n : notes)
            if (n.isChanged())
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("s", n.start);
                o->setProperty ("e", n.end);
                o->setProperty ("p", n.sung);
                o->setProperty ("t", n.target);
                o->setProperty ("st", n.straighten);
                list.add (juce::var (o));
            }
        auto* um = &clip.edit.getUndoManager();
        if (list.isEmpty())
        {
            restore (clip);
            report = "Every note is as sung.";
            return true;
        }

        // A new file each time (the one playing may still be open)
        const auto folder = source.getParentDirectory().getChildFile ("Pitch");
        folder.createDirectory();
        juce::File dest;
        for (int i = 1; i < 10000; ++i)
        {
            dest = folder.getChildFile (source.getFileNameWithoutExtension() + " - notes " + juce::String (i) + ".wav");
            if (! dest.exists()) break;
        }
        auto tmp = dest.withFileExtension (".part");
        tmp.deleteFile();
        {
            std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (tmp, sr, rendered.getNumChannels(), 24).release());
            if (w == nullptr || ! w->writeFromAudioSampleBuffer (rendered, 0, rendered.getNumSamples()))
            {
                tmp.deleteFile();
                report = "The corrected recording could not be written (is the disk full?).";
                return false;
            }
        }
        if (! tmp.moveFileTo (dest)) { report = "The corrected recording could not be saved."; return false; }

        const auto flexed = Flex::isEdited (clip);
        const auto previous = isEdited (clip) ? (flexed ? Flex::recordingAsPlayed (clip) : clip.getOriginalFile()) : juce::File();
        const auto oldHeard = clip.getOriginalFile();
        clip.state.setProperty (srcId, source.getFullPathName(), um);
        clip.state.setProperty (notesId, juce::JSON::toString (juce::var (list), true), um);
        clip.getSourceFileReference().setToFile (dest, te::SourceFileReference::PathStyle::chooseBest, false);
        if (flexed)
        {
            // 1.36: the timing moved with Flex Time is put back on the corrected notes
            juce::String flexReport;
            Flex::reapply (clip, dest, flexReport);
            if (oldHeard != clip.getOriginalFile() && oldHeard.getParentDirectory().getFileName() == "Flex")
                oldHeard.deleteFile();
        }
        AudioEdit::prepare (clip);
        // The file made last time is not used any more (if it is still open, it stays: no harm)
        if (previous.existsAsFile() && previous != source && previous != dest && previous.getParentDirectory() == folder)
            previous.deleteFile();

        report = juce::String (list.size()) + (list.size() == 1 ? " note changed." : " notes changed.");
        return true;
    }

    void restore (te::WaveAudioClip& clip)
    {
        if (! isEdited (clip)) return;
        const juce::File source (clip.state[srcId].toString());
        auto* um = &clip.edit.getUndoManager();
        clip.state.removeProperty (srcId, um);
        clip.state.removeProperty (notesId, um);
        if (source.existsAsFile())
        {
            clip.getSourceFileReference().setToFile (source, te::SourceFileReference::PathStyle::chooseBest, false);
            if (Flex::isEdited (clip))
            {
                juce::String flexReport;                // the moved timing stays, on the notes as sung
                Flex::reapply (clip, source, flexReport);
            }
        }
    }

    void forget (te::WaveAudioClip& clip)
    {
        auto* um = &clip.edit.getUndoManager();
        clip.state.removeProperty (srcId, um);
        clip.state.removeProperty (notesId, um);
    }
}
