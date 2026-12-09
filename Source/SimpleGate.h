// =============================================================================
//  SimpleGate.h — peak-follower downward gate on the DI, with hold and 6 dB
//  of hysteresis so sustained notes ring out instead of chattering. The
//  threshold parameter maps through Maps::gateDb; 0 switches the gate off.
// =============================================================================
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "ParamIDs.h"
#include <cmath>

class SimpleGate
{
public:
    void prepare (double sampleRate)
    {
        auto coef = [sampleRate] (double seconds) { return (float) std::exp (-1.0 / (seconds * sampleRate)); };
        envAtk_   = coef (0.0005);
        envRel_   = coef (0.030);
        openCoef_ = coef (0.001);
        closeCoef_= coef (0.150);
        holdSamples_ = (int) (0.050 * sampleRate);
        envFollower_ = 0.0f;
        gainSm_ = 1.0f;
        holdLeft_ = 0;
    }

    void setThreshold01 (float v) { thr01_ = juce::jlimit (0.0f, 1.0f, v); }

    void process (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        if (thr01_ <= 0.0005f) { gainSm_ = 1.0f; return; }   // off

        const float openLin  = juce::Decibels::decibelsToGain (Maps::gateDb (thr01_));
        const float closeLin = openLin * 0.5f;               // 6 dB hysteresis
        const int n  = buf.getNumSamples();
        const int nc = juce::jmin (2, numChannels);
        float* ch[2] = { buf.getWritePointer (0), nc > 1 ? buf.getWritePointer (1) : nullptr };

        for (int i = 0; i < n; ++i)
        {
            // Mono detector across channels.
            float det = std::abs (ch[0][i]);
            if (ch[1] != nullptr) det = juce::jmax (det, std::abs (ch[1][i]));
            const float c = (det > envFollower_) ? envAtk_ : envRel_;
            envFollower_ = c * envFollower_ + (1.0f - c) * det;

            if (envFollower_ > openLin)        { open_ = true; holdLeft_ = holdSamples_; }
            else if (envFollower_ < closeLin)  { if (holdLeft_ > 0) --holdLeft_; else open_ = false; }

            const float target = open_ ? 1.0f : 0.0f;
            const float g = open_ ? openCoef_ : closeCoef_;
            gainSm_ = g * gainSm_ + (1.0f - g) * target;

            ch[0][i] *= gainSm_;
            if (ch[1] != nullptr) ch[1][i] *= gainSm_;
        }
    }

private:
    float thr01_ { 0.25f };
    float envAtk_ { 0.0f }, envRel_ { 0.0f }, openCoef_ { 0.0f }, closeCoef_ { 0.0f };
    float envFollower_ { 0.0f }, gainSm_ { 1.0f };
    int holdSamples_ { 0 }, holdLeft_ { 0 };
    bool open_ { true };
};
