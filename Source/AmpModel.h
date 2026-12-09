// =============================================================================
//  AmpModel.h — amp/pedal model player for every supported capture format:
//    - official NAM .nam (WaveNet / LSTM / ConvNet / A2)
//    - GuitarML .json (Proteus, NeuralPi, ...) and AIDA-X .json, both via
//      RTNeural; "conditioned" ones expose their inputs as knobs.
//  Loading goes through engine/ForeignModel.h.
//
//  The model always runs at its own training rate (usually 48 kHz); host
//  audio is resampled around it, as the official NAM plugin does.
//
//  Threading:
//    - stage() / commitStaged() / load() / unload() / prepare(): any
//      non-audio thread (serialised internally). prepare() only while
//      processing is stopped (prepareToPlay).
//    - setParamNormalised(): any thread.
//    - process(): audio thread, lock-free. A committed model is swapped in
//      atomically; the old one is freed once the audio thread has let go.
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

class AmpModel
{
public:
    enum class Format { None, Nam, GuitarML, AidaX };

    static constexpr int kMaxParams = 4;
    struct ParamInfo
    {
        juce::String name;   // values are normalised 0..1, default 0.5
    };

    AmpModel();
    ~AmpModel();

    /** Cheap-ish check: extension, plus a sniff of .json files. */
    static bool isModelFile (const juce::File& f);
    static juce::String formatName (Format f);

    void prepare (double sampleRate, int blockSize);

    /** Builds and warms up a model without making it audible. */
    bool stage (const juce::File& modelFile);
    /** Stages "no model" so the next commit unloads. */
    void stageUnload();
    /** Makes the staged model (or unload) audible. No-op if nothing staged. */
    void commitStaged();
    void discardStaged();

    bool load (const juce::File& f) { if (! stage (f)) return false; commitStaged(); return true; }
    void unload()                   { stageUnload(); commitStaged(); }

    bool isLoaded() const noexcept { return active_.load (std::memory_order_acquire) != nullptr; }
    juce::String lastError() const;

    Format getFormat() const;
    std::vector<ParamInfo> getParams() const;

    /** Host-rate samples added by resampling to the model's native rate. */
    int getLatencySamples() const noexcept { return latency_.load (std::memory_order_relaxed); }

    void setParamNormalised (int index, float zeroToOne) noexcept;

    /** Sums input to mono, runs the model, writes the result to all channels. */
    void process (juce::AudioBuffer<float>& buffer, int numChannels) noexcept;

private:
    struct Instance;
    void swapIn (std::unique_ptr<Instance> next);

    std::atomic<Instance*> active_ { nullptr };
    std::atomic<bool>      inProcess_ { false };
    std::atomic<juce::uint32> blocksDone_ { 0 };
    std::atomic<int>       latency_ { 0 };
    std::array<std::atomic<float>, kMaxParams> paramNorm_;

    // Non-audio threads only. loadLock_ serialises stage / commit / prepare
    // (held for a whole, possibly slow, load); infoLock_ is held briefly
    // around publishing / reading the active instance's description.
    juce::CriticalSection         loadLock_;
    mutable juce::CriticalSection infoLock_;
    std::unique_ptr<Instance> staged_;
    bool stagedValid_ { false };     // true also when "unload" is staged
    std::vector<std::unique_ptr<Instance>> graveyard_;   // only if the audio thread never let go
    double sampleRate_ { 48000.0 };
    int    blockSize_  { 512 };
    juce::String error_;

    JUCE_DECLARE_NON_COPYABLE (AmpModel)
};
