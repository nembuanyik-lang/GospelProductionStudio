#include "Leak.h"
#include "WavFiles.h"
#include "AudioEdit.h"
#include "Harmony.h"
#include "Loops.h"
#include "BackgroundWork.h"

namespace Leak
{
namespace
{
    constexpr int order = 12, N = 1 << order, hop = N / 4, bins = N / 2 + 1;

    const std::vector<float>& hann()
    {
        static const std::vector<float> w = []
        {
            std::vector<float> v ((size_t) N);
            for (int i = 0; i < N; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
            return v;
        }();
        return w;
    }

    // How late the band arrives in the microphone: the peak of the (whitened) cross-correlation,
    // worked out at a quarter of the sample rate over the first 90 seconds
    bool findDelay (const std::vector<float>& y, const std::vector<float>& x, double sr, int& delay, float& clarity)
    {
        constexpr int D = 4;
        const int n = (int) juce::jmin (y.size(), x.size(), (size_t) (90.0 * sr)) / D;
        if (n < (int) (sr / D))                         // under a second
            return false;
        const int maxAhead = (int) (0.3 * sr / D), maxLate = (int) (0.8 * sr / D);
        int ord = 1;
        while ((1 << ord) < n + maxAhead + maxLate) ++ord;
        const int M = 1 << ord;
        std::vector<float> a ((size_t) M * 2, 0.0f), b ((size_t) M * 2, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            float sy = 0.0f, sx = 0.0f;
            for (int j = 0; j < D; ++j) { sy += y[(size_t) (i * D + j)]; sx += x[(size_t) (i * D + j)]; }
            a[(size_t) i] = sy; b[(size_t) i] = sx;
        }
        juce::dsp::FFT fft (ord);
        fft.performRealOnlyForwardTransform (a.data(), true);
        fft.performRealOnlyForwardTransform (b.data(), true);
        for (int k = 0; k <= M / 2; ++k)
        {
            const std::complex<float> Y (a[(size_t) (2 * k)], a[(size_t) (2 * k + 1)]), X (b[(size_t) (2 * k)], b[(size_t) (2 * k + 1)]);
            auto g = Y * std::conj (X);
            const auto m = std::abs (g);
            g = m > 1.0e-20f ? g / m : std::complex<float> (0.0f, 0.0f);
            a[(size_t) (2 * k)] = g.real(); a[(size_t) (2 * k + 1)] = g.imag();
        }
        std::fill (a.begin() + M + 2, a.end(), 0.0f);
        fft.performRealOnlyInverseTransform (a.data());
        float best = 0.0f, total = 0.0f;
        int bestLag = 0, count = 0;
        for (int lag = -maxAhead; lag <= maxLate; ++lag)
        {
            const auto v = std::abs (a[(size_t) (lag >= 0 ? lag : M + lag)]);
            total += v; ++count;
            if (v > best) { best = v; bestLag = lag; }
        }
        clarity = best / juce::jmax (1.0e-20f, total / (float) count);
        delay = bestLag * D;
        return true;
    }

    juce::File fileOf (te::WaveAudioClip& clip)
    {
        auto f = clip.getOriginalFile();
        if (! f.existsAsFile() && clip.edit.editFileRetriever)
        {
            const auto src = clip.state.getProperty (te::IDs::source).toString();
            const auto editFile = clip.edit.editFileRetriever();
            if (src.isNotEmpty() && ! juce::File::isAbsolutePath (src))
                for (auto g : { editFile.getSiblingFile (src), editFile.getChildFile (src) })
                    if (g.existsAsFile()) { f = g; break; }
        }
        return f;
    }

    const juce::Identifier origId ("gpsLeakOriginal");
}

//==============================================================================
Result removeKnown (juce::AudioBuffer<float>& rec, const juce::AudioBuffer<float>& ref, double sr, float strength)
{
    Result res;
    const int n = rec.getNumSamples();
    if (n < N * 2 || ref.getNumSamples() == 0)
        return res;
    strength = juce::jlimit (0.0f, 1.0f, strength);

    std::vector<float> y ((size_t) n, 0.0f), x ((size_t) n, 0.0f);
    for (int c = 0; c < rec.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (y.data(), rec.getReadPointer (c), 1.0f / (float) rec.getNumChannels(), n);
    juce::FloatVectorOperations::copy (x.data(), ref.getReadPointer (0), juce::jmin (n, ref.getNumSamples()));

    int delay = 0;
    float clarity = 0.0f;
    if (! findDelay (y, x, sr, delay, clarity))
        return res;
    res.delaySec = delay / sr;
    if (juce::SystemStats::getEnvironmentVariable ("GPS_DEBUG_LEAK", {}).isNotEmpty())
        std::cout << "    [leak] clarity " << clarity << " delay " << delay << " ref rms " << ref.getRMSLevel (0, 0, ref.getNumSamples()) << std::endl;
    if (clarity < 25.0f)                // a real leak gives one sharp match (well over 50); unrelated sound gives about 10
        return res;

    // The band as the microphone would have heard it in time
    std::vector<float> xs ((size_t) n + 2 * N, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const int j = i - delay;
        if (j >= 0 && j < n) xs[(size_t) (i + N)] = x[(size_t) j];
    }

    const auto& w = hann();
    juce::dsp::FFT fft (order);
    const int padded = n + 2 * N, frames = (padded - N) / hop + 1;
    std::vector<float> fx ((size_t) N * 2), fy ((size_t) N * 2);
    auto spectrum = [&] (std::vector<float>& buf, const float* a)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = a[i] * w[(size_t) i];
        fft.performRealOnlyForwardTransform (buf.data(), true);
    };
    auto bin = [] (const std::vector<float>& buf, int k) { return std::complex<double> (buf[(size_t) (2 * k)], buf[(size_t) (2 * k + 1)]); };

    double before = 0.0, after = 0.0;
    for (int c = 0; c < rec.getNumChannels(); ++c)
    {
        std::vector<float> yp ((size_t) padded, 0.0f);
        std::copy (rec.getReadPointer (c), rec.getReadPointer (c) + n, yp.begin() + N);

        // How the speakers, the room and the microphone change the band, frequency by frequency (one fixed path)
        std::vector<std::complex<double>> sxy ((size_t) bins);
        std::vector<double> sxx ((size_t) bins, 0.0), syy ((size_t) bins, 0.0);
        for (int f = 0; f < frames; ++f)
        {
            spectrum (fx, xs.data() + (size_t) f * hop);
            spectrum (fy, yp.data() + (size_t) f * hop);
            for (int k = 0; k < bins; ++k)
            {
                const auto X = bin (fx, k), Y = bin (fy, k);
                sxy[(size_t) k] += Y * std::conj (X);
                sxx[(size_t) k] += std::norm (X);
                syy[(size_t) k] += std::norm (Y);
            }
        }
        std::vector<std::complex<double>> H ((size_t) bins);
        if (c == 0)
        {
            // Is the band really in it? The share of the recording the band explains
            double explained = 0.0, all = 0.0;
            for (int k = 0; k < bins; ++k)
            {
                explained += std::norm (sxy[(size_t) k]) / juce::jmax (1.0e-30, sxx[(size_t) k]);
                all += syy[(size_t) k];
            }
            const auto shareDb = 10.0 * std::log10 (juce::jmax (1.0e-30, explained) / juce::jmax (1.0e-30, all));
            if (juce::SystemStats::getEnvironmentVariable ("GPS_DEBUG_LEAK", {}).isNotEmpty())
                std::cout << "    [leak] band share " << shareDb << " dB" << std::endl;
            res.found = shareDb > -25.0;
            if (! res.found)
                return res;
        }
        for (int k = 0; k < bins; ++k)
        {
            const double coherence = std::norm (sxy[(size_t) k]) / juce::jmax (1.0e-30, sxx[(size_t) k] * syy[(size_t) k]);
            const double trust = juce::jlimit (0.0, 1.0, coherence / 0.15);      // where the band hardly reaches the mic, leave the sound alone
            H[(size_t) k] = trust * sxy[(size_t) k] / juce::jmax (1.0e-30, sxx[(size_t) k]);
        }

        // Take the band's copy out, then lower what is left of it where it still dominates
        const float beta = 1.0f + 1.5f * strength;
        const float floorGain = juce::Decibels::decibelsToGain (-(8.0f + 12.0f * strength));
        const float release = std::exp (-(float) hop / (float) (sr * 0.05));
        std::vector<float> gain ((size_t) bins), held ((size_t) bins, 1.0f), out ((size_t) padded, 0.0f);
        std::vector<std::complex<double>> E ((size_t) bins);
        std::vector<double> L ((size_t) bins);
        for (int f = 0; f < frames; ++f)
        {
            spectrum (fx, xs.data() + (size_t) f * hop);
            spectrum (fy, yp.data() + (size_t) f * hop);
            double ey = 0.0, el = 0.0;
            for (int k = 0; k < bins; ++k)
            {
                const auto Y = bin (fy, k), est = H[(size_t) k] * bin (fx, k);
                E[(size_t) k] = Y - est;
                L[(size_t) k] = std::norm (est);
                ey += std::norm (Y); el += L[(size_t) k];
                gain[(size_t) k] = (float) juce::jmax ((double) floorGain, 1.0 - beta * L[(size_t) k] / juce::jmax (1.0e-30, std::norm (E[(size_t) k]) + L[(size_t) k] * 0.25));
            }
            double eo = 0.0;
            for (int k = 0; k < bins; ++k)
            {
                const auto l = gain[(size_t) juce::jmax (0, k - 1)], r = gain[(size_t) juce::jmin (bins - 1, k + 1)];
                const auto g = 0.25f * l + 0.5f * gain[(size_t) k] + 0.25f * r;
                held[(size_t) k] = juce::jmax (g, held[(size_t) k] * release);
                const auto o = E[(size_t) k] * (double) held[(size_t) k];
                eo += std::norm (o);
                fy[(size_t) (2 * k)] = (float) o.real();
                fy[(size_t) (2 * k + 1)] = (float) o.imag();
            }
            if (el > 0.6 * ey && el > 1.0e-12)              // nobody singing here: the band's copy only
            {
                before += ey; after += eo;
            }
            std::fill (fy.begin() + 2 * bins, fy.end(), 0.0f);
            fft.performRealOnlyInverseTransform (fy.data());
            float* o = out.data() + (size_t) f * hop;
            for (int i = 0; i < N; ++i) o[i] += fy[(size_t) i] * w[(size_t) i] / 1.5f;
        }
        std::copy (out.begin() + N, out.begin() + N + n, rec.getWritePointer (c));
    }
    res.loweredDb = before > 0.0 && after > 0.0 ? (float) (10.0 * std::log10 (before / after)) : 0.0f;
    return res;
}

//==============================================================================
bool isRemoved (const te::WaveAudioClip& clip)
{
    return clip.state.hasProperty (origId);
}

juce::String whyNot (te::WaveAudioClip& clip)
{
    if (Loops::isFollowing (clip))
        return "This is a loop, not a recording.";
    if (std::abs (clip.getSpeedRatio() - 1.0) > 1.0e-6)
        return "This recording plays at another speed. Set its speed back to normal first (right-click > Clip gain, pitch and speed).";
    if (! fileOf (clip).existsAsFile())
        return "The recording of this clip could not be found.";
    return {};
}

void restore (te::WaveAudioClip& clip)
{
    if (! isRemoved (clip)) return;
    const juce::File original (clip.state[origId].toString());
    clip.state.removeProperty (origId, &clip.edit.getUndoManager());
    if (original.existsAsFile())
        clip.getSourceFileReference().setToFile (original, te::SourceFileReference::PathStyle::chooseBest, false);
        clip.state.removeProperty ("gpsBreathsSource", &clip.edit.getUndoManager());
}

void remove (te::WaveAudioClip& clip, std::function<void (bool, const juce::String&)> done)
{
    if (const auto why = whyNot (clip); why.isNotEmpty())
    {
        done (false, why);
        return;
    }
    auto& edit = clip.edit;
    // Always work from the recording as it was before (removing twice would eat the voice)
    const juce::File source = isRemoved (clip) ? juce::File (clip.state[origId].toString()) : fileOf (clip);

    double sr = 44100.0;
    juce::int64 length = 0;
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (source));
        if (r == nullptr) { done (false, "The recording could not be read."); return; }
        sr = r->sampleRate;
        length = r->lengthInSamples;
    }

    // The song without this recording (and without the harmonies made from it): what the speakers played
    juce::Array<te::Track*> tracks;
    const auto harmonies = Harmony::findHarmonyTracks (clip);
    for (auto* t : te::getAudioTracks (edit))
        if (t != clip.getTrack() && ! harmonies.contains (t) && ! t->isMuted (true))
            tracks.add (t);
    if (tracks.isEmpty()) { done (false, "There is nothing else in the song: no band could have leaked in."); return; }

    const double fileStart = clip.getPosition().getStart().inSeconds() - clip.getPosition().getOffset().inSeconds();
    const double fileLen = (double) length / sr;
    const double from = juce::jmax (0.0, fileStart), to = fileStart + fileLen;

    te::Renderer::Parameters p (edit);
    p.tracksToDo = te::toBitSet (tracks);
    p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) };
    p.endAllowance = te::TimeDuration();
    p.sampleRateForAudio = sr;
    p.blockSizeForAudio = 512;
    p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
    p.bitDepth = 32;
    p.usePlugins = true;
    p.useMasterPlugins = false;
    p.canRenderInMono = false;
    p.checkNodesForAudio = false;
    const auto refFile = juce::File::createTempFile (".wav");
    p.destFile = refFile;
    edit.getTransport().stop (false, true);

    const auto dest = source.getParentDirectory().getChildFile ("Cleaned").getChildFile (source.getFileNameWithoutExtension() + " - no band.wav");
    te::Clip::Ptr clipPtr (&clip);
    auto token = BackgroundWork::busy ("Taking the band out of the recording");
    auto handle = std::make_shared<std::shared_ptr<te::EditRenderer::Handle>>();
    *handle = te::EditRenderer::render (p, [=] (tl::expected<juce::File, std::string> rendered) mutable
    {
        juce::String report;
        bool ok = rendered.has_value();
        Result res;
        if (! ok)
            report = "The song could not be played through to find the band. Try again.";
        else
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rr (fm.createReaderFor (refFile)), sr2 (fm.createReaderFor (source));
            ok = rr != nullptr && sr2 != nullptr;
            if (ok)
            {
                juce::AudioBuffer<float> rec ((int) juce::jlimit (1u, 2u, sr2->numChannels), (int) length);
                sr2->read (&rec, 0, (int) length, 0, true, rec.getNumChannels() > 1);
                juce::AudioBuffer<float> ref (1, (int) length);
                ref.clear();
                juce::AudioBuffer<float> tmp ((int) juce::jmax (1u, rr->numChannels), (int) rr->lengthInSamples);
                rr->read (&tmp, 0, tmp.getNumSamples(), 0, true, true);
                const int offset = (int) std::round ((from - fileStart) * sr);       // the song may start after the file
                for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
                    for (int i = 0; i < tmp.getNumSamples() && i + offset < (int) length; ++i)
                        ref.addSample (0, i + offset, tmp.getSample (ch, i) / (float) tmp.getNumChannels());
                res = removeKnown (rec, ref, sr, 0.8f);
                if (! res.found)
                {
                    ok = false;
                    report = "The band could not be heard in this recording, so nothing was changed. "
                             "(Was it recorded with headphones? Then there is nothing to remove.)";
                }
                else
                {
                    dest.getParentDirectory().createDirectory();
                    dest.deleteFile();
                    std::unique_ptr<juce::AudioFormatWriter> wr (WavFiles::writer (dest, sr, rec.getNumChannels(), 24).release());
                    ok = wr != nullptr && wr->writeFromAudioSampleBuffer (rec, 0, (int) length);
                    if (! ok) report = "The cleaned recording could not be written (is the disk full?).";
                }
            }
            else
                report = "The recording could not be read.";
        }
        refFile.deleteFile();

        juce::MessageManager::callAsync ([=]() mutable
        {
            token.reset();
            handle->reset();
            auto* wc = dynamic_cast<te::WaveAudioClip*> (clipPtr.get());
            if (ok && wc != nullptr)
            {
                auto* um = &wc->edit.getUndoManager();
                um->beginNewTransaction ("Remove the band that leaked in");
                wc->state.setProperty (origId, source.getFullPathName(), um);
                wc->getSourceFileReference().setToFile (dest, te::SourceFileReference::PathStyle::chooseBest, false);
                wc->state.removeProperty ("gpsBreathsSource", &wc->edit.getUndoManager());
                AudioEdit::prepare (*wc);
                report.clear();
                report << "The band's copy in this recording is about " << juce::roundToInt (res.loweredDb) << " dB quieter now. "
                       << "It reached the microphone " << juce::roundToInt (res.delaySec * 1000.0) << " ms late.\n\n"
                       << "Press Play to compare. If the band is changed later, the removal still matches the band as it was when you did this. "
                       << "Right-click again, \"Back to the recording with the band\", or Undo, to put it back.";
            }
            done (ok, report);
        });
    });
}
}
