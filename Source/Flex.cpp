#include "Flex.h"
#include "AudioEdit.h"
#include "WavFiles.h"
#include <tracktion_engine/3rd_party/signalsmith-stretch/signalsmith-stretch.h>

namespace Flex
{
    //==========================================================================
    std::vector<double> findOnsets (const juce::AudioBuffer<float>& in, double sr)
    {
        std::vector<double> onsets;
        const int n = in.getNumSamples();
        if (n < 2048 || sr <= 0.0)
            return onsets;

        // Mono
        std::vector<float> mono ((size_t) n, 0.0f);
        const int chans = in.getNumChannels();
        for (int c = 0; c < chans; ++c)
            for (int i = 0; i < n; ++i) mono[(size_t) i] += in.getSample (c, i) / (float) chans;

        // How much new sound arrives in each short step (spectral flux on a log scale)
        constexpr int order = 10, size = 1 << order, hop = 256;
        juce::dsp::FFT fft (order);
        std::vector<float> window ((size_t) size), buf ((size_t) size * 2), prev ((size_t) size / 2 + 1, 0.0f);
        for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) size);
        const int frames = (n - size) / hop + 1;
        std::vector<float> flux ((size_t) frames, 0.0f), level ((size_t) frames, 0.0f);
        for (int f = 0; f < frames; ++f)
        {
            const int start = f * hop;
            float energy = 0.0f;
            for (int i = 0; i < size; ++i)
            {
                const auto x = mono[(size_t) (start + i)];
                buf[(size_t) i] = x * window[(size_t) i];
                energy += x * x;
            }
            std::fill (buf.begin() + size, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            float sum = 0.0f;
            for (int k = 1; k <= size / 2; ++k)
            {
                const auto m = std::log1p (100.0f * buf[(size_t) k]);
                sum += juce::jmax (0.0f, m - prev[(size_t) k]);
                prev[(size_t) k] = m;
            }
            flux[(size_t) f] = sum;
            level[(size_t) f] = 10.0f * std::log10 (energy / size + 1.0e-12f);
        }

        // How strong a real note start is in this recording: the loud end of the flux peaks
        float strong = 0.0f;
        {
            std::vector<float> peaksOnly;
            for (int f = 1; f + 1 < frames; ++f)
                if (flux[(size_t) f] >= flux[(size_t) f - 1] && flux[(size_t) f] >= flux[(size_t) f + 1]) peaksOnly.push_back (flux[(size_t) f]);
            if (! peaksOnly.empty())
            {
                std::sort (peaksOnly.begin(), peaksOnly.end());
                strong = peaksOnly[(size_t) ((peaksOnly.size() - 1) * 98 / 100)];
            }
        }
        const auto floor = strong * 0.08f;          // small wobbles inside a note are far weaker than a new note

        // Peaks clearly above their surroundings, at least 70 ms apart, not in silence
        const int minGap = juce::jmax (1, (int) std::lround (0.07 * sr / hop));
        const int span = 8;
        int last = -minGap;
        for (int f = 1; f + 1 < frames; ++f)
        {
            if (flux[(size_t) f] < flux[(size_t) f - 1] || flux[(size_t) f] < flux[(size_t) f + 1]) continue;
            std::vector<float> around;
            for (int k = juce::jmax (0, f - span); k <= juce::jmin (frames - 1, f + span); ++k) around.push_back (flux[(size_t) k]);
            std::nth_element (around.begin(), around.begin() + (long) around.size() / 2, around.end());
            float mean = 0.0f;
            for (auto v : around) mean += v;
            mean /= (float) around.size();
            const auto threshold = around[around.size() / 2] * 1.4f + mean * 0.35f + 1.0f;
            const auto loudAfter = level[(size_t) juce::jmin (frames - 1, f + 2)];
            const auto loudBefore = level[(size_t) juce::jmax (0, f - 3)];
            if (flux[(size_t) f] < juce::jmax (threshold, floor) || loudAfter < -50.0f) continue;
            if (loudAfter < loudBefore + 1.5f) continue;        // the sound must get louder (not a note ending)
            if (f - last < minGap)
            {
                if (! onsets.empty() && flux[(size_t) f] > flux[(size_t) last])
                    onsets.pop_back();          // a stronger start close by wins
                else
                    continue;
            }

            // Exactly where: the sound rising past a quarter of its next peak, near the frame
            const int from = juce::jmax (0, f * hop - hop), to = juce::jmin (n - 1, f * hop + size);
            float peak = 0.0f;
            for (int i = from; i < to; ++i) peak = juce::jmax (peak, std::abs (mono[(size_t) i]));
            // The quiet level just before
            float before = 0.0f;
            for (int i = juce::jmax (0, from - hop); i < from; ++i) before = juce::jmax (before, std::abs (mono[(size_t) i]));
            const auto rise = before + (peak - before) * 0.25f;
            int at = from;
            for (int i = from; i < to; ++i)
                if (std::abs (mono[(size_t) i]) >= rise) { at = i; break; }
            const auto t = juce::jmax (0.0, at / sr - 0.002);       // a hair before the attack
            if (! onsets.empty() && t - onsets.back() < 0.05) continue;
            onsets.push_back (t);
            last = f;
        }
        return onsets;
    }

    std::vector<Marker> markersFor (const std::vector<double>& onsets)
    {
        std::vector<Marker> m;
        for (auto t : onsets) m.push_back ({ t, t });
        return m;
    }

    juce::Range<double> allowedRange (const std::vector<Marker>& m, int i, double seconds)
    {
        constexpr double gap = 0.015;
        const auto lo = i > 0 ? m[(size_t) i - 1].target + gap : gap;
        const auto hi = i + 1 < (int) m.size() ? m[(size_t) i + 1].target - gap : seconds - gap;
        return { lo, juce::jmax (lo, hi) };
    }

    void lineUp (std::vector<Marker>& m, const std::vector<int>& which, const std::function<double (double)>& nearestGrid,
                 float strength, double seconds)
    {
        auto sorted = which;
        std::sort (sorted.begin(), sorted.end());
        for (auto i : sorted)
        {
            if (i < 0 || i >= (int) m.size()) continue;
            const auto grid = nearestGrid (m[(size_t) i].source);
            const auto want = m[(size_t) i].source + (grid - m[(size_t) i].source) * juce::jlimit (0.0f, 1.0f, strength);
            m[(size_t) i].target = allowedRange (m, i, seconds).clipValue (want);
        }
    }

    //==========================================================================
    namespace
    {
        // A piece of sound made longer or shorter (same pitch); very short pieces are simply resampled
        void stretchPiece (const juce::AudioBuffer<float>& in, int from, int inLen, juce::AudioBuffer<float>& out, int to, int outLen,
                           signalsmith::stretch::SignalsmithStretch<float>& stretch, int channels)
        {
            if (inLen <= 0 || outLen <= 0) return;
            const int inLat = stretch.inputLatency(), outLat = stretch.outputLatency();
            if (inLen == outLen)
            {
                for (int c = 0; c < channels; ++c) out.copyFrom (c, to, in, c, from, inLen);
                return;
            }
            if (inLen <= inLat + 64 || outLen <= outLat + 64)
            {
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < outLen; ++i)
                    {
                        const auto pos = (double) i * (inLen - 1) / juce::jmax (1, outLen - 1);
                        const int i0 = (int) pos;
                        const auto f = (float) (pos - i0);
                        const auto a = in.getSample (c, from + i0), b = in.getSample (c, from + juce::jmin (inLen - 1, i0 + 1));
                        out.setSample (c, to + i, a + (b - a) * f);
                    }
                return;
            }
            stretch.reset();
            const float* ip[2] = { in.getReadPointer (0, from), in.getReadPointer (channels > 1 ? 1 : 0, from) };
            stretch.seek (ip, inLat, (double) inLen / (double) outLen);
            const float* ip2[2] = { in.getReadPointer (0, from + inLat), in.getReadPointer (channels > 1 ? 1 : 0, from + inLat) };
            float* op[2] = { out.getWritePointer (0, to), out.getWritePointer (channels > 1 ? 1 : 0, to) };
            stretch.process (ip2, inLen - inLat, op, outLen - outLat);
            float* op2[2] = { out.getWritePointer (0, to + outLen - outLat), out.getWritePointer (channels > 1 ? 1 : 0, to + outLen - outLat) };
            stretch.flush (op2, outLat);
        }
    }

    bool render (const juce::AudioBuffer<float>& in, double sr, const std::vector<Marker>& markersIn,
                 juce::AudioBuffer<float>& out, const std::function<bool (float)>& progress)
    {
        const int n = in.getNumSamples();
        const int channels = juce::jlimit (1, 2, in.getNumChannels());
        out.makeCopyOf (in);                    // nothing moved: exactly as played
        bool anyMoved = false;
        for (auto& m : markersIn) anyMoved = anyMoved || m.isMoved();
        if (! anyMoved || n == 0)
            return true;

        // The map from played to heard: the markers, with the start and end fixed
        std::vector<Marker> m;
        m.push_back ({ 0.0, 0.0 });
        for (auto& x : markersIn)
            if (x.source > 0.001 && x.source < n / sr - 0.001) m.push_back (x);
        m.push_back ({ n / sr, n / sr });
        std::sort (m.begin(), m.end(), [] (const Marker& a, const Marker& b) { return a.source < b.source; });

        signalsmith::stretch::SignalsmithStretch<float> stretch (777L);
        stretch.configure (channels, (int) std::lround (sr * 0.05), (int) std::lround (sr * 0.0125));
        constexpr int fade = 64;                 // a 1.5 ms crossfade into each attack

        juce::AudioBuffer<float> piece (channels, n + 4096);
        for (size_t s = 0; s + 1 < m.size(); ++s)
        {
            const int a0 = (int) std::lround (m[s].source * sr), a1 = (int) std::lround (m[s + 1].source * sr);
            const int b0 = (int) std::lround (m[s].target * sr), b1 = (int) std::lround (m[s + 1].target * sr);
            if (a1 <= a0 || b1 <= b0) continue;
            if (a0 == b0 && a1 == b1) continue;               // this stretch of sound did not move: as played

            // The attack, as played (never stretched); then the rest made to fit
            const int attack = (int) juce::jmin (0.03 * sr, 0.4 * (a1 - a0), 0.4 * (b1 - b0));
            out.clear (b0, b1 - b0);
            for (int c = 0; c < channels; ++c)
            {
                // A short crossfade from what was before into the attack
                for (int i = -fade; i < attack; ++i)
                {
                    const int src = a0 + i, dst = b0 + i;
                    if (src < 0 || dst < 0 || dst >= n) continue;
                    const auto x = in.getSample (c, src);
                    if (i < 0)
                    {
                        const auto w = (float) (i + fade) / (float) fade;
                        out.setSample (c, dst, out.getSample (c, dst) * (1.0f - w) + x * w);
                    }
                    else
                        out.setSample (c, dst, x);
                }
            }
            // The whole stretch made to fit (its first moments lie under the attack, as played); then
            // a 10 ms crossfade from the attack as played into the stretched sound
            const int inLen = a1 - a0, outLen = b1 - b0;
            piece.clear();
            stretchPiece (in, a0, inLen, piece, 0, outLen, stretch, channels);
            const int join = (int) juce::jmin (0.01 * sr, 0.3 * (outLen - attack));
            for (int c = 0; c < channels; ++c)
                for (int i = attack; i < outLen && b0 + i < n; ++i)
                {
                    const auto stretched = piece.getSample (juce::jmin (c, channels - 1), i);
                    if (i < attack + join && a0 + i < a1)
                    {
                        const auto w = (float) (i - attack) / (float) juce::jmax (1, join);
                        out.setSample (c, b0 + i, in.getSample (c, a0 + i) * (1.0f - w) + stretched * w);
                    }
                    else
                        out.setSample (c, b0 + i, stretched);
                }
            // Joining the next stretch of sound that did not move: crossfade into it as played
            if (std::abs (m[s + 1].source - m[s + 1].target) < 1.0e-9 && b1 - fade >= b0 + attack)
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < fade; ++i)
                    {
                        const int pos = b1 - fade + i;
                        const auto w = (float) i / (float) fade;
                        out.setSample (c, pos, out.getSample (c, pos) * (1.0f - w) + in.getSample (juce::jmin (c, in.getNumChannels() - 1), a1 - fade + i) * w);
                    }
            if (progress && ! progress ((float) (s + 1) / (float) m.size()))
                return false;
        }
        return true;
    }

    //==========================================================================
    namespace
    {
        const juce::Identifier srcId ("gpsFlexSource"), markersId ("gpsFlexMarkers");

        bool readFile (const juce::File& f, juce::AudioBuffer<float>& b, double& sr)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr || r->lengthInSamples <= 0) return false;
            b.setSize ((int) juce::jlimit (1u, 2u, r->numChannels), (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, b.getNumChannels() > 1);
            sr = r->sampleRate;
            return true;
        }
    }

    bool isEdited (const te::WaveAudioClip& clip)       { return clip.state.hasProperty (srcId); }

    juce::File recordingAsPlayed (te::WaveAudioClip& clip)
    {
        return isEdited (clip) ? juce::File (clip.state[srcId].toString()) : clip.getOriginalFile();
    }

    std::vector<Marker> savedMarkers (const te::WaveAudioClip& clip)
    {
        std::vector<Marker> out;
        const auto json = juce::JSON::parse (clip.state[markersId].toString());
        if (auto* arr = json.getArray())
            for (auto& v : *arr)
                if (auto* pair = v.getArray(); pair != nullptr && pair->size() == 2)
                    out.push_back ({ (double) (*pair)[0], (double) (*pair)[1] });
        return out;
    }

    bool use (te::WaveAudioClip& clip, const juce::AudioBuffer<float>& rendered, double sr,
              const std::vector<Marker>& markers, juce::String& report)
    {
        const auto source = recordingAsPlayed (clip);
        if (! source.existsAsFile()) { report = "The recording of this clip could not be found."; return false; }
        int moved = 0;
        juce::Array<juce::var> list;
        for (auto& m : markers)
        {
            list.add (juce::Array<juce::var> { m.source, m.target });
            if (m.isMoved()) ++moved;
        }
        if (moved == 0)
        {
            restore (clip);
            report = "Every note is where it was played.";
            return true;
        }

        const auto folder = source.getParentDirectory().getChildFile ("Flex");
        folder.createDirectory();
        juce::File dest;
        for (int i = 1; i < 10000; ++i)
        {
            dest = folder.getChildFile (source.getFileNameWithoutExtension() + " - timing " + juce::String (i) + ".wav");
            if (! dest.exists()) break;
        }
        auto tmp = dest.withFileExtension (".part");
        tmp.deleteFile();
        {
            std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (tmp, sr, rendered.getNumChannels(), 24).release());
            if (w == nullptr || ! w->writeFromAudioSampleBuffer (rendered, 0, rendered.getNumSamples()))
            {
                tmp.deleteFile();
                report = "The new timing could not be written (is the disk full?).";
                return false;
            }
        }
        if (! tmp.moveFileTo (dest)) { report = "The new timing could not be saved."; return false; }

        auto* um = &clip.edit.getUndoManager();
        const auto previous = isEdited (clip) ? clip.getOriginalFile() : juce::File();
        clip.state.setProperty (srcId, source.getFullPathName(), um);
        clip.state.setProperty (markersId, juce::JSON::toString (juce::var (list), true), um);
        clip.getSourceFileReference().setToFile (dest, te::SourceFileReference::PathStyle::chooseBest, false);
        AudioEdit::prepare (clip);
        if (previous.existsAsFile() && previous != source && previous != dest && previous.getParentDirectory() == folder)
            previous.deleteFile();
        report = juce::String (moved) + (moved == 1 ? " note moved." : " notes moved.");
        return true;
    }

    void restore (te::WaveAudioClip& clip)
    {
        if (! isEdited (clip)) return;
        const juce::File source (clip.state[srcId].toString());
        auto* um = &clip.edit.getUndoManager();
        clip.state.removeProperty (srcId, um);
        clip.state.removeProperty (markersId, um);
        if (source.existsAsFile())
            clip.getSourceFileReference().setToFile (source, te::SourceFileReference::PathStyle::chooseBest, false);
    }

    bool reapply (te::WaveAudioClip& clip, const juce::File& newSource, juce::String& report)
    {
        const auto markers = savedMarkers (clip);
        juce::AudioBuffer<float> in, out;
        double sr = 44100.0;
        if (! readFile (newSource, in, sr)) { report = "The recording could not be read."; return false; }
        render (in, sr, markers, out);
        // The timing now sits on the new recording
        auto* um = &clip.edit.getUndoManager();
        clip.state.setProperty (srcId, newSource.getFullPathName(), um);
        return use (clip, out, sr, markers, report);
    }
}
