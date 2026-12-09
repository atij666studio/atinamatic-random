// =============================================================================
//  CabIR.h — IR convolver with a brightness tilt: the cab IR loader, and the
//  Space IR reverb (same engine, constructed with a long tail).
//
//  The IR is decoded here (not by JUCE) so it can be trimmed of silence and
//  normalised to unit energy: every cab then passes the amp at roughly the
//  same loudness, which matters when the randomizer swaps cabs constantly.
//  (Adapted from NexAudio's IrLoader.)
//
//  load() / unload(): any non-audio thread — JUCE swaps the IR in on its own
//  background thread with a short crossfade. process(): realtime-safe.
// =============================================================================
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DspUtil.h"
#include <atomic>

class CabIR
{
public:
    /** maxTailSeconds: how much of the IR is kept after its start. A cab
        lives in its first ~100 ms; a space IR rings for seconds. */
    explicit CabIR (double maxTailSeconds = 0.2) : maxTail_ (maxTailSeconds) {}

    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        sr_  = sampleRate;
        nCh_ = juce::jlimit (1, 2, numChannels);
        conv_.prepare ({ sampleRate, (juce::uint32) maxBlock, (juce::uint32) nCh_ });
        conv_.reset();
        shelf_.reset();
        bright_ = -1.0f;
    }

    /** Returns true on success. Common formats: .wav .aif .aiff .flac */
    bool load (const juce::File& f)
    {
        const juce::ScopedLock sl (loadLock_);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr || reader->lengthInSamples <= 0) return false;

        // Cab IRs are short; cap at 10 s so a stray long file can't stall loading.
        const int numCh  = juce::jlimit (1, 2, (int) reader->numChannels);
        const int length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
        juce::AudioBuffer<float> ir (numCh, length);
        reader->read (&ir, 0, length, 0, true, numCh > 1);

        const float peak = ir.getMagnitude (0, length);
        if (peak <= 0.0f) return false;

        // Start at the first sample above -80 dB of the peak, end where the
        // tail sinks below -60 dB (at most maxTail_), with a fade-out.
        const float startFloor = peak * juce::Decibels::decibelsToGain (-80.0f);
        const float tailFloor  = peak * juce::Decibels::decibelsToGain (-60.0f);
        int first = length, last = 0;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const auto* d = ir.getReadPointer (ch);
            for (int i = 0; i < length; ++i)
            {
                const float a = std::abs (d[i]);
                if (a >= startFloor) first = juce::jmin (first, i);
                if (a >= tailFloor)  last  = juce::jmax (last, i);
            }
        }
        last = juce::jmin (last, first + (int) (reader->sampleRate * maxTail_));
        const int len = juce::jmax (1, last - first + 1);
        juce::AudioBuffer<float> trimmed (numCh, len);
        for (int ch = 0; ch < numCh; ++ch) trimmed.copyFrom (ch, 0, ir, ch, first, len);
        if (const int fade = juce::jmin (len / 4, (int) (reader->sampleRate * (maxTail_ > 1.0 ? 0.25 : 0.005))); fade > 1)
            for (int ch = 0; ch < numCh; ++ch) trimmed.applyGainRamp (ch, len - fade, fade, 1.0f, 0.0f);

        // Unit energy: white noise passes at unchanged power.
        double energy = 0.0;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const auto* d = trimmed.getReadPointer (ch);
            for (int i = 0; i < len; ++i) energy += (double) d[i] * d[i];
        }
        trimmed.applyGain ((float) (1.0 / std::sqrt (juce::jmax (1.0e-12, energy / numCh))));

        const bool stereo = numCh > 1 && nCh_ > 1;
        if (! stereo && numCh > 1) trimmed.setSize (1, len, true);
        conv_.loadImpulseResponse (std::move (trimmed), reader->sampleRate,
                                   stereo ? juce::dsp::Convolution::Stereo::yes : juce::dsp::Convolution::Stereo::no,
                                   juce::dsp::Convolution::Trim::no,
                                   juce::dsp::Convolution::Normalise::no);
        loaded_.store (true, std::memory_order_release);
        return true;
    }

    void unload() noexcept { loaded_.store (false, std::memory_order_release); }
    bool isLoaded() const noexcept { return loaded_.load (std::memory_order_acquire); }
    void reset() { conv_.reset(); }

    void setBrightness01 (float v)
    {
        if (v == bright_) return;
        bright_ = v;
        shelf_.setHighShelf (sr_, 3500.0, 0.707, Maps::toneDb (v));
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        if (loaded_.load (std::memory_order_acquire))
        {
            juce::dsp::AudioBlock<float> blk (buf.getArrayOfWritePointers(),
                                              (size_t) juce::jmin (nCh_, numChannels), (size_t) buf.getNumSamples());
            conv_.process (juce::dsp::ProcessContextReplacing<float> (blk));
        }
        shelf_.process (buf, numChannels);   // brightness tilt is always on
    }

private:
    double maxTail_;
    double sr_ { 44100.0 };
    int nCh_ { 2 };
    // Zero latency, non-uniform partitions: cheap even at small host buffers.
    juce::dsp::Convolution conv_ { juce::dsp::Convolution::NonUniform { 512 } };
    Biquad shelf_;
    float bright_ { -1.0f };
    std::atomic<bool> loaded_ { false };
    juce::CriticalSection loadLock_;
};
