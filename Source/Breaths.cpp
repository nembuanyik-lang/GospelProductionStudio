#include "Breaths.h"
#include "AudioEdit.h"
#include "WavFiles.h"

namespace Breaths
{
namespace
{
    struct Frame { float db = -120.0f; float clarity = 0.0f; float bright = 0.0f; };

    std::vector<Frame> analyse (const std::vector<float>& x, double sr, int hop, int win)
    {
        std::vector<Frame> frames;
        // A copy without the highs, at a quarter of the sample rate, for finding pitch
        constexpr int dec = 4;
        std::vector<float> low (x.size() / dec + 1, 0.0f);
        {
            const float a = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 1200.0 / sr);
            float z1 = 0.0f, z2 = 0.0f;
            for (size_t i = 0; i < x.size(); ++i)
            {
                z1 = (1.0f - a) * x[i] + a * z1;
                z2 = (1.0f - a) * z1 + a * z2;
                if (i % dec == 0) low[i / dec] = z2;
            }
        }
        const double lsr = sr / dec;
        const int minLag = juce::jmax (2, (int) (lsr / 1000.0)), maxLag = (int) (lsr / 70.0);
        const int lwin = win / dec;
        for (int start = 0; start + win <= (int) x.size(); start += hop)
        {
            Frame f;
            double e = 0.0, d = 0.0;
            for (int i = start; i < start + win; ++i)
            {
                e += (double) x[(size_t) i] * x[(size_t) i];
                if (i > 0) { const double diff = x[(size_t) i] - x[(size_t) i - 1]; d += diff * diff; }
            }
            f.db = (float) (10.0 * std::log10 (e / win + 1.0e-12));
            f.bright = (float) (d / (e + 1.0e-12));          // 0..4: how much of the sound is high (air, "s")
            // Pitch clarity: the best normalised self-similarity over a voice's periods
            double best = 0.0;
            const int lstart = start / dec;
            const int n = lwin;
            if (n > 16 && lstart + n + maxLag < (int) low.size())
                for (int lag = minLag; lag <= maxLag; ++lag)
                {
                    double xy = 0.0, xx = 0.0, yy = 0.0;
                    for (int i = lstart; i < lstart + n; ++i)
                    {
                        const double a = low[(size_t) i], b = low[(size_t) (i + lag)];
                        xy += a * b; xx += a * a; yy += b * b;
                    }
                    if (xx > 1.0e-12 && yy > 1.0e-12) best = juce::jmax (best, xy / std::sqrt (xx * yy));
                }
            f.clarity = (float) best;
            frames.push_back (f);
        }
        return frames;
    }

    float percentile (std::vector<float> v, float q)
    {
        if (v.empty()) return -120.0f;
        std::sort (v.begin(), v.end());
        return v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) (q * (float) (v.size() - 1)))];
    }
}

std::vector<Found> find (const juce::AudioBuffer<float>& b, double sr)
{
    std::vector<Found> out;
    const int n = b.getNumSamples();
    if (n < (int) (sr * 0.5) || b.getNumChannels() == 0) return out;
    std::vector<float> x ((size_t) n, 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) x[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();

    const int hop = (int) (sr * 0.010), win = (int) (sr * 0.040);
    const auto frames = analyse (x, sr, hop, win);
    if (frames.size() < 20) return out;

    std::vector<float> all, sung;
    for (auto& f : frames) all.push_back (f.db);
    const float floorDb = percentile (all, 0.10f);
    for (auto& f : frames) if (f.clarity > 0.75f && f.db > floorDb + 15.0f) sung.push_back (f.db);
    if (sung.size() < 10) return out;                               // no singing found: nothing to do
    const float singDb = percentile (sung, 0.80f);

    // Frames that may be breath: no pitch, above the room's noise, well under the singing
    std::vector<bool> voiced (frames.size()), cand (frames.size());
    for (size_t i = 0; i < frames.size(); ++i)
    {
        const auto& f = frames[i];
        voiced[i] = f.clarity > 0.65f && f.db > singDb - 35.0f;
        cand[i] = ! voiced[i] && f.db > floorDb + 6.0f && f.db < singDb - 8.0f;
    }

    // Runs of breath frames (a single odd frame inside is allowed)
    const double frameSec = hop / sr;
    size_t i = 0;
    while (i < frames.size())
    {
        if (! cand[i]) { ++i; continue; }
        size_t j = i;
        while (j + 1 < frames.size() && (cand[j + 1] || (j + 2 < frames.size() && cand[j + 2] && ! voiced[j + 1]))) ++j;
        const double dur = (double) (j - i + 1) * frameSec;
        float bright = 0.0f;
        int pitched = 0;
        for (size_t k = i; k <= j; ++k) { bright += frames[k].bright; pitched += frames[k].clarity > 0.5f ? 1 : 0; }
        bright /= (float) (j - i + 1);
        // A trace of pitch through much of it: soft singing or humming in a noisy room, not a breath
        if (pitched * 10 > (int) (j - i + 1) * 3) { i = j + 1; continue; }
        // A short, very bright run is a consonant ("s", "sh", "t"), not a breath
        const bool consonant = dur < 0.25 && bright > 2.2f;
        if (dur >= 0.12 && dur <= 1.8 && ! consonant)
        {
            double s = (double) i * frameSec, e = (double) j * frameSec + win / sr;
            // Keep the very end of the sung note before and the start of the next word
            if (i > 0 && voiced[i - 1]) s += 0.03;
            if (j + 1 < frames.size() && voiced[j + 1]) e -= 0.04;
            if (e - s > 0.08) out.push_back ({ s, e });
        }
        i = j + 1;
    }
    return out;
}

int soften (juce::AudioBuffer<float>& b, double sr, float reduceDb)
{
    const auto found = find (b, sr);
    const float g = juce::Decibels::decibelsToGain (-std::abs (reduceDb));
    const int ramp = juce::jmax (1, (int) (sr * 0.015));
    std::vector<float> gain ((size_t) b.getNumSamples(), 1.0f);
    for (const auto& f : found)
    {
        const int s = juce::jlimit (0, b.getNumSamples(), (int) (f.start * sr));
        const int e = juce::jlimit (0, b.getNumSamples(), (int) (f.end * sr));
        for (int k = s; k < e; ++k)
        {
            // Smooth in and out (no clicks)
            float w = 1.0f;
            if (k - s < ramp) w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (k - s) / (float) ramp);
            if (e - k < ramp) w = juce::jmin (w, 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (e - k) / (float) ramp));
            gain[(size_t) k] = juce::jmin (gain[(size_t) k], 1.0f + (g - 1.0f) * w);
        }
    }
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        auto* d = b.getWritePointer (c);
        for (int k = 0; k < b.getNumSamples(); ++k) d[k] *= gain[(size_t) k];
    }
    return (int) found.size();
}

//==============================================================================
static const juce::Identifier srcId ("gpsBreathsSource");

bool isSoftened (const te::WaveAudioClip& clip)   { return clip.state.hasProperty (srcId); }

void forget (te::WaveAudioClip& clip)
{
    clip.state.removeProperty (srcId, &clip.edit.getUndoManager());
}

bool apply (te::WaveAudioClip& clip, float reduceDb, juce::String& report)
{
    // Always from the recording as it was before (softening twice would go too far)
    juce::File source = isSoftened (clip) ? juce::File (clip.state[srcId].toString()) : clip.getOriginalFile();
    if (! source.existsAsFile() && ! isSoftened (clip) && clip.edit.editFileRetriever)
    {
        const auto src = clip.state.getProperty (te::IDs::source).toString();
        const auto editFile = clip.edit.editFileRetriever();
        if (src.isNotEmpty() && ! juce::File::isAbsolutePath (src))
            for (auto f : { editFile.getSiblingFile (src), editFile.getChildFile (src) })
                if (f.existsAsFile()) { source = f; break; }
    }
    if (! source.existsAsFile()) { report = "The recording of this clip could not be found."; return false; }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (source));
    if (r == nullptr) { report = "The recording could not be read."; return false; }
    const int n = (int) r->lengthInSamples;
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), n);
    r->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
    const auto sr = r->sampleRate;
    r.reset();

    const int count = soften (buf, sr, reduceDb);
    if (count == 0)
    {
        report = "No breaths were found between the sung lines (or the singing could not be heard clearly). Nothing was changed.";
        return false;
    }

    const auto dest = source.getParentDirectory().getChildFile ("Breaths")
                         .getChildFile (source.getFileNameWithoutExtension() + " - breaths " + juce::String (juce::roundToInt (reduceDb)) + ".wav");
    dest.getParentDirectory().createDirectory();
    auto tmp = dest.withFileExtension (".part");
    tmp.deleteFile();
    {
        std::unique_ptr<juce::AudioFormatWriter> w (WavFiles::writer (tmp, sr, buf.getNumChannels(), 24).release());
        if (w == nullptr || ! w->writeFromAudioSampleBuffer (buf, 0, n)) { report = "The new recording could not be written (is the disk full?)."; return false; }
    }
    dest.deleteFile();
    if (! tmp.moveFileTo (dest)) { report = "The new recording could not be saved."; return false; }

    auto* um = &clip.edit.getUndoManager();
    clip.state.setProperty (srcId, source.getFullPathName(), um);
    clip.getSourceFileReference().setToFile (dest, te::SourceFileReference::PathStyle::chooseBest, false);
    AudioEdit::prepare (clip);

    report = juce::String (count) + (count == 1 ? " breath" : " breaths") + " made " + juce::String (juce::roundToInt (reduceDb))
           + " dB softer. Your singing is unchanged.\nPress Play to compare. Too much or too little? \"Soften the breaths\" again with another amount; "
             "\"Back to the breaths as recorded\" undoes it.";
    return true;
}

void restore (te::WaveAudioClip& clip)
{
    if (! isSoftened (clip)) return;
    const juce::File source (clip.state[srcId].toString());
    clip.state.removeProperty (srcId, &clip.edit.getUndoManager());
    if (source.existsAsFile())
        clip.getSourceFileReference().setToFile (source, te::SourceFileReference::PathStyle::chooseBest, false);
}
}
