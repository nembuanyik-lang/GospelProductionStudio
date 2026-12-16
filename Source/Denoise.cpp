#include "Denoise.h"
#include "WavFiles.h"
#include "AudioEdit.h"

namespace Denoise
{
namespace
{
    constexpr int order = 11, N = 1 << order, hop = N / 4, bins = N / 2 + 1;

    void highPass (float* x, int n, double sr, double hz)
    {
        // Butterworth high-pass (12 dB per octave): rumble, handling noise and mains hum go
        const double w = juce::MathConstants<double>::twoPi * hz / sr, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
        const double a0 = 1.0 + al;
        const double b0 = (1.0 + c) / 2.0 / a0, b1 = -(1.0 + c) / a0, b2 = b0, a1 = -2.0 * c / a0, a2 = (1.0 - al) / a0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double v = x[i], y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = v; y2 = y1; y1 = y;
            x[i] = (float) y;
        }
    }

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

    // Frame energies (Hann-windowed), frames every 'hop' samples through the padded signal
    std::vector<float> frameEnergies (const std::vector<float>& x, int frames)
    {
        const auto& w = hann();
        std::vector<float> e ((size_t) frames, 0.0f);
        for (int f = 0; f < frames; ++f)
        {
            double s = 0.0;
            const float* a = x.data() + (size_t) f * hop;
            for (int i = 0; i < N; ++i) { const double v = a[i] * w[(size_t) i]; s += v * v; }
            e[(size_t) f] = (float) s;
        }
        return e;
    }

    float percentile (std::vector<float> v, float q)
    {
        if (v.empty()) return 0.0f;
        const auto k = (size_t) juce::jlimit (0.0f, (float) v.size() - 1.0f, q * (float) (v.size() - 1));
        std::nth_element (v.begin(), v.begin() + (long) k, v.end());
        return v[k];
    }

    struct Levels { float quiet = 0.0f, loud = 0.0f; std::vector<float> energies; };

    Levels levelsOf (const std::vector<float>& x, int frames)
    {
        Levels l;
        l.energies = frameEnergies (x, frames);
        std::vector<float> live;
        for (auto e : l.energies) if (e > 1.0e-12f) live.push_back (e);     // not digital silence
        l.quiet = percentile (live, 0.10f);
        l.loud = percentile (live, 0.90f);
        return l;
    }

    float cleanChannel (float* data, int n, double sr, float strength)
    {
        highPass (data, n, sr, 80.0);

        const int padded = n + 2 * N;
        std::vector<float> x ((size_t) padded, 0.0f);
        std::copy (data, data + n, x.begin() + N);
        const int frames = (padded - N) / hop + 1;
        const auto lv = levelsOf (x, frames);
        if (lv.quiet <= 0.0f || lv.loud <= 0.0f)
            return 99.0f;
        const float snrDb = 10.0f * std::log10 (lv.loud / lv.quiet);
        // No quiet moment at all (singing everywhere): what we measured is partly voice, so be gentle
        if (snrDb < 10.0f) strength *= 0.3f;
        if (strength <= 0.001f)
            return snrDb;

        juce::dsp::FFT fft (order);
        const auto& w = hann();
        std::vector<float> buf ((size_t) N * 2);

        // The noise: the average spectrum of the quietest tenth of the recording
        std::vector<double> noise ((size_t) bins, 0.0);
        int used = 0;
        for (int f = 0; f < frames; ++f)
        {
            const auto e = lv.energies[(size_t) f];
            if (e <= 1.0e-12f || e > lv.quiet) continue;
            std::fill (buf.begin(), buf.end(), 0.0f);
            const float* a = x.data() + (size_t) f * hop;
            for (int i = 0; i < N; ++i) buf[(size_t) i] = a[i] * w[(size_t) i];
            fft.performRealOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k < bins; ++k)
                noise[(size_t) k] += (double) buf[(size_t) (2 * k)] * buf[(size_t) (2 * k)] + (double) buf[(size_t) (2 * k + 1)] * buf[(size_t) (2 * k + 1)];
            ++used;
        }
        if (used == 0)
            return snrDb;
        for (auto& v : noise) v /= used;

        // Lower each frequency by how much of it is noise; smooth across frequencies and hold for a moment,
        // so the voice stays whole and no "watery" artefacts appear
        const float alpha = 1.0f + 1.5f * strength;
        const float floorGain = juce::Decibels::decibelsToGain (-(5.0f + 15.0f * strength));
        const float release = std::exp (-(float) hop / (float) (sr * 0.06));
        std::vector<float> gain ((size_t) bins), held ((size_t) bins, 1.0f), smooth ((size_t) bins);
        std::vector<float> out ((size_t) padded, 0.0f);
        for (int f = 0; f < frames; ++f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            const float* a = x.data() + (size_t) f * hop;
            for (int i = 0; i < N; ++i) buf[(size_t) i] = a[i] * w[(size_t) i];
            fft.performRealOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k < bins; ++k)
            {
                const double p = (double) buf[(size_t) (2 * k)] * buf[(size_t) (2 * k)] + (double) buf[(size_t) (2 * k + 1)] * buf[(size_t) (2 * k + 1)];
                gain[(size_t) k] = (float) juce::jmax ((double) floorGain, 1.0 - alpha * noise[(size_t) k] / juce::jmax (1.0e-20, p));
            }
            for (int k = 0; k < bins; ++k)
            {
                const auto l = gain[(size_t) juce::jmax (0, k - 1)], r = gain[(size_t) juce::jmin (bins - 1, k + 1)];
                smooth[(size_t) k] = 0.25f * l + 0.5f * gain[(size_t) k] + 0.25f * r;
                held[(size_t) k] = juce::jmax (smooth[(size_t) k], held[(size_t) k] * release);
                buf[(size_t) (2 * k)] *= held[(size_t) k];
                buf[(size_t) (2 * k + 1)] *= held[(size_t) k];
            }
            std::fill (buf.begin() + 2 * bins, buf.end(), 0.0f);
            fft.performRealOnlyInverseTransform (buf.data());
            float* o = out.data() + (size_t) f * hop;
            for (int i = 0; i < N; ++i) o[i] += buf[(size_t) i] * w[(size_t) i] / 1.5f;     // Hann in and out, quarter hop: adds up to 1.5
        }
        std::copy (out.begin() + N, out.begin() + N + n, data);
        return snrDb;
    }
}

float process (juce::AudioBuffer<float>& b, double sr, float strength)
{
    strength = juce::jlimit (0.0f, 1.0f, strength);
    float snr = 99.0f;
    for (int c = 0; c < b.getNumChannels(); ++c)
        snr = juce::jmin (snr, cleanChannel (b.getWritePointer (c), b.getNumSamples(), sr, strength));
    return snr;
}

float voiceOverNoiseDb (const juce::AudioBuffer<float>& b, double sr)
{
    juce::ignoreUnused (sr);
    if (b.getNumSamples() < N * 2) return 99.0f;
    std::vector<float> x ((size_t) b.getNumSamples() + 2 * N, 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        juce::FloatVectorOperations::addWithMultiply (x.data() + N, b.getReadPointer (c), 1.0f / (float) b.getNumChannels(), b.getNumSamples());
    const int frames = ((int) x.size() - N) / hop + 1;
    const auto lv = levelsOf (x, frames);
    if (lv.quiet <= 0.0f) return 99.0f;
    return 10.0f * std::log10 (lv.loud / lv.quiet);
}

bool cleanFile (const juce::File& source, const juce::File& dest, float strength, juce::String& problem)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (source));
    if (r == nullptr) { problem = "The recording could not be read."; return false; }
    const int n = (int) r->lengthInSamples;
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), n);
    r->read (&b, 0, n, 0, true, b.getNumChannels() > 1);
    process (b, r->sampleRate, strength);

    dest.getParentDirectory().createDirectory();
    auto tmp = dest.withFileExtension (".part");
    tmp.deleteFile();
    {
        std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (tmp, r->sampleRate, b.getNumChannels(), 24).release());
        if (w == nullptr || ! w->writeFromAudioSampleBuffer (b, 0, n)) { problem = "The cleaned recording could not be written (is the disk full?)."; return false; }
    }
    dest.deleteFile();
    if (! tmp.moveFileTo (dest)) { problem = "The cleaned recording could not be saved."; return false; }
    return true;
}

//==============================================================================
static const juce::Identifier origId ("gpsDenoiseOriginal");

bool isCleaned (const te::WaveAudioClip& clip)
{
    return clip.state.hasProperty (origId);
}

bool apply (te::WaveAudioClip& clip, float strength, juce::String& report)
{
    // Always clean from the original recording (cleaning twice would thin the voice)
    juce::File original = isCleaned (clip) ? juce::File (clip.state[origId].toString()) : clip.getOriginalFile();
    if (! original.existsAsFile() && ! isCleaned (clip) && clip.edit.editFileRetriever)
    {
        // A path kept relative to the song file (written either way)
        const auto src = clip.state.getProperty (te::IDs::source).toString();
        const auto editFile = clip.edit.editFileRetriever();
        if (src.isNotEmpty() && ! juce::File::isAbsolutePath (src))
            for (auto f : { editFile.getSiblingFile (src), editFile.getChildFile (src) })
                if (f.existsAsFile()) { original = f; break; }
    }
    if (! original.existsAsFile()) { report = "The recording of this clip could not be found."; return false; }

    double sr = 44100.0;
    float before = 99.0f;
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (original));
        if (r == nullptr) { report = "The recording could not be read."; return false; }
        sr = r->sampleRate;
        juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, b.getNumChannels() > 1);
        before = voiceOverNoiseDb (b, sr);
    }

    const auto dest = original.getParentDirectory().getChildFile ("Cleaned")
                         .getChildFile (original.getFileNameWithoutExtension() + " - clean " + juce::String (juce::roundToInt (strength * 100.0f)) + ".wav");
    if (! dest.existsAsFile() && ! cleanFile (original, dest, strength, report))
        return false;

    auto* um = &clip.edit.getUndoManager();
    clip.state.setProperty (origId, original.getFullPathName(), um);
    clip.state.removeProperty ("gpsBreathsSource", um);     // softer breaths were made from the old version
    clip.getSourceFileReference().setToFile (dest, te::SourceFileReference::PathStyle::chooseBest, false);
    AudioEdit::prepare (clip);

    report.clear();
    if (before >= 45.0f)
        report << "This recording was already quiet in the background (noise " << juce::roundToInt (before) << " dB under the voice): the change will be small.";
    else
        report << "Background noise lowered. Before, the noise was only " << juce::roundToInt (before) << " dB under the voice"
               << (before < 30.0f ? " (typical of a laptop microphone)." : ".");
    report << "\nPress Play to compare. \"Reduce background noise\" again lets you choose a stronger or gentler setting; \"Back to the original recording\" undoes it.";
    return true;
}

void remove (te::WaveAudioClip& clip)
{
    if (! isCleaned (clip)) return;
    const juce::File original (clip.state[origId].toString());
    clip.state.removeProperty (origId, &clip.edit.getUndoManager());
    clip.state.removeProperty ("gpsBreathsSource", &clip.edit.getUndoManager());
    if (original.existsAsFile())
        clip.getSourceFileReference().setToFile (original, te::SourceFileReference::PathStyle::chooseBest, false);
}
}
