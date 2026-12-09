#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace engine {

// A streaming, fixed-ratio, windowed-sinc resampler: push blocks of input at
// one rate, get whatever number of output samples that yields at the other.
// High quality (32+ taps, Blackman-Harris window, 512-phase kernel table
// with linear interpolation between phases -- well under -90 dB of
// interpolation error) and cheap enough to run twice per block. Low-passes
// automatically when going down in rate, so nothing aliases.
//
// Plain C++ (no JUCE) so it can be tested on its own. prepare() allocates;
// process() never does.
class StreamingResampler {
public:
    void prepare(double inRate, double outRate, int maxInputBlock) {
        step_ = inRate / outRate; // input samples advanced per output sample
        const double cutoff = std::min(1.0, 1.0 / step_) * 0.92; // of the input Nyquist; leaves a transition band
        cutoff_ = cutoff;
        half_ = static_cast<int>(std::ceil(kZeroCrossings / cutoff));
        taps_ = 2 * half_;

        // table_[p * taps_ + k]: weight of history tap k for a fractional
        // position p / kPhases.
        table_.assign(static_cast<size_t>((kPhases + 1) * taps_), 0.0f);
        for (int p = 0; p <= kPhases; ++p) {
            const double frac = static_cast<double>(p) / kPhases;
            double sum = 0.0;
            for (int k = 0; k < taps_; ++k) {
                const double d = static_cast<double>(k - half_ + 1) - frac; // distance from the output position
                const double w = cutoff * sinc(cutoff * d) * window(d / half_);
                table_[static_cast<size_t>(p * taps_ + k)] = static_cast<float>(w);
                sum += w;
            }
            // exact unity DC gain at every phase
            for (int k = 0; k < taps_; ++k)
                table_[static_cast<size_t>(p * taps_ + k)] = static_cast<float>(table_[static_cast<size_t>(p * taps_ + k)] / sum);
        }
        history_.assign(static_cast<size_t>(taps_ + maxInputBlock + 8), 0.0f);
        reset();
    }

    void reset() {
        std::fill(history_.begin(), history_.end(), 0.0f);
        // `taps_` zeros of history, read position just past the first
        // half-kernel -- output starts right away, delayed by half_ samples.
        histLen_ = taps_;
        pos_ = static_cast<double>(half_ - 1);
    }

    // Upper bound on process()'s output count for `numInput` input samples.
    int maxOutput(int numInput) const { return static_cast<int>(std::ceil(numInput / step_)) + 2; }
    // Delay through this stage, in input samples.
    int latencyInputSamples() const { return half_; }

    // Pushes numInput samples; writes the produced output to `out`
    // (capacity >= maxOutput(numInput)) and returns how many.
    int process(const float* in, int numInput, float* out) {
        std::memcpy(history_.data() + histLen_, in, sizeof(float) * static_cast<size_t>(numInput));
        histLen_ += numInput;

        int produced = 0;
        // Output at position pos_ needs history up to floor(pos_) + half_.
        while (static_cast<int>(pos_) + half_ < histLen_) {
            const int base = static_cast<int>(pos_);
            const double phase = (pos_ - base) * kPhases;
            const int p = static_cast<int>(phase);
            const float t = static_cast<float>(phase - p);
            const float* w0 = table_.data() + static_cast<size_t>(p * taps_);
            const float* w1 = w0 + taps_;
            const float* x = history_.data() + (base - half_ + 1);
            float acc0 = 0.0f, acc1 = 0.0f;
            for (int k = 0; k < taps_; ++k) {
                acc0 += w0[k] * x[k];
                acc1 += w1[k] * x[k];
            }
            out[produced++] = acc0 + (acc1 - acc0) * t;
            pos_ += step_;
        }

        // Drop history no future output needs (keep from floor(pos_) - half_ + 1).
        const int keepFrom = std::max(0, static_cast<int>(pos_) - half_ + 1);
        if (keepFrom > 0) {
            std::memmove(history_.data(), history_.data() + keepFrom, sizeof(float) * static_cast<size_t>(histLen_ - keepFrom));
            histLen_ -= keepFrom;
            pos_ -= keepFrom;
        }
        return produced;
    }

private:
    static constexpr int kPhases = 512;
    static constexpr double kZeroCrossings = 16.0;
    static constexpr double kPi = 3.14159265358979323846;

    static double sinc(double x) { return std::abs(x) < 1.0e-9 ? 1.0 : std::sin(kPi * x) / (kPi * x); }
    // Blackman-Harris over [-1, 1].
    static double window(double x) {
        if (std::abs(x) >= 1.0)
            return 0.0;
        const double t = (x + 1.0) * 0.5; // 0..1
        return 0.35875 - 0.48829 * std::cos(2 * kPi * t) + 0.14128 * std::cos(4 * kPi * t) - 0.01168 * std::cos(6 * kPi * t);
    }

    double step_ = 1.0, cutoff_ = 1.0, pos_ = 0.0;
    int half_ = 16, taps_ = 32, histLen_ = 0;
    std::vector<float> table_, history_;
};

// Runs a model at its own native sample rate inside a host running at
// another: host-rate audio is resampled up/down to the model's rate, the
// model processes that, and the result comes back to the host rate -- a
// fixed-size block in, the same-size block out, with a small constant
// delay (see latencySamples()). NAM captures are trained at one rate
// (almost always 48 kHz) and sound subtly wrong -- shifted EQ, different
// gain structure -- when simply run at 44.1 or 96 kHz; this is how the
// official NAM plugin handles it too.
//
// When the two rates already match, process() just calls the model
// directly (no resampling, no delay).
class RateMatchedRunner {
public:
    // Message thread. Allocates. maxHostBlock: the largest block process()
    // will ever be given.
    void prepare(double hostRate, double modelRate, int maxHostBlock) {
        active_ = modelRate > 0.0 && std::abs(hostRate - modelRate) > 0.5;
        hostRate_ = hostRate;
        modelRate_ = active_ ? modelRate : hostRate;
        maxHostBlock_ = maxHostBlock;
        if (!active_) {
            latency_ = 0;
            return;
        }
        up_.prepare(hostRate, modelRate, maxHostBlock);
        maxModelBlock_ = up_.maxOutput(maxHostBlock);
        down_.prepare(modelRate, hostRate, maxModelBlock_);
        modelBuf_.assign(static_cast<size_t>(maxModelBlock_), 0.0f);
        const int downMax = down_.maxOutput(maxModelBlock_);
        downBuf_.assign(static_cast<size_t>(downMax), 0.0f);
        // Both stages start producing output straight away (their delay is
        // built into their zero-filled history), so the output FIFO only
        // needs priming with enough slack to cover the +/-1-2 sample jitter
        // in how many samples each block yields.
        const int upDelay = up_.latencyInputSamples() + 1;
        const int downDelayHost = static_cast<int>(std::ceil((down_.latencyInputSamples() + 1) * hostRate / modelRate));
        prime_ = 4;
        fifo_.assign(static_cast<size_t>(prime_ + maxHostBlock + downMax + 16), 0.0f);
        latency_ = upDelay + downDelayHost + prime_;
        reset();
    }

    void reset() {
        if (!active_)
            return;
        up_.reset();
        down_.reset();
        std::fill(fifo_.begin(), fifo_.end(), 0.0f);
        fifoLen_ = prime_;
    }

    bool isResampling() const { return active_; }
    double modelRate() const { return modelRate_; }
    // Largest block the model itself will be handed -- prepare the model
    // with this (and modelRate()).
    int maxModelBlock() const { return active_ ? maxModelBlock_ : maxHostBlock_; }
    int latencySamples() const { return latency_; }

    // io: numSamples host-rate samples, processed in place (numSamples <=
    // maxHostBlock). runModel(float* buffer, int n): processes n samples in
    // place at the model's rate.
    template <typename RunModel>
    void process(float* io, int numSamples, RunModel&& runModel) {
        if (!active_) {
            runModel(io, numSamples);
            return;
        }
        const int m = up_.process(io, numSamples, modelBuf_.data());
        runModel(modelBuf_.data(), m);
        const int d = down_.process(modelBuf_.data(), m, downBuf_.data());
        const int room = static_cast<int>(fifo_.size()) - fifoLen_;
        const int add = std::min(d, room);
        std::memcpy(fifo_.data() + fifoLen_, downBuf_.data(), sizeof(float) * static_cast<size_t>(add));
        fifoLen_ += add;

        const int take = std::min(numSamples, fifoLen_);
        std::memcpy(io, fifo_.data(), sizeof(float) * static_cast<size_t>(take));
        if (take < numSamples) // never expected (see prime_) -- fail safe with silence rather than garbage
            std::memset(io + take, 0, sizeof(float) * static_cast<size_t>(numSamples - take));
        std::memmove(fifo_.data(), fifo_.data() + take, sizeof(float) * static_cast<size_t>(fifoLen_ - take));
        fifoLen_ -= take;
    }

private:
    bool active_ = false;
    double hostRate_ = 48000.0, modelRate_ = 48000.0;
    int maxHostBlock_ = 512, maxModelBlock_ = 512, prime_ = 0, latency_ = 0, fifoLen_ = 0;
    StreamingResampler up_, down_;
    std::vector<float> modelBuf_, downBuf_, fifo_;
};

} // namespace engine
