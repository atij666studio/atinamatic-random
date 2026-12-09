// =============================================================================
//  FxBlocks.h — the five randomisable FX pedals.
//
//    Drive  (before the amp)  Boost / Overdrive / Distortion / Fuzz
//    EQ     (after the cab)   low cut, sweepable mid, high cut
//    Mod                      Chorus / Flanger / Phaser / Tremolo
//    Delay                    Digital / Tape / Ping-Pong
//    Reverb                   Classic (algorithmic) / Space IR (convolution)
//
//  Every pedal takes normalised 0..1 knob values (mapped in ParamIDs.h /
//  here), is prepared off the audio thread and never allocates in process().
// =============================================================================
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "DspUtil.h"
#include "ParamIDs.h"
#include "CabIR.h"

// ---- Drive ------------------------------------------------------------------
/** Pre-amp pedal. Clipping uses first-order antiderivative anti-aliasing
    (ADAA), so it stays smooth without oversampling or added latency. */
class DrivePedal
{
public:
    enum Type { Boost = 0, Overdrive, Distortion, Fuzz };

    void prepare (double sr) { sr_ = sr; reset(); type_ = -1; }
    void reset() { pre_.reset(); post_.reset(); dc_.reset(); xPrev_ = { 0.0f, 0.0f }; }

    void set (int type, float drive01, float tone01, float level01)
    {
        if (type != type_)
        {
            type_ = type;
            pre_.setHighPass (sr_, type == Overdrive ? 450.0 : type == Distortion ? 90.0 : type == Fuzz ? 40.0 : 70.0, 0.6);
            dc_.setHighPass  (sr_, 20.0, 0.707);
            tone_ = -1.0f;
        }
        if (tone01 != tone_) { tone_ = tone01; post_.setLowPass (sr_, Maps::expMap (tone01, 700.0f, 9000.0f), 0.707); }

        static constexpr float gainLo[] { 0.0f,  6.0f, 15.0f, 25.0f };
        static constexpr float gainHi[] { 20.0f, 36.0f, 48.0f, 60.0f };
        driveLin_ = juce::Decibels::decibelsToGain (juce::jmap (drive01, gainLo[type], gainHi[type]));
        // Clipped pedals sit near 0 dBFS; pull them back to typical DI level.
        const float trimDb = type == Boost ? 0.0f : -14.0f;
        levelLin_ = juce::Decibels::decibelsToGain (trimDb + juce::jmap (level01, -12.0f, 6.0f));
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        const int n = buf.getNumSamples();
        for (int c = 0; c < juce::jmin (2, numChannels); ++c)
        {
            auto* d = buf.getWritePointer (c);
            float& xp = xPrev_[(size_t) c];
            for (int i = 0; i < n; ++i)
            {
                const float in = d[i];
                float y;
                switch (type_)
                {
                    case Boost:      y = 2.0f * adaa (0.5f * in * driveLin_, xp, logCosh, tanhF); break;
                    case Overdrive:  y = adaa (in + pre_.processSample (c, in) * driveLin_, xp, logCosh, tanhF); break;
                    case Distortion: y = adaa (pre_.processSample (c, in) * driveLin_, xp, clipF, clip); break;
                    default:         y = adaa (pre_.processSample (c, in) * driveLin_ + 0.35f, xp, logCosh, tanhF) - kFuzzBias;
                                     y = dc_.processSample (c, y); break;
                }
                d[i] = post_.processSample (c, y) * levelLin_;
            }
        }
    }

private:
    static float logCosh (float x) { const float a = std::abs (x); return a + std::log1p (std::exp (-2.0f * a)) - 0.69314718f; }
    static float tanhF   (float x) { return std::tanh (x); }
    static float clip    (float x) { return juce::jlimit (-1.0f, 1.0f, x); }
    static float clipF   (float x) { const float a = std::abs (x); return a <= 1.0f ? 0.5f * x * x : a - 0.5f; }
    static inline const float kFuzzBias = std::tanh (0.35f);

    /** First-order ADAA: (F(x) - F(xPrev)) / (x - xPrev), with the plain
        function at the midpoint when the step is too small to divide. */
    template <typename F, typename G>
    static float adaa (float x, float& xPrev, F antiderivative, G fn)
    {
        const float dx = x - xPrev;
        const float y = std::abs (dx) < 1.0e-4f ? fn (0.5f * (x + xPrev))
                                                 : (antiderivative (x) - antiderivative (xPrev)) / dx;
        xPrev = x;
        return y;
    }

    double sr_ { 44100.0 };
    int type_ { -1 };
    float tone_ { -1.0f }, driveLin_ { 1.0f }, levelLin_ { 1.0f };
    Biquad pre_, post_, dc_;
    std::array<float, 2> xPrev_ {};
};

// ---- EQ ---------------------------------------------------------------------
class EqPedal
{
public:
    void prepare (double sr) { sr_ = sr; reset(); v_.fill (-1.0f); }
    void reset() { low_.reset(); mid_.reset(); high_.reset(); }

    void set (float low01, float midFreq01, float midGain01, float high01)
    {
        if (low01 != v_[0])  { v_[0] = low01;  low_.setHighPass (sr_, Maps::eqLowHz (low01), 0.707); }
        if (midFreq01 != v_[1] || midGain01 != v_[2])
        {
            v_[1] = midFreq01; v_[2] = midGain01;
            mid_.setPeak (sr_, Maps::eqMidHz (midFreq01), 0.9, Maps::eqMidDb (midGain01));
        }
        if (high01 != v_[3]) { v_[3] = high01; high_.setLowPass (sr_, Maps::eqHighHz (high01), 0.707); }
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        low_.process (buf, numChannels);
        mid_.process (buf, numChannels);
        high_.process (buf, numChannels);
    }

private:
    double sr_ { 44100.0 };
    std::array<float, 4> v_ {};
    Biquad low_, mid_, high_;
};

// ---- Modulation -------------------------------------------------------------
class ModPedal
{
public:
    enum Type { Chorus = 0, Flanger, Phaser, Tremolo };

    void prepare (double sr, int maxBlock)
    {
        sr_ = sr;
        const juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        chorus_.prepare (spec);
        phaser_.prepare (spec);
        type_ = -1;
        reset();
    }
    void reset() { chorus_.reset(); phaser_.reset(); phase_ = 0.0; }

    void set (int type, float rate01, float depth01, float mix01)
    {
        const float rate = Maps::modRateHz (rate01);
        if (type != type_) { type_ = type; reset(); }
        switch (type)
        {
            case Chorus:
                chorus_.setRate (rate); chorus_.setDepth (0.1f + 0.6f * depth01);
                chorus_.setCentreDelay (8.0f); chorus_.setFeedback (0.0f); chorus_.setMix (0.5f * mix01);
                break;
            case Flanger:
                chorus_.setRate (rate); chorus_.setDepth (0.2f + 0.7f * depth01);
                chorus_.setCentreDelay (1.5f); chorus_.setFeedback (0.7f * depth01); chorus_.setMix (0.5f * mix01);
                break;
            case Phaser:
                phaser_.setRate (rate); phaser_.setDepth (0.3f + 0.7f * depth01);
                phaser_.setCentreFrequency (900.0f); phaser_.setFeedback (0.6f * depth01); phaser_.setMix (0.5f * mix01);
                break;
            default:
                tremInc_ = juce::MathConstants<double>::twoPi * rate / sr_;
                tremAmt_ = depth01 * (0.3f + 0.7f * mix01);
                break;
        }
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        const int nc = juce::jmin (2, numChannels);
        juce::dsp::AudioBlock<float> blk (buf.getArrayOfWritePointers(), (size_t) nc, (size_t) buf.getNumSamples());
        juce::dsp::ProcessContextReplacing<float> ctx (blk);
        switch (type_)
        {
            case Chorus: case Flanger: chorus_.process (ctx); break;
            case Phaser:               phaser_.process (ctx); break;
            default:
            {
                const int n = buf.getNumSamples();
                for (int i = 0; i < n; ++i)
                {
                    const float g = 1.0f - tremAmt_ * (0.5f + 0.5f * (float) std::sin (phase_));
                    phase_ += tremInc_;
                    for (int c = 0; c < nc; ++c) buf.getWritePointer (c)[i] *= g;
                }
                if (phase_ > juce::MathConstants<double>::twoPi) phase_ = std::fmod (phase_, juce::MathConstants<double>::twoPi);
                break;
            }
        }
    }

private:
    double sr_ { 44100.0 };
    int type_ { -1 };
    juce::dsp::Chorus<float> chorus_;
    juce::dsp::Phaser<float> phaser_;
    double phase_ { 0.0 }, tremInc_ { 0.0 };
    float tremAmt_ { 0.0f };
};

// ---- Delay ------------------------------------------------------------------
class DelayPedal
{
public:
    enum Type { Digital = 0, Tape, PingPong };

    void prepare (double sr, int /*maxBlock*/)
    {
        sr_ = sr;
        size_ = juce::nextPowerOfTwo ((int) (sr * 1.5) + 4);   // 1.2 s max + wow headroom
        line_.setSize (2, size_);
        time_.reset (sr, 0.12);    // time changes glide like a tape machine
        reset();
        type_ = -1;
    }
    void reset()
    {
        line_.clear(); write_ = 0; wow_ = 0.0;
        for (auto* f : { &lp_[0], &lp_[1], &hp_[0], &hp_[1] }) f->reset();
    }

    void set (int type, float time01, float fb01, float mix01)
    {
        if (type != type_)
        {
            type_ = type;
            const double lpHz = type == Tape ? 2800.0 : 12000.0;
            for (auto& f : lp_) f.setCutoff (sr_, lpHz);
            for (auto& f : hp_) f.setCutoff (sr_, type == Tape ? 120.0 : 40.0);
        }
        time_.setTargetValue ((float) (Maps::dlyTimeMs (time01) * 0.001 * sr_));
        fb_  = Maps::dlyFeedback (fb01);
        wet_ = 0.8f * mix01;
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        const int n = buf.getNumSamples(), mask = size_ - 1;
        const bool stereo = numChannels > 1;
        float* L = buf.getWritePointer (0);
        float* R = stereo ? buf.getWritePointer (1) : nullptr;
        float* dL = line_.getWritePointer (0);
        float* dR = line_.getWritePointer (1);
        const double wowInc = juce::MathConstants<double>::twoPi * 0.6 / sr_;

        for (int i = 0; i < n; ++i)
        {
            float t = time_.getNextValue();
            if (type_ == Tape) { t += (float) (0.0015 * sr_ * std::sin (wow_)); wow_ += wowInc; }
            const float rl = read (dL, t, mask), rr = read (dR, t, mask);
            const float xl = L[i], xr = stereo ? R[i] : xl;

            float fl = hp_[0].highPass (lp_[0].lowPass (rl));
            float fr = hp_[1].highPass (lp_[1].lowPass (rr));
            if (type_ == Tape) { fl = std::tanh (fl); fr = std::tanh (fr); }

            if (type_ == PingPong)
            {
                dL[write_] = 0.5f * (xl + xr) + fb_ * fr;
                dR[write_] = fb_ * fl;
            }
            else
            {
                dL[write_] = xl + fb_ * fl;
                dR[write_] = xr + fb_ * fr;
            }
            write_ = (write_ + 1) & mask;

            L[i] = xl + wet_ * rl;
            if (stereo) R[i] = xr + wet_ * rr;
        }
        if (wow_ > juce::MathConstants<double>::twoPi) wow_ -= juce::MathConstants<double>::twoPi;
    }

private:
    float read (const float* d, float delay, int mask) const noexcept
    {
        const float pos = (float) write_ - juce::jmax (1.0f, delay);
        const int i0 = (int) std::floor (pos);
        const float frac = pos - (float) i0;
        return d[i0 & mask] + frac * (d[(i0 + 1) & mask] - d[i0 & mask]);
    }

    double sr_ { 44100.0 }, wow_ { 0.0 };
    int type_ { -1 }, size_ { 0 }, write_ { 0 };
    juce::AudioBuffer<float> line_;
    juce::LinearSmoothedValue<float> time_;
    float fb_ { 0.0f }, wet_ { 0.0f };
    OnePole lp_[2], hp_[2];
};

// ---- Reverb -----------------------------------------------------------------
class ReverbPedal
{
public:
    enum Type { Classic = 0, SpaceIR };

    void prepare (double sr, int maxBlock)
    {
        sr_ = sr;
        reverb_.prepare ({ sr, (juce::uint32) maxBlock, 2 });
        space_.prepare (sr, maxBlock, 2);
        preDelay_.prepare (maxBlock);
        wet_.setSize (2, maxBlock);
        last_.fill (-1.0f);
    }
    void reset() { reverb_.reset(); space_.reset(); preDelay_.reset(); }

    /** Space IR: any non-audio thread (the rig loader). */
    bool loadSpace (const juce::File& f) { return space_.load (f); }
    void unloadSpace() noexcept          { space_.unload(); }

    void set (int type, float size01, float tone01, float mix01)
    {
        // Space IR: Size = pre-delay (0..80 ms), Tone = brightness tilt.
        type_ = type;
        space_.setBrightness01 (tone01);
        preDelay_.setDelay ((int) (size01 * 0.08 * sr_));
        spaceWet_ = 0.7f * mix01;
        if (size01 == last_[0] && tone01 == last_[1] && mix01 == last_[2]) return;
        last_ = { size01, tone01, mix01 };
        juce::Reverb::Parameters p;
        p.roomSize = 0.35f + 0.63f * size01;
        p.damping  = 0.9f - 0.8f * tone01;
        p.wetLevel = 0.33f * mix01;   // JUCE scales wet by 3
        p.dryLevel = 0.5f;            // ...and dry by 2: unity
        p.width    = 1.0f;
        reverb_.setParameters (p);
    }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        const int n = buf.getNumSamples(), nc = juce::jmin (2, numChannels);
        if (type_ == SpaceIR && space_.isLoaded())
        {
            juce::AudioBuffer<float> wet (wet_.getArrayOfWritePointers(), nc, n);
            for (int c = 0; c < nc; ++c) wet.copyFrom (c, 0, buf, c, 0, n);
            preDelay_.process (wet, nc);
            space_.process (wet, nc);
            for (int c = 0; c < nc; ++c) buf.addFrom (c, 0, wet, c, 0, n, spaceWet_);
            return;
        }
        // No space IR loaded (yet): the classic reverb stands in.
        juce::dsp::AudioBlock<float> blk (buf.getArrayOfWritePointers(), (size_t) nc, (size_t) n);
        reverb_.process (juce::dsp::ProcessContextReplacing<float> (blk));
    }

    static juce::String sizeName (float size01) { return size01 < 0.4f ? "Room" : size01 < 0.75f ? "Hall" : "Huge"; }

private:
    double sr_ { 44100.0 };
    juce::dsp::Reverb reverb_;
    CabIR space_ { 8.0 };
    LatencyDelay preDelay_;
    juce::AudioBuffer<float> wet_;
    int type_ { Classic };
    float spaceWet_ { 0.0f };
    std::array<float, 3> last_ {};
};
