// =============================================================================
//  AmpAnalyser.h — measures how much gain an amp model really has, so genres
//  pick models by sound instead of by filename ("6505 GREEN GAIN 1" is a
//  clean tone even though "6505" reads as metal).
//
//  The model is driven with a 200 Hz sine at a quiet (-36 dBFS) and a hot
//  (-12 dBFS) DI level. A clean amp tracks the 24 dB input change and stays
//  sine-like; a high-gain amp compresses it away and adds harmonics. Both
//  are folded into one 0 (clean) .. 1 (high gain) score.
//
//  Models with knobs are measured with knob 1 at minimum and maximum, giving
//  a score range — a conditioned model's gain knob can make it clean or metal.
// =============================================================================
#pragma once
#include "AmpModel.h"
#include <cmath>

namespace AmpAnalyser
{
    struct Result
    {
        float lo = -1.0f, hi = -1.0f;    // gain score with knob 1 at min / max (not sorted)
        bool valid() const noexcept { return lo >= 0.0f && hi >= 0.0f; }
        float minScore() const noexcept { return juce::jmin (lo, hi); }
        float maxScore() const noexcept { return juce::jmax (lo, hi); }
    };

    namespace detail
    {
        constexpr double kRate   = 48000.0;
        constexpr int    kBlock  = 480;
        constexpr int    kPeriod = 240;          // 200 Hz at 48 kHz: whole periods per block
        constexpr int    kSettle = 100;          // blocks before measuring (1 s)
        constexpr int    kMeasure = 40;          // blocks measured (0.4 s, 80 periods)

        struct Level { double rmsDb = -200.0, thd = 0.0; bool ok = false; };

        inline Level drive (AmpModel& m, float peak)
        {
            juce::AudioBuffer<float> buf (1, kBlock);
            double sumSq = 0.0, s = 0.0, c = 0.0, mean = 0.0;
            int n = 0;
            for (int b = 0; b < kSettle + kMeasure; ++b)
            {
                auto* x = buf.getWritePointer (0);
                for (int i = 0; i < kBlock; ++i)
                    x[i] = peak * (float) std::sin (juce::MathConstants<double>::twoPi * (double) i / kPeriod);
                m.process (buf, 1);
                if (b < kSettle) continue;
                for (int i = 0; i < kBlock; ++i)
                {
                    const double y = x[i];
                    if (! std::isfinite (y) || std::abs (y) > 1000.0) return {};
                    const double ph = juce::MathConstants<double>::twoPi * (double) i / kPeriod;
                    sumSq += y * y; mean += y;
                    s += y * std::sin (ph); c += y * std::cos (ph);
                    ++n;
                }
            }
            mean /= n;
            const double total = sumSq / n - mean * mean;               // AC power
            const double fund  = 2.0 * ((s / n) * (s / n) + (c / n) * (c / n));
            if (total <= 1.0e-14) return {};
            Level l;
            l.rmsDb = 10.0 * std::log10 (total);
            l.thd   = std::sqrt (juce::jlimit (0.0, 1.0, 1.0 - fund / total));
            l.ok    = true;
            return l;
        }

        inline float score (AmpModel& m)
        {
            const auto quiet = drive (m, juce::Decibels::decibelsToGain (-36.0f));
            const auto hot   = drive (m, juce::Decibels::decibelsToGain (-12.0f));
            if (! quiet.ok || ! hot.ok) return -1.0f;
            // 24 dB in: clean ≈ 24 dB out, saturated ≈ a few dB.
            const double compression = 1.0 - juce::jlimit (0.0, 1.0, (hot.rmsDb - quiet.rmsDb) / 24.0);
            const double sc = 0.5 * compression
                            + 0.25 * juce::jlimit (0.0, 1.0, quiet.thd / 0.35)
                            + 0.25 * juce::jlimit (0.0, 1.0, hot.thd / 0.6);
            return (float) juce::jlimit (0.0, 1.0, sc);
        }
    }

    inline Result analyse (const juce::File& f)
    {
        AmpModel m;
        m.prepare (detail::kRate, detail::kBlock);
        if (! m.load (f)) return {};

        Result r;
        if (m.getParams().empty())
        {
            r.lo = r.hi = detail::score (m);
        }
        else
        {
            m.setParamNormalised (0, 0.0f);
            r.lo = detail::score (m);
            m.setParamNormalised (0, 1.0f);
            r.hi = detail::score (m);
        }
        return r;
    }
}
