// =============================================================================
//  DspUtil.h — small realtime-safe building blocks shared by every stage:
//  an allocation-free stereo biquad (RBJ cookbook), a one-pole filter, an
//  integer latency-compensation delay and a click-free bypass fader.
// =============================================================================
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <vector>

/** Stereo TDF-II biquad. Coefficient setters never allocate, so they are safe
    to call from the audio thread; callers recompute only when a value changes. */
class Biquad
{
public:
    void reset() noexcept { for (auto& s : z_) s = { 0.0f, 0.0f }; }

    void setLowPass   (double sr, double f, double q)            { design (sr, f, q, 0.0, Type::LowPass); }
    void setHighPass  (double sr, double f, double q)            { design (sr, f, q, 0.0, Type::HighPass); }
    void setPeak      (double sr, double f, double q, double db) { design (sr, f, q, db,  Type::Peak); }
    void setLowShelf  (double sr, double f, double q, double db) { design (sr, f, q, db,  Type::LowShelf); }
    void setHighShelf (double sr, double f, double q, double db) { design (sr, f, q, db,  Type::HighShelf); }

    float processSample (int ch, float x) noexcept
    {
        auto& z = z_[(size_t) ch];
        const float y = b0_ * x + z[0];
        z[0] = b1_ * x - a1_ * y + z[1];
        z[1] = b2_ * x - a2_ * y;
        return y;
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        const int n = buf.getNumSamples();
        for (int c = 0; c < juce::jmin (2, numChannels); ++c)
        {
            auto* d = buf.getWritePointer (c);
            for (int i = 0; i < n; ++i) d[i] = processSample (c, d[i]);
        }
    }

private:
    enum class Type { LowPass, HighPass, Peak, LowShelf, HighShelf };

    void design (double sr, double f, double q, double db, Type t)
    {
        if (sr <= 0.0) return;
        f = juce::jlimit (10.0, sr * 0.45, f);
        const double w0 = juce::MathConstants<double>::twoPi * f / sr;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * q);
        const double A = std::pow (10.0, db / 40.0);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
        switch (t)
        {
            case Type::LowPass:  b0 = (1 - cw) * 0.5; b1 = 1 - cw;    b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::HighPass: b0 = (1 + cw) * 0.5; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::Peak:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
            case Type::LowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s;       a1 = -2 * ((A - 1) + (A + 1) * cw);    a2 = (A + 1) + (A - 1) * cw - s; break;
            }
            case Type::HighShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s;       a1 = 2 * ((A - 1) - (A + 1) * cw);      a2 = (A + 1) - (A - 1) * cw - s; break;
            }
        }
        b0_ = (float) (b0 / a0); b1_ = (float) (b1 / a0); b2_ = (float) (b2 / a0);
        a1_ = (float) (a1 / a0); a2_ = (float) (a2 / a0);
    }

    float b0_ { 1.0f }, b1_ { 0.0f }, b2_ { 0.0f }, a1_ { 0.0f }, a2_ { 0.0f };
    std::array<std::array<float, 2>, 2> z_ {};
};

/** One-pole low-pass (and its complementary high-pass) for feedback loops. */
struct OnePole
{
    void setCutoff (double sr, double hz) { a = (float) std::exp (-juce::MathConstants<double>::twoPi * hz / sr); }
    float lowPass  (float x) noexcept { z = x + a * (z - x); return z; }
    float highPass (float x) noexcept { return x - lowPass (x); }
    void reset() noexcept { z = 0.0f; }
    float a { 0.0f }, z { 0.0f };
};

/** Integer delay used to line up parallel paths (dry blend, amp A vs B) when
    an amp model adds resampling latency. */
class LatencyDelay
{
public:
    static constexpr int kMaxDelay = 4096;

    void prepare (int maxBlock)
    {
        size_ = juce::nextPowerOfTwo (kMaxDelay + maxBlock + 1);
        ring_.setSize (2, size_);
        reset();
    }
    void reset() { ring_.clear(); write_ = 0; }
    void setDelay (int samples) noexcept { delay_ = juce::jlimit (0, kMaxDelay, samples); }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        if (size_ == 0) return;
        const int n = buf.getNumSamples(), mask = size_ - 1;
        for (int c = 0; c < juce::jmin (2, numChannels); ++c)
        {
            auto* d = buf.getWritePointer (c);
            auto* r = ring_.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const int w = (write_ + i) & mask;
                r[w] = d[i];
                d[i] = r[(w - delay_) & mask];
            }
        }
        write_ = (write_ + n) & mask;
    }

private:
    juce::AudioBuffer<float> ring_;
    int size_ { 0 }, write_ { 0 }, delay_ { 0 };
};

/** Fades an FX block in and out (15 ms) instead of switching it hard, and
    skips the block entirely while it is fully off. */
class BypassFader
{
public:
    void prepare (double sr, int maxBlock)
    {
        gain_.reset (sr, 0.015);
        gain_.setCurrentAndTargetValue (0.0f);
        dry_.setSize (2, maxBlock);
        ramp_.assign ((size_t) maxBlock, 0.0f);
        wasOff_ = true;
    }

    /** processWet(buf) runs the effect in place; resetFx() clears its state
        when it is switched back on, so stale tails never pop back in. */
    template <typename Wet, typename Reset>
    void process (juce::AudioBuffer<float>& buf, int numChannels, bool on, Wet&& processWet, Reset&& resetFx)
    {
        gain_.setTargetValue (on ? 1.0f : 0.0f);
        if (! gain_.isSmoothing() && gain_.getCurrentValue() <= 0.0f) { wasOff_ = true; return; }
        if (wasOff_) { resetFx(); wasOff_ = false; }
        if (! gain_.isSmoothing()) { processWet (buf); return; }

        const int n = buf.getNumSamples();
        const int nc = juce::jmin (2, numChannels);
        for (int c = 0; c < nc; ++c) dry_.copyFrom (c, 0, buf, c, 0, n);
        for (int i = 0; i < n; ++i) ramp_[(size_t) i] = gain_.getNextValue();
        processWet (buf);
        for (int c = 0; c < nc; ++c)
        {
            auto* w = buf.getWritePointer (c);
            const auto* d = dry_.getReadPointer (c);
            for (int i = 0; i < n; ++i) w[i] = d[i] + (w[i] - d[i]) * ramp_[(size_t) i];
        }
    }

private:
    juce::LinearSmoothedValue<float> gain_;
    juce::AudioBuffer<float> dry_;
    std::vector<float> ramp_;
    bool wasOff_ { true };
};
