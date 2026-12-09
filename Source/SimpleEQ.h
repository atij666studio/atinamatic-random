// =============================================================================
//  SimpleEQ.h — pre HPF (tightness) + 3-band post EQ (body / mids / presence)
//  Filters are only redesigned when a value actually changes; nothing here
//  allocates on the audio thread.
// =============================================================================
#pragma once
#include "DspUtil.h"
#include "ParamIDs.h"

class SimpleEQ
{
public:
    void prepare (double sampleRate)
    {
        sr_ = sampleRate;
        for (auto* f : { &hpf_, &body_, &mids_, &pres_ }) f->reset();
        tight_ = body01_ = mids01_ = pres01_ = -1.0f;   // force a redesign
    }

    void setTightness01 (float v) { if (v != tight_)  { tight_  = v; hpf_ .setHighPass  (sr_, Maps::tightHz (v), 0.707); } }
    void setBody01      (float v) { if (v != body01_) { body01_ = v; body_.setLowShelf  (sr_, 120.0,  0.707, Maps::toneDb (v)); } }
    void setMids01      (float v) { if (v != mids01_) { mids01_ = v; mids_.setPeak      (sr_, 800.0,  0.7,   Maps::toneDb (v)); } }
    void setPresence01  (float v) { if (v != pres01_) { pres01_ = v; pres_.setHighShelf (sr_, 4000.0, 0.707, Maps::toneDb (v)); } }

    /** Pre-stage: high-pass for tightness. */
    void processPre (juce::AudioBuffer<float>& buf, int numChannels) noexcept { hpf_.process (buf, numChannels); }

    /** Post-stage: body + mids + presence. */
    void processPost (juce::AudioBuffer<float>& buf, int numChannels) noexcept
    {
        body_.process (buf, numChannels);
        mids_.process (buf, numChannels);
        pres_.process (buf, numChannels);
    }

private:
    double sr_ { 44100.0 };
    float tight_ { -1.0f }, body01_ { -1.0f }, mids01_ { -1.0f }, pres01_ { -1.0f };
    Biquad hpf_, body_, mids_, pres_;
};
